#ifndef _V32CC_HOSTED_MATH_H
#define _V32CC_HOSTED_MATH_H
/* double is a 32-bit float here; the f functions are the same functions */
#define M_E        2.71828182845904523536
#define M_PI       3.14159265358979323846
#define M_PI_2     1.57079632679489661923
#define M_PI_4     0.78539816339744830962
#define M_SQRT2    1.41421356237309504880
#define M_LN2      0.69314718055994530942
#define M_LN10     2.30258509299404568402

/* dividing by zero traps on this CPU, so infinity and NaN come from functions that build their bits */
double __v32_inf(void);
double __v32_nan(void);
#define HUGE_VAL   __v32_inf()
#define HUGE_VALF  __v32_inf()
#define INFINITY   __v32_inf()
#define NAN        __v32_nan()

double fabs(double x);
double floor(double x);
double ceil(double x);
double round(double x);
double trunc(double x);
double fmod(double x, double y);
double fmin(double x, double y);
double fmax(double x, double y);
double sqrt(double x);
double sin(double x);
double cos(double x);
double tan(double x);
double asin(double x);
double acos(double x);
double atan(double x);
double atan2(double y, double x);
double exp(double x);
double log(double x);
double log10(double x);
double pow(double x, double y);
double hypot(double x, double y);
double ldexp(double x, int e);
double frexp(double x, int *e);
double modf(double x, double *ip);
double copysign(double x, double y);
int isnan(double x);
int isinf(double x);
int isfinite(double x);

float fabsf(float x);
float floorf(float x);
float ceilf(float x);
float truncf(float x);
float roundf(float x);
float sqrtf(float x);
float sinf(float x);
float cosf(float x);
float powf(float x, float y);
float expf(float x);
float logf(float x);
float fmodf(float x, float y);

#endif
