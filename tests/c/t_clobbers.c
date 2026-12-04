/* `;@fn F clobbers=` (docs/HINTS.md, src/clobbers.c).  Loops that call functions: v32opt's promote-loops-calls keeps
 * the loop's variables in registers the callee's list leaves out, across the call.  Each callee here changes registers
 * in some other way than plain code (a jump table, the divide helper, inline asm, a struct copy with movs, a call
 * through a pointer, recursion, a callee v32opt itself grows), so a list that missed one shows up as a wrong sum.
 * tests/optexec.py runs it through v32opt at every level; tests/hints.py checks the lists themselves. */
#include "check.h"

#define NI __attribute__((noinline))    /* the calls stay calls at every level */

int g[64];
volatile int vi;
struct pair { int a, b, c, d, e; };
struct pair gp;

/* references: loops v32opt leaves alone (the counter is volatile) */
static int ref_sum(int n) { int s = 0; for (vi = 0; vi < n; vi++) s += g[vi]; return s; }

/* 1. a leaf with a loop of its own: v32opt keeps i and s in registers the input list (R0-R2) leaves out, so a caller
 *    that kept something there would be wrong: v32opt must notice and redo the run strict */
NI int leaf_loop(int n) { int s = 0; for (int i = 0; i < n; i++) s += g[i]; return s; }
int calls_leaf_loop(void) { int t = 0, u = 0; for (int k = 0; k < 10; k++) { t += leaf_loop(k); u += k; } return t + u; }

/* 2. a tiny leaf: its list (R0) lets the caller keep everything else in registers */
NI int twice(int x) { return x + x; }
int calls_twice(void) { int t = 0, u = 1, w = 2; for (int k = 0; k < 20; k++) { t += twice(k); u += k; w ^= u; } return t + u + w; }

/* 3. a chain: the list of a is closed over b and c */
NI int c3(int x) { int y = x * 3; int z = y + 1; int q = z ^ 5; return q - x; }
NI int b3(int x) { return c3(x) + c3(x + 1); }
NI int a3(int x) { return b3(x) - 1; }
int calls_chain(void) { int t = 0, u = 0; for (int k = 0; k < 12; k++) { t += a3(k); u += t & 7; } return t + u; }

/* 4. a switch with a jump table */
NI int sw(int x)
{
    switch (x & 7) {
    case 0: return 10; case 1: return 11; case 2: return x * 2; case 3: return 13;
    case 4: return x - 4; case 5: return 15; case 6: return 16; default: return x;
    }
}
int calls_switch(void) { int t = 0, u = 0; for (int k = 0; k < 30; k++) { t += sw(k); u += k ^ t; } return t + u; }

/* 5. the unsigned divide helper (R0-R3) */
NI unsigned udiv(unsigned a, unsigned b) { return a / b + a % b; }
int calls_udiv(void) { unsigned t = 0; int u = 0; for (int k = 1; k < 20; k++) { t += udiv(1000u + (unsigned)k, (unsigned)k); u += k; } return (int)t + u; }

/* 6. inline asm that writes R2 and R3: the list is R0,R2-R3, so the caller keeps its four variables in R1 and R4 up;
 *    a list that missed R2 or R3 would put one of them where the asm writes (checked: such a list fails here) */
NI int asm_writes(int x)
{
    int r = x;
    asm { "mov R2, 77" "mov R3, 99" }
    return r + 1;
}
int calls_asm(void) { int t = 0, u = 0, w = 0; for (int k = 0; k < 15; k++) { t += asm_writes(k); u += k; w += u; } return t + u + w; }

/* 7. a struct copy (movs: CR, SR, DR) */
NI int copy_struct(int x) { struct pair p = gp; p.a += x; gp = p; return p.b + x; }
int calls_copy(void) { int t = 0, u = 0; gp.b = 2; for (int k = 0; k < 15; k++) { t += copy_struct(k); u += k; } return t + u + gp.a; }

/* 8. a call through a pointer: no list for the callee, nor for its callers */
NI int via_ptr_target(int x) { int y = x + 1; int z = y * 2; return z - x; }
int (*fp)(int) = via_ptr_target;
NI int via_ptr(int x) { return fp(x) + 1; }
int calls_ptr(void) { int t = 0, u = 0; for (int k = 0; k < 15; k++) { t += via_ptr(k); u += k; } return t + u; }

/* 9. recursion: a cycle in the call graph */
NI int rec(int n) { if (n <= 0) return 0; return n + rec(n - 1); }
int calls_rec(void) { int t = 0, u = 0; for (int k = 0; k < 10; k++) { t += rec(k); u += k; } return t + u; }

int main(void)
{
    int k, ref;
    for (k = 0; k < 64; k++)
        g[k] = k * 7 - 30;

    ref = 0;
    for (vi = 0; vi < 10; vi++) ref += ref_sum(vi) + vi;
    CHECK(calls_leaf_loop() == ref);

    {
        int t = 0, u = 1, w = 2;
        for (vi = 0; vi < 20; vi++) { t += vi + vi; u += vi; w ^= u; }
        CHECK(calls_twice() == t + u + w);
    }
    {
        int t = 0, u = 0;
        for (vi = 0; vi < 12; vi++) {
            int x = vi, a = (((x * 3) + 1) ^ 5) - x, b = ((((x + 1) * 3) + 1) ^ 5) - (x + 1);
            t += a + b - 1;
            u += t & 7;
        }
        CHECK(calls_chain() == t + u);
    }
    {
        int t = 0, u = 0;
        for (vi = 0; vi < 30; vi++) {
            int x = vi, r;
            switch (x & 7) {
            case 0: r = 10; break; case 1: r = 11; break; case 2: r = x * 2; break; case 3: r = 13; break;
            case 4: r = x - 4; break; case 5: r = 15; break; case 6: r = 16; break; default: r = x; break;
            }
            t += r;
            u += vi ^ t;
        }
        CHECK(calls_switch() == t + u);
    }
    {
        unsigned t = 0;
        int u = 0;
        for (vi = 1; vi < 20; vi++) { t += (1000u + (unsigned)vi) / (unsigned)vi + (1000u + (unsigned)vi) % (unsigned)vi; u += vi; }
        CHECK(calls_udiv() == (int)t + u);
    }
    {
        int t = 0, u = 0, w = 0;
        for (vi = 0; vi < 15; vi++) { t += vi + 1; u += vi; w += u; }
        CHECK(calls_asm() == t + u + w);
    }
    {
        int t = 0, u = 0, a = 0;
        for (vi = 0; vi < 15; vi++) { a += vi; t += 2 + vi; u += vi; }
        gp.a = 0;
        CHECK(calls_copy() == t + u + a);
    }
    {
        int t = 0, u = 0;
        for (vi = 0; vi < 15; vi++) { t += (vi + 1) * 2 - vi + 1; u += vi; }
        CHECK(calls_ptr() == t + u);
    }
    {
        int t = 0, u = 0;
        for (vi = 0; vi < 10; vi++) { t += vi * (vi + 1) / 2; u += vi; }
        CHECK(calls_rec() == t + u);
    }
    return 0;
}
