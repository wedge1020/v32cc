#include "check.h"

float gf = 1.5f;
float gtab[3] = { 0.5f, 1.25f, -2.0f };

float half(float x) { return x / 2.0f; }

void main(void)
{
    float a = 3.0f, b = 0.5f, c;
    int i;
    CHECK(a + b == 3.5f);
    CHECK(a - b == 2.5f);
    CHECK(a * b == 1.5f);
    CHECK(a / b == 6.0f);
    CHECK(a > b);
    CHECK(b < a);
    CHECK(a >= 3.0f);
    CHECK(a <= 3.0f);
    CHECK(a != b);
    CHECK(-a == -3.0f);
    CHECK(-(-a) == 3.0f);
    CHECK(gf == 1.5f);
    CHECK(gtab[1] == 1.25f);
    CHECK(gtab[2] < 0);
    CHECK(half(5.0f) == 2.5f);

    i = a;               /* float -> int */
    CHECK(i == 3);
    i = 7;
    c = i;               /* int -> float */
    CHECK(c == 7.0f);
    CHECK(c / 2 == 3.5f);
    CHECK((int)(c * 1.5f) == 10);
    CHECK((int)-2.7f == -2);
    CHECK(i + 0.5f == 7.5f);

    c = 1.0f;
    c += 2;
    CHECK(c == 3.0f);
    c *= 2.5f;
    CHECK(c == 7.5f);
    c -= 0.5f;
    c /= 7;
    CHECK(c == 1.0f);
    c++;
    CHECK(c == 2.0f);
    CHECK(c-- == 2.0f);
    CHECK(c == 1.0f);

    i = 10;
    i += 2.5f;           /* int op= float: done in float then truncated */
    CHECK(i == 12);
    CHECK(!(a == 0));
    CHECK(!0.0f);
    CHECK(a && b);
    CHECK(!(a && 0.0f));
    CHECK(a || 0.0f);
    if (b) CHECK(1); else CHECK(0);
    CHECK((a > b ? 1 : 2) == 1);
}
