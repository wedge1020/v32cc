#include "common.h"

static int hidden = 2;
extern int shared_counter;
const int ctable[4] = { 10, 20, 30, 40 };

int bump(int by) { shared_counter += by; return shared_counter; }
int table_sum(void) { return ctable[0] + ctable[1] + ctable[2] + ctable[3]; }
int get_hidden_b(void) { return hidden; }
int twice(int x) { return sq(x) - sq(x) + 2 * x; }
int call_through(int (*f)(int), int v) { return f(v); }
int use_header_b(void) { return tentative_var + hdr_func(); }
