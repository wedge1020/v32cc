#include "check.h"

int sw(int v)
{
    switch (v) {
    case 1: return 10;
    case 2:
    case 3: return 20;
    case 10 ... 19: return 30;
    case -5: return 40;
    default: return -1;
    }
}

int fallthrough(int v)
{
    int r = 0;
    switch (v) {
    case 0: r += 1;
    case 1: r += 10;
    case 2: r += 100; break;
    case 3: r += 1000;
    }
    return r;
}

int fact(int n) { return n <= 1 ? 1 : n * fact(n - 1); }
int fib(int n) { return n < 2 ? n : fib(n - 1) + fib(n - 2); }

int calls;
int side(int v) { calls++; return v; }

void main(void)
{
    int i, j, s;

    CHECK(sw(1) == 10);
    CHECK(sw(2) == 20);
    CHECK(sw(3) == 20);
    CHECK(sw(10) == 30);
    CHECK(sw(15) == 30);
    CHECK(sw(19) == 30);
    CHECK(sw(20) == -1);
    CHECK(sw(-5) == 40);
    CHECK(sw(99) == -1);
    CHECK(fallthrough(0) == 111);
    CHECK(fallthrough(1) == 110);
    CHECK(fallthrough(2) == 100);
    CHECK(fallthrough(3) == 1000);
    CHECK(fallthrough(4) == 0);

    s = 0;
    for (i = 0; i < 10; i++)
        s += i;
    CHECK(s == 45);
    s = 0;
    for (i = 0; i < 10; i++) {
        if (i == 3) continue;
        if (i == 7) break;
        s += i;
    }
    CHECK(s == 0 + 1 + 2 + 4 + 5 + 6);
    s = 0;
    i = 0;
    while (i < 5) { s += i; i++; }
    CHECK(s == 10);
    i = 0;
    do { i += 3; } while (i < 10);
    CHECK(i == 12);
    i = 100;
    do { i++; } while (0);
    CHECK(i == 101);

    s = 0;
    for (i = 0; i < 5; i++)
        for (j = 0; j < 5; j++) {
            if (j > i) break;
            s++;
        }
    CHECK(s == 15);
    s = 0;
    for (;;) { if (++s >= 4) break; }
    CHECK(s == 4);

    i = 0;
top:
    i++;
    if (i < 5) goto top;
    CHECK(i == 5);

    CHECK(fact(6) == 720);
    CHECK(fib(15) == 610);

    /* short-circuit and conditional evaluation */
    calls = 0;
    if (side(0) && side(1)) CHECK(0);
    CHECK(calls == 1);
    calls = 0;
    if (side(1) || side(1)) CHECK(calls == 1);
    calls = 0;
    CHECK((side(0) || side(2)) == 1);
    CHECK(calls == 2);
    calls = 0;
    CHECK((side(3) && side(4)) == 1);
    CHECK((side(0) && side(4)) == 0);
    CHECK(calls == 3);
    calls = 0;
    i = side(1) ? side(10) : side(20);
    CHECK(i == 10 && calls == 2);
    CHECK((1 ? 5 : 6) == 5);
    CHECK((0 ? 5 : 6) == 6);
    CHECK(!(1 && 0) && (1 || 0));
    i = 0;
    CHECK((i = 5, i + 1) == 6);

    {
        int a = 3, b = 4, c = 5;
        if (a < b && b < c) CHECK(1); else CHECK(0);
        if (a > b || c > b) CHECK(1); else CHECK(0);
        if (!(a > b) && !(b > c)) CHECK(1); else CHECK(0);
        if (a == 3 && (b == 9 || c == 5)) CHECK(1); else CHECK(0);
    }
}
