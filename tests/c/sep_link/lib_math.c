#include "common.h"

int lib_square(int x) { return x * x; }
unsigned lib_udiv(unsigned a, unsigned b) { return a / b; }
int lib_sum(const int *p, int n)
{
    int s = 0, i;
    for (i = 0; i < n; i++)
        s += lib_square(p[i]) - lib_square(p[i]) + p[i];
    return s;
}
