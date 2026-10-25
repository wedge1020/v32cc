/* util.c -- allocation, buffers, maps, diagnostics, file helpers. */
#include "v32cc.h"
#include <errno.h>
#ifdef __linux__
#include <unistd.h>
#endif

const char *prog_name = "v32cc";
int opt_warn_disable;
int opt_verbose;
long stats_alloc, stats_input, stats_output = -1;       /* --stats */
int error_count;
int warning_count;

void *xalloc(size_t n)
{
    void *p = calloc(1, n ? n : 1);
    stats_alloc += (long)n;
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

/* ---------------------------------------------------------------- warnings
 * Every warning has a kind.  A kind can be switched on or off (-Wkind, -Wno-kind) and made an error on its own
 * (--warn-error=kind, -Werror=kind); --warn-error / -Werror makes every warning that is on an error. */

typedef struct {
    const char *name;
    const char *what;
    int on;                     /* reported by default */
    int is_error;
} WarnKind;

static WarnKind warn_kinds[] = {
    { "long-long", "'long long' is a 32-bit word on Vircon32", 1, 0 },
    { "bitfield", "bit-fields are stored as whole words, their widths are not enforced", 1, 0 },
    { "conflicting-types", "a declaration disagrees with an earlier one", 1, 0 },
    { "constant-range", "an integer constant does not fit in a 32-bit word or in 'int'", 1, 0 },
    { "implicit-function", "a function is called before it is declared", 1, 0 },
    { "excess-initializer", "more initializers than the object has elements", 1, 0 },
    { "return-type", "return with or without a value that does not match the function's type", 1, 0 },
    { "extra-token", "extra tokens at the end of a preprocessor directive", 1, 0 },
    { "warning-directive", "a #warning directive", 1, 0 },
    { "unknown-attribute", "an __attribute__ the compiler does not know (it has no effect)", 1, 0 },
    { "implicit-int", "a function definition without a return type is taken as 'int'", 0, 0 },
    { "unused-variable", "a local variable that is never used (on with -Wall)", 0, 0 },
    { "unused-function", "a static function that is never used (on with -Wall)", 0, 0 },
    { "uninitialized", "a local variable that is read before it is assigned (on with -Wall)", 0, 0 },
    { "missing-return", "a non-void function that can end without returning a value (on with -Wall)", 0, 0 },
    { "build-script", "a build script that could not be written, or that exists and was not generated by v32cc", 1, 0 },
    { "unused-argument", "a function argument that is never used (off by default, as the stock compiler's note is)", 0, 0 },
    { NULL, NULL, 0, 0 }
};

static WarnKind *find_warn_kind(const char *name, int len)
{
    WarnKind *k;
    for (k = warn_kinds; k->name; k++)
        if ((int)strlen(k->name) == len && !strncmp(k->name, name, (size_t)len))
            return k;
    return NULL;
}

void warn_kind(Token *t, const char *kind, const char *fmt, ...)
{
    va_list ap;
    WarnKind *k = find_warn_kind(kind, (int)strlen(kind));
    int err;
    char tag[96];
    if (!k)
        fatal("internal error: unknown warning kind '%s'", kind);
    if (opt_warn_disable || !k->on)
        return;
    err = k->is_error;
    snprintf(tag, sizeof tag, err ? " [-Werror=%s]" : " [-W%s]", kind);
    fflush(stdout);
    if (t && t->file)
        fprintf(stderr, "%s:%d:%d: %s: ", t->file->name, t->line, t->col, err ? "error" : "warning");
    else
        fprintf(stderr, "%s: %s: ", prog_name, err ? "error" : "warning");
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputs(tag, stderr);
    fputc('\n', stderr);
    if (err)
        error_count++;
    else
        warning_count++;
}

/* -W<what>: kind, no-kind, error, error=kind, and the usual -Wall / -Wextra (accepted, no effect) */
int warn_option(const char *what)
{
    WarnKind *k;
    if (!strcmp(what, "all") || !strcmp(what, "extra")) {
        /* -Wall: the learner's warnings */
        static const char *all[] = { "unused-variable", "unused-function", "uninitialized", "missing-return", NULL };
        int i;
        for (i = 0; all[i]; i++)
            find_warn_kind(all[i], (int)strlen(all[i]))->on = 1;
        return 1;
    }
    if (!strcmp(what, "error"))
        return warn_error_list("all");
    if (!strncmp(what, "error=", 6))
        return warn_error_list(what + 6);
    if (!strncmp(what, "no-", 3) && (k = find_warn_kind(what + 3, (int)strlen(what + 3)))) {
        k->on = 0;
        return 1;
    }
    if ((k = find_warn_kind(what, (int)strlen(what)))) {
        k->on = 1;
        return 1;
    }
    return 0;
}

/* --warn-error=LIST: kinds separated by commas; "all" means every warning, "-kind" takes a kind out again */
int warn_error_list(const char *list)
{
    while (*list) {
        const char *end = strchr(list, ',');
        int len = end ? (int)(end - list) : (int)strlen(list), neg = 0;
        const char *name = list;
        WarnKind *k;
        if (*name == '-') {
            neg = 1;
            name++;
            len--;
        }
        if (len == 3 && !strncmp(name, "all", 3)) {
            for (k = warn_kinds; k->name; k++)
                k->is_error = !neg;
        } else if ((k = find_warn_kind(name, len))) {
            k->is_error = !neg;
            if (!neg)
                k->on = 1;
        } else {
            fatal("unknown warning kind '%.*s' (see --list-warnings)", len, name);
        }
        list = end ? end + 1 : list + strlen(list);
    }
    return 1;
}

void list_warnings(void)
{
    WarnKind *k;
    for (k = warn_kinds; k->name; k++)
        printf("  %-20s %s%s\n", k->name, k->on ? "" : "(off) ", k->what);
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

/* ---------------------------------------------------------------- paths and dependencies */

/* The compiler's current directory, or "." when it cannot be found (then paths stay as they were written). */
char *path_cwd(void)
{
#ifdef __linux__
    char buf[4096];
    if (getcwd(buf, sizeof buf))
        return xstrdup(buf);
#endif
    return NULL;
}

/* An absolute, normalized spelling of PATH (unchanged if the current directory is unknown). */
char *path_absolute(const char *path)
{
    if (path[0] != '/') {
        char *cwd = path_cwd();
        if (cwd)
            return path_normalize(xformat("%s/%s", cwd, path));
    }
    return path_normalize(path);
}

/* TARGET as seen from the directory FROM_DIR; both must be absolute and normalized.  NULL when they share
 * nothing but the root (then a relative name would only be a long chain of "..": the caller uses the absolute one). */
char *path_relative_to(const char *from_dir, const char *target)
{
    const char *a = from_dir, *b = target;
    const char *sa = NULL;
    int common = 0;
    Buf r;
    if (a[0] != '/' || b[0] != '/')
        return NULL;
    /* walk both paths component by component */
    while (*a == '/' && *b == '/') {
        const char *ea = a + 1, *eb = b + 1;
        while (*ea && *ea != '/') ea++;
        while (*eb && *eb != '/') eb++;
        if (ea - a != eb - b || strncmp(a + 1, b + 1, (size_t)(ea - a - 1)) != 0 || ea == a + 1)
            break;
        common++;
        sa = ea;
        a = ea;
        b = eb;
    }
    (void)sa;
    if (!common)
        return NULL;
    memset(&r, 0, sizeof r);
    while (*a == '/') {                 /* the rest of FROM_DIR: one ".." each */
        const char *ea = a + 1;
        while (*ea && *ea != '/') ea++;
        if (ea > a + 1)
            buf_puts(&r, "../");
        a = ea;
    }
    if (*b == '/')
        b++;
    buf_puts(&r, b);
    if (!r.len)
        buf_putc(&r, '.');
    return buf_take(&r);
}

static Vec dep_list;
static Map dep_seen;

/* Every file the compiler reads (sources, headers, embedded files) for -MD / -MF. */
void dep_add(const char *path)
{
    char *abs;
    if (!path || !strcmp(path, "-"))
        return;
    abs = xstrdup(path);
    if (map_get(&dep_seen, abs))
        return;
    map_put(&dep_seen, abs, (void *)1);
    vec_push(&dep_list, abs);
}

int dep_count(void) { return dep_list.len; }
const char *dep_get(int i) { return dep_list.data[i]; }

void dep_reset(void)
{
    dep_list.len = 0;
    memset(&dep_seen, 0, sizeof dep_seen);
}
