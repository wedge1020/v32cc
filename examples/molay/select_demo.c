/* select_demo.c -- wait for input on a descriptor with a time-out: select/FD_SET, and poll. */
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/time.h>
#include <sys/select.h>
#include <poll.h>
#include <sys/ioctl.h>

int main(void)
{
    fd_set readfds;
    struct timeval timeout;
    struct pollfd pfd;
    struct winsize wbuf;
    char buf[80];
    int n;

    FD_ZERO(&readfds);
    FD_SET(0, &readfds);
    timeout.tv_sec = 2;
    timeout.tv_usec = 0;
    n = select(1, &readfds, NULL, NULL, &timeout);
    if (n > 0 && FD_ISSET(0, &readfds))
        printf("input ready: %d\n", (int)read(0, buf, 80));
    pfd.fd = 0;
    pfd.events = POLLIN;
    printf("poll: %d\n", poll(&pfd, 1, 1000));
    if (ioctl(1, TIOCGWINSZ, &wbuf) != -1)
        printf("%d rows, %d cols\n", wbuf.ws_row, wbuf.ws_col);
    return 0;
}
