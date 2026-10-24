/* VC-13: K&R function definitions: a name list, then the declarations of the parameters */
#include "check.h"

int add(a, b) int a; int b; { return a + b; }
int pick(p, i) int *p; int i; { return p[i]; }
int defaulted(x, y) int y; { return x * 10 + y; }              /* x is not declared: int */
int mixed(s, n, c) char *s; int n; char c; { return s[n] + c; }
int arr(v) int v[]; { return v[1]; }
int (*fp)() = add;

int main(void)
{
    int data[3] = { 5, 6, 7 };
    CHECK(add(2, 3) == 5);
    CHECK(pick(data, 2) == 7);
    CHECK(defaulted(4, 2) == 42);
    CHECK(mixed("abc", 1, 2) == 100);
    CHECK(arr(data) == 6);
    CHECK((*fp)(20, 22) == 42);
    return 0;
}
