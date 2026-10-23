/* dense switches (jump tables) and sparse ones (comparison chains) */
#include "check.h"

int dense(int x)
{
    switch (x) {
    case 3: return 30;
    case 4: return 40;
    case 5: return 50;
    case 7: return 70;
    case 8: return 80;
    case 10: return 100;
    default: return -1;
    }
}

int negative(int x)
{
    int r = 0;
    switch (x) {
    case -3: r += 1;               /* falls through */
    case -2: r += 10; break;
    case -1: r += 100; break;
    case 0: r += 1000; break;
    case 1: r += 10000; break;
    case 2: r += 100000;
    }
    return r;                      /* no default: values outside the cases skip the switch */
}

int ranges(int x)
{
    switch (x) {
    case 1 ... 3: return 1;
    case 5: return 5;
    case 6 ... 8: return 2;
    case 10: return 10;
    case 11: return 11;
    default: return 0;
    }
}

int sparse(int x)
{
    switch (x) {
    case 1: return 1;
    case 100: return 2;
    case 1000: return 3;
    case 10000: return 4;
    case 100000: return 5;
    default: return 0;
    }
}

unsigned uns(unsigned x)
{
    switch (x) {
    case 0u: return 7u;
    case 1u: return 8u;
    case 2u: return 9u;
    case 4u: return 11u;
    case 5u: return 12u;
    default: return 99u;
    }
}

int nested(int a, int b)
{
    switch (a) {
    case 0: return 0;
    case 1: switch (b) { case 0: return 10; case 1: return 11; case 2: return 12; case 3: return 13; case 4: return 14; default: return 19; }
    case 2: return 2;
    case 3: return 3;
    case 4: return 4;
    }
    return -5;
}

int main(void)
{
    int i;
    int want_dense[13] = { -1, -1, -1, 30, 40, 50, -1, 70, 80, -1, 100, -1, -1 };
    for (i = 0; i < 13; i++)
        CHECK(dense(i) == want_dense[i]);
    CHECK(dense(-100) == -1 && dense(1000000) == -1);
    CHECK(negative(-3) == 11 && negative(-2) == 10 && negative(-1) == 100 && negative(0) == 1000);
    CHECK(negative(1) == 10000 && negative(2) == 100000 && negative(3) == 0 && negative(-4) == 0);
    CHECK(ranges(0) == 0 && ranges(1) == 1 && ranges(3) == 1 && ranges(4) == 0 && ranges(5) == 5);
    CHECK(ranges(6) == 2 && ranges(8) == 2 && ranges(9) == 0 && ranges(10) == 10 && ranges(11) == 11 && ranges(12) == 0);
    CHECK(sparse(1) == 1 && sparse(100) == 2 && sparse(100000) == 5 && sparse(5) == 0);
    CHECK(uns(0u) == 7u && uns(2u) == 9u && uns(3u) == 99u && uns(5u) == 12u && uns(6u) == 99u && uns(4000000000u) == 99u);
    CHECK(nested(1, 3) == 13 && nested(1, 9) == 19 && nested(4, 0) == 4 && nested(7, 0) == -5 && nested(0, 1) == 0);
    return 0;
}
