#include "check.h"

int g1 = 100, g2 = 7;
unsigned ug = 4000000000u;

int add3(int a, int b, int c) { return a + b + c; }

void main(void)
{
    int a = 17, b = 5, c;
    CHECK(a + b == 22);
    CHECK(a - b == 12);
    CHECK(a * b == 85);
    CHECK(a / b == 3);
    CHECK(a % b == 2);
    CHECK(-a / b == -3);
    CHECK(-a % b == -2);
    CHECK(a / -b == -3);
    CHECK(a % -b == 2);
    CHECK((a & 12) == 0);
    CHECK((a | 12) == 29);
    CHECK((a ^ 12) == 29);
    CHECK(~a == -18);
    CHECK(-a == -17);
    CHECK(!a == 0);
    CHECK(!0 == 1);
    CHECK((a << 2) == 68);
    CHECK((a >> 2) == 4);
    CHECK((-a >> 2) == -5);
    CHECK((-1 >> 10) == -1);
    c = 3;
    CHECK((a << c) == 136);
    CHECK((a >> c) == 2);
    CHECK((-a >> c) == -3);
    CHECK((-1 >> c) == -1);
    c = 0;
    CHECK((a >> c) == 17);
    CHECK((-a >> c) == -17);
    CHECK((a << c) == 17);

    /* comparisons */
    CHECK(a > b);
    CHECK(a >= b);
    CHECK(b < a);
    CHECK(b <= a);
    CHECK(a != b);
    CHECK(!(a == b));
    CHECK(-1 < 0);
    CHECK(-5 < -3);
    CHECK(!(-3 < -5));

    /* unsigned */
    {
        unsigned u = 0xFFFFFFF0u, v = 16;
        CHECK(u > v);
        CHECK(v < u);
        CHECK(u >= v);
        CHECK(!(u < v));
        CHECK((u >> 4) == 0x0FFFFFFFu);
        CHECK((u >> 28) == 15);
        CHECK(ug > 3000000000u);
        CHECK((u & 0xFF) == 0xF0);
        CHECK(u / 16 == 0x0FFFFFFFu);
        CHECK(u % 16 == 0);
        CHECK(v / 4 == 4);
        CHECK(v % 8 == 0);
    }

    /* compound assignment */
    c = 10;
    c += 5; CHECK(c == 15);
    c -= 3; CHECK(c == 12);
    c *= 2; CHECK(c == 24);
    c /= 5; CHECK(c == 4);
    c %= 3; CHECK(c == 1);
    c <<= 4; CHECK(c == 16);
    c >>= 2; CHECK(c == 4);
    c |= 3; CHECK(c == 7);
    c &= 5; CHECK(c == 5);
    c ^= 1; CHECK(c == 4);
    c = -16;
    c >>= 2; CHECK(c == -4);

    /* inc/dec */
    c = 5;
    CHECK(c++ == 5); CHECK(c == 6);
    CHECK(++c == 7); CHECK(c == 7);
    CHECK(c-- == 7); CHECK(c == 6);
    CHECK(--c == 5); CHECK(c == 5);
    g1++; CHECK(g1 == 101);
    --g2; CHECK(g2 == 6);
    CHECK(g1 * g2 == 606);

    /* precedence and mixing */
    CHECK(1 + 2 * 3 == 7);
    CHECK((1 + 2) * 3 == 9);
    CHECK(10 - 2 - 3 == 5);
    CHECK(100 / 10 / 5 == 2);
    CHECK((a > b) + (b > a) == 1);
    CHECK(add3(1, 2, 3) == 6);
    CHECK(add3(add3(1, 1, 1), add3(2, 2, 2), 3) == 12);
    CHECK(a * b + a / b - a % b == 86);

    /* bigger constants */
    CHECK(2147483647 + 1 < 0);
    CHECK(0x7FFFFFFF == 2147483647);
    CHECK(-2147483647 - 1 < 0);
    CHECK(1000000 * 1000 == 1000000000);
    CHECK((0x80000000 >> 31) == -1 || (0x80000000u >> 31) == 1);
}
