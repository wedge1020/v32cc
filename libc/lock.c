/* lock.c -- the library's locks (v32lock.h) and the futex calls under them.  Kept apart from pthread.c so that malloc and stdio
 * bring in only these few functions, not the thread library. */
#include <sys/syscall.h>
#include "v32lock.h"

int __v32_syscall(int n, int a, int b, int c);

int __threaded;

__attribute__((no_yield)) int __cmpxchg(int *p, int old, int new_)
{
    int c = *p;
    if (c == old)
        *p = new_;
    return c;
}

__attribute__((no_yield)) int __xchg(int *p, int v)
{
    int c = *p;
    *p = v;
    return c;
}

int __v32_gettid(int what)
{
    return __v32_syscall(SYS_gettid, what, 0, 0);
}

/* the mutex of VI-12 (Drepper's "futexes are tricky", mutex 2) */
void __v32_lock(int *m)
{
    int c = __cmpxchg(m, 0, 1);
    if (c != 0) {
        if (c != 2)
            c = __xchg(m, 2);
        while (c != 0) {
            __v32_syscall(SYS_futex_wait, (int)m, 2, 0);
            c = __xchg(m, 2);
        }
    }
}

void __v32_unlock(int *m)
{
    if (__xchg(m, 0) == 2)
        __v32_syscall(SYS_futex_wake, (int)m, 1, 0);
}

/* Recursive: only the owner ever writes its own id into rl[1], and clears it before letting go, so finding one's own id there
 * means one holds the lock. */
void __v32_rlock(int *rl)
{
    int me = __v32_gettid(0);
    if (rl[0] && rl[1] == me) {
        rl[2]++;
        return;
    }
    __v32_lock(rl);
    rl[1] = me;
    rl[2] = 1;
}

void __v32_runlock(int *rl)
{
    if (--rl[2] > 0)
        return;
    rl[1] = 0;
    __v32_unlock(rl);
}

/* set by the first pthread_create; fork() calls it in the child (the child has one thread, and locks held by the others are
 * held by nobody now) */
void (*__v32_fork_child_hook)(void);

/* the curses state (one screen): defined here so that the fork hook does not bring curses into every threaded program */
int __v32_curses_lock[3];
