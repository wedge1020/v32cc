#include "common.h"

const int table[4] = { 10, 20, 30, 40 };
int counter = 5;
int *counter_ptr = &counter;
static int ids = 100;               /* same name as a static in main.c */
static int twice(int x) { return x * 2; }   /* ditto */
static int add(int a, int b) { return a + b; }
static int sub(int a, int b) { return a - b; }
binop ops[2] = { add, sub };

int next_id(void) { return ids++; }
int helper(void) { return twice(21); }

const char *name_of(int i)
{
    static const char *names[] = { "zero", "one", "two" };
    return names[i];
}
