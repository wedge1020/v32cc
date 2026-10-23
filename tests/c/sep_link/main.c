#include "common.h"

static int ids = 7;                 /* distinct from a.c's */
static int twice(int x) { return x + x + 1; }

int main(void)
{
    int i;
    CHECK(table[2] == 30);
    CHECK(*counter_ptr == 5);
    counter = 6;
    CHECK(*counter_ptr == 6);
    CHECK(next_id() == 100);
    CHECK(next_id() == 101);
    CHECK(ids == 7);
    CHECK(twice(4) == 9);
    CHECK(helper() == 42);
    CHECK(lib_square(9) == 81);
    CHECK(lib_udiv(4000000000u, 7u) == 571428571u);
    CHECK(lib_sum(table, 4) == 100);
    CHECK(ops[0](5, 3) == 8);
    CHECK(ops[1](5, 3) == 2);
    for (i = 0; i < 3; i++)
        CHECK(name_of(i)[0] == "zot"[i]);
    CHECK(name_of(2)[1] == 'w');
    if (classify(12) == 24)
        CHECK(classify(1) == 13);
    else
        CHECK(0);
    return 0;
}
