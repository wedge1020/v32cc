#ifndef _V32CC_HOSTED_STDLIB_H
#define _V32CC_HOSTED_STDLIB_H
#include <stddef.h>

#define EXIT_SUCCESS 0
#define EXIT_FAILURE 1
#define RAND_MAX 32767
#define MB_CUR_MAX 1

typedef struct { int quot; int rem; } div_t;
typedef struct { long quot; long rem; } ldiv_t;
#if defined(__V32CC_LONG_LONG__) && __V32CC_LONG_LONG__ == 64
typedef struct { long long quot; long long rem; } lldiv_t;       /* --long-long=64: two-word members */
#else
typedef struct { int quot; int rem; } lldiv_t;                 /* long long members: long long is the 32-bit int, spelled int so that no program gets the long-long warning */
#endif

void *malloc(size_t n);
void *calloc(size_t count, size_t size);
void *realloc(void *p, size_t n);
void free(void *p);
/* the memory malloc hands out: [start, end] in words; changeable before the first call (default 1M .. 3.75M-1: the first MWord is for globals, the last quarter for the stack) */
void v32_set_heap(void *start, void *end);
/* The allocator's state, in words (VC-9): the heap's first and last word, the payload words in allocated blocks (used) and in free blocks (free),
 * and the payload of the largest free block (the biggest malloc that can succeed).  Each block also costs a three-word header, counted in none of
 * them.  Any pointer may be NULL.  Before the first malloc the heap is one free block. */
void v32_heap_info(int *start, int *end, int *used, int *free, int *largest);

int abs(int v);
long labs(long v);
div_t div(int a, int b);
ldiv_t ldiv(long a, long b);
#if defined(__V32CC_LONG_LONG__) && __V32CC_LONG_LONG__ == 64
long long llabs(long long v);
lldiv_t lldiv(long long a, long long b);
#else
int llabs(int v);                                   /* long long llabs(long long) */
lldiv_t lldiv(int a, int b);                        /* lldiv(long long, long long) */
#endif

int atoi(const char *s);
long atol(const char *s);
#if defined(__V32CC_LONG_LONG__) && __V32CC_LONG_LONG__ == 64
long long atoll(const char *s);
#else
long atoll(const char *s);
#endif
double atof(const char *s);
long strtol(const char *s, char **end, int base);
unsigned long strtoul(const char *s, char **end, int base);
#if defined(__V32CC_LONG_LONG__) && __V32CC_LONG_LONG__ == 64
long long strtoll(const char *s, char **end, int base);
unsigned long long strtoull(const char *s, char **end, int base);
#else
long strtoll(const char *s, char **end, int base);
unsigned long strtoull(const char *s, char **end, int base);
#endif
double strtod(const char *s, char **end);
float strtof(const char *s, char **end);
long double strtold(const char *s, char **end);      /* long double is a float too: the same as strtod */

int rand(void);
void srand(unsigned seed);

void qsort(void *base, size_t n, size_t size, int (*cmp)(const void *, const void *));
void *bsearch(const void *key, const void *base, size_t n, size_t size, int (*cmp)(const void *, const void *));

void exit(int status);
void _Exit(int status);
void abort(void);
char *realpath(const char *path, char *resolved);     /* POSIX; see libc/posix.c for a kernel without getcwd */
int atexit(void (*fn)(void));
void quick_exit(int status);                        /* runs the at_quick_exit handlers, then _Exit; no atexit handlers */
int at_quick_exit(void (*fn)(void));                /* up to 32 handlers, like atexit */
/* multibyte characters: C locale, a char and a wchar_t are both a word, so the conversions are the identity (no shift state) */
int mblen(const char *s, size_t n);
int mbtowc(wchar_t *pwc, const char *s, size_t n);
int wctomb(char *s, wchar_t wc);
size_t mbstowcs(wchar_t *pwcs, const char *s, size_t n);
size_t wcstombs(char *s, const wchar_t *pwcs, size_t n);
/* any alignment is met by malloc (everything is a word); size must be a multiple of alignment, else NULL with EINVAL */
void *aligned_alloc(size_t alignment, size_t size);
char *getenv(const char *name);
int setenv(const char *name, const char *value, int overwrite);
int putenv(char *string);
int unsetenv(const char *name);
int clearenv(void);
void v32_set_environ(char **envp);           /* where the kernel's environment block is handed over before main runs */

long random(void);
void srandom(unsigned seed);
int rand_r(unsigned *seed);
double drand48(void);
long lrand48(void);
void srand48(long seed);
int mkstemp(char *tmpl);
int system(const char *cmd);

#endif
