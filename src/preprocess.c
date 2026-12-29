#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE 1               /* realpath: XSI, hidden by -std=c99 on glibc */
/* preprocess.c -- the C preprocessor: #include, #define (object- and
 * function-like, # and ##, variadics), conditionals, #pragma once, #error.
 *
 * Macro expansion follows the usual hide-set algorithm so that a macro is
 * never re-expanded inside its own expansion. */
#include "v32cc.h"
#include "v32build.h"
#ifndef V32CC_NO_TONE
#include "v32synth.h"         /* V32SYNTH core: .tone files (shared with v32lua, v32c++, V32BASIC, v32as) */
#endif
#include "tmx.h"
#include <time.h>
#include <ctype.h>

int opt_null_value = -1;
int opt_ll64;
int opt_malloc_tlsf;
int opt_freestanding;
int opt_hosted;

typedef struct MacroParam MacroParam;
struct MacroParam {
    MacroParam *next;
    char *name;
};

typedef struct MacroArg MacroArg;
struct MacroArg {
    MacroArg *next;
    char *name;
    int is_va_args;
    Token *tok;
    Token *expanded;
};

typedef Token *macro_handler_fn(Token *);

typedef struct Macro Macro;
struct Macro {
    char *name;
    int is_objlike;
    MacroParam *params;
    char *va_name;              /* name of the variadic parameter, or NULL */
    Token *body;
    macro_handler_fn *handler;
};

typedef struct CondIncl CondIncl;
struct CondIncl {
    CondIncl *next;
    enum { IN_THEN, IN_ELIF, IN_ELSE } ctx;
    Token *tok;
    int included;
};

static Map macros;
static CondIncl *cond_incl;
static Vec user_paths, sys_paths;
static Map pragma_once;
static Map include_guards;
static int include_depth;
static int counter_value;
static Token *base_file_tok;

static Token *preprocess2(Token *tok);
static Macro *find_macro(Token *tok);

/* ------------------------------------------------------------- streaming (VM-5)
 *
 * preprocess_stream() reads the text a line at a time and writes what it expands to as it goes, so only the macro
 * table, the include chain and the line being worked on are alive, not every token of the file and its headers.
 * The token list the usual way is a list that ends with an end token; here that token is a sentinel standing for "the
 * rest of the text, not read yet", and whoever reaches it asks for the next line (stream_fill), which turns the
 * sentinel into the line's first token in place.  Everything made for the lines read since the last flush lives in the
 * stream's arena; at the start of a line (and while skipping a conditional block) the finished output is written and
 * the arena is released.  What must outlive that (macro definitions, files, the include chain, the maps) is made with
 * perm_enter(). */
typedef struct Src Src;
struct Src {
    Src *next;
    Lexer *lx;
    char *path;                 /* normalized, for the include guard table */
    int is_include;
    int g_state;                /* include guard detection: 0 want #ifndef, 1 want #define, 2 inside, 3 closed, 4 not a guard */
    int g_depth;
    char *g_name;
};

typedef struct Stream Stream;
struct Stream {
    Src *top;
    Token *S;                   /* the sentinel: the end of the tokens read so far */
    Token perm_S;               /* the sentinel after a release (the arena's own are gone) */
    Arena arena;
    ArenaMark mark;
    void (*emit)(Token *list, void *ctx);
    void *ctx;
    int may_release;            /* the caller holds no token but the one it passed: skipping a conditional block */
};
static Stream *pp_st;

static int stream_fill(void);
/* the tokens may continue on the next line: read it if tok is the sentinel */
#define FILL(t) do { if (pp_st && (t) == pp_st->S) stream_fill(); } while (0)

/* ---------------------------------------------------------------- tokens */

static int is_hash(Token *t)
{
    return t->at_bol && t->kind == TK_PUNCT && t->len == 1 && t->loc[0] == '#';
}

static int line_has_params;             /* #embed: what follows the file name is its parameters, not extra tokens */

static Token *skip_line(Token *tok)
{
    if (line_has_params) {
        while (!tok->at_bol && tok->kind != TK_EOF)
            tok = tok->next;
        return tok;
    }
    if (tok->at_bol)
        return tok;
    warn_kind(tok, "extra-token", "extra token");
    while (!tok->at_bol && tok->kind != TK_EOF)
        tok = tok->next;
    return tok;
}

static Token *append(Token *a, Token *b)
{
    Token head, *cur = &head;
    if (!a || a->kind == TK_EOF)
        return b;
    memset(&head, 0, sizeof head);
    for (; a && a->kind != TK_EOF; a = a->next)
        cur = cur->next = copy_token(a);
    cur->next = b;
    return head.next;
}

static Token *copy_line(Token **rest, Token *tok)
{
    Token head, *cur = &head;
    memset(&head, 0, sizeof head);
    for (; !tok->at_bol && tok->kind != TK_EOF; tok = tok->next)
        cur = cur->next = copy_token(tok);
    cur->next = new_eof(tok);
    *rest = tok;
    return head.next;
}

static Token *new_str_token(const char *s, Token *origin)
{
    Buf b;
    Token *t;
    File *f;
    memset(&b, 0, sizeof b);
    buf_putc(&b, '"');
    for (; *s; s++) {
        if (*s == '"' || *s == '\\')
            buf_putc(&b, '\\');
        buf_putc(&b, *s);
    }
    buf_putc(&b, '"');
    f = new_temp_file(origin && origin->file ? origin->file->name : "<built-in>", buf_take(&b));
    t = tokenize(f);
    t->file = origin ? origin->file : f;
    t->line = origin ? origin->line : 1;
    t->col = origin ? origin->col : 1;
    return t;
}

static Token *new_num_token(long long v, Token *origin)
{
    File *f = new_temp_file("<built-in>", xformat("%lld\n", v));
    Token *t = tokenize(f);
    t->file = origin->file;
    t->line = origin->line;
    t->col = origin->col;
    return t;
}

/* -------------------------------------------------------------- hide sets */

static Hideset *new_hideset(const char *name)
{
    Hideset *h = xalloc(sizeof(Hideset));
    h->name = xstrdup(name);
    return h;
}

static Hideset *hideset_union(Hideset *a, Hideset *b)
{
    Hideset head, *cur = &head;
    memset(&head, 0, sizeof head);
    for (; a; a = a->next) {
        cur->next = new_hideset(a->name);
        cur = cur->next;
    }
    cur->next = b;
    return head.next;
}

static int hideset_contains(Hideset *h, const char *s, int len)
{
    for (; h; h = h->next)
        if ((int)strlen(h->name) == len && !strncmp(h->name, s, (size_t)len))
            return 1;
    return 0;
}

static Hideset *hideset_intersection(Hideset *a, Hideset *b)
{
    Hideset head, *cur = &head;
    memset(&head, 0, sizeof head);
    for (; a; a = a->next)
        if (hideset_contains(b, a->name, (int)strlen(a->name))) {
            cur->next = new_hideset(a->name);
            cur = cur->next;
        }
    return head.next;
}

static Token *add_hideset(Token *tok, Hideset *hs)
{
    Token head, *cur = &head;
    memset(&head, 0, sizeof head);
    for (; tok && tok->kind != TK_EOF; tok = tok->next) {
        Token *t = copy_token(tok);
        t->hideset = hideset_union(t->hideset, hs);
        cur = cur->next = t;
    }
    cur->next = tok;
    return head.next;
}

/* ----------------------------------------------------------------- macros */

static Macro *predef_find(const char *loc, int len);
static int npredef;

static Macro *find_macro(Token *tok)
{
    Macro *m;
    if (tok->kind != TK_IDENT)
        return NULL;
    m = map_get_n(&macros, tok->loc, tok->len);
    if (!m && npredef)
        m = predef_find(tok->loc, tok->len);
    return m;
}

static Macro *add_macro(const char *name, int is_objlike, Token *body)
{
    Arena *sv = perm_enter();
    Macro *m = xalloc(sizeof(Macro));
    m->name = xstrdup(name);
    m->is_objlike = is_objlike;
    m->body = body;
    map_put(&macros, m->name, m);           /* the key is the macro's own copy of the name */
    perm_leave(sv);
    return m;
}

/* the rest of a #define line, as tokens that last (the line's own are released): copies, with the text of strings */
static Token *copy_line_perm(Token **rest, Token *tok)
{
    Arena *sv = perm_enter();
    Token head, *cur = &head;
    memset(&head, 0, sizeof head);
    for (; !tok->at_bol && tok->kind != TK_EOF; tok = tok->next) {
        Token *c = copy_token(tok);
        if (c->sdata) {
            c->sdata = xalloc(sizeof(int) * (size_t)(c->slen + 1));
            memcpy(c->sdata, tok->sdata, sizeof(int) * (size_t)tok->slen);
        }
        cur = cur->next = c;
    }
    cur->next = new_eof(tok);
    perm_leave(sv);
    *rest = tok;
    return head.next;
}

static void predef_forget(const char *name, int len);

static void undef_macro(const char *name)
{
    predef_forget(name, (int)strlen(name));
    map_delete(&macros, name);
}

static MacroParam *read_macro_params(Token **rest, Token *tok, char **va_name)
{
    MacroParam head, *cur = &head;
    memset(&head, 0, sizeof head);
    while (!tok_equal(tok, ")")) {
        MacroParam *p;
        if (cur != &head)
            tok = tok_skip(tok, ",");
        if (tok_equal(tok, "...")) {
            *va_name = "__VA_ARGS__";
            *rest = tok_skip(tok->next, ")");
            return head.next;
        }
        if (tok->kind != TK_IDENT)
            fatal_tok(tok, "expected an identifier in macro parameter list");
        if (tok->next && tok_equal(tok->next, "...")) {
            *va_name = tok_str(tok);
            *rest = tok_skip(tok->next->next, ")");
            return head.next;
        }
        p = xalloc(sizeof(MacroParam));
        p->name = tok_str(tok);
        cur = cur->next = p;
        tok = tok->next;
    }
    *rest = tok->next;
    return head.next;
}

static void read_macro_definition(Token **rest, Token *tok)
{
    char *name;
    Macro *m;
    if (tok->kind != TK_IDENT)
        fatal_tok(tok, "macro name must be an identifier");
    name = tok_str(tok);
    tok = tok->next;
    if (!tok->has_space && tok_equal(tok, "(")) {
        char *va_name = NULL;
        Arena *sv = perm_enter();
        MacroParam *params = read_macro_params(&tok, tok->next, &va_name);
        perm_leave(sv);
        m = add_macro(name, 0, copy_line_perm(rest, tok));
        m->params = params;
        m->va_name = va_name;
    } else {
        add_macro(name, 1, copy_line_perm(rest, tok));
    }
}

static MacroArg *read_macro_arg_one(Token **rest, Token *tok, int read_rest)
{
    Token head, *cur = &head;
    MacroArg *arg;
    int level = 0;
    memset(&head, 0, sizeof head);
    for (;;) {
        FILL(tok);
        if (level == 0 && tok_equal(tok, ")"))
            break;
        if (level == 0 && !read_rest && tok_equal(tok, ","))
            break;
        if (tok->kind == TK_EOF)
            fatal_tok(tok, "unterminated macro invocation");
        if (tok_equal(tok, "("))
            level++;
        else if (tok_equal(tok, ")"))
            level--;
        cur = cur->next = copy_token(tok);
        tok = tok->next;
    }
    cur->next = new_eof(tok);
    arg = xalloc(sizeof(MacroArg));
    arg->tok = head.next;
    *rest = tok;
    return arg;
}

static MacroArg *read_macro_args(Token **rest, Token *tok, MacroParam *params, char *va_name)
{
    Token *start = tok;
    MacroArg head, *cur = &head;
    MacroParam *pp = params;
    memset(&head, 0, sizeof head);
    tok = tok->next->next;      /* skip name and '(' */
    FILL(tok);
    for (; pp; pp = pp->next) {
        if (cur != &head) {
            tok = tok_skip(tok, ",");
            FILL(tok);
        }
        cur = cur->next = read_macro_arg_one(&tok, tok, 0);
        cur->name = pp->name;
    }
    if (va_name) {
        MacroArg *arg;
        if (tok_equal(tok, ")")) {
            arg = xalloc(sizeof(MacroArg));
            arg->tok = new_eof(tok);
        } else {
            if (pp != params || cur != &head) {
                tok = tok_skip(tok, ",");
                FILL(tok);
            }
            arg = read_macro_arg_one(&tok, tok, 1);
        }
        arg->name = va_name;
        arg->is_va_args = 1;
        cur = cur->next = arg;
    } else if (pp == NULL && !tok_equal(tok, ")")) {
        fatal_tok(start, "too many arguments");
    }
    tok_skip(tok, ")");
    *rest = tok;
    return head.next;
}

static MacroArg *find_arg(MacroArg *args, Token *tok)
{
    MacroArg *a;
    if (tok->kind != TK_IDENT)
        return NULL;
    for (a = args; a; a = a->next)
        if ((int)strlen(a->name) == tok->len && !strncmp(a->name, tok->loc, (size_t)tok->len))
            return a;
    return NULL;
}

static char *join_tokens(Token *tok, Token *end)
{
    Buf b;
    Token *t;
    memset(&b, 0, sizeof b);
    for (t = tok; t != end && t->kind != TK_EOF; t = t->next) {
        if (t != tok && t->has_space)
            buf_putc(&b, ' ');
        buf_puts(&b, tok_str(t));
    }
    return buf_take(&b);
}

static Token *stringize(Token *hash, Token *arg)
{
    return new_str_token(join_tokens(arg, NULL), hash);
}

static Token *paste(Token *lhs, Token *rhs)
{
    char *s = xformat("%.*s%.*s", lhs->len, lhs->loc, rhs->len, rhs->loc);
    File *f = new_temp_file(lhs->file ? lhs->file->name : "<built-in>", xformat("%s\n", s));
    Token *t = tokenize(f);
    if (t->next->kind != TK_EOF)
        error_tok(lhs, "pasting forms '%s', an invalid token", s);
    t->file = lhs->file;
    t->line = lhs->line;
    t->col = lhs->col;
    t->has_space = lhs->has_space;
    t->at_bol = lhs->at_bol;
    t->hideset = lhs->hideset;
    t->origin = lhs->origin;
    t->next = NULL;
    return t;
}

static Token *subst(Token *tok, MacroArg *args)
{
    Token head, *cur = &head;
    memset(&head, 0, sizeof head);

    while (tok->kind != TK_EOF) {
        MacroArg *arg;

        /* __VA_OPT__ ( tokens ): the tokens when the variable arguments are not empty, else nothing (C23) */
        if (tok->kind == TK_IDENT && tok_equal(tok, "__VA_OPT__") && tok_equal(tok->next, "(")) {
            Token *t = tok->next->next, *inner_head = NULL, *ic = NULL;
            int depth = 1, present = 0;
            MacroArg *va;
            for (va = args; va; va = va->next)
                if (va->is_va_args && va->tok->kind != TK_EOF)
                    present = 1;
            for (; t->kind != TK_EOF; t = t->next) {
                Token *c;
                if (tok_equal(t, "("))
                    depth++;
                else if (tok_equal(t, ")") && --depth == 0)
                    break;
                c = copy_token(t);
                if (ic)
                    ic = ic->next = c;
                else
                    inner_head = ic = c;
            }
            if (t->kind == TK_EOF)
                fatal_tok(tok, "unterminated __VA_OPT__");
            if (present && inner_head) {
                Token *r;
                ic->next = new_eof(t);
                r = subst(inner_head, args);
                for (; r->kind != TK_EOF; r = r->next)
                    cur = cur->next = copy_token(r);
            }
            tok = t->next;
            continue;
        }

        /* "#" param */
        if (tok_equal(tok, "#") && (arg = find_arg(args, tok->next)) != NULL) {
            cur = cur->next = stringize(tok, arg->tok);
            tok = tok->next->next;
            continue;
        }

        /* GNU:  , ## __VA_ARGS__  */
        if (tok_equal(tok, ",") && tok_equal(tok->next, "##")) {
            MacroArg *va = find_arg(args, tok->next->next);
            if (va && va->is_va_args) {
                if (va->tok->kind == TK_EOF) {
                    tok = tok->next->next->next;
                } else {
                    cur = cur->next = copy_token(tok);
                    tok = tok->next->next;
                }
                continue;
            }
        }

        /* lhs ## rhs */
        if (tok_equal(tok, "##")) {
            Token *rhs = tok->next;
            if (cur == &head)
                fatal_tok(tok, "'##' cannot appear at start of macro expansion");
            if (rhs->kind == TK_EOF)
                fatal_tok(tok, "'##' cannot appear at end of macro expansion");
            arg = find_arg(args, rhs);
            if (arg) {
                if (arg->tok->kind != TK_EOF) {
                    Token *t;
                    *cur = *paste(cur, arg->tok);
                    for (t = arg->tok->next; t->kind != TK_EOF; t = t->next)
                        cur = cur->next = copy_token(t);
                }
                tok = tok->next->next;
                continue;
            }
            *cur = *paste(cur, rhs);
            tok = tok->next->next;
            continue;
        }

        arg = find_arg(args, tok);

        /* param ## ... : use the argument unexpanded */
        if (arg && tok_equal(tok->next, "##")) {
            Token *rhs = tok->next->next;
            if (arg->tok->kind == TK_EOF) {
                MacroArg *arg2 = find_arg(args, rhs);
                if (arg2) {
                    Token *t;
                    for (t = arg2->tok; t->kind != TK_EOF; t = t->next)
                        cur = cur->next = copy_token(t);
                } else {
                    cur = cur->next = copy_token(rhs);
                }
                tok = rhs->next;
                continue;
            }
            {
                Token *t;
                for (t = arg->tok; t->kind != TK_EOF; t = t->next)
                    cur = cur->next = copy_token(t);
            }
            tok = tok->next;
            continue;
        }

        /* plain parameter: use the fully expanded argument */
        if (arg) {
            Token *t;
            if (!arg->expanded)
                arg->expanded = preprocess2(arg->tok);
            for (t = arg->expanded; t->kind != TK_EOF; t = t->next) {
                cur = cur->next = copy_token(t);
                cur->has_space = t->has_space;
            }
            if (cur != &head && arg->expanded->kind != TK_EOF)
                head.next->has_space = head.next->has_space;
            tok = tok->next;
            continue;
        }

        cur = cur->next = copy_token(tok);
        tok = tok->next;
    }
    cur->next = tok;
    return head.next;
}

static int expand_macro1(Token **rest, Token *tok)
{
    Macro *m;
    Hideset *hs;
    Token *body, *t;

    if (hideset_contains(tok->hideset, tok->loc, tok->len))
        return 0;
    m = find_macro(tok);
    if (!m)
        return 0;

    if (m->handler) {
        Token *r = m->handler(tok);
        r->next = tok->next;
        r->at_bol = tok->at_bol;
        r->has_space = tok->has_space;
        *rest = r;
        return 1;
    }

    if (m->is_objlike) {
        Token *mb = m->body;
        Token *pt;
        for (pt = mb; pt->kind != TK_EOF; pt = pt->next)
            if (tok_equal(pt, "##")) {          /* a ## in an object-like macro pastes too: #define hash_hash # ## # */
                mb = subst(mb, NULL);
                break;
            }
        hs = hideset_union(tok->hideset, new_hideset(m->name));
        body = add_hideset(mb, hs);
        for (t = body; t->kind != TK_EOF; t = t->next)
            t->origin = tok;
        *rest = append(body, tok->next);
        (*rest)->at_bol = tok->at_bol;
        (*rest)->has_space = tok->has_space;
        return 1;
    }

    /* function-like: only an invocation when followed by '(' (which may be on the next line) */
    FILL(tok->next);
    if (!tok_equal(tok->next, "("))
        return 0;
    {
        Token *macro_token = tok;
        MacroArg *args = read_macro_args(&tok, tok, m->params, m->va_name);
        Token *rparen = tok;
        hs = hideset_intersection(macro_token->hideset, rparen->hideset);
        hs = hideset_union(hs, new_hideset(m->name));
        body = subst(m->body, args);
        body = add_hideset(body, hs);
        for (t = body; t->kind != TK_EOF; t = t->next)
            t->origin = macro_token;
        *rest = append(body, tok->next);
        (*rest)->at_bol = macro_token->at_bol;
        (*rest)->has_space = macro_token->has_space;
    }
    return 1;
}

/* The arguments of a macro are expanded by runs of the preprocessor of their own, which would take a pending loop pragma
 * for themselves; it waits for the first token of the expansion instead (`#pragma unroll 4` before `FOREACH(i, 8)`). */
static int expand_macro(Token **rest, Token *tok)
{
    long long sv = loop_pending;
    int r;
    if (!sv)
        return expand_macro1(rest, tok);
    loop_pending = 0;
    r = expand_macro1(rest, tok);
    loop_pending = sv;
    return r;
}

/* ----------------------------------------------------------------- #if */

typedef struct {
    Token *tok;
} PP;

/* A value in #if: intmax_t, or uintmax_t when either operand of the operation was unsigned (C99 6.10.1) */
typedef struct {
    long long v;
    int u;
} PV;

static PV pv_make(long long v, int u)
{
    PV r;
    r.v = v;
    r.u = u;
    return r;
}

static PV pp_cond(Token **rest, Token *tok);

static PV pp_primary(Token **rest, Token *tok)
{
    if (tok_equal(tok, "(")) {
        PV v = pp_cond(&tok, tok->next);
        *rest = tok_skip(tok, ")");
        return v;
    }
    if (tok->kind == TK_NUM || tok->kind == TK_PPNUM) {
        /* parse an integer (suffixes ignored) */
        char *s = tok_str(tok);
        char *end;
        unsigned long long v;
        int u = 0;
        if (tok->kind == TK_NUM) {
            *rest = tok->next;
            return pv_make(tok->ival, tok->ty && tok->ty->kind == TY_INT && tok->ty->is_unsigned);
        }
        {
            char *w = s, *r;                    /* digit separators */
            for (r = s; *r; r++)
                if (*r != '\'')
                    *w++ = *r;
            *w = 0;
        }
        v = strtoull(s, &end, 0);
        if (s[0] == '0' && (s[1] == 'b' || s[1] == 'B'))
            v = strtoull(s + 2, &end, 2);
        while (*end == 'u' || *end == 'U' || *end == 'l' || *end == 'L') {
            if (*end == 'u' || *end == 'U')
                u = 1;
            end++;
        }
        if (*end)
            error_tok(tok, "invalid number in #if expression");
        if (v > 0x7FFFFFFFFFFFFFFFull)
            u = 1;
        *rest = tok->next;
        return pv_make((long long)v, u);
    }
    if (tok->kind == TK_IDENT || tok->kind == TK_KEYWORD) {
        *rest = tok->next;
        return pv_make(0, 0);
    }
    fatal_tok(tok, "invalid expression in preprocessor condition");
    return pv_make(0, 0);
}

static PV pp_unary(Token **rest, Token *tok)
{
    PV a;
    if (tok_equal(tok, "+"))
        return pp_unary(rest, tok->next);
    if (tok_equal(tok, "-")) {
        a = pp_unary(rest, tok->next);
        return pv_make((long long)(0ull - (unsigned long long)a.v), a.u);
    }
    if (tok_equal(tok, "!")) {
        a = pp_unary(rest, tok->next);
        return pv_make(!a.v, 0);
    }
    if (tok_equal(tok, "~")) {
        a = pp_unary(rest, tok->next);
        return pv_make(~a.v, a.u);
    }
    return pp_primary(rest, tok);
}

static int pp_prec(Token *t)
{
    static const struct { const char *op; int prec; } ops[] = {
        {"*", 10}, {"/", 10}, {"%", 10}, {"+", 9}, {"-", 9}, {"<<", 8}, {">>", 8},
        {"<", 7}, {"<=", 7}, {">", 7}, {">=", 7}, {"==", 6}, {"!=", 6}, {"&", 5},
        {"^", 4}, {"|", 3}, {"&&", 2}, {"||", 1}, {NULL, 0}
    };
    int i;
    if (t->kind != TK_PUNCT)
        return 0;
    for (i = 0; ops[i].op; i++)
        if (tok_equal(t, ops[i].op))
            return ops[i].prec;
    return 0;
}

static PV pp_binary(Token **rest, Token *tok, int minprec)
{
    PV lhs = pp_unary(&tok, tok);
    for (;;) {
        int prec = pp_prec(tok);
        Token *op = tok;
        PV rhs;
        int u;
        unsigned long long x, y;
        if (prec == 0 || prec < minprec)
            break;
        rhs = pp_binary(&tok, tok->next, prec + 1);
        u = lhs.u || rhs.u;
        x = (unsigned long long)lhs.v;
        y = (unsigned long long)rhs.v;
        if (tok_equal(op, "*")) lhs = pv_make((long long)(x * y), u);
        else if (tok_equal(op, "/")) {
            if (!rhs.v) fatal_tok(op, "division by zero in #if");
            lhs = u ? pv_make((long long)(x / y), 1) : pv_make(lhs.v / rhs.v, 0);
        } else if (tok_equal(op, "%")) {
            if (!rhs.v) fatal_tok(op, "division by zero in #if");
            lhs = u ? pv_make((long long)(x % y), 1) : pv_make(lhs.v % rhs.v, 0);
        }
        else if (tok_equal(op, "+")) lhs = pv_make((long long)(x + y), u);
        else if (tok_equal(op, "-")) lhs = pv_make((long long)(x - y), u);
        else if (tok_equal(op, "<<")) lhs = pv_make((long long)(x << (rhs.v & 63)), lhs.u);
        else if (tok_equal(op, ">>")) lhs = lhs.u ? pv_make((long long)(x >> (rhs.v & 63)), 1) : pv_make(lhs.v >> (rhs.v & 63), 0);
        else if (tok_equal(op, "<")) lhs = pv_make(u ? x < y : lhs.v < rhs.v, 0);
        else if (tok_equal(op, "<=")) lhs = pv_make(u ? x <= y : lhs.v <= rhs.v, 0);
        else if (tok_equal(op, ">")) lhs = pv_make(u ? x > y : lhs.v > rhs.v, 0);
        else if (tok_equal(op, ">=")) lhs = pv_make(u ? x >= y : lhs.v >= rhs.v, 0);
        else if (tok_equal(op, "==")) lhs = pv_make(lhs.v == rhs.v, 0);
        else if (tok_equal(op, "!=")) lhs = pv_make(lhs.v != rhs.v, 0);
        else if (tok_equal(op, "&")) lhs = pv_make(lhs.v & rhs.v, u);
        else if (tok_equal(op, "^")) lhs = pv_make(lhs.v ^ rhs.v, u);
        else if (tok_equal(op, "|")) lhs = pv_make(lhs.v | rhs.v, u);
        else if (tok_equal(op, "&&")) lhs = pv_make(lhs.v && rhs.v, 0);
        else if (tok_equal(op, "||")) lhs = pv_make(lhs.v || rhs.v, 0);
    }
    *rest = tok;
    return lhs;
}

static PV pp_cond(Token **rest, Token *tok)
{
    PV c = pp_binary(&tok, tok, 1);
    if (tok_equal(tok, "?")) {
        PV a = pp_cond(&tok, tok->next);
        PV b;
        tok = tok_skip(tok, ":");
        b = pp_cond(&tok, tok);
        *rest = tok;
        return pv_make(c.v ? a.v : b.v, a.u || b.u);
    }
    *rest = tok;
    return c;
}

static int include_exists(const char *name, int quoted, File *from);

/* __has_c_attribute / __has_attribute: 0 when the attribute is not known; the C23 version number for a standard
 * attribute, 1 for the others the compiler accepts (docs: the same names as __attribute__ takes) */
static long long attribute_value(Token *pfx, Token *name, int c23)
{
    static const struct { const char *name; long v; } std[] = {
        {"deprecated", 201904L}, {"fallthrough", 201910L}, {"maybe_unused", 201904L}, {"nodiscard", 202003L},
        {"noreturn", 202202L}, {"_Noreturn", 202202L}, {"unsequenced", 202207L}, {"reproducible", 202207L}, {NULL, 0}
    };
    static const char *gnu[] = {
        "naked", "noinline", "no_yield", "used", "noreturn", "always_inline", "hot", "cold", "address", "unused", "const",
        "pure", "deprecated", "format", "format_arg", "nonnull", "malloc", "fallthrough", "visibility", "warn_unused_result",
        "aligned", "packed", "nothrow", "leaf", "returns_nonnull", "optimize", "artificial", "gnu_inline", "flatten",
        "noclone", "may_alias", "externally_visible", NULL
    };
    const char *p = name->loc;
    int len = name->len, i;
    if (len > 4 && p[0] == '_' && p[1] == '_' && p[len - 1] == '_' && p[len - 2] == '_') {
        p += 2;
        len -= 4;
    }
    if (pfx) {
        int pl = pfx->len;
        const char *pp = pfx->loc;
        if (pl > 4 && pp[0] == '_' && pp[1] == '_' && pp[pl - 1] == '_' && pp[pl - 2] == '_') {
            pp += 2;
            pl -= 4;
        }
        if (!((pl == 3 && !strncmp(pp, "gnu", 3)) || (pl == 5 && !strncmp(pp, "v32cc", 5))))
            return 0;
    } else if (c23) {
        for (i = 0; std[i].name; i++)
            if ((int)strlen(std[i].name) == len && !strncmp(std[i].name, p, (size_t)len))
                return std[i].v;
        return 0;
    }
    for (i = 0; gnu[i]; i++)
        if ((int)strlen(gnu[i]) == len && !strncmp(gnu[i], p, (size_t)len))
            return 1;
    if (!pfx && !c23)
        for (i = 0; std[i].name; i++)
            if ((int)strlen(std[i].name) == len && !strncmp(std[i].name, p, (size_t)len))
                return 1;
    return 0;
}

static long long eval_const_expr(Token **rest, Token *tok)
{
    Token *start = tok;
    Token *expr = copy_line(rest, tok->next);
    Token head, *cur = &head;
    Token *t;
    long long v;
    memset(&head, 0, sizeof head);

    /* replace  defined X / defined(X) / __has_include("x") */
    for (t = expr; t->kind != TK_EOF;) {
        if (tok_equal(t, "defined")) {
            Token *start2 = t;
            int has_paren = tok_consume(&t, t->next, "(");
            Token *name = t;
            if (name->kind != TK_IDENT && name->kind != TK_KEYWORD)
                fatal_tok(name, "macro name must be an identifier");
            t = name->next;
            if (has_paren)
                t = tok_skip(t, ")");
            cur = cur->next = new_num_token(find_macro(name) != NULL, start2);
            continue;
        }
        if (tok_equal(t, "__has_c_attribute") || tok_equal(t, "__has_attribute") || tok_equal(t, "__has_cpp_attribute")) {
            Token *start2 = t;
            Token *an, *pfx = NULL;
            t = tok_skip(t->next, "(");
            an = t;
            if (an->kind != TK_IDENT && an->kind != TK_KEYWORD)
                fatal_tok(an, "expected an attribute name");
            t = an->next;
            if (tok_equal(t, ":") && tok_equal(t->next, ":")) {
                pfx = an;
                an = t->next->next;
                t = an->next;
            }
            t = tok_skip(t, ")");
            cur = cur->next = new_num_token(attribute_value(pfx, an, tok_equal(start2, "__has_c_attribute")), start2);
            continue;
        }
        if (tok_equal(t, "__has_include") || tok_equal(t, "__has_include_next")) {
            Token *start2 = t;
            int quoted = 0;
            char *fname = NULL;
            t = tok_skip(t->next, "(");
            if (t->kind == TK_STR) {
                fname = xstrndup(t->loc + 1, t->len - 2);
                quoted = 1;
                t = t->next;
            } else if (tok_equal(t, "<")) {
                Token *e = t->next;
                Buf b;
                memset(&b, 0, sizeof b);
                for (; !tok_equal(e, ">") && e->kind != TK_EOF; e = e->next)
                    buf_puts(&b, tok_str(e));
                fname = buf_take(&b);
                t = e->next;
            } else {
                fatal_tok(t, "expected a file name");
            }
            t = tok_skip(t, ")");
            cur = cur->next = new_num_token(include_exists(fname, quoted, start2->file), start2);
            continue;
        }
        cur = cur->next = t;
        t = t->next;
        cur->next = NULL;
    }
    cur->next = new_eof(start);

    expr = preprocess2(head.next);
    if (expr->kind == TK_EOF)
        fatal_tok(start, "no expression in #if");
    {
        Token *r;
        v = pp_cond(&r, expr).v;
        if (r->kind != TK_EOF)
            error_tok(r, "extra token in #if expression");
    }
    return v;
}

/* --------------------------------------------------------------- includes */

static CondIncl *push_cond(Token *tok, int included)
{
    Arena *sv = perm_enter();
    CondIncl *ci = xalloc(sizeof(CondIncl));
    ci->next = cond_incl;
    ci->ctx = IN_THEN;
    ci->tok = pp_st ? copy_token(tok) : tok;        /* for "unterminated conditional directive" at the end */
    ci->included = included;
    cond_incl = ci;
    perm_leave(sv);
    return ci;
}

/* Skipping a conditional block: tok is the sentinel when the block goes on on the next line (nothing is kept of the
 * lines skipped, so the arena goes back too when the caller said it holds nothing else). */
static int skip_more(Token **tokp)
{
    Stream *st = pp_st;
    if (!st || *tokp != st->S)
        return 0;
    if (st->may_release) {
        arena_release(&st->arena, st->mark);
        memset(&st->perm_S, 0, sizeof st->perm_S);
        st->perm_S.kind = TK_EOF;
        st->S = &st->perm_S;
        *tokp = st->S;
    }
    return stream_fill();
}

static Token *skip_cond_incl2(Token *tok)
{
    while (tok->kind != TK_EOF || skip_more(&tok)) {
        if (is_hash(tok) &&
            (tok_equal(tok->next, "if") || tok_equal(tok->next, "ifdef") ||
             tok_equal(tok->next, "ifndef"))) {
            tok = skip_cond_incl2(tok->next->next);
            continue;
        }
        if (is_hash(tok) && tok_equal(tok->next, "endif"))
            return tok->next->next;
        tok = tok->next;
    }
    return tok;
}

static Token *skip_cond_incl(Token *tok)
{
    while (tok->kind != TK_EOF || skip_more(&tok)) {
        if (is_hash(tok) &&
            (tok_equal(tok->next, "if") || tok_equal(tok->next, "ifdef") ||
             tok_equal(tok->next, "ifndef"))) {
            tok = skip_cond_incl2(tok->next->next);
            continue;
        }
        if (is_hash(tok) &&
            (tok_equal(tok->next, "elif") || tok_equal(tok->next, "else") ||
             tok_equal(tok->next, "endif")))
            break;
        tok = tok->next;
    }
    return tok;
}

void cpp_add_include_path(const char *dir, int system)
{
    vec_push(system ? &sys_paths : &user_paths, xstrdup(dir));
}

static char *fix_slashes(const char *s)
{
    char *r = xstrdup(s);
    char *p;
    for (p = r; *p; p++)
        if (*p == '\\')
            *p = '/';
    return r;
}

/* Does *p name a file?  In the stock dialect also when only the case differs (path_case_fold); *p is then the real name. */
static int found_as(char **p)
{
    char *f;
    if (file_exists(*p))
        return 1;
    if (!opt_stock_dialect || !(f = path_case_fold(*p)))
        return 0;
    *p = f;
    return 1;
}

static char *search_include(const char *name_in, int quoted, File *from, int *found_in_sys)
{
    char *name = fix_slashes(name_in);
    int i;
    if (found_in_sys)
        *found_in_sys = 0;
    if (name[0] == '/')
        return found_as(&name) ? path_normalize(name) : NULL;
    if (quoted && from) {
        char *dir = path_dir(from->name);
        char *p = path_join(dir, name);
        if (found_as(&p))
            return path_normalize(p);
    }
    for (i = 0; i < user_paths.len; i++) {
        char *p = path_join((char *)user_paths.data[i], name);
        if (found_as(&p))
            return path_normalize(p);
    }
    for (i = 0; i < sys_paths.len; i++) {
        char *p = path_join((char *)sys_paths.data[i], name);
        if (found_as(&p)) {
            if (found_in_sys)
                *found_in_sys = 1;
            return path_normalize(p);
        }
    }
    return NULL;
}

/* Where `embedded` and `#embed` find their file (docs/TOOLS.md): an absolute name as given; the directory of the file holding
 * the directive; each -I directory; the compiler's current directory last.  `#embed <f>` looks in the -I directories only.
 * Returns an absolute normalized path, or NULL after listing every directory tried in *searched (a Vec of char *). */
char *cpp_find_data_file(const char *name_in, int quoted, const char *from, Vec *searched)
{
    char *name = fix_slashes(name_in);
    int i;
    if (name[0] == '/') {
        vec_push(searched, xstrdup("/"));
        return found_as(&name) ? path_normalize(name) : NULL;
    }
    if (quoted && from) {
        char *dir = path_dir(from);
        char *p = path_join(dir, name);
        vec_push(searched, dir);
        if (found_as(&p))
            return path_absolute(p);
    }
    for (i = 0; i < user_paths.len; i++) {
        char *p = path_join((char *)user_paths.data[i], name);
        vec_push(searched, user_paths.data[i]);
        if (found_as(&p))
            return path_absolute(p);
    }
    if (!quoted)
        return NULL;
    for (i = 0; i < sys_paths.len; i++) {
        char *p = path_join((char *)sys_paths.data[i], name);
        vec_push(searched, sys_paths.data[i]);
        if (found_as(&p))
            return path_absolute(p);
    }
    vec_push(searched, xstrdup("."));
    return found_as(&name) ? path_absolute(name) : NULL;
}

int cpp_in_system_dir(const char *path)
{
    char *abs = path_absolute(path);
    int i;
    for (i = 0; i < sys_paths.len; i++) {
        char *d = path_absolute((char *)sys_paths.data[i]);
        size_t n = strlen(d);
        if (!strncmp(abs, d, n) && (abs[n] == '/' || !abs[n]))
            return 1;
    }
    return 0;
}

/* "a, b and c" for the error that names the directories searched */
char *cpp_dir_list(Vec *dirs)
{
    Buf b;
    int i;
    memset(&b, 0, sizeof b);
    for (i = 0; i < dirs->len; i++) {
        if (i)
            buf_puts(&b, ", ");
        buf_printf(&b, "'%s'", (char *)dirs->data[i]);
    }
    return buf_take(&b);
}

static int include_exists(const char *name, int quoted, File *from)
{
    return search_include(name, quoted, from, NULL) != NULL;
}

static char *read_include_filename(Token **rest, Token *tok, int *is_quoted)
{
    if (tok->kind == TK_STR) {
        /* raw text between the quotes: no escape processing */
        if (tok->len < 2)                       /* unterminated: `#include "` */
            fatal_tok(tok, "expected a filename");
        *is_quoted = 1;
        *rest = skip_line(tok->next);
        return xstrndup(tok->loc + 1, tok->len - 2);
    }
    if (tok_equal(tok, "<")) {
        Token *end = tok->next;
        Buf b;
        memset(&b, 0, sizeof b);
        for (; !tok_equal(end, ">"); end = end->next)
            if (end->at_bol || end->kind == TK_EOF)
                fatal_tok(tok, "expected '>'");
        {
            Token *t;
            for (t = tok->next; t != end; t = t->next) {
                if (t != tok->next && t->has_space)
                    buf_putc(&b, ' ');
                buf_puts(&b, tok_str(t));
            }
        }
        *is_quoted = 0;
        *rest = skip_line(end->next);
        return buf_take(&b);
    }
    if (tok->kind == TK_IDENT) {
        Token *line = copy_line(rest, tok);
        Token *expanded = preprocess2(line);
        return read_include_filename(&line, expanded, is_quoted);
    }
    fatal_tok(tok, "expected a filename");
    return NULL;
}

/* does the file consist of one include-guarded block?  returns the guard macro */
static char *detect_include_guard(Token *tok)
{
    Token *start = tok;
    char *name;
    int n = 0;
    if (!is_hash(tok) || !tok_equal(tok->next, "ifndef"))
        return NULL;
    tok = tok->next->next;
    if (tok->kind != TK_IDENT)
        return NULL;
    name = tok_str(tok);
    tok = tok->next;
    if (!is_hash(tok) || !tok_equal(tok->next, "define") || !tok_equal(tok->next->next, name))
        return NULL;
    /* find the matching #endif and require EOF right after it */
    while (tok->kind != TK_EOF) {
        if (is_hash(tok)) {
            if (tok_equal(tok->next, "if") || tok_equal(tok->next, "ifdef") ||
                tok_equal(tok->next, "ifndef")) {
                n++;
            } else if (tok_equal(tok->next, "endif")) {
                if (n == 0) {
                    Token *after = tok->next->next;
                    while (!after->at_bol && after->kind != TK_EOF)
                        after = after->next;
                    return after->kind == TK_EOF ? name : NULL;
                }
                n--;
            }
        }
        tok = tok->next;
    }
    (void)start;
    return NULL;
}

/* One spelling per file (VC-10).  A header reached through a symlinked directory (or a symlinked file) is the same file as
 * the one reached directly; without this it was read twice under two names and reported as a duplicate definition.  The
 * first spelling met stands for the file from then on: the name in diagnostics, -g lines and dependency files stays the
 * one the user's -I options gave.  Only on a host with realpath; elsewhere the spelling is all there is. */
static Map real_spelling;       /* canonical path -> first spelling */

static char *one_spelling(char *norm)
{
#ifdef V32CC_HAVE_REALPATH
    char buf[4096];
    if (realpath(norm, buf)) {
        char *first = map_get(&real_spelling, buf);
        if (first)
            return first;
        map_put(&real_spelling, xstrdup(buf), norm);
    }
#endif
    return norm;
}

/* a file that includes itself (directly or through others) must end in an error, not in memory exhaustion */
static void set_include_nesting(File *f, Token *filename_tok)
{
    f->inc_nesting = filename_tok && filename_tok->file ? filename_tok->file->inc_nesting + 1 : 1;
    if (f->inc_nesting > 200)
        fatal_tok(filename_tok, "#include nested too deeply (200 levels)");
}

static Token *include_file(Token *tok, const char *path, Token *filename_tok)
{
    Token *tok2;
    File *f;
    char *guard;
    char *norm = one_spelling(path_normalize(path));

    if (map_get(&pragma_once, norm))
        return tok;
    guard = map_get(&include_guards, norm);
    if (guard && map_get(&macros, guard))
        return tok;

    tok2 = tokenize_file(norm, &f);
    if (!tok2)
        fatal_tok(filename_tok, "cannot open include file \"%s\"", path);
    f->is_header = 1;
    set_include_nesting(f, filename_tok);
    guard = detect_include_guard(tok2);
    if (guard)
        map_put(&include_guards, norm, guard);
    return append(tok2, tok);
}

/* ------------------------------------------------------ streaming sources */

/* Include guard detection on the lines as they are read (the whole-list detect_include_guard needs the end of the file
 * first): `#ifndef X`, `#define X`, the matching `#endif`, and nothing after it.  Registered when the file ends. */
static void src_guard_note(Src *s, Token *line)
{
    int hash = is_hash(line) && line->next;
    switch (s->g_state) {
    case 0:
        if (hash && tok_equal(line->next, "ifndef") && line->next->next && line->next->next->kind == TK_IDENT) {
            Arena *sv = perm_enter();
            s->g_name = tok_str(line->next->next);
            perm_leave(sv);
            s->g_state = 1;
        } else {
            s->g_state = 4;
        }
        break;
    case 1:
        if (hash && tok_equal(line->next, "define") && line->next->next && tok_equal(line->next->next, s->g_name))
            s->g_state = 2;
        else
            s->g_state = 4;
        break;
    case 2:
        if (hash) {
            if (tok_equal(line->next, "if") || tok_equal(line->next, "ifdef") || tok_equal(line->next, "ifndef"))
                s->g_depth++;
            else if (tok_equal(line->next, "endif")) {
                if (s->g_depth == 0)
                    s->g_state = 3;
                else
                    s->g_depth--;
            }
        }
        break;
    case 3:
        s->g_state = 4;
        break;
    }
}

/* the next line of the text, from the file being read (the one that included it when that is used up) */
static int stream_line(Token **out)
{
    Stream *st = pp_st;
    for (;;) {
        Src *s = st->top;
        Token *line;
        if (!s)
            return 0;
        line = lex_line(s->lx, NULL);
        if (line) {
            if (s->is_include)
                src_guard_note(s, line);
            *out = line;
            return 1;
        }
        if (s->g_state == 3) {
            Arena *sv = perm_enter();
            map_put(&include_guards, s->path, s->g_name);
            perm_leave(sv);
        }
        st->top = s->next;
        if (s->is_include)
            include_depth--;
    }
}

/* Replace the sentinel by the next line, in place (whoever holds a pointer to it now holds the line's first token),
 * and put a new sentinel after the line.  0 at the end of the text. */
static int stream_fill(void)
{
    Stream *st = pp_st;
    Token *first, *last, *S2, *S = st->S;
    if (!stream_line(&first))
        return 0;
    for (last = first; last->next; last = last->next)
        ;
    S2 = new_eof(last);
    S2->at_bol = 1;
    if (!base_file_tok) {
        Arena *sv = perm_enter();
        base_file_tok = copy_token(first);
        perm_leave(sv);
    }
    *S = *first;
    if (first == last)
        S->next = S2;
    else
        last->next = S2;
    st->S = S2;
    return 1;
}

/* the sentinel is the only token alive: write what was made, release the arena, read the next line */
static Token *stream_next_line(void)
{
    Stream *st = pp_st;
    arena_release(&st->arena, st->mark);
    memset(&st->perm_S, 0, sizeof st->perm_S);
    st->perm_S.kind = TK_EOF;
    st->S = &st->perm_S;
    if (!stream_fill())
        return NULL;
    return &st->perm_S;
}

/* #include in a stream: the file's lines are read next (the includer's go on when it is used up) */
static void stream_include(const char *path, Token *filename_tok)
{
    Stream *st = pp_st;
    Arena *sv;
    char *norm, *guard, *contents;
    File *f;
    Src *s;
    sv = perm_enter();
    norm = one_spelling(path_normalize(path));
    perm_leave(sv);
    if (map_get(&pragma_once, norm))
        return;
    guard = map_get(&include_guards, norm);
    if (guard && map_get(&macros, guard))
        return;
    sv = perm_enter();
    contents = read_file(norm);
    if (!contents)
        fatal_tok(filename_tok, "cannot open include file \"%s\"", path);
    f = open_source(norm, contents);
    f->is_header = 1;
    set_include_nesting(f, filename_tok);
    s = xalloc(sizeof(Src));
    s->lx = lexer_new(f);
    s->path = norm;
    s->is_include = 1;
    s->next = st->top;
    perm_leave(sv);
    st->top = s;
    include_depth++;
}

/* ------------------------------------------------------ builtin handlers */

static Token *origin_of(Token *t)
{
    while (t->origin)
        t = t->origin;
    return t;
}

static Token *file_macro(Token *tmpl)
{
    Token *o = origin_of(tmpl);
    return new_str_token(o->file ? o->file->name : "", o);
}

static Token *line_macro(Token *tmpl)
{
    Token *o = origin_of(tmpl);
    return new_num_token(o->line, o);
}

static Token *counter_macro(Token *tmpl)
{
    return new_num_token(counter_value++, tmpl);
}

static Token *base_file_macro(Token *tmpl)
{
    return new_str_token(base_file_tok && base_file_tok->file ? base_file_tok->file->name : "", tmpl);
}

static Token *include_level_macro(Token *tmpl)
{
    return new_num_token(include_depth, tmpl);
}

static void add_builtin(const char *name, macro_handler_fn *fn)
{
    Macro *m = add_macro(name, 1, NULL);
    m->handler = fn;
}

/* ------------------------------------------------------------- the driver */

/* The token list of the main loop.  With st (the streaming driver) the list is the sentinel-ended window of
 * lines read so far; the loop writes its output list out whenever it reaches the sentinel, and ends when there are no
 * more lines.  Without it the list is complete and ends with its end token. */
#define FLUSH() do { \
        if (st) { cur->next = NULL; st->emit(head.next, st->ctx); head.next = NULL; cur = &head; } \
    } while (0)
/* skipping a conditional block: the output so far is written, and the lines skipped need not be kept */
#define SKIP_COND(t) do { \
        if (st) { FLUSH(); st->may_release = 1; } \
        t = skip_cond_incl(t); \
        if (st) st->may_release = 0; \
    } while (0)

/* _Pragma("text"): the same as the #pragma line `text` (once, unroll / nounroll / GCC unroll; the rest is ignored) */
static void pragma_operator(Token *op, Token *str)
{
    Buf b;
    char *text;
    Token *t, *w;
    int i;
    memset(&b, 0, sizeof b);
    for (i = 0; i < str->slen; i++)
        buf_putc(&b, str->sdata[i]);
    text = buf_take(&b);
    if (!text)
        text = "";
    {
        File *f = new_temp_file(op->file ? op->file->name : "<built-in>", xformat("%s\n", text));
        t = tokenize(f);
    }
    for (w = t; w->kind != TK_EOF; w = w->next)
        w->at_bol = 0;
    if (tok_equal(t, "once")) {
        Arena *sv = perm_enter();
        if (op->file)
            map_put(&pragma_once, path_normalize(op->file->name), (void *)1);
        perm_leave(sv);
    } else if (tok_equal(t, "unroll") || tok_equal(t, "nounroll")) {
        loop_pragma_line(t);
    } else if (tok_equal(t, "GCC") && tok_equal(t->next, "unroll")) {
        loop_pragma_line(t->next);
    }
}

/* #tone NAME "file.tone" (V32SYNTH, the player is <v32synth.h>).  tok is `tone`; returns what follows, with the
 * bank's C text and `#include <v32synth.h>` put in front of it: the bank as `const int v32synth_bank_NAME[]` (ROM
 * data), a macro NAME_member per instrument, song and sfx, and one #sound per waveform the file uses, a
 * v32synth_WAVE.wav written beside the .tone file (left alone when it already holds the same bytes). */
#ifdef V32CC_NO_TONE
static Token *tone_directive(Token *tok, Token *start)
{
    Token *t;
    (void) start;
    error_tok(tok, "#tone is not available in this build (-DV32CC_NO_TONE: the compiler of the console); use the host v32cc");
    for (t = tok->next; !t->at_bol && t->kind != TK_EOF; t = t->next)
        ;
    return t;
}
#else
static Token *tone_directive(Token *tok, Token *start)
{
    Token *name = tok->next, *file = name->next, *t, *gen, *last;
    char err[512], *hint, *found, *text, *dir_hint, *dir_found;
    Vec searched;
    V32SDoc *doc;
    int wave_sound[V32S_WAVES], w, i;
    unsigned used;
    Buf pb, all;
    if (name->kind != TK_IDENT || name->at_bol || file->kind != TK_STR || file->at_bol) {
        error_tok(tok, "#tone needs a name and a file name string: #tone NAME \"file.tone\"");
        for (t = tok->next; !t->at_bol && t->kind != TK_EOF; t = t->next)
            ;
        return t;
    }
    for (t = file->next; !t->at_bol && t->kind != TK_EOF; t = t->next)
        ;
    memset(&pb, 0, sizeof pb);
    for (i = 0; i < file->slen; i++)
        buf_putc(&pb, file->sdata[i]);
    hint = buf_take(&pb);
    memset(&searched, 0, sizeof searched);
    found = cpp_find_data_file(hint, 1, start->file ? start->file->name : NULL, &searched);
    if (!found) {
        error_tok(file, "#tone file \"%s\" not found (looked in %s)", hint, cpp_dir_list(&searched));
        return t;
    }
    dep_add(found);
    doc = v32s_load(found, err, sizeof err);
    if (!doc) {
        error_tok(file, "#tone: %s", err);
        return t;
    }
    used = v32s_waves_used(doc);
    dir_hint = path_dir(fix_slashes(hint));
    dir_found = path_dir(found);
    for (w = 0; w < V32S_WAVES; w++) {
        char *wname, *whint, *wpath;
        int k, id = -1;
        wave_sound[w] = -1;
        if (!(used & (1u << w)))
            continue;
        wname = xformat("v32synth_%s.wav", v32s_wave_name(w));
        whint = strcmp(dir_hint, ".") ? path_join(dir_hint, wname) : wname;
        wpath = path_join(dir_found, wname);
        if (!v32s_write_wave_wav(w, wpath))
            error_tok(file, "#tone: cannot write the wavetable \"%s\"", wpath);
        for (k = 0; k < rom_sounds.len; k++)
            if (!strcmp(rom_sounds.data[k], whint)) { id = k; break; }
        if (id < 0) {
            Arena *sv = perm_enter();           /* the lists outlive the stream's arena */
            id = rom_sounds.len;
            vec_push(&rom_sounds, xstrdup(whint));
            vec_push(&rom_sound_src, xstrdup(wpath));
            perm_leave(sv);
        }
        wave_sound[w] = id;
    }
    text = v32s_c_bank(doc, tok_str(name), wave_sound, "");
    v32s_free(doc);
    if (!text)
        fatal_tok(tok, "#tone: out of memory");
    memset(&all, 0, sizeof all);
    buf_printf(&all, "#include <v32synth.h>\n%s", text);
    free(text);
    {
        /* read as a header named after the .tone file: the same #tone in several files of a program is linked once */
        File *f = new_temp_file(found, buf_take(&all));
        f->is_header = 1;
        gen = tokenize(f);
    }
    if (gen->kind == TK_EOF)
        return t;
    for (last = gen; last->next && last->next->kind != TK_EOF; last = last->next)
        ;
    last->next = t;
    return gen;
}

#endif /* V32CC_NO_TONE */

/* The #tilemap hints of this translation unit: NAME, the file found, the layer asked for ("" = the first one). */
static Vec tilemap_names, tilemap_files, tilemap_layers;

/* a whole number from 1 to 1048576, as the size of a .vmap is written; else 0 */
static int tilemap_number(Token *t)
{
    char *s = tok_str(t);
    int w, h;
    const char *e = vmap_size(s, &w, &h);
    return e && !*e && !h ? w : 0;
}

static char *tok_string(Token *t)
{
    Buf b;
    int i;
    memset(&b, 0, sizeof b);
    for (i = 0; i < t->slen; i++)
        buf_putc(&b, t->sdata[i]);
    return b.len ? buf_take(&b) : xstrdup("");
}

/* #tilemap NAME "level.tmx" ["Layer"], or "ground.vmap" WIDTH [HEIGHT].  tok is `tilemap`; returns what follows, with the map's layer as C put in front
 * of it, `static const int NAME[height][width]` (ROM data, tile numbers as tiled2vircon makes them), and the macros
 * NAME_WIDTH, NAME_HEIGHT, NAME_TILE_WIDTH and NAME_TILE_HEIGHT defined (a .vmap does not say the last two).  The generated tokens sit on the hint's line.
 * __v32cc_rom__ keeps the map in ROM in the stock dialect too, where other const data stays in RAM. */
static Token *tilemap_directive(Token *tok, Token *start)
{
    Token *name = tok->next, *file, *layer = NULL, *t, *gen, *last;
    char err[512], *hint, *found, *want, *n;
    Vec searched;
    TmxLayer map;
    Buf b;
    int i, x, y, vmap, size[2] = { 0, 0 };
    file = name->at_bol || name->kind == TK_EOF ? name : name->next;
    for (t = tok->next; !t->at_bol && t->kind != TK_EOF; t = t->next)
        ;
    if (name->kind != TK_IDENT || name->at_bol || file->kind != TK_STR || file->at_bol) {
        error_tok(tok, "#tilemap needs a name and a file name string: #tilemap NAME \"level.tmx\" [\"Layer\"]");
        return t;
    }
    n = tok_str(name);
    hint = tok_string(file);
    vmap = vmap_named(hint);
    last = file->next;
    if (vmap) {
        for (i = 0; !last->at_bol && last->kind != TK_EOF; i++, last = last->next)
            if (i == 2 || last->kind != TK_PPNUM || !(size[i] = tilemap_number(last))) {
                error_tok(last, "after a .vmap goes the size of the map in tiles, as one or two whole numbers above 0: "
                                "#tilemap NAME \"ground.vmap\" WIDTH [HEIGHT]");
                return t;
            }
    } else if (!last->at_bol && last->kind == TK_STR) {
        layer = last;
        last = last->next;
    }
    if (!last->at_bol && last->kind != TK_EOF)
        warn_kind(last, "extra-token", "extra tokens at the end of #tilemap");
    /* what tells two hints of one name apart: the layer, or the width (the height is only checked) */
    want = layer ? tok_string(layer) : vmap ? xformat("%d", size[0]) : "";
    memset(&searched, 0, sizeof searched);
    found = cpp_find_data_file(hint, 1, start->file ? start->file->name : NULL, &searched);
    if (!found) {
        error_tok(file, "#tilemap file \"%s\" not found (looked in %s)", hint, cpp_dir_list(&searched));
        return t;
    }
    for (i = 0; i < tilemap_names.len; i++)
        if (!strcmp(tilemap_names.data[i], n)) {
            if (strcmp(tilemap_files.data[i], found) || strcmp(tilemap_layers.data[i], want))
                error_tok(name, "#tilemap: '%s' is already another file or %s", n, vmap ? "size" : "layer");
            else if (vmap && size[1] && vmap_read(found, size[0], size[1], &map, err, sizeof err))
                error_tok(file, "#tilemap: %s", err);
            return t;                           /* the same hint again (a header read twice) */
        }
    {
        Arena *sv = perm_enter();               /* the lists outlive the stream's arena */
        vec_push(&tilemap_names, xstrdup(n));
        vec_push(&tilemap_files, xstrdup(found));
        vec_push(&tilemap_layers, xstrdup(want));
        perm_leave(sv);
    }
    dep_add(found);
    if (vmap ? vmap_read(found, size[0], size[1], &map, err, sizeof err)
             : tmx_read(found, layer ? want : NULL, &map, err, sizeof err)) {
        error_tok(file, "#tilemap: %s", err);
        return t;
    }
    if (map.flipped > 0)
        warn_kind(file, "rom-hint", "#tilemap \"%s\": flip marks dropped; %d tiles", hint, map.flipped);
    cpp_define(xformat("%s_WIDTH", n), xformat("%d", map.width));
    cpp_define(xformat("%s_HEIGHT", n), xformat("%d", map.height));
    if (!vmap) {
        cpp_define(xformat("%s_TILE_WIDTH", n), xformat("%d", map.tile_width));
        cpp_define(xformat("%s_TILE_HEIGHT", n), xformat("%d", map.tile_height));
    }
    memset(&b, 0, sizeof b);
    buf_printf(&b, "static const __attribute__((__v32cc_rom__)) int %s[%d][%d] = {", n, map.height, map.width);
    for (y = 0; y < map.height; y++) {
        buf_puts(&b, "{");
        for (x = 0; x < map.width; x++)
            if (map.tiles[(size_t)y * map.width + x] == 0x80000000u)
                buf_puts(&b, "-2147483647-1,");
            else
                buf_printf(&b, "%d,", (int)map.tiles[(size_t)y * map.width + x]);
        buf_puts(&b, "},");
    }
    buf_puts(&b, "};\n");
    tmx_free(&map);
    gen = tokenize(new_temp_file(start->file ? start->file->name : "<built-in>", buf_take(&b)));
    for (last = gen; ; last = last->next) {
        last->file = start->file;
        last->line = start->line;
        last->col = start->col;
        if (last->next->kind == TK_EOF)
            break;
    }
    last->next = t;
    return gen;
}

static Token *preprocess_run(Token *tok, Stream *st)
{
    Token head, *cur = &head;
    memset(&head, 0, sizeof head);

    for (;;) {
        Token *start;
        if (tok->kind == TK_EOF) {
            if (!st || tok != st->S)
                break;
            FLUSH();
            tok = stream_next_line();
            if (!tok)
                break;
            continue;
        }
        if (tok->kind == TK_IDENT && tok_equal(tok, "_Pragma")) {
            Token *t = tok->next;
            Token *op = tok;
            FILL(t);
            if (tok_equal(t, "(")) {
                FILL(t->next);
                if (t->next->kind == TK_STR) {
                    FILL(t->next->next);
                    if (tok_equal(t->next->next, ")")) {
                        pragma_operator(op, t->next);
                        tok = t->next->next->next;
                        continue;
                    }
                }
            }
            error_tok(op, "_Pragma needs a string literal in parentheses");
            tok = op->next;
            continue;
        }
        if (expand_macro(&tok, tok))
            continue;

        if (!is_hash(tok)) {
            if (loop_pending)
                loop_pragma_apply(tok);
            cur = cur->next = tok;
            tok = tok->next;
            continue;
        }

        start = tok;
        tok = tok->next;

        if (tok_equal(tok, "include")) {
            int is_quoted;
            char *name = read_include_filename(&tok, tok->next, &is_quoted);
            char *path = search_include(name, is_quoted, start->file, NULL);
            if (!path)
                fatal_tok(start->next->next, "cannot open include file \"%s\"", name);
            if (st) {
                stream_include(path, start->next->next);
            } else {
                include_depth++;
                tok = include_file(tok, path, start->next->next);
                include_depth--;
            }
            continue;
        }

        if (tok_equal(tok, "define")) {
            read_macro_definition(&tok, tok->next);
            continue;
        }

        if (tok_equal(tok, "undef")) {
            tok = tok->next;
            if (tok->kind != TK_IDENT)
                fatal_tok(tok, "macro name must be an identifier");
            undef_macro(tok_str(tok));
            tok = skip_line(tok->next);
            continue;
        }

        if (tok_equal(tok, "if")) {
            long long val = eval_const_expr(&tok, tok);
            push_cond(start, val != 0);
            if (!val)
                SKIP_COND(tok);
            continue;
        }

        if (tok_equal(tok, "ifdef")) {
            int defined;
            if (tok->next->kind != TK_IDENT || tok->next->at_bol)
                fatal_tok(tok, "macro name missing after #ifdef");
            defined = find_macro(tok->next) != NULL;
            push_cond(tok, defined);
            tok = skip_line(tok->next->next);
            if (!defined)
                SKIP_COND(tok);
            continue;
        }

        if (tok_equal(tok, "ifndef")) {
            int defined;
            if (tok->next->kind != TK_IDENT || tok->next->at_bol)
                fatal_tok(tok, "macro name missing after #ifndef");
            defined = find_macro(tok->next) != NULL;
            push_cond(tok, !defined);
            tok = skip_line(tok->next->next);
            if (defined)
                SKIP_COND(tok);
            continue;
        }

        if (tok_equal(tok, "elif")) {
            if (!cond_incl || cond_incl->ctx == IN_ELSE)
                fatal_tok(start, "stray #elif");
            cond_incl->ctx = IN_ELIF;
            if (!cond_incl->included && eval_const_expr(&tok, tok))
                cond_incl->included = 1;
            else
                SKIP_COND(tok);
            continue;
        }

        if (tok_equal(tok, "else")) {
            if (!cond_incl || cond_incl->ctx == IN_ELSE)
                fatal_tok(start, "stray #else");
            cond_incl->ctx = IN_ELSE;
            tok = skip_line(tok->next);
            if (cond_incl->included)
                SKIP_COND(tok);
            continue;
        }

        if (tok_equal(tok, "endif")) {
            if (!cond_incl)
                fatal_tok(start, "stray #endif");
            cond_incl = cond_incl->next;
            tok = skip_line(tok->next);
            continue;
        }

        if (tok_equal(tok, "line")) {
            tok = copy_line(&tok, tok->next);   /* accepted, ignored */
            continue;
        }

        if (tok->kind == TK_PPNUM) {           /* # 12 "file" : linemarker */
            tok = copy_line(&tok, tok);
            continue;
        }

        if (tok_equal(tok, "pragma")) {
            tok = tok->next;
            if (tok_equal(tok, "v32cc") && !tok->at_bol) {     /* resources handed over by -E (docs/STAGES.md) */
                tok = tok->next;
                if (!tok->at_bol && tok->kind != TK_EOF)
                    tok = rom_pragma_line(tok);
                continue;
            }
            if (!tok->at_bol && (tok_equal(tok, "unroll") || tok_equal(tok, "nounroll"))) {      /* #pragma unroll [N], #pragma nounroll */
                tok = loop_pragma_line(tok);
                continue;
            }
            if (!tok->at_bol && tok_equal(tok, "GCC") && tok_equal(tok->next, "unroll") && !tok->next->at_bol) {   /* #pragma GCC unroll N */
                tok = loop_pragma_line(tok->next);
                continue;
            }
            if (tok_equal(tok, "once")) {
                Arena *sv = perm_enter();
                map_put(&pragma_once, path_normalize(start->file->name), (void *)1);
                perm_leave(sv);
                tok = skip_line(tok->next);
                continue;
            }
            /* unknown pragmas are ignored */
            while (!tok->at_bol && tok->kind != TK_EOF)
                tok = tok->next;
            continue;
        }

        if (tok_equal(tok, "error")) {
            Token *msg = tok->next;
            Buf b;
            memset(&b, 0, sizeof b);
            for (; !msg->at_bol && msg->kind != TK_EOF; msg = msg->next) {
                if (b.len && msg->has_space)
                    buf_putc(&b, ' ');
                buf_puts(&b, tok_str(msg));
            }
            fatal_tok(start->next, "#error %s", b.data ? b.data : "");
        }

        if (tok_equal(tok, "warning")) {
            Token *msg = tok->next;
            Buf b;
            memset(&b, 0, sizeof b);
            for (; !msg->at_bol && msg->kind != TK_EOF; msg = msg->next) {
                if (b.len && msg->has_space)
                    buf_putc(&b, ' ');
                buf_puts(&b, tok_str(msg));
            }
            warn_kind(start->next, "warning-directive", "#warning %s", b.data ? b.data : "");
            tok = msg;
            continue;
        }

        if (tok_equal(tok, "embed")) {
            /* C23 #embed "file" [limit(N)] [prefix(..)] [suffix(..)] [if_empty(..)]: the file's bytes as
             * comma-separated integers, one per element (a char is a word here) */
            int is_quoted;
            Token *fn = tok->next, *pt = fn;
            char *name;
            line_has_params = 1;
            name = read_include_filename(&tok, fn, &is_quoted);         /* tok: the next line */
            line_has_params = 0;
            Vec searched;
            char *path;
            long limit = -1, n = 0;
            Token head, *cur = &head, *prefix = NULL, *suffix = NULL, *if_empty = NULL;
            Token *pend[3] = {NULL, NULL, NULL};
            FILE *fp;
            Buf nb;
            int c;
            memset(&head, 0, sizeof head);
            memset(&searched, 0, sizeof searched);
            path = cpp_find_data_file(name, is_quoted, start->file ? start->file->name : NULL, &searched);
            if (fn->kind == TK_STR) {
                pt = fn->next;
            } else {
                for (; !tok_equal(pt, ">") && pt->kind != TK_EOF; pt = pt->next)
                    ;
                pt = pt->next;
            }
            if (!path)
                fatal_tok(start->next, "cannot open embed file \"%s\" (searched %s)", name, cpp_dir_list(&searched));
            while (!pt->at_bol && pt->kind != TK_EOF) {
                char *param = tok_str(pt);
                Token *open = pt->next, *first, *last;
                int depth = 0;
                if (strlen(param) > 4 && !strncmp(param, "__", 2))
                    param += 2;
                if (!tok_equal(open, "("))
                    fatal_tok(pt, "expected '(' after the #embed parameter '%s'", param);
                first = open->next;
                last = open;
                for (; last->kind != TK_EOF; last = last->next) {
                    if (tok_equal(last, "(")) depth++;
                    else if (tok_equal(last, ")") && --depth == 0) break;
                }
                if (!strcmp(param, "limit") || !strcmp(param, "limit__")) {
                    limit = first->kind == TK_PPNUM || first->kind == TK_NUM ? strtol(tok_str(first), NULL, 0) : -1;
                } else if (!strcmp(param, "prefix") || !strcmp(param, "suffix") || !strcmp(param, "if_empty") ||
                           !strcmp(param, "prefix__") || !strcmp(param, "suffix__") || !strcmp(param, "if_empty__")) {
                    Token *copy = NULL, *ctail = NULL, *t;
                    for (t = first; t != last; t = t->next) {
                        Token *cp = copy_token(t);
                        cp->at_bol = 0;
                        if (ctail) ctail->next = cp; else copy = cp;
                        ctail = cp;
                    }
                    if (ctail) ctail->next = NULL;
                    pend[param[0] == 'p' ? 0 : param[0] == 's' ? 1 : 2] = copy;
                } else {
                    fatal_tok(pt, "unsupported #embed parameter '%s'", param);
                }
                pt = last->next;
            }
            prefix = pend[0]; suffix = pend[1]; if_empty = pend[2];
            fp = fopen(path, "rb");
            if (!fp)
                fatal_tok(start->next, "cannot open embed file \"%s\"", path);
            memset(&nb, 0, sizeof nb);
            while ((c = fgetc(fp)) != EOF && (limit < 0 || n < limit)) {
                buf_printf(&nb, n ? ",%d" : "%d", c);
                n++;
            }
            fclose(fp);
            dep_add(path);
            if (n) {
                Token *num = tokenize(new_temp_file(path, buf_take(&nb))), *t;
                for (t = prefix; t; t = t->next)
                    cur = cur->next = copy_token(t);
                for (t = num; t && t->kind != TK_EOF; t = t->next) {
                    Token *cp = copy_token(t);
                    cp->at_bol = 0;
                    cur = cur->next = cp;
                }
                for (t = suffix; t; t = t->next)
                    cur = cur->next = copy_token(t);
            } else {
                Token *t;
                for (t = if_empty; t; t = t->next)
                    cur = cur->next = copy_token(t);
            }
            cur->next = tok;
            tok = head.next ? head.next : tok;
            continue;
        }

        if (tok_equal(tok, "tone")) {
            /* #tone NAME "file.tone" (V32SYNTH): the bank of the file as C, <v32synth.h>, and one wavetable sound per
             * waveform it uses (v32synth_WAVE.wav, written beside the .tone file and converted like any #sound) */
            tok = tone_directive(tok, start);
            continue;
        }

        if (tok_equal(tok, "tilemap")) {
            /* #tilemap NAME "level.tmx" ["Layer"] or "ground.vmap" WIDTH [HEIGHT]: a tile map as a const array in ROM */
            tok = tilemap_directive(tok, start);
            continue;
        }

        if (tok_equal(tok, "texture") || tok_equal(tok, "sound")) {
            /* #texture NAME "file" / #sound NAME "file" (v32c++): the files go into the ROM definition */
            Vec *list = tok_equal(tok, "texture") ? &rom_textures : &rom_sounds;
            Token *t = tok->next;
            if (t->kind == TK_IDENT && !t->at_bol)
                t = t->next;
            if (t->kind == TK_STR && !t->at_bol) {
                Buf pb;
                int i;
                memset(&pb, 0, sizeof pb);
                for (i = 0; i < t->slen; i++)
                    buf_putc(&pb, t->sdata[i]);
                {
                    char *hint = buf_take(&pb);
                    Vec searched;
                    char *found;
                    memset(&searched, 0, sizeof searched);
                    int k, id = -1;
                    found = cpp_find_data_file(hint, 1, start->file ? start->file->name : NULL, &searched);
                    for (k = 0; k < list->len; k++)
                        if (!strcmp(list->data[k], hint)) { id = k; break; }     /* the same file again: one id */
                    if (id < 0) {
                        Arena *sv = perm_enter();       /* the lists outlive the stream's arena */
                        int kind = v32b_kind(hint, list == &rom_sounds);
                        char *where = found ? xstrdup(found) : NULL;
                        if (!found && start->file && (kind == V32B_STOCK || kind == V32B_MEDIA)) {
                            /* not found: the scripts name the file where the including file's folder would have it, and
                             * the user is told what was written and where it was looked for */
                            where = path_absolute(path_join(path_dir(start->file->name), fix_slashes(hint)));
                            Vec dirs;               /* the user's places: the file's folder, the -I folders, the current folder */
                            memset(&dirs, 0, sizeof dirs);
                            vec_push(&dirs, path_dir(start->file->name));
                            for (k = 0; k < user_paths.len; k++)
                                vec_push(&dirs, user_paths.data[k]);
                            vec_push(&dirs, ".");
                            warn_kind(tok, "rom-hint", "#%s file \"%s\" not found (looked in %s)", tok_str(tok), hint,
                                      cpp_dir_list(&dirs));
                        }
                        id = list->len;
                        vec_push(list, xstrdup(hint));
                        vec_push(list == &rom_textures ? &rom_texture_src : &rom_sound_src, where);
                        perm_leave(sv);
                    }
                    if (tok->next->kind == TK_IDENT && !tok->next->at_bol)
                        cpp_define(tok_str(tok->next), xformat("%d", id));     /* NAME is the resource id, per kind, in order */
                }
                t = t->next;
            } else {
                error_tok(tok, "#%s needs a file name string", tok_str(tok));
            }
            while (!t->at_bol && t->kind != TK_EOF)
                t = t->next;
            tok = t;
            continue;
        }

        if (tok_equal(tok, "title") || tok_equal(tok, "version")) {
            /* #title "text" / #version 1.0 (v32c++): the ROM's name and version.  The first one seen wins (set_rom_hint). */
            int is_title = tok_equal(tok, "title");
            Token *t = tok->next;
            Buf pb;
            memset(&pb, 0, sizeof pb);
            if (is_title && t->kind == TK_STR && !t->at_bol) {
                int i;
                for (i = 0; i < t->slen; i++)
                    buf_putc(&pb, t->sdata[i]);
                t = t->next;
            } else if (!is_title && !t->at_bol && t->kind != TK_EOF) {
                for (; !t->at_bol && t->kind != TK_EOF; t = t->next)
                {
                    int k;
                    for (k = 0; k < t->len; k++)
                        buf_putc(&pb, t->loc[k]);
                }
            } else {
                error_tok(tok, is_title ? "#title needs a string" : "#version needs a version number");
            }
            set_rom_hint(is_title, buf_take(&pb), tok, NULL);
            while (!t->at_bol && t->kind != TK_EOF)
                t = t->next;
            tok = t;
            continue;
        }

        if (tok_equal(tok, "ident") || tok_equal(tok, "sccs")) {
            while (!tok->at_bol && tok->kind != TK_EOF)
                tok = tok->next;
            continue;
        }

        if (tok->at_bol)                        /* null directive: a lone '#' */
            continue;

        fatal_tok(tok, "invalid preprocessor directive '%.*s'", tok->len, tok->loc);
    }

    if (st) {
        FLUSH();
        return NULL;
    }
    cur->next = tok;
    return head.next;
}

static Token *preprocess2(Token *tok)
{
    /* a bounded list (a directive's operands, a macro argument): never the stream */
    Stream *saved = pp_st;
    Token *r;
    pp_st = NULL;
    r = preprocess_run(tok, NULL);
    pp_st = saved;
    return r;
}

/* Predefined macros are made when first looked up (most programs use none of them): each costs a format, a tokenize and a
 * #define directive, ~20 K cycles on the console, and cpp_init made 22 of them = 38% of a small file's preprocessing. */
#define NPREDEF 48
static const char *predef_name[NPREDEF];
static char *predef_value[NPREDEF];
static int predef_lazy;

static void predef_forget(const char *name, int len)
{
    int i;
    for (i = 0; i < npredef; i++)
        if (predef_name[i] && (int)strlen(predef_name[i]) == len && !memcmp(predef_name[i], name, (size_t)len))
            predef_name[i] = NULL;
}

static void define_now(const char *name, const char *value);

static Macro *predef_find(const char *loc, int len)
{
    int i;
    for (i = 0; i < npredef; i++) {
        const char *nm = predef_name[i];
        if (nm && nm[0] == loc[0] && (int)strlen(nm) == len && !memcmp(nm, loc, (size_t)len)) {
            predef_name[i] = NULL;
            define_now(nm, predef_value[i]);
            return map_get_n(&macros, loc, len);
        }
    }
    return NULL;
}

void cpp_define(const char *name, const char *value)
{
    if (predef_lazy && npredef < NPREDEF) {
        Arena *sv = perm_enter();
        predef_name[npredef] = xstrdup(name);
        predef_value[npredef++] = xstrdup(value);
        perm_leave(sv);
        return;
    }
    predef_forget(name, (int)strlen(name));       /* -D after a predefined one: the command line wins */
    define_now(name, value);
}

static void define_now(const char *name, const char *value)
{
    Arena *sv = perm_enter();
    char *src = xformat("#define %s %s\n", name, value);
    File *f = new_file("<command-line>", src);
    Token *t = tokenize(f);
    (void)preprocess2(t);
    perm_leave(sv);
}

void cpp_undef(const char *name)
{
    predef_forget(name, (int)strlen(name));
    undef_macro(name);
}

void cpp_init(void)
{
    char buf[64];
    time_t now = time(NULL);
    struct tm *tm = localtime(&now);
    static const char *mon[] = {"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"};

    memset(&macros, 0, sizeof macros);
    macros.perm = 1;
    cond_incl = NULL;
    include_depth = 0;
    counter_value = 0;
    memset(&tilemap_names, 0, sizeof tilemap_names);
    memset(&tilemap_files, 0, sizeof tilemap_files);
    memset(&tilemap_layers, 0, sizeof tilemap_layers);
    tilemap_names.perm = tilemap_files.perm = tilemap_layers.perm = 1;

    add_builtin("__FILE__", file_macro);
    add_builtin("__LINE__", line_macro);
    add_builtin("__COUNTER__", counter_macro);
    add_builtin("__BASE_FILE__", base_file_macro);
    add_builtin("__INCLUDE_LEVEL__", include_level_macro);

    npredef = 0;
    predef_lazy = 1;
    cpp_define("__V32CC__", "1");
    cpp_define("__VIRCON32__", "1");
    cpp_define("__STDC__", "1");
    cpp_define("__STDC_VERSION__", "199901L");
    cpp_define("__STDC_HOSTED__", opt_hosted ? "1" : "0");
    cpp_define("__WORD_SIZE__", "1");
    if (opt_ll64) {                     /* --long-long=64 (docs/LONGLONG.md) */
        cpp_define("__V32CC_LONG_LONG__", "64");
        cpp_define("__SIZEOF_LONG_LONG__", "2");
    }
    if (opt_malloc_tlsf)                /* --malloc=tlsf (docs/TLSF.md) */
        cpp_define("__V32CC_MALLOC_TLSF__", "1");
    cpp_define("__STDC_NO_COMPLEX__", "1");
    cpp_define("__STDC_NO_VLA__", "1");
    cpp_define("__STDC_NO_THREADS__", "1");
    cpp_define("__STDC_UTF_16__", "1");
    cpp_define("__STDC_UTF_32__", "1");
    cpp_define("__has_c_attribute", "1");
    cpp_define("__has_attribute", "1");
    cpp_define("__has_include", "1");
    cpp_define("__has_include_next", "1");
    cpp_define("__ATOMIC_RELAXED", "0");
    cpp_define("__ATOMIC_CONSUME", "1");
    cpp_define("__ATOMIC_ACQUIRE", "2");
    cpp_define("__ATOMIC_RELEASE", "3");
    cpp_define("__ATOMIC_ACQ_REL", "4");
    cpp_define("__ATOMIC_SEQ_CST", "5");
    cpp_define("__GCC_ATOMIC_BOOL_LOCK_FREE", "2");
    cpp_define("__GCC_ATOMIC_CHAR_LOCK_FREE", "2");
    cpp_define("__GCC_ATOMIC_SHORT_LOCK_FREE", "2");
    cpp_define("__GCC_ATOMIC_INT_LOCK_FREE", "2");
    cpp_define("__GCC_ATOMIC_LONG_LOCK_FREE", "2");
    cpp_define("__GCC_ATOMIC_POINTER_LOCK_FREE", "2");
    cpp_define("true", "1");
    cpp_define("false", "0");
    snprintf(buf, sizeof buf, "((void *)(%d))", opt_null_value);
    cpp_define("NULL", buf);
    if (tm) {
        snprintf(buf, sizeof buf, "\"%s %2d %d\"", mon[tm->tm_mon], tm->tm_mday, tm->tm_year + 1900);
        cpp_define("__DATE__", buf);
        snprintf(buf, sizeof buf, "\"%02d:%02d:%02d\"", tm->tm_hour, tm->tm_min, tm->tm_sec);
        cpp_define("__TIME__", buf);
    }
    predef_lazy = 0;
}

/* preprocess f (-E) reading a line at a time; emit() gets the finished tokens as a list ending with NULL or an end
 * token, in order, and must be done with them when it returns */
void preprocess_stream(File *f, void (*emit)(Token *list, void *ctx), void *ctx)
{
    Stream st;
    Arena *sv = perm_enter();
    Src *src = xalloc(sizeof(Src));
    memset(&st, 0, sizeof st);
    macros.perm = pragma_once.perm = include_guards.perm = real_spelling.perm = 1;
    rom_textures.perm = rom_sounds.perm = rom_texture_src.perm = rom_sound_src.perm = 1;
    src->lx = lexer_new(f);
    src->g_state = 4;
    perm_leave(sv);
    st.top = src;
    st.emit = emit;
    st.ctx = ctx;
    st.mark = arena_mark(&st.arena);
    st.perm_S.kind = TK_EOF;
    st.S = &st.perm_S;
    pp_st = &st;
    tok_stream_on = 1;
    cur_arena = &st.arena;
    (void)preprocess_run(st.S, &st);
    pp_st = NULL;
    tok_stream_on = 0;
    cur_arena = arena_permanent();
    if (cond_incl)
        error_tok(cond_incl->tok, "unterminated conditional directive");
    cond_incl = NULL;
    arena_free(&st.arena);
}

Token *preprocess(Token *tok)
{
    Token *out;
    if (!base_file_tok)
        base_file_tok = tok;
    out = preprocess2(tok);
    if (cond_incl)
        error_tok(cond_incl->tok, "unterminated conditional directive");
    cond_incl = NULL;
    return out;
}

void cpp_finish(void)
{
    base_file_tok = NULL;
    memset(&macros, 0, sizeof macros);
    memset(&pragma_once, 0, sizeof pragma_once);
    macros.perm = pragma_once.perm = 1;
}
