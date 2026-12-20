/* posix3.c -- the smaller calls a systems-programming course meets in the books and v32nix had no name for until 2026-12 (D98): sessions and the
 * terminal's foreground group, sync, mknod, resource limits, readv/writev, getpass, ctermid.  Thin wrappers over the system calls of
 * <sys/syscall.h>, like posix.c; where there is no kernel (a bare console) they fail with ENOSYS. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <termios.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/uio.h>
#include <sys/resource.h>
#include <sys/sysmacros.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>

int __v32_have_kernel(void);
int __v32_syscall(int n, int a, int b, int c);
int __v32_result(int r, int def);

#define SYS(n, a, b, c) __v32_syscall(n, (int)(a), (int)(b), (int)(c))
#define CALL(def, n, a, b, c) __v32_result(SYS(n, a, b, c), def)
#define NOKERNEL(ret) do { if (!__v32_have_kernel()) { errno = ENOSYS; return ret; } } while (0)

#define TIOCGPGRP 0x540F                /* the console's foreground group (v32nix D63) */
#define TIOCSPGRP 0x5410

pid_t getsid(pid_t pid) { NOKERNEL(-1); return CALL(ESRCH, SYS_getsid, pid, 0, 0); }

void sync(void)
{
    if (__v32_have_kernel())
        SYS(SYS_sync, 0, 0, 0);
}

int killpg(pid_t pgrp, int sig)
{
    if (pgrp < 0 || pgrp == 1) {
        errno = EINVAL;
        return -1;
    }
    return kill(pgrp == 0 ? -getpgrp() : -pgrp, sig);
}

/* The one terminal is the console: any descriptor that is a terminal names it. */
pid_t tcgetpgrp(int fd)
{
    int g;
    NOKERNEL(-1);
    if (CALL(ENOTTY, SYS_ioctl, fd, TIOCGPGRP, &g) < 0)
        return -1;
    return g;
}

int tcsetpgrp(int fd, pid_t pgrp)
{
    NOKERNEL(-1);
    if (pgrp <= 0) {
        errno = EINVAL;
        return -1;
    }
    return CALL(ENOTTY, SYS_ioctl, fd, TIOCSPGRP, &pgrp);
}

char *ctermid(char *s)
{
    static char buf[L_ctermid];
    if (!s)
        s = buf;
    strcpy(s, "/dev/tty");
    return s;
}

/* getpass: prompt on stderr, read a line from /dev/tty with echo off (stdin if there is no /dev/tty), put the echo back */
char *getpass(const char *prompt)
{
    static char buf[128];
    struct termios t, o;
    int fd = open("/dev/tty", O_RDWR), n = 0, got_attr, c;
    char ch;

    if (fd < 0)
        fd = 0;
    got_attr = tcgetattr(fd, &o) == 0;
    if (got_attr) {
        t = o;
        t.c_lflag &= ~(ECHO | ECHONL);
        tcsetattr(fd, TCSAFLUSH, &t);
    }
    fputs(prompt, stderr);
    fflush(stderr);
    while ((c = read(fd, &ch, 1)) == 1 && ch != '\n' && ch != '\r')
        if (n < (int)sizeof buf - 1)
            buf[n++] = ch;
    buf[n] = 0;
    if (got_attr) {
        tcsetattr(fd, TCSAFLUSH, &o);
        fputs("\n", stderr);
    }
    if (fd != 0)
        close(fd);
    return c < 0 && n == 0 ? NULL : buf;
}

int mknod(const char *path, mode_t mode, dev_t dev)
{
    int fd, r;
    mode_t perm = mode & 07777, um;

    switch (mode & S_IFMT) {
    case S_IFIFO:
        return mkfifo(path, perm);
    case 0:
    case S_IFREG:
        fd = open(path, O_WRONLY | O_CREAT | O_EXCL, perm);
        if (fd < 0)
            return -1;
        close(fd);
        return 0;
    case S_IFCHR:
        NOKERNEL(-1);
        if (geteuid() != 0) {
            errno = EPERM;
            return -1;
        }
        r = CALL(EEXIST, SYS_mknod, path, major(dev), minor(dev));
        if (r < 0)
            return -1;
        um = umask(0);
        umask(um);
        return chmod(path, perm & ~um);
    }
    errno = EINVAL;                     /* block devices, sockets and directories (mkdir) are not made this way here */
    return -1;
}

ssize_t readv(int fd, const struct iovec *iov, int iovcnt)
{
    ssize_t total = 0, r;
    int i;

    if (iovcnt < 0 || iovcnt > IOV_MAX) {
        errno = EINVAL;
        return -1;
    }
    for (i = 0; i < iovcnt; i++) {
        if (iov[i].iov_len == 0)
            continue;
        r = read(fd, iov[i].iov_base, iov[i].iov_len);
        if (r < 0)
            return total > 0 ? total : -1;
        total += r;
        if ((size_t)r < iov[i].iov_len)
            break;
    }
    return total;
}

ssize_t writev(int fd, const struct iovec *iov, int iovcnt)
{
    ssize_t total = 0, r;
    int i;

    if (iovcnt < 0 || iovcnt > IOV_MAX) {
        errno = EINVAL;
        return -1;
    }
    for (i = 0; i < iovcnt; i++) {
        if (iov[i].iov_len == 0)
            continue;
        r = write(fd, iov[i].iov_base, iov[i].iov_len);
        if (r < 0)
            return total > 0 ? total : -1;
        total += r;
        if ((size_t)r < iov[i].iov_len)
            break;
    }
    return total;
}

/* the fixed limits (v32nix: 16 descriptors, the user stack region of 16 384 words, a window of 524 288 words); setrlimit lowers what getrlimit shows */
static const rlim_t fixed[RLIM_NLIMITS] = {
    RLIM_INFINITY, RLIM_INFINITY, 507904, 16384, 0, RLIM_INFINITY, RLIM_INFINITY, 16, RLIM_INFINITY, 507904
};
static rlim_t soft[RLIM_NLIMITS], hard[RLIM_NLIMITS];
static int inited;

static void rl_init(void)
{
    int i;
    if (inited)
        return;
    for (i = 0; i < RLIM_NLIMITS; i++)
        soft[i] = hard[i] = fixed[i];
    inited = 1;
}

int getrlimit(int resource, struct rlimit *rl)
{
    if (resource < 0 || resource >= RLIM_NLIMITS || !rl) {
        errno = EINVAL;
        return -1;
    }
    rl_init();
    rl->rlim_cur = soft[resource];
    rl->rlim_max = hard[resource];
    return 0;
}

int setrlimit(int resource, const struct rlimit *rl)
{
    if (resource < 0 || resource >= RLIM_NLIMITS || !rl) {
        errno = EINVAL;
        return -1;
    }
    rl_init();
    if (rl->rlim_cur > rl->rlim_max) {
        errno = EINVAL;
        return -1;
    }
    if (rl->rlim_max > hard[resource] || rl->rlim_cur > hard[resource]) {
        errno = EPERM;                  /* only lower: the kernel's tables are fixed */
        return -1;
    }
    soft[resource] = rl->rlim_cur;
    hard[resource] = rl->rlim_max;
    return 0;
}
