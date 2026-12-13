/* LONG-LONG=64: long long is 64 bits (docs/LONGLONG.md) */
#include "check.h"
#include <limits.h>
#include <stdint.h>

long long g = 0x123456789ABCDEF0LL;
unsigned long long ug = 18446744073709551615ULL;
long long garr[3] = { 1, -2, 1LL << 40 };
struct S { int a; long long b; int c; } gs = { 7, -5000000000LL, 9 };
int64_t g64 = INT64_MIN;

static long long add3(long long a, long long b, int c) { return a + b + c; }
static unsigned long long umax(unsigned long long a, unsigned long long b) { return a > b ? a : b; }
static long long sum_to(int n) { long long s = 0; int i; for (i = 1; i <= n; i++) s += (long long)i * 1000000007LL; return s; }
static struct S mk(long long v) { struct S s; s.a = 1; s.b = v; s.c = 2; return s; }
static long long fact(int n) { return n <= 1 ? 1 : n * fact(n - 1); }

int main(void)
{
    long long a = 3000000000LL, b = -7, c;
    unsigned long long u = 0xFFFFFFFFULL, v;
    int i = 5;
    long long *p = &a;
    long long arr[4];
    float f;

    CHECK(sizeof(long long) == 2);
    CHECK(sizeof(a) * CHAR_BIT == 64);
    CHECK(LLONG_MAX == 9223372036854775807LL);
    CHECK(ULLONG_MAX == 18446744073709551615ULL);
    CHECK(INT64_MAX == LLONG_MAX && UINT64_MAX == ULLONG_MAX);
    /* constants */
    CHECK(2147483648 > 0);                          /* a long long in C99, not unsigned int */
    CHECK(-1 < 2147483648);
    CHECK((1LL << 62) / (1LL << 30) == (1LL << 32));
    /* arithmetic */
    c = a + a;
    CHECK(c == 6000000000LL);
    CHECK(a * 3 == 9000000000LL);
    CHECK(a * b == -21000000000LL);
    CHECK(a - 4000000000LL == -1000000000LL);
    CHECK(a / b == -428571428LL);
    CHECK(a % b == 4LL);
    CHECK(-a / 7 == -428571428LL);
    CHECK(-a % 7 == -4LL);
    CHECK(c / 1000 == 6000000);
    CHECK(0x7FFFFFFFFFFFFFFFLL / 3 == 3074457345618258602LL);
    CHECK(g / 0x10000LL == 0x123456789ABCLL);
    CHECK(g % 1000000007LL == 0x123456789ABCDEF0LL % 1000000007LL);
    CHECK(u * u == 0xFFFFFFFE00000001ULL);
    CHECK(ug / 10 == 1844674407370955161ULL);
    CHECK(ug % 10 == 5);
    CHECK(-b == 7);
    CHECK((~a & 0xFFFFFFFFFFLL) == (~3000000000LL & 0xFFFFFFFFFFLL));
    CHECK((a | 1) == 3000000001LL && (a ^ a) == 0 && (a & 0xFF) == (3000000000LL & 0xFF));
    /* shifts */
    CHECK((a << 4) == 48000000000LL);
    CHECK((a >> 4) == 187500000LL);
    CHECK((b >> 1) == -4);
    CHECK(((long long)-1 >> 40) == -1);
    CHECK((ug >> 63) == 1);
    CHECK((ug >> i) == 0x07FFFFFFFFFFFFFFULL);
    CHECK((1LL << (i + 35)) == 0x10000000000LL);
    /* comparisons */
    CHECK(a > b && b < a && a >= a && a <= a && a != b && !(a == b));
    CHECK(umax(1, ug) == ug);
    CHECK(ug > 0);
    CHECK((long long)ug == -1);
    CHECK(g64 < 0 && g64 == -9223372036854775807LL - 1);
    /* conversions */
    CHECK((int)g == (int)0x9ABCDEF0);
    CHECK((unsigned)(g >> 32) == 0x12345678u);
    c = i;
    CHECK(c == 5);
    c = -i;
    CHECK(c == -5 && (c >> 32) == -1);
    v = 0xFFFFFFFFu;
    CHECK(v == 4294967295ULL);
    c = (unsigned)-1;
    CHECK(c == 4294967295LL);
    f = (float)(1LL << 40);
    CHECK(f == 1099511627776.0f);
    CHECK((long long)f == (1LL << 40));
    f = -3.75f;
    CHECK((long long)f == -3);
    CHECK((float)-1000000000000LL < -999999000000.0f);
    CHECK((unsigned long long)3.5e18f > 3000000000000000000ULL);
    CHECK(!!a && !(a - a));
    if (a) CHECK(1); else CHECK(0);
    CHECK((a ? 1 : 2) == 1);
    CHECK(((a - a) || (b + 7)) == 0);
    /* lvalues */
    *p += 1;
    CHECK(a == 3000000001LL);
    a -= 2;
    CHECK(a == 2999999999LL);
    a++;
    ++a;
    CHECK(a-- == 3000000001LL && a == 3000000000LL);
    a <<= 2;
    CHECK(a == 12000000000LL);
    a >>= 1;
    a /= 3;
    a %= 1000000007LL;
    CHECK(a == 2000000000LL % 1000000007LL);
    i += 4000000000LL;           /* computed in long long, stored as an int */
    CHECK(i == (int)4000000005LL);
    arr[0] = 1; arr[1] = 2; arr[2] = 1LL << 50; arr[3] = arr[2] + arr[1];
    CHECK(arr[3] == 1125899906842626LL);
    arr[2]++;
    CHECK(arr[2] - arr[3] == -1);
    CHECK(garr[1] == -2 && garr[2] == 1099511627776LL);
    CHECK(gs.a == 7 && gs.b == -5000000000LL && gs.c == 9);
    gs.b *= 2;
    CHECK(gs.b == -10000000000LL && gs.c == 9);
    /* calls */
    CHECK(add3(a, 1LL << 33, 3) == 2000000000LL % 1000000007LL + (1LL << 33) + 3);
    CHECK(sum_to(100) == 5050LL * 1000000007LL);
    CHECK(mk(1LL << 45).b == 1LL << 45);
    CHECK(fact(20) == 2432902008176640000LL);
    CHECK(sizeof(int64_t) == 2 && sizeof(intmax_t) == 2);
    return 0;
}
