/* <v32tlsf.h> -- a constant-time general-purpose heap for Vircon32 programs (TLSF: two-level segregated fit).
 * EXPERIMENTAL (since 20261213-dev).
 *
 * What it is for: malloc/free where every call costs the same few dozen instructions however many blocks the heap
 * holds, with every freed block merged with its free neighbours at once, and with a checker for the mistakes that
 * corrupt a heap (freeing twice, freeing a pointer the heap never gave out, writing into a freed block).
 *
 *   v32_tlsf_init      make a heap over a region that YOU give it (a static array, the words after __v32_data_end, ...)
 *   v32_tlsf_add       give a heap more memory (another region; one that starts right after the last one extends it)
 *   v32_tlsf_alloc     n words, 1 word of overhead (the stock misc.h heap and the hosted best-fit heap take 3 or 4)
 *   v32_tlsf_free      give a block back; merged with free neighbours on both sides, O(1)
 *   v32_tlsf_realloc   shrinks in place, grows in place into a free neighbour, else allocates, copies and frees
 *   v32_tlsf_calloc    zeroed, with the count * size overflow check
 *   v32_tlsf_check     walk the whole heap and count what is wrong with it (0 = healthy)
 *   v32_tlsf_stats     words in use, free, the largest free block, block counts, peak use
 *
 * Every size is in WORDS (sizeof(int) == 1 on Vircon32).  Each heap owns only the regions passed to it, so any number
 * of heaps can sit side by side (one per subsystem, one per level that is thrown away whole by re-initialising it).
 * Allocation is good-fit: a request is served from the first non-empty size class that is certainly big enough, found
 * with two bitmap lookups, so a request may take a block up to about 1/16 larger than the smallest that would fit.
 *
 * Out of memory is recoverable: NULL, the heap unchanged, h->failures counted.  A grow hook (v32_tlsf_set_grow) can add
 * memory and have the request tried again; that is how the --malloc=tlsf malloc grows with sbrk under v32nix.
 *
 * Mistakes: freeing a block that is already free (also once it has merged with a neighbour), a pointer that is not
 * the start of a block, or (V32_TLSF_CHECK) one outside the heap's regions changes nothing, counts h->errors and calls
 * the error hook (v32_tlsf_set_error) if there is one.  A pointer freed twice after its memory was handed out again
 * frees the new block: no allocator can tell those apart.  V32_TLSF_CHECK also
 * fills freed blocks with V32_TLSF_POISON so that v32_tlsf_check can tell when something wrote into one after free.
 *
 * Not thread-safe: a heap shared by threads needs a lock around each call (the --malloc=tlsf malloc in the hosted C
 * library takes the C library's heap lock, as its own malloc does).
 *
 * USE
 *   Hosted (--hosted): the implementation is in the C library (libc/tlsf.c); include this header and call.
 *   Bare console:      in ONE source file write
 *                          #define V32TLSF_IMPLEMENTATION
 *                          #include <v32tlsf.h>
 *                      it needs nothing from any library.
 *   Whole program:     v32cc --malloc=tlsf makes the program's malloc, calloc, realloc and free this heap (bare and
 *                      hosted), with nothing to change in the source.  See docs/TLSF.md.
 */
#ifndef V32TLSF_H
#define V32TLSF_H

#include <stddef.h>

#define V32_TLSF_SL     16          /* size classes per power of two */
#define V32_TLSF_FL     24          /* powers of two: blocks of up to 2^27 words, far more than the console's RAM */
#define V32_TLSF_POOLS  16          /* separate regions one heap can hold */
#define V32_TLSF_MIN    3           /* smallest payload: a free block keeps two links and its size in it */

/* flags */
#define V32_TLSF_CHECK  1           /* range-check every pointer given to free/realloc; poison freed blocks */

#define V32_TLSF_POISON ((int)0xDEADBEE8)    /* its low three bits are 0: never mistaken for a block header */

typedef struct v32_tlsf v32_tlsf;

struct v32_tlsf {
    unsigned fl_map;                            /* bit f: some list in first level f is not empty */
    unsigned sl_map[V32_TLSF_FL];               /* bit s: list [f][s] is not empty */
    int *heads[V32_TLSF_FL * V32_TLSF_SL];      /* the free lists */
    int *lo[V32_TLSF_POOLS];                    /* each region: its first word ... */
    int *hi[V32_TLSF_POOLS];                    /* ... and one past its last */
    int pools;
    int flags;
    size_t used;                                /* payload words in allocated blocks */
    size_t peak;                                /* most ever in use */
    int failures;                               /* requests that could not be met */
    int errors;                                 /* bad frees: twice, or not ours */
    int (*grow)(v32_tlsf *h, size_t words);     /* NULL, or called when a request does not fit: add memory with
                                                   v32_tlsf_add and return nonzero to have it tried once more */
    void (*error)(v32_tlsf *h, void *p, const char *what);
};

struct v32_tlsf_stats {
    size_t total;       /* payload words the heap could hold if it were one block per region */
    size_t used;        /* payload words in allocated blocks */
    size_t free;        /* payload words in free blocks */
    size_t largest;     /* the largest free payload: the biggest request certain to succeed is a little smaller (good fit) */
    size_t peak;        /* most payload words ever in use */
    int blocks;         /* allocated blocks */
    int free_blocks;
    int failures;
    int errors;
};

/* A heap over [mem, mem + words).  0, or -1 when the region is too small (fewer than 5 words). */
int v32_tlsf_init(v32_tlsf *h, void *mem, size_t words);
/* More memory for a heap.  0, or -1 (too small, or V32_TLSF_POOLS regions already) */
int v32_tlsf_add(v32_tlsf *h, void *mem, size_t words);
void v32_tlsf_set_flags(v32_tlsf *h, int flags);
void v32_tlsf_set_grow(v32_tlsf *h, int (*grow)(v32_tlsf *h, size_t words));
void v32_tlsf_set_error(v32_tlsf *h, void (*error)(v32_tlsf *h, void *p, const char *what));

void *v32_tlsf_alloc(v32_tlsf *h, size_t words);            /* 0 words gives a smallest block, as malloc(0) */
void v32_tlsf_free(v32_tlsf *h, void *p);                   /* NULL is ignored */
void *v32_tlsf_realloc(v32_tlsf *h, void *p, size_t words); /* p NULL: alloc; words 0: free, NULL */
void *v32_tlsf_calloc(v32_tlsf *h, size_t count, size_t size);
size_t v32_tlsf_usable(void *p);                            /* the payload words of an allocated block (>= what was asked) */
int v32_tlsf_owns(v32_tlsf *h, void *p);                    /* p is inside one of h's regions */

int v32_tlsf_check(v32_tlsf *h);                            /* problems found; 0 = consistent */
void v32_tlsf_stats(v32_tlsf *h, struct v32_tlsf_stats *s);

/* The heap behind malloc under --malloc=tlsf: to set flags, hooks, or read stats.  Hosted without --malloc=tlsf: NULL.
 * Bare console: defined only with --malloc=tlsf. */
v32_tlsf *v32_tlsf_default(void);

/* ============================================================================================= implementation */
#ifdef V32TLSF_IMPLEMENTATION

/* A block is a header word then its payload.  Header: size << 3 | TAG | PREVFREE | FREE.  A free block keeps the next
 * and previous block of its list in payload words 0 and 1, and its size again in its last payload word, so the block
 * after it can find its start.  Each region ends with a header of size 0 that is never free (the sentinel). */
#define V32T_FREE     1
#define V32T_PREVFREE 2
#define V32T_TAG      4
#define V32T_SIZE(b)  ((size_t)((unsigned)(b)[0] >> 3))
#define V32T_NEXT(b)  ((b) + 1 + V32T_SIZE(b))
#define V32T_LINK(b)  ((int **)((b) + 1))
#define V32T_MAXREQ   ((size_t)1 << 26)

static int v32t_msb(unsigned x)
{
    int r = 0;
    if (x >= 0x10000u) { x >>= 16; r += 16; }
    if (x >= 0x100u) { x >>= 8; r += 8; }
    if (x >= 0x10u) { x >>= 4; r += 4; }
    if (x >= 0x4u) { x >>= 2; r += 2; }
    if (x >= 0x2u) r += 1;
    return r;
}

static int v32t_lsb(unsigned x)
{
    return v32t_msb(x & (0u - x));
}

static int v32t_index(size_t n)
{
    int m;
    if (n < V32_TLSF_SL)
        return (int)n;
    m = v32t_msb((unsigned)n);
    return (m - 3) * V32_TLSF_SL + (int)((n >> (m - 4)) & (V32_TLSF_SL - 1));
}

static void v32t_insert(v32_tlsf *h, int *b)
{
    size_t n = V32T_SIZE(b);
    int i = v32t_index(n);
    int *head = h->heads[i];
    b[0] |= V32T_FREE;
    V32T_LINK(b)[0] = head;
    V32T_LINK(b)[1] = NULL;
    if (head)
        V32T_LINK(head)[1] = b;
    h->heads[i] = b;
    h->fl_map |= 1u << (i / V32_TLSF_SL);
    h->sl_map[i / V32_TLSF_SL] |= 1u << (i % V32_TLSF_SL);
    b[n] = (int)n;                              /* footer */
    V32T_NEXT(b)[0] |= V32T_PREVFREE;
}

static void v32t_remove(v32_tlsf *h, int *b)
{
    int i = v32t_index(V32T_SIZE(b));
    int *nx = V32T_LINK(b)[0], *pv = V32T_LINK(b)[1];
    if (nx)
        V32T_LINK(nx)[1] = pv;
    if (pv)
        V32T_LINK(pv)[0] = nx;
    else
        h->heads[i] = nx;
    if (!h->heads[i]) {
        h->sl_map[i / V32_TLSF_SL] &= ~(1u << (i % V32_TLSF_SL));
        if (!h->sl_map[i / V32_TLSF_SL])
            h->fl_map &= ~(1u << (i / V32_TLSF_SL));
    }
    b[0] &= ~V32T_FREE;
    V32T_NEXT(b)[0] &= ~V32T_PREVFREE;
}

static void v32t_poison(v32_tlsf *h, int *b)
{
    size_t k, n = V32T_SIZE(b);
    if (h->flags & V32_TLSF_CHECK)
        for (k = 3; k < n; k++)                 /* words 1, 2 are the links; word n the footer */
            b[k] = V32_TLSF_POISON;
}

/* b is a block that is not on any list (just split off, or being freed): merge it with free neighbours and list it */
static void v32t_release(v32_tlsf *h, int *b)
{
    int *nx = V32T_NEXT(b);
    size_t n = V32T_SIZE(b);
    if (nx[0] & V32T_FREE) {
        v32t_remove(h, nx);
        n += 1 + V32T_SIZE(nx);
        b[0] = (int)(n << 3) | (b[0] & 7);
        nx[0] = 0;                              /* no longer a header: a later free of it is caught */
    }
    if (b[0] & V32T_PREVFREE) {
        int *pv = b - 1 - (size_t)b[-1];
        v32t_remove(h, pv);
        n += 1 + V32T_SIZE(pv);
        b[0] = 0;
        b = pv;
        b[0] = (int)(n << 3) | (b[0] & 7);
    }
    v32t_insert(h, b);
    v32t_poison(h, b);
}

/* cut used block b down to n words if the rest makes a block; the rest is released */
static void v32t_trim(v32_tlsf *h, int *b, size_t n)
{
    size_t s = V32T_SIZE(b);
    int *r;
    if (s < n + 1 + V32_TLSF_MIN)
        return;
    r = b + 1 + n;
    r[0] = (int)((s - n - 1) << 3) | V32T_TAG;  /* used, the block before it (b) used */
    b[0] = (int)(n << 3) | (b[0] & 7);
    h->used -= s - n;
    v32t_release(h, r);
}

static int v32t_region(v32_tlsf *h, int *mem, size_t words)
{
    int *b, *end;
    if (words < 2 + V32_TLSF_MIN || h->pools >= V32_TLSF_POOLS)
        return -1;
    b = mem;
    end = mem + words - 1;                      /* the sentinel */
    end[0] = V32T_TAG;
    b[0] = (int)((words - 2) << 3) | V32T_TAG;
    h->lo[h->pools] = mem;
    h->hi[h->pools] = mem + words;
    h->pools++;
    v32t_insert(h, b);
    v32t_poison(h, b);
    return 0;
}

int v32_tlsf_init(v32_tlsf *h, void *mem, size_t words)
{
    int i;
    h->fl_map = 0;
    for (i = 0; i < V32_TLSF_FL; i++)
        h->sl_map[i] = 0;
    for (i = 0; i < V32_TLSF_FL * V32_TLSF_SL; i++)
        h->heads[i] = NULL;
    h->pools = 0;
    h->used = h->peak = 0;
    h->failures = h->errors = 0;
    h->flags = 0;
    h->grow = NULL;
    h->error = NULL;
    return v32t_region(h, (int *)mem, words);
}

int v32_tlsf_add(v32_tlsf *h, void *mem, size_t words)
{
    int *m = (int *)mem;
    if (h->pools && m == h->hi[h->pools - 1] && words >= 1) {
        /* right after the last region: its sentinel becomes the header of a block over the new words */
        int *b = m - 1;
        int *end = m + words - 1;
        if (words < 1 + V32_TLSF_MIN)
            return -1;
        end[0] = V32T_TAG;
        b[0] = (int)((words - 1) << 3) | V32T_TAG | (b[0] & V32T_PREVFREE);
        h->hi[h->pools - 1] = m + words;
        v32t_release(h, b);
        return 0;
    }
    return v32t_region(h, m, words);
}

void v32_tlsf_set_flags(v32_tlsf *h, int flags)
{
    int i;
    int was = h->flags & V32_TLSF_CHECK;
    h->flags = flags;
    if ((flags & V32_TLSF_CHECK) && !was)                       /* poison the blocks that are already free */
        for (i = 0; i < V32_TLSF_FL * V32_TLSF_SL; i++) {
            int *b;
            for (b = h->heads[i]; b; b = V32T_LINK(b)[0])
                v32t_poison(h, b);
        }
}
void v32_tlsf_set_grow(v32_tlsf *h, int (*grow)(v32_tlsf *, size_t)) { h->grow = grow; }
void v32_tlsf_set_error(v32_tlsf *h, void (*error)(v32_tlsf *, void *, const char *)) { h->error = error; }

int v32_tlsf_owns(v32_tlsf *h, void *p)
{
    int i;
    for (i = 0; i < h->pools; i++)
        if ((int *)p > h->lo[i] && (int *)p < h->hi[i])
            return 1;
    return 0;
}

static int *v32t_find(v32_tlsf *h, size_t n)
{
    int i, f, s;
    unsigned m;
    if (n >= V32_TLSF_SL)
        n += ((size_t)1 << (v32t_msb((unsigned)n) - 4)) - 1;        /* round up to a class whose blocks all fit */
    i = v32t_index(n);
    f = i / V32_TLSF_SL;
    s = i % V32_TLSF_SL;
    if (f >= V32_TLSF_FL)
        return NULL;
    m = h->sl_map[f] & (~0u << s);
    if (!m) {
        if (f + 1 >= V32_TLSF_FL)
            return NULL;
        m = h->fl_map & (~0u << (f + 1));
        if (!m)
            return NULL;
        f = v32t_lsb(m);
        m = h->sl_map[f];
    }
    s = v32t_lsb(m);
    return h->heads[f * V32_TLSF_SL + s];
}

void *v32_tlsf_alloc(v32_tlsf *h, size_t n)
{
    int *b;
    if (n < V32_TLSF_MIN)
        n = V32_TLSF_MIN;
    if (n > V32T_MAXREQ) {
        h->failures++;
        return NULL;
    }
    b = v32t_find(h, n);
    if (!b && h->grow && h->grow(h, n))
        b = v32t_find(h, n);
    if (!b) {
        h->failures++;
        return NULL;
    }
    v32t_remove(h, b);
    h->used += V32T_SIZE(b);
    v32t_trim(h, b, n);
    if (h->used > h->peak)
        h->peak = h->used;
    return b + 1;
}

/* the header of the block p points into, or NULL (and the mistake reported) when p is not a live block of h */
static int *v32t_block(v32_tlsf *h, void *p, const char *op)
{
    int *b = (int *)p - 1;
    const char *what = NULL;
    if ((h->flags & V32_TLSF_CHECK) && !v32_tlsf_owns(h, p))
        what = "pointer not from this heap";
    else if (!(b[0] & V32T_TAG))
        what = "not the start of a block";
    else if (b[0] & V32T_FREE)
        what = "block already free";
    if (!what)
        return b;
    h->errors++;
    if (h->error)
        h->error(h, p, what);
    (void)op;
    return NULL;
}

void v32_tlsf_free(v32_tlsf *h, void *p)
{
    int *b;
    if (!p || !(b = v32t_block(h, p, "free")))
        return;
    h->used -= V32T_SIZE(b);
    v32t_release(h, b);
}

void *v32_tlsf_realloc(v32_tlsf *h, void *p, size_t n)
{
    int *b, *nx, *q;
    size_t s, k;
    if (!p)
        return v32_tlsf_alloc(h, n);
    if (n == 0) {
        v32_tlsf_free(h, p);
        return NULL;
    }
    if (!(b = v32t_block(h, p, "realloc")))
        return NULL;
    if (n < V32_TLSF_MIN)
        n = V32_TLSF_MIN;
    s = V32T_SIZE(b);
    if (n <= s) {
        v32t_trim(h, b, n);
        return p;
    }
    nx = V32T_NEXT(b);
    if ((nx[0] & V32T_FREE) && s + 1 + V32T_SIZE(nx) >= n) {      /* grow into the free block after it */
        size_t t = s + 1 + V32T_SIZE(nx);
        v32t_remove(h, nx);
        b[0] = (int)(t << 3) | (b[0] & 7);
        h->used += t - s;
        v32t_trim(h, b, n);
        if (h->used > h->peak)
            h->peak = h->used;
        return p;
    }
    q = (int *)v32_tlsf_alloc(h, n);
    if (!q)
        return NULL;
    for (k = 0; k < s; k++)
        q[k] = ((int *)p)[k];
    v32_tlsf_free(h, p);
    return q;
}

void *v32_tlsf_calloc(v32_tlsf *h, size_t count, size_t size)
{
    size_t total = count * size, k;
    int *p;
    if (count && total / count != size) {
        h->failures++;
        return NULL;
    }
    p = (int *)v32_tlsf_alloc(h, total);
    if (p)
        for (k = 0; k < total; k++)
            p[k] = 0;
    return p;
}

size_t v32_tlsf_usable(void *p)
{
    return p ? V32T_SIZE((int *)p - 1) : 0;
}

/* walk every region: sizes inside it, the flags agree with the neighbours, no two free blocks touch, footers, the
 * poison of free blocks (V32_TLSF_CHECK), the used count, and every free block on the list of its class */
int v32_tlsf_check(v32_tlsf *h)
{
    int bad = 0, i, listed = 0, walked = 0;
    size_t used = 0;
    for (i = 0; i < h->pools; i++) {
        int *b = h->lo[i], *end = h->hi[i] - 1, prev_free = 0;
        while (b < end) {
            size_t n = V32T_SIZE(b);
            int fr = (b[0] & V32T_FREE) != 0;
            if (!(b[0] & V32T_TAG) || n < V32_TLSF_MIN || b + 1 + n > end) {
                bad++;
                break;                          /* cannot go on in this region */
            }
            if (((b[0] & V32T_PREVFREE) != 0) != prev_free)
                bad++;
            if (fr) {
                size_t k;
                walked++;
                if (prev_free)
                    bad++;
                if ((size_t)b[n] != n)
                    bad++;
                if (h->flags & V32_TLSF_CHECK)
                    for (k = 3; k < n; k++)
                        if (b[k] != V32_TLSF_POISON) {
                            bad++;
                            break;
                        }
            } else {
                used += n;
            }
            prev_free = fr;
            b = V32T_NEXT(b);
        }
        if (b != end || !(end[0] & V32T_TAG) || V32T_SIZE(end) != 0 || (end[0] & V32T_FREE) ||
            ((end[0] & V32T_PREVFREE) != 0) != prev_free)
            bad++;
    }
    for (i = 0; i < V32_TLSF_FL * V32_TLSF_SL; i++) {
        int *b = h->heads[i], *pv = NULL;
        int on = (h->sl_map[i / V32_TLSF_SL] >> (i % V32_TLSF_SL)) & 1;
        if (on != (b != NULL))
            bad++;
        for (; b; pv = b, b = V32T_LINK(b)[0]) {
            listed++;
            if (!v32_tlsf_owns(h, b + 1) || !(b[0] & V32T_FREE) || v32t_index(V32T_SIZE(b)) != i ||
                V32T_LINK(b)[1] != pv) {
                bad++;
                break;
            }
            if (listed > walked + 1)
                break;                          /* a cycle */
        }
    }
    for (i = 0; i < V32_TLSF_FL; i++)
        if (((h->fl_map >> i) & 1) != (h->sl_map[i] != 0))
            bad++;
    if (listed != walked)
        bad++;
    if (used != h->used)
        bad++;
    return bad;
}

void v32_tlsf_stats(v32_tlsf *h, struct v32_tlsf_stats *s)
{
    int i;
    s->total = s->used = s->free = s->largest = 0;
    s->blocks = s->free_blocks = 0;
    for (i = 0; i < h->pools; i++) {
        int *b = h->lo[i], *end = h->hi[i] - 1;
        s->total += (size_t)(end - b) - 1;
        while (b < end) {
            size_t n = V32T_SIZE(b);
            if (b[0] & V32T_FREE) {
                s->free += n;
                s->free_blocks++;
                if (n > s->largest)
                    s->largest = n;
            } else {
                s->used += n;
                s->blocks++;
            }
            b = V32T_NEXT(b);
        }
    }
    s->peak = h->peak;
    s->failures = h->failures;
    s->errors = h->errors;
}

#endif /* V32TLSF_IMPLEMENTATION */
#endif /* V32TLSF_H */
