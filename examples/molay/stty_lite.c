/* stty_lite.c -- show a few terminal modes and switch echo off and on: tcgetattr/tcsetattr. */
#include <stdio.h>
#include <stdlib.h>
#include <termios.h>
#include <unistd.h>

struct flaginfo { int fl_value; char *fl_name; };

struct flaginfo input_flags[] = {
    { IGNBRK, "Ignore break condition" },
    { ICRNL, "Map CR to NL on input" },
    { IXON, "Enable start/stop output control" },
    { 0, NULL }
};

struct flaginfo local_flags[] = {
    { ISIG, "Enable signals" },
    { ICANON, "Canonical input (erase and kill)" },
    { ECHO, "Enable echo" },
    { 0, NULL }
};

void showbaud(int thespeed)
{
    printf("the baud rate is ");
    switch (thespeed) {
    case B300: printf("300\n"); break;
    case B1200: printf("1200\n"); break;
    case B9600: printf("9600\n"); break;
    default: printf("Fast\n"); break;
    }
}

void show_flagset(int thevalue, struct flaginfo thebitnames[])
{
    int i;
    for (i = 0; thebitnames[i].fl_value; i++) {
        printf("  %s is ", thebitnames[i].fl_name);
        if (thevalue & thebitnames[i].fl_value)
            printf("ON\n");
        else
            printf("OFF\n");
    }
}

int main(int ac, char *av[])
{
    struct termios ttyinfo;

    if (tcgetattr(0, &ttyinfo) == -1) {
        perror("cannot get params about stdin");
        exit(1);
    }
    showbaud(cfgetospeed(&ttyinfo));
    printf("The erase character is ascii %d, Ctrl-%c\n", ttyinfo.c_cc[VERASE], ttyinfo.c_cc[VERASE] - 1 + 'A');
    printf("The line kill character is ascii %d, Ctrl-%c\n", ttyinfo.c_cc[VKILL], ttyinfo.c_cc[VKILL] - 1 + 'A');
    show_flagset(ttyinfo.c_iflag, input_flags);
    show_flagset(ttyinfo.c_lflag, local_flags);
    if (ac > 1) {
        if (av[1][0] == 'e')
            ttyinfo.c_lflag |= ECHO;
        else
            ttyinfo.c_lflag &= ~ECHO;
        if (tcsetattr(0, TCSANOW, &ttyinfo) == -1) {
            perror("tcsetattr");
            exit(1);
        }
    }
    return 0;
}
