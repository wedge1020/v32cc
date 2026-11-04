#ifndef _V32CC_HOSTED_WCTYPE_H
#define _V32CC_HOSTED_WCTYPE_H
/* <wctype.h> (C99) for the C locale: the classes are those of <ctype.h> (ASCII), so every wide character above 127 is in no class
 * and has no case mapping. */
#include <stddef.h>

#ifndef _V32CC_WINT_T
#define _V32CC_WINT_T
typedef unsigned int wint_t;
#endif
#ifndef WEOF
#define WEOF 0xFFFFFFFFu
#endif
typedef int wctype_t;
typedef int wctrans_t;

int iswalnum(wint_t c);
int iswalpha(wint_t c);
int iswblank(wint_t c);
int iswcntrl(wint_t c);
int iswdigit(wint_t c);
int iswgraph(wint_t c);
int iswlower(wint_t c);
int iswprint(wint_t c);
int iswpunct(wint_t c);
int iswspace(wint_t c);
int iswupper(wint_t c);
int iswxdigit(wint_t c);
wint_t towlower(wint_t c);
wint_t towupper(wint_t c);

/* wctype: "alnum" "alpha" "blank" "cntrl" "digit" "graph" "lower" "print" "punct" "space" "upper" "xdigit"; 0 for any other name.
 * wctrans: "tolower" "toupper"; 0 for any other name. */
wctype_t wctype(const char *property);
int iswctype(wint_t c, wctype_t desc);
wctrans_t wctrans(const char *property);
wint_t towctrans(wint_t c, wctrans_t desc);

#endif
