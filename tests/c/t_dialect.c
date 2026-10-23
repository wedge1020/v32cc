#include "check.h"

/* the Vircon32 SDK dialect: array dimensions before the name, function
 * pointer types written as a type, tags usable as type names */
struct Vec { int x; int y; };
union Num { int i; float f; };
enum Mode { M0, M1, M2 };

int[4] gtab;
int[2][3] gmat;
int[5] ginit = { 1, 2, 3, 4, 5 };
int(int, int)* gop;
int(int, int)*[2] gops;
Vec gv = { 3, 4 };
Mode gm = M2;
Vec* gvp = &gv;

int add(int a, int b) { return a + b; }
int sub(int a, int b) { return a - b; }

int sum4(int[4] a) { return a[0] + a[1] + a[2] + a[3]; }
int sumv(Vec v) { return v.x + v.y; }

void main(void)
{
    int[3] loc;
    int(int, int)* fp = add;
    int(int, int)*[2] ftab;
    Vec v;
    Vec* vp = &v;
    Num n;
    bool flag = true;
    int i;

    gtab[2] = 5;
    CHECK(gtab[2] == 5 && gtab[0] == 0);
    gmat[1][2] = 9;
    CHECK(gmat[1][2] == 9);
    CHECK(sizeof(gmat) == 6);
    CHECK(ginit[4] == 5);
    for (i = 0; i < 3; i++)
        loc[i] = i * 2;
    CHECK(loc[2] == 4);

    gop = sub;
    CHECK(gop(9, 4) == 5);
    gops[0] = add;
    gops[1] = sub;
    CHECK(gops[0](1, 2) == 3 && gops[1](1, 2) == -1);
    CHECK(fp(5, 5) == 10);
    ftab[0] = sub;
    ftab[1] = add;
    CHECK(ftab[0](10, 1) == 9);

    v.x = 6; v.y = 7;
    CHECK(vp->x == 6);
    CHECK(sumv(v) == 13);
    CHECK(gvp->y == 4);
    CHECK(gm == M2);
    n.f = 1.0f;
    CHECK(n.i == 0x3F800000);
    CHECK(flag);
    gtab[0] = 1; gtab[1] = 2; gtab[3] = 4;
    CHECK(sum4(gtab) == 12);

    asm
    {
        "mov R0, 77"
        "mov {i}, R0"
    }
    CHECK(i == 77);
}
