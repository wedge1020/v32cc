/* HOSTED -- the POSIX calls with no kernel underneath: write/read go to the stdout/stdin hooks, signals stay in the program,
 * files are the memory files, the rest fail with ENOSYS */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <termios.h>
#include "check.h"

static char out[100];
static int out_len;
static void put(int c) { if (out_len < 99) out[out_len++] = (char)c; }
static const char *in = "typed\n";
static int get(void) { return *in ? *in++ : EOF; }

static int hits, last;
static void handler(int sig) { hits++; last = sig; }

int main(void)
{
    char buf[20];
    struct stat st;
    sigset_t set, old;
    struct sigaction sa;
    int fds[2];
    FILE *f;

    v32_set_stdout(put);
    v32_set_stdin(get);
    CHECK(write(1, "hi\n", 3) == 3 && out_len == 3 && out[0] == 'h');
    CHECK(write(5, "x", 1) == -1 && errno == EBADF);
    CHECK(read(0, buf, 20) == 6 && buf[0] == 't' && buf[5] == '\n');
    CHECK(read(3, buf, 1) == -1 && errno == EBADF);
    CHECK(isatty(0) && isatty(2) && !isatty(7));

    /* signals: raise calls the handler in this program */
    CHECK(signal(SIGUSR1, handler) == SIG_DFL);
    CHECK(raise(SIGUSR1) == 0 && hits == 1 && last == SIGUSR1);
    CHECK(signal(SIGUSR1, SIG_IGN) == handler);
    CHECK(raise(SIGUSR1) == 0 && hits == 1);
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = handler;
    CHECK(sigaction(SIGINT, &sa, NULL) == 0 && kill(getpid(), SIGINT) == 0 && hits == 2 && last == SIGINT);
    CHECK(kill(99, SIGINT) == -1 && errno == ESRCH);
    sigemptyset(&set);
    sigaddset(&set, SIGINT);
    CHECK(sigprocmask(SIG_BLOCK, &set, &old) == 0 && sigprocmask(SIG_SETMASK, &old, &set) == 0 && sigismember(&set, SIGINT) == 1);
    CHECK(raise(SIGCHLD) == 0);                                  /* ignored by default */

    /* files: the memory files */
    f = fopen("mem.txt", "w");
    fputs("12345", f);
    fclose(f);
    CHECK(stat("mem.txt", &st) == 0 && st.st_size == 5 && S_ISREG(st.st_mode));
    CHECK(access("mem.txt", F_OK) == 0 && access("nope", F_OK) == -1 && errno == ENOENT);
    CHECK(unlink("mem.txt") == 0 && stat("mem.txt", &st) == -1);

    /* what needs a kernel */
    CHECK(open("x", O_RDONLY) == -1 && errno == ENOSYS);
    CHECK(fork() == -1 && errno == ENOSYS);
    CHECK(pipe(fds) == -1 && errno == ENOSYS);
    CHECK(execl("/bin/sh", "sh", (char *)NULL) == -1 && errno == ENOSYS);
    CHECK(waitpid(-1, NULL, 0) == -1);
    CHECK(system(NULL) == 0 && system("ls") == -1);
    CHECK(popen("ls", "r") == NULL);
    CHECK(alarm(1) == 0);
    {
        struct termios t;
        CHECK(tcgetattr(0, &t) == -1 && errno == ENOSYS);
    }
    CHECK(getpid() == 1 && getuid() == 0 && getppid() == 0);
    CHECK(getcwd(buf, 20) == buf && strcmp(buf, "/") == 0);
    CHECK(sysconf(_SC_CLK_TCK) == 60);
    usleep(1000);                                                /* waits a frame or two */
    return 0;
}
