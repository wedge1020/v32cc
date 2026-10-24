/* bounce.c -- a bouncing message: curses for the screen, a timer for the motion, the keyboard for speed. */
#include <stdio.h>
#include <stdlib.h>
#include <curses.h>
#include <signal.h>
#include <sys/time.h>
#include <unistd.h>

#define MESSAGE "hello"
#define BLANK   "     "

static int row = 10, col = 0, dir = 1, delay = 200, done = 0;

void move_msg(int signum)
{
    signal(SIGALRM, move_msg);
    move(row, col);
    addstr(BLANK);
    col += dir;
    move(row, col);
    addstr(MESSAGE);
    refresh();
    if (dir == -1 && col <= 0)
        dir = 1;
    else if (dir == 1 && col + (int)sizeof(MESSAGE) >= COLS)
        dir = -1;
}

static int set_ticker(int n_msecs)
{
    struct itimerval timeset;
    timeset.it_interval.tv_sec = n_msecs / 1000;
    timeset.it_interval.tv_usec = (n_msecs % 1000) * 1000L;
    timeset.it_value = timeset.it_interval;
    return setitimer(ITIMER_REAL, &timeset, NULL);
}

int main(void)
{
    int c;

    initscr();
    crmode();
    noecho();
    clear();
    mvaddstr(row, col, MESSAGE);
    signal(SIGALRM, move_msg);
    set_ticker(delay);
    while (!done) {
        c = getch();
        if (c == 'Q')
            done = 1;
        if (c == ' ')
            dir = -dir;
        if (c == 'f' && delay > 2)
            set_ticker(delay /= 2);
        if (c == 's')
            set_ticker(delay *= 2);
    }
    endwin();
    return 0;
}
