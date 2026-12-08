/* HOSTED -- asynchronous input (<fcntl.h> O_ASYNC, <aio.h>, SIGIO) on a fake kernel: the numbers, fcntl's F_GETOWN, the structures, and what
 * the library does with no thread to run a request on. */
#include <aio.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <string.h>
#include <sys/syscall.h>
#include "check.h"

void v32_set_syscall(int (*fn)(int n, int a, int b, int c));

static int last_a, last_b, last_c, creates;
static int heap[16384], used;                       /* for the helper thread's block and stack */

static int fake(int n, int a, int b, int c)
{
    if (n == SYS_fcntl) {
        last_a = a;
        last_b = b;
        last_c = c;
        if (a == 99)
            return -EBADF;
        if (b == F_GETOWN)
            *(int *)c = -42;
        return 0;
    }
    if (n == SYS_sbrk) {
        if (used + a > 16384)
            return -ENOMEM;
        used += a;
        return (int)(heap + used - a);
    }
    if (n == SYS_thread_create) {
        creates++;
        return -EAGAIN;
    }
    return 0;
}

int main(void)
{
    struct aiocb cb;
    char buf[4];

    v32_set_syscall(fake);
    CHECK(SIGIO == 29 && O_ASYNC == 020000 && F_SETOWN == 8 && F_GETOWN == 9);
    CHECK(SIGEV_SIGNAL == 0 && SIGEV_NONE == 1 && SIGEV_THREAD == 2 && EINPROGRESS == 115);
    CHECK(fcntl(0, F_SETOWN, 7) == 0 && last_b == F_SETOWN && last_c == 7);
    CHECK(fcntl(3, F_GETOWN) == -42 && last_a == 3);                /* a negative owner is not an error */
    errno = 0;
    CHECK(fcntl(99, F_GETOWN) == -1 && errno == EBADF);
    CHECK(strcmp(strsignal(SIGIO), "I/O possible") == 0);

    memset(&cb, 0, sizeof cb);
    CHECK(aio_error(&cb) == 0);
    cb.aio_fildes = 99;
    cb.aio_buf = buf;
    cb.aio_nbytes = 1;
    errno = 0;
    CHECK(aio_read(&cb) == -1 && errno == EBADF && creates == 0);
    cb.aio_fildes = 0;
    errno = 0;
    CHECK(aio_read(&cb) == -1 && errno == EAGAIN && creates == 1);  /* no thread: the request is refused, not lost */
    CHECK(aio_error(&cb) == 0);
    CHECK(aio_cancel(0, NULL) == AIO_ALLDONE);
    return 0;
}
