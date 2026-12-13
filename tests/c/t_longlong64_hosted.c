/* HOSTED LONG-LONG=64: printf/scanf ll and j, strtoll/strtoull, lldiv, llabs, imax*, llround with the two-word long long */
#include "check.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <inttypes.h>
#include <limits.h>
#include <errno.h>
#include <math.h>
#include <stdarg.h>

static int str_is(const char *a, const char *b) { return strcmp(a, b) == 0; }

static long long sum(int n, ...)
{
    /* variadic long long arguments */
    va_list ap;
    long long s = 0;
    va_start(ap, n);
    while (n--)
        s += va_arg(ap, long long);
    va_end(ap);
    return s;
}

int main(void)
{
    char buf[100];
    char *end;
    long long v;
    unsigned long long u;
    int i;

    sprintf(buf, "%lld", 9223372036854775807LL);
    CHECK(str_is(buf, "9223372036854775807"));
    sprintf(buf, "%lld", LLONG_MIN);
    CHECK(str_is(buf, "-9223372036854775808"));
    sprintf(buf, "%llu", 18446744073709551615ULL);
    CHECK(str_is(buf, "18446744073709551615"));
    sprintf(buf, "%llx|%#llX|%llo", 0x123456789abcdefULL, 0xFEDCBA9876543210ULL, 01777777777777777777777ULL);
    CHECK(str_is(buf, "123456789abcdef|0XFEDCBA9876543210|1777777777777777777777"));
    sprintf(buf, "[%20lld][%-6lld][%+lld][%05lld]", -1234567890123LL, 42LL, 7LL, -3LL);
    CHECK(str_is(buf, "[      -1234567890123][42    ][+7][-0003]"));
    sprintf(buf, "%d %lld %d", 1, 5000000000LL, 2);         /* mixed widths keep the va_list in step */
    CHECK(str_is(buf, "1 5000000000 2"));
    sprintf(buf, "%jd %" PRId64 " %" PRIu64 " %" PRIx64, (intmax_t)-5, (int64_t)-6, (uint64_t)7, (uint64_t)255);
    CHECK(str_is(buf, "-5 -6 7 ff"));
    sprintf(buf, "%ld %lu", 123L, 4000000000UL);            /* single l stays one word */
    CHECK(str_is(buf, "123 4000000000"));

    v = strtoll("  -9223372036854775808xyz", &end, 10);
    CHECK(v == LLONG_MIN && str_is(end, "xyz"));
    errno = 0;
    v = strtoll("9223372036854775808", NULL, 10);
    CHECK(v == LLONG_MAX && errno == ERANGE);
    u = strtoull("0xFFFFFFFFFFFFFFFF", NULL, 0);
    CHECK(u == ULLONG_MAX);
    errno = 0;
    u = strtoull("18446744073709551616", NULL, 10);
    CHECK(u == ULLONG_MAX && errno == ERANGE);
    CHECK(atoll("123456789012") == 123456789012LL);
    CHECK(strtoimax("-77", NULL, 10) == -77 && strtoumax("4294967296", NULL, 10) == 4294967296ULL);

    {
        lldiv_t d = lldiv(-100000000007LL, 10LL);
        CHECK(d.quot == -10000000000LL && d.rem == -7);
    }
    {
        imaxdiv_t d = imaxdiv(100000000007LL, 1000LL);
        CHECK(d.quot == 100000000LL && d.rem == 7);
    }
    CHECK(llabs(-5000000000LL) == 5000000000LL);
    CHECK(imaxabs(-3) == 3);
    CHECK(llround(3.5) == 4 && llrint(-2.5) == -2);
    CHECK(llround(1e15) == 999999986991104LL);              /* 1e15 as binary32 */

    i = sscanf("-12345678901 ffffffffff 42", "%lld %llx %d", &v, &u, &i);
    CHECK(v == -12345678901LL && u == 0xffffffffffULL);
    {
        int64_t a;
        uint64_t b;
        CHECK(sscanf("8000000000 9", "%" SCNd64 " %" SCNu64, &a, &b) == 2 && a == 8000000000LL && b == 9);
    }

    CHECK(sum(3, 1LL, 5000000000LL, -2LL) == 4999999999LL);

    return 0;
}
