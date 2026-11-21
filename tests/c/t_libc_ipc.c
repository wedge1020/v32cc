/* HOSTED -- FIFOs, flock and record locks (<sys/file.h>, struct flock, lockf): the constants and the layout, the failure
 * with no kernel, and the calls on a fake kernel (v32_set_syscall) */
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <stddef.h>
#include <sys/file.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include "check.h"

void v32_set_syscall(int (*fn)(int n, int a, int b, int c));

/* the fake kernel: remembers the last call, answers with `answer`; F_GETLK fills the structure from `held` */
static int last_n, last_a, last_b, last_c, answer;
static struct flock last_lk, held;

static int kernel(int n, int a, int b, int c)
{
    last_n = n; last_a = a; last_b = b; last_c = c;
    if (n == SYS_fcntl && (b == F_GETLK || b == F_SETLK || b == F_SETLKW)) {
        struct flock *lk = (struct flock *)c;
        last_lk = *lk;
        if (b == F_GETLK && answer == 0)
            *lk = held;
    }
    return answer;
}

int main(void)
{
    struct flock lk;
    int *w = (int *)&lk;

    /* constants and layout */
    CHECK(LOCK_SH == 1 && LOCK_EX == 2 && LOCK_NB == 4 && LOCK_UN == 8);
    CHECK(F_RDLCK == 0 && F_WRLCK == 1 && F_UNLCK == 2);
    CHECK(F_GETLK == 5 && F_SETLK == 6 && F_SETLKW == 7);
    CHECK(F_ULOCK == 0 && F_LOCK == 1 && F_TLOCK == 2 && F_TEST == 3);
    CHECK(SEEK_SET == 0 && SEEK_CUR == 1 && SEEK_END == 2);
    CHECK(SYS_mkfifo == 77 && SYS_flock == 78);
    CHECK(sizeof(struct flock) == 5);
    CHECK(offsetof(struct flock, l_type) == 0 && offsetof(struct flock, l_whence) == 1);
    CHECK(offsetof(struct flock, l_start) == 2 && offsetof(struct flock, l_len) == 3 && offsetof(struct flock, l_pid) == 4);
    lk.l_type = 7; lk.l_whence = 6; lk.l_start = 5; lk.l_len = 4; lk.l_pid = 3;
    CHECK(w[0] == 7 && w[1] == 6 && w[2] == 5 && w[3] == 4 && w[4] == 3);
    CHECK(S_ISFIFO(S_IFIFO | 0600));

    /* no kernel: -1 with the errno of the other calls that have no meaning on a bare console (ENOSYS) */
    errno = 0;
    CHECK(mkfifo("/tmp/f", 0600) == -1 && errno == ENOSYS);
    errno = 0;
    CHECK(flock(3, LOCK_EX) == -1 && errno == ENOSYS);
    errno = 0;
    CHECK(lockf(3, F_TLOCK, 10) == -1 && errno == ENOSYS);
    errno = 0;
    CHECK(lockf(3, 99, 10) == -1 && errno == EINVAL);

    /* a kernel */
    v32_set_syscall(kernel);
    answer = 0;
    CHECK(mkfifo("/f", 0640) == 0 && last_n == 77 && last_b == 0640 && last_a != 0);
    CHECK(flock(4, LOCK_EX | LOCK_NB) == 0 && last_n == 78 && last_a == 4 && last_b == 6);
    answer = -EAGAIN;
    CHECK(flock(4, LOCK_EX | LOCK_NB) == -1 && errno == EWOULDBLOCK);
    answer = -EEXIST;
    CHECK(mkfifo("/f", 0640) == -1 && errno == EEXIST);
    answer = -1;
    CHECK(flock(4, LOCK_UN) == -1 && errno == EBADF);

    /* fcntl: an address and a plain integer both pass through */
    answer = 0;
    memset(&lk, 0, sizeof lk);
    lk.l_type = F_WRLCK; lk.l_whence = SEEK_SET; lk.l_start = 10; lk.l_len = 10;
    CHECK(fcntl(5, F_SETLK, &lk) == 0 && last_n == SYS_fcntl && last_b == F_SETLK && last_c == (int)&lk);
    CHECK(last_lk.l_type == F_WRLCK && last_lk.l_start == 10 && last_lk.l_len == 10);
    CHECK(fcntl(5, F_DUPFD, 9) == 0 && last_b == F_DUPFD && last_c == 9);
    CHECK(fcntl(5, F_SETFL, O_NONBLOCK) == 0 && last_c == O_NONBLOCK);

    /* lockf */
    CHECK(lockf(5, F_LOCK, 10) == 0 && last_b == F_SETLKW);
    CHECK(last_lk.l_type == F_WRLCK && last_lk.l_whence == SEEK_CUR && last_lk.l_start == 0 && last_lk.l_len == 10);
    CHECK(lockf(5, F_TLOCK, -3) == 0 && last_b == F_SETLK && last_lk.l_type == F_WRLCK && last_lk.l_len == -3);
    CHECK(lockf(5, F_ULOCK, 0) == 0 && last_b == F_SETLK && last_lk.l_type == F_UNLCK && last_lk.l_len == 0);
    held.l_type = F_UNLCK;
    CHECK(lockf(5, F_TEST, 10) == 0 && last_b == F_GETLK && last_lk.l_type == F_WRLCK);
    held.l_type = F_WRLCK; held.l_pid = 7;
    errno = 0;
    CHECK(lockf(5, F_TEST, 10) == -1 && errno == EACCES);
    answer = -EAGAIN;
    CHECK(lockf(5, F_TLOCK, 10) == -1 && errno == EAGAIN);
    answer = -EDEADLK;
    CHECK(lockf(5, F_LOCK, 10) == -1 && errno == EDEADLK);
    errno = 0;
    CHECK(lockf(5, 4, 10) == -1 && errno == EINVAL);
    v32_set_syscall(NULL);
    return 0;
}
