/* VC-5: __attribute__((address(N))) puts a variable at a fixed RAM address: no allocation, volatile access, &var is a
 * constant.  The program's own variables keep their place at the start of RAM. */
#include "check.h"

int cell_a __attribute__((address(0x3FFF00)));
volatile int cell_b __attribute__((address(0x3FFF01)));
int __attribute__((address(0x3FFF10))) block[4];
extern int shared_cell __attribute__((address(0x3FFF20)));      /* a declaration, as a header would say it */

int own[2] = { 11, 22 };
int *ptr = &cell_a;                                             /* its address in a constant initializer */

int main(void)
{
    cell_a = 7;
    cell_b = 9;
    shared_cell = 5;
    block[2] = 33;
    CHECK(cell_a == 7);
    CHECK(cell_b == 9);
    CHECK(shared_cell == 5);
    CHECK(*(volatile int *)0x3FFF00 == 7);
    CHECK(*(volatile int *)0x3FFF01 == 9);
    CHECK(*(volatile int *)0x3FFF12 == 33);
    CHECK(*(volatile int *)0x3FFF20 == 5);
    CHECK(&cell_a == (int *)0x3FFF00);
    CHECK(&block[1] == (int *)0x3FFF11);
    CHECK(*ptr == 7);
    CHECK(own[0] == 11 && own[1] == 22);
    *ptr = 8;
    CHECK(cell_a == 8);
    return 0;
}
