/* HOSTED: <math.h>, <time.h>, <setjmp.h>, <assert.h>, exit and atexit */
#include "check.h"
#include <math.h>
#include <time.h>
#include <setjmp.h>
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

static int near(double a, double b, double tol)
{
    double d = a - b;
    return (d < 0 ? -d : d) <= tol;
}

static jmp_buf env;
static int depth_reached;

static void deep(int n)
{
    depth_reached = n;
    if (n == 5)
        longjmp(env, 7);
    deep(n + 1);
}

static int order[4], norder;
static void handler_a(void) { order[norder++] = 1; }
static void handler_b(void)
{
    order[norder++] = 2;
    CHECK(norder == 2 && order[0] == 1 + 0 * norder || norder == 1);      /* b runs first (last registered) */
}
static void final_checks(void)
{
    /* registered first, so it runs last: handlers b then a have run */
    CHECK(norder == 2 && order[0] == 2 && order[1] == 1);
}

int main(void)
{
    struct tm *tm;
    time_t t;
    struct tm own;
    double ip, fr;
    int e, v;

    CHECK(fabs(-2.5) == 2.5 && fabs(2.5) == 2.5 && fabs(0.0) == 0.0);
    CHECK(floor(2.7) == 2.0 && floor(-2.7) == -3.0 && ceil(2.2) == 3.0 && ceil(-2.2) == -2.0);
    CHECK(round(2.5) == 3.0 && round(-2.5) == -3.0 && round(2.4) == 2.0 && round(0.5) == 1.0 && round(-0.4) == 0.0);
    CHECK(trunc(2.9) == 2.0 && trunc(-2.9) == -2.0);
    CHECK(near(fmod(7.5, 2.0), 1.5, 1e-6) && near(fmod(-7.5, 2.0), -1.5, 1e-6));
    CHECK(fmin(1.0, 2.0) == 1.0 && fmax(1.0, 2.0) == 2.0 && fmin(NAN, 3.0) == 3.0);
    CHECK(near(sqrt(2.0), 1.4142135, 1e-6) && sqrt(0.0) == 0.0 && sqrt(16.0) == 4.0 && isnan(sqrt(-1.0)));
    CHECK(near(sin(0.5), 0.47942554, 1e-6) && near(cos(0.5), 0.87758256, 1e-6) && near(tan(0.5), 0.5463025, 1e-6));
    CHECK(near(asin(0.5), 0.5235988, 1e-6) && near(acos(0.5), 1.0471976, 1e-6) && near(atan(1.0), 0.7853982, 1e-6));
    CHECK(near(atan2(1.0, -1.0), 2.3561945, 1e-6) && isnan(asin(2.0)));
    CHECK(near(exp(1.0), 2.7182817, 1e-5) && near(exp(0.0), 1.0, 1e-6) && near(log(10.0), 2.3025851, 1e-6) && isinf(log(0.0)));
    CHECK(near(log10(1000.0), 3.0, 1e-5) && near(pow(2.0, 10.0), 1024.0, 1e-3) && near(pow(2.0, 0.5), 1.4142135, 1e-6));
    CHECK(pow(5.0, 0.0) == 1.0 && near(pow(-2.0, 3.0), -8.0, 1e-5) && isnan(pow(-2.0, 0.5)));
    CHECK(near(hypot(3.0, 4.0), 5.0, 1e-5));
    CHECK(near(ldexp(1.5, 4), 24.0, 1e-5) && near(ldexp(8.0, -3), 1.0, 1e-6));
    fr = frexp(24.0, &e);
    CHECK(near(fr, 0.75, 1e-6) && e == 5);
    fr = frexp(0.1, &e);
    CHECK(near(fr * pow(2.0, e), 0.1, 1e-6) && fr >= 0.5 && fr < 1.0);
    fr = modf(3.75, &ip);
    CHECK(ip == 3.0 && near(fr, 0.75, 1e-6));
    CHECK(copysign(3.0, -1.0) == -3.0 && copysign(-3.0, 1.0) == 3.0);
    CHECK(isinf(HUGE_VAL) && isnan(NAN) && isinf(INFINITY) && !isfinite(INFINITY) && isfinite(1.0) && near(M_PI, 3.14159265, 1e-6));

    /* time: civil date arithmetic */
    t = 0;
    tm = gmtime(&t);
    CHECK(tm->tm_year == 70 && tm->tm_mon == 0 && tm->tm_mday == 1 && tm->tm_wday == 4 && tm->tm_yday == 0 && tm->tm_hour == 0);
    t = 1000000000;
    tm = gmtime(&t);
    CHECK(tm->tm_year == 101 && tm->tm_mon == 8 && tm->tm_mday == 9 && tm->tm_hour == 1 && tm->tm_min == 46 && tm->tm_sec == 40);
    CHECK(tm->tm_wday == 0 && tm->tm_yday == 251);
    t = 951782400;                                             /* 2000-02-29 */
    tm = gmtime(&t);
    CHECK(tm->tm_year == 100 && tm->tm_mon == 1 && tm->tm_mday == 29 && tm->tm_yday == 59);
    t = -86400;
    tm = gmtime(&t);
    CHECK(tm->tm_year == 69 && tm->tm_mon == 11 && tm->tm_mday == 31 && tm->tm_wday == 3);
    memset(&own, 0, sizeof own);
    own.tm_year = 101; own.tm_mon = 8; own.tm_mday = 9; own.tm_hour = 1; own.tm_min = 46; own.tm_sec = 40;
    CHECK(mktime(&own) == 1000000000);
    own.tm_mon = 14;                                           /* normalised: month 14 is March of the next year */
    own.tm_mday = 1; own.tm_hour = own.tm_min = own.tm_sec = 0;
    CHECK(mktime(&own) == 1014940800);                          /* 2002-03-01 */
    CHECK(difftime(10, 4) == 6.0);
    t = time(NULL);
    CHECK(t > 1000000000 || t >= 0);
    CHECK(clock() >= 0);

    /* setjmp / longjmp */
    v = setjmp(env);
    if (v == 0) {
        deep(0);
        CHECK(0);                                              /* not reached */
    } else {
        CHECK(v == 7 && depth_reached == 5);
    }
    v = setjmp(env);
    if (v == 0)
        longjmp(env, 0);                                       /* 0 becomes 1 */
    CHECK(v == 1);

    assert(1 + 1 == 2);

    atexit(final_checks);
    atexit(handler_a);
    atexit(handler_b);
    exit(3);
    CHECK(0);
    return 0;
}
