/* STOCK-MODE: built with --stock-mode (the `compile` drop-in dialect).  The stock compiler lets a global
 * initializer name a const object (it is stored at start-up, before main); C does not (see tests/constinit.py).
 * The array sizes stay constant expressions: sizeof(array) / sizeof(array[0]) in every mode. */
#include "check.h"          /* (tests/c/check.h) */

const int terrainCols = 100;
const int terrainRows = terrainCols / 4;            /* a const object of a const object */
const unsigned mask = 0xFF;
struct L { char *name; int a; int cols; };
struct L b = { "x", 0, terrainCols };
struct L ls[] = { { "p", 1, terrainCols }, { "q", 2, terrainCols + 1 } };
int plain = terrainCols;
int sum = terrainCols + terrainRows * 2;
int[3] arr = { 1, 2, terrainCols };
int[] vals = { 4, 5, 6, 7 };
int n = sizeof(vals) / sizeof(vals[0]);
int three(void) { return 3; }
const int fromcall = three();                       /* a const object may be initialized at start-up too */
const struct L cb = { "c", 7, terrainCols };
int[3] viaN = { sizeof(vals) / sizeof(vals[0]), terrainCols, 0 };

/* elements and members set at start-up, the first of an array too, and structs copied from others */
int g = 5;
int bump(int a) { g += 1; return a * 2 + g; }
struct P { int x; float y; int[2] z; };
struct Q { int k; P in; int e; };
int[3] ga = { g, g + 1, 3 };
int[3] gf = { bump(1), bump(2), bump(3) };
float[2] gx = { g, 1.5 };
int[2][2] gd = { { g, 2 }, { 3, g } };
int[4] gpart = { g };
P p1 = { g, 2.5, { 1, g } };
P p2 = p1;
const P p3 = p1;
P[2] ps = { p1, { 9, 0.5, { ga[2], gf[0] } } };
Q q1 = { gf[1], ps[1], g };
P mk(int a) { P r; r.x = a; r.y = 1.5; r.z[0] = a + 1; r.z[1] = a + 2; return r; }     /* (not in the stock compiler) */
P pm = mk(3);
P[2] pms = { mk(10), mk(20) };
int viamember = mk(4).z[1];

void main(void)
{
    CHECK(g == 8 && ga[0] == 5 && ga[1] == 6 && ga[2] == 3);
    CHECK(gf[0] == 8 && gf[1] == 11 && gf[2] == 14);
    CHECK(gx[0] == 8.0 && gx[1] == 1.5);
    CHECK(gd[0][0] == 8 && gd[0][1] == 2 && gd[1][0] == 3 && gd[1][1] == 8);
    CHECK(gpart[0] == 8 && gpart[1] == 0 && gpart[3] == 0);
    CHECK(p2.x == 8 && p2.y == 2.5 && p2.z[0] == 1 && p2.z[1] == 8 && p3.z[1] == 8);
    CHECK(ps[0].x == 8 && ps[0].z[1] == 8 && ps[1].x == 9 && ps[1].z[0] == 3 && ps[1].z[1] == 8);
    CHECK(q1.k == 11 && q1.in.x == 9 && q1.in.y == 0.5 && q1.in.z[1] == 8 && q1.e == 8);
    CHECK(pm.x == 3 && pm.y == 1.5 && pm.z[1] == 5 && pms[0].z[1] == 12 && pms[1].x == 20 && viamember == 6);
    CHECK(terrainCols == 100 && terrainRows == 25);
    CHECK(b.name[0] == 'x' && b.a == 0 && b.cols == 100);
    CHECK(ls[0].cols == 100 && ls[1].cols == 101 && ls[1].a == 2 && ls[1].name[0] == 'q');
    CHECK(plain == 100);
    CHECK(sum == 150);
    CHECK(arr[0] == 1 && arr[1] == 2 && arr[2] == 100);
    CHECK(n == 4);
    CHECK(viaN[0] == 4 && viaN[1] == 100 && viaN[2] == 0);
    CHECK(mask == 255);
    CHECK(fromcall == 3);
    CHECK(cb.name[0] == 'c' && cb.a == 7 && cb.cols == 100);
}
