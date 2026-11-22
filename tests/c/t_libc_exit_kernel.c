/* HOSTED -- VH-5: under a kernel every way out ends with SYS_exit and the status.  exit runs the atexit handlers (in reverse
 * order) first; quick_exit runs the at_quick_exit handlers only; _exit and _Exit run none; abort is status 134.  The fake
 * kernel jumps back instead of ending the program. */
#include <stdlib.h>
#include <unistd.h>
#include <setjmp.h>
#include <sys/syscall.h>
#include "check.h"

void v32_set_syscall(int (*fn)(int n, int a, int b, int c));

static jmp_buf exit_jb;
static int exits, exit_status;
static int order[4], n_order;

static int kernel(int n, int a, int b, int c)
{
    (void)b; (void)c;
    if (n == SYS_exit) {
        exits++;
        exit_status = a;
        longjmp(exit_jb, 1);
    }
    return -1;
}

static void first(void)  { order[n_order++] = 1; }
static void second(void) { order[n_order++] = 2; }
static void quick(void)  { order[n_order++] = 3; }

int main(void)
{
    v32_set_syscall(kernel);

    atexit(first);
    atexit(second);
    if (setjmp(exit_jb) == 0)
        exit(5);
    CHECK(exits == 1 && exit_status == 5);
    CHECK(n_order == 2 && order[0] == 2 && order[1] == 1);

    n_order = 0;
    atexit(first);
    at_quick_exit(quick);
    if (setjmp(exit_jb) == 0)
        quick_exit(6);
    CHECK(exits == 2 && exit_status == 6);
    CHECK(n_order == 1 && order[0] == 3);

    n_order = 0;
    if (setjmp(exit_jb) == 0)
        _exit(7);
    CHECK(exits == 3 && exit_status == 7 && n_order == 0);
    if (setjmp(exit_jb) == 0)
        _Exit(8);
    CHECK(exits == 4 && exit_status == 8 && n_order == 0);
    if (setjmp(exit_jb) == 0)
        abort();
    CHECK(exits == 5 && exit_status == 134 && n_order == 0);

    v32_set_syscall(NULL);
    return 0;                   /* exit(0) runs `first`, still registered, and halts: there is no kernel now */
}
