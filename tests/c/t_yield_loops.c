/* YIELD=loops WHOLE-ONLY: --yield-points=loops keeps the entry check only in functions that can be in a call cycle or that call
 * through a pointer; loops and backward gotos are checked as always. */
#include "check.h"

int yields;
int v32_yield_deadline = -1;

void yield(void) { yields++; }

int spin(int n)                         /* a leaf with a loop: n back-edges, no entry check */
{
    int i, s = 0;
    for (i = 0; i < n; i++)
        s += i;
    return s;
}

int h1(int x) { return x + 1; }
int h2(int x) { return h1(x) * 2; }
int chain(int x) { return h2(x) + h1(x); }      /* acyclic: no check at all */

int fact(int n) { return n <= 1 ? 1 : n * fact(n - 1); }       /* self-recursive: entry checks */

int pong(int n);
int ping(int n) { return n == 0 ? 0 : pong(n - 1) + 1; }       /* mutual recursion */
int pong(int n) { return n == 0 ? 0 : ping(n - 1) + 1; }

int apply(int (*f)(int), int x) { return f(x); }               /* an indirect call: entry check */

int back(int n)                         /* a backward goto: one check per jump taken */
{
    int c = 0;
again:
    c++;
    if (c < n)
        goto again;
    return c;
}

int main(void)
{
    int before, r;

    before = yields;
    r = spin(5);
    CHECK(r == 10 && yields - before == 5);

    before = yields;
    r = chain(3);
    CHECK(r == 12 && yields - before == 0);

    before = yields;
    r = fact(4);                        /* fact(4) .. fact(1): 4 calls */
    CHECK(r == 24 && yields - before == 4);

    before = yields;
    r = ping(4);                        /* ping pong ping pong ping: 5 calls */
    CHECK(r == 4 && yields - before == 5);

    before = yields;
    r = apply(h1, 6);                   /* apply has the check, h1 (a leaf) none */
    CHECK(r == 7 && yields - before == 1);

    before = yields;
    r = back(4);                        /* the label is checked each time it is reached: 4 */
    CHECK(r == 4 && yields - before == 4);
    return 0;
}
