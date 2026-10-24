/* who1.c -- list the users in utmp: open the file, read fixed-size records, print the ones that are logins.
 * (In the style of the book's first chapter: raw open/read/close and the time-of-day formatting.) */
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <utmp.h>
#include <time.h>

#define SHOWHOST 1

void show_time(long timeval)
{
    char *cp = ctime(&timeval);
    printf("%12.12s", cp + 4);                       /* skip the weekday, show "Mon dd hh:mm" */
}

void show_info(struct utmp *utbufp)
{
    if (utbufp->ut_type != USER_PROCESS)
        return;
    printf("%-8.8s ", utbufp->ut_name);
    printf("%-8.8s ", utbufp->ut_line);
    show_time(utbufp->ut_time);
#ifdef SHOWHOST
    if (utbufp->ut_host[0] != '\0')
        printf(" (%s)", utbufp->ut_host);
#endif
    printf("\n");
}

int main(void)
{
    struct utmp current_record;
    int utmpfd;
    int reclen = sizeof(current_record);

    if ((utmpfd = open(UTMP_FILE, O_RDONLY)) == -1) {
        perror(UTMP_FILE);
        exit(1);
    }
    while (read(utmpfd, &current_record, reclen) == reclen)
        show_info(&current_record);
    close(utmpfd);
    return 0;
}
