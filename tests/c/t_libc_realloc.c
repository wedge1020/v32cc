/* HOSTED: realloc: growing into a free block before and after the block, shrinking next to a free block, and a random stress */
#include "check.h"
#include <stdlib.h>
#include <string.h>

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

#define NSLOT 48
static int *slot[NSLOT];
static int len[NSLOT];
static int seed[NSLOT];
static unsigned rng = 12345;

static unsigned rnd(void)
{
    rng = rng * 1103515245u + 12345u;
    return (rng >> 8) & 0xFFFFFF;
}

int main(void)
{
    int *a, *b, *c, *d, *e;
    int i, k, bad;

    /* a hole before the block: the block slides down into it, the data comes along */
    a = malloc(100); b = malloc(50); c = malloc(10);
    fill(b, 50, 7);
    free(a);
    d = realloc(b, 120);                    /* 100 + 3 + 50 words are there: no new block is needed */
    CHECK(d == a);
    CHECK(intact(d, 50, 7));
    CHECK(realloc(d, 130) != NULL);
    free(c);

    /* holes on both sides */
    a = malloc(40); b = malloc(40); c = malloc(40); d = malloc(40); e = malloc(8);
    fill(c, 40, 3);
    free(a); free(b); free(d);
    c = realloc(c, 125);                    /* 40+3+40 before, 40+3 behind, 40+3 (a) ... */
    CHECK(c != NULL && intact(c, 40, 3));
    free(c); free(e);

    /* the free block behind: grows in place */
    a = malloc(30); b = malloc(60); c = malloc(5);
    fill(a, 30, 11);
    free(b);
    d = realloc(a, 80);
    CHECK(d == a && intact(d, 30, 11));
    free(d); free(c);

    /* shrinking next to a free block: the cut-off tail joins it, so the two make one block again */
    a = malloc(100); b = malloc(100); c = malloc(10);
    free(b);
    a = realloc(a, 50);
    CHECK(a != NULL);
    d = malloc(150);                        /* the cut-off 47 words + a header + the 100 of b */
    CHECK(d == a + 50 + 3);
    free(d); free(a); free(c);

    /* growing something that cannot slide or merge: moves, data intact */
    a = malloc(20); b = malloc(20);
    fill(a, 20, 5);
    a = realloc(a, 2000);
    CHECK(a != NULL && intact(a, 20, 5));
    free(a); free(b);

    /* random stress: every slot's data survives every malloc / realloc / free around it */
    for (i = 0; i < NSLOT; i++) { slot[i] = NULL; len[i] = 0; }
    bad = 0;
    for (k = 0; k < 6000; k++) {
        i = rnd() % NSLOT;
        if (slot[i] && !intact(slot[i], len[i], seed[i]))
            bad++;
        switch (rnd() % 4) {
        case 0:
            free(slot[i]);
            slot[i] = NULL; len[i] = 0;
            break;
        case 1:
            free(slot[i]);
            len[i] = 1 + rnd() % 300;
            slot[i] = malloc(len[i]);
            seed[i] = k % 97;
            if (slot[i]) fill(slot[i], len[i], seed[i]); else len[i] = 0;
            break;
        default: {
            int nl = 1 + rnd() % 600;
            int *np = slot[i] ? realloc(slot[i], nl) : malloc(nl);
            if (np) {
                int keep = len[i] < nl ? len[i] : nl;
                if (slot[i] && !intact(np, keep, seed[i]))
                    bad++;
                slot[i] = np; len[i] = nl; seed[i] = k % 89;
                fill(np, nl, seed[i]);
            }
        }
        }
    }
    for (i = 0; i < NSLOT; i++) {
        if (slot[i] && !intact(slot[i], len[i], seed[i]))
            bad++;
        free(slot[i]);
    }
    CHECK(bad == 0);
    /* everything is free again: one big block */
    a = malloc(500000);
    CHECK(a != NULL);
    return 0;
}
