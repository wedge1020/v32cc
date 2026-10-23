/* function attributes and richer inline asm */
#include "check.h"

int g = 5;
int h = 9;

__attribute__((naked)) int forty_two(void)
{
    asm
    {
        "mov R0, 42"
        "ret"
    }
}

__attribute__((naked)) int *addr_of_g(void)
{
    asm
    {
        "mov R0, {&g}"
        "ret"
    }
}

__attribute__((noinline, no_yield)) static int plain(int x)
{
    return x + 1;
}

__attribute__((used)) static int kept(void)
{
    return 7;
}

int sum_asm(void)
{
    int r = 0;
    asm
    {
        "mov R0, {g}"
        "mov R1, {h}"
        "iadd R0, R1"
        "mov {r}, R0"
    }
    return r;
}

int via_addr(void)
{
    int r = 0;
    asm
    {
        "mov R1, {&g}"
        "mov R0, [R1]"
        "mov {r}, R0"
    }
    return r;
}

int local_addr(void)
{
    int x = 41;
    int *p = 0;
    asm
    {
        "mov R1, {&x}"
        "mov {p}, R1"
    }
    *p += 1;                    /* x through its address */
    return x;
}

int param_addr(int a)
{
    int *p = 0;
    asm
    {
        "mov R2, {&a}"
        "mov {p}, R2"
    }
    *p = *p * 2;
    return a;
}

__attribute__((noreturn)) void spin(void)
{
    for (;;) { }
}

int frame_ok(void)
{
    int local = 0;
    int *fp = (int *)__builtin_frame_address(0);
    void *ra = __builtin_return_address(0);
    return fp > &local && ra != 0;
}

int main(void)
{
    CHECK(forty_two() == 42);
    CHECK(addr_of_g() == &g);
    CHECK(plain(1) == 2);
    CHECK(sum_asm() == 14);
    CHECK(via_addr() == 5);
    CHECK(frame_ok());
    CHECK(local_addr() == 42);
    CHECK(param_addr(21) == 42);
    return 0;
}
