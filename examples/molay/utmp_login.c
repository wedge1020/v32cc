/* utmp_login.c -- what login does: add a USER_PROCESS record with pututline. */
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <utmp.h>
#include <time.h>
#include <sys/time.h>

int main(int ac, char *av[])
{
    struct utmp rec;
    struct timeval now;

    memset(&rec, 0, sizeof rec);
    rec.ut_type = USER_PROCESS;
    rec.ut_pid = getpid();
    strncpy(rec.ut_user, ac > 1 ? av[1] : "guest", UT_NAMESIZE);
    strncpy(rec.ut_line, "console", UT_LINESIZE);
    strncpy(rec.ut_id, "c0", 4);
    gettimeofday(&now, NULL);
    rec.ut_time = now.tv_sec;
    setutent();
    if (pututline(&rec) == NULL)
        perror("pututline");
    endutent();
    return 0;
}
