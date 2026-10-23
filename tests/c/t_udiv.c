#include "check.h"

unsigned udiv(unsigned a, unsigned b) { return a / b; }
unsigned umod(unsigned a, unsigned b) { return a % b; }

void main(void)
{
    unsigned a, b;
    CHECK(udiv(100, 7) == 14);
    CHECK(umod(100, 7) == 2);
    CHECK(udiv(0xFFFFFFFFu, 2) == 0x7FFFFFFFu);
    CHECK(umod(0xFFFFFFFFu, 2) == 1);
    CHECK(udiv(0xFFFFFFFFu, 10) == 429496729u);
    CHECK(umod(0xFFFFFFFFu, 10) == 5);
    CHECK(udiv(0x80000000u, 3) == 715827882u);
    CHECK(umod(0x80000000u, 3) == 2);
    CHECK(udiv(0xFFFFFFFFu, 0x80000001u) == 1);
    CHECK(umod(0xFFFFFFFFu, 0x80000001u) == 0x7FFFFFFEu);
    CHECK(udiv(0x7FFFFFFFu, 0x80000000u) == 0);
    CHECK(umod(0x7FFFFFFFu, 0x80000000u) == 0x7FFFFFFFu);
    CHECK(udiv(0x80000000u, 0x80000000u) == 1);
    CHECK(umod(0xC0000000u, 0x80000000u) == 0x40000000u);
    CHECK(udiv(0xFFFFFFFFu, 0xFFFFFFFFu) == 1);
    CHECK(udiv(5, 0xFFFFFFFFu) == 0);
    CHECK(umod(5, 0xFFFFFFFFu) == 5);
    CHECK(udiv(0xFFFFFFF0u, 3) == 1431655760u);
    a = 4000000000u;
    b = 7;
    CHECK(a / b == 571428571u);
    CHECK(a % b == 3);
    a /= b;
    CHECK(a == 571428571u);
    a = 3000000000u;
    a %= 1000;
    CHECK(a == 0);
    CHECK(7u / 2 == 3);
    {
        int i;
        unsigned x = 0xFFFF0000u;
        unsigned s = 0;
        for (i = 1; i < 20; i++)
            s += (x / (unsigned)i) % 1000u;
        CHECK(s == 10295u);
    }
}
