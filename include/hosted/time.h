#ifndef _V32CC_HOSTED_TIME_H
#define _V32CC_HOSTED_TIME_H
#include <stddef.h>

typedef int time_t;                     /* seconds since 1970-01-01 (the console clock gives year, day of year, second of day) */
typedef int clock_t;
#define CLOCKS_PER_SEC 60               /* clock() counts frames */

struct tm {
    int tm_sec, tm_min, tm_hour, tm_mday, tm_mon, tm_year, tm_wday, tm_yday, tm_isdst;
};

time_t time(time_t *t);
clock_t clock(void);
double difftime(time_t a, time_t b);
struct tm *gmtime(const time_t *t);
struct tm *localtime(const time_t *t);
time_t mktime(struct tm *tm);

#endif
