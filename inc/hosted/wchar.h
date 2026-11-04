#ifndef _V32CC_HOSTED_WCHAR_H
#define _V32CC_HOSTED_WCHAR_H
/* <wchar.h> (C99), the part that does not need wide streams or wide number parsing.
 *
 * On this machine a char is a whole 32-bit word and so is a wchar_t (<stddef.h>: int).  The execution character set is the C
 * locale, one char per character, so every conversion between multibyte and wide characters is the identity and the conversion
 * state (mbstate_t) never holds anything.  The wcs* and wmem* functions are the str* and mem* functions on the same words
 * (wcscmp and wmemcmp compare as signed wchar_t, as C says).
 *
 * Not provided: the wide stdio functions (fwprintf, fgetwc, ..., fwide), wcstod, wcstol and friends, wcsftime, wcscoll, wcsxfrm, wcstok,
 * wprintf/wscanf and the vw forms.  wint_t is unsigned int and WEOF is 0xFFFFFFFF. */
#include <stddef.h>

#ifndef _V32CC_WINT_T
#define _V32CC_WINT_T
typedef unsigned int wint_t;
#endif
#define WEOF 0xFFFFFFFFu
#ifndef WCHAR_MIN
#define WCHAR_MIN (-2147483647 - 1)
#define WCHAR_MAX 2147483647
#endif
#ifndef WINT_MIN
#define WINT_MIN 0u
#define WINT_MAX 4294967295u
#endif

typedef struct { int __state; } mbstate_t;       /* always 0: no shift states */

wint_t btowc(int c);
int wctob(wint_t c);
int mbsinit(const mbstate_t *ps);
size_t mbrlen(const char *s, size_t n, mbstate_t *ps);
size_t mbrtowc(wchar_t *pwc, const char *s, size_t n, mbstate_t *ps);
size_t wcrtomb(char *s, wchar_t wc, mbstate_t *ps);
size_t mbsrtowcs(wchar_t *dst, const char **src, size_t len, mbstate_t *ps);
size_t wcsrtombs(char *dst, const wchar_t **src, size_t len, mbstate_t *ps);

size_t wcslen(const wchar_t *s);
wchar_t *wcscpy(wchar_t *dst, const wchar_t *src);
wchar_t *wcsncpy(wchar_t *dst, const wchar_t *src, size_t n);
wchar_t *wcscat(wchar_t *dst, const wchar_t *src);
wchar_t *wcsncat(wchar_t *dst, const wchar_t *src, size_t n);
int wcscmp(const wchar_t *a, const wchar_t *b);
int wcsncmp(const wchar_t *a, const wchar_t *b, size_t n);
wchar_t *wcschr(const wchar_t *s, wchar_t c);
wchar_t *wcsrchr(const wchar_t *s, wchar_t c);
wchar_t *wcsstr(const wchar_t *hay, const wchar_t *needle);
size_t wcsspn(const wchar_t *s, const wchar_t *accept);
size_t wcscspn(const wchar_t *s, const wchar_t *reject);
wchar_t *wcspbrk(const wchar_t *s, const wchar_t *accept);

wchar_t *wmemcpy(wchar_t *dst, const wchar_t *src, size_t n);
wchar_t *wmemmove(wchar_t *dst, const wchar_t *src, size_t n);
wchar_t *wmemset(wchar_t *dst, wchar_t c, size_t n);
int wmemcmp(const wchar_t *a, const wchar_t *b, size_t n);
wchar_t *wmemchr(const wchar_t *s, wchar_t c, size_t n);

#endif
