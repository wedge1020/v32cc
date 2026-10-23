/* util.c -- allocation, buffers, maps, diagnostics, file helpers. */
#include "v32cc.h"
#include <errno.h>

const char *prog_name = "v32cc";
int opt_warn_disable;
int opt_werror;
int opt_verbose;
int error_count;
int warning_count;

void *xalloc(size_t n)
{
    void *p = calloc(1, n ? n : 1);
    if (!p) {
        fprintf(stderr, "%s: error: out of memory\n", prog_name);
        exit(1);
    }
    return p;
}

char *xstrdup(const char *s)
{
    return xstrndup(s, (int)strlen(s));
}

char *xstrndup(const char *s, int n)
{
    char *p = xalloc((size_t)n + 1);
    memcpy(p, s, (size_t)n);
    p[n] = 0;
    return p;
}

char *xformat(const char *fmt, ...)
{
    va_list ap, ap2;
    int n;
    char *p;
    va_start(ap, fmt);
    va_copy(ap2, ap);
    n = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);
    p = xalloc((size_t)n + 1);
    vsnprintf(p, (size_t)n + 1, fmt, ap2);
    va_end(ap2);
    return p;
}

/* ------------------------------------------------------------------ Buf */

static void buf_grow(Buf *b, int need)
{
    if (b->len + need + 1 <= b->cap)
        return;
    {
        int nc = b->cap ? b->cap : 256;
        char *nd;
        while (nc < b->len + need + 1)
            nc *= 2;
        nd = xalloc((size_t)nc);
        if (b->data)
            memcpy(nd, b->data, (size_t)b->len);
        free(b->data);
        b->data = nd;
        b->cap = nc;
    }
}

void buf_putc(Buf *b, int c)
{
    buf_grow(b, 1);
    b->data[b->len++] = (char)c;
    b->data[b->len] = 0;
}

void buf_puts(Buf *b, const char *s)
{
    int n = (int)strlen(s);
    buf_grow(b, n);
    memcpy(b->data + b->len, s, (size_t)n);
    b->len += n;
    b->data[b->len] = 0;
}

void buf_printf(Buf *b, const char *fmt, ...)
{
    va_list ap, ap2;
    int n;
    va_start(ap, fmt);
    va_copy(ap2, ap);
    n = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);
    buf_grow(b, n);
    vsnprintf(b->data + b->len, (size_t)n + 1, fmt, ap2);
    va_end(ap2);
    b->len += n;
}

char *buf_take(Buf *b)
{
    char *s = b->data ? b->data : xstrdup("");
    b->data = NULL;
    b->len = b->cap = 0;
    return s;
}

/* ------------------------------------------------------------------ Vec */

void vec_push(Vec *v, void *p)
{
    if (v->len == v->cap) {
        int nc = v->cap ? v->cap * 2 : 8;
        void **nd = xalloc(sizeof(void *) * (size_t)nc);
        if (v->data)
            memcpy(nd, v->data, sizeof(void *) * (size_t)v->len);
        free(v->data);
        v->data = nd;
        v->cap = nc;
    }
    v->data[v->len++] = p;
}

/* ------------------------------------------------------------------ Map */

#define TOMBSTONE ((char *)-1)

static unsigned hash_n(const char *s, int n)
{
    unsigned h = 5381;
    int i;
    for (i = 0; i < n; i++)
        h = h * 33u + (unsigned char)s[i];
    return h;
}

static void map_rehash(Map *m)
{
    int ncap = m->cap ? m->cap * 2 : 64;
    Map nm;
    int i;
    memset(&nm, 0, sizeof nm);
    nm.cap = ncap;
    nm.keys = xalloc(sizeof(char *) * (size_t)ncap);
    nm.vals = xalloc(sizeof(void *) * (size_t)ncap);
    for (i = 0; i < m->cap; i++)
        if (m->keys[i] && m->keys[i] != TOMBSTONE)
            map_put(&nm, m->keys[i], m->vals[i]);
    free(m->keys);
    free(m->vals);
    *m = nm;
}

static int map_find(Map *m, const char *key, int len)
{
    unsigned h;
    int i, n;
    if (!m->cap)
        return -1;
    h = hash_n(key, len);
    for (n = 0; n < m->cap; n++) {
        i = (int)((h + (unsigned)n) % (unsigned)m->cap);
        if (!m->keys[i])
            return -1;
        if (m->keys[i] != TOMBSTONE && (int)strlen(m->keys[i]) == len &&
            !memcmp(m->keys[i], key, (size_t)len))
            return i;
    }
    return -1;
}

void *map_get_n(Map *m, const char *key, int len)
{
    int i = map_find(m, key, len);
    return i < 0 ? NULL : m->vals[i];
}

void *map_get(Map *m, const char *key)
{
    return map_get_n(m, key, (int)strlen(key));
}

void map_put_n(Map *m, const char *key, int len, void *val)
{
    unsigned h;
    int i, n, idx;
    idx = map_find(m, key, len);
    if (idx >= 0) {
        m->vals[idx] = val;
        return;
    }
    if (!m->cap || m->used * 2 >= m->cap)
        map_rehash(m);
    h = hash_n(key, len);
    for (n = 0; n < m->cap; n++) {
        i = (int)((h + (unsigned)n) % (unsigned)m->cap);
        if (!m->keys[i] || m->keys[i] == TOMBSTONE) {
            if (!m->keys[i])
                m->used++;
            m->keys[i] = xstrndup(key, len);
            m->vals[i] = val;
            return;
        }
    }
}

void map_put(Map *m, const char *key, void *val)
{
    map_put_n(m, key, (int)strlen(key), val);
}

void map_delete(Map *m, const char *key)
{
    int i = map_find(m, key, (int)strlen(key));
    if (i >= 0) {
        m->keys[i] = TOMBSTONE;
        m->vals[i] = NULL;
    }
}

/* ---------------------------------------------------------- diagnostics */

static void print_diag(File *f, int line, int col, const char *kind, const char *fmt, va_list ap)
{
    fflush(stdout);
    if (f)
        fprintf(stderr, "%s:%d:%d: %s: ", f->name, line, col, kind);
    else
        fprintf(stderr, "%s: %s: ", prog_name, kind);
    vfprintf(stderr, fmt, ap);
    fputc('\n', stderr);
}

void error_at(File *f, int line, int col, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    print_diag(f, line, col, "error", fmt, ap);
    va_end(ap);
    error_count++;
}

void warn_at(File *f, int line, int col, const char *fmt, ...)
{
    va_list ap;
    if (opt_warn_disable)
        return;
    va_start(ap, fmt);
    print_diag(f, line, col, opt_werror ? "error" : "warning", fmt, ap);
    va_end(ap);
    if (opt_werror)
        error_count++;
    else
        warning_count++;
}

void error_tok(Token *t, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    print_diag(t ? t->file : NULL, t ? t->line : 0, t ? t->col : 0, "error", fmt, ap);
    va_end(ap);
    error_count++;
}

/* An error about a definition: located by its token, or, for an object read
 * from a .v32o file, by the source file and line recorded in it. */
void error_obj(Obj *o, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    if (o && o->tok) {
        print_diag(o->tok->file, o->tok->line, o->tok->col, "error", fmt, ap);
    } else if (o && o->src_file && o->line) {
        fflush(stdout);
        fprintf(stderr, "%s:%d: error: ", o->src_file, o->line);
        vfprintf(stderr, fmt, ap);
        fputc('\n', stderr);
    } else {
        print_diag(NULL, 0, 0, "error", fmt, ap);
    }
    va_end(ap);
    error_count++;
}

void warn_tok(Token *t, const char *fmt, ...)
{
    va_list ap;
    if (opt_warn_disable)
        return;
    va_start(ap, fmt);
    print_diag(t ? t->file : NULL, t ? t->line : 0, t ? t->col : 0,
               opt_werror ? "error" : "warning", fmt, ap);
    va_end(ap);
    if (opt_werror)
        error_count++;
    else
        warning_count++;
}

void fatal_tok(Token *t, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    print_diag(t ? t->file : NULL, t ? t->line : 0, t ? t->col : 0, "fatal error", fmt, ap);
    va_end(ap);
    fprintf(stderr, "%s: error: compilation terminated\n", prog_name);
    exit(1);
}

void fatal(const char *fmt, ...)
{
    va_list ap;
    fflush(stdout);
    fprintf(stderr, "%s: error: ", prog_name);
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    exit(1);
}

/* ---------------------------------------------------------------- files */

char *read_file(const char *path)
{
    FILE *fp;
    Buf b;
    char tmp[4096];
    size_t n;
    memset(&b, 0, sizeof b);
    if (strcmp(path, "-") == 0)
        fp = stdin;
    else
        fp = fopen(path, "rb");
    if (!fp)
        return NULL;
    while ((n = fread(tmp, 1, sizeof tmp, fp)) > 0) {
        size_t i;
        for (i = 0; i < n; i++)
            buf_putc(&b, tmp[i]);
    }
    if (fp != stdin)
        fclose(fp);
    return buf_take(&b);
}

int file_exists(const char *path)
{
    FILE *fp = fopen(path, "rb");
    if (!fp)
        return 0;
    fclose(fp);
    return 1;
}

char *path_dir(const char *path)
{
    const char *s = strrchr(path, '/');
    if (!s)
        return xstrdup(".");
    if (s == path)
        return xstrdup("/");
    return xstrndup(path, (int)(s - path));
}

char *path_join(const char *dir, const char *name)
{
    if (name[0] == '/' || !strcmp(dir, "") )
        return xstrdup(name);
    if (!strcmp(dir, "."))
        return xstrdup(name);
    if (dir[strlen(dir) - 1] == '/')
        return xformat("%s%s", dir, name);
    return xformat("%s/%s", dir, name);
}

/* collapse "a/./b", "a//b" and "a/../b" so that the same file found through
 * different routes has one name (matters for #pragma once and linking). */
char *path_normalize(const char *path)
{
    Vec parts;
    char *copy = xstrdup(path);
    char *p = copy;
    int absolute = path[0] == '/';
    Buf b;
    int i;
    memset(&parts, 0, sizeof parts);
    memset(&b, 0, sizeof b);
    while (*p) {
        char *q = p;
        while (*q && *q != '/')
            q++;
        {
            int n = (int)(q - p);
            if (n == 0 || (n == 1 && p[0] == '.')) {
                /* skip */
            } else if (n == 2 && p[0] == '.' && p[1] == '.' && parts.len > 0 &&
                       strcmp((char *)parts.data[parts.len - 1], "..") != 0) {
                parts.len--;
            } else {
                vec_push(&parts, xstrndup(p, n));
            }
        }
        p = *q ? q + 1 : q;
    }
    if (absolute)
        buf_putc(&b, '/');
    for (i = 0; i < parts.len; i++) {
        if (i)
            buf_putc(&b, '/');
        buf_puts(&b, (char *)parts.data[i]);
    }
    if (b.len == 0)
        buf_putc(&b, '.');
    return buf_take(&b);
}
