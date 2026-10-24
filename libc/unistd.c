/* unistd.c -- <unistd.h>, <sys/stat.h> and <signal.h>: what a console can offer of them. */
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <sys/stat.h>
#include <signal.h>
#include <vircon32/time.h>

int __v32_file_size(const char *path);

static char *no_environment[1];
char **environ = no_environment;

int stat(const char *path, struct stat *st)
{
    int size = __v32_file_size(path);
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

int unlink(const char *path) { return remove(path); }
int access(const char *path, int mode) { (void)mode; return __v32_file_size(path) < 0 ? (errno = ENOENT, -1) : 0; }
int isatty(int fd) { return fd >= 0 && fd <= 2; }
pid_t getpid(void) { return 1; }
uid_t getuid(void) { return 0; }
gid_t getgid(void) { return 0; }
uid_t geteuid(void) { return 0; }

void sleep_frames(int frames)
{
    while (frames-- > 0)
        end_frame();
}

__sighandler_t signal(int sig, __sighandler_t handler)
{
    (void)sig;
    (void)handler;
    return SIG_DFL;
}

int raise(int sig)
{
    (void)sig;
    return 0;
}
