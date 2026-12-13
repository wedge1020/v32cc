/* MALLOC=TLSF: a bare console program's misc.h malloc/free/calloc/realloc become the <v32tlsf.h> heap */
#include "check.h"
#include "misc.h"
#include <v32tlsf.h>

int main(void)
{
    int *a, *b, *c, *p[40];
    int i, ok;
    v32_tlsf *h;
    struct v32_tlsf_stats st;

    CHECK(malloc(0) == NULL && calloc(0, 5) == NULL);
    a = (int *)malloc(100);
    h = v32_tlsf_default();
    CHECK(a != NULL && h != NULL && v32_tlsf_owns(h, a));
    CHECK(h->lo[0] == (int *)malloc_start_address);             /* misc.h's region */
    CHECK(v32_tlsf_usable(a) == 100);                           /* the tlsf header, not misc.h's block */
    b = (int *)malloc(50);
    free(a);
    c = (int *)malloc(100);
    CHECK(c == a);                                              /* the freed block is reused */
    for (i = 0; i < 100; i++)
        c[i] = i;
    c = (int *)realloc(c, 400);                                 /* moves past b, keeps the data */
    ok = c != NULL;
    for (i = 0; ok && i < 100; i++)
        if (c[i] != i)
            ok = 0;
    CHECK(ok);
    c = (int *)realloc(c, 0);
    CHECK(c == NULL);
    a = (int *)calloc(10, 10);
    ok = a != NULL;
    for (i = 0; ok && i < 100; i++)
        if (a[i])
            ok = 0;
    CHECK(ok);
    free(a);
    free(b);
    free(NULL);
    for (i = 0; i < 40; i++)
        p[i] = (int *)malloc(i * 7 + 1);
    for (i = 0; i < 40; i += 2)
        free(p[i]);
    for (i = 1; i < 40; i += 2)
        free(p[i]);
    CHECK(v32_tlsf_check(h) == 0);
    v32_tlsf_stats(h, &st);
    CHECK(st.used == 0 && st.free_blocks == 1 && h->errors == 0);  /* everything merged back */
    free(p[3]);                                                 /* twice: caught, nothing changes */
    CHECK(h->errors == 1 && v32_tlsf_check(h) == 0);
    return 0;
}
