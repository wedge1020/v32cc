/* HOSTED: quick_exit runs the at_quick_exit handlers (last registered first) and halts without running the atexit handlers */
#include "check.h"
#include <stdlib.h>

static int order[4], norder;

static void quick_a(void) { order[norder++] = 1; }
static void quick_b(void) { order[norder++] = 2; }

static void quick_last(void)
{
    CHECK(norder == 2 && order[0] == 2 && order[1] == 1);   /* b ran before a */
    CHECK(__fails == 0);
}

static void at_exit(void)
{
    CHECK(0);                                               /* quick_exit must not run this */
}

int main(void)
{
    CHECK(at_quick_exit(quick_last) == 0);                  /* registered first, runs last */
    CHECK(at_quick_exit(quick_a) == 0);
    CHECK(at_quick_exit(quick_b) == 0);
    CHECK(atexit(at_exit) == 0);
    CHECK(norder == 0);
    quick_exit(3);
    CHECK(0);                                               /* not reached */
    return 0;
}
