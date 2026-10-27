/* math.c -- <math.h> on the console's float instructions.  double is a 32-bit float. */
#include <math.h>
#include <errno.h>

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

double fabs(double x) { return make_float(bits_of(x) & 0x7FFFFFFFu); }
double copysign(double x, double y) { return make_float((bits_of(x) & 0x7FFFFFFFu) | (bits_of(y) & 0x80000000u)); }
double fmin(double x, double y) { return isnan(x) ? y : isnan(y) ? x : (x < y ? x : y); }
double fmax(double x, double y) { return isnan(x) ? y : isnan(y) ? x : (x > y ? x : y); }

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

double round(double x)
{
    /* half away from zero */
    return x < 0 ? -floor(-x + 0.5f) : floor(x + 0.5f);
}

double fmod(double x, double y)
{
    if (y == 0 || isinf(x) || isnan(x) || isnan(y)) {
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

double sin(double x)
{
    asm
    {
        "mov R0, {x}"
        "sin R0"
    }
}

/* the console has sin, acos and atan2 only; the rest follows from them */
double cos(double x)
{
    return sin(x + 1.5707964f);
}

double tan(double x)
{
    double s = sin(x), c = cos(x);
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
    return 1.5707964f - acos(x);
}

double atan2(double y, double x)
{
    asm
    {
        "mov R0, {y}"
        "mov R1, {x}"
        "atan2 R0, R1"
    }
}

double atan(double x) { return atan2(x, 1.0f); }

double log(double x)
{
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

double log10(double x) { return log(x) * 0.43429448190325176f; }

double pow(double x, double y)
{
    if (y == 0)
        return 1.0f;
    if (x == 0)
        return y < 0 ? inf_value() : 0.0f;
    if (x < 0 && floor(y) != y) {
        errno = EDOM;
        return nan_value();
    }
    asm
    {
        "mov R0, {x}"
        "mov R1, {y}"
        "pow R0, R1"
    }
}

double exp(double x) { return pow(2.718282f, x); }

double hypot(double x, double y) { return sqrt(x * x + y * y); }

double ldexp(double x, int e)
{
    return x * pow(2.0f, (double)e);
}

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

double modf(double x, double *ip)
{
    double t = trunc(x);
    *ip = t;
    return x - t;
}

float fabsf(float x) { return (float)fabs(x); }
float floorf(float x) { return (float)floor(x); }
float ceilf(float x) { return (float)ceil(x); }
float truncf(float x) { return (float)trunc(x); }
float roundf(float x) { return (float)round(x); }
float sqrtf(float x) { return (float)sqrt(x); }
float sinf(float x) { return (float)sin(x); }
float cosf(float x) { return (float)cos(x); }
float powf(float x, float y) { return (float)pow(x, y); }
float expf(float x) { return (float)exp(x); }
float logf(float x) { return (float)log(x); }
float fmodf(float x, float y) { return (float)fmod(x, y); }
