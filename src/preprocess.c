/* preprocess.c -- the C preprocessor: #include, #define (object- and
 * function-like, # and ##, variadics), conditionals, #pragma once, #error.
 *
 * Macro expansion follows the usual hide-set algorithm so that a macro is
 * never re-expanded inside its own expansion. */
#include "v32cc.h"
#include <time.h>
#include <ctype.h>

int opt_null_value = -1;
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

/* ---------------------------------------------------------------- tokens */

static int is_hash(Token *t)
{
    return t->at_bol && t->kind == TK_PUNCT && t->len == 1 && t->loc[0] == '#';
}

static Token *skip_line(Token *tok)
{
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
    f = new_file(origin && origin->file ? origin->file->name : "<built-in>", buf_take(&b));
    t = tokenize(f);
    t->file = origin ? origin->file : f;
    t->line = origin ? origin->line : 1;
    t->col = origin ? origin->col : 1;
    return t;
}

static Token *new_num_token(long long v, Token *origin)
{
    File *f = new_file("<built-in>", xformat("%lld\n", v));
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

static Macro *find_macro(Token *tok)
{
    if (tok->kind != TK_IDENT)
        return NULL;
    return map_get_n(&macros, tok->loc, tok->len);
}

static Macro *add_macro(const char *name, int is_objlike, Token *body)
{
    Macro *m = xalloc(sizeof(Macro));
    m->name = xstrdup(name);
    m->is_objlike = is_objlike;
    m->body = body;
    map_put(&macros, name, m);
    return m;
}

static void undef_macro(const char *name)
{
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
        MacroParam *params = read_macro_params(&tok, tok->next, &va_name);
        m = add_macro(name, 0, copy_line(rest, tok));
        m->params = params;
        m->va_name = va_name;
    } else {
        add_macro(name, 1, copy_line(rest, tok));
    }
}

static MacroArg *read_macro_arg_one(Token **rest, Token *tok, int read_rest)
{
    Token head, *cur = &head;
    MacroArg *arg;
    int level = 0;
    memset(&head, 0, sizeof head);
    for (;;) {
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
    for (; pp; pp = pp->next) {
        if (cur != &head)
            tok = tok_skip(tok, ",");
        cur = cur->next = read_macro_arg_one(&tok, tok, 0);
        cur->name = pp->name;
    }
    if (va_name) {
        MacroArg *arg;
        if (tok_equal(tok, ")")) {
            arg = xalloc(sizeof(MacroArg));
            arg->tok = new_eof(tok);
        } else {
            if (pp != params || cur != &head)
                tok = tok_skip(tok, ",");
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
    File *f = new_file(lhs->file ? lhs->file->name : "<built-in>", xformat("%s\n", s));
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

static int expand_macro(Token **rest, Token *tok)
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
        hs = hideset_union(tok->hideset, new_hideset(m->name));
        body = add_hideset(m->body, hs);
        for (t = body; t->kind != TK_EOF; t = t->next)
            t->origin = tok;
        *rest = append(body, tok->next);
        (*rest)->at_bol = tok->at_bol;
        (*rest)->has_space = tok->has_space;
        return 1;
    }

    /* function-like: only an invocation when followed by '(' */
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

/* ----------------------------------------------------------------- #if */

typedef struct {
    Token *tok;
} PP;

static long long pp_cond(Token **rest, Token *tok);

static long long pp_primary(Token **rest, Token *tok)
{
    if (tok_equal(tok, "(")) {
        long long v = pp_cond(&tok, tok->next);
        *rest = tok_skip(tok, ")");
        return v;
    }
    if (tok->kind == TK_NUM || tok->kind == TK_PPNUM) {
        /* parse an integer (suffixes ignored) */
        char *s = tok_str(tok);
        char *end;
        unsigned long long v;
        if (tok->kind == TK_NUM) {
            *rest = tok->next;
            return tok->ival;
        }
        v = strtoull(s, &end, 0);
        if (s[0] == '0' && (s[1] == 'b' || s[1] == 'B'))
            v = strtoull(s + 2, &end, 2);
        while (*end == 'u' || *end == 'U' || *end == 'l' || *end == 'L')
            end++;
        if (*end)
            error_tok(tok, "invalid number in #if expression");
        *rest = tok->next;
        return (long long)v;
    }
    if (tok->kind == TK_IDENT || tok->kind == TK_KEYWORD) {
        *rest = tok->next;
        return 0;
    }
    fatal_tok(tok, "invalid expression in preprocessor condition");
    return 0;
}

static long long pp_unary(Token **rest, Token *tok)
{
    if (tok_equal(tok, "+"))
        return pp_unary(rest, tok->next);
    if (tok_equal(tok, "-"))
        return -pp_unary(rest, tok->next);
    if (tok_equal(tok, "!"))
        return !pp_unary(rest, tok->next);
    if (tok_equal(tok, "~"))
        return ~pp_unary(rest, tok->next);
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

static long long pp_binary(Token **rest, Token *tok, int minprec)
{
    long long lhs = pp_unary(&tok, tok);
    for (;;) {
        int prec = pp_prec(tok);
        Token *op = tok;
        long long rhs;
        if (prec == 0 || prec < minprec)
            break;
        rhs = pp_binary(&tok, tok->next, prec + 1);
        if (tok_equal(op, "*")) lhs = lhs * rhs;
        else if (tok_equal(op, "/")) { if (!rhs) fatal_tok(op, "division by zero in #if"); lhs = lhs / rhs; }
        else if (tok_equal(op, "%")) { if (!rhs) fatal_tok(op, "division by zero in #if"); lhs = lhs % rhs; }
        else if (tok_equal(op, "+")) lhs = lhs + rhs;
        else if (tok_equal(op, "-")) lhs = lhs - rhs;
        else if (tok_equal(op, "<<")) lhs = lhs << rhs;
        else if (tok_equal(op, ">>")) lhs = lhs >> rhs;
        else if (tok_equal(op, "<")) lhs = lhs < rhs;
        else if (tok_equal(op, "<=")) lhs = lhs <= rhs;
        else if (tok_equal(op, ">")) lhs = lhs > rhs;
        else if (tok_equal(op, ">=")) lhs = lhs >= rhs;
        else if (tok_equal(op, "==")) lhs = lhs == rhs;
        else if (tok_equal(op, "!=")) lhs = lhs != rhs;
        else if (tok_equal(op, "&")) lhs = lhs & rhs;
        else if (tok_equal(op, "^")) lhs = lhs ^ rhs;
        else if (tok_equal(op, "|")) lhs = lhs | rhs;
        else if (tok_equal(op, "&&")) lhs = lhs && rhs;
        else if (tok_equal(op, "||")) lhs = lhs || rhs;
    }
    *rest = tok;
    return lhs;
}

static long long pp_cond(Token **rest, Token *tok)
{
    long long c = pp_binary(&tok, tok, 1);
    if (tok_equal(tok, "?")) {
        long long a = pp_cond(&tok, tok->next);
        long long b;
        tok = tok_skip(tok, ":");
        b = pp_cond(&tok, tok);
        *rest = tok;
        return c ? a : b;
    }
    *rest = tok;
    return c;
}

static int include_exists(const char *name, int quoted, File *from);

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
        v = pp_cond(&r, expr);
        if (r->kind != TK_EOF)
            error_tok(r, "extra token in #if expression");
    }
    return v;
}

/* --------------------------------------------------------------- includes */

static CondIncl *push_cond(Token *tok, int included)
{
    CondIncl *ci = xalloc(sizeof(CondIncl));
    ci->next = cond_incl;
    ci->ctx = IN_THEN;
    ci->tok = tok;
    ci->included = included;
    cond_incl = ci;
    return ci;
}

static Token *skip_cond_incl2(Token *tok)
{
    while (tok->kind != TK_EOF) {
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
    while (tok->kind != TK_EOF) {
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

static char *search_include(const char *name_in, int quoted, File *from, int *found_in_sys)
{
    char *name = fix_slashes(name_in);
    int i;
    if (found_in_sys)
        *found_in_sys = 0;
    if (name[0] == '/')
        return file_exists(name) ? path_normalize(name) : NULL;
    if (quoted && from) {
        char *dir = path_dir(from->name);
        char *p = path_join(dir, name);
        if (file_exists(p))
            return path_normalize(p);
    }
    for (i = 0; i < user_paths.len; i++) {
        char *p = path_join((char *)user_paths.data[i], name);
        if (file_exists(p))
            return path_normalize(p);
    }
    for (i = 0; i < sys_paths.len; i++) {
        char *p = path_join((char *)sys_paths.data[i], name);
        if (file_exists(p)) {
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
        return file_exists(name) ? path_normalize(name) : NULL;
    }
    if (quoted && from) {
        char *dir = path_dir(from);
        char *p = path_join(dir, name);
        vec_push(searched, dir);
        if (file_exists(p))
            return path_absolute(p);
    }
    for (i = 0; i < user_paths.len; i++) {
        char *p = path_join((char *)user_paths.data[i], name);
        vec_push(searched, user_paths.data[i]);
        if (file_exists(p))
            return path_absolute(p);
    }
    if (!quoted)
        return NULL;
    for (i = 0; i < sys_paths.len; i++) {
        char *p = path_join((char *)sys_paths.data[i], name);
        vec_push(searched, sys_paths.data[i]);
        if (file_exists(p))
            return path_absolute(p);
    }
    vec_push(searched, xstrdup("."));
    return file_exists(name) ? path_absolute(name) : NULL;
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
    guard = detect_include_guard(tok2);
    if (guard)
        map_put(&include_guards, norm, guard);
    return append(tok2, tok);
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

static Token *preprocess2(Token *tok)
{
    Token head, *cur = &head;
    memset(&head, 0, sizeof head);

    while (tok->kind != TK_EOF) {
        Token *start;
        if (expand_macro(&tok, tok))
            continue;

        if (!is_hash(tok)) {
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
            include_depth++;
            tok = include_file(tok, path, start->next->next);
            include_depth--;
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
                tok = skip_cond_incl(tok);
            continue;
        }

        if (tok_equal(tok, "ifdef")) {
            int defined = find_macro(tok->next) != NULL;
            push_cond(tok, defined);
            tok = skip_line(tok->next->next);
            if (!defined)
                tok = skip_cond_incl(tok);
            continue;
        }

        if (tok_equal(tok, "ifndef")) {
            int defined = find_macro(tok->next) != NULL;
            push_cond(tok, !defined);
            tok = skip_line(tok->next->next);
            if (defined)
                tok = skip_cond_incl(tok);
            continue;
        }

        if (tok_equal(tok, "elif")) {
            if (!cond_incl || cond_incl->ctx == IN_ELSE)
                fatal_tok(start, "stray #elif");
            cond_incl->ctx = IN_ELIF;
            if (!cond_incl->included && eval_const_expr(&tok, tok))
                cond_incl->included = 1;
            else
                tok = skip_cond_incl(tok);
            continue;
        }

        if (tok_equal(tok, "else")) {
            if (!cond_incl || cond_incl->ctx == IN_ELSE)
                fatal_tok(start, "stray #else");
            cond_incl->ctx = IN_ELSE;
            tok = skip_line(tok->next);
            if (cond_incl->included)
                tok = skip_cond_incl(tok);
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
            if (tok_equal(tok, "once")) {
                map_put(&pragma_once, path_normalize(start->file->name), (void *)1);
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
            char *name = read_include_filename(&tok, fn, &is_quoted);   /* tok: the next line */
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
                Token *num = tokenize(new_file(path, buf_take(&nb))), *t;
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
                        id = list->len;
                        vec_push(list, hint);
                        vec_push(list == &rom_textures ? &rom_texture_src : &rom_sound_src, found);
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
            /* #title "text" / #version 1.0 (v32c++): the ROM's name and version.  The last one seen wins. */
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
            if (is_title)
                rom_title = buf_take(&pb);
            else
                rom_version = buf_take(&pb);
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

    cur->next = tok;
    return head.next;
}

void cpp_define(const char *name, const char *value)
{
    char *src = xformat("#define %s %s\n", name, value);
    File *f = new_file("<command-line>", src);
    Token *t = tokenize(f);
    (void)preprocess2(t);
}

void cpp_undef(const char *name)
{
    undef_macro(name);
}

void cpp_init(void)
{
    char buf[64];
    time_t now = time(NULL);
    struct tm *tm = localtime(&now);
    static const char *mon[] = {"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"};

    memset(&macros, 0, sizeof macros);
    cond_incl = NULL;
    include_depth = 0;
    counter_value = 0;

    add_builtin("__FILE__", file_macro);
    add_builtin("__LINE__", line_macro);
    add_builtin("__COUNTER__", counter_macro);
    add_builtin("__BASE_FILE__", base_file_macro);
    add_builtin("__INCLUDE_LEVEL__", include_level_macro);

    cpp_define("__V32CC__", "1");
    cpp_define("__VIRCON32__", "1");
    cpp_define("__STDC__", "1");
    cpp_define("__STDC_VERSION__", "199901L");
    cpp_define("__STDC_HOSTED__", opt_hosted ? "1" : "0");
    cpp_define("__WORD_SIZE__", "1");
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
}
