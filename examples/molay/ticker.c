/* ticker.c -- an interval timer: setitimer delivers SIGALRM, the handler counts down. */
#include <stdio.h>
#include <stdlib.h>
#include <signal.h>
#include <sys/time.h>
#include <unistd.h>

static volatile int countdown = 5;

void countdown_handler(int signum)
{
    printf("%d ..", countdown);
    fflush(stdout);
    if (countdown-- <= 0) {
        printf("DONE!\n");
        exit(0);
    }
}

int set_ticker(int n_msecs)
{
    struct itimerval new_timeset;
    long n_sec, n_usecs;

    n_sec = n_msecs / 1000;
    n_usecs = (n_msecs % 1000) * 1000L;
    new_timeset.it_interval.tv_sec = n_sec;
    new_timeset.it_interval.tv_usec = n_usecs;
    new_timeset.it_value.tv_sec = n_sec;
    new_timeset.it_value.tv_usec = n_usecs;
    return setitimer(ITIMER_REAL, &new_timeset, NULL);
}

int main(void)
{
    signal(SIGALRM, countdown_handler);
    if (set_ticker(500) == -1)
        perror("set_ticker");
    else
        while (1)
            pause();
    return 0;
}
