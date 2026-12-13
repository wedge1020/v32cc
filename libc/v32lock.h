/* v32lock.h -- the C library's own locks, for programs with more than one thread (libc/pthread.c, VI-9 .. VI-12 of v32nix).
 *
 * Nothing here costs a single-threaded program anything but the test of __threaded: it is 0 until the first pthread_create, which
 * sets it before it asks the kernel for the thread, and then stays 1.  Every locked call reads it once, so a call that began
 * single-threaded finishes without the lock.
 *
 * A lock is one word: 0 free, 1 locked, 2 locked with waiters (futex_wait/futex_wake on the word).  A recursive lock is three words:
 * that word, the owner's thread id and the depth.  The three steps that must not be interrupted are no_yield functions with no calls
 * and no loops; the machine has one CPU and switches a user thread only at a compiler safe point, so nothing else is needed.  The
 * library itself is compiled without --yield-points: inside it a thread can only lose the CPU in a system call that waits. */
#ifndef _V32CC_LIBC_V32LOCK_H
#define _V32CC_LIBC_V32LOCK_H

extern int __threaded;

int __cmpxchg(int *p, int old, int new_);
int __xchg(int *p, int v);
void __v32_lock(int *m);
void __v32_unlock(int *m);
void __v32_rlock(int *rl);              /* rl[0] the lock, rl[1] the owner's tid, rl[2] the depth */
void __v32_runlock(int *rl);
int __v32_gettid(int what);             /* 0 this thread's id, 1 its thread word (0 for the main thread) */

/* the thread block: malloc'ed by pthread_create; its address is the thread word, and pthread_t */
#define __V32_CANARY 0x5AFE57AC
struct __pthread {
    int tid;
    void *(*start)(void *);
    void *arg;
    int *stack;                         /* the malloc'ed stack, stacksize words, __V32_CANARY at stack[0] */
    int stacksize;
    int detached;                       /* the next three under the thread-list lock */
    int exited;
    struct __pthread *next;             /* the list of exited detached threads whose stack is to be freed */
    int err;                            /* this thread's errno */
    int canary;
};

/* Lock and unlock around a call: `int took = V32_RLOCK(rl); ... V32_RUNLOCK(rl, took);` */
#define V32_RLOCK(rl) (__threaded ? (__v32_rlock(rl), 1) : 0)
#define V32_RUNLOCK(rl, took) do { if (took) __v32_runlock(rl); } while (0)

extern int __v32_heap_lock;             /* malloc, free, realloc, calloc (malloc.c, or libv32tlsf-hosted under --malloc=tlsf) */
extern int __v32_files_lock[3];         /* the table of FILEs (stdio.c) */
extern int __v32_curses_lock[3];        /* the curses state (curses.c) */
void __v32_stdio_after_fork(void);      /* stdio.c: every FILE's lock free again */

#endif
