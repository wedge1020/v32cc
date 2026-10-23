/* ENHANCED-ONLY: address plus offset in read-only data, and constant-offset access to ROM, need v32as's label+N */
#include "check.h"

const int table[6] = { 10, 20, 30, 40, 50, 60 };
const int *const sel[3] = { &table[1], table + 3, &table[5] };
struct S { int a; int b[3]; };
const struct S cs = { 1, { 2, 3, 4 } };
const int *pb = &cs.b[1];            /* RAM variable initialised with ROM address + offset */
int ram_arr[4] = { 1, 2, 3, 4 };
int *rp = &ram_arr[2];               /* RAM + offset (known address) */
const int *const rom_to_ram_ok = 0;

int main(void)
{
    int i = 2;
    CHECK(*sel[0] == 20);
    CHECK(*sel[1] == 40);
    CHECK(*sel[2] == 60);
    CHECK(cs.b[2] == 4);
    CHECK(*pb == 3);
    CHECK(table[4] == 50);
    CHECK(table[i] == 30);
    CHECK(*rp == 3);
    CHECK(rom_to_ram_ok == 0);
    return 0;
}
