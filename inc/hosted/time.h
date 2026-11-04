#ifndef _V32CC_HOSTED_TIME_H
#define _V32CC_HOSTED_TIME_H
#include <stddef.h>

typedef int time_t;                     /* seconds since 1970-01-01 (the console clock gives year, day of year, second of day) */
typedef int clock_t;
#define CLOCKS_PER_SEC 60               /* clock() counts frames */

struct tm {
    int tm_sec, tm_min, tm_hour, tm_mday, tm_mon, tm_year, tm_wday, tm_yday, tm_isdst;
};

struct timespec {
    time_t tv_sec;
    int tv_nsec;
};
#define CLOCK_REALTIME  0
#define CLOCK_MONOTONIC 1
#define TIME_UTC 1

/* the console's own clock and frame timing (the stock <time.h> of Vircon32 has these names too) */
int get_cycle_counter(void);
int get_frame_counter(void);
int get_date(void);
int get_time(void);
void end_frame(void);

time_t time(time_t *t);
clock_t clock(void);
double difftime(time_t a, time_t b);
struct tm *gmtime(const time_t *t);
struct tm *localtime(const time_t *t);
time_t mktime(struct tm *tm);
time_t timegm(struct tm *tm);
struct tm *gmtime_r(const time_t *t, struct tm *out);
struct tm *localtime_r(const time_t *t, struct tm *out);
char *asctime(const struct tm *tm);
char *asctime_r(const struct tm *tm, char *buf);
char *ctime(const time_t *t);
char *ctime_r(const time_t *t, char *buf);
size_t strftime(char *s, size_t max, const char *fmt, const struct tm *tm);
void tzset(void);
extern int daylight;
extern long timezone;
extern char *tzname[2];
int clock_gettime(int clock_id, struct timespec *ts);
int timespec_get(struct timespec *ts, int base);       /* TIME_UTC only; the fraction has 1/60 s resolution */
int nanosleep(const struct timespec *req, struct timespec *rem);

#endif
