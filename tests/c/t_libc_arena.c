/* HOSTED: <v32arena.h> arena allocator: raw blocks, marks, malloc-style blocks, V32_ARENA_CHECK, the drop-in malloc macros */
#include "check.h"
#include <stdlib.h>
#include <string.h>
#define V32ARENA_MALLOC                 /* after <stdlib.h>: malloc, calloc, realloc and free become the arena's below */
#include <v32arena.h>

static int region[256];
static int region2[32];
static v32_arena A, B;

static int oom_calls;
static int oom_words;
static v32_arena *oom_arena;

static void on_oom(v32_arena *a, size_t words)
{
    oom_calls++;
    oom_words = (int)words;
    oom_arena = a;
}

static int used_of(const v32_arena *a)
{
    int u;
    v32_arena_info(a, &u, NULL, NULL);
    return u;
}

static int avail_of(const v32_arena *a)
{
    int v;
    v32_arena_info(a, NULL, &v, NULL);
    return v;
}

static int peak_of(const v32_arena *a)
{
    int k;
    v32_arena_info(a, NULL, NULL, &k);
    return k;
}

static void fill(int *p, int n, int seed)
{
    int i;
    for (i = 0; i < n; i++)
        p[i] = seed * 1000 + i;
}

static int intact(const int *p, int n, int seed)
{
    int i;
    for (i = 0; i < n; i++)
        if (p[i] != seed * 1000 + i)
            return 0;
    return 1;
}

static int all_equal(const int *p, int n, int v)
{
    int i;
    for (i = 0; i < n; i++)
        if (p[i] != v)
            return 0;
    return 1;
}

/* a fresh arena over the first `words` words of region, whose contents are first set to 7 */
static void setup(int words, int flags)
{
    int i;
    for (i = 0; i < 256; i++)
        region[i] = 7;
    CHECK(v32_arena_init(&A, region, (size_t)words, flags) == 0);
}

int main(void)
{
    int *p, *q, *r, *a, *b, *c, *a2;
    int i, u, v, k, loc;
    v32_arena_mark m, m1, m2, m3, mb;
    v32_arena *prev;

    /* ---- init ---- */
    CHECK(v32_arena_init(&A, NULL, 10, 0) == -1);
    CHECK(v32_arena_init(NULL, region, 10, 0) == -1);
    setup(200, 0);
    CHECK(used_of(&A) == 0 && avail_of(&A) == 200 && peak_of(&A) == 0);
    CHECK(A.failures == 0 && A.oom == NULL && A.depth == 0);
    v32_arena_info(&A, NULL, NULL, NULL);       /* every argument may be NULL */

    /* ---- raw alloc: fits, does not fit ---- */
    setup(20, 0);
    v32_arena_set_oom(&A, on_oom);
    oom_calls = 0;
    p = v32_arena_alloc(&A, 10);
    CHECK(p == region);
    q = v32_arena_alloc(&A, 10);
    CHECK(q == region + 10);
    CHECK(used_of(&A) == 20 && avail_of(&A) == 0);
    CHECK(oom_calls == 0 && A.failures == 0);
    CHECK(v32_arena_alloc(&A, 1) == NULL);
    CHECK(A.failures == 1 && oom_calls == 1 && oom_words == 1 && oom_arena == &A);
    CHECK(used_of(&A) == 20 && avail_of(&A) == 0);
    CHECK(v32_arena_alloc(&A, 1000) == NULL);
    CHECK(A.failures == 2 && oom_calls == 2 && oom_words == 1000);
    CHECK(used_of(&A) == 20);
    r = v32_arena_alloc(&A, 0);                 /* n == 0: the current top, and not a failure */
    CHECK(r == region + 20 && A.failures == 2);
    CHECK(!v32_arena_owns(&A, r));
    CHECK(v32_arena_malloc(&A, 0) == NULL);     /* a malloc-style block needs 2 words */
    CHECK(A.failures == 3 && oom_calls == 3);
    v32_arena_set_oom(&A, NULL);                /* no hook: still NULL and counted */
    CHECK(v32_arena_alloc(&A, 5) == NULL);
    CHECK(A.failures == 4 && oom_calls == 3);
    CHECK(used_of(&A) == 20 && peak_of(&A) == 20);
    setup(20, 0);
    r = v32_arena_alloc(&A, 0);
    CHECK(r == region && used_of(&A) == 0);

    /* ---- zalloc ---- */
    setup(100, 0);
    p = v32_arena_zalloc(&A, 30);
    CHECK(p == region && all_equal(p, 30, 0));
    CHECK(region[30] == 7);
    CHECK(v32_arena_zalloc(&A, 71) == NULL);
    CHECK(used_of(&A) == 30);

    /* ---- malloc / free, LIFO ---- */
    setup(100, 0);
    p = v32_arena_malloc(&A, 5);
    CHECK(p == region + 1 && v32_arena_block_size(p) == 5);
    CHECK(used_of(&A) == 7);
    q = v32_arena_malloc(&A, 3);
    CHECK(q == region + 8 && v32_arena_block_size(q) == 3);
    CHECK(used_of(&A) == 12);
    CHECK(v32_arena_owns(&A, p) && v32_arena_owns(&A, q));
    CHECK(v32_arena_free(&A, q) == V32_ARENA_OK);
    CHECK(used_of(&A) == 7);
    CHECK(!v32_arena_owns(&A, q));
    CHECK(v32_arena_free(&A, p) == V32_ARENA_OK);
    CHECK(used_of(&A) == 0);
    CHECK(v32_arena_free(&A, NULL) == V32_ARENA_OK);
    CHECK(peak_of(&A) == 12);
    q = v32_arena_malloc(&A, 4);
    CHECK(q == region + 1);                     /* the freed words are handed out again */
    v32_arena_free(&A, q);

    /* ---- out-of-order free, then the newest: both are reclaimed (cascade) ---- */
    setup(100, 0);
    a = v32_arena_malloc(&A, 4);
    b = v32_arena_malloc(&A, 4);
    c = v32_arena_malloc(&A, 4);
    CHECK(used_of(&A) == 18);
    v32_arena_free(&A, a);                      /* not the newest: waits */
    v32_arena_free(&A, b);
    CHECK(used_of(&A) == 18);
    v32_arena_free(&A, c);                      /* the newest: c, b and a go together */
    CHECK(used_of(&A) == 0);
    a = v32_arena_malloc(&A, 4);
    b = v32_arena_malloc(&A, 4);
    c = v32_arena_malloc(&A, 4);
    v32_arena_free(&A, b);
    v32_arena_free(&A, c);                      /* c and the freed b under it; a is still live */
    CHECK(used_of(&A) == 6);
    CHECK(v32_arena_owns(&A, a) && !v32_arena_owns(&A, b));
    v32_arena_free(&A, a);
    CHECK(used_of(&A) == 0);

    /* ---- free never reclaims below a raw block ---- */
    setup(50, 0);
    r = v32_arena_alloc(&A, 2);
    r[0] = 5;
    r[1] = (int)0xC0000001;                     /* looks like the footer of a freed 1-word block */
    p = v32_arena_malloc(&A, 1);
    CHECK(used_of(&A) == 5);
    v32_arena_free(&A, p);
    CHECK(used_of(&A) == 2 && r[0] == 5 && r[1] == (int)0xC0000001);
    setup(50, 0);
    a = v32_arena_malloc(&A, 1);
    r = v32_arena_alloc(&A, 2);
    CHECK(used_of(&A) == 5);
    v32_arena_free(&A, a);                      /* a block under a raw block waits for the reset */
    CHECK(used_of(&A) == 5);
    v32_arena_reset(&A);
    CHECK(used_of(&A) == 0);
    setup(50, 0);
    r = v32_arena_alloc(&A, 2);
    a = v32_arena_malloc(&A, 1);
    b = v32_arena_malloc(&A, 1);
    v32_arena_free(&A, a);
    CHECK(used_of(&A) == 8);
    v32_arena_free(&A, b);                      /* both go, the raw block stays */
    CHECK(used_of(&A) == 2);

    /* ---- free never reclaims below a mark ---- */
    setup(100, 0);
    a = v32_arena_malloc(&A, 2);
    m = v32_arena_mark_top(&A);
    CHECK(A.depth == 1);
    b = v32_arena_malloc(&A, 2);
    CHECK(used_of(&A) == 8);
    v32_arena_free(&A, a);                      /* from before the mark: waits */
    CHECK(used_of(&A) == 8);
    v32_arena_free(&A, b);                      /* inside the scope: reclaimed, down to the mark and no further */
    CHECK(used_of(&A) == 4);
    b = v32_arena_malloc(&A, 2);
    v32_arena_free(&A, b);
    CHECK(used_of(&A) == 4);
    CHECK(v32_arena_release(&A, m) == V32_ARENA_OK);
    CHECK(used_of(&A) == 4 && A.depth == 0);
    c = v32_arena_malloc(&A, 1);
    v32_arena_free(&A, c);                      /* now the freed a under it goes too */
    CHECK(used_of(&A) == 0);

    /* ---- nested marks; releasing an outer one closes the inner ones ---- */
    setup(100, 0);
    m1 = v32_arena_mark_top(&A);
    v32_arena_alloc(&A, 5);
    m2 = v32_arena_mark_top(&A);
    v32_arena_alloc(&A, 5);
    m3 = v32_arena_mark_top(&A);
    v32_arena_alloc(&A, 5);
    CHECK(used_of(&A) == 15 && A.depth == 3);
    CHECK(v32_arena_release(&A, m2) == V32_ARENA_OK);
    CHECK(used_of(&A) == 5 && A.depth == 1);
    CHECK(v32_arena_release(&A, m3) == V32_ARENA_BADMARK);      /* closed with m2 */
    CHECK(used_of(&A) == 5 && A.depth == 1);
    CHECK(v32_arena_release(&A, m2) == V32_ARENA_BADMARK);      /* released already */
    CHECK(used_of(&A) == 5 && A.depth == 1);
    CHECK(v32_arena_release(&A, m1) == V32_ARENA_OK);
    CHECK(used_of(&A) == 0 && A.depth == 0);
    CHECK(v32_arena_release(&A, m1) == V32_ARENA_BADMARK);
    CHECK(used_of(&A) == 0 && A.depth == 0);
    CHECK(peak_of(&A) == 15);
    /* a mark of another arena */
    CHECK(v32_arena_init(&B, region2, 32, 0) == 0);
    v32_arena_alloc(&A, 3);
    m1 = v32_arena_mark_top(&A);
    v32_arena_alloc(&B, 4);
    mb = v32_arena_mark_top(&B);
    v32_arena_alloc(&A, 4);
    CHECK(v32_arena_release(&A, mb) == V32_ARENA_BADMARK);
    CHECK(used_of(&A) == 7 && A.depth == 1);
    CHECK(v32_arena_release(&B, mb) == V32_ARENA_OK);
    CHECK(used_of(&B) == 4);
    CHECK(v32_arena_release(&A, m1) == V32_ARENA_OK);
    CHECK(used_of(&A) == 3);
    /* release restores the raw/mark floor too */
    setup(100, 0);
    m1 = v32_arena_mark_top(&A);
    a = v32_arena_malloc(&A, 2);
    v32_arena_release(&A, m1);
    b = v32_arena_malloc(&A, 2);
    v32_arena_free(&A, b);
    CHECK(used_of(&A) == 0);

    /* ---- reset ---- */
    setup(100, 0);
    v32_arena_alloc(&A, 10);
    m = v32_arena_mark_top(&A);
    v32_arena_malloc(&A, 10);
    v32_arena_reset(&A);
    CHECK(used_of(&A) == 0 && avail_of(&A) == 100 && A.depth == 0);
    CHECK(peak_of(&A) == 22);
    CHECK(v32_arena_release(&A, m) == V32_ARENA_BADMARK);
    p = v32_arena_malloc(&A, 1);
    CHECK(p == region + 1);

    /* ---- realloc: grow the newest in place; an older block is copied ---- */
    setup(100, 0);
    p = v32_arena_malloc(&A, 4);
    fill(p, 4, 3);
    q = v32_arena_realloc(&A, p, 10);
    CHECK(q == p && v32_arena_block_size(q) == 10 && intact(q, 4, 3));
    CHECK(used_of(&A) == 12);
    q = v32_arena_realloc(&A, q, 2);            /* shrinks the newest in place */
    CHECK(q == p && v32_arena_block_size(q) == 2 && intact(q, 2, 3));
    CHECK(used_of(&A) == 4);
    CHECK(v32_arena_realloc(&A, q, 0) == NULL);     /* realloc(p, 0) frees */
    CHECK(used_of(&A) == 0);
    p = v32_arena_realloc(&A, NULL, 5);         /* realloc(NULL, n) is malloc */
    CHECK(p == region + 1 && v32_arena_block_size(p) == 5);
    v32_arena_reset(&A);
    a = v32_arena_malloc(&A, 3);
    b = v32_arena_malloc(&A, 3);
    fill(a, 3, 1);
    a2 = v32_arena_realloc(&A, a, 6);
    CHECK(a2 != a && a2 == b + 5 && v32_arena_block_size(a2) == 6 && intact(a2, 3, 1));
    CHECK(used_of(&A) == 18);
    v32_arena_free(&A, a2);
    CHECK(used_of(&A) == 10);                   /* b is live: it stops the cascade */
    v32_arena_free(&A, b);
    CHECK(used_of(&A) == 0);                    /* b and the freed a */
    v32_arena_reset(&A);
    a = v32_arena_malloc(&A, 5);
    b = v32_arena_malloc(&A, 1);
    CHECK(v32_arena_realloc(&A, a, 2) == a);    /* shrinking an older block: stays, at its size */
    CHECK(v32_arena_block_size(a) == 5 && used_of(&A) == 10);
    /* does not fit: NULL, the block and the arena are as they were */
    setup(20, 0);
    p = v32_arena_malloc(&A, 10);
    fill(p, 10, 4);
    k = A.failures;
    CHECK(v32_arena_realloc(&A, p, 100) == NULL);
    CHECK(A.failures == k + 1 && used_of(&A) == 12 && v32_arena_block_size(p) == 10 && intact(p, 10, 4));
    CHECK(v32_arena_realloc(&A, p, 19) == NULL);            /* 9 more words, 8 left */
    CHECK(used_of(&A) == 12 && intact(p, 10, 4));
    CHECK(v32_arena_realloc(&A, p, 18) == p);               /* exactly the 8 left */
    CHECK(used_of(&A) == 20 && avail_of(&A) == 0 && peak_of(&A) == 20);
    /* a block moved by realloc inside a scope goes away at the release */
    setup(100, 0);
    a = v32_arena_malloc(&A, 2);
    fill(a, 2, 6);
    m = v32_arena_mark_top(&A);
    a2 = v32_arena_realloc(&A, a, 6);           /* a is from before the mark: it is copied */
    CHECK(a2 != a && intact(a2, 2, 6));
    CHECK(used_of(&A) == 12);
    v32_arena_release(&A, m);
    CHECK(used_of(&A) == 4 && !v32_arena_owns(&A, a2));
    CHECK(v32_arena_owns(&A, a) && intact(a, 2, 6));

    /* ---- calloc ---- */
    setup(100, 0);
    p = v32_arena_calloc(&A, 4, 3);
    CHECK(p == region + 1 && v32_arena_block_size(p) == 12 && all_equal(p, 12, 0));
    CHECK(used_of(&A) == 14);
    CHECK(v32_arena_calloc(&A, 0x40000000, 4) == NULL);     /* count * size does not fit a block */
    CHECK(v32_arena_calloc(&A, 50, 2) == NULL);
    CHECK(used_of(&A) == 14);
    p = v32_arena_calloc(&A, 0, 4);
    CHECK(p != NULL && v32_arena_block_size(p) == 0);

    /* ---- info, owns ---- */
    setup(100, 0);
    v32_arena_alloc(&A, 50);
    v32_arena_reset(&A);
    p = v32_arena_alloc(&A, 10);
    v32_arena_info(&A, &u, &v, &k);
    CHECK(u == 10 && v == 90 && k == 50);
    CHECK(v32_arena_owns(&A, p) && v32_arena_owns(&A, p + 9) && !v32_arena_owns(&A, p + 10));
    CHECK(!v32_arena_owns(&A, &loc));

    /* ---- V32_ARENA_CHECK ---- */
    setup(100, V32_ARENA_CHECK);
    CHECK(region[100] == 7);                    /* init does not poison; only words given back are */
    a = v32_arena_malloc(&A, 3);
    b = v32_arena_malloc(&A, 3);
    fill(a, 3, 2);
    CHECK(v32_arena_free(&A, a) == V32_ARENA_OK);   /* out of order: its words are poisoned now */
    CHECK(a[0] == V32_ARENA_POISON && a[1] == V32_ARENA_POISON && a[2] == V32_ARENA_POISON);
    CHECK(v32_arena_free(&A, a) == V32_ARENA_BADPTR);   /* twice */
    CHECK(v32_arena_realloc(&A, a, 8) == NULL);
    CHECK(used_of(&A) == 10);
    CHECK(v32_arena_free(&A, b) == V32_ARENA_OK);       /* b, then a under it */
    CHECK(used_of(&A) == 0);
    CHECK(all_equal(region, 10, V32_ARENA_POISON));
    CHECK(v32_arena_free(&A, b) == V32_ARENA_BADPTR);   /* b is not in the arena any more */
    CHECK(v32_arena_free(&A, a) == V32_ARENA_BADPTR);
    CHECK(v32_arena_free(&A, &loc) == V32_ARENA_BADPTR);        /* foreign pointers */
    CHECK(v32_arena_free(&A, region2 + 4) == V32_ARENA_BADPTR);
    CHECK(v32_arena_free(&A, region + 50) == V32_ARENA_BADPTR);
    p = (malloc)(4);                            /* the library's own heap */
    CHECK(p != NULL);
    CHECK(v32_arena_free(&A, p) == V32_ARENA_BADPTR);
    (free)(p);
    r = v32_arena_zalloc(&A, 5);                /* the inside of a raw block is not a block either */
    CHECK(v32_arena_free(&A, r + 2) == V32_ARENA_BADPTR);
    CHECK(v32_arena_free(&A, NULL) == V32_ARENA_OK);
    v32_arena_reset(&A);
    CHECK(all_equal(region, 10, V32_ARENA_POISON));     /* reset poisons what was in use */
    m = v32_arena_mark_top(&A);
    p = v32_arena_alloc(&A, 4);
    fill(p, 4, 9);
    CHECK(v32_arena_release(&A, m) == V32_ARENA_OK);
    CHECK(p[0] == V32_ARENA_POISON && p[3] == V32_ARENA_POISON);        /* released words are poisoned */
    p = v32_arena_malloc(&A, 6);
    v32_arena_realloc(&A, p, 2);                /* shrinking poisons the cut-off words */
    CHECK(p[3] == V32_ARENA_POISON && p[6] == V32_ARENA_POISON && v32_arena_block_size(p) == 2);
    CHECK(V32_ARENA_POISON == (int)0xDEADBEEF);
    /* a stale mark with the same depth is caught only by its poison; the plain cases are caught directly */
    setup(100, V32_ARENA_CHECK);
    m1 = v32_arena_mark_top(&A);
    v32_arena_release(&A, m1);
    CHECK(v32_arena_release(&A, m1) == V32_ARENA_BADMARK);

    /* ---- the V32ARENA_MALLOC macros ---- */
    setup(100, 0);
    prev = v32_arena_use(&A);
    CHECK(v32_arena_current == &A);
    p = malloc(5);
    CHECK(p == region + 1 && v32_arena_owns(&A, p) && v32_arena_block_size(p) == 5);
    fill(p, 5, 8);
    p = realloc(p, 9);                          /* the newest block: in place */
    CHECK(p == region + 1 && v32_arena_block_size(p) == 9 && intact(p, 5, 8));
    q = calloc(2, 3);
    CHECK(v32_arena_owns(&A, q) && all_equal(q, 6, 0) && v32_arena_block_size(q) == 6);
    CHECK(used_of(&A) == 11 + 8);
    free(q);
    CHECK(used_of(&A) == 11);
    free(NULL);
    r = (malloc)(4);                            /* the library's malloc, not the arena's */
    CHECK(r != NULL && !v32_arena_owns(&A, r) && used_of(&A) == 11);
    r[0] = 1;
    (free)(r);
    free(p);
    CHECK(used_of(&A) == 0);
    CHECK(v32_arena_use(prev) == &A);
    CHECK(v32_arena_current == prev);

    /* ---- many blocks: contents survive, and everything is returned ---- */
    setup(256, 0);
    for (i = 0; i < 10; i++) {
        p = v32_arena_malloc(&A, 5);
        CHECK(p != NULL);
        fill(p, 5, i);
    }
    CHECK(used_of(&A) == 70);
    for (i = 0; i < 10; i++)
        CHECK(intact(region + 1 + i * 7, 5, i));

    return 0;
}
