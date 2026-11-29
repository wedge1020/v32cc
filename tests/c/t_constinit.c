#include "check.h"

/* sizeof(array) / sizeof(array[0]) is an integer constant expression in ISO C: it may initialize a global or a
 * static, size an array, label a case and be an enumerator, in every mode. */
struct P { int x, y; };
int arr[] = { 1, 2, 3 };
int n = sizeof(arr) / sizeof(arr[0]);
static int sn = sizeof arr / sizeof *arr;
struct P pts[] = { { 1, 2 }, { 3, 4 }, { 5, 6 }, { 7, 8 } };
int npts = sizeof(pts) / sizeof(pts[0]);
int npts2 = sizeof(pts) / sizeof(struct P);
int words = sizeof(pts) / sizeof(pts[0].x);
char str[] = "hello";
int slen = sizeof(str) / sizeof(str[0]) - 1;
const int carr[] = { 5, 6, 7, 8, 9 };
int ncarr = sizeof(carr) / sizeof(carr[0]);
int grid[][2] = { { 1, 2 }, { 3, 4 }, { 5, 6 } };
int rows = sizeof(grid) / sizeof(grid[0]);
int cols = sizeof(grid[0]) / sizeof(grid[0][0]);
char *names[] = { "a", "bb", "ccc", "dddd" };
struct T { int n; struct P *p; } t = { sizeof(pts) / sizeof(pts[0]), pts };
struct T ts[] = { { sizeof(pts) / sizeof(pts[0]), pts }, { sizeof(grid) / sizeof(grid[0]), 0 } };
int twice[2] = { sizeof(arr) / sizeof(arr[0]), sizeof(carr) / sizeof(carr[0]) };
int sum_sizes = sizeof(arr) / sizeof(arr[0]) + sizeof(carr) / sizeof(carr[0]);
float fcount = sizeof(arr) / sizeof(arr[0]);
int copy[sizeof(pts) / sizeof(pts[0])];
enum { NPTS = sizeof(pts) / sizeof(pts[0]) };
#define COUNT(a) (sizeof(a) / sizeof((a)[0]))
int macro_n = COUNT(arr);

void main(void)
{
    static int k = sizeof(arr) / sizeof(arr[0]);
    int loc[] = { 1, 2, 3, 4, 5 };
    static int lk = sizeof(loc) / sizeof(loc[0]);
    int hit = 0;

    CHECK(n == 3);
    CHECK(sn == 3);
    CHECK(npts == 4 && npts2 == 4);
    CHECK(words == 8);
    CHECK(slen == 5);
    CHECK(ncarr == 5);
    CHECK(rows == 3 && cols == 2);
    CHECK(sizeof(names) / sizeof(names[0]) == 4);
    CHECK(t.n == 4 && t.p == pts && t.p[3].y == 8);
    CHECK(ts[0].n == 4 && ts[0].p == pts && ts[1].n == 3 && ts[1].p == 0);
    CHECK(twice[0] == 3 && twice[1] == 5);
    CHECK(sum_sizes == 8);
    CHECK(fcount == 3.0);
    CHECK(sizeof(copy) / sizeof(copy[0]) == 4);
    CHECK(NPTS == 4);
    CHECK(macro_n == 3);
    CHECK(k == 3);
    CHECK(lk == 5);
    switch (n) {
    case sizeof(arr) / sizeof(arr[0]): hit = 1; break;
    default: break;
    }
    CHECK(hit == 1);
}
