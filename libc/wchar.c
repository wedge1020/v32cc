/* wchar.c -- <wchar.h> and <wctype.h> without wide streams.  A wchar_t and a char are both one word and the locale is "C",
 * so the multibyte conversions are the identity and the wcs/wmem functions are the str/mem functions on the same words. */
#include <wchar.h>
#include <wctype.h>
#include <string.h>
#include <ctype.h>
#include <stdlib.h>

wint_t btowc(int c) { return c == -1 ? WEOF : (wint_t)c; }
int wctob(wint_t c) { return c == WEOF ? -1 : (int)c; }
int mbsinit(const mbstate_t *ps) { return !ps || ps->__state == 0; }

size_t mbrtowc(wchar_t *pwc, const char *s, size_t n, mbstate_t *ps)
{
    (void)ps;
    if (!s)
        return 0;
    if (n == 0)
        return (size_t)-2;
    if (pwc)
        *pwc = (wchar_t)*s;
    return *s ? 1 : 0;
}

size_t mbrlen(const char *s, size_t n, mbstate_t *ps) { return mbrtowc(NULL, s, n, ps); }

size_t wcrtomb(char *s, wchar_t wc, mbstate_t *ps)
{
    (void)ps;
    if (s)
        *s = (char)wc;
    return 1;
}

size_t mbsrtowcs(wchar_t *dst, const char **src, size_t len, mbstate_t *ps)
{
    size_t i;
    const char *s = *src;
    (void)ps;
    for (i = 0; !dst || i < len; i++) {
        if (dst)
            dst[i] = (wchar_t)s[i];
        if (!s[i]) {
            if (dst)
                *src = NULL;
            return i;
        }
    }
    *src = s + len;
    return len;
}

size_t wcsrtombs(char *dst, const wchar_t **src, size_t len, mbstate_t *ps)
{
    size_t i;
    const wchar_t *s = *src;
    (void)ps;
    for (i = 0; !dst || i < len; i++) {
        if (dst)
            dst[i] = (char)s[i];
        if (!s[i]) {
            if (dst)
                *src = NULL;
            return i;
        }
    }
    *src = s + len;
    return len;
}

size_t wcslen(const wchar_t *s) { return strlen((const char *)s); }
wchar_t *wcscpy(wchar_t *dst, const wchar_t *src) { return (wchar_t *)strcpy((char *)dst, (const char *)src); }
wchar_t *wcsncpy(wchar_t *dst, const wchar_t *src, size_t n) { return (wchar_t *)strncpy((char *)dst, (const char *)src, n); }
wchar_t *wcscat(wchar_t *dst, const wchar_t *src) { return (wchar_t *)strcat((char *)dst, (const char *)src); }
wchar_t *wcsncat(wchar_t *dst, const wchar_t *src, size_t n) { return (wchar_t *)strncat((char *)dst, (const char *)src, n); }
wchar_t *wcschr(const wchar_t *s, wchar_t c) { return (wchar_t *)strchr((const char *)s, (int)c); }
wchar_t *wcsrchr(const wchar_t *s, wchar_t c) { return (wchar_t *)strrchr((const char *)s, (int)c); }
wchar_t *wcsstr(const wchar_t *hay, const wchar_t *needle) { return (wchar_t *)strstr((const char *)hay, (const char *)needle); }
size_t wcsspn(const wchar_t *s, const wchar_t *accept) { return strspn((const char *)s, (const char *)accept); }
size_t wcscspn(const wchar_t *s, const wchar_t *reject) { return strcspn((const char *)s, (const char *)reject); }
wchar_t *wcspbrk(const wchar_t *s, const wchar_t *accept) { return (wchar_t *)strpbrk((const char *)s, (const char *)accept); }

/* the comparisons order wchar_t values as signed (strcmp and memcmp order words as unsigned) */
int wcscmp(const wchar_t *a, const wchar_t *b)
{
    for (; *a == *b; a++, b++)
        if (!*a)
            return 0;
    return *a < *b ? -1 : 1;
}

int wcsncmp(const wchar_t *a, const wchar_t *b, size_t n)
{
    for (; n; n--, a++, b++) {
        if (*a != *b)
            return *a < *b ? -1 : 1;
        if (!*a)
            return 0;
    }
    return 0;
}

wchar_t *wmemcpy(wchar_t *dst, const wchar_t *src, size_t n) { return (wchar_t *)memcpy(dst, src, n); }
wchar_t *wmemmove(wchar_t *dst, const wchar_t *src, size_t n) { return (wchar_t *)memmove(dst, src, n); }
wchar_t *wmemset(wchar_t *dst, wchar_t c, size_t n) { return (wchar_t *)memset(dst, (int)c, n); }
wchar_t *wmemchr(const wchar_t *s, wchar_t c, size_t n) { return (wchar_t *)memchr(s, (int)c, n); }

int wmemcmp(const wchar_t *a, const wchar_t *b, size_t n)
{
    for (; n; n--, a++, b++)
        if (*a != *b)
            return *a < *b ? -1 : 1;
    return 0;
}

/* ------------------------------------------------------------------ wctype.h */

int iswalnum(wint_t c) { return isalnum((int)c); }
int iswalpha(wint_t c) { return isalpha((int)c); }
int iswblank(wint_t c) { return isblank((int)c); }
int iswcntrl(wint_t c) { return iscntrl((int)c); }
int iswdigit(wint_t c) { return isdigit((int)c); }
int iswgraph(wint_t c) { return isgraph((int)c); }
int iswlower(wint_t c) { return islower((int)c); }
int iswprint(wint_t c) { return isprint((int)c); }
int iswpunct(wint_t c) { return ispunct((int)c); }
int iswspace(wint_t c) { return isspace((int)c); }
int iswupper(wint_t c) { return isupper((int)c); }
int iswxdigit(wint_t c) { return isxdigit((int)c); }
wint_t towlower(wint_t c) { return (wint_t)tolower((int)c); }
wint_t towupper(wint_t c) { return (wint_t)toupper((int)c); }

static const char *const class_names[12] = {
    "alnum", "alpha", "blank", "cntrl", "digit", "graph", "lower", "print", "punct", "space", "upper", "xdigit"
};

wctype_t wctype(const char *property)
{
    int i;
    for (i = 0; i < 12; i++)
        if (!strcmp(property, class_names[i]))
            return i + 1;
    return 0;
}

int iswctype(wint_t c, wctype_t desc)
{
    switch (desc) {
    case 1: return iswalnum(c);
    case 2: return iswalpha(c);
    case 3: return iswblank(c);
    case 4: return iswcntrl(c);
    case 5: return iswdigit(c);
    case 6: return iswgraph(c);
    case 7: return iswlower(c);
    case 8: return iswprint(c);
    case 9: return iswpunct(c);
    case 10: return iswspace(c);
    case 11: return iswupper(c);
    case 12: return iswxdigit(c);
    }
    return 0;
}

wctrans_t wctrans(const char *property)
{
    if (!strcmp(property, "tolower")) return 1;
    if (!strcmp(property, "toupper")) return 2;
    return 0;
}

wint_t towctrans(wint_t c, wctrans_t desc)
{
    if (desc == 1) return towlower(c);
    if (desc == 2) return towupper(c);
    return c;
}
