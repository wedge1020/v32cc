/* posix.c -- the POSIX calls a systems-programming course uses (<unistd.h>, <fcntl.h>, <sys/stat.h>, <sys/wait.h>,
 * <signal.h>, <termios.h>, <sys/time.h>, <poll.h> ...), as thin wrappers over the system calls of <sys/syscall.h>.
 *
 * With an operating system underneath (libc/kernel.c) every call goes to it; a kernel that answers plain -1 (xv6 does) gets
 * a sensible errno from here.  Without one, the calls that have a meaning on a bare console fall back on what the C library
 * has (the memory files, stdout, the signal table of this program), and the others fail with ENOSYS. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <stdarg.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <termios.h>
#include <poll.h>
#include <limits.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <sys/ioctl.h>
#include <sys/time.h>
#include <sys/times.h>
#include <sys/select.h>
#include <sys/utsname.h>
#include <sys/syscall.h>
#include <utime.h>

int __v32_have_kernel(void);
int __v32_syscall(int n, int a, int b, int c);
int __v32_result(int r, int def);
int __v32_file_size(const char *path);

#define SYS(n, a, b, c) __v32_syscall(n, (int)(a), (int)(b), (int)(c))
#define CALL(def, n, a, b, c) __v32_result(SYS(n, a, b, c), def)
#define NOKERNEL(ret) do { if (!__v32_have_kernel()) { errno = ENOSYS; return ret; } } while (0)

/* ------------------------------------------------------------ descriptors */

ssize_t read(int fd, void *buf, size_t n)
{
    if (!__v32_have_kernel()) {
        int *p = (int *)buf, c;
        size_t i = 0;
        if (fd != 0) {
            errno = EBADF;
            return -1;
        }
        while (i < n && (c = fgetc(stdin)) != EOF) {
            p[i++] = c;
            if (c == '\n')
                break;
        }
        return (ssize_t)i;
    }
    return CALL(EBADF, SYS_read, fd, buf, n);
}

ssize_t write(int fd, const void *buf, size_t n)
{
    if (!__v32_have_kernel()) {
        const int *p = (const int *)buf;
        size_t i;
        if (fd != 1 && fd != 2) {
            errno = EBADF;
            return -1;
        }
        for (i = 0; i < n; i++)
            fputc(p[i], fd == 1 ? stdout : stderr);
        return (ssize_t)n;
    }
    return CALL(EBADF, SYS_write, fd, buf, n);
}

int close(int fd)            { NOKERNEL(-1); return CALL(EBADF, SYS_close, fd, 0, 0); }
off_t lseek(int fd, off_t offset, int whence) { NOKERNEL(-1); return CALL(ESPIPE, SYS_lseek, fd, offset, whence); }
int dup(int fd)              { NOKERNEL(-1); return CALL(EBADF, SYS_dup, fd, 0, 0); }
int dup2(int from, int to)   { NOKERNEL(-1); return CALL(EBADF, SYS_dup2, from, to, 0); }
int pipe(int fds[2])         { NOKERNEL(-1); return CALL(EMFILE, SYS_pipe, fds, 0, 0); }
int fsync(int fd)            { if (!__v32_have_kernel()) return 0; return CALL(EBADF, SYS_fsync, fd, 0, 0); }
int ftruncate(int fd, off_t length) { NOKERNEL(-1); return CALL(EBADF, SYS_ftruncate, fd, length, 0); }
int truncate(const char *path, off_t length) { NOKERNEL(-1); return CALL(ENOENT, SYS_truncate, path, length, 0); }

int isatty(int fd)
{
    int t[64];
    if (!__v32_have_kernel())
        return fd >= 0 && fd <= 2;
    return SYS(SYS_ioctl, fd, 0x5401, t) >= 0;          /* TCGETS works on terminals only */
}

char *ttyname(int fd)
{
    return isatty(fd) ? "/dev/console" : NULL;
}

int open(const char *path, int flags, ...)
{
    int mode = 0;
    if (flags & O_CREAT) {
        va_list ap;
        va_start(ap, flags);
        mode = va_arg(ap, int);
        va_end(ap);
    }
    NOKERNEL(-1);
    return CALL(ENOENT, SYS_open, path, flags, mode);
}

int creat(const char *path, mode_t mode)
{
    return open(path, O_WRONLY | O_CREAT | O_TRUNC, mode);
}

int fcntl(int fd, int cmd, ...)
{
    va_list ap;
    int arg;
    va_start(ap, cmd);
    arg = (int)va_arg(ap, void *);      /* an integer or the address of a struct flock: one word either way */
    va_end(ap);
    NOKERNEL(-1);
    if (cmd == F_GETOWN) {              /* the owner may be negative (a process group): the kernel stores it at an address */
        int owner = 0;
        return CALL(EBADF, SYS_fcntl, fd, cmd, &owner) < 0 ? -1 : owner;
    }
    return CALL(EBADF, SYS_fcntl, fd, cmd, arg);
}

int flock(int fd, int op)
{
    NOKERNEL(-1);
    return CALL(EBADF, SYS_flock, fd, op, 0);
}

/* lockf: record locks on the file's current offset, on top of fcntl (the kernel needs nothing more) */
int lockf(int fd, int cmd, off_t len)
{
    struct flock lk;
    int req;
    lk.l_whence = SEEK_CUR;
    lk.l_start = 0;
    lk.l_len = len;
    lk.l_pid = 0;
    switch (cmd) {
    case F_LOCK:  req = F_SETLKW; lk.l_type = F_WRLCK; break;
    case F_TLOCK: req = F_SETLK;  lk.l_type = F_WRLCK; break;
    case F_ULOCK: req = F_SETLK;  lk.l_type = F_UNLCK; break;
    case F_TEST:  req = F_GETLK;  lk.l_type = F_WRLCK; break;
    default:
        errno = EINVAL;
        return -1;
    }
    if (fcntl(fd, req, &lk) < 0)
        return -1;
    if (cmd == F_TEST && lk.l_type != F_UNLCK) {
        errno = EACCES;
        return -1;
    }
    return 0;
}

int ioctl(int fd, int request, ...)
{
    va_list ap;
    int arg;
    va_start(ap, request);
    arg = va_arg(ap, int);
    va_end(ap);
    NOKERNEL(-1);
    return CALL(ENOTTY, SYS_ioctl, fd, request, arg);
}

/* ------------------------------------------------------------ files */

int unlink(const char *path)
{
    if (!__v32_have_kernel())
        return remove(path);
    return CALL(ENOENT, SYS_unlink, path, 0, 0);
}

int link(const char *from, const char *to)         { NOKERNEL(-1); return CALL(ENOENT, SYS_link, from, to, 0); }
int symlink(const char *target, const char *path) { NOKERNEL(-1); return CALL(ENOENT, SYS_symlink, target, path, 0); }
ssize_t readlink(const char *path, char *buf, size_t n) { NOKERNEL(-1); return CALL(EINVAL, SYS_readlink, path, buf, n); }
int rmdir(const char *path)                         { NOKERNEL(-1); return CALL(ENOENT, SYS_rmdir, path, 0, 0); }
int chdir(const char *path)                         { NOKERNEL(-1); return CALL(ENOENT, SYS_chdir, path, 0, 0); }
int chown(const char *path, uid_t uid, gid_t gid)   { NOKERNEL(-1); return CALL(ENOENT, SYS_chown, path, uid, gid); }
int chmod(const char *path, mode_t mode)            { NOKERNEL(-1); return CALL(ENOENT, SYS_chmod, path, mode, 0); }
int fchmod(int fd, mode_t mode)                     { (void)fd; (void)mode; errno = ENOSYS; return -1; }
int mkdir(const char *path, mode_t mode)            { NOKERNEL(-1); return CALL(EEXIST, SYS_mkdir, path, mode, 0); }
int mkfifo(const char *path, mode_t mode)           { NOKERNEL(-1); return CALL(ENOENT, SYS_mkfifo, path, mode, 0); }
mode_t umask(mode_t mask)                           { if (!__v32_have_kernel()) return 022; return (mode_t)SYS(SYS_umask, mask, 0, 0); }
int rename(const char *from, const char *to);       /* stdio.c: also the kernel's when there is one: see below */
int utime(const char *path, const struct utimbuf *t) { NOKERNEL(-1); return CALL(ENOENT, SYS_utime, path, t, 0); }
int utimes(const char *path, const struct timeval tv[2])
{
    struct utimbuf t;
    if (tv) {
        t.actime = tv[0].tv_sec;
        t.modtime = tv[1].tv_sec;
        return utime(path, &t);
    }
    return utime(path, NULL);
}

int stat(const char *path, struct stat *st)
{
    int size;
    if (!__v32_have_kernel()) {
        size = __v32_file_size(path);
        if (size < 0) {
            errno = ENOENT;
            return -1;
        }
        memset(st, 0, sizeof *st);
        st->st_size = size;
        st->st_nlink = 1;
        st->st_mode = S_IFREG | 0600;
        return 0;
    }
    return CALL(ENOENT, SYS_stat, path, st, 0);
}

int lstat(const char *path, struct stat *st)
{
    if (!__v32_have_kernel())
        return stat(path, st);
    return CALL(ENOENT, SYS_lstat, path, st, 0);
}

int fstat(int fd, struct stat *st) { NOKERNEL(-1); return CALL(EBADF, SYS_fstat, fd, st, 0); }

int access(const char *path, int mode)
{
    if (!__v32_have_kernel()) {
        if (__v32_file_size(path) < 0) {
            errno = ENOENT;
            return -1;
        }
        return 0;
    }
    return CALL(ENOENT, SYS_access, path, mode, 0);
}

char *getcwd(char *buf, size_t size)
{
    if (!__v32_have_kernel()) {
        if (size < 2) {
            errno = ERANGE;
            return NULL;
        }
        strcpy(buf, "/");
        return buf;
    }
    if (CALL(ERANGE, SYS_getcwd, buf, size, 0) < 0)
        return NULL;
    return buf;
}

/* realpath(3): the absolute name of path with "." and ".." resolved (there are no symbolic links to follow).  A kernel without
 * getcwd (v32nix today) leaves a relative name relative, still normalized: the same file always gets the same name, which is what
 * the callers here (v32as's include-once test) need. */
char *realpath(const char *path, char *resolved)
{
    char full[2 * PATH_MAX], out[2 * PATH_MAX];
    const char *p;
    size_t o = 0;
    int abs;
    if (!path || !path[0]) {
        errno = path ? ENOENT : EINVAL;
        return NULL;
    }
    full[0] = 0;
    if (path[0] != '/' && __v32_have_kernel()) {         /* (the memory files of a bare console have no directories) */
        if (!getcwd(full, PATH_MAX))
            full[0] = 0;
        if (full[0] && strlen(full) + 1 < sizeof full)
            strcat(full, "/");
    }
    if (strlen(full) + strlen(path) >= sizeof full) {
        errno = ENAMETOOLONG;
        return NULL;
    }
    strcat(full, path);
    abs = full[0] == '/';
    for (p = full; *p; ) {
        const char *e;
        size_t n;
        while (*p == '/')
            p++;
        e = p;
        while (*e && *e != '/')
            e++;
        n = (size_t)(e - p);
        if (n == 0 || (n == 1 && p[0] == '.')) {
            /* nothing */
        } else if (n == 2 && p[0] == '.' && p[1] == '.' && o > 0 && !(o >= 2 && out[o - 1] == '.' && out[o - 2] == '.' && (o == 2 || out[o - 3] == '/'))) {
            while (o > 0 && out[o - 1] != '/')
                o--;
            if (o > 0)
                o--;                            /* the slash before it */
        } else if (n == 2 && p[0] == '.' && p[1] == '.' && abs && o == 0) {
            /* /.. is / */
        } else {
            if (o > 0 || abs)
                out[o++] = '/';
            memcpy(out + o, p, n);
            o += n;
        }
        p = e;
    }
    if (o == 0)
        out[o++] = abs ? '/' : '.';
    out[o] = 0;
    if (access(out, 0) < 0 && errno != ENOSYS)
        return NULL;                            /* errno from access: ENOENT */
    if (!resolved) {
        resolved = malloc(o + 1);
        if (!resolved) {
            errno = ENOMEM;
            return NULL;
        }
    }
    strcpy(resolved, out);
    return resolved;
}

/* ------------------------------------------------------------ processes */

extern void (*__v32_fork_child_hook)(void);

pid_t fork(void)
{
    int r;
    NOKERNEL(-1);
    r = CALL(EAGAIN, SYS_fork, 0, 0, 0);
    if (r == 0 && __v32_fork_child_hook)
        __v32_fork_child_hook();        /* a threaded program's child: one thread, the library's locks free (pthread.c) */
    return r;
}
pid_t getpid(void) { if (!__v32_have_kernel()) return 1; return SYS(SYS_getpid, 0, 0, 0); }
pid_t getppid(void) { if (!__v32_have_kernel()) return 0; return SYS(SYS_getppid, 0, 0, 0); }
pid_t getpgrp(void) { if (!__v32_have_kernel()) return 1; return SYS(SYS_getpgrp, 0, 0, 0); }
int setpgid(pid_t pid, pid_t pgid) { NOKERNEL(-1); return CALL(EPERM, SYS_setpgid, pid, pgid, 0); }
pid_t setsid(void) { NOKERNEL(-1); return CALL(EPERM, SYS_setsid, 0, 0, 0); }
uid_t getuid(void)  { if (!__v32_have_kernel()) return 0; return SYS(SYS_getuid, 0, 0, 0); }
uid_t geteuid(void) { if (!__v32_have_kernel()) return 0; return SYS(SYS_geteuid, 0, 0, 0); }
gid_t getgid(void)  { if (!__v32_have_kernel()) return 0; return SYS(SYS_getgid, 0, 0, 0); }
gid_t getegid(void) { if (!__v32_have_kernel()) return 0; return SYS(SYS_getegid, 0, 0, 0); }
int setuid(uid_t uid) { NOKERNEL(-1); return CALL(EPERM, SYS_setuid, uid, 0, 0); }
int setgid(gid_t gid) { NOKERNEL(-1); return CALL(EPERM, SYS_setgid, gid, 0, 0); }
int seteuid(uid_t uid) { NOKERNEL(-1); return CALL(EPERM, SYS_seteuid, uid, 0, 0); }
int setegid(gid_t gid) { NOKERNEL(-1); return CALL(EPERM, SYS_setegid, gid, 0, 0); }
int getgroups(int size, gid_t list[])
{
    if (!__v32_have_kernel())
        return 0;
    return CALL(EINVAL, SYS_getgroups, size, list, 0);
}
int setgroups(int size, const gid_t *list) { NOKERNEL(-1); return CALL(EPERM, SYS_setgroups, size, list, 0); }
int nice(int inc)     { NOKERNEL(-1); return CALL(EPERM, SYS_nice, inc, 0, 0); }

void _exit(int status)
{
    _Exit(status);                      /* which makes SYS_exit when there is a kernel (stdlib.c) */
}

/* A status word as <sys/wait.h> describes it.  SYS_wait, the xv6 call, reports just the exit code: a value below 256 is taken
 * as one (SYS_waitpid reports the whole word). */
static int status_word(int raw)
{
    return raw >= 0 && raw < 256 ? raw << 8 : raw;
}

pid_t waitpid(pid_t pid, int *status, int options)
{
    int raw = 0, r;
    NOKERNEL(-1);
    if (options == 0 && pid == -1) {
        r = CALL(ECHILD, SYS_wait, &raw, 0, 0);
        raw = status_word(raw);
    } else {
        r = CALL(ECHILD, SYS_waitpid, pid, &raw, options);      /* the new call reports a full status word */
    }
    if (r > 0 && status)
        *status = raw;
    return r;
}

pid_t wait(int *status) { return waitpid(-1, status, 0); }

int execve(const char *path, char *const argv[], char *const envp[])
{
    NOKERNEL(-1);
    return CALL(ENOENT, SYS_exec, path, argv, envp);
}

int execv(const char *path, char *const argv[]) { return execve(path, argv, environ); }

int execvp(const char *file, char *const argv[])
{
    const char *path;
    char name[256];
    size_t flen;
    if (strchr(file, '/'))
        return execv(file, argv);
    path = getenv("PATH");
    if (!path || !*path)
        path = "/bin:/usr/bin";
    flen = strlen(file);
    while (*path) {
        size_t dl = strcspn(path, ":");
        if (dl + flen + 2 < sizeof name) {
            memcpy(name, path, dl);
            name[dl] = dl ? '/' : 0;
            strcpy(name + dl + (dl ? 1 : 0), file);
            if (execv(name, argv) >= 0)
                return 0;
            if (errno != ENOENT && errno != EACCES && errno != ENOSYS)
                return -1;
        }
        path += dl;
        if (*path == ':')
            path++;
    }
    errno = ENOENT;
    return -1;
}

#define ARGV_MAX 64
static int build_argv(char **argv, const char *arg, va_list ap)
{
    int n = 0;
    argv[n++] = (char *)arg;
    while (n < ARGV_MAX && (argv[n] = va_arg(ap, char *)) != NULL)
        n++;
    argv[n < ARGV_MAX ? n : ARGV_MAX - 1] = NULL;
    return n;
}

int execl(const char *path, const char *arg, ...)
{
    char *argv[ARGV_MAX];
    va_list ap;
    va_start(ap, arg);
    build_argv(argv, arg, ap);
    va_end(ap);
    return execv(path, argv);
}

int execlp(const char *file, const char *arg, ...)
{
    char *argv[ARGV_MAX];
    va_list ap;
    va_start(ap, arg);
    build_argv(argv, arg, ap);
    va_end(ap);
    return execvp(file, argv);
}

int execle(const char *path, const char *arg, ...)
{
    char *argv[ARGV_MAX], **envp;
    va_list ap;
    int n;
    va_start(ap, arg);
    n = build_argv(argv, arg, ap);
    (void)n;
    envp = va_arg(ap, char **);
    va_end(ap);
    return execve(path, argv, envp);
}

int system(const char *cmd)
{
    pid_t pid;
    int status;
    if (!__v32_have_kernel()) {
        if (cmd) errno = ENOSYS;
        return cmd ? -1 : 0;
    }
    if (!cmd)
        return 1;
    pid = fork();
    if (pid < 0)
        return -1;
    if (pid == 0) {
        execl("/bin/sh", "sh", "-c", cmd, (char *)NULL);
        _exit(127);
    }
    if (waitpid(pid, &status, 0) < 0)
        return -1;
    return status;
}

FILE *popen(const char *cmd, const char *mode)
{
    int fds[2], parent_end, child_end;
    pid_t pid;
    FILE *f;
    int reading = mode[0] == 'r';
    if (pipe(fds) < 0)
        return NULL;
    parent_end = fds[reading ? 0 : 1];
    child_end = fds[reading ? 1 : 0];
    pid = fork();
    if (pid < 0) {
        close(fds[0]);
        close(fds[1]);
        return NULL;
    }
    if (pid == 0) {
        close(parent_end);
        dup2(child_end, reading ? 1 : 0);
        close(child_end);
        execl("/bin/sh", "sh", "-c", cmd, (char *)NULL);
        _exit(127);
    }
    close(child_end);
    f = fdopen(parent_end, mode);
    if (!f) {
        close(parent_end);
        return NULL;
    }
    f->pid = pid;
    return f;
}

int pclose(FILE *f)
{
    return fclose(f);
}

char *getlogin(void)
{
    char *name = getenv("LOGNAME");
    return name ? name : getenv("USER");
}

void *sbrk(int increment)
{
    int r;
    if (!__v32_have_kernel()) {
        errno = ENOMEM;
        return (void *)-1;
    }
    r = SYS(SYS_sbrk, increment, 0, 0);
    if (r < 0) {                            /* -1 (xv6), or -ENOSYS from a kernel without sbrk: a break is never negative */
        errno = ENOMEM;
        return (void *)-1;
    }
    return (void *)r;
}

long sysconf(int name)
{
    switch (name) {
    case _SC_ARG_MAX: return 2048;
    case _SC_CLK_TCK: return 60;
    case _SC_OPEN_MAX: return 16;
    case _SC_PAGESIZE: return 1024;
    case _SC_NPROCESSORS_ONLN: return 1;
    case _SC_CHILD_MAX: return 16;
    }
    errno = EINVAL;
    return -1;
}

long pathconf(const char *path, int name)
{
    (void)path;
    switch (name) {
    case _PC_NAME_MAX: return 30;
    case _PC_PATH_MAX: return 256;
    case _PC_PIPE_BUF: return 256;
    }
    errno = EINVAL;
    return -1;
}

int uname(struct utsname *u)
{
    if (__v32_have_kernel() && CALL(EFAULT, SYS_uname, u, 0, 0) == 0)
        return 0;
    strcpy(u->sysname, "Vircon32");
    strcpy(u->nodename, "console");
    strcpy(u->release, "1");
    strcpy(u->version, "v32cc");
    strcpy(u->machine, "v32");
    return 0;
}

int gethostname(char *name, size_t n)
{
    struct utsname u;
    uname(&u);
    if (strlen(u.nodename) >= n) {
        errno = ENAMETOOLONG;
        return -1;
    }
    strcpy(name, u.nodename);
    return 0;
}

/* ------------------------------------------------------------ time */


void sleep_frames(int frames)
{
    while (frames-- > 0)
        end_frame();
}

unsigned sleep(unsigned seconds)
{
    if (!__v32_have_kernel()) {
        sleep_frames((int)seconds * 60);
        return 0;
    }
    return (unsigned)SYS(SYS_sleep, seconds * 60, 0, 0) == (unsigned)-1 ? seconds : 0;
}

int usleep(useconds_t usec)
{
    int ticks = (int)(((long)usec * 60 + 999999) / 1000000);
    if (!__v32_have_kernel()) {
        sleep_frames(ticks);
        return 0;
    }
    return SYS(SYS_sleep, ticks, 0, 0) < 0 ? -1 : 0;
}

unsigned alarm(unsigned seconds) { NOKERNEL(0); return (unsigned)SYS(SYS_alarm, seconds, 0, 0); }
int pause(void) { NOKERNEL(-1); CALL(EINTR, SYS_pause, 0, 0, 0); errno = EINTR; return -1; }

int gettimeofday(struct timeval *tv, struct timezone *tz)
{
    if (tz) {
        tz->tz_minuteswest = 0;
        tz->tz_dsttime = 0;
    }
    if (__v32_have_kernel() && tv)
        return CALL(EFAULT, SYS_gettimeofday, tv, 0, 0);
    if (tv) {
        tv->tv_sec = time(NULL);
        tv->tv_usec = (clock() % 60) * (1000000 / 60);
    }
    return 0;
}

int settimeofday(const struct timeval *tv, const struct timezone *tz) { (void)tv; (void)tz; errno = EPERM; return -1; }
int setitimer(int which, const struct itimerval *v, struct itimerval *old) { NOKERNEL(-1); return CALL(EINVAL, SYS_setitimer, which, v, old); }
int getitimer(int which, struct itimerval *v) { NOKERNEL(-1); return CALL(EINVAL, SYS_getitimer, which, v, 0); }

clock_t times(struct tms *buf)
{
    if (__v32_have_kernel())
        return (clock_t)SYS(SYS_times, buf, 0, 0);
    if (buf)
        buf->tms_utime = buf->tms_stime = buf->tms_cutime = buf->tms_cstime = 0;
    return clock();
}

int select(int nfds, fd_set *r, fd_set *w, fd_set *e, struct timeval *timeout)
{
    int block[5];
    NOKERNEL(-1);
    block[0] = nfds;
    block[1] = (int)r;
    block[2] = (int)w;
    block[3] = (int)e;
    block[4] = (int)timeout;
    return CALL(EBADF, SYS_select, block, 0, 0);
}

int poll(struct pollfd *fds, nfds_t n, int timeout) { NOKERNEL(-1); return CALL(EINVAL, SYS_poll, fds, n, timeout); }

/* ------------------------------------------------------------ signals */

static sighandler_t handlers[NSIG];     /* what signal() was told; the whole story without a kernel */

void __v32_sigreturn(void) { SYS(SYS_sigreturn, 0, 0, 0); }

int sigemptyset(sigset_t *set) { *set = 0; return 0; }
int sigfillset(sigset_t *set) { *set = 0xFFFFFFFEu; return 0; }
int sigaddset(sigset_t *set, int sig) { if (sig < 1 || sig >= NSIG) { errno = EINVAL; return -1; } *set |= 1u << sig; return 0; }
int sigdelset(sigset_t *set, int sig) { if (sig < 1 || sig >= NSIG) { errno = EINVAL; return -1; } *set &= ~(1u << sig); return 0; }
int sigismember(const sigset_t *set, int sig) { if (sig < 1 || sig >= NSIG) { errno = EINVAL; return -1; } return (*set >> sig) & 1; }

int sigaction(int sig, const struct sigaction *act, struct sigaction *old)
{
    struct sigaction a;
    if (sig < 1 || sig >= NSIG || ((sig == SIGKILL || sig == SIGSTOP) && act)) {
        errno = EINVAL;
        return -1;
    }
    if (!__v32_have_kernel()) {
        if (old) {
            memset(old, 0, sizeof *old);
            old->sa_handler = handlers[sig];
        }
        if (act)
            handlers[sig] = act->sa_handler;
        return 0;
    }
    if (act) {
        a = *act;
        a.sa_restorer = __v32_sigreturn;
        act = &a;
    }
    return CALL(EINVAL, SYS_sigaction, sig, act, old);
}

sighandler_t signal(int sig, sighandler_t handler)
{
    struct sigaction act, old;
    memset(&act, 0, sizeof act);
    act.sa_handler = handler;
    act.sa_flags = SA_RESTART;
    if (sigaction(sig, &act, &old) < 0)
        return SIG_ERR;
    return old.sa_handler;
}

int sigprocmask(int how, const sigset_t *set, sigset_t *old)
{
    static sigset_t mask;
    if (!__v32_have_kernel()) {
        if (old)
            *old = mask;
        if (set) {
            if (how == SIG_BLOCK) mask |= *set;
            else if (how == SIG_UNBLOCK) mask &= ~*set;
            else mask = *set;
        }
        return 0;
    }
    return CALL(EINVAL, SYS_sigprocmask, how, set, old);
}

int sigpending(sigset_t *set) { if (!__v32_have_kernel()) { *set = 0; return 0; } return CALL(EFAULT, SYS_sigpending, set, 0, 0); }
int sigsuspend(const sigset_t *mask) { NOKERNEL(-1); CALL(EINTR, SYS_sigsuspend, mask, 0, 0); errno = EINTR; return -1; }

int raise(int sig)
{
    sighandler_t h;
    if (sig < 1 || sig >= NSIG) {
        errno = EINVAL;
        return -1;
    }
    if (__v32_have_kernel())
        return CALL(ESRCH, SYS_kill, SYS(SYS_getpid, 0, 0, 0), sig, 0);
    h = handlers[sig];
    if (h == SIG_IGN)
        return 0;
    if (h != SIG_DFL) {
        h(sig);
        return 0;
    }
    if (sig == SIGCHLD || sig == SIGCONT || sig == SIGWINCH)
        return 0;
    exit(128 + sig);
    return 0;
}

int kill(pid_t pid, int sig)
{
    if (!__v32_have_kernel()) {
        if (pid == 1 || pid == 0)
            return raise(sig);
        errno = ESRCH;
        return -1;
    }
    return CALL(ESRCH, SYS_kill, pid, sig, 0);
}

char *strsignal(int sig)
{
    static char other[24];
    switch (sig) {
    case SIGHUP: return "Hangup";
    case SIGINT: return "Interrupt";
    case SIGQUIT: return "Quit";
    case SIGILL: return "Illegal instruction";
    case SIGTRAP: return "Trace/breakpoint trap";
    case SIGABRT: return "Aborted";
    case SIGBUS: return "Bus error";
    case SIGFPE: return "Floating point exception";
    case SIGKILL: return "Killed";
    case SIGUSR1: return "User defined signal 1";
    case SIGSEGV: return "Segmentation fault";
    case SIGUSR2: return "User defined signal 2";
    case SIGPIPE: return "Broken pipe";
    case SIGALRM: return "Alarm clock";
    case SIGIO: return "I/O possible";
    case SIGTERM: return "Terminated";
    case SIGCHLD: return "Child exited";
    case SIGCONT: return "Continued";
    case SIGSTOP: return "Stopped (signal)";
    case SIGTSTP: return "Stopped";
    case SIGTTIN: return "Stopped (tty input)";
    case SIGTTOU: return "Stopped (tty output)";
    case SIGWINCH: return "Window changed";
    }
    snprintf(other, sizeof other, "Unknown signal %d", sig);
    return other;
}

void psignal(int sig, const char *s)
{
    if (s && *s)
        fprintf(stderr, "%s: ", s);
    fprintf(stderr, "%s\n", strsignal(sig));
}

/* ------------------------------------------------------------ terminals */

int tcgetattr(int fd, struct termios *t) { NOKERNEL(-1); return CALL(ENOTTY, SYS_ioctl, fd, 0x5401, t); }

int tcsetattr(int fd, int when, const struct termios *t)
{
    NOKERNEL(-1);
    return CALL(ENOTTY, SYS_ioctl, fd, when == TCSANOW ? 0x5402 : when == TCSADRAIN ? 0x5403 : 0x5404, t);
}

int tcflush(int fd, int queue) { NOKERNEL(-1); return CALL(ENOTTY, SYS_ioctl, fd, 0x540B, queue); }
int tcdrain(int fd) { (void)fd; return 0; }
int tcflow(int fd, int action) { (void)fd; (void)action; return 0; }
int tcsendbreak(int fd, int duration) { (void)fd; (void)duration; return 0; }
speed_t cfgetispeed(const struct termios *t) { return t->c_ispeed; }
speed_t cfgetospeed(const struct termios *t) { return t->c_ospeed; }
int cfsetispeed(struct termios *t, speed_t speed) { t->c_ispeed = speed; return 0; }
int cfsetospeed(struct termios *t, speed_t speed) { t->c_ospeed = speed; return 0; }

void cfmakeraw(struct termios *t)
{
    t->c_iflag &= ~(IGNBRK | BRKINT | PARMRK | ISTRIP | INLCR | IGNCR | ICRNL | IXON);
    t->c_oflag &= ~OPOST;
    t->c_lflag &= ~(ECHO | ECHONL | ICANON | ISIG | IEXTEN);
    t->c_cflag &= ~(CSIZE | PARENB);
    t->c_cflag |= CS8;
    t->c_cc[VMIN] = 1;
    t->c_cc[VTIME] = 0;
}

/* ------------------------------------------------------------ sockets (the threads are in pthread.c) */

#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>

int h_errno;

int socket(int d, int t, int p) { NOKERNEL(-1); return CALL(EINVAL, SYS_socket, d, t, p); }
int bind(int fd, const struct sockaddr *a, socklen_t n) { NOKERNEL(-1); return CALL(EBADF, SYS_bind, fd, (int)a, (int)n); }
int listen(int fd, int backlog) { NOKERNEL(-1); return CALL(EBADF, SYS_listen, fd, backlog, 0); }
int accept(int fd, struct sockaddr *a, socklen_t *n) { NOKERNEL(-1); return CALL(EBADF, SYS_accept, fd, (int)a, (int)n); }
int connect(int fd, const struct sockaddr *a, socklen_t n) { NOKERNEL(-1); return CALL(EBADF, SYS_connect, fd, (int)a, (int)n); }
int shutdown(int fd, int how) { NOKERNEL(-1); return CALL(EBADF, SYS_shutdown, fd, how, 0); }
int getsockname(int fd, struct sockaddr *a, socklen_t *n) { NOKERNEL(-1); return CALL(EBADF, SYS_getsockname, fd, (int)a, (int)n); }
int getpeername(int fd, struct sockaddr *a, socklen_t *n) { NOKERNEL(-1); return CALL(EBADF, SYS_getpeername, fd, (int)a, (int)n); }

/* The calls with more than three arguments pass the address of a block of words (every length is a word count). */
ssize_t sendto(int fd, const void *buf, size_t n, int flags, const struct sockaddr *a, socklen_t len)
{
    int b[6] = { fd, (int)buf, (int)n, flags, (int)a, (int)len };
    NOKERNEL(-1);
    return CALL(EBADF, SYS_sendto, (int)b, 0, 0);
}

ssize_t recvfrom(int fd, void *buf, size_t n, int flags, struct sockaddr *a, socklen_t *len)
{
    int b[6] = { fd, (int)buf, (int)n, flags, (int)a, (int)len };
    NOKERNEL(-1);
    return CALL(EBADF, SYS_recvfrom, (int)b, 0, 0);
}

int setsockopt(int fd, int level, int name, const void *v, socklen_t len)
{
    int b[5] = { fd, level, name, (int)v, (int)len };
    NOKERNEL(-1);
    return CALL(EBADF, SYS_setsockopt, (int)b, 0, 0);
}

int getsockopt(int fd, int level, int name, void *v, socklen_t *len)
{
    int b[5] = { fd, level, name, (int)v, (int)len };
    NOKERNEL(-1);
    return CALL(EBADF, SYS_getsockopt, (int)b, 0, 0);
}

ssize_t send(int fd, const void *buf, size_t n, int flags) { return sendto(fd, buf, n, flags, NULL, 0); }
ssize_t recv(int fd, void *buf, size_t n, int flags) { return recvfrom(fd, buf, n, flags, NULL, NULL); }

int socketpair(int d, int t, int p, int sv[2])
{
    NOKERNEL(-1);
    if (p != 0) {
        errno = EPROTONOSUPPORT;
        return -1;
    }
    return CALL(EINVAL, SYS_socketpair, d, t, (int)sv);
}

/* One line of /etc/hosts is "address name [alias ...]"; '#' starts a comment.  The result is static, and a struct in_addr is one
 * word here, so h_length is 1 and the book's bcopy of h_length words copies exactly the address. */
static int hosts_lookup(const char *name, struct in_addr *addr, char *first, size_t firstn)
{
    char line[256], *tok, *save, *p;
    FILE *f = fopen("/etc/hosts", "r");
    int found = 0;
    if (!f)
        return 0;
    while (!found && fgets(line, sizeof line, f)) {
        p = strchr(line, '#');
        if (p)
            *p = 0;
        tok = strtok_r(line, " \t\r\n", &save);
        if (!tok || !inet_aton(tok, addr))
            continue;
        first[0] = 0;
        while ((tok = strtok_r(NULL, " \t\r\n", &save)) != NULL) {
            if (!first[0]) {
                strncpy(first, tok, firstn - 1);
                first[firstn - 1] = 0;
            }
            if (strcasecmp(tok, name) == 0)
                found = 1;
        }
    }
    fclose(f);
    return found;
}

struct hostent *gethostbyname(const char *name)
{
    static struct hostent he;
    static struct in_addr addr;
    static char *aliases[1], *addrs[2], hname[64];
    if (hosts_lookup(name, &addr, hname, sizeof hname))
        he.h_name = hname;
    else if (inet_aton(name, &addr)) {
        strncpy(hname, name, sizeof hname - 1);
        hname[sizeof hname - 1] = 0;
        he.h_name = hname;
    } else {
        h_errno = HOST_NOT_FOUND;
        return NULL;
    }
    aliases[0] = NULL;
    addrs[0] = (char *)&addr;
    addrs[1] = NULL;
    he.h_aliases = aliases;
    he.h_addrtype = AF_INET;
    he.h_length = sizeof(struct in_addr);
    he.h_addr_list = addrs;
    return &he;
}

struct servent *getservbyname(const char *name, const char *proto) { (void)name; (void)proto; return NULL; }

in_addr_t inet_addr(const char *s)
{
    unsigned a, b, c, d;
    if (sscanf(s, "%u.%u.%u.%u", &a, &b, &c, &d) != 4 || a > 255 || b > 255 || c > 255 || d > 255)
        return (in_addr_t)-1;
    return (a << 24) | (b << 16) | (c << 8) | d;
}

int inet_aton(const char *s, struct in_addr *addr)
{
    in_addr_t a = inet_addr(s);
    if (a == (in_addr_t)-1 && strcmp(s, "255.255.255.255") != 0)
        return 0;
    addr->s_addr = a;
    return 1;
}

char *inet_ntoa(struct in_addr a)
{
    static char buf[20];
    snprintf(buf, sizeof buf, "%u.%u.%u.%u", (a.s_addr >> 24) & 255, (a.s_addr >> 16) & 255, (a.s_addr >> 8) & 255, a.s_addr & 255);
    return buf;
}
