/* C11 syntax: _Generic, typeof (GNU / C23), _Alignas, _Atomic(type), <stdalign.h> <stdnoreturn.h> <iso646.h> <uchar.h>,
 * __builtin_types_compatible_p, __builtin_va_list */
#include "check.h"
#include <stdalign.h>
#include <stdnoreturn.h>
#include <iso646.h>
#include <uchar.h>
#include <stdarg.h>
#include <stddef.h>

/* type-generic macro: the arguments are only looked at for their type */
#define KIND(x) _Generic((x), \
    char: 1, signed char: 2, unsigned char: 3, short: 4, unsigned short: 5, \
    int: 6, unsigned int: 7, long: 8, unsigned long: 9, long long: 10, unsigned long long: 11, \
    float: 12, double: 13, long double: 14, char *: 15, const char *: 16, int *: 17, void *: 18, \
    default: 99)

struct S { int a; };
typedef struct S S;
typedef int myint;
enum E { E0, E1 };

int counter;
int bump(void) { return ++counter; }

noreturn void never(void) { for (;;) ; }

struct M {
    _Alignas(8) int a;
    _Alignas(int) int b;
    _Atomic(int) c;
    _Atomic int d;
    typeof(counter) e;
    _Atomic(int *) p;
};

_Alignas(16) int aligned_global = 5;
static _Atomic(int) atomic_global = 7;
_Atomic unsigned int atomic_u = 9;

int atomic_param(_Atomic(int) v, _Atomic(int) *p) { return v + *p; }

int sum_va(int n, ...)
{
    __builtin_va_list ap;
    int i, s = 0;
    __builtin_va_start(ap, n);
    for (i = 0; i < n; i++)
        s += __builtin_va_arg(ap, int);
    __builtin_va_end(ap);
    return s;
}

int sum_va2(int n, ...)
{
    va_list ap, ap2;
    int s = 0;
    va_start(ap, n);
    va_copy(ap2, ap);
    s = va_arg(ap, int) + va_arg(ap2, int);
    va_end(ap);
    va_end(ap2);
    return s;
}

int main(void)
{
    char c = 'a';
    signed char sc = 1;
    unsigned char uc = 1;
    short sh = 1;
    unsigned short ush = 1;
    int i = 1;
    unsigned u = 1;
    long l = 1;
    unsigned long ul = 1;
    long long ll = 1;
    unsigned long long ull = 1;
    float f = 1;
    double d = 1;
    long double ld = 1;
    char *cp = &c;
    const char *ccp = &c;
    int *ip = &i;
    void *vp = &i;
    const int ci = 3;
    int arr[4];
    int cnt;

    /* every spelling is its own type, although several have the same width */
    CHECK(KIND(c) == 1);
    CHECK(KIND(sc) == 2);
    CHECK(KIND(uc) == 3);
    CHECK(KIND(sh) == 4);
    CHECK(KIND(ush) == 5);
    CHECK(KIND(i) == 6);
    CHECK(KIND(u) == 7);
    CHECK(KIND(l) == 8);
    CHECK(KIND(ul) == 9);
    CHECK(KIND(ll) == 10);
    CHECK(KIND(ull) == 11);
    CHECK(KIND(f) == 12);
    CHECK(KIND(d) == 13);
    CHECK(KIND(ld) == 14);
    CHECK(KIND(cp) == 15);
    CHECK(KIND(ccp) == 16);
    CHECK(KIND(ip) == 17);
    CHECK(KIND(vp) == 18);
    CHECK(KIND(ci) == 6);                   /* qualifiers of the controlling expression are dropped */
    CHECK(KIND(arr) == 17);                 /* an array becomes a pointer */
    CHECK(KIND("text") == 15);
    CHECK(KIND(main) == 99);
    CHECK(KIND(1) == 6);
    CHECK(KIND(1u) == 7);
    CHECK(KIND(1L) == 8);
    CHECK(KIND(1UL) == 9);
    CHECK(KIND(1LL) == 10);
    CHECK(KIND(1.0) == 13);
    CHECK(KIND(1.0f) == 12);
    CHECK(KIND(1.0L) == 14);
    CHECK(KIND('a') == 6);
    CHECK(KIND(i + 1) == 6);
    CHECK(KIND(i + l) == 8);                /* the usual arithmetic conversions keep the spelling */
    CHECK(KIND(f + 1) == 12);
    CHECK(KIND(f + 1.0) == 13);
    CHECK(KIND(u + i) == 7);
    CHECK(KIND((long)i) == 8);
    CHECK(KIND((double)i) == 13);
    CHECK(KIND(sc + sc) == 6);              /* integer promotion */
    CHECK(KIND(i < 2) == 6);
    CHECK(KIND(&i) == 17);
    CHECK(KIND(*ip) == 6);
    CHECK(KIND(ip[0]) == 6);
    CHECK(_Generic(i, myint: 1, default: 0) == 1);          /* a typedef is the type it names */
    CHECK(_Generic((S){ 1 }, struct S: 1, default: 0) == 1);
    CHECK(_Generic(E1, int: 1, default: 0) == 1 || _Generic(E1, enum E: 1, default: 0) == 1);
    CHECK(_Generic((enum E)0, enum E: 1, default: 0) == 1);
    CHECK(_Generic(ip, const int *: 1, int *: 2, default: 3) == 2);
    CHECK(_Generic(ccp, const char *: 1, char *: 2, default: 3) == 1);
    CHECK(_Generic(1, int: 'i') == 'i');
    CHECK(_Generic(i, default: 5, int: 6) == 6);                 /* default may come first */
    CHECK(_Generic(i, void (*)(void): 1, int (*)(int): 2, default: 3) == 3);
    CHECK(_Generic(main, int (*)(void): 1, default: 3) == 1);    /* a function becomes a pointer */

    /* the controlling expression is not evaluated, only the selected one is */
    cnt = 0;
    CHECK(_Generic(cnt++, int: 1, default: 2) == 1);
    CHECK(cnt == 0);
    CHECK(_Generic(i, int: 4, default: bump()) == 4);
    CHECK(counter == 0);
    CHECK(_Generic(i, long: 4, default: bump()) == 1);
    CHECK(counter == 1);
    {
        double dd = _Generic(i, int: 2.5, default: 0);
        CHECK(dd == 2.5);
        CHECK(sizeof(_Generic(i, int: arr, default: 0)) == 4);
    }

    /* typeof */
    {
        typeof(i) a = 3;
        __typeof__(i + l) b = 4;
        __typeof(arr) c2;
        typeof(const int) k = 5;
        typeof(ip) p2 = &a;
        typeof(*ip) *p3 = &a;
        typeof(typeof(i)) nested = 6;
        typeof_unqual(ci) unq = 1;
        __typeof_unqual__(int) unq2 = 2;
        cnt = 0;
        {
            typeof(cnt++) z = 5;                  /* not evaluated */
            CHECK(z == 5);
        }
        CHECK(cnt == 0);
        CHECK(a == 3 && b == 4 && k == 5 && *p2 == 3 && *p3 == 3 && nested == 6);
        CHECK(sizeof(c2) == 4);
        CHECK(sizeof(typeof(arr)) == 4);
        CHECK(sizeof(typeof(int[7])) == 7);
        CHECK(KIND(b) == 8);
        CHECK(KIND(a) == 6);
        unq++;
        unq2++;
        CHECK(unq == 2 && unq2 == 3);
        CHECK((typeof(a))3.75 == 3);
        CHECK((typeof(f))3 == 3.0f);
        CHECK(((typeof(a)){ 9 }) == 9);
        CHECK(__builtin_types_compatible_p(typeof(a), int));
        CHECK(__builtin_types_compatible_p(typeof(unq), int));
        CHECK(!__builtin_types_compatible_p(typeof(l), int));
    }
    {
        int typeof_ = 4;                        /* only a word before '(' */
        CHECK(typeof_ == 4);
    }

    /* __builtin_types_compatible_p */
    CHECK(__builtin_types_compatible_p(int, int));
    CHECK(__builtin_types_compatible_p(int, myint));
    CHECK(!__builtin_types_compatible_p(int, unsigned));
    CHECK(!__builtin_types_compatible_p(int, long));
    CHECK(!__builtin_types_compatible_p(float, double));
    CHECK(__builtin_types_compatible_p(const int, int));
    CHECK(!__builtin_types_compatible_p(int *, const int *));
    CHECK(__builtin_types_compatible_p(int[3], int[3]));
    CHECK(!__builtin_types_compatible_p(int[3], int *));
    CHECK(__builtin_types_compatible_p(struct S, S));

    /* _Alignas / alignas / alignof */
    {
        alignas(8) int a8 = 1;
        alignas(int) char ac = 2;
        _Alignas(4 * 4) int a16 = 3;
        struct M m;
        m.a = 1; m.b = 2; m.c = 3; m.d = 4; m.e = 5; m.p = &a8;
        CHECK(a8 == 1 && ac == 2 && a16 == 3);
        CHECK(m.a + m.b + m.c + m.d + m.e + *m.p == 16);
        CHECK(alignof(int) == 1);
        CHECK(_Alignof(struct M) == 1);
        CHECK(__alignas_is_defined == 1);
        CHECK(__alignof_is_defined == 1);
        CHECK(sizeof(struct M) == 6);
    }
    CHECK(aligned_global == 5);

    /* _Atomic */
    {
        _Atomic(int) a = 3;
        _Atomic int b = 4;
        _Atomic(int) *pa = &a;
        int *const _Atomic q = &b;
        a += 2;
        CHECK(a == 5 && b == 4 && *pa == 5 && *q == 4);
        CHECK((int)(_Atomic(int))a == 5);
        CHECK(sizeof(_Atomic(int)) == 1);
        CHECK(sizeof(a) == 1);
        CHECK(KIND(a) == 6);                    /* the type is the plain one */
        CHECK(atomic_param(a, &b) == 9);
    }
    CHECK(atomic_global == 7 && atomic_u == 9);

    /* <uchar.h> */
    {
        char16_t c16 = 0x20AC;
        char32_t c32 = 0x1F600;
        char8_t c8 = 200;
        CHECK(c16 == 0x20AC && c32 == 0x1F600 && c8 == 200);
        CHECK(c16 > 0 && c32 > 0);              /* unsigned */
        CHECK(sizeof(char16_t) == 1 && sizeof(char32_t) == 1 && sizeof(char8_t) == 1);
    }

    /* <iso646.h> */
    {
        int x = 6, y = 3;
        CHECK((x bitand y) == 2);
        CHECK((x bitor y) == 7);
        CHECK((x xor y) == 5);
        CHECK((compl 0) == -1);
        CHECK(x and y);
        CHECK(not 0);
        CHECK(x or 0);
        CHECK(x not_eq y);
        x and_eq 2;
        CHECK(x == 2);
        x or_eq 5;
        CHECK(x == 7);
        x xor_eq 1;
        CHECK(x == 6);
    }

    /* variable arguments */
    CHECK(sum_va(3, 10, 20, 30) == 60);
    CHECK(sum_va2(2, 7, 8) == 14);

    if (i == 12345)
        never();
    return 0;
}
