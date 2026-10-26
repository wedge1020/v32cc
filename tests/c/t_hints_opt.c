/* Hints for v32opt (docs/HINTS.md): #pragma unroll / nounroll / v32cc loop hot|cold, __attribute__((always_inline, hot, cold)),
 * the `inline` keyword.  They change nothing in the program: every function here is checked against a reference
 * written with a volatile counter, a loop v32opt leaves alone.  tests/optexec.py runs it through the optimizer at every
 * level (it needs the stock assembler and vrun, like `make test`). */
#include "check.h"

int g[128];
volatile int vi;

static int ref_xor(int n)  { int s = 0; for (vi = 0; vi < n; vi++) s ^= g[vi]; return s; }
static int ref_alt(int n)  { int s = 0; for (vi = 0; vi < n; vi++) { if (vi & 1) s -= g[vi]; else s += g[vi]; } return s; }
static int ref_down(int n) { int s = 0; for (vi = n; vi > 0; vi--) s += g[vi - 1] * 3; return s; }
static int ref_step3(int n) { int s = 0; for (vi = 0; vi < n; vi += 3) s += g[vi]; return s; }
static int ref_sum(int n)  { int s = 0; for (vi = 0; vi < n; vi++) s += g[vi]; return s; }

int plain4(void)  { int s = 0; for (int i = 0; i < 4; i++) s ^= g[i]; return s; }
int plain20(void) { int s = 0; for (int i = 0; i < 20; i++) s ^= g[i]; return s; }
int plain_n(int n) { int s = 0; for (int i = 0; i < n; i++) s ^= g[i]; return s; }

int nounroll4(void) { int s = 0;
#pragma nounroll
    for (int i = 0; i < 4; i++) s ^= g[i];
    return s; }
int unroll40(void) { int s = 0;
#pragma unroll 40
    for (int i = 0; i < 40; i++) s ^= g[i];
    return s; }
int unroll_full30(void) { int s = 0;
#pragma unroll
    for (int i = 0; i < 30; i++) s ^= g[i];
    return s; }
int unroll_part(int n) { int s = 0;
#pragma unroll 6
    for (int i = 0; i < n; i++) s ^= g[i];
    return s; }
int unroll_part3(int n) { int s = 0;
#pragma GCC unroll 3
    for (int i = 0; i < n; i++) s ^= g[i];
    return s; }
int unroll_big(int n) { int s = 0;
#pragma unroll 100
    for (int i = 0; i < n; i++) s ^= g[i];
    return s; }
int nounroll_n(int n) { int s = 0;
#pragma nounroll
    for (int i = 0; i < n; i++) s ^= g[i];
    return s; }
int hot_loop20(void) { int s = 0;
#pragma v32cc loop hot
    for (int i = 0; i < 20; i++) s ^= g[i];
    return s; }
int cold_loop4(void) { int s = 0;
#pragma v32cc loop cold
    for (int i = 0; i < 4; i++) s ^= g[i];
    return s; }
int cold_unroll4(void) { int s = 0;
#pragma v32cc loop cold unroll 4
    for (int i = 0; i < 4; i++) s ^= g[i];
    return s; }
__attribute__((hot)) int hot_fn20(void) { int s = 0; for (int i = 0; i < 20; i++) s ^= g[i]; return s; }
__attribute__((cold)) int cold_fn4(void) { int s = 0; for (int i = 0; i < 4; i++) s ^= g[i]; return s; }
__attribute__((cold)) int cold_fn_n(int n) { int s = 0; for (int i = 0; i < n; i++) s ^= g[i]; return s; }

int alt_unroll(int n) { int s = 0;
#pragma unroll 4
    for (int i = 0; i < n; i++) { if (i & 1) s -= g[i]; else s += g[i]; }
    return s; }
int alt_full12(void) { int s = 0;
#pragma unroll
    for (int i = 0; i < 12; i++) { if (i & 1) s -= g[i]; else s += g[i]; }
    return s; }
int down_unroll(int n) { int s = 0;
#pragma unroll 5
    for (int i = n; i > 0; i--) s += g[i - 1] * 3;
    return s; }
int down_full8(void) { int s = 0;
#pragma unroll
    for (int i = 8; i > 0; i--) s += g[i - 1] * 3;
    return s; }
int step3_unroll(int n) { int s = 0;
#pragma unroll 4
    for (int i = 0; i < n; i += 3) s += g[i];
    return s; }
int break_loop(int n) { int s = 0;
#pragma unroll 4
    for (int i = 0; i < n; i++) { if (g[i] == 1000) break; s += g[i]; }
    return s; }

#define REPEAT(i, n) for (int i = 0; i < (n); i++)
int macro_loop(void) { int s = 0;
#pragma unroll
    REPEAT(k, 10) s += g[k];
    return s; }

/* inlining: the bodies are the same expression, so every call must give it back */
#define BODY(a, b)  ((((a) * 3 + (b)) ^ (a)) + (((b) << 2) - ((a) & 7)) * 5 + (a))
#define SMALL(a, b) (((a) * 3 + (b)) + ((b) << 2) + (a))
static int plain(int a, int b) { return BODY(a, b); }
__attribute__((always_inline)) static int always(int a, int b) { return BODY(a, b); }
static inline int kw(int a, int b) { return SMALL(a, b); }
static int kw_not(int a, int b) { return SMALL(a, b); }
__attribute__((hot)) static int hot(int a, int b) { return SMALL(a, b); }
__attribute__((cold, always_inline)) static int cold_always(int a) { return a + 2; }
__attribute__((cold)) static int cold_tiny(int a) { return a + 2; }
__attribute__((noinline, always_inline)) static int never(int a) { return a + 3; }

int main(void)
{
    int n;
    for (n = 0; n < 128; n++)
        g[n] = (n * 7 + 3) ^ (n << 3);
    g[50] = 1000;                       /* break_loop stops here when it gets that far */

    CHECK(plain4() == ref_xor(4));
    CHECK(plain20() == ref_xor(20));
    CHECK(nounroll4() == ref_xor(4));
    CHECK(unroll40() == ref_xor(40));
    CHECK(unroll_full30() == ref_xor(30));
    CHECK(hot_loop20() == ref_xor(20));
    CHECK(cold_loop4() == ref_xor(4));
    CHECK(cold_unroll4() == ref_xor(4));
    CHECK(hot_fn20() == ref_xor(20));
    CHECK(cold_fn4() == ref_xor(4));
    CHECK(alt_full12() == ref_alt(12));
    CHECK(down_full8() == ref_down(8));
    CHECK(macro_loop() == ref_sum(10));
    for (n = 0; n <= 23; n++) {         /* every remainder of the partial factors, and the empty loop */
        CHECK(plain_n(n) == ref_xor(n));
        CHECK(unroll_part(n) == ref_xor(n));
        CHECK(unroll_part3(n) == ref_xor(n));
        CHECK(unroll_big(n) == ref_xor(n));
        CHECK(nounroll_n(n) == ref_xor(n));
        CHECK(cold_fn_n(n) == ref_xor(n));
        CHECK(alt_unroll(n) == ref_alt(n));
        CHECK(down_unroll(n) == ref_down(n));
        CHECK(step3_unroll(n) == ref_step3(n));
    }
    CHECK(break_loop(40) == ref_sum(40));
    CHECK(break_loop(60) == ref_sum(50));

    for (n = -3; n < 12; n++) {
        CHECK(plain(n, 2) == BODY(n, 2));
        CHECK(always(n, 2) == BODY(n, 2));
        CHECK(kw(n, 2) == SMALL(n, 2));
        CHECK(kw_not(n, 2) == SMALL(n, 2));
        CHECK(hot(n, 2) == SMALL(n, 2));
        CHECK(cold_always(n) == n + 2);
        CHECK(cold_tiny(n) == n + 2);
        CHECK(never(n) == n + 3);
    }
    return 0;
}
