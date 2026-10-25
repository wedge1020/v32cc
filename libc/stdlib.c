/* stdlib.c -- <stdlib.h>: allocator, number conversions, rand, qsort, exit. */
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>

/* ------------------------------------------------------------------ malloc
 * Blocks follow each other in [heap_start, heap_end]; each has a header of three words: its payload size, whether it
 * is free, and the block before it.  First fit, split on allocation, merge with both neighbours on free. */

typedef struct blk {
    int size;
    int free;
    struct blk *prev;
} blk;
#define HDR 3

static int *heap_start = (int *)(1 * 1024 * 1024);
static int *heap_end = (int *)(4 * 1024 * 1024 - 256 * 1024 - 1);        /* the last 256K words are the stack */
static blk *first;
static blk *rover;          /* where the last search ended: next-fit, so allocating many small blocks stays linear */

void v32_set_heap(void *start, void *end)
{
    heap_start = (int *)start;
    heap_end = (int *)end;
    first = rover = NULL;
}

static blk *next_of(blk *b)
{
    int *n = (int *)b + HDR + b->size;
    return n + HDR <= heap_end ? (blk *)n : NULL;
}

static void heap_init(void)
{
    first = (blk *)heap_start;
    first->size = (heap_end - heap_start + 1) - HDR;
    first->free = 1;
    first->prev = NULL;
    rover = first;
}

static void carve(blk *b, int n)
{
    if (b->size >= n + HDR + 1) {
        blk *rest = (blk *)((int *)b + HDR + n);
        blk *after;
        rest->size = b->size - n - HDR;
        rest->free = 1;
        rest->prev = b;
        b->size = n;
        after = next_of(rest);
        if (after)
            after->prev = rest;
    }
}

void *malloc(size_t n)
{
    blk *b;
    if (!first)
        heap_init();
    if (n == 0)
        n = 1;
    b = rover;
    do {
        if (b->free && b->size >= (int)n) {
            blk *nx;
            carve(b, n);
            b->free = 0;
            nx = next_of(b);
            rover = nx ? nx : first;
            return (int *)b + HDR;
        }
        b = next_of(b);
        if (!b)
            b = first;
    } while (b != rover);
    errno = ENOMEM;
    return NULL;
}

void free(void *p)
{
    blk *b, *nx;
    if (!p)
        return;
    b = (blk *)((int *)p - HDR);
    b->free = 1;
    nx = next_of(b);
    if (nx && nx->free) {
        if (rover == nx)
            rover = b;
        b->size += HDR + nx->size;
        nx = next_of(b);
        if (nx)
            nx->prev = b;
    }
    if (b->prev && b->prev->free) {
        if (rover == b)
            rover = b->prev;
        b->prev->size += HDR + b->size;
        nx = next_of(b->prev);
        if (nx)
            nx->prev = b->prev;
        b = b->prev;
    }
    if (b < rover)
        rover = b;                          /* the earliest hole is searched first again */
}

void *calloc(size_t count, size_t size)
{
    size_t total = count * size;
    void *p;
    if (count && total / count != size) {
        errno = ENOMEM;
        return NULL;
    }
    p = malloc(total);
    if (p)
        memset(p, 0, total ? total : 1);
    return p;
}

void *realloc(void *p, size_t n)
{
    blk *b, *nx;
    void *q;
    if (!p)
        return malloc(n);
    if (n == 0) {
        free(p);
        return NULL;
    }
    b = (blk *)((int *)p - HDR);
    if (b->size >= (int)n) {
        carve(b, n);
        return p;
    }
    nx = next_of(b);
    if (nx && nx->free && b->size + HDR + nx->size >= (int)n) {
        blk *after;
        if (rover == nx)
            rover = b;
        b->size += HDR + nx->size;
        after = next_of(b);
        if (after)
            after->prev = b;
        carve(b, n);
        return p;
    }
    q = malloc(n);
    if (!q)
        return NULL;
    memcpy(q, p, b->size);
    free(p);
    return q;
}

/* What the allocator holds, for a MEM command or a monitor (VC-9).  Words of payload: the three-word headers are in none of used, free or
 * largest, so used + free + HDR * (blocks) == end - start + 1.  Any pointer may be NULL.  Nothing is allocated yet means one free block. */
void v32_heap_info(int *start, int *end, int *used, int *free_words, int *largest)
{
    int u = 0, f = 0, big = 0;
    blk *b;

    if (!first)
        heap_init();
    for (b = first; b; b = next_of(b)) {
        if (b->free) {
            f += b->size;
            if (b->size > big)
                big = b->size;
        } else {
            u += b->size;
        }
    }
    if (start)
        *start = (int)heap_start;
    if (end)
        *end = (int)heap_end;
    if (used)
        *used = u;
    if (free_words)
        *free_words = f;
    if (largest)
        *largest = big;
}

/* ------------------------------------------------------------- arithmetic */

int abs(int v) { return v < 0 ? -v : v; }
long labs(long v) { return v < 0 ? -v : v; }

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

long strtoll(const char *s, char **end, int base) { return strtol(s, end, base); }
unsigned long strtoull(const char *s, char **end, int base) { return strtoul(s, end, base); }
int atoi(const char *s) { return (int)strtol(s, NULL, 10); }
long atol(const char *s) { return strtol(s, NULL, 10); }
long atoll(const char *s) { return strtol(s, NULL, 10); }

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
double atof(const char *s) { return strtof(s, NULL); }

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

void _Exit(int status)
{
    __v32_exit_status = status;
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

void abort(void)
{
    _Exit(134);
}


