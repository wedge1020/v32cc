/* HOSTED -- v32nix D98: the calls that need no kernel to answer: getrlimit/setrlimit, ctermid, the unnamed semaphores, the errors of the calls that do need
 * one (there is none under vrun: ENOSYS).  The kernel's half is tested by v32nix's utests (utests/t_posix3.c there). */
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <signal.h>
#include <semaphore.h>
#include <sys/resource.h>
#include <sys/sysmacros.h>
#include <sys/stat.h>
#include <sys/uio.h>
#include "check.h"

int main(void)
{
    struct rlimit rl;
    sem_t s;
    int v;
    char buf[L_ctermid];
    dev_t d = makedev(3, 7);

    CHECK(getrlimit(RLIMIT_NOFILE, &rl) == 0 && rl.rlim_cur == 16 && rl.rlim_max == 16);
    CHECK(getrlimit(RLIMIT_CORE, &rl) == 0 && rl.rlim_cur == 0);
    CHECK(getrlimit(RLIMIT_CPU, &rl) == 0 && rl.rlim_cur == RLIM_INFINITY);
    CHECK(getrlimit(99, &rl) == -1 && errno == EINVAL);
    rl.rlim_cur = 8;
    rl.rlim_max = 16;
    CHECK(setrlimit(RLIMIT_NOFILE, &rl) == 0);
    CHECK(getrlimit(RLIMIT_NOFILE, &rl) == 0 && rl.rlim_cur == 8 && rl.rlim_max == 16);
    rl.rlim_cur = 8;
    rl.rlim_max = 32;
    CHECK(setrlimit(RLIMIT_NOFILE, &rl) == -1 && errno == EPERM);       /* never above the fixed one */
    rl.rlim_cur = 9;
    rl.rlim_max = 4;
    CHECK(setrlimit(RLIMIT_NOFILE, &rl) == -1 && errno == EINVAL);

    CHECK(ctermid(buf) == buf && !strcmp(buf, "/dev/tty"));
    CHECK(!strcmp(ctermid(NULL), "/dev/tty"));
    CHECK(major(d) == 3 && minor(d) == 7);

    CHECK(sem_init(&s, 0, 2) == 0 && sem_getvalue(&s, &v) == 0 && v == 2);
    CHECK(sem_wait(&s) == 0 && sem_trywait(&s) == 0 && sem_trywait(&s) == -1 && errno == EAGAIN);
    CHECK(sem_post(&s) == 0 && sem_getvalue(&s, &v) == 0 && v == 1);
    CHECK(sem_wait(&s) == 0 && sem_getvalue(&s, &v) == 0 && v == 0);
    CHECK(sem_init(&s, 1, 0) == -1 && errno == ENOSYS);                /* between processes: not here */
    CHECK(sem_init(&s, 0, SEM_VALUE_MAX) == 0 && sem_post(&s) == -1 && errno == EOVERFLOW);
    CHECK(sem_destroy(&s) == 0);

    CHECK(killpg(1, SIGTERM) == -1 && errno == EINVAL);
    CHECK(tcgetpgrp(0) == -1 && errno == ENOSYS);
    CHECK(tcsetpgrp(0, 5) == -1 && errno == ENOSYS);
    CHECK(getsid(0) == -1 && errno == ENOSYS);
    {
        struct iovec iov[2];
        iov[0].iov_base = buf;
        iov[0].iov_len = 0;
        iov[1].iov_base = buf;
        iov[1].iov_len = 0;
        CHECK(writev(1, iov, 2) == 0 && readv(0, iov, 2) == 0);        /* empty elements: nothing to transfer */
        CHECK(writev(1, iov, 99) == -1 && errno == EINVAL);
    }
    CHECK(mknod("/x", S_IFBLK, 0) == -1 && errno == EINVAL);
    return 0;
}
