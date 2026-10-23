#include "check.h"

int arr[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
int grid[3][4];
const int table[5] = { 10, 20, 30, 40, 50 };
int *gp = &arr[2];
char msg[] = "hello";
char *cmsg = "world";

int sum(int *p, int n)
{
    int s = 0;
    while (n--)
        s += *p++;
    return s;
}

void fill(int *p, int n, int v)
{
    int i;
    for (i = 0; i < n; i++)
        p[i] = v + i;
}

void swap(int *a, int *b)
{
    int t = *a;
    *a = *b;
    *b = t;
}

int len(const char *s)
{
    int n = 0;
    while (*s++)
        n++;
    return n;
}

void main(void)
{
    int *p = arr, *q;
    int x = 5, y = 9;
    int i, j;

    CHECK(*p == 1);
    CHECK(p[3] == 4);
    CHECK(*(p + 4) == 5);
    CHECK(*gp == 3);
    CHECK(gp[1] == 4);
    q = &arr[6];
    CHECK(q - p == 6);
    CHECK(q > p);
    CHECK(p < q);
    CHECK(p != q);
    CHECK(p + 6 == q);
    CHECK(q - 1 == &arr[5]);
    p++;
    CHECK(*p == 2);
    p += 2;
    CHECK(*p == 4);
    p--;
    CHECK(*p == 3);
    CHECK(*--p == 2);
    CHECK(*p++ == 2);
    CHECK(*p == 3);

    CHECK(sum(arr, 8) == 36);
    CHECK(sum(&arr[4], 4) == 26);
    fill(grid[1], 4, 100);
    CHECK(grid[1][0] == 100);
    CHECK(grid[1][3] == 103);
    CHECK(grid[0][0] == 0);
    for (i = 0; i < 3; i++)
        for (j = 0; j < 4; j++)
            grid[i][j] = i * 10 + j;
    CHECK(grid[2][3] == 23);
    CHECK(grid[1][2] == 12);
    CHECK(*(*(grid + 2) + 1) == 21);
    CHECK(sizeof(grid) == 12);
    CHECK(sizeof(grid[0]) == 4);
    CHECK(sizeof(arr) / sizeof(arr[0]) == 8);

    swap(&x, &y);
    CHECK(x == 9 && y == 5);
    {
        int **pp = &q;
        **pp = 77;
        CHECK(arr[6] == 77);
    }

    CHECK(table[2] == 30);
    CHECK(table[4] + table[0] == 60);
    i = 3;
    CHECK(table[i] == 40);

    CHECK(len(msg) == 5);
    CHECK(len(cmsg) == 5);
    CHECK(msg[1] == 'e');
    CHECK(cmsg[0] == 'w');
    CHECK(*(cmsg + 4) == 'd');
    CHECK(sizeof(msg) == 6);
    CHECK(len("abc") == 3);
    CHECK("abc"[1] == 'b');

    /* pointer truth */
    p = arr;
    CHECK(p ? 1 : 0);
    {
        int *zp = NULL;                 /* whatever NULL is (--null), a null pointer is false */
        int *np = (int *)0;             /* the constant 0 as a pointer is NULL too */
        int z0 = 0;
        int *op = &z0;
        CHECK(!zp);
        CHECK(!np);
        CHECK(zp == np && zp == 0 && 0 == zp);
        CHECK(op && op != 0 && !!op);
        CHECK((zp ? 1 : 2) == 2);
        CHECK(!(zp && op) && (zp || op));
    }
}
