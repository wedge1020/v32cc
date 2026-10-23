#include "check.h"
#include <stdarg.h>

enum Color { RED, GREEN = 5, BLUE };
typedef enum { A1 = 1, A2 = 2, A4 = 4 } Flags;
typedef struct { int a; int b; } Pair;
typedef int (*binop)(int, int);

int add(int a, int b) { return a + b; }
int mul(int a, int b) { return a * b; }
int apply(binop f, int a, int b) { return f(a, b); }

int vsum(int n, ...)
{
    va_list ap;
    int s = 0;
    va_start(ap, n);
    while (n--)
        s += va_arg(ap, int);
    va_end(ap);
    return s;
}

float vfsum(int n, ...)
{
    va_list ap;
    float s = 0;
    va_start(ap, n);
    while (n--)
        s += va_arg(ap, float);
    va_end(ap);
    return s;
}

int counter(void)
{
    static int n = 100;
    return n++;
}

int fptab_call(int i, int a, int b)
{
    static binop tab[2] = { add, mul };
    return tab[i](a, b);
}

binop pick(int which) { return which ? mul : add; }

struct { int x; int y; } anon_s = { 7, 8 };
int arr_init[5] = { [1] = 10, [3] = 30 };
Pair pair_init = { .b = 2, .a = 1 };
int *ptr_table[2] = { &arr_init[1], &arr_init[3] };
binop fn_init = mul;
char *str_table[3] = { "one", "two", "three" };

void main(void)
{
    Flags f = A1 | A4;
    enum Color c = BLUE;
    Pair p = { 3, 4 };
    int i;
    int *ip;

    CHECK(RED == 0 && GREEN == 5 && BLUE == 6);
    CHECK(c == 6);
    CHECK((f & A4) && !(f & A2));
    CHECK(sizeof(enum Color) == 1);

    CHECK(apply(add, 3, 4) == 7);
    CHECK(apply(mul, 3, 4) == 12);
    CHECK(pick(0)(5, 6) == 11);
    CHECK(pick(1)(5, 6) == 30);
    CHECK(fptab_call(0, 2, 3) == 5);
    CHECK(fptab_call(1, 2, 3) == 6);
    CHECK(fn_init(6, 7) == 42);

    CHECK(vsum(0) == 0);
    CHECK(vsum(3, 1, 2, 3) == 6);
    CHECK(vsum(5, 10, 20, 30, 40, 50) == 150);
    CHECK(vfsum(3, 1.5f, 2.5f, 3.0f) == 7.0f);

    CHECK(counter() == 100);
    CHECK(counter() == 101);
    CHECK(counter() == 102);

    CHECK(anon_s.x == 7 && anon_s.y == 8);
    CHECK(arr_init[0] == 0 && arr_init[1] == 10 && arr_init[2] == 0 && arr_init[3] == 30);
    CHECK(pair_init.a == 1 && pair_init.b == 2);
    CHECK(*ptr_table[0] == 10 && *ptr_table[1] == 30);
    CHECK(str_table[1][1] == 'w');
    CHECK(str_table[2][4] == 'e');

    /* compound literals and statement expressions */
    ip = (int[]){ 5, 6, 7 };
    CHECK(ip[0] == 5 && ip[2] == 7);
    CHECK(((Pair){ 8, 9 }).b == 9);
    CHECK(({ int t = 4; t * t; }) == 16);

    /* local aggregate initialisers */
    {
        int a[4] = { 1, 2 };
        int b[2][2] = { { 1, 2 }, { 3, 4 } };
        char s[8] = "hey";
        Pair q[2] = { { 1, 2 }, { 3, 4 } };
        struct { Pair in; int z; } nest = { { 5, 6 }, 7 };
        int c0[3] = { [2] = 9 };
        CHECK(a[0] == 1 && a[1] == 2 && a[2] == 0 && a[3] == 0);
        CHECK(b[1][0] == 3 && b[0][1] == 2);
        CHECK(s[0] == 'h' && s[2] == 'y' && s[3] == 0 && s[7] == 0);
        CHECK(q[1].a == 3 && q[0].b == 2);
        CHECK(nest.in.b == 6 && nest.z == 7);
        CHECK(c0[0] == 0 && c0[2] == 9);
    }

    /* comma, ternary chains, nested calls with side effects */
    i = 0;
    i = (i++, i++, i + 10);
    CHECK(i == 12);
    CHECK((i > 100 ? 1 : i > 10 ? 2 : 3) == 2);

    /* bool */
    {
        bool b = 5;
        bool b2 = 0;
        CHECK(b == 1);
        CHECK(!b2);
        b2 = b && 1;
        CHECK(b2);
        b = i > 3;
        CHECK(b == 1);
    }

    /* long expression chains use many registers */
    {
        int a = 1, b2 = 2, c2 = 3, d = 4, e = 5, g = 6, h = 7;
        CHECK((a + (b2 + (c2 + (d + (e + (g + h)))))) == 28);
        CHECK(((((((a * b2) * c2) * d) * e) * g) * h) == 5040);
        CHECK(a + b2 * (c2 + d * (e + g * (h + 1))) == 1 + 2 * (3 + 4 * (5 + 6 * 8)));
        CHECK(add(a, add(b2, add(c2, add(d, add(e, add(g, h)))))) == 28);
        CHECK(add(mul(a, b2), add(mul(c2, d), mul(e, g))) == 2 + 12 + 30);
    }

    CHECK(p.a + p.b == 7);
    CHECK(__LINE__ > 0);
    CHECK(sizeof(Pair) == 2);
    CHECK(sizeof(int) == 1 && sizeof(char) == 1 && sizeof(void *) == 1);
}
