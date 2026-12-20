#ifndef _V32CC_HOSTED_SEMAPHORE_H
#define _V32CC_HOSTED_SEMAPHORE_H
/* POSIX unnamed semaphores between the threads of one process (futex_wait / futex_wake, as the mutexes).  pshared must be 0: the kernel's
 * futex wakes only the threads of one process, so processes use the System V semaphores of <sys/sem.h> or a pipe.  No named semaphores
 * (sem_open) and no sem_timedwait. */
typedef struct {
    int __value;
    int __waiters;
} sem_t;
#define SEM_VALUE_MAX 32767
int sem_init(sem_t *s, int pshared, unsigned value);
int sem_destroy(sem_t *s);
int sem_wait(sem_t *s);                 /* EINTR when a signal interrupts the wait */
int sem_trywait(sem_t *s);              /* EAGAIN when the value is 0 */
int sem_post(sem_t *s);                 /* EOVERFLOW at SEM_VALUE_MAX */
int sem_getvalue(sem_t *s, int *value);
#endif
