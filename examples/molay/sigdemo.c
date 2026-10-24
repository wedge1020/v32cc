/* sigdemo.c -- signal handling with sigaction: blocking, handlers, pause, and a signal sent to ourselves. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>

#define INPUTLEN 100

static volatile int got;

void inthandler(int s)
{
    printf(" Received signal %d .. waiting\n", s);
    got++;
    sleep(1);
    printf(" Leaving inthandler\n");
}

void quithandler(int s)
{
    printf(" Received signal %d .. waiting\n", s);
    got++;
}

int main(void)
{
    struct sigaction newhandler;
    sigset_t blocked;
    char x[INPUTLEN];

    newhandler.sa_handler = inthandler;
    newhandler.sa_flags = SA_RESTART | SA_RESETHAND;
    sigemptyset(&blocked);
    sigaddset(&blocked, SIGQUIT);
    newhandler.sa_mask = blocked;

    if (sigaction(SIGINT, &newhandler, NULL) == -1)
        perror("sigaction");
    else
        while (1) {
            if (fgets(x, INPUTLEN, stdin) == NULL)
                break;
            printf("input: %s", x);
            if (got > 2)
                break;
            kill(getpid(), SIGINT);
            pause();
        }
    sigprocmask(SIG_BLOCK, &blocked, NULL);
    signal(SIGQUIT, quithandler);
    raise(SIGQUIT);
    return 0;
}
