/* __atomic_* and __sync_* builtins */
#include "check.h"
#include <stdatomic.h>

int g = 10;
unsigned ug = 7u;
int arr[3] = { 1, 2, 3 };

int main(void)
{
    int old, expected, v;
    int *p = &g;

    CHECK(__atomic_load_n(p, 5) == 10);
    __atomic_store_n(p, 20, 5);
    CHECK(g == 20);
    CHECK(__atomic_fetch_add(&g, 5, 5) == 20);
    CHECK(g == 25);
    CHECK(__atomic_add_fetch(&g, 5, 5) == 30);
    CHECK(__atomic_fetch_sub(&g, 10, 5) == 30);
    CHECK(__atomic_sub_fetch(&g, 1, 5) == 19);
    CHECK(__atomic_fetch_and(&g, 3, 5) == 19);
    CHECK(g == 3);
    CHECK(__atomic_fetch_or(&g, 12, 5) == 3);
    CHECK(g == 15);
    CHECK(__atomic_xor_fetch(&g, 5, 5) == 10);
    CHECK(__atomic_fetch_nand(&g, 6, 5) == 10);
    CHECK(g == ~(10 & 6));
    CHECK(__atomic_exchange_n(&g, 99, 5) == ~(10 & 6));
    CHECK(g == 99);

    expected = 99;
    CHECK(__atomic_compare_exchange_n(&g, &expected, 5, 0, 5, 5) == 1);
    CHECK(g == 5);
    expected = 1;
    CHECK(__atomic_compare_exchange_n(&g, &expected, 7, 0, 5, 5) == 0);
    CHECK(expected == 5 && g == 5);

    CHECK(__sync_fetch_and_add(&g, 3) == 5);
    CHECK(__sync_add_and_fetch(&g, 3) == 11);
    CHECK(__sync_val_compare_and_swap(&g, 11, 40) == 11);
    CHECK(g == 40);
    CHECK(__sync_val_compare_and_swap(&g, 11, 50) == 40);
    CHECK(g == 40);
    CHECK(__sync_bool_compare_and_swap(&g, 40, 1) == 1);
    CHECK(__sync_bool_compare_and_swap(&g, 40, 2) == 0);
    CHECK(g == 1);
    CHECK(__sync_lock_test_and_set(&g, 8) == 1);
    __sync_lock_release(&g);
    CHECK(g == 0);
    CHECK(__atomic_test_and_set(&g, 5) == 0);
    CHECK(__atomic_test_and_set(&g, 5) == 1);
    __atomic_clear(&g, 5);
    CHECK(g == 0);
    __atomic_thread_fence(5);
    __sync_synchronize();

    /* pointer operand with side effects is evaluated once; arrays decay */
    v = __atomic_fetch_add(&arr[1], 10, 5);
    CHECK(v == 2 && arr[1] == 12);
    CHECK(__atomic_fetch_add(arr, 1, 5) == 1 && arr[0] == 2);
    CHECK(__atomic_fetch_add(&ug, 1u, 5) == 7u && ug == 8u);
    old = 0;
    __atomic_load(&g, &old, 5);
    CHECK(old == 0);
    v = 33;
    __atomic_store(&g, &v, 5);
    CHECK(g == 33);
    {
        atomic_int ai = 3;
        CHECK(atomic_fetch_add(&ai, 4) == 3);
        CHECK(atomic_load(&ai) == 7);
        atomic_store(&ai, 1);
        CHECK(atomic_exchange(&ai, 2) == 1 && ai == 2);
    }
    return 0;
}
