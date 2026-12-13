/* math.c -- <math.h> (C99) on the console's float instructions.  double and long double are 32-bit floats here, so the f and l
 * functions are the same functions; each name below is a real symbol.
 *
 * The CPU has FLR CEIL ROUND SIN ACOS ATAN2 LOG POW FMOD only, and several of them raise a hardware error (the BIOS error handler)
 * instead of returning NaN: atan2(0,0), acos outside [-1,1], log(x<=0), pow(x<0, non-integer), fmod(x,0).  Every function here keeps
 * its arguments away from those cases.  Division by zero traps as well, so infinity and NaN are made from bits.
 *
 * errno follows C99 7.12.1 / Annex F (MATH_ERRNO only: there are no exception flags): EDOM for a domain error (NaN result from
 * non-NaN arguments), ERANGE for a pole (finite -> infinity), an overflow (finite -> infinity) and an underflow to zero.  A result
 * that is only subnormal does not set errno.  A NaN argument gives that NaN without errno.
 *
 * Accuracy, in ulps of binary32 against the correctly rounded result (largest error seen in sweeps of 3000 to 24000 random points
 * per function over the whole useful range, run on the emulator's CPU and, in a host build, on 12000 to 18000 more):
 *   exact:    floor ceil trunc round rint nearbyint lrint lround fabs copysign fmod remainder remquo scalbn ldexp frexp modf logb
 *             ilogb nextafter fdim fmin fmax; fma (correctly rounded, except that a subnormal result is rounded twice)
 *   1 ulp:    sin acos atan atan2 exp exp2 log pow sqrt cbrt
 *   2 ulp:    cos asin log2 log10 log1p hypot sinh cosh asinh acosh atanh erf
 *   3 ulp:    tan expm1 tanh erfc lgamma (x > 0; exact zeros at 1 and 2)
 *   6 ulp:    tgamma (a product of up to 35 factors; exact where the factorial fits a float: Gamma(1) .. Gamma(14) = 13!)
 * Not covered by those numbers: cos and tan for |x| >= 51000 are only as good as x + pi/2 (absolute error up to ulp(x)/2); sin is
 * the CPU's.  lgamma of a negative argument is log(pi / |sin(pi x)|) - lgamma(1 - x): within about 12 ulp when |lgamma(x)| > 0.3,
 * and within 1e-7 absolute (a large relative error) near its zeros at -2.4570... , -2.7476... , -3.1435... and so on.  The CPU's
 * own functions (sin, acos, atan2, log, pow) are as accurate as the host's single-precision library: 1 ulp. */
#include <math.h>
#include <errno.h>
#include <stdlib.h>

/* ----------------------------------------------------------------- bits */

static float make_float(unsigned bits)
{
    return *(float *)&bits;
}

static unsigned bits_of(float x)
{
    return *(unsigned *)&x;
}

static float nan_value(void) { return make_float(0x7FC00000u); }
static float inf_value(void) { return make_float(0x7F800000u); }       /* 1.0f / 0.0f would trap */

double __v32_inf(void) { return inf_value(); }
double __v32_nan(void) { return nan_value(); }

int isnan(double x) { unsigned b = bits_of(x); return (b & 0x7F800000u) == 0x7F800000u && (b & 0x7FFFFF); }
int isinf(double x) { unsigned b = bits_of(x); return (b & 0x7FFFFFFFu) == 0x7F800000u; }
int isfinite(double x) { return (bits_of(x) & 0x7F800000u) != 0x7F800000u; }

/* the C99 classification and comparison macros of <math.h> expand to these */
int __v32_fpclassify(double x)
{
    unsigned b = bits_of(x) & 0x7FFFFFFFu;
    if (b == 0) return FP_ZERO;
    if (b < 0x00800000u) return FP_SUBNORMAL;
    if (b < 0x7F800000u) return FP_NORMAL;
    if (b == 0x7F800000u) return FP_INFINITE;
    return FP_NAN;
}
int __v32_signbit(double x) { return (int)(bits_of(x) >> 31); }
int __v32_isgreater(double x, double y) { return !isnan(x) && !isnan(y) && x > y; }
int __v32_isgreaterequal(double x, double y) { return !isnan(x) && !isnan(y) && x >= y; }
int __v32_isless(double x, double y) { return !isnan(x) && !isnan(y) && x < y; }
int __v32_islessequal(double x, double y) { return !isnan(x) && !isnan(y) && x <= y; }
int __v32_islessgreater(double x, double y) { return !isnan(x) && !isnan(y) && x != y; }
int __v32_isunordered(double x, double y) { return isnan(x) || isnan(y); }

double fabs(double x) { return make_float(bits_of(x) & 0x7FFFFFFFu); }
double copysign(double x, double y) { return make_float((bits_of(x) & 0x7FFFFFFFu) | (bits_of(y) & 0x80000000u)); }
double fmin(double x, double y) { return isnan(x) ? y : isnan(y) ? x : (x < y ? x : y); }
double fmax(double x, double y) { return isnan(x) ? y : isnan(y) ? x : (x > y ? x : y); }

/* ---------------------------------------------------- the CPU's own functions */

double floor(double x)
{
    asm
    {
        "mov R0, {x}"
        "flr R0"
    }
}

double ceil(double x)
{
    asm
    {
        "mov R0, {x}"
        "ceil R0"
    }
}

double trunc(double x) { return x < 0 ? ceil(x) : floor(x); }

/* the CPU's ROUND is C's round(): halfway cases away from zero (exact for every float) */
double round(double x)
{
    asm
    {
        "mov R0, {x}"
        "round R0"
    }
}

double fmod(double x, double y)
{
    if (y == 0 || isinf(x) || isnan(x) || isnan(y)) {
        if (!isnan(x) && !isnan(y))
            errno = EDOM;
        return nan_value();
    }
    if (isinf(y))
        return x;
    asm
    {
        "mov R0, {x}"
        "mov R1, {y}"
        "fmod R0, R1"
    }
}

double sqrt(double x)
{
    if (x < 0) {
        errno = EDOM;
        return nan_value();
    }
    if (x == 0)
        return x;
    asm
    {
        "mov R0, {x}"
        "mov R1, 0.5"
        "pow R0, R1"
    }
}

/* ---------------------------------------------------------- scaling, rounding */

/* x * 2^n with one rounding (also into the subnormal range); no errno */
static float scale2(float x, int n)
{
    if (n > 127) {
        x *= make_float(0x7F000000u);                   /* 2^127 */
        n -= 127;
        if (n > 127) {
            x *= make_float(0x7F000000u);
            n -= 127;
            if (n > 127)
                n = 127;
        }
    } else if (n < -126) {
        x *= make_float(0x0C800000u);                   /* 2^-102 */
        n += 102;
        if (n < -126) {
            x *= make_float(0x0C800000u);
            n += 102;
            if (n < -126)
                n = -126;
        }
    }
    return x * make_float((unsigned)(127 + n) << 23);
}

/* errno for a finite argument that gave an infinity or a zero */
static float range_check(float r, float x)
{
    if (isinf(r) && !isinf(x))
        errno = ERANGE;
    else if (r == 0 && x != 0 && !isinf(x))
        errno = ERANGE;
    return r;
}

double scalbn(double x, int n)
{
    if (x == 0 || isinf(x) || isnan(x))
        return x;
    return range_check(scale2(x, n), x);
}
double scalbln(double x, long n) { return scalbn(x, (int)n); }
double ldexp(double x, int e) { return scalbn(x, e); }

double frexp(double x, int *e)
{
    unsigned b = bits_of(x);
    int ex = (int)((b >> 23) & 0xFF);
    if (x == 0 || ex == 0xFF) {
        *e = 0;
        return x;
    }
    if (ex == 0) {                          /* subnormal: scale up first */
        x *= 8388608.0f;
        b = bits_of(x);
        ex = (int)((b >> 23) & 0xFF) - 23;
    }
    *e = ex - 126;
    return make_float((b & 0x807FFFFFu) | (126u << 23));
}

/* the unbiased exponent of a finite nonzero x, subnormals included */
static int exponent_of(float x)
{
    unsigned b = bits_of(x) & 0x7FFFFFFFu;
    if (b < 0x00800000u) {
        b = bits_of(x * 16777216.0f) & 0x7FFFFFFFu;
        return (int)(b >> 23) - 127 - 24;
    }
    return (int)(b >> 23) - 127;
}

int ilogb(double x)
{
    if (isnan(x)) {
        errno = EDOM;
        return FP_ILOGBNAN;
    }
    if (x == 0) {
        errno = EDOM;
        return FP_ILOGB0;
    }
    if (isinf(x)) {
        errno = EDOM;
        return 2147483647;
    }
    return exponent_of(x);
}

double logb(double x)
{
    if (isnan(x))
        return x;
    if (isinf(x))
        return fabs(x);
    if (x == 0) {
        errno = ERANGE;
        return -inf_value();
    }
    return (double)exponent_of(x);
}

double modf(double x, double *ip)
{
    double t;
    if (isinf(x)) {
        *ip = x;
        return copysign(0.0f, x);
    }
    t = trunc(x);
    *ip = t;
    return copysign(x - t, x);
}

/* round half to even, no errno; x is any float */
static float rint_even(float x)
{
    float ax, f, d;
    if (isnan(x))
        return x;
    ax = fabs(x);
    if (ax >= 8388608.0f)                   /* 2^23: already an integer */
        return x;
    f = floor(ax);
    d = ax - f;
    if (d > 0.5f || (d == 0.5f && ((int)f & 1)))
        f += 1.0f;
    return copysign(f, x);
}

double rint(double x) { return rint_even(x); }
double nearbyint(double x) { return rint_even(x); }

/* The integer conversions: a NaN, an infinity or a value out of the int range is a domain error (EDOM) and gives INT_MIN for a
 * NaN and a negative value, INT_MAX for a positive one (long and long long are both 32 bits). */
static long to_long(double r)
{
    if (isnan(r)) {
        errno = EDOM;
        return -2147483647 - 1;
    }
    if (r >= 2147483648.0f) {
        errno = EDOM;
        return 2147483647;
    }
    if (r < -2147483648.0f) {
        errno = EDOM;
        return -2147483647 - 1;
    }
    return (long)r;
}

long lrint(double x) { return to_long(rint_even(x)); }
long lround(double x) { return to_long(round(x)); }
#if defined(__V32CC_LONG_LONG__) && __V32CC_LONG_LONG__ == 64
/* --long-long=64: the two-word results, saturating with EDOM like to_long */
static long long to_llong(double r)
{
    if (r != r) {
        errno = EDOM;
        return 0;
    }
    if (r >= 9223372036854775808.0f) {
        errno = EDOM;
        return 0x7FFFFFFFFFFFFFFFll;
    }
    if (r < -9223372036854775808.0f) {
        errno = EDOM;
        return -0x7FFFFFFFFFFFFFFFll - 1;
    }
    return (long long)r;
}
long long llrint(double x) { return to_llong(rint_even(x)); }
long long llround(double x) { return to_llong(round(x)); }
#else
int llrint(double x) { return to_long(rint_even(x)); }
int llround(double x) { return to_long(round(x)); }
#endif

/* exact arithmetic on pairs of floats (for cbrt and fma) */
static void two_sum(float a, float b, float *s, float *e)
{
    float bb;
    *s = a + b;
    bb = *s - a;
    *e = (a - (*s - bb)) + (b - bb);
}

static void split_float(float a, float *hi, float *lo)
{
    float c = 4097.0f * a;
    *hi = c - (c - a);
    *lo = a - *hi;
}

/* a * b = *p + *e exactly (no overflow or underflow in the pieces) */
static void two_prod(float a, float b, float *p, float *e)
{
    float ah, al, bh, bl;
    split_float(a, &ah, &al);
    split_float(b, &bh, &bl);
    *p = a * b;
    *e = ((ah * bh - *p) + ah * bl + al * bh) + al * bl;
}

/* ----------------------------------------------------------- trigonometry */

#define PI      3.14159265358979323846f
#define PIO2_HI 1.57079637050628662109f         /* pi/2 as a float */
#define PIO2_LO (-4.37113882867379e-8f)         /* pi/2 - PIO2_HI */
/* pi/2 in four pieces of 8, 8, 8 and 24 bits, so that k * piece is exact for k < 2^16 (the last one only matters at the end) */
#define PIO2_1  1.5703125f
#define PIO2_2  4.825592041015625e-4f
#define PIO2_3  1.2665987014770508e-6f
#define PIO2_4  9.920935184482005e-10f

double sin(double x)
{
    if (isinf(x)) {
        errno = EDOM;
        return nan_value();
    }
    asm
    {
        "mov R0, {x}"
        "sin R0"
    }
}

/* cos(r) for |r| <= about pi/4, as sin(pi/2 - |r|) with the argument kept in two pieces */
static float cos_small(float r)
{
    return sin((PIO2_HI - fabs(r)) + PIO2_LO);
}

/* the console has sin, acos and atan2 only; the rest follows from them.  cos and tan reduce the argument by multiples of pi/2
 * (for |x| < 51000, exactly) so that the result stays accurate near the zeros of cos. */
double cos(double x)
{
    float ax, k, r;
    int q;
    if (isnan(x))
        return x;
    if (isinf(x)) {
        errno = EDOM;
        return nan_value();
    }
    ax = fabs(x);
    if (ax >= 51000.0f)
        return sin(ax + PIO2_HI);
    k = floor(ax * 0.63661977f + 0.5f);
    r = (((ax - k * PIO2_1) - k * PIO2_2) - k * PIO2_3) - k * PIO2_4;
    q = (int)k & 3;
    if (q == 0) return cos_small(r);
    if (q == 1) return -sin(r);
    if (q == 2) return -cos_small(r);
    return sin(r);
}

double tan(double x)
{
    double s, c;
    if (isnan(x))
        return x;
    s = sin(x);
    c = cos(x);
    if (isnan(s))                           /* x was infinite (errno set by sin) */
        return s;
    if (c == 0)
        return s < 0 ? -inf_value() : inf_value();
    return s / c;
}

double acos(double x)
{
    if (x < -1 || x > 1) {
        errno = EDOM;
        return nan_value();
    }
    asm
    {
        "mov R0, {x}"
        "acos R0"
    }
}

double asin(double x)
{
    if (x < -1 || x > 1) {
        errno = EDOM;
        return nan_value();
    }
    if (isnan(x))
        return x;
    /* atan2(x, sqrt(1 - x^2)) stays accurate for small x (pi/2 - acos(x) would not) */
    return atan2(x, sqrt((1.0f - x) * (1.0f + x)));
}

double atan2(double y, double x)
{
    if (y == 0 && x == 0)                   /* the CPU rejects (0, 0) */
        return signbit(x) ? copysign(PI, y) : y;
    if (isnan(x) || isnan(y))
        return nan_value();
    asm
    {
        "mov R0, {y}"
        "mov R1, {x}"
        "atan2 R0, R1"
    }
}

double atan(double x)
{
    if (isnan(x))
        return x;
    return atan2(x, 1.0f);
}

/* ------------------------------------------------- exponential and logarithm */

double log(double x)
{
    if (isnan(x))
        return x;
    if (x < 0) {
        errno = EDOM;
        return nan_value();
    }
    if (x == 0) {
        errno = ERANGE;
        return -inf_value();
    }
    asm
    {
        "mov R0, {x}"
        "log R0"
    }
}

static double pow_cpu(double x, double y)
{
    asm
    {
        "mov R0, {x}"
        "mov R1, {y}"
        "pow R0, R1"
    }
}

double pow(double x, double y)
{
    float r;
    int yodd;
    if (y == 0)
        return 1.0f;
    if (x == 1)
        return 1.0f;
    if (isnan(x) || isnan(y))
        return nan_value();
    yodd = fabs(y) < 16777216.0f && floor(y) == y && fmod(y, 2.0f) != 0;
    if (x == 0) {
        if (y < 0) {
            errno = ERANGE;
            return yodd && signbit(x) ? -inf_value() : inf_value();
        }
        return yodd && signbit(x) ? copysign(0.0f, x) : 0.0f;
    }
    if (x < 0 && floor(y) != y && !isinf(y)) {
        errno = EDOM;
        return nan_value();
    }
    r = pow_cpu(x, y);
    if (isinf(r) && !isinf(x) && !isinf(y))
        errno = ERANGE;
    else if (r == 0 && !isinf(x) && !isinf(y))
        errno = ERANGE;
    return r;
}

/* exp(x) without errno: Cody-Waite reduction x = k ln2 + r (|r| <= 0.347), Taylor series of exp(r) to r^7 */
static float exp_nc(float x)
{
    float k, r, p;
    if (isnan(x))
        return x;
    if (x > 88.7228317f)
        return inf_value();
    if (x < -103.972077f)
        return 0.0f;
    k = floor(x * 1.44269504f + 0.5f);
    r = (x - k * 0.693138123f) - k * 9.05800152e-6f;
    p = 1.0f + r * (1.0f + r * (0.5f + r * (0.16666667f + r * (0.041666668f + r * (0.0083333338f + r * (0.0013888889f + r * 0.00019841270f))))));
    return scale2(p, (int)k);
}

/* exp(-x*x) for 0 <= x < 11 without losing the low bits of x*x: x = hi + lo with hi*hi exact */
static float exp_neg_sq(float x)
{
    float hi = make_float(bits_of(x) & 0xFFFFF000u);
    float lo = x - hi;
    return exp_nc(-hi * hi) * exp_nc(-lo * (x + hi));
}

double exp(double x)
{
    float r;
    if (isnan(x))
        return x;
    if (isinf(x))
        return x > 0 ? x : 0.0f;
    r = exp_nc(x);
    return range_check(r, x);
}

double exp2(double x)
{
    if (isnan(x))
        return x;
    if (isinf(x))
        return x > 0 ? x : 0.0f;
    if (x >= 128.0f) {
        errno = ERANGE;
        return inf_value();
    }
    if (x < -150.0f) {
        errno = ERANGE;
        return 0.0f;
    }
    return pow(2.0f, x);
}

/* expm1 on |x| < 0.5 by its Taylor series (to x^11) */
static float expm1_small(float x)
{
    return x * (1.0f + x * (0.5f + x * (0.16666667f + x * (0.041666668f + x * (0.0083333338f + x * (0.0013888889f
             + x * (1.9841270e-4f + x * (2.4801587e-5f + x * (2.7557319e-6f + x * (2.7557319e-7f + x * 2.5052108e-8f))))))))));
}

double expm1(double x)
{
    float t;
    if (isnan(x))
        return x;
    if (isinf(x))
        return x > 0 ? x : -1.0f;
    if (fabs(x) < 0.5f)
        return expm1_small(x);
    if (x > 88.7228317f) {
        errno = ERANGE;
        return inf_value();
    }
    if (x < -17.5f)
        return -1.0f;
    if (fabs(x) < 1.6f) {                   /* expm1(x) = t (t + 2) with t = expm1(x/2) */
        t = expm1_small(x * 0.5f);
        return t * (t + 2.0f);
    }
    return exp_nc(x) - 1.0f;
}

double log1p(double x)
{
    float u;
    if (isnan(x))
        return x;
    if (x < -1) {
        errno = EDOM;
        return nan_value();
    }
    if (x == -1) {
        errno = ERANGE;
        return -inf_value();
    }
    if (isinf(x))
        return x;
    u = 1.0f + x;
    if (u == 1.0f)
        return x;
    return log(u) * (x / (u - 1.0f));           /* Kahan: the rounding error of 1 + x cancels */
}

double log2(double x)
{
    int e;
    float m;
    if (isnan(x))
        return x;
    if (x < 0) {
        errno = EDOM;
        return nan_value();
    }
    if (x == 0) {
        errno = ERANGE;
        return -inf_value();
    }
    if (isinf(x))
        return x;
    m = frexp(x, &e);                       /* m in [0.5, 1) */
    if (m < 0.70710678f) {
        m *= 2.0f;
        e--;
    }
    if (m == 1.0f)
        return (float)e;
    return (float)e + log(m) * 1.44269504f;
}

double log10(double x)
{
    float y, n;
    if (isnan(x))
        return x;
    if (x < 0) {
        errno = EDOM;
        return nan_value();
    }
    if (x == 0) {
        errno = ERANGE;
        return -inf_value();
    }
    if (isinf(x))
        return x;
    y = log(x) * 0.43429448f;
    n = floor(y + 0.5f);
    if (fabs(y - n) < 5e-6f && fabs(n) <= 38.0f && pow(10.0f, n) == x)       /* exact powers of ten give exact integers */
        return n;
    return y;
}

/* ------------------------------------------------------ roots and distance */

double cbrt(double x)
{
    unsigned b = bits_of(x) & 0x7FFFFFFFu, s = bits_of(x) & 0x80000000u;
    float ax, y, y3, adj = 1.0f;
    if (b >= 0x7F800000u)
        return x + x;
    if (b == 0)
        return x;
    ax = make_float(b);
    if (b < 0x00800000u) {                  /* subnormal: scale by 2^24 (cube root: 2^8) */
        ax *= 16777216.0f;
        adj = 1.0f / 256.0f;
        b = bits_of(ax);
    } else if (ax > 1e37f) {                /* y^3 + 2 ax would overflow: scale by 2^-24 (cube root: 2^-8) */
        ax *= make_float(0x33800000u);
        adj = 256.0f;
        b = bits_of(ax);
    }
    y = make_float(b / 3u + 709958130u);    /* first guess within 4% */
    y3 = y * y * y;
    y = y * ((y3 + ax + ax) / (y3 + y3 + ax));    /* Halley, cubic convergence */
    y3 = y * y * y;
    y = y * ((y3 + ax + ax) / (y3 + y3 + ax));
    {                                       /* one Newton step with the residual y^3 - ax formed exactly */
        float y2, y2e, c, ce, resid;
        two_prod(y, y, &y2, &y2e);
        two_prod(y2, y, &c, &ce);
        resid = ((c - ax) + ce) + y2e * y;
        y = y - resid / (3.0f * y2);
    }
    y = y * adj;
    return make_float(bits_of(y) | s);
}

double hypot(double x, double y)
{
    float a = fabs(x), b = fabs(y), t, r;
    if (isinf(a) || isinf(b))
        return inf_value();
    if (isnan(a) || isnan(b))
        return nan_value();
    if (a < b) {
        t = a;
        a = b;
        b = t;
    }
    if (b == 0)
        return a;
    if (a < 1e18f && b > 1e-18f)
        return sqrt(a * a + b * b);
    r = b / a;
    t = a * sqrt(1.0f + r * r);
    if (isinf(t))
        errno = ERANGE;
    return t;
}

/* ---------------------------------------------------- hyperbolic functions */

double sinh(double x)
{
    float ax, t, h, w;
    if (isnan(x) || isinf(x))
        return x;
    ax = fabs(x);
    h = x < 0 ? -0.5f : 0.5f;
    if (ax < 0.000244140625f)               /* 2^-12 */
        return x;
    if (ax < 22.0f) {
        t = expm1(ax);
        if (ax < 1.0f)
            return h * (2.0f * t - t * t / (t + 1.0f));
        return h * (t + t / (t + 1.0f));
    }
    if (ax < 88.7228317f)
        return h * exp_nc(ax);
    if (ax <= 89.4159851f) {                /* exp(ax) overflows, exp(ax) / 2 does not */
        w = exp_nc(0.5f * ax);
        return (h * w) * w;
    }
    errno = ERANGE;
    return x < 0 ? -inf_value() : inf_value();
}

double cosh(double x)
{
    float ax, t, w;
    if (isnan(x))
        return x;
    if (isinf(x))
        return fabs(x);
    ax = fabs(x);
    if (ax < 0.34657359f) {                 /* ln2 / 2 */
        if (ax < 0.000244140625f)
            return 1.0f;
        t = expm1_small(ax);
        return 1.0f + (t * t) / (2.0f + t + t);
    }
    if (ax < 22.0f) {
        t = exp_nc(ax);
        return 0.5f * t + 0.5f / t;
    }
    if (ax < 88.7228317f)
        return 0.5f * exp_nc(ax);
    if (ax <= 89.4159851f) {
        w = exp_nc(0.5f * ax);
        return (0.5f * w) * w;
    }
    errno = ERANGE;
    return inf_value();
}

double tanh(double x)
{
    float ax, t, z;
    if (isnan(x))
        return x;
    ax = fabs(x);
    if (ax >= 22.0f)
        return x < 0 ? -1.0f : 1.0f;
    if (ax < 0.00012207031f)                /* 2^-13 */
        return x;
    if (ax < 1.0f) {
        t = expm1(-2.0f * ax);
        z = -t / (t + 2.0f);
    } else {
        t = expm1(2.0f * ax);
        z = 1.0f - 2.0f / (t + 2.0f);
    }
    return x < 0 ? -z : z;
}

double asinh(double x)
{
    float ax, t, w;
    if (isnan(x) || isinf(x))
        return x;
    ax = fabs(x);
    if (ax < 0.000061035156f)               /* 2^-14 */
        return x;
    if (ax > 268435456.0f) {                /* 2^28 */
        w = log(ax) + 0.69314718f;
    } else if (ax > 2.0f) {
        w = log(2.0f * ax + 1.0f / (sqrt(x * x + 1.0f) + ax));
    } else {
        t = x * x;
        w = log1p(ax + t / (1.0f + sqrt(1.0f + t)));
    }
    return x < 0 ? -w : w;
}

double acosh(double x)
{
    float t;
    if (isnan(x))
        return x;
    if (x < 1) {
        errno = EDOM;
        return nan_value();
    }
    if (x == 1)
        return 0.0f;
    if (isinf(x))
        return x;
    if (x > 268435456.0f)
        return log(x) + 0.69314718f;
    if (x > 2.0f) {
        t = x * x;
        return log(2.0f * x - 1.0f / (x + sqrt(t - 1.0f)));
    }
    t = x - 1.0f;
    return log1p(t + sqrt(2.0f * t + t * t));
}

double atanh(double x)
{
    float ax, t;
    if (isnan(x))
        return x;
    ax = fabs(x);
    if (ax > 1) {
        errno = EDOM;
        return nan_value();
    }
    if (ax == 1) {
        errno = ERANGE;
        return x < 0 ? -inf_value() : inf_value();
    }
    if (ax < 0.000061035156f)
        return x;
    if (ax < 0.5f) {
        t = ax + ax;
        t = 0.5f * log1p(t + t * ax / (1.0f - ax));
    } else {
        t = 0.5f * log1p((ax + ax) / (1.0f - ax));
    }
    return x < 0 ? -t : t;
}

/* ------------------------------------------- error and gamma functions */

/* erf(x) / x as a polynomial in x^2 on [0, 1] (Chebyshev fit, max error 1.6e-7 relative) */
static const float erf_c[7] = {
    1.12837911f, -0.37612626f, 0.112835974f, -0.0268543288f,
    0.00518931216f, -0.000801885501f, 7.88249672e-05f,
};

/* h(x) = erfc(x) exp(x^2) on [0.5, 1] (in x - 0.75), [1, 2] (x - 1.5), [2, 4] (x - 3) and [4, 10.3] (in 1/x) */
static const float erfc_a[7] = {
    0.506937623f, -0.367972851f, 0.230958283f, -0.129815027f,
    0.0667784363f, -0.032567475f, 0.0145977484f,
};
static const float erfc_b[9] = {
    0.321585417f, -0.163622901f, 0.0761510283f, -0.0329314694f,
    0.0133776367f, -0.00513790781f, 0.00188284845f, -0.000704341859f,
    0.000238148248f,
};
static const float erfc_c[10] = {
    0.179001153f, -0.0543722622f, 0.0158843379f, -0.00447941432f,
    0.00122329651f, -0.000324217021f, 8.28435732e-05f, -2.07834019e-05f,
    5.93572213e-06f, -1.43346062e-06f,
};
static const float erfc_d[7] = {
    8.35635831e-07f, 0.564154804f, 0.000578496605f, -0.286777973f,
    0.0154986475f, 0.45182842f, -0.397753626f,
};

static float poly(const float *c, int n, float x)           /* n coefficients, constant term first */
{
    float r = c[n - 1];
    int i;
    for (i = n - 2; i >= 0; i--)
        r = r * x + c[i];
    return r;
}

/* erfc(x) for 0.5 <= x < 10.3 */
static float erfc_pos(float x)
{
    float h;
    if (x < 1.0f)
        h = poly(erfc_a, 7, x - 0.75f);
    else if (x < 2.0f)
        h = poly(erfc_b, 9, x - 1.5f);
    else if (x < 4.0f)
        h = poly(erfc_c, 10, x - 3.0f);
    else
        h = poly(erfc_d, 7, 1.0f / x);
    return h * exp_neg_sq(x);
}

double erf(double x)
{
    float ax;
    if (isnan(x))
        return x;
    ax = fabs(x);
    if (ax < 1.0f)
        return x * poly(erf_c, 7, x * x);
    if (ax >= 4.0f)
        return x < 0 ? -1.0f : 1.0f;
    ax = 1.0f - erfc_pos(ax);
    return x < 0 ? -ax : ax;
}

double erfc(double x)
{
    float ax;
    if (isnan(x))
        return x;
    ax = fabs(x);
    if (ax < 0.5f)
        return 1.0f - x * poly(erf_c, 7, x * x);
    if (x > 0) {
        if (x >= 10.2f) {
            if (!isinf(x))
                errno = ERANGE;
            return 0.0f;
        }
        return erfc_pos(x);
    }
    if (ax >= 6.0f)
        return 2.0f;
    return 2.0f - erfc_pos(ax);
}

/* lgamma(c + z) for the centers c = 1, 1.5, 2, 2.5 and |z| <= 0.25: Chebyshev fits; the series at 1 and 2 are divided by z so
 * that the zeros of lgamma at 1 and 2 are exact */
static const float lg_c[4][9] = {
    {-0.577215672f, 0.822466969f, -0.400685489f, 0.270593762f, -0.207405388f, 0.168821499f, -0.143174112f, 0.140788764f, -0.126884863f},
    {-0.120782241f, 0.0364899747f, 0.467401087f, -0.138133124f, 0.0587124787f, -0.0289319102f, 0.0154197877f, -0.00904797483f, 0.0052491161f},
    {0.422784328f, 0.322467029f, -0.0673523024f, 0.0205808207f, -0.00738555985f, 0.00288983714f, -0.00119235797f, 0.000523935945f, -0.000230336576f},
    {0.28468287f, 0.70315665f, 0.245178878f, -0.0393673442f, 0.00932941213f, -0.00261442759f, 0.000803474395f, -0.000265881565f, 9.01402309e-05f},
};

/* lgamma(x) for 0.75 <= x < 2.75 */
static float lg_window(float x)
{
    int k = (int)floor(2.0f * x - 1.5f);
    float z = x - (1.0f + 0.5f * (float)k);
    float p = poly(lg_c[k], 9, z);
    return (k == 0 || k == 2) ? p * z : p;
}

/* lgamma(x), x > 0 (errno on overflow) */
static float lgamma_pos(float x)
{
    float p, r, r2, v;
    if (x < 0.75f)
        return lg_window(x + 1.0f) - log(x);
    if (x < 2.75f)
        return lg_window(x);
    if (x < 12.0f) {                        /* down to the window: lgamma(x) = lgamma(x - n) + log((x-1) ... (x-n)) */
        p = 1.0f;
        while (x >= 2.75f) {
            x -= 1.0f;
            p *= x;
        }
        return lg_window(x) + log(p);
    }
    r = 1.0f / x;                           /* Stirling */
    r2 = r * r;
    v = (x - 0.5f) * log(x) - x + 0.918938533f + r * (0.083333333f - r2 * (0.0027777778f - r2 * 0.00079365079f));
    if (isinf(v))
        errno = ERANGE;
    return v;
}

/* sin(pi x) for a finite x, with the reduction done exactly */
static float sin_pi(float x)
{
    float n = rint_even(x);
    float s = sin(PI * (x - n));
    if (fabs(n) < 16777216.0f && ((int)n & 1))
        s = -s;
    return s;
}

double lgamma(double x)
{
    float hi, lo, r;
    if (isnan(x))
        return x;
    if (isinf(x))
        return inf_value();
    if (x <= 0) {
        if (x == floor(x)) {                /* a pole */
            errno = ERANGE;
            return inf_value();
        }
        two_sum(1.0f, -x, &hi, &lo);        /* 1 - x = hi + lo exactly */
        r = lgamma_pos(hi);
        if (hi > 3.0f && lo != 0)           /* lgamma'(hi) = psi(hi) */
            r += lo * (log(hi) - 0.5f / hi - 0.083333333f / (hi * hi));
        return log(PI / fabs(sin_pi(x))) - r;
    }
    return lgamma_pos(x);
}

/* Gamma(x), x > 0: the window value exp(lgamma) times the product of the factors up to x (exact for integers up to 34) */
static float tgamma_pos(float x)
{
    float p, w, r;
    if (x > 35.1f) {
        errno = ERANGE;
        return inf_value();
    }
    if (x < 0.75f) {
        r = exp_nc(lg_window(x + 1.0f)) / x;
    } else if (x < 2.75f) {
        r = exp_nc(lg_window(x));
    } else {
        p = 1.0f;
        w = x;
        while (w >= 2.75f) {
            w -= 1.0f;
            p *= w;
        }
        r = exp_nc(lg_window(w)) * p;
    }
    if (isinf(r))
        errno = ERANGE;
    return r;
}

double tgamma(double x)
{
    float s, r, p;
    if (isnan(x))
        return x;
    if (isinf(x)) {
        if (x < 0) {
            errno = EDOM;
            return nan_value();
        }
        return x;
    }
    if (x == 0) {
        errno = ERANGE;
        return copysign(inf_value(), x);
    }
    if (x > 0)
        return tgamma_pos(x);
    if (x == floor(x)) {
        errno = EDOM;
        return nan_value();
    }
    s = sin_pi(x);
    if (x < -42.0f) {                       /* |Gamma(x)| < 1e-48: underflows, with the sign of sin(pi x) */
        errno = ERANGE;
        return s < 0 ? -0.0f : 0.0f;
    }
    /* Gamma(x) = Gamma(x + n) / (x (x+1) ... (x+n-1)); x + k is exact, so no argument rounding enters (as in 1 - x of the reflection formula) */
    p = 1.0f;
    r = x;
    while (r < 0.75f) {
        p *= r;
        r += 1.0f;
    }
    r = exp_nc(lg_window(r)) / p;
    if (r == 0 || isinf(r))
        errno = ERANGE;
    return r;
}

/* ------------------------------------------------------ the remaining ones */

/* |x| mod y reduced to [-|y|/2, |y|/2] with the quotient's low three bits in *q (x, y finite, y nonzero) */
static float remainder_core(float x, float y, int *q)
{
    float ax = fabs(x), ay = fabs(y), t, d;
    int n = 0;
    t = fmod(ax, ay * 8.0f);                /* ay * 8 may be infinity: fmod then leaves ax alone, still exact */
    if (t >= ay * 4.0f) { n += 4; t -= ay * 4.0f; }
    if (t >= ay * 2.0f) { n += 2; t -= ay * 2.0f; }
    if (t >= ay) { n += 1; t -= ay; }
    d = ay - t;
    if (t > d || (t == d && (n & 1))) {
        t = -d;
        n = (n + 1) & 7;
    }
    *q = (signbit(x) == signbit(y)) ? n : -n;
    return signbit(x) ? -t : t;
}

double remainder(double x, double y)
{
    int q;
    if (isnan(x) || isnan(y))
        return nan_value();
    if (isinf(x) || y == 0) {
        errno = EDOM;
        return nan_value();
    }
    if (isinf(y))
        return x;
    return remainder_core(x, y, &q);
}

double remquo(double x, double y, int *quo)
{
    int q = 0;
    float r;
    if (isnan(x) || isnan(y) || isinf(x) || y == 0) {
        if (!isnan(x) && !isnan(y))
            errno = EDOM;
        *quo = 0;
        return nan_value();
    }
    if (isinf(y)) {
        *quo = 0;
        return x;
    }
    r = remainder_core(x, y, &q);
    *quo = q;
    return r;
}

double nan(const char *tagp)
{
    unsigned v = 0;
    char *end;
    if (tagp && *tagp) {
        v = strtoul(tagp, &end, 0);
        if (*end)
            v = 0;
    }
    return make_float(0x7FC00000u | (v & 0x3FFFFFu));
}

double nextafter(double x, double y)
{
    unsigned b;
    float r;
    if (isnan(x) || isnan(y))
        return x + y;
    if (x == y)
        return y;
    if (x == 0) {
        errno = ERANGE;
        return make_float((bits_of(y) & 0x80000000u) | 1u);
    }
    b = bits_of(x);
    if ((y > x) == (x > 0))
        b++;
    else
        b--;
    r = make_float(b);
    if (isinf(r) && !isinf(x))
        errno = ERANGE;
    return r;
}
double nexttoward(double x, long double y) { return nextafter(x, y); }

double fdim(double x, double y)
{
    float r;
    if (isnan(x) || isnan(y))
        return nan_value();
    if (!(x > y))
        return 0.0f;
    r = x - y;
    if (isinf(r) && !isinf(x) && !isinf(y))
        errno = ERANGE;
    return r;
}

/* fma: the product is split exactly (Veltkamp/Dekker), the sum is made with one round-to-odd step (Boldo and Melquiond), so the
 * result is the correctly rounded x*y+z -- except that a result in the subnormal range is rounded twice, and that a product
 * whose exponent differs from z's by more than 60 uses z only as a sticky bit (which is all it can be). */
double fma(double x, double y, double z)
{
    float xs, ys, zs, uh, ul, th, tl, s, t, res;
    unsigned b;
    int ex, ey, ez, e;
    if (isinf(z) && isfinite(x) && isfinite(y))     /* a product that overflows does not matter */
        return z;
    if (!isfinite(x) || !isfinite(y) || !isfinite(z) || x == 0 || y == 0)
        return x * y + z;
    ex = exponent_of(x);
    ey = exponent_of(y);
    xs = scale2(x, -ex);
    ys = scale2(y, -ey);
    e = ex + ey;
    if (z == 0) {
        res = scale2(xs * ys, e);
        return range_check(res, x);
    }
    ez = exponent_of(z);
    if (ez - e > 60)                        /* the product is below half an ulp of z */
        return z;
    if (e - ez > 60)
        zs = copysign(make_float(0x0D800000u), z);      /* 2^-100 as a sticky bit */
    else
        zs = scale2(z, -e);
    two_prod(xs, ys, &uh, &ul);
    two_sum(zs, uh, &th, &tl);
    two_sum(tl, ul, &s, &t);
    if (t != 0) {                           /* round to odd */
        b = bits_of(s);
        if ((b & 1u) == 0) {
            if ((t > 0) == (s > 0))
                b++;
            else
                b--;
            s = make_float(b);
        }
    }
    res = scale2(th + s, e);
    if (isinf(res))
        errno = ERANGE;
    else if (res == 0 && !(th + s == 0))
        errno = ERANGE;
    return res;
}

/* ------------------------------------------- float and long double names */

#define F1(n) float n##f(float x) { return (float)n(x); } long double n##l(long double x) { return n(x); }
#define F2(n) float n##f(float x, float y) { return (float)n(x, y); } long double n##l(long double x, long double y) { return n(x, y); }

F1(fabs) F1(floor) F1(ceil) F1(trunc) F1(round) F1(sqrt) F1(sin) F1(cos) F1(tan) F1(asin) F1(acos) F1(atan)
F1(exp) F1(log) F1(log10) F1(sinh) F1(cosh) F1(tanh) F1(asinh) F1(acosh) F1(atanh) F1(exp2) F1(expm1) F1(log1p) F1(log2)
F1(logb) F1(cbrt) F1(erf) F1(erfc) F1(lgamma) F1(tgamma) F1(nearbyint) F1(rint)
F2(atan2) F2(pow) F2(fmod) F2(hypot) F2(copysign) F2(fmin) F2(fmax) F2(fdim) F2(remainder) F2(nextafter)

float nexttowardf(float x, long double y) { return (float)nextafter(x, y); }
long double nexttowardl(long double x, long double y) { return nextafter(x, y); }
float ldexpf(float x, int e) { return (float)ldexp(x, e); }
long double ldexpl(long double x, int e) { return ldexp(x, e); }
float scalbnf(float x, int e) { return (float)scalbn(x, e); }
long double scalbnl(long double x, int e) { return scalbn(x, e); }
float scalblnf(float x, long e) { return (float)scalbln(x, e); }
long double scalblnl(long double x, long e) { return scalbln(x, e); }
float frexpf(float x, int *e) { return (float)frexp(x, e); }
long double frexpl(long double x, int *e) { return frexp(x, e); }
float modff(float x, float *ip) { double t; double r = modf(x, &t); *ip = (float)t; return (float)r; }
long double modfl(long double x, long double *ip) { double t; double r = modf(x, &t); *ip = t; return r; }
int ilogbf(float x) { return ilogb(x); }
int ilogbl(long double x) { return ilogb(x); }
long lrintf(float x) { return lrint(x); }
long lrintl(long double x) { return lrint(x); }
#if defined(__V32CC_LONG_LONG__) && __V32CC_LONG_LONG__ == 64
long long llrintf(float x) { return llrint(x); }
long long llrintl(long double x) { return llrint(x); }
#else
int llrintf(float x) { return llrint(x); }
int llrintl(long double x) { return llrint(x); }
#endif
long lroundf(float x) { return lround(x); }
long lroundl(long double x) { return lround(x); }
#if defined(__V32CC_LONG_LONG__) && __V32CC_LONG_LONG__ == 64
long long llroundf(float x) { return llround(x); }
long long llroundl(long double x) { return llround(x); }
#else
int llroundf(float x) { return llround(x); }
int llroundl(long double x) { return llround(x); }
#endif
float remquof(float x, float y, int *q) { return (float)remquo(x, y, q); }
long double remquol(long double x, long double y, int *q) { return remquo(x, y, q); }
float nanf(const char *tagp) { return (float)nan(tagp); }
long double nanl(const char *tagp) { return nan(tagp); }
float fmaf(float x, float y, float z) { return (float)fma(x, y, z); }
long double fmal(long double x, long double y, long double z) { return fma(x, y, z); }
