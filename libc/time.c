/* time.c -- <time.h>.  The console clock gives the year, the day of the year and the second of the day. */
#include <time.h>

static int port_date(void)
{
    asm
    {
        "in R0, TIM_CurrentDate"
    }
}

static int port_time(void)
{
    asm
    {
        "in R0, TIM_CurrentTime"
    }
}

static int port_frames(void)
{
    asm
    {
        "in R0, TIM_FrameCounter"
    }
}

/* days since 1970-01-01 of a civil date (proleptic Gregorian) */
static int days_from_civil(int y, int m, int d)
{
    int era, yoe, doy, doe;
    y -= m <= 2;
    era = (y >= 0 ? y : y - 399) / 400;
    yoe = y - era * 400;
    doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

static void civil_from_days(int z, int *y, int *m, int *d)
{
    int era, doe, yoe, doy, mp;
    z += 719468;
    era = (z >= 0 ? z : z - 146096) / 146097;
    doe = z - era * 146097;
    yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    *y = yoe + era * 400;
    doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    mp = (5 * doy + 2) / 153;
    *d = doy - (153 * mp + 2) / 5 + 1;
    *m = mp + (mp < 10 ? 3 : -9);
    *y += *m <= 2;
}

time_t time(time_t *t)
{
    int date = port_date();
    time_t v = (days_from_civil(date >> 16, 1, 1) + (date & 0xFFFF)) * 86400 + port_time();
    if (t)
        *t = v;
    return v;
}

clock_t clock(void)
{
    return port_frames();
}

double difftime(time_t a, time_t b)
{
    return (double)(a - b);
}

static struct tm result;

struct tm *gmtime(const time_t *tp)
{
    time_t t = *tp;
    int days = t >= 0 ? t / 86400 : -((-t + 86399) / 86400);
    int secs = t - days * 86400;
    int y, m, d;
    civil_from_days(days, &y, &m, &d);
    result.tm_sec = secs % 60;
    result.tm_min = (secs / 60) % 60;
    result.tm_hour = secs / 3600;
    result.tm_mday = d;
    result.tm_mon = m - 1;
    result.tm_year = y - 1900;
    result.tm_wday = ((days % 7) + 11) % 7;            /* 1970-01-01 was a Thursday */
    result.tm_yday = days - days_from_civil(y, 1, 1);
    result.tm_isdst = 0;
    return &result;
}

struct tm *localtime(const time_t *t)
{
    return gmtime(t);
}

time_t mktime(struct tm *tm)
{
    int y = tm->tm_year + 1900 + tm->tm_mon / 12;
    int m = tm->tm_mon % 12;
    if (m < 0) {
        m += 12;
        y--;
    }
    return (days_from_civil(y, m + 1, 1) + tm->tm_mday - 1) * 86400 + tm->tm_hour * 3600 + tm->tm_min * 60 + tm->tm_sec;
}
