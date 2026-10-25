/* tokenize.c -- turn a source file into a list of preprocessing tokens. */
#include "v32cc.h"
#include <ctype.h>

static Vec all_files;

File **get_files(void)
{
    return (File **)all_files.data;
}

File *new_file(const char *name, char *contents)
{
    File *f = xalloc(sizeof(File));
    f->name = xstrdup(name);
    f->contents = contents;
    f->file_no = all_files.len;
    vec_push(&all_files, f);
    return f;
}

int tok_equal(Token *t, const char *op)
{
    return (int)strlen(op) == t->len && !memcmp(t->loc, op, (size_t)t->len) &&
           (t->kind == TK_PUNCT || t->kind == TK_IDENT || t->kind == TK_KEYWORD);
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

static Token *new_token(TokenKind kind, File *f, char *start, char *end)
{
    Token *t = xalloc(sizeof(Token));
    t->kind = kind;
    t->loc = start;
    t->len = (int)(end - start);
    t->file = f;
    return t;
}

Token *new_eof(Token *at)
{
    Token *t = xalloc(sizeof(Token));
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
    Token *c = xalloc(sizeof(Token));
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

static const char *puncts[] = {
    "<<=", ">>=", "...", "==", "!=", "<=", ">=", "->", "+=", "-=", "*=", "/=",
    "%=", "&=", "|=", "^=", "&&", "||", "<<", ">>", "++", "--", "##", NULL
};

static int read_punct(char *p)
{
    int i;
    for (i = 0; puncts[i]; i++) {
        int n = (int)strlen(puncts[i]);
        if (!strncmp(p, puncts[i], (size_t)n))
            return n;
    }
    return ispunct((unsigned char)*p) ? 1 : 0;
}


/* `# 12 "file"` line markers, as written by -E (docs/STAGES.md): the next line is line 12 of "file".  A trailing
 * flag 1 (entering an include) marks "file" as a header.  Returns the end of the marker line, or NULL when
 * the text at p is not one (then the preprocessor sees it as before). */
static Map marker_headers;

static char *read_linemarker(char *p, int *line_out, char **name_out, int *flag_header)
{
    char *q = p + 1;
    Buf b;
    long n;
    memset(&b, 0, sizeof b);
    while (*q == ' ' || *q == '\t')
        q++;
    if (!isdigit((unsigned char)*q))
        return NULL;
    n = strtol(q, &q, 10);
    if (*q != ' ' && *q != '\t')
        return NULL;
    while (*q == ' ' || *q == '\t')
        q++;
    if (*q != '"')
        return NULL;
    for (q++; *q && *q != '"' && *q != '\n'; q++) {
        if (*q == '\\' && q[1] && q[1] != '\n')
            q++;
        buf_putc(&b, *q);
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
    *name_out = buf_take(&b);
    return q;
}

Token *tokenize(File *f)
{
    char *p = f->contents;
    char *line_start = p;
    int line = 1;
    int at_bol = 1, has_space = 0;
    int delta = 0;                      /* added to the physical line: set by a line marker */
    File *orig = f;
    Token head, *cur = &head;
    memset(&head, 0, sizeof head);

    splice_lines(p);
    line_start = p;

    while (*p) {
        Token *t = NULL;
        int col = (int)(p - line_start) + 1;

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
            if (e) {
                if (hdr)
                    map_put(&marker_headers, mname, (void *)1);
                f = new_file(mname, orig->contents);
                f->is_header = orig->is_header || map_get(&marker_headers, mname) != NULL;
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

        if (isdigit((unsigned char)*p) || (*p == '.' && isdigit((unsigned char)p[1]))) {
            char *q = p;
            for (;;) {
                if (q[0] && q[1] && strchr("eEpP", q[0]) && strchr("+-", q[1]))
                    q += 2;
                else if (isalnum((unsigned char)*q) || *q == '.' || *q == '_')
                    q++;
                else
                    break;
            }
            t = new_token(TK_PPNUM, f, p, q);
            p = q;
        } else if (*p == '"' || (p[0] == 'L' && p[1] == '"')) {
            char *q = p + (*p == 'L' ? 2 : 1);
            int cap = 16, n = 0;
            int *data = xalloc(sizeof(int) * (size_t)cap);
            while (*q != '"') {
                if (*q == '\n' || !*q) {
                    error_at(f, line + delta, col, "unterminated string literal");
                    break;
                }
                if (n + 2 > cap) {
                    int *nd;
                    cap *= 2;
                    nd = xalloc(sizeof(int) * (size_t)cap);
                    memcpy(nd, data, sizeof(int) * (size_t)n);
                    free(data);
                    data = nd;
                }
                data[n++] = read_escaped(f, line + delta, col, &q);
            }
            if (*q == '"')
                q++;
            t = new_token(TK_STR, f, p, q);
            t->sdata = data;
            t->slen = n;
            p = q;
        } else if (*p == '\'' || (p[0] == 'L' && p[1] == '\'')) {
            char *q = p + (*p == 'L' ? 2 : 1);
            unsigned v = 0;
            int n = 0;
            while (*q != '\'') {
                if (*q == '\n' || !*q) {
                    error_at(f, line + delta, col, "unterminated character literal");
                    break;
                }
                v = (v << 8) | ((unsigned)read_escaped(f, line + delta, col, &q) & 0xFFu);
                n++;
            }
            if (*q == '\'')
                q++;
            if (n == 0)
                error_at(f, line + delta, col, "empty character constant");
            t = new_token(TK_NUM, f, p, q);
            /* a single character keeps its full escaped value (\xFF etc.) */
            t->ival = n <= 1 ? (long long)(int)v : (long long)(int)v;
            t->fval = 0;
            t->ty = ty_int;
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
        cur = cur->next = t;
    }

    cur->next = new_eof(cur->kind == TK_EOF ? cur : NULL);
    cur->next->file = f;
    cur->next->line = line + delta;
    cur->next->at_bol = 1;
    return head.next;
}

Token *tokenize_file(const char *path, File **out)
{
    char *contents = read_file(path);
    File *f;
    int is_stdin = !strcmp(path, "-");     /* standard input: no dependency, named <stdin> in messages */
    if (!contents)
        return NULL;
    stats_input += (long)strlen(contents);
    if (!is_stdin)
        dep_add(path);
    f = new_file(is_stdin ? "<stdin>" : path, contents);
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
    if (a->kind == TK_IDENT && a->len == 1 && la == 'L' && (fb == '"' || fb == '\''))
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

/* `#pragma v32cc texture "file"` / `sound "file"`: how -E hands the ROM resources the preprocessor collected
 * (#texture, #sound) to the front end.  t is the token after `v32cc`; returns the first token after the line. */
Token *rom_pragma_line(Token *t)
{
    Vec *list = NULL;
    Token *s = t->next;
    if (tok_equal(t, "texture"))
        list = &rom_textures;
    else if (tok_equal(t, "sound"))
        list = &rom_sounds;
    if (list && s->kind == TK_STR && !s->at_bol) {
        Buf b;
        char *hint;
        int i, k, have = 0;
        memset(&b, 0, sizeof b);
        for (i = 0; i < s->slen; i++)
            buf_putc(&b, s->sdata[i]);
        hint = buf_take(&b);
        for (k = 0; k < list->len; k++)
            if (!strcmp(list->data[k], hint))
                have = 1;
        if (!have) {
            vec_push(list, hint);
            vec_push(list == &rom_textures ? &rom_texture_src : &rom_sound_src, NULL);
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
        cur = t;
    }
    return head.next;
}
