/* stdlib.c -- <stdlib.h>: allocator, number conversions, rand, qsort, exit. */
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include "v32lock.h"
#include <sys/syscall.h>
#include <limits.h>
#include <stdio.h>

/* ------------------------------------------------------------------ malloc
 * Blocks follow each other in [heap_start, heap_end]; each has a header of three words: its payload size, whether it
 * is free, and the block before it.  Split on allocation, merge with both neighbours on free (two neighbours are never both
 * free).  The free blocks are also on a list, linked through their payload, so a search looks at the holes and not at every block;
 * the smallest hole that fits is taken (best fit), which keeps the heap from growing while there is room in it.
 *
 * Where the heap is:
 *   - a fixed region, when the program (or a harness) called v32_set_heap, or when there is no kernel: by default all RAM
 *     from 1 M words to the stack;
 *   - grown on demand with sbrk, when there is a kernel (v32nix) and nobody set a region.  The heap then starts empty at the
 *     break and grows by at least GROW_WORDS at a time; a free block at the end of at least TRIM_WORDS is given back.  Under a
 *     window-and-swap kernel the break is what moves at every switch, so a program's image is the heap it uses, not the heap
 *     it might use (v32nix D46).
 *
 * (Until 2026-11 the search was next-fit over all blocks, limited to 64 of them in sbrk mode so that it stayed linear; holes further
 * back were never reused and v32as's heap on v32nix grew to 1.4 times what it holds.) */

typedef struct blk {
    int size;
    int free;
    struct blk *prev;
} blk;
#define HDR 3
#define MINPAY 2                    /* a free block's payload holds the two links of the free list */
#define GROW_WORDS 4096
#define TRIM_WORDS 16384

static int *heap_start = (int *)(1 * 1024 * 1024);
static int *heap_end = (int *)(4 * 1024 * 1024 - 256 * 1024 - 1);        /* the last 256K words are the stack */
static blk *first;
static blk *last;           /* the block at the end of the heap */
static blk *flist;          /* the free blocks: the first one; payload word 0 = the next one, word 1 = the one before */
static int heap_fixed;      /* v32_set_heap was called */
static int heap_mode;       /* 0 = not decided yet, 1 = fixed region, 2 = sbrk */

#define FNEXT(b) (((blk **)((int *)(b) + HDR))[0])
#define FPREV(b) (((blk **)((int *)(b) + HDR))[1])

int __v32_have_kernel(void);
void *sbrk(int increment);

void v32_set_heap(void *start, void *end)
{
    heap_start = (int *)start;
    heap_end = (int *)end;
    first = last = flist = NULL;
    heap_fixed = 1;
    heap_mode = 0;
}

static blk *next_of(blk *b)
{
    int *n = (int *)b + HDR + b->size;
    return n + HDR <= heap_end ? (blk *)n : NULL;
}

static void fl_add(blk *b)
{
    FNEXT(b) = flist;
    FPREV(b) = NULL;
    if (flist)
        FPREV(flist) = b;
    flist = b;
}

static void fl_del(blk *b)
{
    if (FPREV(b))
        FNEXT(FPREV(b)) = FNEXT(b);
    else
        flist = FNEXT(b);
    if (FNEXT(b))
        FPREV(FNEXT(b)) = FPREV(b);
}

static void heap_init(void)
{
    if (!heap_fixed && __v32_have_kernel()) {
        int *brk = (int *)sbrk(0);
        if (brk != (int *)-1) {
            heap_mode = 2;                  /* empty until the first malloc grows it */
            heap_start = brk;
            heap_end = brk - 1;
            first = last = flist = NULL;
            return;
        }
    }
    heap_mode = 1;
    first = (blk *)heap_start;
    first->size = (heap_end - heap_start + 1) - HDR;
    first->free = 1;
    first->prev = NULL;
    last = first;
    flist = NULL;
    fl_add(first);
}

/* sbrk mode: make room for a block of n words at the end; 1 if done */
static int heap_grow(int n)
{
    int want, *r;
    if (heap_mode != 2)
        return 0;
    want = n + HDR;
    if (last && last->free)
        want -= last->size + HDR;           /* the free block at the end grows into the new words */
    if (want < GROW_WORDS)
        want = GROW_WORDS;
    r = (int *)sbrk(want);
    if (r == (int *)-1)
        return 0;
    if (r != heap_end + 1) {
        /* someone else moved the break: the words between are not ours; a used block covers them */
        int gap = (int)(r - (heap_end + 1));
        blk *g;
        if (gap < HDR || !first) {
            if (!first && gap >= 0) {       /* nothing allocated yet: just start the heap here */
                heap_start = r;
                heap_end = r - 1;
            } else {
                return 0;
            }
        } else {
            g = (blk *)(heap_end + 1);
            g->size = gap - HDR;
            g->free = 0;
            g->prev = last;
            last = g;
            heap_end = r - 1;
        }
    }
    if (last && last->free) {
        last->size += want;                 /* (already on the free list) */
    } else {
        blk *b = (blk *)(heap_end + 1);
        b->size = want - HDR;
        b->free = 1;
        b->prev = last;
        if (!first)
            first = b;
        last = b;
        fl_add(b);
    }
    heap_end += want;
    return 1;
}

/* sbrk mode: a big free block at the end goes back to the kernel (only the part beyond GROW_WORDS) */
static void heap_trim(void)
{
    int give;
    if (heap_mode != 2 || !last || !last->free || last->size < TRIM_WORDS || __threaded)
        return;                         /* threaded: the heap only grows, so a thread's stack never moves */
    give = last->size - GROW_WORDS;
    if (sbrk(-give) == (void *)-1)
        return;
    last->size -= give;
    heap_end -= give;
}

/* Cut a block that is not on the free list (a used one, or one just taken off it) to n words; what is left becomes a free block, joined
 * to the free block behind it if there is one. */
static void carve(blk *b, int n)
{
    if (b->size >= n + HDR + MINPAY) {
        blk *rest = (blk *)((int *)b + HDR + n);
        blk *after;
        rest->size = b->size - n - HDR;
        rest->free = 1;
        rest->prev = b;
        b->size = n;
        after = next_of(rest);
        if (after && after->free) {
            fl_del(after);
            if (last == after)
                last = rest;
            rest->size += HDR + after->size;
            after = next_of(rest);
        }
        if (after)
            after->prev = rest;
        if (last == b)
            last = rest;
        fl_add(rest);
    }
}

/* the smallest free block of at least n words (an exact fit ends the search), or NULL */
static blk *best_fit(int n)
{
    blk *b, *best = NULL;
    for (b = flist; b; b = FNEXT(b)) {
        if (b->size >= n && (!best || b->size < best->size)) {
            best = b;
            if (b->size == n)
                break;
        }
    }
    return best;
}

static void *malloc_u(size_t n)
{
    blk *b;
    if (!heap_mode)
        heap_init();
    if (n < MINPAY)
        n = MINPAY;
    b = best_fit((int)n);
    if (!b && heap_grow((int)n))
        b = best_fit((int)n);
    if (!b) {
        errno = ENOMEM;
        return NULL;
    }
    fl_del(b);
    carve(b, (int)n);
    b->free = 0;
    return (int *)b + HDR;
}

static void free_u(void *p)
{
    blk *b, *nx, *pv;
    if (!p)
        return;
    b = (blk *)((int *)p - HDR);
    b->free = 1;
    nx = next_of(b);
    if (nx && nx->free) {
        fl_del(nx);
        if (last == nx)
            last = b;
        b->size += HDR + nx->size;
        nx = next_of(b);
        if (nx)
            nx->prev = b;
    }
    pv = b->prev;
    if (pv && pv->free) {
        if (last == b)
            last = pv;
        pv->size += HDR + b->size;          /* pv is on the list already */
        nx = next_of(pv);
        if (nx)
            nx->prev = pv;
        b = pv;
    } else {
        fl_add(b);
    }
    if (b == last)
        heap_trim();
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

/* Make the used block b hold n words by merging it with the free blocks next to it, without a second allocation: the free block after
 * it (it grows in place), and the free block before it (the data slides down).  Returns the payload, or NULL when the neighbours are
 * too small.  malloc + copy + free needs the old and the new block at once and, at the end of an sbrk heap, grows the heap by a whole new
 * block while the hole below stays empty (v32as on v32nix: a buffer growing past a hole left by an earlier one). */
static void *merge_here(blk *b, int n)
{
    blk *nx = next_of(b), *pv = b->prev, *after;
    int fwd = nx && nx->free ? HDR + nx->size : 0;
    int back = pv && pv->free ? HDR + pv->size : 0;
    int len = b->size;
    if (len + fwd >= n)
        back = 0;                           /* the block does not have to move */
    else if (len + fwd + back < n)
        return NULL;
    if (fwd) {
        fl_del(nx);
        if (last == nx)
            last = b;
        b->size += fwd;
        after = next_of(b);
        if (after)
            after->prev = b;
    }
    if (back) {
        int total = pv->size + HDR + b->size;
        fl_del(pv);
        memmove((int *)pv + HDR, (int *)b + HDR, len);      /* b's header is overwritten: everything it held is in locals */
        if (last == b)
            last = pv;
        pv->size = total;
        pv->free = 0;
        after = next_of(pv);
        if (after)
            after->prev = pv;
        b = pv;
    }
    carve(b, n);
    return (int *)b + HDR;
}

static void *realloc_u(void *p, size_t n)
{
    blk *b, *nx, *pv;
    void *q;
    if (!p)
        return malloc_u(n);
    if (n == 0) {
        free_u(p);
        return NULL;
    }
    if (n < MINPAY)
        n = MINPAY;
    b = (blk *)((int *)p - HDR);
    if (b->size >= (int)n) {
        carve(b, (int)n);
        if (last && last->free)
            heap_trim();                    /* the tail that was cut off may be the end of the heap */
        return p;
    }
    q = merge_here(b, (int)n);
    if (q)
        return q;
    nx = next_of(b);
    pv = b->prev;
    if (heap_mode == 2 && (!nx || (nx->free && !next_of(nx)))) {
        /* sbrk mode, the block is the last one (or only a free block follows it): grow the heap behind it, and merge, instead of
         * malloc + copy (a buffer that doubles: v32as reading its input).  A free block before it is used first: only the rest is grown. */
        int need = (int)n - b->size - (pv && pv->free ? HDR + pv->size : 0);
        if (need < 1)
            need = 1;
        if (heap_grow(need)) {
            q = merge_here(b, (int)n);
            if (q)
                return q;
        }
    }
    q = malloc_u(n);
    if (!q)
        return NULL;
    memcpy(q, p, b->size);
    free_u(p);
    return q;
}

/* What the allocator holds, for a MEM command or a monitor (VC-9).  Words of payload: the three-word headers are in none of used, free or
 * largest, so used + free + HDR * (blocks) == end - start + 1.  Any pointer may be NULL.  Nothing is allocated yet means one free block
 * (a fixed region) or no block at all (sbrk mode: end == start - 1). */
static void v32_heap_info_u(int *start, int *end, int *used, int *free_words, int *largest)
{
    int u = 0, f = 0, big = 0;
    blk *b;

    if (!heap_mode)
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

/* Once there is a second thread these take __v32_heap_lock (v32lock.h); calloc and aligned_alloc go through malloc. */
int __v32_heap_lock;

void *malloc(size_t n)
{
    void *p;
    int took = __threaded;
    if (took) __v32_lock(&__v32_heap_lock);
    p = malloc_u(n);
    if (took) __v32_unlock(&__v32_heap_lock);
    return p;
}

void free(void *p)
{
    int took = __threaded;
    if (took) __v32_lock(&__v32_heap_lock);
    free_u(p);
    if (took) __v32_unlock(&__v32_heap_lock);
}

void *realloc(void *p, size_t n)
{
    void *q;
    int took = __threaded;
    if (took) __v32_lock(&__v32_heap_lock);
    q = realloc_u(p, n);
    if (took) __v32_unlock(&__v32_heap_lock);
    return q;
}

void v32_heap_info(int *start, int *end, int *used, int *free_words, int *largest)
{
    int took = __threaded;
    if (took) __v32_lock(&__v32_heap_lock);
    v32_heap_info_u(start, end, used, free_words, largest);
    if (took) __v32_unlock(&__v32_heap_lock);
}

/* ------------------------------------------------------------- arithmetic */

int abs(int v) { return v < 0 ? -v : v; }
long labs(long v) { return v < 0 ? -v : v; }
int llabs(int v) { return v < 0 ? -v : v; }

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

lldiv_t lldiv(int a, int b)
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


