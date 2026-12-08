#ifndef _V32CC_HOSTED_AIO_H
#define _V32CC_HOSTED_AIO_H
#include <sys/types.h>
#include <signal.h>
#include <time.h>

/* POSIX asynchronous input and output, done by the library as glibc does it: a few helper threads (libc/aio.c) block in read() and write() for the
 * program, then send the signal or call the function the aiocb names.  Needs a kernel with threads; without one aio_read fails.
 * Offsets and counts are in characters (one word each).  aio_offset matters for regular files only. */
struct aiocb {
    int aio_fildes;
    off_t aio_offset;
    volatile void *aio_buf;
    size_t aio_nbytes;
    int aio_reqprio;                            /* ignored */
    struct sigevent aio_sigevent;
    int aio_lio_opcode;                         /* unused: there is no lio_listio */
    volatile int __error;                       /* the library's */
    ssize_t __result;
    int __op;
    struct aiocb *__next;
};

#define AIO_CANCELED    0
#define AIO_NOTCANCELED 1
#define AIO_ALLDONE     2

int aio_read(struct aiocb *cb);
int aio_write(struct aiocb *cb);
int aio_error(const struct aiocb *cb);          /* 0, EINPROGRESS, or the errno of the failed operation */
ssize_t aio_return(struct aiocb *cb);           /* what read() or write() returned: once, after aio_error() is no longer EINPROGRESS */
int aio_suspend(const struct aiocb *const list[], int n, const struct timespec *timeout);
int aio_cancel(int fd, struct aiocb *cb);       /* only what has not started yet can be cancelled */
#endif
