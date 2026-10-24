/* YIELD=4: with --yield-points=4 only every 4th point does the check (the counter is a variable of the compiler's) */
#include "check.h"

extern int __v32_yield_count;
int yields;
int v32_yield_deadline = -1;

void yield(void) { yields++; }

int spin(int n)
{
    int i, s = 0;
    for (i = 0; i < n; i++)
        s += i;
    return s;
}

int main(void)
{
    int before, r, n;

    __v32_yield_count = 0;
    before = yields;
    r = spin(20);                               /* 1 point at entry + 20 back-edges = 21: yields at the 4th, 8th, .. 20th */
    n = yields - before;
    CHECK(r == 190 && n == 5);

    __v32_yield_count = 0;
    before = yields;
    r = spin(2);                                /* 3 points: none reaches 4 */
    n = yields - before;
    CHECK(r == 1 && n == 0);
    r = spin(0);                                /* the counter goes on from 3: the entry point is the 4th */
    CHECK(yields - before == 1);
    return 0;
}
