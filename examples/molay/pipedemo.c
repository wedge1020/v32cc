/* pipedemo.c -- pipes: a child writes, the parent reads; then who | sort with dup2; then popen. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>

#define oops(m, x) { perror(m); exit(x); }

int main(void)
{
    int pipefd[2], len, i;
    char buf[100];
    FILE *fp;
    int pid;

    if (pipe(pipefd) == -1)
        oops("cannot get a pipe", 1);
    switch (fork()) {
    case -1:
        oops("cannot fork", 2);
    case 0:
        close(pipefd[0]);
        for (i = 0; i < 3; i++) {
            write(pipefd[1], "Want a cookie?\n", 15);
            sleep(1);
        }
        _exit(0);
    default:
        close(pipefd[1]);
        while ((len = read(pipefd[0], buf, 100)) > 0)
            write(1, buf, len);
        wait(NULL);
    }

    if (pipe(pipefd) == -1)
        oops("pipe", 1);
    if ((pid = fork()) == -1)
        oops("fork", 2);
    if (pid == 0) {
        close(pipefd[0]);
        dup2(pipefd[1], 1);
        close(pipefd[1]);
        execlp("who", "who", (char *)NULL);
        oops("who", 3);
    }
    close(pipefd[1]);
    dup2(pipefd[0], 0);
    close(pipefd[0]);
    execlp("sort", "sort", (char *)NULL);
    oops("sort", 4);
    fp = popen("ls", "r");
    while (fgets(buf, 100, fp))
        fputs(buf, stdout);
    pclose(fp);
    return 0;
}
