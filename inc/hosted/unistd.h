#ifndef _V32CC_HOSTED_UNISTD_H
#define _V32CC_HOSTED_UNISTD_H
#include <stddef.h>
#include <sys/types.h>

/* POSIX on a console.  With an operating system (v32nix) these are system calls (see <sys/syscall.h> and docs/POSIX.md);
 * without one the file calls fall back on the memory files and the memory card, and the rest fail with ENOSYS. */

#define STDIN_FILENO  0
#define STDOUT_FILENO 1
#define STDERR_FILENO 2
#define F_OK 0
#define R_OK 4
#define W_OK 2
#define X_OK 1
#ifndef SEEK_SET
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
#endif
#define F_ULOCK 0
#define F_LOCK  1
#define F_TLOCK 2
#define F_TEST  3

/* descriptors */
ssize_t read(int fd, void *buf, size_t n);
ssize_t write(int fd, const void *buf, size_t n);
int close(int fd);
off_t lseek(int fd, off_t offset, int whence);
int dup(int fd);
int dup2(int from, int to);
int pipe(int fds[2]);
int isatty(int fd);
char *ttyname(int fd);
int fsync(int fd);
int ftruncate(int fd, off_t length);
int truncate(const char *path, off_t length);
int lockf(int fd, int cmd, off_t len);

/* files and directories */
int unlink(const char *path);
int link(const char *from, const char *to);
int symlink(const char *target, const char *path);
ssize_t readlink(const char *path, char *buf, size_t n);
int rmdir(const char *path);
int chdir(const char *path);
char *getcwd(char *buf, size_t size);
int access(const char *path, int mode);
int chown(const char *path, uid_t uid, gid_t gid);

/* processes */
pid_t fork(void);
int execl(const char *path, const char *arg, ...);
int execlp(const char *file, const char *arg, ...);
int execle(const char *path, const char *arg, ...);
int execv(const char *path, char *const argv[]);
int execvp(const char *file, char *const argv[]);
int execve(const char *path, char *const argv[], char *const envp[]);
void _exit(int status);
pid_t getpid(void);
pid_t getppid(void);
pid_t getpgrp(void);
int setpgid(pid_t pid, pid_t pgid);
pid_t setsid(void);
pid_t getsid(pid_t pid);                /* the session: the pid of the process that made it with setsid (v32nix D98) */
pid_t tcgetpgrp(int fd);                /* the foreground group of the terminal (the one console: its foreground group) */
int tcsetpgrp(int fd, pid_t pgrp);
void sync(void);                        /* the volumes are made durable now (the card, the host disk); the log is already written through */
char *getpass(const char *prompt);      /* reads /dev/tty with echo off; the buffer is static, 128 characters (obsolete in POSIX, in every Unix book) */
uid_t getuid(void);
uid_t geteuid(void);
gid_t getgid(void);
gid_t getegid(void);
int setuid(uid_t uid);
int setgid(gid_t gid);
int seteuid(uid_t uid);                 /* the effective user only (v32nix D61: root, or the real, effective or saved id) */
int setegid(gid_t gid);
int getgroups(int size, gid_t list[]);  /* the supplementary groups: their number; size 0 only counts */
char *getlogin(void);
int nice(int inc);
extern char **environ;

/* time */
unsigned alarm(unsigned seconds);
int pause(void);
unsigned sleep(unsigned seconds);
int usleep(useconds_t usec);

/* options */
extern char *optarg;
extern int optind, opterr, optopt;
int getopt(int argc, char *const argv[], const char *optstring);

long sysconf(int name);
#define _SC_ARG_MAX      0
#define _SC_CLK_TCK      2
#define _SC_OPEN_MAX     4
#define _SC_PAGESIZE     30
#define _SC_NPROCESSORS_ONLN 84
#define _SC_CHILD_MAX    1
long pathconf(const char *path, int name);
#define _PC_NAME_MAX 3
#define _PC_PATH_MAX 4
#define _PC_PIPE_BUF 5

void *sbrk(int increment);
void sleep_frames(int frames);          /* not POSIX: wait for that many video frames (a console without a kernel) */

#endif
