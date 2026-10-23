#include "../check.h"
#include "common.h"

extern int shared_counter;
int bump(int by);
int table_sum(void);
extern const int ctable[4];
int get_hidden_b(void);
int call_through(int (*f)(int), int v);
int twice(int x);
int use_header_b(void);

static int hidden = 1;
int shared_counter = 10;
int init_order_a = 77;

int get_hidden_a(void) { return hidden; }

void main(void)
{
    CHECK(shared_counter == 10);
    CHECK(bump(5) == 15);
    CHECK(shared_counter == 15);
    CHECK(table_sum() == 100);
    CHECK(ctable[2] == 30);
    CHECK(get_hidden_a() == 1);
    CHECK(get_hidden_b() == 2);
    CHECK(sq(7) == 49);
    CHECK(hdr_func() == 5);
    CHECK(call_through(twice, 21) == 42);
    tentative_var = 9;
    CHECK(use_header_b() == 9 + 5);
    CHECK(init_order_a == 77);
}
