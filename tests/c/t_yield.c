/* YIELD: built with --yield-points: the yield function runs at function entry, at each loop iteration and at the target of
 * a backward goto, but not in no_yield functions, in asm, or for forward gotos.  A loop checks once per completed
 * iteration (its back-edge), plus the check at the function's entry. */
#include "check.h"

int yields;
int v32_yield_deadline = -1;                 /* the cycle counter is always above this: every point yields */

void yield(void)
{
    yields++;
}

__attribute__((no_yield)) int quiet(int n)   /* no entry check, no loop checks */
{
    int s = 0, i;
    for (i = 0; i < n; i++)
        s += i;
    return s;
}

int measure(int (*fn)(int), int arg, int *result)
{
    int before = yields;
    *result = fn(arg);
    return yields - before;
}

int loops(int n)                              /* entry + one per iteration of each loop */
{
    int i = 0, s = 0;
    for (i = 0; i < n; i++)                   /* n */
        s += i;
    while (i > 0) {                           /* n */
        i--;
        s++;
    }
    do {                                      /* 1: s is 15 here, 16 after the body */
        s++;
    } while (s % 2);
    return s;
}

int no_loops(int a)                           /* entry only */
{
    if (a > 1)
        return a - 1;
    return a;
}

int gotos(int n)                              /* entry + the backward target once per time it is reached */
{
    int count = 0;
again:
    count++;
    if (count < n)
        goto again;                           /* backward */
    goto done;                                /* forward: no check */
done:
    return count;
}

int with_asm(int n)                           /* the asm block adds no check of its own */
{
    int r = 0;
    asm
    {
        "mov R0, 5"
        "mov {r}, R0"
    }
    return r + n;
}

int nested(int a)                             /* a statement expression in the middle of an expression: live registers survive */
{
    int i, total = 0;
    for (i = 0; i < 3; i++)
        total += a * ({ int k = 0, j; for (j = 0; j < 2; j++) k += j + 1; k; }) + i;
    return total;
}

int main(void)
{
    int r, n;

    n = measure(loops, 5, &r);
    CHECK(r == 16);
    CHECK(n == 1 + 5 + 5 + 1);
    n = measure(no_loops, 7, &r);
    CHECK(n == 1 && r == 6);
    n = measure(quiet, 100, &r);
    CHECK(n == 0 && r == 4950);
    n = measure(gotos, 4, &r);
    CHECK(r == 4 && n == 1 + 4);
    n = measure(with_asm, 1, &r);
    CHECK(r == 6 && n == 1);
    n = measure(nested, 2, &r);
    CHECK(r == (2 * 3 + 0) + (2 * 3 + 1) + (2 * 3 + 2));
    CHECK(n == 1 + 3 + 3 * 2);
    return 0;
}
