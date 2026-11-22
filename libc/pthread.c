/* pthread.c -- POSIX threads on v32nix's seven thread calls (92..98, D81 there; v32nix's proposal VI-9 .. VI-12).
 *
 * A thread is a block (struct __pthread, v32lock.h) and a stack, both malloc'ed; the block's address is pthread_t and the thread
 * word the kernel keeps for the thread (gettid(1)).  The main thread has the static __main_thread and the thread word 0.  The kernel
 * starts a thread like a call with one argument: SP is the top of its stack minus two words, [SP] the return address (__thread_ret),
 * [SP+1] the argument (the block), and it jumps to __thread_entry.  There is no guard page: a canary word at the low end of each stack
 * is checked when the stack is freed, and abort() is called if it was overwritten.
 *
 * A joined thread's stack is freed by pthread_join.  A detached thread cannot free the stack it runs on: it puts itself on a list
 * and the next pthread_create or pthread_exit frees it.  That relies on the thread not losing the CPU between leaving the list's
 * lock and its thread_exit call: the library has no safe points, and futex_wake does not wait. */
#include <stdlib.h>
#include <errno.h>
#include <signal.h>
#include <time.h>
#include <pthread.h>
#include <sched.h>
#include <unistd.h>
#include <sys/time.h>
#include <sys/syscall.h>
#include "v32lock.h"

int __v32_have_kernel(void);
int __v32_syscall(int n, int a, int b, int c);
extern void (*__v32_fork_child_hook)(void);

#define SYS(n, a, b, c) __v32_syscall(n, (int)(a), (int)(b), (int)(c))
#define DEFAULT_STACK 4096
#define FUTEX_ALL 0x7fffffff

static struct __pthread __main_thread;
static int list_lock;                   /* the counts and the list below, and the flags detached and exited */
static int live = 1;                    /* threads that have not called pthread_exit (the main one included) */
static struct __pthread *zombies;       /* exited detached threads whose stacks are still to be freed */

static void release(struct __pthread *t)
{
    if (t->stack[0] != __V32_CANARY || t->canary != __V32_CANARY)
        abort();                        /* the thread ran off the bottom of its stack */
    free(t->stack);
    free(t);
}

static void reap(void)
{
    struct __pthread *t, *nx;
    __v32_lock(&list_lock);
    t = zombies;
    zombies = NULL;
    __v32_unlock(&list_lock);
    for (; t; t = nx) {
        nx = t->next;
        release(t);
    }
}

/* in the child of a fork: one thread, and every lock that another thread may have held is free */
static void after_fork(void)
{
    extern int __v32_heap_lock;
    __v32_heap_lock = 0;
    list_lock = 0;
    __v32_stdio_after_fork();
    __v32_curses_lock[0] = __v32_curses_lock[1] = __v32_curses_lock[2] = 0;
    live = 1;
    zombies = NULL;
    __threaded = 0;
}

/* ------------------------------------------------------------ creating and ending */

__attribute__((noreturn)) static void __thread_ret(void)
{
    for (;;)
        SYS(SYS_thread_exit, -1, 0, 0);
}

__attribute__((noreturn)) static void __thread_entry(struct __pthread *t)
{
    pthread_exit(t->start(t->arg));
}

int pthread_create(pthread_t *out, const pthread_attr_t *attr, void *(*fn)(void *), void *arg)
{
    struct __pthread *t;
    int size = attr && attr->__stacksize ? attr->__stacksize : DEFAULT_STACK;
    int blk[4], *sp, r;

    if (!__v32_have_kernel())
        return EAGAIN;
    if (!__threaded) {
        __main_thread.tid = getpid();
        __main_thread.canary = __V32_CANARY;
        __v32_fork_child_hook = after_fork;
        __threaded = 1;                 /* from here on malloc and stdio lock */
    }
    reap();
    t = (struct __pthread *)calloc(1, sizeof *t);
    if (!t)
        return EAGAIN;
    t->stack = (int *)malloc((size_t)size);
    if (!t->stack) {
        free(t);
        return EAGAIN;
    }
    t->stack[0] = __V32_CANARY;
    t->canary = __V32_CANARY;
    t->stacksize = size;
    t->start = fn;
    t->arg = arg;
    t->detached = attr && attr->__detach == PTHREAD_CREATE_DETACHED;
    sp = t->stack + size - 2;
    sp[0] = (int)__thread_ret;
    sp[1] = (int)t;                     /* the kernel stores it too */
    blk[0] = (int)__thread_entry;
    blk[1] = (int)sp;
    blk[2] = (int)t;
    blk[3] = (int)t;
    __v32_lock(&list_lock);
    live++;
    __v32_unlock(&list_lock);
    r = SYS(SYS_thread_create, blk, 0, 0);
    if (r < 0) {
        __v32_lock(&list_lock);
        live--;
        __v32_unlock(&list_lock);
        release(t);
        return r == -1 ? EAGAIN : -r;
    }
    t->tid = r;
    if (t->detached)
        SYS(SYS_thread_detach, r, 0, 0);    /* if it has exited already, the kernel frees it now; its stack is on the list */
    *out = t;
    return 0;
}

void pthread_exit(void *value)
{
    struct __pthread *self = pthread_self();
    int left;
    if (!__threaded)
        exit(0);
    reap();
    __v32_lock(&list_lock);
    left = --live;
    if (self != &__main_thread) {
        self->exited = 1;
        if (self->detached) {
            self->next = zombies;
            zombies = self;
        }
    }
    __v32_unlock(&list_lock);
    if (left == 0)
        exit(0);                        /* the last thread: the process ends as if main had returned 0 (stdio flushed, atexit) */
    for (;;)
        SYS(SYS_thread_exit, (int)value, 0, 0);
}

int pthread_join(pthread_t t, void **result)
{
    int value = 0, r;
    if (t == &__main_thread)
        return EINVAL;
    if (t == pthread_self())
        return EDEADLK;
    if (!__threaded || !t)
        return ESRCH;
    do
        r = SYS(SYS_thread_join, t->tid, &value, 0);
    while (r == -EINTR);
    if (r < 0)
        return r == -1 ? EINVAL : -r;
    if (result)
        *result = (void *)value;
    release(t);
    return 0;
}

int pthread_detach(pthread_t t)
{
    int r, gone;
    if (t == &__main_thread || !__threaded)
        return EINVAL;
    __v32_lock(&list_lock);
    if (t->detached) {
        __v32_unlock(&list_lock);
        return EINVAL;
    }
    t->detached = 1;
    gone = t->exited;
    __v32_unlock(&list_lock);
    r = SYS(SYS_thread_detach, t->tid, 0, 0);
    if (r < 0) {
        t->detached = 0;
        return r == -1 ? EINVAL : -r;
    }
    if (gone)
        release(t);                     /* it ended joinable: nobody else will free its stack */
    return 0;
}

pthread_t pthread_self(void)
{
    int w;
    if (!__threaded)
        return &__main_thread;
    w = __v32_gettid(1);
    return w > 0 ? (pthread_t)w : &__main_thread;
}

int pthread_equal(pthread_t a, pthread_t b) { return a == b; }

/* ------------------------------------------------------------ attributes */

int pthread_attr_init(pthread_attr_t *a) { a->__detach = PTHREAD_CREATE_JOINABLE; a->__stacksize = DEFAULT_STACK; return 0; }
int pthread_attr_destroy(pthread_attr_t *a) { (void)a; return 0; }

int pthread_attr_setdetachstate(pthread_attr_t *a, int state)
{
    if (state != PTHREAD_CREATE_JOINABLE && state != PTHREAD_CREATE_DETACHED)
        return EINVAL;
    a->__detach = state;
    return 0;
}

int pthread_attr_getdetachstate(const pthread_attr_t *a, int *state) { *state = a->__detach; return 0; }

int pthread_attr_setstacksize(pthread_attr_t *a, size_t size)
{
    if (size < PTHREAD_STACK_MIN || size > 0x7fffffff)
        return EINVAL;
    a->__stacksize = (int)size;
    return 0;
}

int pthread_attr_getstacksize(const pthread_attr_t *a, size_t *size) { *size = (size_t)a->__stacksize; return 0; }

/* ------------------------------------------------------------ mutexes */

int pthread_mutex_init(pthread_mutex_t *m, const pthread_mutexattr_t *attr) { (void)attr; m->__state = 0; return 0; }
int pthread_mutex_destroy(pthread_mutex_t *m) { (void)m; return 0; }
int pthread_mutex_lock(pthread_mutex_t *m) { __v32_lock(&m->__state); return 0; }
int pthread_mutex_trylock(pthread_mutex_t *m) { return __cmpxchg(&m->__state, 0, 1) == 0 ? 0 : EBUSY; }
int pthread_mutex_unlock(pthread_mutex_t *m) { __v32_unlock(&m->__state); return 0; }

/* ------------------------------------------------------------ condition variables: a sequence number to sleep on */

__attribute__((no_yield)) static int bump(int *p)
{
    return ++*p;
}

int pthread_cond_init(pthread_cond_t *c, const pthread_condattr_t *attr) { (void)attr; c->__seq = 0; return 0; }
int pthread_cond_destroy(pthread_cond_t *c) { (void)c; return 0; }

int pthread_cond_wait(pthread_cond_t *c, pthread_mutex_t *m)
{
    int seq = c->__seq;
    __v32_unlock(&m->__state);
    SYS(SYS_futex_wait, &c->__seq, seq, 0);
    __v32_lock(&m->__state);
    return 0;                           /* wakeups may be spurious: callers loop on their predicate */
}

int pthread_cond_timedwait(pthread_cond_t *c, pthread_mutex_t *m, const struct timespec *abstime)
{
    struct timeval now;
    int seq = c->__seq, ticks, r;
    long ds, dus;
    gettimeofday(&now, NULL);
    ds = (long)(abstime->tv_sec - now.tv_sec);
    dus = abstime->tv_nsec / 1000 - now.tv_usec;
    if (dus < 0) {
        dus += 1000000;
        ds--;
    }
    if (ds < 0 || (ds == 0 && dus <= 0))
        return ETIMEDOUT;
    if (ds > 30000000)
        ticks = 0x7fffffff;
    else
        ticks = (int)(ds * 60 + (dus * 60 + 999999) / 1000000);
    if (ticks < 1)
        ticks = 1;
    __v32_unlock(&m->__state);
    r = SYS(SYS_futex_wait, &c->__seq, seq, ticks);
    __v32_lock(&m->__state);
    return r == -ETIMEDOUT ? ETIMEDOUT : 0;
}

int pthread_cond_signal(pthread_cond_t *c)
{
    bump(&c->__seq);
    SYS(SYS_futex_wake, &c->__seq, 1, 0);
    return 0;
}

int pthread_cond_broadcast(pthread_cond_t *c)
{
    bump(&c->__seq);
    SYS(SYS_futex_wake, &c->__seq, FUTEX_ALL, 0);
    return 0;
}

/* ------------------------------------------------------------ the rest */

int pthread_once(pthread_once_t *once, void (*fn)(void))
{
    if (*once == 2)
        return 0;
    if (__cmpxchg(once, 0, 1) == 0) {
        fn();
        __xchg(once, 2);
        SYS(SYS_futex_wake, once, FUTEX_ALL, 0);
        return 0;
    }
    while (__cmpxchg(once, 2, 2) == 1)
        SYS(SYS_futex_wait, once, 1, 0);
    return 0;
}

int pthread_sigmask(int how, const sigset_t *set, sigset_t *old)
{
    int saved = errno, r = sigprocmask(how, set, old) < 0 ? errno : 0;
    errno = saved;
    return r;
}

int sched_yield(void)
{
    if (__v32_have_kernel())
        SYS(SYS_yield, 0, 0, 0);
    return 0;
}
