/* string.c -- <string.h>.  Characters are words. */
#include <string.h>
#include <stdlib.h>
#include <errno.h>

void *memcpy(void *dst, const void *src, size_t n)
{
    if (n) {
        asm
        {
            "mov CR, {n}"
            "mov DR, {dst}"
            "mov SR, {src}"
            "movs"
        }
    }
    return dst;
}

void *memmove(void *dst, const void *src, size_t n)
{
    int *d = (int *)dst;
    const int *s = (const int *)src;
    if (d < s || d >= s + n) {
        memcpy(dst, src, n);
    } else {
        while (n--)
            d[n] = s[n];
    }
    return dst;
}

void *memset(void *dst, int c, size_t n)
{
    if (n) {
        asm
        {
            "mov CR, {n}"
            "mov DR, {dst}"
            "mov SR, {c}"
            "sets"
        }
    }
    return dst;
}

int memcmp(const void *a, const void *b, size_t n)
{
    const unsigned *p = (const unsigned *)a, *q = (const unsigned *)b;
    for (; n; n--, p++, q++)
        if (*p != *q)
            return *p < *q ? -1 : 1;
    return 0;
}

void *memchr(const void *p, int c, size_t n)
{
    const int *s = (const int *)p;
    for (; n; n--, s++)
        if (*s == c)
            return (void *)s;
    return NULL;
}

size_t strlen(const char *s)
{
    const char *p = s;
    while (*p)
        p++;
    return p - s;
}

size_t strnlen(const char *s, size_t max)
{
    size_t n = 0;
    while (n < max && s[n])
        n++;
    return n;
}

char *strcpy(char *dst, const char *src)
{
    char *d = dst;
    while ((*d++ = *src++))
        ;
    return dst;
}

char *strncpy(char *dst, const char *src, size_t n)
{
    size_t i = 0;
    for (; i < n && src[i]; i++)
        dst[i] = src[i];
    for (; i < n; i++)
        dst[i] = 0;
    return dst;
}

char *strcat(char *dst, const char *src)
{
    strcpy(dst + strlen(dst), src);
    return dst;
}

char *strncat(char *dst, const char *src, size_t n)
{
    char *d = dst + strlen(dst);
    size_t i = 0;
    for (; i < n && src[i]; i++)
        d[i] = src[i];
    d[i] = 0;
    return dst;
}

int strcmp(const char *a, const char *b)
{
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return (int)((unsigned)*a < (unsigned)*b ? -1 : (unsigned)*a > (unsigned)*b);
}

int strncmp(const char *a, const char *b, size_t n)
{
    for (; n; n--, a++, b++) {
        if (*a != *b)
            return (unsigned)*a < (unsigned)*b ? -1 : 1;
        if (!*a)
            return 0;
    }
    return 0;
}

int strcoll(const char *a, const char *b)
{
    return strcmp(a, b);
}

char *strchr(const char *s, int c)
{
    for (;; s++) {
        if (*s == c)
            return (char *)s;
        if (!*s)
            return NULL;
    }
}

char *strrchr(const char *s, int c)
{
    const char *last = NULL;
    for (;; s++) {
        if (*s == c)
            last = s;
        if (!*s)
            return (char *)last;
    }
}

char *strstr(const char *hay, const char *needle)
{
    size_t n = strlen(needle);
    if (!n)
        return (char *)hay;
    for (; *hay; hay++)
        if (*hay == *needle && !strncmp(hay, needle, n))
            return (char *)hay;
    return NULL;
}

size_t strspn(const char *s, const char *accept)
{
    size_t n = 0;
    while (s[n] && strchr(accept, s[n]))
        n++;
    return n;
}

size_t strcspn(const char *s, const char *reject)
{
    size_t n = 0;
    while (s[n] && !strchr(reject, s[n]))
        n++;
    return n;
}

char *strpbrk(const char *s, const char *accept)
{
    s += strcspn(s, accept);
    return *s ? (char *)s : NULL;
}

static char *strtok_next;

char *strtok(char *s, const char *delim)
{
    char *start;
    if (!s)
        s = strtok_next;
    if (!s)
        return NULL;
    s += strspn(s, delim);
    if (!*s) {
        strtok_next = NULL;
        return NULL;
    }
    start = s;
    s += strcspn(s, delim);
    if (*s) {
        *s = 0;
        strtok_next = s + 1;
    } else {
        strtok_next = NULL;
    }
    return start;
}

char *strdup(const char *s)
{
    size_t n = strlen(s) + 1;
    char *p = (char *)malloc(n);
    if (p)
        memcpy(p, s, n);
    return p;
}

char *strerror(int e)
{
    switch (e) {
    case 0: return "no error";
    case EPERM: return "operation not permitted";
    case ENOENT: return "no such file";
    case EIO: return "input/output error";
    case EBADF: return "bad file";
    case ENOMEM: return "out of memory";
    case EACCES: return "permission denied";
    case EEXIST: return "file exists";
    case EINVAL: return "invalid argument";
    case EMFILE: return "too many open files";
    case ENOSPC: return "no space left";
    case EDOM: return "argument out of domain";
    case ERANGE: return "result out of range";
    }
    return "unknown error";
}
