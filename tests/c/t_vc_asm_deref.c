/* VC-11: {*p} in an asm block is the word p points to (copied into a hidden local first) */
#include "check.h"

int data[3] = { 10, 20, 30 };

int first(int *p)
{
    asm {
        "mov R0, {*p}"
    }
}

int sum2(int *p, int *q)
{
    int r;
    asm {
        "mov R1, {*p}"
        "mov R2, {*q}"
        "iadd R1, R2"
        "mov {r}, R1"
    }
    return r;
}

int main(void)
{
    CHECK(first(data) == 10);
    CHECK(first(data + 2) == 30);
    CHECK(sum2(data, data + 1) == 30);
    CHECK(sum2(&data[1], &data[2]) == 50);
    return 0;
}
