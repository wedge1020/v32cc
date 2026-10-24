/* misc.c -- small things from the POSIX and BSD string and library headers. */
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include <ctype.h>
#include <libgen.h>
#include <locale.h>
#include <setjmp.h>
#include <errno.h>

int strcasecmp(const char *a, const char *b)
{
    int d;
    while ((d = tolower((unsigned char)*a) - tolower((unsigned char)*b)) == 0 && *a) {
        a++;
        b++;
    }
    return d;
}

int strncasecmp(const char *a, const char *b, size_t n)
{
    int d = 0;
    while (n-- > 0) {
        d = tolower((unsigned char)*a) - tolower((unsigned char)*b);
        if (d || !*a)
            break;
        a++;
        b++;
    }
    return d;
}

void bzero(void *p, size_t n) { memset(p, 0, n); }
void bcopy(const void *src, void *dst, size_t n) { memmove(dst, src, n); }
int bcmp(const void *a, const void *b, size_t n) { return memcmp(a, b, n); }
char *index(const char *s, int c) { return strchr(s, c); }
char *rindex(const char *s, int c) { return strrchr(s, c); }

char *strtok_r(char *s, const char *delim, char **save)
{
    char *end;
    if (!s)
        s = *save;
    s += strspn(s, delim);
    if (!*s) {
        *save = s;
        return NULL;
    }
    end = s + strcspn(s, delim);
    if (*end)
        *end++ = 0;
    *save = end;
    return s;
}

char *strsep(char **sp, const char *delim)
{
    char *s = *sp, *end;
    if (!s)
        return NULL;
    end = s + strcspn(s, delim);
    if (*end)
        *end++ = 0;
    else
        end = NULL;
    *sp = end;
    return s;
}

char *strndup(const char *s, size_t n)
{
    size_t len = strnlen(s, n);
    char *p = (char *)malloc(len + 1);
    if (p) {
        memcpy(p, s, len);
        p[len] = 0;
    }
    return p;
}

char *stpcpy(char *dst, const char *src)
{
    while ((*dst = *src++) != 0)
        dst++;
    return dst;
}

size_t strlcpy(char *dst, const char *src, size_t size)
{
    size_t n = strlen(src);
    if (size) {
        size_t c = n < size - 1 ? n : size - 1;
        memcpy(dst, src, c);
        dst[c] = 0;
    }
    return n;
}

size_t strlcat(char *dst, const char *src, size_t size)
{
    size_t dl = strnlen(dst, size), sl = strlen(src);
    if (dl == size)
        return size + sl;
    strlcpy(dst + dl, src, size - dl);
    return dl + sl;
}

void *memccpy(void *dst, const void *src, int c, size_t n)
{
    int *d = (int *)dst;
    const int *s = (const int *)src;
    while (n-- > 0) {
        *d = *s++;
        if (*d++ == c)
            return d;
    }
    return NULL;
}


int strerror_r(int errnum, char *buf, size_t n)
{
    const char *m = strerror(errnum);
    if (strlen(m) >= n) {
        if (n)
            strlcpy(buf, m, n);
        return ERANGE;
    }
    strcpy(buf, m);
    return 0;
}

char *basename(char *path)
{
    char *end, *p;
    if (!path || !*path)
        return ".";
    end = path + strlen(path);
    while (end > path + 1 && end[-1] == '/')
        *--end = 0;
    if (end == path + 1 && *path == '/')
        return path;
    p = strrchr(path, '/');
    return p ? p + 1 : path;
}

char *dirname(char *path)
{
    char *end, *p;
    if (!path || !*path)
        return ".";
    end = path + strlen(path);
    while (end > path + 1 && end[-1] == '/')
        *--end = 0;
    p = strrchr(path, '/');
    if (!p)
        return ".";
    while (p > path && p[-1] == '/')
        p--;
    if (p == path)
        return "/";
    *p = 0;
    return path;
}

char *setlocale(int category, const char *locale)
{
    (void)category;
    if (!locale || !*locale || strcmp(locale, "C") == 0 || strcmp(locale, "POSIX") == 0)
        return "C";
    return NULL;
}

struct lconv *localeconv(void)
{
    static struct lconv lc = { ".", "", "" };
    return &lc;
}

/* random numbers beyond rand() */
static unsigned rnd_state = 1;
void srandom(unsigned seed) { rnd_state = seed ? seed : 1; }

long random(void)
{
    rnd_state = rnd_state * 1103515245u + 12345u;
    return (long)((rnd_state >> 1) & 0x7FFFFFFF);
}

int rand_r(unsigned *seed)
{
    *seed = *seed * 1103515245u + 12345u;
    return (int)((*seed >> 16) & 0x7FFF);
}

static unsigned long long_state = 0x1234ABCDu;
void srand48(long seed) { long_state = (unsigned long)seed * 0x5DEECE6u + 11u; }

double drand48(void)
{
    long_state = long_state * 1103515245u + 12345u;
    return (double)((long_state >> 8) & 0xFFFFFF) / 16777216.0;
}

long lrand48(void)
{
    long_state = long_state * 1103515245u + 12345u;
    return (long)((long_state >> 1) & 0x7FFFFFFF);
}

int mkstemp(char *tmpl)
{
    extern int open(const char *, int, ...);
    static int counter = 1;
    size_t n = strlen(tmpl);
    int i, fd;
    if (n < 6 || strcmp(tmpl + n - 6, "XXXXXX") != 0) {
        errno = EINVAL;
        return -1;
    }
    for (i = 0; i < 1000; i++) {
        int v = counter++;
        int k;
        for (k = 0; k < 6; k++) {
            tmpl[n - 1 - k] = "0123456789abcdefghijklmnopqrstuvwxyz"[v % 36];
            v /= 36;
        }
        fd = open(tmpl, 0102 | 0200, 0600);         /* O_RDWR | O_CREAT | O_EXCL */
        if (fd >= 0 || errno != EEXIST)
            return fd;
    }
    return -1;
}

