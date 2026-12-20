/* regex.c -- POSIX regcomp / regexec / regerror / regfree (see <regex.h> for what is and is not in it).
 *
 * regcomp parses the expression (basic or extended) into a tree and turns that into the program of a small backtracking machine: CHAR, ANY,
 * SET, SPLIT (try the first way, remember the second), JMP, SAVE (a group's edge), BOL, EOL, word edges, BACKREF, MARK / PROGRESS (a loop must
 * eat something each time round) and MATCH.  regexec tries each start in turn; the machine keeps its choice points and the undo records of the
 * groups on one explicit stack, so a long line costs memory, not C stack.  With two or more choices in the expression (an alternation, a ? * + or
 * interval) the machine goes on after the first match and keeps the longest (POSIX); the work is capped, so a pathological expression ends
 * with the best match so far. */
#include <ctype.h>
#include <regex.h>
#include <stdlib.h>
#include <string.h>

enum { I_CHAR, I_ANY, I_SET, I_SPLIT, I_JMP, I_SAVE, I_BOL, I_EOL, I_BOW, I_EOW, I_WB, I_NWB, I_BACKREF, I_MARK, I_PROG, I_RESET, I_MATCH };
typedef struct { int op, x, y; } Inst;

#define SETW 9                          /* a set: 8 words of 32 bits for the characters 0..255, then 1 if negated */
#define MAXINST 20000
#define MAXSTEPS 600000L

struct prog {
    Inst *code;
    int n, cap;
    int *sets;
    int nsets;
    int nregs;
    int nsub;
    int icase, newline, has_alt;
};

/* ---------------------------------------------------------------- the tree */
enum { N_EMPTY, N_CHAR, N_ANY, N_SET, N_CAT, N_ALT, N_REP, N_GROUP, N_BACKREF, N_BOL, N_EOL, N_BOW, N_EOW, N_WB, N_NWB };
typedef struct Node Node;
struct Node {
    int type, a, b, c;                  /* CHAR: a char; SET: a set index; REP: a min, b max (-1 = none), GROUP: a number; BACKREF: a number */
    Node *kid, *next;                   /* REP, GROUP: kid; CAT, ALT: the list of kids (kid, kid->next, ...) */
};

struct parser {
    const char *p;
    int ere, icase, newline;
    int ngroups, depth, err, choices;
    struct prog *pg;
};

static Node *node(struct parser *ps, int type)
{
    Node *n = calloc(1, sizeof(Node));
    if (!n) {
        ps->err = REG_ESPACE;
        return NULL;
    }
    n->type = type;
    return n;
}

static void free_tree(Node *n)
{
    Node *k, *nx;
    if (!n)
        return;
    for (k = n->kid; k; k = nx) {
        nx = k->next;
        free_tree(k);
    }
    free(n);
}

static int new_set(struct parser *ps)
{
    struct prog *pg = ps->pg;
    int *ns = realloc(pg->sets, (size_t)(pg->nsets + 1) * SETW * sizeof(int));
    if (!ns) {
        ps->err = REG_ESPACE;
        return -1;
    }
    pg->sets = ns;
    memset(ns + pg->nsets * SETW, 0, SETW * sizeof(int));
    return pg->nsets++;
}

static void set_add(int *set, int c)
{
    if (c >= 0 && c < 256)
        set[c >> 5] |= 1 << (c & 31);
}

static int set_has(const int *set, int c)
{
    return c >= 0 && c < 256 && ((set[c >> 5] >> (c & 31)) & 1);
}

static int class_test(const char *name, int c)
{
    if (!strcmp(name, "alpha")) return isalpha(c);
    if (!strcmp(name, "digit")) return isdigit(c);
    if (!strcmp(name, "alnum")) return isalnum(c);
    if (!strcmp(name, "upper")) return isupper(c);
    if (!strcmp(name, "lower")) return islower(c);
    if (!strcmp(name, "space")) return isspace(c);
    if (!strcmp(name, "blank")) return c == ' ' || c == '\t';
    if (!strcmp(name, "punct")) return ispunct(c);
    if (!strcmp(name, "print")) return isprint(c);
    if (!strcmp(name, "graph")) return isgraph(c);
    if (!strcmp(name, "cntrl")) return iscntrl(c);
    if (!strcmp(name, "xdigit")) return isxdigit(c);
    return -1;
}

static void set_class(int *set, const char *name)
{
    int c;
    for (c = 0; c < 256; c++)
        if (class_test(name, c) > 0)
            set_add(set, c);
}

static int is_word(int c)
{
    return isalnum(c) || c == '_';
}

/* [ ... ]: p is after the '[' */
static Node *parse_bracket(struct parser *ps)
{
    const char *p = ps->p;
    int si = new_set(ps), neg = 0, first = 1, lo, hi, c;
    int *set;
    Node *n;

    if (si < 0)
        return NULL;
    set = ps->pg->sets + si * SETW;
    if (*p == '^') {
        neg = 1;
        p++;
    }
    for (;;) {
        if (*p == 0) {
            ps->err = REG_EBRACK;
            return NULL;
        }
        if (*p == ']' && !first)
            break;
        first = 0;
        if (p[0] == '[' && (p[1] == ':' || p[1] == '.' || p[1] == '=')) {
            char kind = p[1], name[16];
            const char *q = p + 2;
            int len = 0;
            while (*q && !(*q == kind && q[1] == ']'))
                q++;
            if (*q == 0) {
                ps->err = REG_EBRACK;
                return NULL;
            }
            len = (int)(q - (p + 2));
            if (kind == ':') {
                if (len >= (int)sizeof name || len == 0) {
                    ps->err = REG_ECTYPE;
                    return NULL;
                }
                memcpy(name, p + 2, (size_t)len);
                name[len] = 0;
                if (class_test(name, 'a') < 0) {
                    ps->err = REG_ECTYPE;
                    return NULL;
                }
                set_class(set, name);
                if (ps->icase && (!strcmp(name, "upper") || !strcmp(name, "lower")))
                    set_class(set, "alpha");
            } else {
                if (len != 1) {
                    ps->err = REG_ECOLLATE;
                    return NULL;
                }
                set_add(set, (unsigned char)p[2]);
            }
            p = q + 2;
            continue;
        }
        lo = (unsigned char)*p++;
        hi = lo;
        if (*p == '-' && p[1] && p[1] != ']') {
            p++;
            if (p[0] == '[' && p[1] == '.' ) {
                if (p[2] == 0 || p[3] != '.' || p[4] != ']') {
                    ps->err = REG_ECOLLATE;
                    return NULL;
                }
                hi = (unsigned char)p[2];
                p += 5;
            } else {
                hi = (unsigned char)*p++;
            }
            if (hi < lo) {
                ps->err = REG_ERANGE;
                return NULL;
            }
        }
        for (c = lo; c <= hi && c < 256; c++) {
            set_add(set, c);
            if (ps->icase) {
                set_add(set, tolower(c));
                set_add(set, toupper(c));
            }
        }
    }
    ps->p = p + 1;
    if (neg)
        set[SETW - 1] = 1;              /* (with REG_NEWLINE a negated set still never takes a newline: see I_SET) */
    n = node(ps, N_SET);
    if (n)
        n->a = si;
    return n;
}

static Node *parse_alt(struct parser *ps);

static int at_alt(struct parser *ps)
{
    return ps->ere ? ps->p[0] == '|' : (ps->p[0] == '\\' && ps->p[1] == '|');
}

static int at_close(struct parser *ps)
{
    return ps->ere ? ps->p[0] == ')' : (ps->p[0] == '\\' && ps->p[1] == ')');
}

static int parse_number(struct parser *ps, int *v)
{
    int any = 0, x = 0;
    while (*ps->p >= '0' && *ps->p <= '9') {
        x = x * 10 + (*ps->p - '0');
        if (x > 255) {
            ps->err = REG_BADBR;
            return 0;
        }
        ps->p++;
        any = 1;
    }
    *v = x;
    return any;
}

/* the interval after { or \{ : m  m,  m,n */
static int parse_interval(struct parser *ps, int *lo, int *hi)
{
    if (!parse_number(ps, lo)) {
        if (!ps->err)
            ps->err = REG_BADBR;
        return 0;
    }
    *hi = *lo;
    if (*ps->p == ',') {
        ps->p++;
        if (!parse_number(ps, hi)) {
            if (ps->err)
                return 0;
            *hi = -1;
        }
    }
    if (ps->ere ? ps->p[0] == '}' : (ps->p[0] == '\\' && ps->p[1] == '}'))
        ps->p += ps->ere ? 1 : 2;
    else {
        ps->err = (*ps->p == 0) ? REG_EBRACE : REG_BADBR;
        return 0;
    }
    if (*hi != -1 && *hi < *lo) {
        ps->err = REG_BADBR;
        return 0;
    }
    return 1;
}

static Node *parse_atom(struct parser *ps, int at_start)
{
    const char *p = ps->p;
    Node *n;
    int c = (unsigned char)*p;

    switch (c) {
    case '.':
        ps->p++;
        return node(ps, N_ANY);
    case '[':
        ps->p++;
        return parse_bracket(ps);
    case '^':
        if (ps->ere || at_start) {
            ps->p++;
            return node(ps, N_BOL);
        }
        break;
    case '$':
        if (ps->ere) {
            ps->p++;
            return node(ps, N_EOL);
        }
        if (p[1] == 0 || (p[1] == '\\' && (p[2] == ')' || p[2] == '|'))) {
            ps->p++;
            return node(ps, N_EOL);
        }
        break;
    case '(':
        if (ps->ere) {
            int num = ++ps->ngroups;
            Node *kid;
            ps->p++;
            ps->depth++;
            kid = parse_alt(ps);
            if (ps->err)
                return NULL;
            if (*ps->p != ')') {
                ps->err = REG_EPAREN;
                return NULL;
            }
            ps->p++;
            ps->depth--;
            n = node(ps, N_GROUP);
            if (n) {
                n->a = num;
                n->kid = kid;
            }
            return n;
        }
        break;
    case '*':
    case '+':
    case '?':
        if (ps->ere) {
            ps->err = REG_BADRPT;
            return NULL;
        }
        if (c == '*') {                 /* basic: a * at the start is an ordinary character */
            ps->p++;
            n = node(ps, N_CHAR);
            if (n)
                n->a = '*';
            return n;
        }
        break;
    case '{':
        if (ps->ere && p[1] >= '0' && p[1] <= '9') {
            ps->err = REG_BADRPT;
            return NULL;
        }
        break;
    case '\\':
        c = (unsigned char)p[1];
        if (c == 0) {
            ps->err = REG_EESCAPE;
            return NULL;
        }
        if (!ps->ere && c == '(') {
            int num = ++ps->ngroups;
            Node *kid;
            ps->p += 2;
            ps->depth++;
            kid = parse_alt(ps);
            if (ps->err)
                return NULL;
            if (!(ps->p[0] == '\\' && ps->p[1] == ')')) {
                ps->err = REG_EPAREN;
                return NULL;
            }
            ps->p += 2;
            ps->depth--;
            n = node(ps, N_GROUP);
            if (n) {
                n->a = num;
                n->kid = kid;
            }
            return n;
        }
        if (!ps->ere && c == '{') {
            ps->err = REG_BADRPT;
            return NULL;
        }
        if (c >= '1' && c <= '9') {
            if (c - '0' > ps->ngroups) {
                ps->err = REG_ESUBREG;
                return NULL;
            }
            ps->p += 2;
            n = node(ps, N_BACKREF);
            if (n)
                n->a = c - '0';
            return n;
        }
        ps->p += 2;
        switch (c) {
        case '<': return node(ps, N_BOW);
        case '>': return node(ps, N_EOW);
        case 'b': return node(ps, N_WB);
        case 'B': return node(ps, N_NWB);
        case 'w':
        case 'W':
        case 's':
        case 'S': {
            int si = new_set(ps), k;
            int *set;
            if (si < 0)
                return NULL;
            set = ps->pg->sets + si * SETW;
            for (k = 0; k < 256; k++)
                if ((c == 'w' || c == 'W') ? is_word(k) : isspace(k))
                    set_add(set, k);
            if (c == 'W' || c == 'S')
                set[SETW - 1] = 1;
            n = node(ps, N_SET);
            if (n)
                n->a = si;
            return n;
        }
        }
        n = node(ps, N_CHAR);
        if (n)
            n->a = c;
        return n;
    default:
        break;
    }
    ps->p++;
    n = node(ps, N_CHAR);
    if (n)
        n->a = c;
    return n;
}

static Node *parse_cat(struct parser *ps)
{
    Node *cat = node(ps, N_CAT), **tail;
    int at_start = 1;

    if (!cat)
        return NULL;
    tail = &cat->kid;
    while (*ps->p && !at_alt(ps) && !(ps->depth > 0 && at_close(ps))) {
        Node *atom, *rep;
        int lo, hi;
        if (ps->ere && ps->p[0] == ')' && ps->depth == 0) {
            ps->err = REG_EPAREN;
            return cat;
        }
        if (!ps->ere && ps->p[0] == '\\' && ps->p[1] == ')' && ps->depth == 0) {
            ps->err = REG_EPAREN;
            return cat;
        }
        atom = parse_atom(ps, at_start);
        if (ps->err || !atom)
            return cat;
        at_start = 0;
        for (;;) {
            if (ps->p[0] == '*') {
                lo = 0;
                hi = -1;
                ps->p++;
            } else if (ps->ere && (ps->p[0] == '+' || ps->p[0] == '?')) {
                lo = ps->p[0] == '+';
                hi = ps->p[0] == '+' ? -1 : 1;
                ps->p++;
            } else if (!ps->ere && ps->p[0] == '\\' && (ps->p[1] == '+' || ps->p[1] == '?')) {
                lo = ps->p[1] == '+';
                hi = ps->p[1] == '+' ? -1 : 1;
                ps->p += 2;
            } else if (ps->ere && ps->p[0] == '{' && ps->p[1] >= '0' && ps->p[1] <= '9') {
                ps->p++;
                if (!parse_interval(ps, &lo, &hi))
                    return cat;
            } else if (!ps->ere && ps->p[0] == '\\' && ps->p[1] == '{') {
                ps->p += 2;
                if (!parse_interval(ps, &lo, &hi))
                    return cat;
            } else {
                break;
            }
            if (atom->type == N_BOL || atom->type == N_EOL) {   /* ^* : the star is an ordinary character in a basic expression */
                if (!ps->ere) {
                    ps->p -= 1;
                    break;
                }
                ps->err = REG_BADRPT;
                return cat;
            }
            rep = node(ps, N_REP);
            if (!rep)
                return cat;
            rep->a = lo;
            rep->b = hi;
            if (hi != lo)
                ps->choices++;
            rep->kid = atom;
            atom = rep;
        }
        *tail = atom;
        tail = &atom->next;
    }
    return cat;
}

static Node *parse_alt(struct parser *ps)
{
    Node *first = parse_cat(ps), *alt, **tail;

    if (ps->err || !first)
        return first;
    if (!at_alt(ps))
        return first;
    alt = node(ps, N_ALT);
    if (!alt)
        return first;
    ps->choices += 2;                   /* an alternation is a choice by itself */
    alt->kid = first;
    tail = &first->next;
    while (at_alt(ps)) {
        Node *k;
        ps->p += ps->ere ? 1 : 2;
        k = parse_cat(ps);
        if (ps->err || !k)
            return alt;
        *tail = k;
        tail = &k->next;
    }
    return alt;
}

/* ---------------------------------------------------------------- code generation */
static int emit(struct parser *ps, int op, int x, int y)
{
    struct prog *pg = ps->pg;
    if (pg->n >= MAXINST) {
        ps->err = REG_ESPACE;
        return -1;
    }
    if (pg->n == pg->cap) {
        int nc = pg->cap ? pg->cap * 2 : 64;
        Inst *ni = realloc(pg->code, (size_t)nc * sizeof(Inst));
        if (!ni) {
            ps->err = REG_ESPACE;
            return -1;
        }
        pg->code = ni;
        pg->cap = nc;
    }
    pg->code[pg->n].op = op;
    pg->code[pg->n].x = x;
    pg->code[pg->n].y = y;
    return pg->n++;
}

static void gen(struct parser *ps, Node *n)
{
    struct prog *pg = ps->pg;
    Node *k;
    int i, at, at2, lo, hi, reg, prog_at;
    int patch[260], np;

    if (ps->err || !n)
        return;
    switch (n->type) {
    case N_EMPTY:
        break;
    case N_CHAR:
        emit(ps, I_CHAR, n->a, 0);
        break;
    case N_ANY:
        emit(ps, I_ANY, 0, 0);
        break;
    case N_SET:
        emit(ps, I_SET, n->a, 0);
        break;
    case N_BOL: emit(ps, I_BOL, 0, 0); break;
    case N_EOL: emit(ps, I_EOL, 0, 0); break;
    case N_BOW: emit(ps, I_BOW, 0, 0); break;
    case N_EOW: emit(ps, I_EOW, 0, 0); break;
    case N_WB: emit(ps, I_WB, 0, 0); break;
    case N_NWB: emit(ps, I_NWB, 0, 0); break;
    case N_BACKREF:
        emit(ps, I_BACKREF, n->a, 0);
        break;
    case N_GROUP:
        emit(ps, I_SAVE, 2 * n->a, 0);
        gen(ps, n->kid);
        emit(ps, I_SAVE, 2 * n->a + 1, 0);
        break;
    case N_CAT:
        for (k = n->kid; k; k = k->next)
            gen(ps, k);
        break;
    case N_ALT:
        np = 0;
        for (k = n->kid; k; k = k->next) {
            if (k->next) {
                at = emit(ps, I_SPLIT, 0, 0);
                if (at < 0)
                    return;
                pg->code[at].x = pg->n;
                gen(ps, k);
                if (np < 255)
                    patch[np++] = emit(ps, I_JMP, 0, 0);
                else
                    ps->err = REG_ESPACE;
                if (pg->n > 0 && at >= 0)
                    pg->code[at].y = pg->n;
            } else {
                gen(ps, k);
            }
        }
        for (i = 0; i < np; i++)
            if (patch[i] >= 0)
                pg->code[patch[i]].x = pg->n;
        break;
    case N_REP:
        lo = n->a;
        hi = n->b;
        for (i = 0; i < lo; i++)
            gen(ps, n->kid);
        if (hi == -1) {
            reg = pg->nregs;
            pg->nregs += 2;                     /* the position at the start of a round, and how many rounds ended with something eaten */
            emit(ps, I_RESET, reg, 0);
            at = emit(ps, I_SPLIT, 0, 0);
            if (at < 0)
                return;
            pg->code[at].x = pg->n;
            emit(ps, I_MARK, reg, 0);
            gen(ps, n->kid);
            prog_at = emit(ps, I_PROG, reg, 0);
            emit(ps, I_JMP, at, 0);
            if (pg->n > 0) {
                pg->code[at].y = pg->n;
                if (prog_at >= 0)
                    pg->code[prog_at].y = lo > 0 ? -1 : pg->n;      /* after a mandatory copy an empty round adds nothing */
            }
        } else {
            np = 0;
            for (i = lo; i < hi; i++) {
                at2 = emit(ps, I_SPLIT, 0, 0);
                if (at2 < 0)
                    return;
                pg->code[at2].x = pg->n;
                if (np < 255)
                    patch[np++] = at2;
                gen(ps, n->kid);
                if (ps->err)
                    return;
            }
            for (i = 0; i < np; i++)
                pg->code[patch[i]].y = pg->n;
        }
        break;
    }
}

/* ---------------------------------------------------------------- the machine */
struct mach {
    int *st;
    long sp, cap;
};

static int push(struct mach *m, int a, int b, int t)
{
    if (m->sp + 3 > m->cap) {
        long nc = m->cap ? m->cap * 2 : 192;
        int *ns = realloc(m->st, (size_t)nc * sizeof(int));
        if (!ns)
            return -1;
        m->st = ns;
        m->cap = nc;
    }
    m->st[m->sp++] = a;
    m->st[m->sp++] = b;
    m->st[m->sp++] = t;
    return 0;
}

static int lower(int c, int icase)
{
    return icase ? tolower(c) : c;
}

/* 1 = matched (cap holds the groups), 0 = no match at this start, -1 = out of memory */
static int run(const struct prog *pg, const char *s, int slen, int start, int eflags, int *cap, int *regs, int *best, long *steps)
{
    struct mach m;
    int ncap = 2 * (pg->nsub + 1), pc = 0, pos = start, found = 0, i, c, rc = 0;
    const Inst *in;

    m.st = NULL;
    m.sp = m.cap = 0;
    for (i = 0; i < ncap; i++)
        cap[i] = -1;
    for (;;) {
        in = &pg->code[pc];
        if (++*steps > MAXSTEPS)
            goto done;
        switch (in->op) {
        case I_CHAR:
            if (pos < slen && lower((unsigned char)s[pos], pg->icase) == lower(in->x, pg->icase)) {
                pos++;
                pc++;
                continue;
            }
            break;
        case I_ANY:
            if (pos < slen && !(pg->newline && s[pos] == '\n')) {
                pos++;
                pc++;
                continue;
            }
            break;
        case I_SET: {
            const int *set = pg->sets + in->x * SETW;
            int neg = set[SETW - 1];
            if (pos < slen) {
                c = (unsigned char)s[pos];
                if (pg->newline && neg && c == '\n')
                    break;
                if (set_has(set, c) != neg) {
                    pos++;
                    pc++;
                    continue;
                }
            }
            break;
        }
        case I_SPLIT:
            if (push(&m, in->y, pos, 0) < 0) {
                rc = -1;
                goto done;
            }
            pc = in->x;
            continue;
        case I_JMP:
            pc = in->x;
            continue;
        case I_SAVE:
            if (push(&m, in->x, cap[in->x], 1) < 0) {
                rc = -1;
                goto done;
            }
            cap[in->x] = pos;
            pc++;
            continue;
        case I_MARK:
            if (push(&m, in->x, regs[in->x], 2) < 0) {
                rc = -1;
                goto done;
            }
            regs[in->x] = pos;
            pc++;
            continue;
        case I_PROG:
            if (regs[in->x] != pos) {
                if (push(&m, in->x + 1, regs[in->x + 1], 2) < 0) {
                    rc = -1;
                    goto done;
                }
                regs[in->x + 1]++;
                pc++;
                continue;
            }
            if (regs[in->x + 1] == 0 && in->y >= 0) {         /* an empty first round is allowed, and ends the loop (POSIX: (a*)* on "b" sets the group) */
                pc = in->y;
                continue;
            }
            break;
        case I_RESET:
            if (push(&m, in->x + 1, regs[in->x + 1], 2) < 0) {
                rc = -1;
                goto done;
            }
            regs[in->x + 1] = 0;
            pc++;
            continue;
        case I_BOL:
            if ((pos == 0 && !(eflags & REG_NOTBOL)) || (pg->newline && pos > 0 && s[pos - 1] == '\n')) {
                pc++;
                continue;
            }
            break;
        case I_EOL:
            if ((pos == slen && !(eflags & REG_NOTEOL)) || (pg->newline && pos < slen && s[pos] == '\n')) {
                pc++;
                continue;
            }
            break;
        case I_BOW:
        case I_EOW:
        case I_WB:
        case I_NWB: {
            int before = pos > 0 && is_word((unsigned char)s[pos - 1]), after = pos < slen && is_word((unsigned char)s[pos]);
            int ok = in->op == I_BOW ? (!before && after) : in->op == I_EOW ? (before && !after) : in->op == I_WB ? (before != after) : (before == after);
            if (ok) {
                pc++;
                continue;
            }
            break;
        }
        case I_BACKREF: {
            int a = cap[2 * in->x], b = cap[2 * in->x + 1], len;
            if (a >= 0 && b >= a) {
                len = b - a;
                if (pos + len <= slen) {
                    for (i = 0; i < len; i++)
                        if (lower((unsigned char)s[a + i], pg->icase) != lower((unsigned char)s[pos + i], pg->icase))
                            break;
                    if (i == len) {
                        pos += len;
                        pc++;
                        continue;
                    }
                }
            }
            break;
        }
        case I_MATCH:
            if (!pg->has_alt) {
                cap[0] = start;
                cap[1] = pos;
                found = 1;
                *best = pos;
                goto done;
            }
            if (pos > *best) {                  /* the longest wins: keep this one, look at the others */
                *best = pos;
                found = 1;
                /* the groups of the best match go to the end of cap (the caller's second half) */
                for (i = 0; i < ncap; i++)
                    cap[ncap + i] = cap[i];
                cap[ncap] = start;
                cap[ncap + 1] = pos;
            }
            break;
        }
        /* fail: back to the last choice point */
        for (;;) {
            int a, b, t;
            if (m.sp == 0)
                goto done;
            t = m.st[--m.sp];
            b = m.st[--m.sp];
            a = m.st[--m.sp];
            if (t == 1)
                cap[a] = b;
            else if (t == 2)
                regs[a] = b;
            else {
                pc = a;
                pos = b;
                break;
            }
        }
    }
done:
    free(m.st);
    if (rc < 0)
        return -1;
    return found;
}

int regcomp(regex_t *preg, const char *pattern, int cflags)
{
    struct parser ps;
    struct prog *pg = calloc(1, sizeof *pg);
    Node *tree;

    preg->__prog = NULL;
    preg->re_nsub = 0;
    preg->__cflags = cflags;
    if (!pg)
        return REG_ESPACE;
    memset(&ps, 0, sizeof ps);
    ps.p = pattern;
    ps.ere = (cflags & REG_EXTENDED) != 0;
    ps.icase = (cflags & REG_ICASE) != 0;
    ps.newline = (cflags & REG_NEWLINE) != 0;
    ps.pg = pg;
    pg->icase = ps.icase;
    pg->newline = ps.newline;
    tree = parse_alt(&ps);
    if (!ps.err && *ps.p) {
        ps.err = REG_EPAREN;                    /* a close that nothing opened */
    }
    if (!ps.err) {
        pg->nsub = ps.ngroups;
        pg->has_alt = ps.choices >= 2;      /* two or more choices: the first match found need not be the longest, so look at them all */
        emit(&ps, I_SAVE, 0, 0);
        gen(&ps, tree);
        emit(&ps, I_SAVE, 1, 0);
        emit(&ps, I_MATCH, 0, 0);
    }
    free_tree(tree);
    if (ps.err) {
        free(pg->code);
        free(pg->sets);
        free(pg);
        return ps.err;
    }
    preg->re_nsub = (size_t)pg->nsub;
    preg->__prog = pg;
    return 0;
}

int regexec(const regex_t *preg, const char *string, size_t nmatch, regmatch_t pmatch[], int eflags)
{
    const struct prog *pg = preg->__prog;
    int slen = (int)strlen(string), start, ncap, *cap, *regs, r, best, i;
    long steps = 0;
    size_t k;

    if (!pg)
        return REG_BADPAT;
    ncap = 2 * (pg->nsub + 1);
    cap = calloc((size_t)(2 * ncap), sizeof(int));
    regs = calloc((size_t)(pg->nregs + 2), sizeof(int));
    if (!cap || !regs) {
        free(cap);
        free(regs);
        return REG_ESPACE;
    }
    for (start = 0; start <= slen; start++) {
        best = -1;
        r = run(pg, string, slen, start, eflags, cap, regs, &best, &steps);
        if (r < 0) {
            free(cap);
            free(regs);
            return REG_ESPACE;
        }
        if (r > 0) {
            int *res = pg->has_alt ? cap + ncap : cap;
            if (!(preg->__cflags & REG_NOSUB))
                for (k = 0; k < nmatch; k++) {
                    if ((int)k < pg->nsub + 1) {
                        pmatch[k].rm_so = res[2 * k + 0];
                        pmatch[k].rm_eo = res[2 * k + 1];
                        if (pmatch[k].rm_so < 0 || pmatch[k].rm_eo < 0)
                            pmatch[k].rm_so = pmatch[k].rm_eo = -1;
                    } else {
                        pmatch[k].rm_so = pmatch[k].rm_eo = -1;
                    }
                }
            (void) i;
            free(cap);
            free(regs);
            return 0;
        }
        if (steps > MAXSTEPS)
            break;
    }
    free(cap);
    free(regs);
    return REG_NOMATCH;
}

size_t regerror(int errcode, const regex_t *preg, char *errbuf, size_t errbuf_size)
{
    static const char *const msg[] = {
        "Success", "No match", "Invalid regular expression", "Invalid collating element", "Invalid character class name",
        "Trailing backslash", "Invalid back reference", "Unmatched [, [^, [:, [., or [=", "Unmatched ( or \\(", "Unmatched \\{",
        "Invalid content of \\{\\}", "Invalid range end", "Out of memory", "Invalid preceding regular expression"
    };
    const char *m = (errcode >= 0 && errcode <= REG_BADRPT) ? msg[errcode] : "Unknown error";
    size_t n = strlen(m) + 1;
    (void) preg;
    if (errbuf_size > 0) {
        size_t c = n < errbuf_size ? n : errbuf_size - 1;
        memcpy(errbuf, m, c);
        errbuf[c] = 0;
    }
    return n;
}

void regfree(regex_t *preg)
{
    struct prog *pg = preg->__prog;
    if (pg) {
        free(pg->code);
        free(pg->sets);
        free(pg);
    }
    preg->__prog = NULL;
}
