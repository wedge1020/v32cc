/* stdlib.c -- <stdlib.h>: number conversions, rand, qsort, exit.  The allocator is in malloc.c (its own archive member, so --malloc=tlsf can replace it). */
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include "v32lock.h"
#include <sys/syscall.h>
#include <limits.h>
#include <stdio.h>

/* ------------------------------------------------------------- arithmetic */

int abs(int v) { return v < 0 ? -v : v; }
long labs(long v) { return v < 0 ? -v : v; }
#if defined(__V32CC_LONG_LONG__) && __V32CC_LONG_LONG__ == 64
long long llabs(long long v) { return v < 0 ? -v : v; }
#else
int llabs(int v) { return v < 0 ? -v : v; }
#endif

div_t div(int a, int b)
{
    div_t r;
    r.quot = a / b;
    r.rem = a % b;
    return r;
}

ldiv_t ldiv(long a, long b)
{
    ldiv_t r;
    r.quot = a / b;
    r.rem = a % b;
    return r;
}

#if defined(__V32CC_LONG_LONG__) && __V32CC_LONG_LONG__ == 64
lldiv_t lldiv(long long a, long long b)
#else
lldiv_t lldiv(int a, int b)
#endif
{
    lldiv_t r;
    r.quot = a / b;
    r.rem = a % b;
    return r;
}

/* ------------------------------------------------------------ conversions */

static int digit_value(int c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'z') return c - 'a' + 10;
    if (c >= 'A' && c <= 'Z') return c - 'A' + 10;
    return 99;
}

/* the common part of strtol and strtoul: magnitude, sign, and whether it overflowed 32 bits */
static unsigned parse_integer(const char *s, char **end, int base, int *neg, int *overflow)
{
    const char *p = s;
    unsigned v = 0, limit;
    int any = 0;
    *neg = 0;
    *overflow = 0;
    while (isspace(*p))
        p++;
    if (*p == '-' || *p == '+')
        *neg = *p++ == '-';
    if ((base == 0 || base == 16) && p[0] == '0' && (p[1] == 'x' || p[1] == 'X') && digit_value(p[2]) < 16) {
        p += 2;
        base = 16;
    } else if (base == 0) {
        base = p[0] == '0' ? 8 : 10;
    }
    limit = 0xFFFFFFFFu / (unsigned)base;
    for (; digit_value(*p) < base; p++) {
        unsigned d = (unsigned)digit_value(*p);
        any = 1;
        if (v > limit || (v == limit && d > 0xFFFFFFFFu % (unsigned)base))
            *overflow = 1;
        v = v * (unsigned)base + d;
    }
    if (end)
        *end = (char *)(any ? p : s);
    return v;
}

long strtol(const char *s, char **end, int base)
{
    int neg, ovf;
    unsigned v = parse_integer(s, end, base, &neg, &ovf);
    if (ovf || (!neg && v > 2147483647u) || (neg && v > 2147483648u)) {
        errno = ERANGE;
        return neg ? LONG_MIN : LONG_MAX;
    }
    return neg ? -(long)v : (long)v;
}

unsigned long strtoul(const char *s, char **end, int base)
{
    int neg, ovf;
    unsigned v = parse_integer(s, end, base, &neg, &ovf);
    if (ovf) {
        errno = ERANGE;
        return ULONG_MAX;
    }
    return neg ? -v : v;
}

#if defined(__V32CC_LONG_LONG__) && __V32CC_LONG_LONG__ == 64
/* --long-long=64: the two-word versions */
static unsigned long long parse_integer64(const char *s, char **end, int base, int *neg, int *overflow)
{
    const char *p = s;
    unsigned long long v = 0, limit;
    unsigned lastd;
    int any = 0;
    *neg = 0;
    *overflow = 0;
    while (isspace(*p))
        p++;
    if (*p == '-' || *p == '+')
        *neg = *p++ == '-';
    if ((base == 0 || base == 16) && p[0] == '0' && (p[1] == 'x' || p[1] == 'X') && digit_value(p[2]) < 16) {
        p += 2;
        base = 16;
    } else if (base == 0) {
        base = p[0] == '0' ? 8 : 10;
    }
    limit = 0xFFFFFFFFFFFFFFFFull / (unsigned)base;
    lastd = (unsigned)(0xFFFFFFFFFFFFFFFFull % (unsigned)base);
    for (; digit_value(*p) < base; p++) {
        unsigned d = (unsigned)digit_value(*p);
        any = 1;
        if (v > limit || (v == limit && d > lastd))
            *overflow = 1;
        v = v * (unsigned)base + d;
    }
    if (end)
        *end = (char *)(any ? p : s);
    return v;
}

long long strtoll(const char *s, char **end, int base)
{
    int neg, ovf;
    unsigned long long v = parse_integer64(s, end, base, &neg, &ovf);
    if (ovf || (!neg && v > 0x7FFFFFFFFFFFFFFFull) || (neg && v > 0x8000000000000000ull)) {
        errno = ERANGE;
        return neg ? LLONG_MIN : LLONG_MAX;
    }
    return neg ? (long long)-v : (long long)v;
}

unsigned long long strtoull(const char *s, char **end, int base)
{
    int neg, ovf;
    unsigned long long v = parse_integer64(s, end, base, &neg, &ovf);
    if (ovf) {
        errno = ERANGE;
        return ULLONG_MAX;
    }
    return neg ? -v : v;
}

long long atoll(const char *s) { return strtoll(s, NULL, 10); }
#else
long strtoll(const char *s, char **end, int base) { return strtol(s, end, base); }
unsigned long strtoull(const char *s, char **end, int base) { return strtoul(s, end, base); }
long atoll(const char *s) { return strtol(s, NULL, 10); }
#endif
int atoi(const char *s) { return (int)strtol(s, NULL, 10); }
long atol(const char *s) { return strtol(s, NULL, 10); }

/* 1.0f / 0.0f traps on this CPU: infinity and NaN are made from their bits */
static float float_from_bits(unsigned bits)
{
    return *(float *)&bits;
}

static float pow10_f(int e)
{
    float r = 1.0f, b = 10.0f;
    while (e) {
        if (e & 1)
            r *= b;
        b *= b;
        e >>= 1;
    }
    return r;
}

float strtof(const char *s, char **end)
{
    const char *p = s;
    unsigned mant = 0;
    int digits = 0, dropped = 0, frac = 0, any = 0, neg = 0, e10 = 0;
    float v;
    while (isspace(*p))
        p++;
    if (*p == '-' || *p == '+')
        neg = *p++ == '-';
    if ((p[0] == 'i' || p[0] == 'I') && (p[1] == 'n' || p[1] == 'N') && (p[2] == 'f' || p[2] == 'F')) {
        if (end)
            *end = (char *)p + 3;
        return float_from_bits(neg ? 0xFF800000u : 0x7F800000u);
    }
    if ((p[0] == 'n' || p[0] == 'N') && (p[1] == 'a' || p[1] == 'A') && (p[2] == 'n' || p[2] == 'N')) {
        if (end)
            *end = (char *)p + 3;
        return float_from_bits(0x7FC00000u);
    }
    for (;; p++) {
        if (isdigit(*p)) {
            any = 1;
            if (digits < 9) {
                mant = mant * 10 + (unsigned)(*p - '0');
                if (mant)
                    digits++;
                if (frac)
                    e10--;
            } else {
                if (!frac)
                    dropped++;
            }
        } else if (*p == '.' && !frac) {
            frac = 1;
        } else {
            break;
        }
    }
    if (!any) {
        if (end)
            *end = (char *)s;
        return 0.0f;
    }
    if (*p == 'e' || *p == 'E') {
        const char *q = p + 1;
        int eneg = 0, ev = 0, eany = 0;
        if (*q == '-' || *q == '+')
            eneg = *q++ == '-';
        for (; isdigit(*q); q++) {
            eany = 1;
            if (ev < 10000)
                ev = ev * 10 + (*q - '0');
        }
        if (eany) {
            e10 += eneg ? -ev : ev;
            p = q;
        }
    }
    e10 += dropped;
    v = (float)mant;
    if (mant) {
        if (e10 > 0) {
            if (e10 > 45) v = float_from_bits(0x7F800000u);
            else if (e10 > 38) v = v * pow10_f(e10 - 38) * pow10_f(38);
            else v = v * pow10_f(e10);
        } else if (e10 < 0) {
            if (e10 < -90) v = 0.0f;
            else if (e10 < -38) v = v / pow10_f(38) / pow10_f(-e10 - 38);
            else v = v / pow10_f(-e10);
        }
    }
    if (end)
        *end = (char *)p;
    return neg ? -v : v;
}

double strtod(const char *s, char **end) { return strtof(s, end); }
long double strtold(const char *s, char **end) { return strtof(s, end); }
double atof(const char *s) { return strtof(s, NULL); }

/* ------------------------------------------------- multibyte characters
 * The C locale only, and a character is one word: a multibyte character is one char, a wide character is the same value, so
 * every conversion is the identity and there is no shift state (the functions are state-less, mblen(NULL, 0) is 0). */

int mblen(const char *s, size_t n)
{
    if (!s)
        return 0;
    if (n == 0)
        return -1;
    return *s ? 1 : 0;
}

int mbtowc(wchar_t *pwc, const char *s, size_t n)
{
    if (!s)
        return 0;
    if (n == 0)
        return -1;
    if (pwc)
        *pwc = (wchar_t)*s;
    return *s ? 1 : 0;
}

int wctomb(char *s, wchar_t wc)
{
    if (!s)
        return 0;
    *s = (char)wc;
    return 1;
}

size_t mbstowcs(wchar_t *pwcs, const char *s, size_t n)
{
    size_t i;
    if (!pwcs) {
        for (i = 0; s[i]; i++)
            ;
        return i;
    }
    for (i = 0; i < n; i++) {
        pwcs[i] = (wchar_t)s[i];
        if (!s[i])
            return i;
    }
    return n;
}

size_t wcstombs(char *s, const wchar_t *pwcs, size_t n)
{
    size_t i;
    if (!s) {
        for (i = 0; pwcs[i]; i++)
            ;
        return i;
    }
    for (i = 0; i < n; i++) {
        s[i] = (char)pwcs[i];
        if (!pwcs[i])
            return i;
    }
    return n;
}

/* ----------------------------------------------------------------- aligned_alloc
 * Every object is a whole word and malloc already returns a block that starts on one, so any alignment is met.  Only the
 * C11 contract is checked: the size is a multiple of the alignment. */

void *aligned_alloc(size_t alignment, size_t size)
{
    if (alignment == 0 || size % alignment != 0) {
        errno = EINVAL;
        return NULL;
    }
    return malloc(size);
}

/* -------------------------------------------------------------------- rand */

static unsigned rand_state = 1;

int rand(void)
{
    rand_state = rand_state * 1103515245u + 12345u;
    return (int)((rand_state >> 16) & 0x7FFF);
}

void srand(unsigned seed)
{
    rand_state = seed;
}

/* ------------------------------------------------------------- qsort/bsearch */

static void swap_elems(int *a, int *b, size_t size)
{
    while (size--) {
        int t = *a;
        *a++ = *b;
        *b++ = t;
    }
}

static void sift_down(int *base, size_t size, size_t root, size_t n, int (*cmp)(const void *, const void *))
{
    for (;;) {
        size_t child = 2 * root + 1;
        if (child >= n)
            return;
        if (child + 1 < n && cmp(base + child * size, base + (child + 1) * size) < 0)
            child++;
        if (cmp(base + root * size, base + child * size) >= 0)
            return;
        swap_elems(base + root * size, base + child * size, size);
        root = child;
    }
}

void qsort(void *base, size_t n, size_t size, int (*cmp)(const void *, const void *))
{
    int *b = (int *)base;
    size_t i;
    if (n < 2 || size == 0)
        return;
    for (i = n / 2; i > 0; i--)
        sift_down(b, size, i - 1, n, cmp);
    for (i = n - 1; i > 0; i--) {
        swap_elems(b, b + i * size, size);
        sift_down(b, size, 0, i, cmp);
    }
}

void *bsearch(const void *key, const void *base, size_t n, size_t size, int (*cmp)(const void *, const void *))
{
    const int *b = (const int *)base;
    size_t lo = 0, hi = n;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        int c = cmp(key, b + mid * size);
        if (c == 0)
            return (void *)(b + mid * size);
        if (c < 0)
            hi = mid;
        else
            lo = mid + 1;
    }
    return NULL;
}

/* -------------------------------------------------------------------- exit */

static void (*exit_fns[32])(void);
static int n_exit_fns;
int __v32_exit_status;

int atexit(void (*fn)(void))
{
    if (n_exit_fns == 32)
        return -1;
    exit_fns[n_exit_fns++] = fn;
    return 0;
}

/* _Exit ends the process: under a kernel with SYS_exit (POSIX makes _Exit and _exit the same function), else, or if the
 * call comes back (a test's v32_set_syscall handler), by halting.  exit, quick_exit and abort all end here (VH-5). */
int __v32_have_kernel(void);
int __v32_syscall(int n, int a, int b, int c);

void _Exit(int status)
{
    __v32_exit_status = status;
    if (__v32_have_kernel())
        __v32_syscall(SYS_exit, status, 0, 0);
    for (;;) {
        asm { "hlt" }
    }
}

void exit(int status)
{
    __v32_exit_status = status;
    while (n_exit_fns)
        exit_fns[--n_exit_fns]();
    _Exit(status);
}

/* quick_exit: the at_quick_exit handlers (reverse order), then _Exit; atexit handlers and stdio are left alone */
static void (*quick_exit_fns[32])(void);
static int n_quick_exit_fns;

int at_quick_exit(void (*fn)(void))
{
    if (n_quick_exit_fns == 32)
        return -1;
    quick_exit_fns[n_quick_exit_fns++] = fn;
    return 0;
}

void quick_exit(int status)
{
    while (n_quick_exit_fns)
        quick_exit_fns[--n_quick_exit_fns]();
    _Exit(status);
}

void abort(void)
{
    _Exit(134);
}


