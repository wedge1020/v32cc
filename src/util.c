/* util.c -- allocation, buffers, maps, diagnostics, file helpers. */
#include "v32cc.h"
#include <errno.h>
#if !defined(_WIN32) && !defined(__V32CC__)
#include <unistd.h>                            /* getcwd */
#endif
#if defined(_WIN32)
#include <direct.h>                            /* _mkdir (fopen_out) */
#include <sys/stat.h>
#elif !defined(__V32CC__)
#include <sys/stat.h>                          /* mkdir (fopen_out) */
#endif
#if !defined(_WIN32) && !defined(__V32CC__)    /* path_case_fold: every POSIX host (Linux, macOS, the BSDs, Haiku) */
#include <dirent.h>
#include <strings.h>
#include <sys/stat.h>
#endif

const char *prog_name = "v32cc";
int opt_warn_disable;
int opt_verbose;
long stats_alloc, stats_input, stats_output = -1;       /* --stats */
int error_count;
int warning_count;

/* ---------------------------------------------------------------- arenas */

#if defined(__SANITIZE_ADDRESS__)
#include <sanitizer/asan_interface.h>   /* a released region is poisoned: a pointer into it that is used later is reported */
#define ARENA_POISON(p, n)   ASAN_POISON_MEMORY_REGION((p), (n))
#define ARENA_UNPOISON(p, n) ASAN_UNPOISON_MEMORY_REGION((p), (n))
#else
#define ARENA_POISON(p, n)   ((void)0)
#define ARENA_UNPOISON(p, n) ((void)0)
#endif

#define ARENA_CHUNK 4096            /* bytes (words on the console) of a standard chunk */
#define ARENA_SMALL 2048            /* the arenas that are released again and again (a function's, a declaration's) start smaller:
                                       a hello world needs a few hundred words of them, not two chunks of 4096 */
#define ARENA_SPARE 2               /* released chunks an arena keeps for itself; the rest are freed, so that the permanent
                                       arena can grow into the room a big function needed a moment ago */
#define ARENA_BIG   1024            /* requests above this are their own malloc'd block */
#define ARENA_ALIGN (sizeof(double) > sizeof(void *) ? sizeof(double) : sizeof(void *))

struct ArenaChunk {
    ArenaChunk *next;               /* the chunk before this one */
    size_t size;                    /* payload bytes */
    size_t used;
    /* payload follows */
};
struct ArenaBig {
    ArenaBig *next, *prev;          /* newest first */
    Arena *arena;
    size_t n;
};
#define CHUNK_DATA(c) ((char *)(c) + ((sizeof(ArenaChunk) + ARENA_ALIGN - 1) & ~(ARENA_ALIGN - 1)))
#define BIG_DATA(b)   ((char *)(b) + ((sizeof(ArenaBig) + ARENA_ALIGN - 1) & ~(ARENA_ALIGN - 1)))
#define BIG_HDR(p)    ((ArenaBig *)((char *)(p) - ((sizeof(ArenaBig) + ARENA_ALIGN - 1) & ~(ARENA_ALIGN - 1))))

long stats_live, stats_peak;
long stats_reused;                                     /* words handed out again from freed blocks (ARENA_REUSE builds only; else 0) */
long stats_garbage_buf, stats_garbage_other;
long stats_garbage_perm;
static Arena arena_perm;
Arena fn_arena;
int fn_arena_on;
int opt_release_functions;

void *fn_alloc(size_t n)
{
    return arena_alloc(fn_arena_on ? &fn_arena : &arena_perm, n);
}
Arena *cur_arena = &arena_perm;

Arena *arena_permanent(void)
{
    return &arena_perm;
}

Arena *perm_enter(void)
{
    Arena *saved = cur_arena;
    cur_arena = &arena_perm;
    return saved;
}

void perm_leave(Arena *saved)
{
    cur_arena = saved;
}

static void live_add(size_t n)
{
    stats_live += (long)n;
    if (stats_live > stats_peak)
        stats_peak = stats_live;
}

static void oom(void)
{
    fprintf(stderr, "%s: error: out of memory (%ld words in use, %ld at most)\n", prog_name, stats_live, stats_peak);
    exit(1);
}

static ArenaChunk *chunk_new(Arena *a, size_t need)
{
    ArenaChunk *c;
    size_t std = (a == &fn_arena || a == &tok_arena) ? ARENA_SMALL : ARENA_CHUNK;
    size_t size = need > std ? need : std;
    if (++a->nchunks > a->peak_chunks)
        a->peak_chunks = a->nchunks;
    if (a->spare && size == std) {
        c = a->spare;
        a->spare = c->next;
        a->nspare--;
        c->next = a->chunk;
        c->used = 0;
        return c;
    }
    c = calloc(1, ((sizeof(ArenaChunk) + ARENA_ALIGN - 1) & ~(ARENA_ALIGN - 1)) + size);
    if (!c)
        oom();
    c->size = size;
    c->next = a->chunk;
    return c;
}

/* ---- reuse in the permanent arena (-DV32CC_STAGE: the compiler stages on v32nix; -DV32CC_ARENA_REUSE: any build) ----
 * A small block that xfree() gives up, and the end of a chunk that the next request did not fit into, used to stay where they
 * were until the arena ended: for the linker on the console (heap of 500 000 words, the program text 85 000) that was 75 000
 * words of the 300 000 that the link held (docs/ROUND-20261220: twebserv ran out of memory by 8 000).  Now they go on lists
 * by size and the next request of the permanent arena takes them (cleared, as every block of an arena is).  Only blocks of the
 * permanent arena: it is never released in parts, so no entry can point into memory that has gone back to malloc. */
#if defined(V32CC_ARENA_REUSE) || (defined(V32CC_STAGE) && V32CC_STAGE != 0)
#define ARENA_REUSE 1
typedef struct FreeBlk FreeBlk;
struct FreeBlk { FreeBlk *next; size_t n; };            /* n bytes, a multiple of ARENA_ALIGN, at least sizeof(FreeBlk) */
#define FREE_BINS 33                                    /* exact sizes of 1 .. 32 ARENA_ALIGNs have a list each; the rest share one */
#define FREE_MIN  ((sizeof(FreeBlk) + ARENA_ALIGN - 1) & ~(ARENA_ALIGN - 1))
static FreeBlk *free_bin[FREE_BINS];
static FreeBlk *free_big;

/* does p lie in a chunk of the permanent arena?  (xfree is told neither the arena nor whether the block is a chunk's) */
static int in_perm_chunk(const void *p)
{
    ArenaChunk *c;
    for (c = arena_perm.chunk; c; c = c->next)
        if ((const char *)p >= CHUNK_DATA(c) && (const char *)p < CHUNK_DATA(c) + c->size)
            return 1;
    return 0;
}

static void free_put(void *p, size_t n)
{
    FreeBlk *b = (FreeBlk *)p;
    size_t u = n / ARENA_ALIGN;
    if (n < FREE_MIN)
        return;
    ARENA_UNPOISON(p, n);
    b->n = n;
    if (u < FREE_BINS) {
        b->next = free_bin[u];
        free_bin[u] = b;
    } else {
        b->next = free_big;
        free_big = b;
    }
}

static void *free_take(size_t n)                        /* n: a multiple of ARENA_ALIGN; NULL when no block fits */
{
    size_t u = n / ARENA_ALIGN;
    FreeBlk *b, **pp;
    if (u < FREE_BINS && free_bin[u]) {
        b = free_bin[u];
        free_bin[u] = b->next;
        memset(b, 0, n);
        stats_reused += (long)n;
        return b;
    }
    for (pp = &free_big; (b = *pp) != NULL; pp = &b->next) {
        if (b->n < n)
            continue;
        *pp = b->next;
        if (b->n - n >= FREE_MIN)
            free_put((char *)b + n, b->n - n);
        memset(b, 0, n);
        stats_reused += (long)n;
        return b;
    }
    return NULL;
}
#endif

void *arena_alloc(Arena *a, size_t n)
{
    void *p;
    stats_alloc += (long)n;
    if (n > ARENA_BIG) {
        size_t hdr = (sizeof(ArenaBig) + ARENA_ALIGN - 1) & ~(ARENA_ALIGN - 1);
        ArenaBig *b = calloc(1, hdr + n);
        if (!b)
            oom();
        b->n = n;
        b->arena = a;
        (void)0;
        b->next = a->big;
        if (a->big)
            a->big->prev = b;
        a->big = b;
        live_add(n);
        return BIG_DATA(b);
    }
    n = n ? (n + ARENA_ALIGN - 1) & ~(ARENA_ALIGN - 1) : ARENA_ALIGN;
#ifdef ARENA_REUSE
    if (a == &arena_perm && (p = free_take(n)) != NULL) {
        live_add(n);
        return p;
    }
#endif
    if (!a->chunk || a->chunk->used + n > a->chunk->size) {
#ifdef ARENA_REUSE
        if (a == &arena_perm && a->chunk && a->chunk->size - a->chunk->used >= FREE_MIN) {
            free_put(CHUNK_DATA(a->chunk) + a->chunk->used, a->chunk->size - a->chunk->used);
            a->chunk->used = a->chunk->size;
        }
#endif
        a->chunk = chunk_new(a, n);
    }
    p = CHUNK_DATA(a->chunk) + a->chunk->used;
    a->chunk->used += n;
    live_add(n);
    ARENA_UNPOISON(p, n);
    return p;
}

void *xalloc(size_t n)
{
    return arena_alloc(cur_arena, n);
}

/* The last block made in an arena can grow or shrink where it is: a Buf that is being filled (nothing else is made
 * meanwhile) grows without leaving its old self behind, and buf_take() gives back what it does not need.  Without this
 * the arena keeps every outgrown buffer (256 words for each name read, VM-1) until it is released as a whole. */
static int arena_resize_last(Arena *a, void *p, size_t oldn, size_t newn)
{
    ArenaChunk *c = a->chunk;
    size_t o, nn;
    if (!c || !p || oldn > ARENA_BIG || newn > ARENA_BIG)
        return 0;
    o = oldn ? (oldn + ARENA_ALIGN - 1) & ~(ARENA_ALIGN - 1) : ARENA_ALIGN;
    nn = newn ? (newn + ARENA_ALIGN - 1) & ~(ARENA_ALIGN - 1) : ARENA_ALIGN;
    if ((char *)p < CHUNK_DATA(c) || (char *)p + o != CHUNK_DATA(c) + c->used)
        return 0;
    if (c->used - o + nn > c->size)
        return 0;
    if (nn > o) {
        ARENA_UNPOISON((char *)p + o, nn - o);
        stats_alloc += (long)(nn - o);
        live_add(nn - o);
    } else if (nn < o) {
        memset((char *)p + nn, 0, o - nn);
        ARENA_POISON((char *)p + nn, o - nn);
        stats_live -= (long)(o - nn);
    }
    c->used = c->used - o + nn;
    return 1;
}

int xresize_last(void *p, size_t oldn, size_t newn)
{
    return arena_resize_last(cur_arena, p, oldn, newn) || (cur_arena != &arena_perm && arena_resize_last(&arena_perm, p, oldn, newn));
}

/* A block that is large goes back to malloc; a small one stays where it is (its arena is released as a whole) and
 * only the live count goes down.  The arena it came from is the current one or the permanent one: a large block
 * is found on whichever list holds it. */
void xfree(void *p, size_t n)
{
    if (!p)
        return;
    if (n > ARENA_BIG) {
        ArenaBig *b = BIG_HDR(p);
        if (b->prev)
            b->prev->next = b->next;
        else
            b->arena->big = b->next;
        if (b->next)
            b->next->prev = b->prev;
        stats_live -= (long)b->n;
        free(b);
        return;
    }
    stats_live -= (long)(n ? (n + ARENA_ALIGN - 1) & ~(ARENA_ALIGN - 1) : ARENA_ALIGN);
    stats_garbage_other += (long)n;
#ifdef ARENA_REUSE
    if (in_perm_chunk(p))
        free_put(p, n ? (n + ARENA_ALIGN - 1) & ~(ARENA_ALIGN - 1) : ARENA_ALIGN);
#endif
}

ArenaMark arena_mark(Arena *a)
{
    ArenaMark m;
    m.chunk = a->chunk;
    m.used = a->chunk ? a->chunk->used : 0;
    m.big = a->big;
    return m;
}

void arena_release(Arena *a, ArenaMark m)
{
#ifdef ARENA_REUSE
    if (a == &arena_perm) {                /* never done today; an entry would point into a chunk that goes back to malloc */
        memset(free_bin, 0, sizeof free_bin);
        free_big = NULL;
    }
#endif
    /* large blocks made since the mark */
    while (a->big != m.big) {
        ArenaBig *b = a->big;
        a->big = b->next;
        if (a->big)
            a->big->prev = NULL;
        stats_live -= (long)b->n;
        free(b);               /* under ASan this is reported on use, like any freed block */
    }
    /* chunks made since the mark go to the spare list (or are freed, when not standard size), zeroed */
    while (a->chunk != m.chunk) {
        ArenaChunk *c = a->chunk;
        a->chunk = c->next;
        stats_live -= (long)c->used;
        if (c->size == ((a == &fn_arena || a == &tok_arena) ? ARENA_SMALL : ARENA_CHUNK) && a->nspare < ARENA_SPARE) {
            ARENA_UNPOISON(CHUNK_DATA(c), c->size);
            memset(CHUNK_DATA(c), 0, c->used);
            ARENA_POISON(CHUNK_DATA(c), c->size);
            c->used = 0;
            c->next = a->spare;
            a->spare = c;
            a->nspare++;
        } else {
            ARENA_UNPOISON(CHUNK_DATA(c), c->size);
            free(c);
        }
        a->nchunks--;
    }
    if (a->chunk && a->chunk->used > m.used) {
        ARENA_UNPOISON(CHUNK_DATA(a->chunk) + m.used, a->chunk->used - m.used);
        memset(CHUNK_DATA(a->chunk) + m.used, 0, a->chunk->used - m.used);
        ARENA_POISON(CHUNK_DATA(a->chunk) + m.used, a->chunk->size - m.used);
        stats_live -= (long)(a->chunk->used - m.used);
        a->chunk->used = m.used;
    }
}

/* words an arena holds from the C library: its chunks (used or not) and its big blocks, spares included */
long arena_held(Arena *a)
{
    long n = 0;
    ArenaChunk *c;
    ArenaBig *b;
    for (c = a->chunk; c; c = c->next)
        n += (long)c->size;
    for (c = a->spare; c; c = c->next)
        n += (long)c->size;
    for (b = a->big; b; b = b->next)
        n += (long)b->n;
    return n;
}

long arena_used(Arena *a)
{
    long n = 0;
    ArenaChunk *c;
    ArenaBig *b;
    for (c = a->chunk; c; c = c->next)
        n += (long)c->used;
    for (b = a->big; b; b = b->next)
        n += (long)b->n;
    return n;
}

/* give everything the arena holds back (the arena is a local of its owner) */
void arena_free(Arena *a)
{
    ArenaMark none;
    memset(&none, 0, sizeof none);
    arena_release(a, none);
    while (a->spare) {
        ArenaChunk *c = a->spare;
        a->spare = c->next;
        ARENA_UNPOISON(CHUNK_DATA(c), c->size);
        free(c);
    }
    a->nspare = 0;
}

/* Text that is kept a long time without being looked at (the code of a function, until the object is written) is
 * stored four characters to a word: plain shifts, no byte addressing, the same on the host and on the console. */
int *text_pack(const char *s, int len)
{
    int n = (len + 3) / 4, i;
    int *p = xalloc(sizeof(int) * (size_t)(n ? n : 1));
    for (i = 0; i < len; i++)
        p[i >> 2] |= (int)((unsigned)(unsigned char)s[i] << ((i & 3) * 8));
    return p;
}

char *text_unpack(const int *packed, int len)
{
    char *s = xalloc((size_t)len + 1);
    int i;
    for (i = 0; i < len; i++)
        s[i] = (char)((unsigned)packed[i >> 2] >> ((i & 3) * 8) & 0xFF);
    s[len] = 0;
    return s;
}

void text_write(FILE *fp, const int *packed, int len)
{
    char tmp[256];
    int i = 0, k;
    while (i < len) {
        for (k = 0; k < (int)sizeof tmp && i < len; k++, i++)
            tmp[k] = (char)((unsigned)packed[i >> 2] >> ((i & 3) * 8) & 0xFF);
        fwrite(tmp, 1, (size_t)k, fp);
    }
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
        if (b->data && xresize_last(b->data, (size_t)b->cap, (size_t)nc)) {
            b->cap = nc;
            return;
        }
        nd = xalloc((size_t)nc);
        if (b->data)
            memcpy(nd, b->data, (size_t)b->len);
        if (b->data && (size_t)b->cap <= ARENA_BIG) { stats_garbage_buf += b->cap; if (cur_arena == &arena_perm) stats_garbage_perm += b->cap; }
        xfree(b->data, (size_t)b->cap);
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
    if (b->data && b->cap > b->len + 1) {
        /* hand out len+1, not the doubled capacity (VM-1): a 20-character name must not keep 256 words */
        if (!xresize_last(s, (size_t)b->cap, (size_t)b->len + 1)) {
            char *t = xalloc((size_t)b->len + 1);
            memcpy(t, s, (size_t)b->len);
            if ((size_t)b->cap <= ARENA_BIG) { stats_garbage_buf += b->cap; if (cur_arena == &arena_perm) stats_garbage_perm += b->cap; }
            xfree(s, (size_t)b->cap);
            s = t;
        }
    }
    b->data = NULL;
    b->len = b->cap = 0;
    return s;
}

/* ------------------------------------------------------------------ Vec */

void vec_push(Vec *v, void *p)
{
    if (v->len == v->cap) {
        int nc = v->cap ? v->cap * 2 : 8;
        void **nd = arena_alloc(v->perm ? &arena_perm : cur_arena, sizeof(void *) * (size_t)nc);
        if (v->data)
            memcpy(nd, v->data, sizeof(void *) * (size_t)v->len);
        xfree(v->data, sizeof(void *) * (size_t)v->cap);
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
    int ncap = m->cap ? m->cap * 2 : 8;      /* a scope with one name must not cost 128 words (VM-6) */
    Map nm;
    int i;
    memset(&nm, 0, sizeof nm);
    nm.cap = ncap;
    nm.perm = m->perm;
    nm.keys = arena_alloc(m->perm ? &arena_perm : cur_arena, sizeof(char *) * (size_t)ncap);
    nm.vals = arena_alloc(m->perm ? &arena_perm : cur_arena, sizeof(void *) * (size_t)ncap);
    for (i = 0; i < m->cap; i++)
        if (m->keys[i] && m->keys[i] != TOMBSTONE)
            map_put(&nm, m->keys[i], m->vals[i]);
    xfree(m->keys, sizeof(char *) * (size_t)m->cap);
    xfree(m->vals, sizeof(void *) * (size_t)m->cap);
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
    { "stock-escape", "an escape the stock compiler does not know, read as the character itself (stock dialect)", 1, 0 },
    { "ram-size", "the globals leave little RAM for the stack, or overlap the C library's heap", 1, 0 },
    { "rom-hint", "two units give a different #title or #version (the last one is used), a #version without a dot, a #texture / #sound image that is not found, or a #tilemap with flipped tiles", 1, 0 },
    { "int-conversion", "an implicit conversion between a pointer and an integer (the stock compiler refuses it)", 0, 0 },
    { "tag-as-type", "a struct, union or enum tag used alone as a type name, as C++ and the stock compiler allow (on with -Wall)", 0, 0 },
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

/* A warning of kind `stock-escape` at a source position (the tokenizer has no token yet). */
void warn_at(File *f, int line, int col, const char *fmt, ...)
{
    va_list ap;
    WarnKind *k = find_warn_kind("stock-escape", 12);
    if (opt_warn_disable || !k || !k->on)
        return;
    fflush(stdout);
    if (f)
        fprintf(stderr, "%s:%d:%d: %s: ", f->name, line, col, k->is_error ? "error" : "warning");
    else
        fprintf(stderr, "%s: %s: ", prog_name, k->is_error ? "error" : "warning");
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputs(k->is_error ? " [-Werror=stock-escape]\n" : " [-Wstock-escape]\n", stderr);
    if (k->is_error)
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
        static const char *all[] = { "unused-variable", "unused-function", "uninitialized", "missing-return", "tag-as-type", NULL };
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
    if (strcmp(path, "-") == 0) {
        fp = stdin;
    } else {
        long size = -1;
        fp = fopen(path, "rb");
        if (!fp)
            return NULL;
        /* size the buffer from the file (VM-1): no doubling, so no garbage and no copies */
        if (fseek(fp, 0, SEEK_END) == 0) {
            size = ftell(fp);
            if (fseek(fp, 0, SEEK_SET) != 0)
                size = -1;
            if (size > 0x7ffffff0L)             /* a directory: ftell gives LONG_MAX */
                size = -1;
        }
        if (size >= 0) {
            char *d = xalloc((size_t)size + 1);
            size_t got = fread(d, 1, (size_t)size, fp);
            if ((long)got == size) {
                fclose(fp);
                return d;
            }
            /* short read (a special file): start over with the growing buffer */
            xfree(d, (size_t)size + 1);
            if (fseek(fp, 0, SEEK_SET) != 0) {
                fclose(fp);
                return NULL;
            }
        }
    }
    while ((n = fread(tmp, 1, sizeof tmp, fp)) > 0) {
        buf_grow(&b, (int)n);
        memcpy(b.data + b.len, tmp, n);
        b.len += (int)n;
        b.data[b.len] = 0;
    }
    if (ferror(fp)) {                           /* e.g. a directory: reading it fails */
        if (fp != stdin)
            fclose(fp);
        return NULL;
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

/* fopen for a file the compiler writes: when its folder does not exist, create it (and its missing parents) and try again,
 * so that -o obj/game.v32o, -MF, --rom-xml ... work in a fresh tree without a mkdir first.  Any other failure (a plain file
 * where a folder should be, no permission) is the plain fopen failure, errno intact.  On the console (v32cc built by
 * v32cc) there are no folders to make and it is fopen. */
FILE *fopen_out(const char *path, const char *mode)
{
    FILE *fp = fopen(path, mode);
#ifndef __V32CC__
    char *dir;
    size_t n, i;
    int saved = errno;
    if (fp || errno != ENOENT || !path)
        return fp;
    n = strlen(path);
    while (n > 0 && path[n - 1] != '/' && path[n - 1] != '\\')
        n--;
    if (n <= 1)
        return NULL;
    dir = xstrndup(path, (int)n);
    for (i = 1; i < n; i++)             /* each prefix that ends at a separator, left to right (an existing one is fine) */
        if ((dir[i] == '/' || dir[i] == '\\') && dir[i - 1] != ':' && dir[i - 1] != '/' && dir[i - 1] != '\\') {
            char c = dir[i];
            dir[i] = 0;
#ifdef _WIN32
            (void)_mkdir(dir);
#else
            (void)mkdir(dir, 0777);
#endif
            dir[i] = c;
        }
    fp = fopen(path, mode);
    if (!fp && errno == ENOENT)
        errno = saved;
#endif
    return fp;
}

/* Stock dialect on a host whose file names are case-sensitive: the file the name means on Windows, where the stock tools
 * and most Vircon32 projects live ("defines.h" for Defines.h).  Each component that does not exist as spelled is looked up
 * in its directory ignoring case; the first match wins.  NULL when there is none.  Elsewhere the name as given. */
char *path_case_fold(const char *path)
{
#if defined(_WIN32) || defined(__V32CC__)              /* (no directory listing in v32cc's own C library) */
    return file_exists(path) ? xstrdup(path) : NULL;
#else
    Buf b;
    const char *p = path, *e;
    if (file_exists(path))
        return xstrdup(path);
    memset(&b, 0, sizeof b);
    if (*p == '/') {
        buf_putc(&b, '/');
        p++;
    }
    while (*p) {
        char *dir, *comp;
        DIR *d;
        struct dirent *de;
        int found = 0;
        for (e = p; *e && *e != '/'; e++)
            ;
        comp = xstrndup(p, (int)(e - p));
        dir = b.len ? xstrndup(b.data, b.len) : xstrdup(".");
        {
            char *as_is = b.len ? xformat("%s%s", dir, comp) : xstrdup(comp);
            struct stat st;
            if (stat(as_is, &st) == 0) {
                buf_puts(&b, comp);
                found = 1;
            }
        }
        if (!found && (d = opendir(dir)) != NULL) {
            while ((de = readdir(d)) != NULL)
                if (!strcasecmp(de->d_name, comp)) {
                    buf_puts(&b, de->d_name);
                    found = 1;
                    break;
                }
            closedir(d);
        }
        if (!found)
            return NULL;
        if (*e == '/') {
            buf_putc(&b, '/');
            e++;
        }
        p = e;
    }
    return file_exists(b.data) ? buf_take(&b) : NULL;
#endif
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
#if !defined(_WIN32) && !defined(__V32CC__)    /* every POSIX host, not only Linux */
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
 * nothing but the root (then a relative name would only be a long chain of "..": the caller uses the absolute one).
 * Where the current directory is unknown (Windows, the console) path_absolute leaves names as they were written: two such
 * names start at the same place, whatever it is called, so they are compared as names below a folder "_". */
char *path_relative_to(const char *from_dir, const char *target)
{
    const char *a = from_dir, *b = target;
    const char *sa = NULL;
    int common = 0;
    Buf r;
    if (a[0] != '/' && b[0] != '/' && a[0] && b[0] && a[1] != ':' && b[1] != ':' && strncmp(a, "..", 2) &&
        strncmp(b, "..", 2)) {
        a = !strcmp(a, ".") ? "/_" : xformat("/_/%s", a);
        b = xformat("/_/%s", b);
    }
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
    Arena *sv;
    if (!path || !strcmp(path, "-"))
        return;
    sv = perm_enter();
    dep_seen.perm = dep_list.perm = 1;
    abs = xstrdup(path);
    if (!map_get(&dep_seen, abs)) {
        map_put(&dep_seen, abs, (void *)1);
        vec_push(&dep_list, abs);
    }
    perm_leave(sv);
}

int dep_count(void) { return dep_list.len; }
const char *dep_get(int i) { return dep_list.data[i]; }

void dep_reset(void)
{
    dep_list.len = 0;
    memset(&dep_seen, 0, sizeof dep_seen);
}
