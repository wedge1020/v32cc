/* HOSTED: <stdlib.h>: allocator, conversions, rand, qsort */
#include "check.h"
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <limits.h>
#include <math.h>

static int cmp_int(const void *a, const void *b)
{
    int x = *(const int *)a, y = *(const int *)b;
    return x < y ? -1 : x > y;
}

struct rec { int key; int payload[2]; };

static int cmp_rec(const void *a, const void *b)
{
    return ((const struct rec *)a)->key - ((const struct rec *)b)->key;
}

static int near(double a, double b, double rel)
{
    double d = a - b;
    if (d < 0) d = -d;
    if (b < 0) b = -b;
    return d <= rel * (b > 1e-30 ? b : 1.0);
}

int main(void)
{
    int *p, *q, *r, i;
    char *end;
    int arr[17] = { 9, 3, 7, 1, 8, 2, 6, 5, 4, 0, 15, 11, 13, 12, 14, 10, 16 };
    struct rec recs[6];
    int key;

    /* allocator */
    p = malloc(10);
    q = malloc(20);
    CHECK(p && q && p != q);
    for (i = 0; i < 10; i++) p[i] = i;
    for (i = 0; i < 20; i++) q[i] = 100 + i;
    CHECK(p[9] == 9 && q[0] == 100 && q[19] == 119);
    free(p);
    r = malloc(5);
    CHECK(r == p);                                          /* the freed block is reused */
    for (i = 0; i < 5; i++) r[i] = i;                       /* (a freed block's first words belong to the allocator) */
    r = realloc(r, 40);
    CHECK(r && r[0] == 0 && r[4] == 4);
    free(q);
    free(r);
    p = calloc(7, 3);
    CHECK(p);
    for (i = 0; i < 21; i++) CHECK(p[i] == 0);
    free(p);
    p = malloc(0);
    CHECK(p != NULL);
    free(p);
    CHECK(realloc(NULL, 4) != NULL);
    {
        void *big = malloc(1000000);                       /* within 2M words */
        CHECK(big != NULL);
        CHECK(malloc(100000000) == NULL && errno == ENOMEM);
        free(big);
    }
    {
        /* everything freed: the whole heap is one block again */
        void *a = malloc(1500000), *b2;
        CHECK(a != NULL);
        b2 = malloc(300000);
        CHECK(b2 != NULL);
        free(a);
        free(b2);
        a = malloc(2000000);
        CHECK(a != NULL);
        free(a);
    }
    {
        int *blocks[40];
        for (i = 0; i < 40; i++) { blocks[i] = malloc(i + 1); CHECK(blocks[i]); blocks[i][i] = i; }
        for (i = 0; i < 40; i += 2) free(blocks[i]);
        for (i = 1; i < 40; i += 2) CHECK(blocks[i][i] == i);
        for (i = 1; i < 40; i += 2) free(blocks[i]);
        r = malloc(1900000);
        CHECK(r != NULL);
        free(r);
    }

    /* v32_heap_info (VC-9) */
    {
        int st, en, used0, free0, big0, used1, free1, big1, used2, free2, big2;
        int *a, *b3, *c3;
        v32_heap_info(&st, &en, &used0, &free0, &big0);
        CHECK(st == 1024 * 1024 && en == 4 * 1024 * 1024 - 256 * 1024 - 1);
        CHECK(free0 > 0 && big0 > 0 && big0 <= free0);
        CHECK(used0 + free0 < en - st + 1);                        /* the headers are in neither */
        a = malloc(1000);
        b3 = malloc(2000);
        c3 = malloc(3000);
        v32_heap_info(NULL, NULL, &used1, &free1, &big1);
        CHECK(used1 == used0 + 6000);
        CHECK(free1 == free0 - 6000 - 3 * 3);                      /* three payloads and three headers moved out of the free block */
        CHECK(big1 <= free1 && big1 > 0);
        free(b3);                                                  /* a hole between two used blocks */
        v32_heap_info(NULL, NULL, &used2, &free2, &big2);
        CHECK(used2 == used1 - 2000 && free2 == free1 + 2000);
        CHECK(big2 == big1);                                       /* the tail block is still the largest */
        free(a);
        free(c3);
        v32_heap_info(NULL, NULL, &used2, &free2, &big2);
        CHECK(used2 == used0);                                     /* all merged back */
        CHECK(free2 == free0 && big2 == big0);
        v32_heap_info(NULL, NULL, NULL, NULL, NULL);               /* every pointer is optional */
    }

    /* arithmetic, conversions */
    CHECK(abs(-5) == 5 && abs(5) == 5 && labs(-7L) == 7);
    CHECK(div(17, 5).quot == 3 && div(17, 5).rem == 2 && div(-17, 5).quot == -3 && div(-17, 5).rem == -2);
    CHECK(atoi("  -123abc") == -123 && atoi("x") == 0 && atol("+77") == 77);
    CHECK(strtol("0x1F", &end, 16) == 31 && *end == 0);
    CHECK(strtol("0x1F", &end, 0) == 31 && strtol("017", &end, 0) == 15 && strtol("17", &end, 8) == 15 && strtol("zz", &end, 36) == 1295);
    CHECK(strtol("12 34", &end, 10) == 12 && *end == ' ');
    CHECK(strtol("abc", &end, 10) == 0 && end[0] == 'a');
    CHECK(strtol("-2147483648", &end, 10) == INT_MIN && errno != ERANGE);
    errno = 0;
    CHECK(strtol("2147483648", &end, 10) == LONG_MAX && errno == ERANGE);
    errno = 0;
    CHECK(strtol("99999999999999", &end, 10) == LONG_MAX && errno == ERANGE);
    CHECK(strtoul("4294967295", &end, 10) == 4294967295u && strtoul("ff", 0, 16) == 255u);
    errno = 0;
    CHECK(strtoul("4294967296", &end, 10) == ULONG_MAX && errno == ERANGE);
    CHECK(strtoul("-1", &end, 10) == 4294967295u);

    CHECK(near(atof("3.14159"), 3.14159, 1e-6));
    CHECK(near(strtod("  -2.5e3xyz", &end), -2500.0, 1e-6) && *end == 'x');
    CHECK(near(atof("1e-3"), 0.001, 1e-5) && near(atof(".5"), 0.5, 1e-7) && near(atof("100"), 100.0, 1e-7));
    CHECK(near(atof("123456789012"), 123456789012.0, 1e-6) && near(atof("0.000123456789"), 0.000123456789, 1e-6));
    CHECK(isinf(atof("inf")) && isnan(atof("nan")) && atof("") == 0.0 && atof("abc") == 0.0);
    CHECK(isinf(atof("1e999")) && atof("1e-999") == 0.0);
    CHECK(near(atof("3.4e38"), 3.4e38, 1e-5));

    /* rand */
    srand(1);
    CHECK(rand() == 16838 && rand() == 5758 && rand() == 10113 && rand() == 17515 && rand() == 31051 && rand() == 5627);
    srand(12345);
    CHECK(rand() == 21468 && rand() == 9988 && rand() == 22117);
    for (i = 0; i < 1000; i++) CHECK(rand() >= 0 && rand() <= RAND_MAX);

    /* qsort, bsearch */
    qsort(arr, 17, 1, cmp_int);
    for (i = 0; i < 17; i++) CHECK(arr[i] == i);
    qsort(arr, 17, 1, cmp_int);                              /* already sorted */
    for (i = 0; i < 17; i++) CHECK(arr[i] == i);
    for (i = 0; i < 6; i++) { recs[i].key = (i * 7) % 6; recs[i].payload[0] = recs[i].key * 10; recs[i].payload[1] = -recs[i].key; }
    qsort(recs, 6, sizeof(struct rec), cmp_rec);
    for (i = 0; i < 6; i++) CHECK(recs[i].key == i && recs[i].payload[0] == i * 10 && recs[i].payload[1] == -i);
    key = 11;
    CHECK(bsearch(&key, arr, 17, 1, cmp_int) == &arr[11]);
    key = 99;
    CHECK(bsearch(&key, arr, 17, 1, cmp_int) == NULL);
    key = 0;
    CHECK(bsearch(&key, arr, 17, 1, cmp_int) == &arr[0]);
    qsort(arr, 0, 1, cmp_int);
    qsort(arr, 1, 1, cmp_int);
    CHECK(getenv("HOME") == NULL);
    return 0;
}
