/* string.c -- <string.h>.  Characters are words. */
#include <string.h>
#include <stdio.h>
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

/* C locale: the transformation is a copy (so strcmp of the results orders like strcoll) */
size_t strxfrm(char *dst, const char *src, size_t n)
{
    size_t len = strlen(src);
    if (n) {
        size_t i;
        for (i = 0; i < n - 1 && i < len; i++)
            dst[i] = src[i];
        dst[i] = 0;
    }
    return len;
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
    static char other[32];
    switch (e) {
    case 0: return "no error";
    case EPERM: return "operation not permitted";
    case ENOENT: return "no such file or directory";
    case ESRCH: return "no such process";
    case EINTR: return "interrupted system call";
    case EIO: return "input/output error";
    case ENXIO: return "no such device or address";
    case E2BIG: return "argument list too long";
    case ENOEXEC: return "exec format error";
    case EBADF: return "bad file descriptor";
    case ECHILD: return "no child processes";
    case EAGAIN: return "resource temporarily unavailable";
    case ENOMEM: return "out of memory";
    case EACCES: return "permission denied";
    case EFAULT: return "bad address";
    case EBUSY: return "device or resource busy";
    case EEXIST: return "file exists";
    case EXDEV: return "invalid cross-device link";
    case ENODEV: return "no such device";
    case ENOTDIR: return "not a directory";
    case EISDIR: return "is a directory";
    case EINVAL: return "invalid argument";
    case ENFILE: return "too many open files in system";
    case EMFILE: return "too many open files";
    case ENOTTY: return "inappropriate ioctl for device";
    case EFBIG: return "file too large";
    case ENOSPC: return "no space left on device";
    case ESPIPE: return "illegal seek";
    case EROFS: return "read-only file system";
    case EMLINK: return "too many links";
    case EPIPE: return "broken pipe";
    case EDOM: return "numerical argument out of domain";
    case ERANGE: return "numerical result out of range";
    case EDEADLK: return "resource deadlock avoided";
    case ENAMETOOLONG: return "file name too long";
    case ENOLCK: return "no locks available";
    case ENOSYS: return "function not implemented";
    case ENOTEMPTY: return "directory not empty";
    case ELOOP: return "too many levels of symbolic links";
    case ENOMSG: return "no message of desired type";
    case EIDRM: return "identifier removed";
    case EOVERFLOW: return "value too large for defined data type";
    case EILSEQ: return "invalid or incomplete multibyte or wide character";
    case ENOTSOCK: return "socket operation on non-socket";
    case EAFNOSUPPORT: return "address family not supported by protocol";
    case EADDRINUSE: return "address already in use";
    case ENETUNREACH: return "network is unreachable";
    case ECONNRESET: return "connection reset by peer";
    case ENOTCONN: return "transport endpoint is not connected";
    case ETIMEDOUT: return "connection timed out";
    case EINPROGRESS: return "operation in progress";
    case ECANCELED: return "operation canceled";
    case ECONNREFUSED: return "connection refused";
    case EDESTADDRREQ: return "destination address required";
    case EMSGSIZE: return "message too long";
    case ENOPROTOOPT: return "protocol not available";
    case EPROTONOSUPPORT: return "protocol not supported";
    case EOPNOTSUPP: return "operation not supported";
    case EADDRNOTAVAIL: return "cannot assign requested address";
    case EISCONN: return "transport endpoint is already connected";
    }
    snprintf(other, sizeof other, "unknown error %d", e);
    return other;
}
