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

void main(void)
{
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
