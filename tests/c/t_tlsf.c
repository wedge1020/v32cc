/* <v32tlsf.h> on a bare console (NULL is -1): random alloc/free/realloc against a shadow model with v32_tlsf_check
 * after every step, coalescing back to one block, double free, poison, extension with v32_tlsf_add, grow hook, OOM */
#include "check.h"
#define V32TLSF_IMPLEMENTATION
#include <v32tlsf.h>

#define WORDS 12000
#define SLOTS 48

int pool[WORDS];
int extra[3000];
v32_tlsf heap;
unsigned seed = 12345;

int *ptr[SLOTS];
int len[SLOTS];
int tag[SLOTS];

static unsigned rnd(void)
{
    seed = seed * 1103515245u + 12345u;
    return (seed >> 8) & 0xFFFFFF;
}

static void fill(int i)
{
    int k;
    for (k = 0; k < len[i]; k++)
        ptr[i][k] = tag[i] + k;
}

static int intact(int i)
{
    int k;
    for (k = 0; k < len[i]; k++)
        if (ptr[i][k] != tag[i] + k)
            return 0;
    return 1;
}

int errs_seen;
void on_error(v32_tlsf *h, void *p, const char *what)
{
    (void)h; (void)p; (void)what;
    errs_seen++;
}

int grow_calls;
int grow(v32_tlsf *h, size_t words)
{
    grow_calls++;
    if (grow_calls > 1)
        return 0;
    return v32_tlsf_add(h, extra, 3000) == 0 && words < 2900;
}

int main(void)
{
    struct v32_tlsf_stats st, st0;
    int step, i, bad_checks = 0, bad_data = 0, fails = 0;
    int *a, *b, *c;

    CHECK(v32_tlsf_init(&heap, pool, 4) == -1);
    CHECK(v32_tlsf_init(&heap, pool, WORDS) == 0);
    v32_tlsf_set_flags(&heap, V32_TLSF_CHECK);
    v32_tlsf_set_error(&heap, on_error);
    CHECK(v32_tlsf_check(&heap) == 0);
    v32_tlsf_stats(&heap, &st0);
    CHECK(st0.free == WORDS - 2 && st0.largest == WORDS - 2 && st0.free_blocks == 1 && st0.used == 0);

    /* 1 word of overhead, minimum 3, and a block is reused once freed */
    a = (int *)v32_tlsf_alloc(&heap, 10);
    b = (int *)v32_tlsf_alloc(&heap, 1);
    CHECK(a && b && b == a + 11 && v32_tlsf_usable(b) == 3);
    v32_tlsf_free(&heap, a);
    c = (int *)v32_tlsf_alloc(&heap, 10);
    CHECK(c == a);
    v32_tlsf_free(&heap, b);
    v32_tlsf_free(&heap, c);
    CHECK(v32_tlsf_check(&heap) == 0);
    v32_tlsf_stats(&heap, &st);
    CHECK(st.free_blocks == 1 && st.free == WORDS - 2);         /* merged back into one block */

    /* random work against the shadow model */
    for (i = 0; i < SLOTS; i++)
        ptr[i] = 0;
    for (step = 0; step < 700; step++) {
        int s = (int)(rnd() % SLOTS);
        unsigned op = rnd() % 10;
        int n = (int)(rnd() % (rnd() % 8 == 0 ? 900 : 40));
        if (!ptr[s]) {
            ptr[s] = (int *)v32_tlsf_alloc(&heap, (size_t)n);
            if (!ptr[s]) {
                fails++;
                continue;
            }
            len[s] = n;
            tag[s] = (int)rnd();
            fill(s);
        } else if (op < 5) {
            if (!intact(s))
                bad_data++;
            v32_tlsf_free(&heap, ptr[s]);
            ptr[s] = 0;
        } else {
            int *q;
            if (!intact(s))
                bad_data++;
            q = (int *)v32_tlsf_realloc(&heap, ptr[s], (size_t)(n ? n : 1));
            if (!q) {
                fails++;
                continue;
            }
            ptr[s] = q;
            len[s] = len[s] < (n ? n : 1) ? len[s] : (n ? n : 1);
            if (!intact(s))
                bad_data++;
            len[s] = n ? n : 1;
            fill(s);
        }
        if (step % 4 == 0 && v32_tlsf_check(&heap))
            bad_checks++;
    }
    if (v32_tlsf_check(&heap))
        bad_checks++;
    CHECK(bad_checks == 0);
    CHECK(bad_data == 0);
    CHECK(errs_seen == 0);
    v32_tlsf_stats(&heap, &st);
    CHECK(st.peak >= st.used && st.used + st.free + (size_t)(st.blocks + st.free_blocks - 1) == WORDS - 2);
    for (i = 0; i < SLOTS; i++)
        if (ptr[i]) {
            if (!intact(i))
                bad_data++;
            v32_tlsf_free(&heap, ptr[i]);
            ptr[i] = 0;
        }
    CHECK(bad_data == 0);
    CHECK(v32_tlsf_check(&heap) == 0);
    v32_tlsf_stats(&heap, &st);
    CHECK(st.used == 0 && st.free_blocks == 1 && st.free == WORDS - 2 && st.blocks == 0);

    /* mistakes are caught and change nothing */
    a = (int *)v32_tlsf_alloc(&heap, 5);
    v32_tlsf_free(&heap, a);
    v32_tlsf_free(&heap, a);                                      /* twice */
    CHECK(errs_seen == 1 && heap.errors == 1);
    v32_tlsf_free(&heap, &extra[10]);                             /* not ours */
    CHECK(errs_seen == 2);
    CHECK(v32_tlsf_check(&heap) == 0);
    a = (int *)v32_tlsf_alloc(&heap, 20);
    b = (int *)v32_tlsf_alloc(&heap, 20);
    v32_tlsf_free(&heap, a);
    a[10] = 7;                                                    /* write after free: the poison shows it */
    CHECK(v32_tlsf_check(&heap) != 0);
    a[10] = V32_TLSF_POISON;
    CHECK(v32_tlsf_check(&heap) == 0);

    /* realloc grows in place into a free neighbour, shrinks in place */
    v32_tlsf_free(&heap, b);
    a = (int *)v32_tlsf_alloc(&heap, 10);
    b = (int *)v32_tlsf_realloc(&heap, a, 300);
    CHECK(b == a);
    b = (int *)v32_tlsf_realloc(&heap, a, 4);
    CHECK(b == a && v32_tlsf_usable(a) == 4);
    v32_tlsf_free(&heap, a);

    /* calloc zeroes; overflow is refused */
    a = (int *)v32_tlsf_alloc(&heap, 50);
    for (i = 0; i < 50; i++)
        a[i] = 99;
    v32_tlsf_free(&heap, a);
    b = (int *)v32_tlsf_calloc(&heap, 5, 10);
    c = b;
    for (i = 0; i < 50; i++)
        if (b[i])
            c = 0;
    CHECK(b && c == b);
    v32_tlsf_free(&heap, b);
    CHECK(v32_tlsf_calloc(&heap, 0x10000, 0x10000) == 0);

    /* out of memory: NULL, nothing changed; then the grow hook adds the extra region */
    i = heap.failures;
    CHECK(v32_tlsf_alloc(&heap, WORDS) == 0 && heap.failures == i + 1);
    CHECK(v32_tlsf_check(&heap) == 0);
    v32_tlsf_set_grow(&heap, grow);
    b = (int *)v32_tlsf_alloc(&heap, WORDS - 1000);              /* most of the pool */
    a = (int *)v32_tlsf_alloc(&heap, 2500);                       /* does not fit: grow adds extra[] */
    CHECK(b != 0);
    CHECK(a != 0);
    CHECK(v32_tlsf_owns(&heap, a) && a + 2500 > extra && a + 2500 <= extra + 3000);    /* extra[] may extend pool[] */
    CHECK(grow_calls == 1);
    CHECK(v32_tlsf_check(&heap) == 0);
    v32_tlsf_free(&heap, a);
    v32_tlsf_free(&heap, b);
    CHECK(v32_tlsf_alloc(&heap, 5000) != 0 && v32_tlsf_alloc(&heap, 5000) != 0);

    /* a region right after the last one extends it: one block again */
    CHECK(v32_tlsf_init(&heap, pool, 6000) == 0);
    CHECK(v32_tlsf_add(&heap, pool + 6000, 6000) == 0);
    CHECK(heap.pools == 1 && v32_tlsf_check(&heap) == 0);
    v32_tlsf_stats(&heap, &st);
    CHECK(st.free_blocks == 1 && st.largest == WORDS - 2);
    a = (int *)v32_tlsf_alloc(&heap, 9000);
    CHECK(a != 0);
    return 0;
}
