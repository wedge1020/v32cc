/* sem.c -- POSIX unnamed semaphores for the threads of one process, on futex_wait and futex_wake (see <semaphore.h>).  The library is compiled
 * without yield points and the machine has one CPU, so the value is read and changed without a lock; a thread can only lose the CPU inside
 * futex_wait. */
#include <errno.h>
#include <semaphore.h>
#include <sys/syscall.h>

int __v32_have_kernel(void);
int __v32_syscall(int n, int a, int b, int c);

int sem_init(sem_t *s, int pshared, unsigned value)
{
    if (pshared != 0) {
        errno = ENOSYS;                 /* the futex wakes the threads of one process */
        return -1;
    }
    if (value > SEM_VALUE_MAX) {
        errno = EINVAL;
        return -1;
    }
    s->__value = (int)value;
    s->__waiters = 0;
    return 0;
}

int sem_destroy(sem_t *s)
{
    s->__value = 0;
    return 0;
}

int sem_trywait(sem_t *s)
{
    if (s->__value > 0) {
        s->__value--;
        return 0;
    }
    errno = EAGAIN;
    return -1;
}

int sem_wait(sem_t *s)
{
    int r;
    while (s->__value == 0) {
        if (!__v32_have_kernel()) {
            errno = EDEADLK;            /* one thread, nobody to post */
            return -1;
        }
        s->__waiters++;
        r = __v32_syscall(SYS_futex_wait, (int)&s->__value, 0, 0);
        s->__waiters--;
        if (r < 0 && s->__value == 0) {
            errno = EINTR;
            return -1;
        }
    }
    s->__value--;
    return 0;
}

int sem_post(sem_t *s)
{
    if (s->__value >= SEM_VALUE_MAX) {
        errno = EOVERFLOW;
        return -1;
    }
    s->__value++;
    if (s->__waiters > 0 && __v32_have_kernel())
        __v32_syscall(SYS_futex_wake, (int)&s->__value, 1, 0);
    return 0;
}

int sem_getvalue(sem_t *s, int *value)
{
    *value = s->__value;
    return 0;
}
