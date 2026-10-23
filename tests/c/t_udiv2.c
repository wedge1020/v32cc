/* the unsigned divide helper must be linked when ANY function needs it, not only the last one */
#include "check.h"

unsigned udiv(unsigned a, unsigned b) { return a / b; }
unsigned umod(unsigned a, unsigned b) { return a % b; }
int plain(int x) { return x + 1; }          /* does not divide */

int main(void)
{
    CHECK(udiv(4000000000u, 3u) == 1333333333u);
    CHECK(umod(4000000000u, 7u) == 4000000000u % 7u);
    CHECK(plain(1) == 2);
    return 0;
}
