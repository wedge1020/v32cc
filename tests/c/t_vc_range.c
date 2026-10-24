/* VC-11: GNU range designators [lo ... hi] = value, in arrays, nested in structs, and for an array of unknown size */
#include "check.h"

int g1[6] = { [1 ... 3] = 7, [5] = 9 };
int g2[] = { 1, [2 ... 4] = 5 };
struct S { int a; int b[4]; } gs = { .a = 1, .b = { [0 ... 1] = 3, [3] = 4 } };
struct P { int x, y; } gp[3] = { [0 ... 2] = { 1, 2 } };

int main(void)
{
    int l1[5] = { [0 ... 2] = 4, [4] = 8 };
    struct P lp[2] = { [0 ... 1] = { 5, 6 } };
    int i, s;

    CHECK(g1[0] == 0 && g1[1] == 7 && g1[2] == 7 && g1[3] == 7 && g1[4] == 0 && g1[5] == 9);
    CHECK(sizeof(g2) == 5 && g2[0] == 1 && g2[1] == 0 && g2[2] == 5 && g2[4] == 5);
    CHECK(gs.a == 1 && gs.b[0] == 3 && gs.b[1] == 3 && gs.b[2] == 0 && gs.b[3] == 4);
    for (i = 0, s = 0; i < 3; i++)
        s += gp[i].x * 10 + gp[i].y;
    CHECK(s == 36);
    CHECK(l1[0] == 4 && l1[1] == 4 && l1[2] == 4 && l1[3] == 0 && l1[4] == 8);
    CHECK(lp[0].x == 5 && lp[1].y == 6);
    return 0;
}
