#ifndef _V32CC_HOSTED_PTHREAD_H
#define _V32CC_HOSTED_PTHREAD_H
/* POSIX threads on v32nix's threads (system calls 92..98: D81 there; libc/pthread.c).  One CPU: threads take turns, switched at
 * the compiler's safe points (--yield-points) and in system calls that wait.  At most 8 threads per process, the main one included.
 * The functions return 0 or an error number and never set errno; errno itself is per thread.  On a bare console (no kernel)
 * pthread_create fails with EAGAIN and the rest works for the one thread there is.
 *
 * The library takes a lock around malloc and its relatives, and one per FILE (and one around curses), once a second thread exists.
 * Not made safe in this version: strtok's pointer, localtime's and gmtime's buffer, rand's seed, getenv/setenv, and other functions
 * that keep a static result.
 *
 * Not provided: cancellation, thread-specific keys (pthread_key_*), pthread_kill, sigwait, mutex and condition attributes (pass NULL;
 * the types exist), read-write locks, barriers, spin locks.  A mutex is a normal one: locking one you hold deadlocks.
 * -pthread and -lpthread are accepted and ignored: the functions are always in the C library. */
#include <sys/types.h>
#include <time.h>
#include <signal.h>
#include <sched.h>

struct __pthread;
typedef struct __pthread *pthread_t;

typedef struct { int __detach; int __stacksize; } pthread_attr_t;
typedef struct { int __state; } pthread_mutex_t;      /* 0 free, 1 locked, 2 locked with waiters */
typedef struct { int __seq; } pthread_cond_t;
typedef struct { int __unused; } pthread_mutexattr_t;
typedef struct { int __unused; } pthread_condattr_t;
typedef int pthread_once_t;                            /* 0 not run, 1 running, 2 done */

#define PTHREAD_MUTEX_INITIALIZER { 0 }
#define PTHREAD_COND_INITIALIZER  { 0 }
#define PTHREAD_ONCE_INIT 0
#define PTHREAD_CREATE_JOINABLE 0
#define PTHREAD_CREATE_DETACHED 1
#define PTHREAD_STACK_MIN 256                          /* words; the default is 4096 */

int pthread_create(pthread_t *t, const pthread_attr_t *attr, void *(*fn)(void *), void *arg);
int pthread_join(pthread_t t, void **result);
int pthread_detach(pthread_t t);
void pthread_exit(void *value) __attribute__((noreturn));
pthread_t pthread_self(void);
int pthread_equal(pthread_t a, pthread_t b);

int pthread_attr_init(pthread_attr_t *a);
int pthread_attr_destroy(pthread_attr_t *a);
int pthread_attr_setdetachstate(pthread_attr_t *a, int state);
int pthread_attr_getdetachstate(const pthread_attr_t *a, int *state);
int pthread_attr_setstacksize(pthread_attr_t *a, size_t size);
int pthread_attr_getstacksize(const pthread_attr_t *a, size_t *size);

int pthread_mutex_init(pthread_mutex_t *m, const pthread_mutexattr_t *attr);
int pthread_mutex_destroy(pthread_mutex_t *m);
int pthread_mutex_lock(pthread_mutex_t *m);
int pthread_mutex_trylock(pthread_mutex_t *m);
int pthread_mutex_unlock(pthread_mutex_t *m);

int pthread_cond_init(pthread_cond_t *c, const pthread_condattr_t *attr);
int pthread_cond_destroy(pthread_cond_t *c);
int pthread_cond_wait(pthread_cond_t *c, pthread_mutex_t *m);
int pthread_cond_timedwait(pthread_cond_t *c, pthread_mutex_t *m, const struct timespec *abstime);
int pthread_cond_signal(pthread_cond_t *c);
int pthread_cond_broadcast(pthread_cond_t *c);

int pthread_once(pthread_once_t *once, void (*fn)(void));
int pthread_sigmask(int how, const sigset_t *set, sigset_t *old);    /* sigprocmask: masks are per thread */
#endif
