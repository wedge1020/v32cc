/* <v32arena.h> -- arena (region) allocation for Vircon32 programs.  EXPERIMENTAL (since 20261124-dev).
 *
 * An alternative to malloc()/free() over the stock Vircon32 heap (misc.h) or the hosted C library's best-fit heap
 * (v32-heap(3)).  An arena is a region of RAM that YOU give it, handed out by a bump pointer:
 *
 *   v32_arena_alloc     n words, no header: the cheapest allocation there is (a compare and an add)
 *   v32_arena_mark      remember the top
 *   v32_arena_release   free everything allocated since a mark, in one step
 *   v32_arena_malloc    malloc-style blocks (2 words of overhead, against 3 for the hosted heap and the stock one):
 *   v32_arena_free        free() gives a block back when it is the newest one, and the blocks under it that were
 *   v32_arena_realloc     freed before it; any other block waits for the next release.  realloc grows the newest
 *                         block in place.
 *
 * Every size is in WORDS (sizeof(int) == 1 on Vircon32).  Nothing here touches a global heap pointer: an arena owns
 * only the region passed to v32_arena_init, so it can live beside the C library's heap, the stock malloc, or another
 * runtime's heap (v32lua's, through the FFI) without either one freeing the other's memory.
 *
 * Out of memory is recoverable: a request that does not fit returns NULL and leaves the arena as it was.  An arena
 * can instead have an out-of-memory hook (v32_arena_set_oom) that reports and halts, or grows nothing and returns.
 *
 * USE
 *   Hosted (--hosted): the implementation is in the C library (libc/arena.c); include this header and call.
 *   Bare console:      in ONE source file write
 *                          #define V32ARENA_IMPLEMENTATION
 *                          #include <v32arena.h>
 *                      it needs nothing from any library.
 *   Drop-in malloc:    #define V32ARENA_MALLOC before including this header (after <stdlib.h>, if that is included)
 *                      maps malloc/calloc/realloc/free in that file to the arena set with v32_arena_use.  The names
 *                      are function-like macros, so (malloc)(n) and &malloc still mean the library's.  A pointer
 *                      from one allocator must never be given to the other's free or realloc.
 *
 * See v32-arena(3) and docs/ARENA.md.
 */
#ifndef V32ARENA_H
#define V32ARENA_H

#include <stddef.h>

typedef struct v32_arena v32_arena;

struct v32_arena {
    int *base;          /* first word of the region */
    int *top;           /* next free word */
    int *end;           /* one past the last word */
    int *floor;         /* free() never reclaims below this: raw blocks and marks are under it */
    int depth;          /* marks open */
    int peak;           /* most words ever in use (top - base) */
    int flags;          /* V32_ARENA_CHECK, ... */
    int failures;       /* requests that did not fit */
    void (*oom)(v32_arena *a, size_t words);   /* called when a request does not fit, with the words the arena lacked
                                                   room for (a malloc-style block counts its 2 words; an in-place realloc
                                                   only the growth); NULL: just return NULL */
};

/* A mark is a value: copy it, keep it in a local, pass it back to v32_arena_release. */
typedef struct v32_arena_mark {
    int *top;
    int *floor;
    int depth;          /* the arena's depth once the mark is open (1 for the outermost) */
} v32_arena_mark;

/* flags */
#define V32_ARENA_CHECK   1     /* poison released and freed words, check marks and blocks (slower; for debugging) */

/* What V32_ARENA_CHECK writes over memory that is no longer allocated.  As a float it is a NaN, as a pointer far
 * outside RAM, as an int a large negative number: a dangling use shows up quickly. */
#define V32_ARENA_POISON  ((int)0xDEADBEEF)

/* v32_arena_release and v32_arena_free return one of these */
#define V32_ARENA_OK        0
#define V32_ARENA_BADMARK  -1   /* not a mark of this arena that is still open */
#define V32_ARENA_BADPTR   -2   /* (free, with V32_ARENA_CHECK) not a live block of this arena, or freed twice */

/* Region: [start, start + words).  Returns 0, or -1 if the region is unusable (NULL, or words < 0). */
int  v32_arena_init(v32_arena *a, void *start, size_t words, int flags);
void v32_arena_set_oom(v32_arena *a, void (*oom)(v32_arena *a, size_t words));

/* Raw allocation: n words, uninitialised, no header.  NULL if it does not fit.  n == 0 gives a valid pointer to no
 * words (the current top).  A raw block cannot be given to v32_arena_free; it goes at the next release or reset. */
void *v32_arena_alloc(v32_arena *a, size_t n);
void *v32_arena_zalloc(v32_arena *a, size_t n);        /* the same, zero-filled */

/* Scopes.  release(m) frees everything allocated since m and closes m and every mark opened after it.
 * A mark that cannot be open in this arena (deeper than the open marks, or outside the live part) is V32_ARENA_BADMARK
 * and changes nothing.  A mark that was closed and whose depth has been reached again since is NOT detected: it
 * releases down to its old top.  With V32_ARENA_CHECK the poison shows what that freed. */
v32_arena_mark v32_arena_mark_top(v32_arena *a);
int  v32_arena_release(v32_arena *a, v32_arena_mark m);
void v32_arena_reset(v32_arena *a);                    /* release everything, close every mark */

/* malloc-style blocks.  free(NULL) and realloc(NULL, n) behave as in ISO C; realloc(p, 0) frees p, returns NULL. */
void *v32_arena_malloc(v32_arena *a, size_t n);
void *v32_arena_calloc(v32_arena *a, size_t count, size_t size);
void *v32_arena_realloc(v32_arena *a, void *p, size_t n);
int   v32_arena_free(v32_arena *a, void *p);
size_t v32_arena_block_size(const void *p);            /* payload words of a malloc-style block */

/* Queries */
int  v32_arena_owns(const v32_arena *a, const void *p);  /* p is in the live part: base <= p < top */
void v32_arena_info(const v32_arena *a, int *used, int *avail, int *peak);

/* The arena that the V32ARENA_MALLOC macros use */
extern v32_arena *v32_arena_current;
v32_arena *v32_arena_use(v32_arena *a);                /* returns the previous one */

#ifdef V32ARENA_MALLOC
#undef malloc
#undef calloc
#undef realloc
#undef free
#define malloc(n)      v32_arena_malloc(v32_arena_current, (n))
#define calloc(c, s)   v32_arena_calloc(v32_arena_current, (c), (s))
#define realloc(p, n)  v32_arena_realloc(v32_arena_current, (p), (n))
#define free(p)        ((void)v32_arena_free(v32_arena_current, (p)))
#endif

#endif /* V32ARENA_H */


/* ================================================================================================= implementation */
#if defined(V32ARENA_IMPLEMENTATION) && !defined(V32ARENA_IMPLEMENTED)
#define V32ARENA_IMPLEMENTED

/* Block layout (malloc-style):  [ header ][ payload: n words ][ footer ]
 *   header  n
 *   footer  n | TAG, and | FREED once the block was freed out of order
 * free(p) of the newest block lowers the top to its header, then keeps lowering while the word under the top is the
 * footer of a FREED block -- but never below a->floor, under which there are raw blocks (no footer) or a mark.
 * n is under 2^22 on Vircon32 (4 M words of RAM), so the two flag bits never meet a size. */
#define V32A_TAG    0x40000000
#define V32A_FREED  ((int)0x80000000)
#define V32A_SIZE   0x3FFFFFFF

v32_arena *v32_arena_current;

static void v32a_poison(int *from, int *to)
{
    while (from < to)
        *from++ = V32_ARENA_POISON;
}

int v32_arena_init(v32_arena *a, void *start, size_t words, int flags)
{
    if (!a || !start || (int)words < 0)
        return -1;
    a->base = (int *)start;
    a->top = a->base;
    a->end = a->base + words;
    a->floor = a->base;
    a->depth = 0;
    a->peak = 0;
    a->flags = flags;
    a->failures = 0;
    a->oom = NULL;              /* (the region is not poisoned up front: only words that were allocated and given back) */
    return 0;
}

void v32_arena_set_oom(v32_arena *a, void (*oom)(v32_arena *a, size_t words))
{
    a->oom = oom;
}

/* Room for n more words?  On failure call the hook (which may halt) and return 0. */
static int v32a_room(v32_arena *a, size_t n)
{
    if (n <= (size_t)(a->end - a->top))
        return 1;
    a->failures++;
    if (a->oom)
        a->oom(a, n);
    return 0;
}

static void v32a_bump(v32_arena *a, size_t n)
{
    int used;
    a->top += n;
    used = (int)(a->top - a->base);
    if (used > a->peak)
        a->peak = used;
}

void *v32_arena_alloc(v32_arena *a, size_t n)
{
    int *p;
    if (!v32a_room(a, n))
        return NULL;
    p = a->top;
    v32a_bump(a, n);
    a->floor = a->top;          /* no footer: free() must not look under here */
    return p;
}

void *v32_arena_zalloc(v32_arena *a, size_t n)
{
    int *p = (int *)v32_arena_alloc(a, n);
    size_t i;
    if (p)
        for (i = 0; i < n; i++)
            p[i] = 0;
    return p;
}

v32_arena_mark v32_arena_mark_top(v32_arena *a)
{
    v32_arena_mark m;
    m.top = a->top;
    m.floor = a->floor;
    m.depth = ++a->depth;
    a->floor = a->top;          /* free() inside the scope stops at the mark */
    return m;
}

int v32_arena_release(v32_arena *a, v32_arena_mark m)
{
    /* Open marks have depths 1..a->depth and tops that do not decrease with depth, so a mark of this arena that is
     * still open has m.depth <= a->depth and base <= m.top <= top.  A closed mark can pass that test if as many
     * marks were opened again since; with V32_ARENA_CHECK the poison catches what it then frees. */
    if (m.depth < 1 || m.depth > a->depth || m.top < a->base || m.top > a->top || m.floor < a->base || m.floor > m.top)
        return V32_ARENA_BADMARK;
    if (a->flags & V32_ARENA_CHECK)
        v32a_poison(m.top, a->top);
    a->top = m.top;
    a->floor = m.floor;
    a->depth = m.depth - 1;
    return V32_ARENA_OK;
}

void v32_arena_reset(v32_arena *a)
{
    if (a->flags & V32_ARENA_CHECK)
        v32a_poison(a->base, a->top);
    a->top = a->base;
    a->floor = a->base;
    a->depth = 0;
}

void *v32_arena_malloc(v32_arena *a, size_t n)
{
    int *h;
    if (n > V32A_SIZE || !v32a_room(a, n + 2))
        return NULL;
    h = a->top;
    v32a_bump(a, n + 2);
    h[0] = (int)n;
    h[n + 1] = (int)n | V32A_TAG;
    return h + 1;
}

void *v32_arena_calloc(v32_arena *a, size_t count, size_t size)
{
    size_t n, i;
    int *p;
    if (size && count > V32A_SIZE / size)
        return NULL;
    n = count * size;
    p = (int *)v32_arena_malloc(a, n);
    if (p)
        for (i = 0; i < n; i++)
            p[i] = 0;
    return p;
}

size_t v32_arena_block_size(const void *p)
{
    return (size_t)(((const int *)p)[-1] & V32A_SIZE);
}

/* Is p (a payload pointer) a live malloc-style block of a?  Used with V32_ARENA_CHECK only: it reads the header and
 * footer, which are in the arena whenever p is. */
static int v32a_valid(const v32_arena *a, const int *p)
{
    int n;
    if (p <= a->base || p >= a->top)
        return 0;
    n = p[-1];
    if (n < 0 || n > V32A_SIZE || n >= (int)(a->top - p))      /* the footer, p[n], must be below the top */
        return 0;
    return p[n] == (n | V32A_TAG);      /* tagged, the same size, not FREED */
}

int v32_arena_free(v32_arena *a, void *ptr)
{
    int *p = (int *)ptr;
    int n;
    if (!p)
        return V32_ARENA_OK;
    if ((a->flags & V32_ARENA_CHECK) && !v32a_valid(a, p))
        return V32_ARENA_BADPTR;
    n = p[-1];
    if (p + n + 1 != a->top || p - 1 < a->floor) {
        /* not the newest block, or one from before the newest mark or raw block: remember it is free */
        p[n] |= V32A_FREED;
        if (a->flags & V32_ARENA_CHECK)
            v32a_poison(p, p + n);
        return V32_ARENA_OK;
    }
    a->top = p - 1;                     /* the newest: give it back, and every freed block under it */
    while (a->top - 2 >= a->floor) {
        int f = a->top[-1];
        int m;
        if ((f & (V32A_TAG | V32A_FREED)) != (V32A_TAG | V32A_FREED))
            break;
        m = f & V32A_SIZE;
        if (a->top - (m + 2) < a->floor)
            break;
        a->top -= m + 2;
    }
    if (a->flags & V32_ARENA_CHECK)
        v32a_poison(a->top, p + n + 1);
    return V32_ARENA_OK;
}

void *v32_arena_realloc(v32_arena *a, void *ptr, size_t n)
{
    int *p = (int *)ptr;
    int *q;
    int old, i;
    if (!p)
        return v32_arena_malloc(a, n);
    if (!n) {
        v32_arena_free(a, p);
        return NULL;
    }
    if ((a->flags & V32_ARENA_CHECK) && !v32a_valid(a, p))
        return NULL;
    if (n > V32A_SIZE)
        return NULL;
    old = p[-1];
    if (p + old + 1 == a->top && p - 1 >= a->floor) {   /* the newest block: grow or shrink in place */
        if ((int)n > old && !v32a_room(a, n - old))
            return NULL;
        a->top = p + 1 + n;
        if (a->top - a->base > a->peak)
            a->peak = (int)(a->top - a->base);
        if ((a->flags & V32_ARENA_CHECK) && (int)n < old)
            v32a_poison(p + n + 1, p + old + 1);
        p[-1] = (int)n;
        p[n] = (int)n | V32A_TAG;
        return p;
    }
    if ((int)n <= old)                  /* shrinking a block under others: it stays where it is, at its size */
        return p;
    q = (int *)v32_arena_malloc(a, n);
    if (!q)
        return NULL;
    for (i = 0; i < old; i++)
        q[i] = p[i];
    v32_arena_free(a, p);
    return q;
}

int v32_arena_owns(const v32_arena *a, const void *p)
{
    return (const int *)p >= a->base && (const int *)p < a->top;
}

void v32_arena_info(const v32_arena *a, int *used, int *avail, int *peak)
{
    if (used)
        *used = (int)(a->top - a->base);
    if (avail)
        *avail = (int)(a->end - a->top);
    if (peak)
        *peak = a->peak;
}

v32_arena *v32_arena_use(v32_arena *a)
{
    v32_arena *old = v32_arena_current;
    v32_arena_current = a;
    return old;
}

#endif /* V32ARENA_IMPLEMENTATION */
