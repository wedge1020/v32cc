/* tokenize.c -- turn a source file into a list of preprocessing tokens. */
#include "v32cc.h"
#include <ctype.h>

static int file_count;

/* A File lives as long as the compiler does: tokens (and macro bodies) point to it. */
File *new_file(const char *name, char *contents)
{
    Arena *sv = perm_enter();
    File *f = xalloc(sizeof(File));
    f->name = xstrdup(name);
    f->contents = contents;
    f->file_no = file_count++;
    perm_leave(sv);
    return f;
}

/* A File for text the compiler made itself (a stringized argument, a pasted token, __LINE__): it only has to last as
 * long as the tokens made from it, so it comes from the current arena. */
File *new_temp_file(const char *name, char *contents)
{
    File *f = xalloc(sizeof(File));
    f->name = xstrdup(name);
    f->contents = contents;
    f->file_no = file_count++;
    return f;
}

int tok_equal(Token *t, const char *op)
{
    int i, n = t->len;
    if (n <= 0 || t->loc[0] != op[0])           /* most calls fail on the first character */
        return 0;
    for (i = 1; i < n; i++)
        if (t->loc[i] != op[i])                 /* op's NUL differs from any token character: no read past op */
            return 0;
    return op[n] == 0 && (t->kind == TK_PUNCT || t->kind == TK_IDENT || t->kind == TK_KEYWORD);
}

Token *tok_skip(Token *t, const char *op)
{
    if (!tok_equal(t, op))
        fatal_tok(t, "expected '%s'", op);
    return t->next;
}

int tok_consume(Token **rest, Token *t, const char *op)
{
    if (tok_equal(t, op)) {
        *rest = t->next;
        return 1;
    }
    *rest = t;
    return 0;
}

char *tok_str(Token *t)
{
    return xstrndup(t->loc, t->len);
}

/* Tokens of the declaration being parsed live in tok_arena while the front end streams (VM-4); otherwise they are
 * permanent like everything else. */
Arena tok_arena;
int tok_arena_on;
int tok_stream_on;                      /* the streaming preprocessor: tokens go where the line's other data goes */

static void *tok_alloc(size_t n)
{
    return arena_alloc(tok_arena_on ? &tok_arena : tok_stream_on ? cur_arena : arena_permanent(), n);
}

/* a token that must outlive the declaration it came from (diagnostics at a global, a member, a parameter name) */
Token *keep_token(Token *t)
{
    Token *c;
    if (!t || !tok_arena_on)
        return t;
    c = arena_alloc(arena_permanent(), sizeof(Token));
    *c = *t;
    c->next = NULL;
    c->origin = NULL;
    return c;
}

static Token *new_token(TokenKind kind, File *f, char *start, char *end)
{
    Token *t = tok_alloc(sizeof(Token));
    t->kind = kind;
    t->loc = start;
    t->len = (int)(end - start);
    t->file = f;
    return t;
}

Token *new_eof(Token *at)
{
    Token *t = tok_alloc(sizeof(Token));
    t->kind = TK_EOF;
    if (at) {
        t->file = at->file;
        t->line = at->line;
        t->col = at->col;
        t->loc = at->loc;
    }
    return t;
}

Token *copy_token(Token *t)
{
    Token *c = tok_alloc(sizeof(Token));
    *c = *t;
    c->next = NULL;
    return c;
}

/* Delete backslash-newline pairs.  Each deletion is remembered so that the
 * next real newline is followed by as many extra newlines, which keeps the
 * line numbers of everything after the splice correct. */
static void splice_lines(char *p)
{
    char *q = p;
    int pending = 0;
    while (*p) {
        if (p[0] == '\\' && p[1] == '\n') {
            p += 2;
            pending++;
        } else if (p[0] == '\\' && p[1] == '\r' && p[2] == '\n') {
            p += 3;
            pending++;
        } else if (p[0] == '\r' && p[1] == '\n') {
            p++;
        } else if (*p == '\n') {
            *q++ = *p++;
            while (pending > 0) {
                *q++ = '\n';
                pending--;
            }
        } else {
            *q++ = *p++;
        }
    }
    while (pending-- > 0)
        *q++ = '\n';
    *q = 0;
}

static int is_ident_start(int c)
{
    return isalpha(c) || c == '_' || c == '$' || c >= 128;
}

static int is_ident_char(int c)
{
    return is_ident_start(c) || isdigit(c);
}

static int hex_val(int c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}

/* Reads one (possibly escaped) character starting at *pp, advancing it. */
static int read_escaped(File *f, int line, int col, char **pp)
{
    char *p = *pp;
    int c;
    if (*p != '\\') {
        c = (unsigned char)*p++;
        *pp = p;
        return c;
    }
    p++;
    if (opt_stock_dialect) {
        /* The stock compiler's escapes: \n \r \t \\ \' \" and \x with exactly two hex digits; any other
         * character stands for itself, with a warning (so '\0' is '0'), as in its VirconCLexer.cpp. */
        switch (*p) {
        case 'n': c = 10; p++; break;
        case 'r': c = 13; p++; break;
        case 't': c = 9; p++; break;
        case 'x':
            if (hex_val((unsigned char)p[1]) >= 0 && hex_val((unsigned char)p[2]) >= 0) {
                c = hex_val((unsigned char)p[1]) * 16 + hex_val((unsigned char)p[2]);
                p += 3;
            } else {
                error_at(f, line, col, "bad hexadecimal character (expected 2 hex digits)");
                c = 0;
                p++;
            }
            break;
        case 0:
            c = '\\';
            break;
        case '\\': case '\'': case '"':
            c = (unsigned char)*p++;
            break;
        default:
            warn_at(f, line, col, "unknown escape character '\\%c': the stock compiler reads it as '%c'", *p, *p);
            c = (unsigned char)*p++;
            break;
        }
        *pp = p;
        return c;
    }
    switch (*p) {
    case 'a': c = 7; p++; break;
    case 'b': c = 8; p++; break;
    case 'f': c = 12; p++; break;
    case 'n': c = 10; p++; break;
    case 'r': c = 13; p++; break;
    case 't': c = 9; p++; break;
    case 'v': c = 11; p++; break;
    case 'e': c = 27; p++; break;
    case 'x': {
        int v = 0, n = 0;
        p++;
        while (hex_val((unsigned char)*p) >= 0) {
            v = (int)((unsigned)v * 16u + (unsigned)hex_val((unsigned char)*p));
            p++;
            n++;
        }
        if (!n)
            error_at(f, line, col, "\\x used with no following hex digits");
        c = v;
        break;
    }
    case '0': case '1': case '2': case '3':
    case '4': case '5': case '6': case '7': {
        int v = 0, n = 0;
        while (n < 3 && *p >= '0' && *p <= '7') {
            v = v * 8 + (*p - '0');
            p++;
            n++;
        }
        c = v;
        break;
    }
    case 0:
        c = '\\';
        break;
    default:
        c = (unsigned char)*p++;
        break;
    }
    *pp = p;
    return c;
}

/* ---- character and string literal prefixes (L u8 u U) and universal character names -------------------------------- */

/* The length of the encoding prefix of a literal that starts at p and whose quote is `quote`, or -1 if p is not the
 * start of such a literal.  *kind: 0 none, 1 L, 2 u8, 3 u (UTF-16 units), 4 U (code points). */
static int lit_prefix(const char *p, int quote, int *kind)
{
    *kind = 0;
    if (*p == quote)
        return 0;
    if (p[0] == 'L' && p[1] == quote) { *kind = 1; return 1; }
    if (p[0] == 'u' && p[1] == '8' && p[2] == quote) { *kind = 2; return 2; }
    if (p[0] == 'u' && p[1] == quote) { *kind = 3; return 1; }
    if (p[0] == 'U' && p[1] == quote) { *kind = 4; return 1; }
    return -1;
}

static void unit_push(int **data, int *n, int *cap, int v)
{
    if (*n + 2 > *cap) {
        int *nd;
        int oc = *cap;
        *cap = oc * 2;
        nd = xalloc(sizeof(int) * (size_t)*cap);
        memcpy(nd, *data, sizeof(int) * (size_t)*n);
        xfree(*data, sizeof(int) * (size_t)oc);
        *data = nd;
    }
    (*data)[(*n)++] = v;
}

/* one character (code point) of a literal: UTF-8 in the source is decoded, \\u and \\U are read */
static int read_cp(File *f, int line, int col, char **pp, int *is_ucn)
{
    char *p = *pp;
    unsigned c = (unsigned char)*p;
    *is_ucn = 0;
    if (c == '\\' && (p[1] == 'u' || p[1] == 'U')) {
        int nd = p[1] == 'u' ? 4 : 8, i;
        unsigned v = 0;
        p += 2;
        for (i = 0; i < nd; i++) {
            if (hex_val((unsigned char)*p) < 0) {
                error_at(f, line, col, "incomplete universal character name");
                break;
            }
            v = v * 16u + (unsigned)hex_val((unsigned char)*p);
            p++;
        }
        *pp = p;
        *is_ucn = 1;
        return (int)v;
    }
    if (c >= 0xC0 && c < 0xF8) {
        int extra = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1, i;
        unsigned v = c & (0x3Fu >> extra);
        for (i = 1; i <= extra; i++) {
            if (((unsigned char)p[i] & 0xC0) != 0x80)
                break;
            v = (v << 6) | ((unsigned char)p[i] & 0x3Fu);
        }
        if (i > extra) {
            *pp = p + extra + 1;
            return (int)v;
        }
    }
    return read_escaped(f, line, col, pp);
}

static void push_cp(int **data, int *n, int *cap, int cp, int kind)
{
    if (kind == 1 || kind == 4) {
        unit_push(data, n, cap, cp);
    } else if (kind == 3) {
        if (cp >= 0x10000) {
            unsigned v = (unsigned)cp - 0x10000u;
            unit_push(data, n, cap, (int)(0xD800u + (v >> 10)));
            unit_push(data, n, cap, (int)(0xDC00u + (v & 0x3FFu)));
        } else {
            unit_push(data, n, cap, cp);
        }
    } else if (cp < 0x80) {
        unit_push(data, n, cap, cp);
    } else if (cp < 0x800) {
        unit_push(data, n, cap, 0xC0 | (cp >> 6));
        unit_push(data, n, cap, 0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        unit_push(data, n, cap, 0xE0 | (cp >> 12));
        unit_push(data, n, cap, 0x80 | ((cp >> 6) & 0x3F));
        unit_push(data, n, cap, 0x80 | (cp & 0x3F));
    } else {
        unit_push(data, n, cap, 0xF0 | (cp >> 18));
        unit_push(data, n, cap, 0x80 | ((cp >> 12) & 0x3F));
        unit_push(data, n, cap, 0x80 | ((cp >> 6) & 0x3F));
        unit_push(data, n, cap, 0x80 | (cp & 0x3F));
    }
}

static const char *puncts[] = {
    "<<=", ">>=", "...", "==", "!=", "<=", ">=", "->", "+=", "-=", "*=", "/=",
    "%=", "&=", "|=", "^=", "&&", "||", "<<", ">>", "++", "--", "##", NULL
};

static int read_punct(char *p)
{
    int i, n;
    const char *q;
    for (i = 0; puncts[i]; i++) {
        q = puncts[i];
        if (q[0] != p[0] || q[1] != p[1])     /* every entry is 2 or 3 characters */
            continue;
        if (q[2] == 0)
            return 2;
        if (q[2] == p[2])
            return 3;
    }
    (void)n;
    return ispunct((unsigned char)*p) ? 1 : 0;
}


/* `# 12 "file"` line markers, as written by -E (docs/STAGES.md): the next line is line 12 of "file".  A trailing
 * flag 1 (entering an include) marks "file" as a header.  Returns the end of the marker line, or NULL when
 * the text at p is not one (then the preprocessor sees it as before). */
static Map marker_headers;

static char *read_linemarker(char *p, int *line_out, char **name_out, int *flag_header)
{
    marker_headers.perm = 1;
    char *q = p + 1;
    static Buf b;                       /* scratch, reused: the name is looked up, not kept (VM-1) */
    long n;
    if (!b.data) {                      /* the scratch outlives every line: allocate it (and any growth, below) permanently */
        Arena *sv = perm_enter();
        int i;
        for (i = 0; i < 256; i++)       /* room for any file name (a longer one would grow it in the line's arena) */
            buf_putc(&b, 0);
        perm_leave(sv);
    }
    int is_line = 0;
    b.len = 0;
    b.data[0] = 0;
    while (*q == ' ' || *q == '\t')
        q++;
    if (!strncmp(q, "line", 4) && (q[4] == ' ' || q[4] == '\t')) {
        /* ISO C's #line N ["file"] (C99 6.10.4), as flex and bison write it; read like a marker, so it applies even in a
         * group that #if skips, and its operands are not macro-expanded (both are rare; docs/DESIGN.md) */
        is_line = 1;
        q += 4;
        while (*q == ' ' || *q == '\t')
            q++;
    }
    if (!isdigit((unsigned char)*q))
        return NULL;
    n = strtol(q, &q, 10);
    if (is_line && (*q == '\n' || *q == 0 || ((*q == ' ' || *q == '\t') && q[strspn(q, " \t")] == '\n'))) {
        while (*q && *q != '\n')
            q++;
        *flag_header = 0;
        *line_out = (int)n;
        *name_out = NULL;           /* #line N: the same file */
        return q;
    }
    if (*q != ' ' && *q != '\t')
        return NULL;
    while (*q == ' ' || *q == '\t')
        q++;
    if (*q != '"')
        return NULL;
    {
        Arena *sv = perm_enter();       /* b outlives the line: a name over 256 characters must grow it permanently too */
        for (q++; *q && *q != '"' && *q != '\n'; q++) {
            if (*q == '\\' && q[1] && q[1] != '\n')
                q++;
            buf_putc(&b, *q);
        }
        perm_leave(sv);
    }
    if (*q != '"')
        return NULL;
    q++;
    *flag_header = 0;
    while (*q && *q != '\n') {
        if (*q == '1')
            *flag_header = 1;
        q++;
    }
    *line_out = (int)n;
    *name_out = b.data;
    return q;
}

/* The tokenizer's state, so that it can be asked for one token at a time (lex_token) and the front end can read the
 * text a declaration at a time (lex_decl). */
struct Lexer {
    char *p, *line_start;
    int line, at_bol, has_space, delta;
    File *f, *orig;
    int stop_bol;                       /* lex_token stops before a token that starts a line (lex_line) */
    Map marker_files;
    Token peek;                         /* a token read ahead by lex_decl (kept by value: its declaration's tokens are released) */
    int has_peek;
};

static void lexer_init(Lexer *L, File *f)
{
    memset(L, 0, sizeof *L);
    L->p = f->contents;
    L->line = 1;
    L->at_bol = 1;
    L->f = L->orig = f;
    splice_lines(L->p);
    L->line_start = L->p;
}

/* the next token, or NULL at the end of the text */
static Token *lex_token(Lexer *L)
{
    char *p = L->p;
    char *line_start = L->line_start;
    int line = L->line;
    int at_bol = L->at_bol, has_space = L->has_space;
    int delta = L->delta;
    File *f = L->f;
    File *orig = L->orig;
    Map *marker_files = &L->marker_files;
    while (*p) {
        Token *t = NULL;
        int col = (int)(p - line_start) + 1;
        int plen, lkind;

        if (!strncmp(p, "//", 2)) {
            p += 2;
            while (*p && *p != '\n')
                p++;
            has_space = 1;
            continue;
        }
        if (!strncmp(p, "/*", 2)) {
            char *q = p + 2;
            int startline = line, startcol = col;
            while (*q && strncmp(q, "*/", 2)) {
                if (*q == '\n') {
                    line++;
                    line_start = q + 1;
                }
                q++;
            }
            if (!*q) {
                error_at(f, startline + delta, startcol, "unterminated comment");
                break;
            }
            p = q + 2;
            has_space = 1;
            continue;
        }
        if (*p == '#' && at_bol) {
            int mline, hdr;
            char *mname;
            char *e = read_linemarker(p, &mline, &mname, &hdr);
            if (e && !mname) {
                delta = mline - (line + 1);     /* #line N */
                p = e;
                continue;
            }
            if (e) {
                /* one File per name, not one per marker (VM-1): fs.c has 386 markers and about 40 files */
                f = map_get(marker_files, mname);
                if (!f) {
                    f = new_file(mname, orig->contents);
                    map_put(marker_files, f->name, f);
                }
                if (hdr)
                    map_put(&marker_headers, f->name, (void *)1);
                f->is_header = orig->is_header || map_get(&marker_headers, f->name) != NULL;
                delta = mline - (line + 1);
                p = e;
                continue;
            }
        }
        if (*p == '\n') {
            p++;
            line++;
            line_start = p;
            at_bol = 1;
            has_space = 0;
            continue;
        }
        if (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\f' || *p == '\v') {
            p++;
            has_space = 1;
            continue;
        }

        if (L->stop_bol && at_bol) {
            /* the first token of the next line: not this call's */
            L->p = p; L->line_start = line_start; L->line = line; L->at_bol = at_bol; L->has_space = has_space;
            L->delta = delta; L->f = f;
            return NULL;
        }
        if (isdigit((unsigned char)*p) || (*p == '.' && isdigit((unsigned char)p[1]))) {
            char *q = p;
            for (;;) {
                if (q[0] && q[1] && strchr("eEpP", q[0]) && strchr("+-", q[1]))
                    q += 2;
                else if (q[0] == '\'' && isalnum((unsigned char)q[1]) && q > p)
                    q += 2;                 /* C23 digit separator */
                else if (isalnum((unsigned char)*q) || *q == '.' || *q == '_')
                    q++;
                else
                    break;
            }
            t = new_token(TK_PPNUM, f, p, q);
            p = q;
        } else if ((plen = lit_prefix(p, '"', &lkind)) >= 0) {
            char *q = p + plen + 1;
            int cap = 16, n = 0;
            int *data = xalloc(sizeof(int) * (size_t)cap);
            while (*q != '"') {
                int cp, ucn;
                if (*q == '\n' || !*q) {
                    error_at(f, line + delta, col, "unterminated string literal");
                    break;
                }
                if (lkind == 0) {
                    /* narrow: source bytes stay one word each; \u names become UTF-8 */
                    if (q[0] == '\\' && (q[1] == 'u' || q[1] == 'U')) {
                        cp = read_cp(f, line + delta, col, &q, &ucn);
                        push_cp(&data, &n, &cap, cp, 0);
                    } else {
                        unit_push(&data, &n, &cap, read_escaped(f, line + delta, col, &q));
                    }
                } else if (lkind == 2 && !(q[0] == '\\' && (q[1] == 'u' || q[1] == 'U'))) {
                    unit_push(&data, &n, &cap, read_escaped(f, line + delta, col, &q));
                } else {
                    cp = read_cp(f, line + delta, col, &q, &ucn);
                    push_cp(&data, &n, &cap, cp, lkind);
                }
            }
            if (*q == '"')
                q++;
            t = new_token(TK_STR, f, p, q);
            t->sdata = data;
            t->slen = n;
            t->strpfx = lkind;
            p = q;
        } else if ((plen = lit_prefix(p, '\'', &lkind)) >= 0) {
            char *q = p + plen + 1;
            unsigned v = 0;
            int n = 0;
            while (*q != '\'') {
                if (*q == '\n' || !*q) {
                    error_at(f, line + delta, col, "unterminated character literal");
                    break;
                }
                if (lkind == 1 || lkind == 3 || lkind == 4) {
                    int ucn;
                    v = (unsigned)read_cp(f, line + delta, col, &q, &ucn);
                    if (lkind == 3 && v > 0xFFFFu)
                        error_at(f, line + delta, col, "character is too large for a char16_t constant");
                } else {
                    v = (v << 8) | ((unsigned)read_escaped(f, line + delta, col, &q) & 0xFFu);
                }
                n++;
            }
            if (*q == '\'')
                q++;
            if (n == 0)
                error_at(f, line + delta, col, "empty character constant");
            t = new_token(TK_NUM, f, p, q);
            /* a single character keeps its full escaped value (\xFF etc.) */
            t->ival = (long long)(int)v;
            t->fval = 0;
            t->ty = lkind == 3 || lkind == 4 ? ty_uint : ty_int;
            p = q;
        } else if (is_ident_start((unsigned char)*p)) {
            char *q = p + 1;
            while (is_ident_char((unsigned char)*q))
                q++;
            t = new_token(TK_IDENT, f, p, q);
            p = q;
        } else {
            int n = read_punct(p);
            if (!n) {
                error_at(f, line + delta, col, "invalid character '%c'", *p);
                p++;
                continue;
            }
            t = new_token(TK_PUNCT, f, p, p + n);
            p += n;
        }

        t->line = line + delta;
        t->col = col;
        t->at_bol = at_bol;
        t->has_space = has_space;
        at_bol = 0;
        has_space = 0;
        L->p = p;
        L->line_start = line_start;
        L->line = line;
        L->at_bol = at_bol;
        L->has_space = has_space;
        L->delta = delta;
        L->f = f;
        return t;
    }
    L->p = p;
    L->line_start = line_start;
    L->line = line;
    L->at_bol = at_bol;
    L->has_space = has_space;
    L->delta = delta;
    L->f = f;
    return NULL;
}

Lexer *lexer_new(File *f)
{
    Arena *sv = perm_enter();
    Lexer *L = xalloc(sizeof(Lexer));
    lexer_init(L, f);
    L->marker_files.perm = 1;
    perm_leave(sv);
    return L;
}

/* The tokens of the next line of the text (a logical line: continuations are spliced), NULL at the end.  The first has
 * at_bol; the list ends at the last token of the line (its next is NULL).  The preprocessor reads a line at a time. */
Token *lex_line(Lexer *L, File **file_out)
{
    Token *first = lex_token(L), *cur, *t;
    if (!first)
        return NULL;
    cur = first;
    L->stop_bol = 1;
    while ((t = lex_token(L)) != NULL)
        cur = cur->next = t;
    L->stop_bol = 0;
    cur->next = NULL;
    if (file_out)
        *file_out = L->f;
    return first;
}

int lexer_done(Lexer *L)
{
    return !*L->p && !L->has_peek;
}

static int punct_is(Token *t, const char *op)
{
    return t->kind == TK_PUNCT && tok_equal(t, op);
}

/* The tokens of the next external declaration, ending with an end token; NULL when the text is used up (VM-4).
 * The front end that reads text which is already expanded takes a declaration at a time and releases its tokens.
 * A declaration ends at a `;` outside every bracket, or at the `}` of a function body (a `{` outside every bracket
 * that follows a `)`, or the parameter declarations of a K&R definition).  A `}` that follows a `)` and is itself
 * followed by `,`, `=` or an operator was a compound literal, not a body: the declaration goes on. */
Token *lex_decl(Lexer *L)
{
    Token head, *cur = &head, *t, *last = NULL;
    int brace = 0, paren = 0, brack = 0;
    int body_open = 0;                  /* the `{` that took brace from 0 looks like a function body */
    int knr = 0, after_close = 0;
    memset(&head, 0, sizeof head);
    for (;;) {
        int end = 0;
        if (L->has_peek) {
            t = tok_alloc(sizeof(Token));
            *t = L->peek;
            t->next = NULL;
            L->has_peek = 0;
        } else {
            t = lex_token(L);
        }
        if (!t)
            break;
        if (after_close) {
            /* the `)` that closed the first declarator: an identifier or a type after it starts K&R declarations */
            after_close = 0;
            if ((t->kind == TK_IDENT || t->kind == TK_KEYWORD) && !tok_equal(t, "__attribute__") &&
                !tok_equal(t, "__attribute") && !tok_equal(t, "asm") && !tok_equal(t, "__asm__") &&
                !tok_equal(t, "__asm") && !tok_equal(t, "_Noreturn") && !tok_equal(t, "__extension__"))
                knr = 1;
        }
        cur = cur->next = t;
        if (t->kind == TK_PUNCT && t->len == 1) {
            switch (t->loc[0]) {
            case '(': paren++; break;
            case ')':
                if (paren > 0)
                    paren--;
                if (paren == 0 && brace == 0 && brack == 0 && !knr)
                    after_close = 1;
                break;
            case '[': brack++; break;
            case ']': if (brack > 0) brack--; break;
            case '{':
                if (brace == 0)
                    body_open = paren == 0 && last && ((punct_is(last, ")")) || (knr && punct_is(last, ";")));
                brace++;
                break;
            case '}':
                if (brace > 0)
                    brace--;
                if (brace == 0 && body_open && paren == 0) {
                    /* a body, or a compound literal: look at what follows */
                    Token *n = lex_token(L);
                    if (n && n->kind == TK_PUNCT && (punct_is(n, ";"))) {
                        cur = cur->next = n;
                        end = 1;
                    } else if (n && n->kind == TK_PUNCT && !punct_is(n, "{") && !punct_is(n, "}") && !punct_is(n, "#") &&
                               !punct_is(n, "(") && !punct_is(n, "*")) {
                        cur = cur->next = n;        /* `,` `=` `)` `[` `.` ...: not a body, the declaration goes on */
                        body_open = 0;
                    } else {
                        if (n) {
                            L->peek = *n;
                            L->has_peek = 1;
                        }
                        end = 1;
                    }
                    if (!end)
                        break;
                }
                break;
            case ';':
                if (brace == 0 && paren == 0 && brack == 0 && !knr)
                    end = 1;
                break;
            }
        }
        last = cur;
        if (end)
            break;
    }
    if (cur == &head)
        return NULL;
    cur->next = new_eof(cur);
    cur->next->file = cur->file;
    cur->next->line = cur->line;
    cur->next->at_bol = 1;
    return head.next;
}

Token *tokenize(File *f)
{
    Lexer L;
    Token head, *cur = &head, *t;
    memset(&head, 0, sizeof head);
    lexer_init(&L, f);
    while ((t = lex_token(&L)) != NULL)
        cur = cur->next = t;
    cur->next = new_eof(cur->kind == TK_EOF ? cur : NULL);
    cur->next->file = L.f;
    cur->next->line = L.line + L.delta;
    cur->next->at_bol = 1;
    return head.next;
}

Token *tokenize_file(const char *path, File **out)
{
    return tokenize_contents(path, read_file(path), out);
}

/* the same, for text the caller has already read (main.c reads a source once to see whether it is an object) */
File *open_source(const char *path, char *contents)
{
    int is_stdin = !strcmp(path, "-");     /* standard input: no dependency, named <stdin> in messages */
    if (!contents)
        return NULL;
    stats_input += (long)strlen(contents);
    if (!is_stdin)
        dep_add(path);
    return new_file(is_stdin ? "<stdin>" : path, contents);
}

Token *tokenize_contents(const char *path, char *contents, File **out)
{
    File *f = open_source(path, contents);
    if (!f)
        return NULL;
    if (out)
        *out = f;
    return tokenize(f);
}


/* Would printing b directly after a (no space) read back as different tokens?  -E uses it so that its output
 * can be fed to the front end: `-` `-x` from a macro must not become `--x`. */
int tokens_would_join(Token *a, Token *b)
{
    char buf[64];
    int la, fb, lb;
    if (!a || a->len <= 0 || b->len <= 0)
        return 0;
    la = (unsigned char)a->loc[a->len - 1];
    fb = (unsigned char)b->loc[0];
    lb = (unsigned char)b->loc[b->len - 1];
    (void)lb;
    if (is_ident_char(la) && is_ident_char(fb))
        return 1;
    if (a->kind == TK_PPNUM && (fb == '.' || ((la == 'e' || la == 'E' || la == 'p' || la == 'P') && (fb == '+' || fb == '-'))))
        return 1;
    if (la == '.' && isdigit(fb))
        return 1;
    if (a->kind == TK_IDENT && (fb == '"' || fb == '\'') &&
        ((a->len == 1 && (la == 'L' || la == 'u' || la == 'U')) || (a->len == 2 && a->loc[0] == 'u' && a->loc[1] == '8')))
        return 1;
    if (la == '/' && (fb == '/' || fb == '*'))
        return 1;
    if (a->kind == TK_PUNCT && ispunct(fb) && a->len < 3 && a->len + 1 < (int)sizeof buf) {
        memcpy(buf, a->loc, (size_t)a->len);
        buf[a->len] = (char)fb;
        buf[a->len + 1] = b->len > 1 ? b->loc[1] : 0;
        buf[a->len + 2] = 0;
        return read_punct(buf) > a->len;
    }
    return 0;
}

/* ---- loop hints (docs/HINTS.md) ---------------------------------------------------------------------------- */

long long loop_pending;

/* The words of a loop pragma, from t to the end of the line: hot, cold, nounroll, unroll [N|full].  `unroll` alone
 * means "as far as it can go"; a count of 0 or 1 means no unrolling.  Later words win; the result waits in loop_pending
 * for the next token. */
Token *loop_pragma_line(Token *t)
{
    int heat = LOOP_HINT_HEAT(loop_pending), unroll = LOOP_HINT_UNROLL(loop_pending);
    while (!t->at_bol && t->kind != TK_EOF) {
        if (tok_equal(t, "hot")) {
            heat = LOOP_HEAT_HOT;
        } else if (tok_equal(t, "cold")) {
            heat = LOOP_HEAT_COLD;
        } else if (tok_equal(t, "nounroll")) {
            unroll = LOOP_UNROLL_NO;
        } else if (tok_equal(t, "unroll")) {
            Token *a = t->next;
            unroll = LOOP_UNROLL_FULL;
            if (!a->at_bol && a->kind != TK_EOF) {
                if (tok_equal(a, "full")) {
                    t = a;
                } else if (a->kind == TK_PPNUM || a->kind == TK_NUM) {
                    long n = strtol(tok_str(a), NULL, 0);
                    unroll = n <= 1 ? LOOP_UNROLL_NO : n > LOOP_UNROLL_MAXN ? LOOP_UNROLL_MAXN : (int)n;
                    t = a;
                }
            }
        }                                       /* anything else on the line is ignored */
        t = t->next;
    }
    loop_pending = LOOP_HINT(heat, unroll);
    return t;
}

/* The token after the pragma(s): a loop keyword takes the hints, anything else drops them. */
void loop_pragma_apply(Token *t)
{
    if (!loop_pending)
        return;
    if ((t->kind == TK_IDENT || t->kind == TK_KEYWORD) &&
        (tok_equal(t, "for") || tok_equal(t, "while") || tok_equal(t, "do")))
        t->ival = loop_pending;
    loop_pending = 0;
}

/* `#pragma v32cc texture "file"` / `sound "file"`: how -E hands the ROM resources the preprocessor collected
 * (#texture, #sound) to the front end.  t is the token after `v32cc`; returns the first token after the line. */
Token *rom_pragma_line(Token *t)
{
    Vec *list = NULL;
    Token *s = t->next;
    if (tok_equal(t, "loop"))               /* `#pragma v32cc loop hot|cold|unroll [N]|nounroll` */
        return loop_pragma_line(s);
    if ((tok_equal(t, "title") || tok_equal(t, "version")) && s->kind == TK_STR && !s->at_bol) {
        Buf b;                              /* `#pragma v32cc title "text"`: #title / #version handed over by -E */
        int i;
        memset(&b, 0, sizeof b);
        for (i = 0; i < s->slen; i++)
            buf_putc(&b, s->sdata[i]);
        set_rom_hint(tok_equal(t, "title"), buf_take(&b), s, NULL);
        for (s = s->next; !s->at_bol && s->kind != TK_EOF; s = s->next)
            ;
        return s;
    }
    if (tok_equal(t, "texture"))
        list = &rom_textures;
    else if (tok_equal(t, "sound"))
        list = &rom_sounds;
    if (list && s->kind == TK_STR && !s->at_bol) {
        Buf b;
        char *hint;
        char *where = NULL;
        Token *w = s->next;                     /* an optional second string: where the file is, as the preprocessor found it */
        int i, k, have = -1;
        Vec *srcs = list == &rom_textures ? &rom_texture_src : &rom_sound_src;
        memset(&b, 0, sizeof b);
        for (i = 0; i < s->slen; i++)
            buf_putc(&b, s->sdata[i]);
        hint = buf_take(&b);
        if (w->kind == TK_STR && !w->at_bol) {
            Buf wb;
            memset(&wb, 0, sizeof wb);
            for (i = 0; i < w->slen; i++)
                buf_putc(&wb, w->sdata[i]);
            where = buf_take(&wb);
        }
        for (k = 0; k < list->len; k++)
            if (!strcmp(list->data[k], hint))
                have = k;
        {
            Arena *sv = perm_enter();           /* the lists outlive the arena of the line being read */
            rom_textures.perm = rom_sounds.perm = rom_texture_src.perm = rom_sound_src.perm = 1;
            if (have < 0) {
                vec_push(list, xstrdup(hint));
                vec_push(srcs, where ? xstrdup(where) : NULL);
            } else if (where && !srcs->data[have]) {
                srcs->data[have] = xstrdup(where);
            }
            perm_leave(sv);
        }
    }
    while (!t->at_bol && t->kind != TK_EOF)
        t = t->next;
    return t;
}

/* Drop the `#pragma v32cc ...` lines from a token list that did not go through preprocess() (the front end
 * reading -E output), applying them. */
Token *take_rom_pragmas(Token *tok)
{
    Token head, *cur = &head;
    head.next = tok;
    while (cur->next && cur->next->kind != TK_EOF) {
        Token *t = cur->next;
        if (t->at_bol && tok_equal(t, "#") && tok_equal(t->next, "pragma") && !t->next->at_bol &&
            tok_equal(t->next->next, "v32cc") && !t->next->next->at_bol) {
            Token *e = t->next->next->next;
            if (e->at_bol || e->kind == TK_EOF) {
                cur->next = e;
                continue;
            }
            cur->next = rom_pragma_line(e);
            continue;
        }
        loop_pragma_apply(t);
        cur = t;
    }
    return head.next;
}
