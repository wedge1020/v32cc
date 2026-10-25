#ifndef _V32CC_HOSTED_UTMP_H
#define _V32CC_HOSTED_UTMP_H
#include <sys/types.h>
#include <sys/time.h>

/* Who is logged in: records in /var/run/utmp, written by login and read by who.  Same names as Linux's <utmp.h>. */
#define UTMP_FILE     "/var/run/utmp"
#define _PATH_UTMP    UTMP_FILE
#define UT_LINESIZE   32
#define UT_NAMESIZE   32
#define UT_HOSTSIZE   256

#define EMPTY         0
#define RUN_LVL       1
#define BOOT_TIME     2
#define NEW_TIME      3
#define OLD_TIME      4
#define INIT_PROCESS  5
#define LOGIN_PROCESS 6
#define USER_PROCESS  7
#define DEAD_PROCESS  8

struct exit_status {
    int e_termination;
    int e_exit;
};

struct utmp {
    int ut_type;
    pid_t ut_pid;
    char ut_line[UT_LINESIZE];
    char ut_id[4];
    char ut_user[UT_NAMESIZE];
    char ut_host[UT_HOSTSIZE];
    struct exit_status ut_exit;
    int ut_session;
    struct timeval ut_tv;
    int ut_addr_v6[4];
};
#define ut_time ut_tv.tv_sec
#define ut_name ut_user
#define ut_addr ut_addr_v6[0]

void setutent(void);
struct utmp *getutent(void);
struct utmp *getutid(const struct utmp *u);
struct utmp *getutline(const struct utmp *u);
struct utmp *pututline(const struct utmp *u);
void endutent(void);
int utmpname(const char *file);
#endif
