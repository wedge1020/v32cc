/* time.c -- <time.h>.  The console clock gives the year, the day of the year and the second of the day. */
#include <time.h>
#include <stdio.h>
#include <string.h>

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

int __v32_have_kernel(void);
int __v32_syscall(int n, int a, int b, int c);

time_t time(time_t *t)
{
    int date;
    time_t v;
    if (__v32_have_kernel() && (v = __v32_syscall(38, 0, 0, 0)) >= 0) {       /* SYS_time */
        if (t)
            *t = v;
        return v;
    }
    date = port_date();
    v = (days_from_civil(date >> 16, 1, 1) + (date & 0xFFFF)) * 86400 + port_time();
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

struct tm *gmtime_r(const time_t *t, struct tm *out)
{
    *out = *gmtime(t);
    return out;
}

struct tm *localtime_r(const time_t *t, struct tm *out) { return gmtime_r(t, out); }
time_t timegm(struct tm *tm) { return mktime(tm); }
void tzset(void) {}
int daylight;
long timezone;
char *tzname[2] = { "UTC", "UTC" };

static const char *day_name[7] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };
static const char *month_name[12] = { "January", "February", "March", "April", "May", "June", "July", "August",
                                      "September", "October", "November", "December" };

char *asctime_r(const struct tm *tm, char *buf)
{
    /* "Sun Sep 16 01:03:52 1973\n" */
    snprintf(buf, 26, "%.3s %.3s%3d %02d:%02d:%02d %d\n", day_name[(tm->tm_wday % 7 + 7) % 7], month_name[(tm->tm_mon % 12 + 12) % 12],
             tm->tm_mday, tm->tm_hour, tm->tm_min, tm->tm_sec, 1900 + tm->tm_year);
    return buf;
}

char *asctime(const struct tm *tm)
{
    static char buf[32];
    return asctime_r(tm, buf);
}

char *ctime_r(const time_t *t, char *buf)
{
    struct tm tm;
    localtime_r(t, &tm);
    return asctime_r(&tm, buf);
}

char *ctime(const time_t *t)
{
    static char buf[32];
    return ctime_r(t, buf);
}

static size_t put(char *s, size_t max, size_t n, const char *text)
{
    while (*text && n + 1 < max)
        s[n++] = *text++;
    return n;
}

size_t strftime(char *s, size_t max, const char *fmt, const struct tm *tm)
{
    size_t n = 0;
    char tmp[64];
    const char *p;
    if (max == 0)
        return 0;
    for (p = fmt; *p; p++) {
        const char *text = tmp;
        if (*p != '%') {
            if (n + 1 >= max)
                return 0;
            s[n++] = *p;
            continue;
        }
        p++;
        if (*p == 'E' || *p == 'O')
            p++;
        switch (*p) {
        case 'a': snprintf(tmp, sizeof tmp, "%.3s", day_name[tm->tm_wday % 7]); break;
        case 'A': text = day_name[tm->tm_wday % 7]; break;
        case 'b': case 'h': snprintf(tmp, sizeof tmp, "%.3s", month_name[tm->tm_mon % 12]); break;
        case 'B': text = month_name[tm->tm_mon % 12]; break;
        case 'c': snprintf(tmp, sizeof tmp, "%.3s %.3s%3d %02d:%02d:%02d %d", day_name[tm->tm_wday % 7], month_name[tm->tm_mon % 12],
                           tm->tm_mday, tm->tm_hour, tm->tm_min, tm->tm_sec, 1900 + tm->tm_year); break;
        case 'C': snprintf(tmp, sizeof tmp, "%02d", (1900 + tm->tm_year) / 100); break;
        case 'd': snprintf(tmp, sizeof tmp, "%02d", tm->tm_mday); break;
        case 'D': snprintf(tmp, sizeof tmp, "%02d/%02d/%02d", tm->tm_mon + 1, tm->tm_mday, tm->tm_year % 100); break;
        case 'e': snprintf(tmp, sizeof tmp, "%2d", tm->tm_mday); break;
        case 'F': snprintf(tmp, sizeof tmp, "%d-%02d-%02d", 1900 + tm->tm_year, tm->tm_mon + 1, tm->tm_mday); break;
        case 'H': snprintf(tmp, sizeof tmp, "%02d", tm->tm_hour); break;
        case 'I': snprintf(tmp, sizeof tmp, "%02d", tm->tm_hour % 12 ? tm->tm_hour % 12 : 12); break;
        case 'j': snprintf(tmp, sizeof tmp, "%03d", tm->tm_yday + 1); break;
        case 'k': snprintf(tmp, sizeof tmp, "%2d", tm->tm_hour); break;
        case 'l': snprintf(tmp, sizeof tmp, "%2d", tm->tm_hour % 12 ? tm->tm_hour % 12 : 12); break;
        case 'm': snprintf(tmp, sizeof tmp, "%02d", tm->tm_mon + 1); break;
        case 'M': snprintf(tmp, sizeof tmp, "%02d", tm->tm_min); break;
        case 'n': text = "\n"; break;
        case 'p': text = tm->tm_hour < 12 ? "AM" : "PM"; break;
        case 'P': text = tm->tm_hour < 12 ? "am" : "pm"; break;
        case 'r': snprintf(tmp, sizeof tmp, "%02d:%02d:%02d %s", tm->tm_hour % 12 ? tm->tm_hour % 12 : 12, tm->tm_min, tm->tm_sec,
                           tm->tm_hour < 12 ? "AM" : "PM"); break;
        case 'R': snprintf(tmp, sizeof tmp, "%02d:%02d", tm->tm_hour, tm->tm_min); break;
        case 's': snprintf(tmp, sizeof tmp, "%d", (int)mktime((struct tm *)tm)); break;
        case 'S': snprintf(tmp, sizeof tmp, "%02d", tm->tm_sec); break;
        case 't': text = "\t"; break;
        case 'T': case 'X': snprintf(tmp, sizeof tmp, "%02d:%02d:%02d", tm->tm_hour, tm->tm_min, tm->tm_sec); break;
        case 'u': snprintf(tmp, sizeof tmp, "%d", tm->tm_wday ? tm->tm_wday : 7); break;
        case 'w': snprintf(tmp, sizeof tmp, "%d", tm->tm_wday); break;
        case 'x': snprintf(tmp, sizeof tmp, "%02d/%02d/%02d", tm->tm_mon + 1, tm->tm_mday, tm->tm_year % 100); break;
        case 'y': snprintf(tmp, sizeof tmp, "%02d", tm->tm_year % 100); break;
        case 'Y': snprintf(tmp, sizeof tmp, "%d", 1900 + tm->tm_year); break;
        case 'z': text = "+0000"; break;
        case 'Z': text = "UTC"; break;
        case '%': text = "%"; break;
        case 0: s[n] = 0; return n;
        default: snprintf(tmp, sizeof tmp, "%%%c", *p); break;
        }
        {
            size_t before = n;
            n = put(s, max, n, text);
            if (n - before < strlen(text))
                return 0;
        }
    }
    s[n] = 0;
    return n;
}

int clock_gettime(int clock_id, struct timespec *ts)
{
    (void)clock_id;
    ts->tv_sec = time(NULL);
    ts->tv_nsec = (clock() % 60) * (1000000000 / 60);
    return 0;
}

/* C11: only TIME_UTC.  Whole seconds from time(), the fraction from the frame counter (1/60 s steps, not synchronised with time()) */
int timespec_get(struct timespec *ts, int base)
{
    if (base != TIME_UTC)
        return 0;
    clock_gettime(CLOCK_REALTIME, ts);
    return base;
}

int nanosleep(const struct timespec *req, struct timespec *rem)
{
    extern int usleep(int);
    if (rem) {
        rem->tv_sec = 0;
        rem->tv_nsec = 0;
    }
    return usleep((int)(req->tv_sec * 1000000 + req->tv_nsec / 1000));
}

/* the stock Vircon32 timing functions */
int get_cycle_counter(void)
{
    asm { "in R0, TIM_CycleCounter" }
}

int get_frame_counter(void) { return port_frames(); }
int get_date(void) { return port_date(); }
int get_time(void) { return port_time(); }

void end_frame(void)
{
    asm { "wait" }
}
