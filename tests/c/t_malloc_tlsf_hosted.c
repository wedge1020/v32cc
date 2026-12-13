/* HOSTED MALLOC=TLSF: the C library's malloc family is the <v32tlsf.h> heap; strdup, printf and v32_heap_info use it */
#include "check.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <errno.h>
#include <v32tlsf.h>

int main(void)
{
    char *s, *t;
    int *a, *b, i, ok, start, end, used, fr, big, used0, fr0;
    v32_tlsf *h;

    a = malloc(0);                                              /* ISO: a unique pointer, freeable */
    h = v32_tlsf_default();
    CHECK(a != NULL && h != NULL && v32_tlsf_owns(h, a));
    free(a);
    v32_heap_info(&start, &end, &used0, &fr0, &big);
    CHECK(start == 1024 * 1024 && end == 4 * 1024 * 1024 - 256 * 1024 - 1 && used0 == 0);
    s = strdup("constant-time heap");
    CHECK(s && !strcmp(s, "constant-time heap") && v32_tlsf_owns(h, s));
    v32_heap_info(NULL, NULL, &used, &fr, NULL);
    CHECK(used == 19 && fr == fr0 - 20);                        /* 19 words and one of header */
    t = malloc(64);
    sprintf(t, "%s %d", s, 42);
    CHECK(!strcmp(t, "constant-time heap 42"));
    t = realloc(t, 1000);
    CHECK(t && !strcmp(t, "constant-time heap 42"));
    free(s);
    free(t);
    b = calloc(30, 3);
    ok = b != NULL;
    for (i = 0; ok && i < 90; i++)
        if (b[i])
            ok = 0;
    CHECK(ok);
    free(b);
    errno = 0;
    CHECK(malloc(5 * 1024 * 1024) == NULL && errno == ENOMEM);
    CHECK(calloc(0x10000, 0x10000) == NULL);
    CHECK(aligned_alloc(4, 6) == NULL && (a = aligned_alloc(2, 8)) != NULL);
    free(a);
    CHECK(v32_tlsf_check(h) == 0);
    v32_heap_info(NULL, NULL, &used, &fr, &big);
    CHECK(used == 0 && fr == fr0 && big == fr0);
    return 0;
}
