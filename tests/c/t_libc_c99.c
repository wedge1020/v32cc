/* HOSTED: C99 hosted-library gaps: stdlib (llabs lldiv mb* wcstombs strtold aligned_alloc), strxfrm, freopen, timespec_get,
 * inttypes, float.h, wchar.h, wctype.h, fenv.h */
#include "check.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <time.h>
#include <errno.h>
#include <float.h>
#include <limits.h>
#include <inttypes.h>
#include <wchar.h>
#include <wctype.h>
#include <fenv.h>
#include <math.h>

static unsigned bits_of(float f) { return *(unsigned *)&f; }

int main(void)
{
    char buf[64];
    wchar_t wbuf[32];
    int i;

    /* ---- stdlib.h */
    CHECK(llabs(-5) == 5 && llabs(7) == 7 && llabs(0) == 0);
    {
        lldiv_t d = lldiv(-17, 5);
        CHECK(d.quot == -3 && d.rem == -2);
        d = lldiv(100, 7);
        CHECK(d.quot == 14 && d.rem == 2);
    }
    CHECK(mblen(NULL, 0) == 0 && mblen("a", 1) == 1 && mblen("", 1) == 0 && mblen("a", 0) == -1);
    {
        wchar_t wc = 0;
        CHECK(mbtowc(&wc, "Q", 1) == 1 && wc == 'Q');
        CHECK(mbtowc(&wc, "", 1) == 0 && wc == 0);
        CHECK(mbtowc(NULL, NULL, 0) == 0 && mbtowc(&wc, "x", 0) == -1);
        CHECK(wctomb(buf, L'z') == 1 && buf[0] == 'z' && wctomb(NULL, L'z') == 0);
        CHECK(MB_CUR_MAX == 1);
    }
    CHECK(mbstowcs(wbuf, "hello", 32) == 5 && wbuf[0] == 'h' && wbuf[4] == 'o' && wbuf[5] == 0);
    CHECK(mbstowcs(NULL, "hello", 0) == 5 && mbstowcs(wbuf, "abcdef", 3) == 3 && wbuf[2] == 'c');
    CHECK(wcstombs(buf, L"world", 64) == 5 && !strcmp(buf, "world") && wcstombs(NULL, L"abc", 0) == 3);
    {
        char *e;
        long double v = strtold("2.5e2xyz", &e);
        CHECK(v == 250.0L && !strcmp(e, "xyz"));
        CHECK(strtold("-0.125", NULL) == -0.125L);
    }
    {
        void *p = aligned_alloc(4, 16);
        CHECK(p != NULL);
        free(p);
        errno = 0;
        CHECK(aligned_alloc(4, 10) == NULL && errno == EINVAL);
        errno = 0;
        CHECK(aligned_alloc(0, 8) == NULL && errno == EINVAL);
        p = aligned_alloc(1, 1);
        CHECK(p != NULL);
        free(p);
    }

    /* ---- string.h */
    {
        char dst[8];
        CHECK(strxfrm(dst, "abc", 8) == 3 && !strcmp(dst, "abc"));
        CHECK(strxfrm(NULL, "abcdef", 0) == 6);
        CHECK(strxfrm(dst, "abcdefgh", 4) == 8 && dst[3] == 0 && dst[0] == 'a');
        CHECK(strcmp(dst, "abc") == 0);
    }

    /* ---- stdio.h: freopen */
    {
        FILE *f = fopen("fr_a.txt", "w"), *g;
        CHECK(f != NULL);
        fputs("first", f);
        g = freopen("fr_b.txt", "w", f);                 /* closes fr_a.txt, which keeps what was written */
        CHECK(g == f);
        fputs("second", f);
        fclose(f);
        f = fopen("fr_a.txt", "r");
        CHECK(f && fgets(buf, 64, f) && !strcmp(buf, "first"));
        g = freopen("fr_b.txt", "r", f);
        CHECK(g == f && fgets(buf, 64, f) && !strcmp(buf, "second") && fgetc(f) == EOF && feof(f));
        g = freopen("fr_c.txt", "r", f);                 /* a missing file: NULL, the stream is closed */
        CHECK(g == NULL);
        errno = 0;
        f = fopen("fr_a.txt", "r");
        CHECK(f != NULL && freopen(NULL, "r", f) == NULL && errno == EINVAL);
        f = freopen("fr_a.txt", "a", f);
        CHECK(f == NULL || fputs("+more", f) >= 0);
        if (f) fclose(f);
        f = fopen("fr_a.txt", "r");
        CHECK(f && fgets(buf, 64, f) && !strcmp(buf, "first+more"));
        fclose(f);
    }

    /* ---- time.h */
    {
        struct timespec ts;
        CHECK(TIME_UTC == 1);
        ts.tv_sec = -1;
        ts.tv_nsec = -1;
        CHECK(timespec_get(&ts, TIME_UTC) == TIME_UTC && ts.tv_sec >= 0 && ts.tv_nsec >= 0 && ts.tv_nsec < 1000000000);
        CHECK(timespec_get(&ts, 0) == 0 && timespec_get(&ts, 2) == 0);
    }

    /* ---- inttypes.h */
    CHECK(imaxabs(-9) == 9 && imaxabs(9) == 9);
    {
        imaxdiv_t d = imaxdiv(-17, 5);
        CHECK(d.quot == -3 && d.rem == -2);
    }
    {
        char *e;
        CHECK(strtoimax("  -123abc", &e, 10) == -123 && !strcmp(e, "abc"));
        CHECK(strtoimax("0x1f", NULL, 16) == 31 && strtoimax("077", NULL, 0) == 63);
        CHECK(strtoumax("4000000000", &e, 10) == 4000000000u && *e == 0);
        errno = 0;
        CHECK(strtoumax("99999999999", NULL, 10) == UINTMAX_MAX && errno == ERANGE);
        errno = 0;
        CHECK(strtoimax("-99999999999", NULL, 10) == INTMAX_MIN && errno == ERANGE);
    }
    sprintf(buf, "%" PRId32 " %" PRIu32 " %" PRIx32 " %" PRIX32 " %" PRIo32 " %" PRIi32, -5, 7u, 255u, 255u, 8u, 9);
    CHECK(!strcmp(buf, "-5 7 ff FF 10 9"));
    sprintf(buf, "%" PRId8 " %" PRId16 " %" PRIuLEAST8 " %" PRIxFAST16 " %" PRIdMAX " %" PRIuPTR, (int8_t)-3, (int16_t)300, (uint8_t)200, (uint16_t)4096, (intmax_t)-77, (uintptr_t)5);
    CHECK(!strcmp(buf, "-3 300 200 1000 -77 5"));
    sprintf(buf, "%" PRId64 " %" PRIu64 " %" PRIXMAX " %" PRIoLEAST32, (int64_t)-12, (uint64_t)34, (uintmax_t)255, (uint_least32_t)64);
    CHECK(!strcmp(buf, "-12 34 FF 100"));
    {
        int32_t a = 0;
        uint32_t b = 0, c = 0;
        int16_t d = 0;
        intmax_t m = 0;
        CHECK(sscanf("-42 77 ff 123 99", "%" SCNd32 " %" SCNu32 " %" SCNx32 " %" SCNd16 " %" SCNdMAX, &a, &b, &c, &d, &m) == 5);
        CHECK(a == -42 && b == 77 && c == 255 && d == 123 && m == 99);
    }

    /* ---- float.h */
    CHECK(FLT_RADIX == 2 && FLT_MANT_DIG == 24 && DBL_MANT_DIG == 24 && LDBL_MANT_DIG == 24 && FLT_DIG == 6 && DBL_DIG == 6 && LDBL_DIG == 6);
    CHECK(DECIMAL_DIG == 9 && FLT_ROUNDS == 1 && FLT_EVAL_METHOD == 0);
    CHECK(FLT_MIN_EXP == -125 && FLT_MAX_EXP == 128 && FLT_MIN_10_EXP == -37 && FLT_MAX_10_EXP == 38);
    CHECK(DBL_MIN_EXP == -125 && DBL_MAX_EXP == 128 && DBL_MIN_10_EXP == -37 && DBL_MAX_10_EXP == 38);
    CHECK(LDBL_MIN_EXP == -125 && LDBL_MAX_EXP == 128 && LDBL_MIN_10_EXP == -37 && LDBL_MAX_10_EXP == 38);
    CHECK(FLT_HAS_SUBNORM == 1 && DBL_HAS_SUBNORM == 1 && LDBL_HAS_SUBNORM == 1 && FLT_DECIMAL_DIG == 9);
    CHECK(bits_of(FLT_MIN) == 0x00800000u && bits_of(FLT_MAX) == 0x7F7FFFFFu && bits_of(FLT_EPSILON) == 0x34000000u && bits_of(FLT_TRUE_MIN) == 1u);
    CHECK(bits_of(DBL_MIN) == 0x00800000u && bits_of(DBL_MAX) == 0x7F7FFFFFu && bits_of(DBL_EPSILON) == 0x34000000u && bits_of(DBL_TRUE_MIN) == 1u);
    CHECK(bits_of(LDBL_MIN) == 0x00800000u && bits_of(LDBL_MAX) == 0x7F7FFFFFu && bits_of(LDBL_EPSILON) == 0x34000000u && bits_of(LDBL_TRUE_MIN) == 1u);
    CHECK(1.0F + FLT_EPSILON > 1.0F && 1.0F + FLT_EPSILON / 2 == 1.0F && FLT_MIN / 2 > 0.0F && FLT_TRUE_MIN / 2 == 0.0F);

    /* ---- wchar.h */
    CHECK(sizeof(wchar_t) == 1 && WEOF == 0xFFFFFFFFu && sizeof(mbstate_t) >= 1);
    CHECK(btowc('A') == L'A' && btowc(EOF) == WEOF && wctob(L'A') == 'A' && wctob(WEOF) == EOF);
    {
        mbstate_t st;
        wchar_t wc;
        memset(&st, 0, sizeof st);
        CHECK(mbsinit(&st) && mbsinit(NULL));
        CHECK(mbrtowc(&wc, "k", 1, &st) == 1 && wc == 'k' && mbrtowc(&wc, "", 1, &st) == 0 && wc == 0);
        CHECK(mbrtowc(&wc, "k", 0, &st) == (size_t)-2 && mbrtowc(NULL, NULL, 0, &st) == 0);
        CHECK(mbrlen("ab", 2, &st) == 1 && mbrlen("", 1, &st) == 0);
        CHECK(wcrtomb(buf, L'm', &st) == 1 && buf[0] == 'm' && wcrtomb(NULL, L'm', NULL) == 1);
        {
            const char *src = "convert";
            const wchar_t *wsrc;
            CHECK(mbsrtowcs(wbuf, &src, 32, &st) == 7 && src == NULL && wbuf[0] == 'c' && wbuf[6] == 't' && wbuf[7] == 0);
            src = "convert";
            CHECK(mbsrtowcs(NULL, &src, 0, &st) == 7 && src != NULL);
            src = "convert";
            CHECK(mbsrtowcs(wbuf, &src, 3, &st) == 3 && src != NULL && *src == 'v');
            wsrc = L"back";
            CHECK(wcsrtombs(buf, &wsrc, 64, &st) == 4 && wsrc == NULL && !strcmp(buf, "back"));
        }
    }
    CHECK(wcslen(L"") == 0 && wcslen(L"hello") == 5);
    wcscpy(wbuf, L"abc");
    wcscat(wbuf, L"def");
    CHECK(wcslen(wbuf) == 6 && !wcscmp(wbuf, L"abcdef") && wbuf[5] == L'f');
    wcsncpy(wbuf, L"xy", 5);
    CHECK(wbuf[0] == L'x' && wbuf[1] == L'y' && wbuf[2] == 0 && wbuf[4] == 0);
    wcscpy(wbuf, L"ab");
    wcsncat(wbuf, L"cdefg", 2);
    CHECK(!wcscmp(wbuf, L"abcd"));
    CHECK(wcscmp(L"abc", L"abc") == 0 && wcscmp(L"abc", L"abd") < 0 && wcscmp(L"abd", L"abc") > 0 && wcscmp(L"ab", L"abc") < 0);
    {
        wchar_t neg[2], pos[2];
        neg[0] = -5; neg[1] = 0;                           /* wchar_t is signed here: -5 < 3 */
        pos[0] = 3; pos[1] = 0;
        CHECK(wcscmp(neg, pos) < 0 && wcsncmp(neg, pos, 1) < 0 && wmemcmp(neg, pos, 1) < 0 && wmemcmp(pos, neg, 1) > 0);
    }
    CHECK(wcsncmp(L"abcd", L"abxx", 2) == 0 && wcsncmp(L"abcd", L"abxx", 3) < 0 && wcsncmp(L"a", L"b", 0) == 0);
    {
        const wchar_t *h = L"hello world";
        CHECK(wcschr(h, L'o') == h + 4 && wcsrchr(h, L'o') == h + 7 && wcschr(h, L'z') == NULL && wcschr(h, 0) == h + 11);
        CHECK(wcsstr(h, L"wor") == h + 6 && wcsstr(h, L"xyz") == NULL && wcsstr(h, L"") == h);
        CHECK(wcsspn(h, L"leh") == 4 && wcscspn(h, L"o ") == 4 && wcspbrk(h, L"wd") == h + 6 && wcspbrk(h, L"xyz") == NULL);
    }
    {
        wchar_t a[6] = { 1, 2, 3, 4, 5, 6 }, b[6];
        CHECK(wmemcpy(b, a, 6) == b && wmemcmp(a, b, 6) == 0);
        wmemset(b, L'z', 3);
        CHECK(b[0] == L'z' && b[2] == L'z' && b[3] == 4 && wmemcmp(a, b, 6) != 0);
        wmemmove(a + 1, a, 4);
        CHECK(a[0] == 1 && a[1] == 1 && a[2] == 2 && a[4] == 4 && a[5] == 6);
        CHECK(wmemchr(a, 4, 6) == a + 4 && wmemchr(a, 9, 6) == NULL && wmemchr(a, 6, 5) == NULL);
    }

    /* ---- wctype.h */
    for (i = 0; i < 128; i++) {
        CHECK((iswalnum(i) != 0) == (isalnum(i) != 0));
        CHECK((iswalpha(i) != 0) == (isalpha(i) != 0));
        CHECK((iswblank(i) != 0) == (isblank(i) != 0));
        CHECK((iswcntrl(i) != 0) == (iscntrl(i) != 0));
        CHECK((iswdigit(i) != 0) == (isdigit(i) != 0));
        CHECK((iswgraph(i) != 0) == (isgraph(i) != 0));
        CHECK((iswlower(i) != 0) == (islower(i) != 0));
        CHECK((iswprint(i) != 0) == (isprint(i) != 0));
        CHECK((iswpunct(i) != 0) == (ispunct(i) != 0));
        CHECK((iswspace(i) != 0) == (isspace(i) != 0));
        CHECK((iswupper(i) != 0) == (isupper(i) != 0));
        CHECK((iswxdigit(i) != 0) == (isxdigit(i) != 0));
        CHECK(towlower(i) == (wint_t)tolower(i) && towupper(i) == (wint_t)toupper(i));
    }
    CHECK(!iswalpha(200) && !iswprint(0x4E2D) && !iswspace(0x3000) && towupper(0xE9) == 0xE9 && !iswalpha(WEOF) && !iswdigit(WEOF));
    CHECK(towlower(L'Q') == L'q' && towupper(L'q') == L'Q' && towlower(L'1') == L'1');
    {
        const char *names[12] = { "alnum", "alpha", "blank", "cntrl", "digit", "graph", "lower", "print", "punct", "space", "upper", "xdigit" };
        int (*fns[12])(int) = { isalnum, isalpha, isblank, iscntrl, isdigit, isgraph, islower, isprint, ispunct, isspace, isupper, isxdigit };
        int j;
        for (j = 0; j < 12; j++) {
            wctype_t t = wctype(names[j]);
            CHECK(t != 0);
            for (i = 0; i < 128; i += 3)
                CHECK((iswctype(i, t) != 0) == (fns[j](i) != 0));
        }
        CHECK(wctype("bogus") == 0 && wctype("") == 0 && wctype("alnumx") == 0 && iswctype(L'a', 0) == 0);
        CHECK(wctrans("tolower") != 0 && wctrans("toupper") != 0 && wctrans("tolower") != wctrans("toupper") && wctrans("title") == 0);
        CHECK(towctrans(L'A', wctrans("tolower")) == L'a' && towctrans(L'a', wctrans("toupper")) == L'A' && towctrans(L'a', wctrans("tolower")) == L'a');
    }

    /* ---- fenv.h */
    {
        fenv_t env;
        fexcept_t fl = 5;
        CHECK(FE_ALL_EXCEPT == 0 && FE_TONEAREST == 0 && fegetround() == FE_TONEAREST);
        CHECK(fesetround(FE_TONEAREST) == 0 && fesetround(1) != 0 && fesetround(2) != 0 && fesetround(-1) != 0 && fegetround() == FE_TONEAREST);
        CHECK(feclearexcept(FE_ALL_EXCEPT) == 0 && feclearexcept(1) != 0 && fetestexcept(FE_ALL_EXCEPT) == 0 && fetestexcept(1) == 0);
        CHECK(feraiseexcept(0) == 0 && feraiseexcept(4) != 0);
        CHECK(fegetexceptflag(&fl, FE_ALL_EXCEPT) == 0 && fl == 0 && fesetexceptflag(&fl, FE_ALL_EXCEPT) == 0 && fesetexceptflag(&fl, 8) != 0);
        CHECK(fegetenv(&env) == 0 && fesetenv(&env) == 0 && feholdexcept(&env) == 0 && feupdateenv(&env) == 0);
        CHECK(fesetenv(FE_DFL_ENV) == 0 && feupdateenv(FE_DFL_ENV) == 0);
    }
    return 0;
}
