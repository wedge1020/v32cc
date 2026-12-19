/* clobbers.c -- the `;@fn F clobbers=` hint for v32opt (docs/HINTS.md).
 *
 * clobbers= lists the registers (R0..R13) that a call to F may change: what F's own code writes, and what every
 * function it calls may change, closed over the whole call graph (but for noreturn functions: control never comes
 * back from those to see a register, and a longjmp lands after a setjmp, across which nothing is kept).  v32opt then keeps a value in a register the list
 * leaves out across a `call F` (promote-loops-calls) instead of in memory.  A register missing from a list is a
 * miscompile in v32opt's output, so the list is worked out from the code that is written, not from what the code
 * generator meant to write: clob_scan reads each function's text as the link writes it (inline asm and the library
 * included), clob_close joins the callees in, clob_annotate puts the result on the `;@fn` line.
 *
 * Flow-insensitive and conservative.  A register is written by an instruction that names it as destination (also
 * `pop`, and the comparisons, which leave a boolean there), and R11..R13 (CR, SR, DR) by movs / sets / cmps.  A
 * register saved and restored around its use counts as written.  A function gets no list (v32opt then assumes a
 * call to it changes everything), and neither does anything that calls it, when its code
 *   - calls or jumps through a register (a switch's jump table, recognized by its exact shape, is the exception),
 *   - jumps or calls to a label that is neither its own nor a function of the program (nor the divide helper),
 *   - writes SP or BP other than by push / pop, `mov BP, SP`, `mov SP, BP`, `iadd|isub SP, N`, or copies SP or BP
 *     into another register (setjmp does, and a stack switch of a scheduler),
 *   - contains an instruction this file does not know,
 *   - is setjmp, _setjmp, sigsetjmp or longjmp (setjmp returns twice: what was kept in a register across its call
 *     is whatever the longjmp left there). */
#include "v32cc.h"

/* -DV32CC_SMALL_LINK leaves the analysis out: no function gets a list (always safe: v32opt then assumes that a call
 * changes every register).  For a build of the link stage that runs where there is no v32opt to read the lists and
 * where code size is heap that the link does not get: v32nix builds its on-system v32ld this way (it also leaves out
 * the build-script writer, buildscript.c). */
#ifdef V32CC_SMALL_LINK
void clob_begin(Vec *funcs) { (void)funcs; }
void clob_scan_helper(const char *text) { (void)text; }
const char *clob_helper_line(void) { return NULL; }
void clob_scan(Obj *fn, const char *text) { (void)fn; (void)text; }
void clob_close(Vec *funcs) { (void)funcs; }
char *clob_annotate(Obj *fn, char *code) { (void)fn; return code; }
#else
#include <ctype.h>

#define CLOB_REGS 0x3FFFu       /* R0..R13; BP and SP are the frame, not a value a caller keeps */

enum { CLOB_NONE, CLOB_KNOWN, CLOB_UNKNOWN };

static void list_text(unsigned m, char *buf, size_t n);

/* ---- one line of assembly ---- */

typedef struct {
    char op[16];                /* lowercased mnemonic */
    char a[96], b[96];          /* operands (as written), "" when absent */
} Ins;

static int reg_num(const char *s)
{
    char c0 = (char)toupper((unsigned char)s[0]), c1 = (char)toupper((unsigned char)s[1]);
    if (c0 == 'R' && isdigit((unsigned char)s[1])) {
        char *end;
        long n = strtol(s + 1, &end, 10);
        return (!*end && n >= 0 && n <= 15) ? (int)n : -1;
    }
    if (!s[1] || s[2])
        return -1;
    if (c0 == 'C' && c1 == 'R') return 11;
    if (c0 == 'S' && c1 == 'R') return 12;
    if (c0 == 'D' && c1 == 'R') return 13;
    if (c0 == 'B' && c1 == 'P') return 14;
    if (c0 == 'S' && c1 == 'P') return 15;
    return -1;
}

static int is_label_name(const char *s)
{
    if (!*s || !(isalpha((unsigned char)*s) || *s == '_' || *s == '.'))
        return 0;
    for (; *s; s++)
        if (!(isalnum((unsigned char)*s) || *s == '_' || *s == '.'))
            return 0;
    return 1;
}

static int is_number(const char *s)
{
    char *end;
    if (*s == '-' || *s == '+')
        s++;
    if (!*s)
        return 0;
    strtol(s, &end, 0);
    return !*end;
}

static void trim_copy(char *dst, size_t n, const char *s, size_t len)
{
    while (len && isspace((unsigned char)*s))
        s++, len--;
    while (len && isspace((unsigned char)s[len - 1]))
        len--;
    if (len >= n)
        len = n - 1;
    memcpy(dst, s, len);
    dst[len] = 0;
}

/* the mnemonics, by what they do to the first operand */
static const char *const w_first[] = {
    "mov", "lea", "in", "pop",
    "ieq", "ine", "igt", "ige", "ilt", "ile", "feq", "fne", "fgt", "fge", "flt", "fle",
    "and", "or", "xor", "shl", "iadd", "isub", "imul", "idiv", "imod", "imin", "imax",
    "fadd", "fsub", "fmul", "fdiv", "fmod", "fmin", "fmax", "atan2", "pow",
    "isgn", "iabs", "fsgn", "fabs", "flr", "ceil", "round", "sin", "acos", "log",
    "cif", "cfi", "cib", "cfb", "not", "bnot", "cmps", NULL
};
static const char *const no_write[] = { "push", "out", "hlt", "wait", "ret", "nop", "movs", "sets",
                                        "jmp", "jt", "jf", "call", NULL };
static const char *const data_dir[] = { "pointer", "integer", "float", "string", "datafile", NULL };

static int in_list(const char *const *l, const char *s)
{
    for (; *l; l++)
        if (!strcmp(*l, s))
            return 1;
    return 0;
}

/* ---- the text of a function, with the link's markers resolved the way relocate_text resolves them ---- */

static void resolve_markers(Obj *fn, const char *text, Buf *out)
{
    const char *p;
    for (p = text; *p; p++) {
        const char *end;
        char kind, *body, *plus;
        Obj *o;
        if (*p != '\x01') {
            buf_putc(out, *p);
            continue;
        }
        end = strchr(p, '\x02');
        if (!end)
            return;             /* relocate_text reports it */
        kind = p[1];
        if (kind == 'H') {      /* main's v32_main_args / v32_main_envp calls (relocate_text) */
            Obj *h = link_def("v32_main_args"), *he = link_def("v32_main_envp");
            if (h && h->is_function && h->body && h->label)
                buf_printf(out, "  mov R0, 0\n  call %s\n", h->label);
            if (strchr(p + 2, ',') && strchr(strchr(p + 2, ',') + 1, ',') && he && he->is_function && he->body &&
                he->label)
                buf_printf(out, "  mov R0, 0\n  call %s\n", he->label);
            p = end;
            continue;
        }
        if (kind == 'U') {      /* a unit suffix of a local label: the same everywhere in the function */
            p = end;
            continue;
        }
        body = xstrndup(p + 2, (int)(end - p - 2));
        plus = strrchr(body, '+');
        if (plus)
            *plus = 0;
        o = link_lookup(fn->file_no, body);
        if (kind == 'F' && o && o->is_function && o->body && o->label)
            buf_puts(out, o->label);
        else if (kind == 'F')
            buf_puts(out, "?undefined");        /* --allow-undefined: nothing to know about it */
        else
            buf_puts(out, "0");                 /* data: an operand, never a register */
        xfree(body, strlen(body) + 1);
        p = end;
    }
}

/* Splits the text into labels and instructions.  Returns the number of instructions (ins may be NULL to count). */
static int parse_text(const char *t, Ins *ins, Vec *labels)
{
    int n = 0;
    while (*t) {
        const char *eol = strchr(t, '\n'), *semi, *s;
        size_t len = eol ? (size_t)(eol - t) : strlen(t);
        char line[256];
        trim_copy(line, sizeof line, t, len);
        t += len + (eol ? 1 : 0);
        if (!strncmp(line, "string", 6) && (!line[6] || isspace((unsigned char)line[6])))
            continue;           /* a ';' in the string is not a comment */
        semi = strchr(line, ';');
        if (semi)
            line[semi - line] = 0;
        s = line;
        for (;;) {              /* labels, also several on one line, also before an instruction */
            const char *c = strchr(s, ':');
            char nm[128];
            if (!c)
                break;
            trim_copy(nm, sizeof nm, s, (size_t)(c - s));
            if (!is_label_name(nm))
                break;
            if (labels && !ins)
                vec_push(labels, xstrndup(nm, (int)strlen(nm)));
            s = c + 1;
        }
        while (isspace((unsigned char)*s))
            s++;
        if (!*s || *s == '%')
            continue;
        if (ins) {
            Ins *in = &ins[n];
            const char *sp = s, *comma;
            int depth = 0;
            size_t k = 0;
            memset(in, 0, sizeof *in);
            while (*sp && !isspace((unsigned char)*sp) && k + 1 < sizeof in->op)
                in->op[k++] = (char)tolower((unsigned char)*sp++);
            while (isspace((unsigned char)*sp))
                sp++;
            for (comma = sp; *comma; comma++) {
                if (*comma == '[') depth++;
                if (*comma == ']') depth--;
                if (*comma == ',' && depth == 0)
                    break;
            }
            trim_copy(in->a, sizeof in->a, sp, (size_t)(comma - sp));
            if (*comma)
                trim_copy(in->b, sizeof in->b, comma + 1, strlen(comma + 1));
        }
        n++;
    }
    return n;
}

static int has_label(Vec *labels, const char *nm)
{
    int i;
    for (i = 0; i < labels->len; i++)
        if (!strcmp(labels->data[i], nm))
            return 1;
    return 0;
}

static Map by_label;                    /* label -> function, for the calls and jumps of the program */

void clob_begin(Vec *funcs)
{
    int i;
    Arena *sv = perm_enter();
    for (i = 0; i < funcs->len; i++) {
        Obj *f = funcs->data[i];
        f->clob_state = CLOB_NONE;
        if (f->label)
            map_put(&by_label, f->label, f);
    }
    perm_leave(sv);
}

static unsigned helper_mask;            /* __v32cc_udivmod (gen.c), scanned once */
static int helper_state;

/* What the text writes and calls.  *state: CLOB_KNOWN or CLOB_UNKNOWN; calls: the functions it calls or jumps to
 * (canonical Objs); fn may be NULL (the helper). */
static unsigned scan_text(Obj *fn, const char *text, int *state, Vec *calls)
{
    Buf b;
    Vec labels;
    Ins *ins;
    unsigned mask = 0;
    int n, i, unknown = 0, tables_ok = 1;
    char *t;
    memset(&b, 0, sizeof b);
    memset(&labels, 0, sizeof labels);
    if (fn)
        resolve_markers(fn, text, &b);
    else
        buf_puts(&b, text);
    t = buf_take(&b);
    parse_text(t, NULL, &labels);
    n = parse_text(t, NULL, NULL);
    ins = xalloc(sizeof(Ins) * (size_t)(n ? n : 1));
    parse_text(t, ins, NULL);

    /* a switch's jump table: every `pointer` in the function names one of its own labels */
    for (i = 0; i < n; i++)
        if (!strcmp(ins[i].op, "pointer") && !has_label(&labels, ins[i].a))
            tables_ok = 0;

    for (i = 0; i < n && !unknown; i++) {
        Ins *in = &ins[i];
        int ra = reg_num(in->a), rb = reg_num(in->b);
        if (in_list(data_dir, in->op))
            continue;
        if (!in_list(w_first, in->op) && !in_list(no_write, in->op)) {
            unknown = 1;                                /* an instruction we do not know */
            break;
        }
        /* SP and BP: only the frame's own moves */
        if (rb == 14 || rb == 15) {
            if (!(!strcmp(in->op, "mov") && ((ra == 14 && rb == 15) || (ra == 15 && rb == 14)))) {
                unknown = 1;
                break;
            }
        }
        if ((ra == 14 || ra == 15) && in_list(w_first, in->op) && strcmp(in->op, "pop")) {
            int ok = !strcmp(in->op, "mov") && ((ra == 14 && rb == 15) || (ra == 15 && rb == 14));
            if ((!strcmp(in->op, "iadd") || !strcmp(in->op, "isub")) && ra == 15 && is_number(in->b))
                ok = 1;
            if (!ok) {
                unknown = 1;
                break;
            }
        }
        if (!strcmp(in->op, "movs") || !strcmp(in->op, "sets") || !strcmp(in->op, "cmps"))
            mask |= (1u << 11) | (1u << 12) | (1u << 13);
        if (in_list(w_first, in->op) && ra >= 0 && ra <= 13)
            mask |= 1u << ra;
        if (!strcmp(in->op, "jmp") || !strcmp(in->op, "jt") || !strcmp(in->op, "jf") || !strcmp(in->op, "call")) {
            const char *tg = !strcmp(in->op, "jt") || !strcmp(in->op, "jf") ? in->b : in->a;
            int rt = reg_num(tg);
            if (rt >= 0) {
                /* gen.c's switch: mov Rn, TABLE / iadd Rn, Rx / mov Rn, [Rn] / jmp Rn, TABLE one of our labels */
                char ind[16];
                snprintf(ind, sizeof ind, "[R%d]", rt);
                if (!strcmp(in->op, "jmp") && tables_ok && i >= 3 &&
                    !strcmp(ins[i - 1].op, "mov") && reg_num(ins[i - 1].a) == rt && !strcmp(ins[i - 1].b, ind) &&
                    !strcmp(ins[i - 2].op, "iadd") && reg_num(ins[i - 2].a) == rt &&
                    !strcmp(ins[i - 3].op, "mov") && reg_num(ins[i - 3].a) == rt && has_label(&labels, ins[i - 3].b))
                    continue;
                unknown = 1;
                break;
            }
            if (has_label(&labels, tg))
                continue;                               /* inside the function */
            if (!strcmp(tg, "__v32cc_udivmod")) {
                if (helper_state != CLOB_KNOWN) {
                    unknown = 1;
                    break;
                }
                mask |= helper_mask;
                continue;
            }
            {
                Obj *o = fn ? map_get(&by_label, tg) : NULL;
                Arena *sv;
                if (!o || !calls) {
                    unknown = 1;                        /* not a function we can see (or --allow-undefined) */
                    break;
                }
                if (o->is_noreturn && !strcmp(in->op, "call"))
                    continue;                           /* never back: what it changes reaches no caller */
                sv = perm_enter();                      /* the list outlives the function's scratch arena */
                vec_push(calls, o);
                perm_leave(sv);
            }
        }
    }
    xfree(ins, sizeof(Ins) * (size_t)(n ? n : 1));
    for (i = 0; i < labels.len; i++)
        xfree(labels.data[i], strlen(labels.data[i]) + 1);
    xfree(labels.data, sizeof(void *) * (size_t)labels.cap);
    xfree(t, strlen(t) + 1);
    *state = unknown ? CLOB_UNKNOWN : CLOB_KNOWN;
    return mask & CLOB_REGS;
}

void clob_scan_helper(const char *text)
{
    helper_mask = scan_text(NULL, text, &helper_state, NULL);
}

/* the `;@fn` line of the helper (it has no other), or NULL */
const char *clob_helper_line(void)
{
    static char line[128];
    char list[64];
    if (helper_state != CLOB_KNOWN)
        return NULL;
    list_text(helper_mask, list, sizeof list);
    snprintf(line, sizeof line, ";@fn __v32cc_udivmod leaf escapes=none clobbers=%s\n", list);
    return line;
}

void clob_scan(Obj *fn, const char *text)
{
    fn->clob_calls.len = 0;
    if (!strcmp(fn->name, "setjmp") || !strcmp(fn->name, "_setjmp") || !strcmp(fn->name, "sigsetjmp") ||
        !strcmp(fn->name, "longjmp") || !strcmp(fn->name, "_longjmp") || !strcmp(fn->name, "siglongjmp")) {
        fn->clob_state = CLOB_UNKNOWN;
    } else {
        int st;
        fn->clob_mask = scan_text(fn, text, &st, &fn->clob_calls);
        fn->clob_state = st;
    }
}

/* Each function's list: its own writes and its callees' lists, until nothing changes (call cycles included).
 * A function that calls one with no list has none either. */
void clob_close(Vec *funcs)
{
    int changed = 1, i, j;
    while (changed) {
        changed = 0;
        for (i = 0; i < funcs->len; i++) {
            Obj *f = funcs->data[i];
            if (f->clob_state != CLOB_KNOWN)
                continue;
            for (j = 0; j < f->clob_calls.len; j++) {
                Obj *c = f->clob_calls.data[j];
                unsigned m;
                if (c->clob_state != CLOB_KNOWN) {
                    f->clob_state = CLOB_UNKNOWN;
                    changed = 1;
                    break;
                }
                m = f->clob_mask | c->clob_mask;
                if (m != f->clob_mask) {
                    f->clob_mask = m;
                    changed = 1;
                }
            }
        }
    }
}

/* "R0,R2-R4" or "none" */
static void list_text(unsigned m, char *buf, size_t n)
{
    int r = 0, first = 1;
    size_t k = 0;
    buf[0] = 0;
    if (!m) {
        snprintf(buf, n, "none");
        return;
    }
    while (r < 14) {
        int s;
        if (!((m >> r) & 1u)) {
            r++;
            continue;
        }
        s = r;
        while (r + 1 < 14 && ((m >> (r + 1)) & 1u))
            r++;
        k += (size_t)snprintf(buf + k, n - k, "%s", first ? "" : ",");
        if (s == r)
            k += (size_t)snprintf(buf + k, n - k, "R%d", s);
        else
            k += (size_t)snprintf(buf + k, n - k, "R%d-R%d", s, r);
        first = 0;
        r++;
    }
}

/* code (relocated) with ` clobbers=...` on fn's `;@fn` line, or a `;@fn LABEL clobbers=...` line before its label
 * when it has none (a library function: the library is built without hints).  Returns code itself when fn has no
 * list. */
char *clob_annotate(Obj *fn, char *code)
{
    char list[64], *p, *res;
    size_t lab = strlen(fn->label), at;
    Buf b;
    if (fn->clob_state != CLOB_KNOWN)
        return code;
    list_text(fn->clob_mask, list, sizeof list);
    memset(&b, 0, sizeof b);
    for (p = code; p; p = strchr(p, '\n')) {
        if (*p == '\n')
            p++;
        if (!strncmp(p, ";@fn ", 5) && !strncmp(p + 5, fn->label, lab) && (p[5 + lab] == ' ' || p[5 + lab] == '\n' ||
                                                                         !p[5 + lab])) {
            char *eol = strchr(p, '\n');
            at = eol ? (size_t)(eol - code) : strlen(code);
            buf_printf(&b, "%.*s clobbers=%s%s", (int)at, code, list, code + at);
            goto done;
        }
    }
    for (p = code; p; p = strchr(p, '\n')) {
        if (*p == '\n')
            p++;
        if (!strncmp(p, fn->label, lab) && p[lab] == ':') {
            at = (size_t)(p - code);
            buf_printf(&b, "%.*s;@fn %s clobbers=%s\n%s", (int)at, code, fn->label, list, code + at);
            goto done;
        }
    }
    return code;                        /* no label of its own in the text: leave it */
done:
    res = buf_take(&b);
    xfree(code, strlen(code) + 1);
    return res;
}
#endif /* V32CC_SMALL_LINK */
