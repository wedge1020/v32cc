/* HOSTED -- threads (<pthread.h>, VI-9 .. VI-12): the bare console (one thread), then the calls on a fake kernel
 * (v32_set_syscall): the thread block, the thread word and errno per thread, join, timed waits, the library's locks, fork */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <unistd.h>
#include <sys/syscall.h>
#include "check.h"

void v32_set_syscall(int (*fn)(int n, int a, int b, int c));
extern int __threaded;
extern int __errno_global;

static int blk[4], tword, ncalls[100], last_a[100], last_b[100], last_c[100], fork_answer, join_value = 42;

static int kernel(int n, int a, int b, int c)
{
    if (n >= 0 && n < 100) {
        ncalls[n]++;
        last_a[n] = a; last_b[n] = b; last_c[n] = c;
    }
    switch (n) {
    case SYS_getpid: return 5;
    case SYS_thread_create: memcpy(blk, (int *)a, sizeof blk); return 7;
    case SYS_gettid: return b == 0 && a == 1 ? tword : a == 1 ? tword : 5;
    case SYS_thread_join: if (b) *(int *)b = join_value; return a == 7 ? 0 : -ESRCH;
    case SYS_thread_detach: return 0;
    case SYS_futex_wait: return c ? -ETIMEDOUT : -EAGAIN;
    case SYS_futex_wake: return 0;
    case SYS_fork: return fork_answer;
    case SYS_open: return -ENOENT;
    case SYS_time: return 1000;
    case SYS_gettimeofday: ((int *)a)[0] = 1000; ((int *)a)[1] = 0; return 0;
    }
    return -ENOSYS;
}

static int once_runs;
static void once_fn(void) { once_runs++; }
static void *start(void *arg) { return arg; }

int main(void)
{
    pthread_t t, u;
    pthread_attr_t at;
    pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER;
    pthread_cond_t cv = PTHREAD_COND_INITIALIZER;
    pthread_once_t once = PTHREAD_ONCE_INIT;
    struct timespec ts;
    size_t sz;
    int st, *sp;
    void *res;
    char *p;

    /* constants and layout */
    CHECK(SYS_thread_create == 92 && SYS_futex_wake == 98 && SYS_yield == 70 && ETIMEDOUT == 110);
    CHECK(sizeof(pthread_t) == 1 && sizeof(pthread_mutex_t) == 1 && sizeof(pthread_cond_t) == 1 && sizeof(pthread_attr_t) == 2);
    CHECK(PTHREAD_CREATE_JOINABLE == 0 && PTHREAD_CREATE_DETACHED == 1 && PTHREAD_ONCE_INIT == 0);

    /* bare console: one thread */
    CHECK(pthread_create(&t, NULL, start, NULL) == EAGAIN);
    CHECK(__threaded == 0);
    CHECK(pthread_equal(pthread_self(), pthread_self()));
    CHECK(pthread_join(pthread_self(), NULL) == EINVAL);
    CHECK(pthread_mutex_lock(&m) == 0 && m.__state == 1 && pthread_mutex_trylock(&m) == EBUSY);
    CHECK(pthread_mutex_unlock(&m) == 0 && m.__state == 0 && pthread_mutex_trylock(&m) == 0);
    pthread_mutex_unlock(&m);
    CHECK(pthread_once(&once, once_fn) == 0 && pthread_once(&once, once_fn) == 0 && once_runs == 1 && once == 2);
    CHECK(pthread_attr_init(&at) == 0 && pthread_attr_getstacksize(&at, &sz) == 0 && sz == 4096);
    CHECK(pthread_attr_setstacksize(&at, 100) == EINVAL && pthread_attr_setstacksize(&at, 512) == 0);
    CHECK(pthread_attr_setdetachstate(&at, 5) == EINVAL);
    CHECK(pthread_attr_getdetachstate(&at, &st) == 0 && st == PTHREAD_CREATE_JOINABLE);
    CHECK(sched_yield() == 0);
    errno = 0;
    errno = EDOM;
    CHECK(__errno_global == EDOM && &errno == &__errno_global);

    /* a fake kernel: creating a thread */
    v32_set_syscall(kernel);
    CHECK(pthread_create(&t, &at, start, (void *)99) == 0 && __threaded == 1);
    CHECK(ncalls[SYS_thread_create] == 1 && blk[2] == (int)t && blk[3] == (int)t);
    sp = (int *)blk[1];
    CHECK(sp[1] == (int)t && sp[0] != 0 && blk[0] != 0);
    CHECK(pthread_self() != t);                         /* the thread word is 0: the main thread */
    errno = EDOM;                                       /* the heap's start under this kernel may have set it */
    tword = (int)t;
    CHECK(pthread_self() == t);                         /* "in the thread" now */
    CHECK(pthread_join(t, NULL) == EDEADLK);
    errno = ENOENT;                                     /* errno is the thread's own */
    CHECK(errno == ENOENT && __errno_global == EDOM);
    CHECK(fopen("/no/such", "r") == NULL && errno == ENOENT && __errno_global == EDOM);
    tword = 0;
    CHECK(errno == EDOM);

    /* join: the value comes from the kernel, the stack is freed */
    res = NULL;
    CHECK(pthread_join(t, &res) == 0 && res == (void *)42 && last_a[SYS_thread_join] == 7);

    /* a detached thread is detached in the kernel too */
    pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
    CHECK(pthread_create(&u, &at, start, NULL) == 0 && ncalls[SYS_thread_detach] == 1 && last_a[SYS_thread_detach] == 7);
    CHECK(pthread_detach(u) == EINVAL);

    /* condition variables: a time already past, and a futex that times out */
    ts.tv_sec = 0;
    ts.tv_nsec = 0;
    pthread_mutex_lock(&m);
    CHECK(pthread_cond_timedwait(&cv, &m, &ts) == ETIMEDOUT);
    ts.tv_sec = 1002;
    CHECK(pthread_cond_timedwait(&cv, &m, &ts) == ETIMEDOUT && last_c[SYS_futex_wait] == 120);
    CHECK(m.__state == 1);                              /* held again on the way out */
    pthread_mutex_unlock(&m);
    CHECK(pthread_cond_signal(&cv) == 0 && cv.__seq == 1 && last_b[SYS_futex_wake] == 1);
    CHECK(pthread_cond_broadcast(&cv) == 0 && cv.__seq == 2 && last_b[SYS_futex_wake] == 0x7fffffff);

    /* the library's locks: taken and let go (no waiters, so no futex calls) */
    ncalls[SYS_futex_wait] = 0;
    p = (char *)malloc(100);
    CHECK(p != NULL);
    sprintf(p, "%d-%s", 12, "ab");
    CHECK(strcmp(p, "12-ab") == 0);
    free(p);
    CHECK(fprintf(stderr, "%s", "") == 0 && stderr->__lock[0] == 0 && stderr->__lock[2] == 0);
    CHECK(ncalls[SYS_futex_wait] == 0);

    /* fork in a threaded program: the child is one thread again */
    fork_answer = 0;
    CHECK(fork() == 0 && __threaded == 0);

    v32_set_syscall(0);
    return 0;
}
