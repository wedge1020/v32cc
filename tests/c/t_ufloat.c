/* unsigned <-> float conversions above 2^31 */
#include "check.h"

float to_f(unsigned u) { return (float)u; }
unsigned to_u(float f) { return (unsigned)f; }

int main(void)
{
    CHECK(to_f(0u) == 0.0f);
    CHECK(to_f(7u) == 7.0f);
    CHECK(to_f(2147483648u) == 2147483648.0f);
    CHECK(to_f(4000000000u) == 4000000000.0f);
    CHECK(to_f(4294967295u) == 4294967296.0f);        /* rounds up, as in C */
    CHECK(to_u(0.0f) == 0u);
    CHECK(to_u(7.9f) == 7u);
    CHECK(to_u(2147483648.0f) == 2147483648u);
    CHECK(to_u(3000000000.0f) == 3000000000u);
    CHECK(to_u(4294967040.0f) == 4294967040u);
    CHECK((int)-3.5f == -3);
    CHECK(to_f(3000000000u) > 2999999000.0f);
    return 0;
}
