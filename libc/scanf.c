/* scanf.c -- the scanf family: scanf, fscanf, sscanf and their v- forms.  Conversions: d i u o x X c s [set] f e g E G
 * n %, with a width, `*` (assignment suppression) and h/l/ll/L (which change nothing: every integer is a word). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdarg.h>
#include "v32lock.h"

int __v32_fgetc_u(FILE *f);         /* stdio.c: the stream's lock is held (vfscanf) */
int __v32_ungetc_u(int c, FILE *f);

struct src {
    const char *s;              /* a string, or ... */
    FILE *f;                    /* ... a stream */
    int count;                  /* characters consumed */
};

static int next(struct src *in)
{
    int c;
    if (in->f)
        c = __v32_fgetc_u(in->f);
    else
        c = *in->s ? *in->s++ : EOF;
    if (c != EOF)
        in->count++;
    return c;
}

static void back(struct src *in, int c)
{
    if (c == EOF)
        return;
    in->count--;
    if (in->f)
        __v32_ungetc_u(c, in->f);
    else
        in->s--;
}

static int digit_value(int c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'z')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'Z')
        return c - 'A' + 10;
    return 99;
}

/* is c in the scanset between [ and ]?  set points just after the '[' (and the optional ^); returns the end of the set */
static const char *scanset_end(const char *set)
{
    const char *p = set;
    if (*p == ']')
        p++;
    while (*p && *p != ']')
        p++;
    return p;
}

static int in_scanset(const char *set, const char *end, int c, int negate)
{
    const char *p;
    int found = 0;
    for (p = set; p < end; p++) {
        if (p[1] == '-' && p + 2 < end) {
            if (c >= (unsigned char)p[0] && c <= (unsigned char)p[2])
                found = 1;
            p += 2;
        } else if (c == p[0]) {
            found = 1;
        }
    }
    return negate ? !found : found;
}

static int scan(struct src *in, const char *fmt, va_list ap)
{
    int assigned = 0, c, width, suppress, base, neg, digits, n;
    unsigned int value;
#if defined(__V32CC_LONG_LONG__) && __V32CC_LONG_LONG__ == 64
    int wide;                           /* ll, j: store a two-word long long */
    unsigned long long wvalue;
#endif
    char *out;
    char num[80];

    while (*fmt) {
        if (isspace((unsigned char)*fmt)) {
            while (isspace(c = next(in)))
                ;
            back(in, c);
            fmt++;
            continue;
        }
        if (*fmt != '%') {
            c = next(in);
            if (c != *fmt) {
                back(in, c);
                return assigned ? assigned : (c == EOF ? EOF : 0);
            }
            fmt++;
            continue;
        }
        fmt++;
        suppress = 0;
        width = 0;
        if (*fmt == '*') {
            suppress = 1;
            fmt++;
        }
        while (*fmt >= '0' && *fmt <= '9')
            width = width * 10 + (*fmt++ - '0');
#if defined(__V32CC_LONG_LONG__) && __V32CC_LONG_LONG__ == 64
        {
            int nl = 0;
            wide = 0;
            while (*fmt == 'h' || *fmt == 'l' || *fmt == 'L' || *fmt == 'j' || *fmt == 'z' || *fmt == 't' || *fmt == 'q') {
                if (*fmt == 'l') nl++;
                else if (*fmt == 'j' || *fmt == 'q') wide = 1;
                fmt++;
            }
            if (nl >= 2) wide = 1;
        }
#else
        while (*fmt == 'h' || *fmt == 'l' || *fmt == 'L' || *fmt == 'j' || *fmt == 'z' || *fmt == 't')
            fmt++;
#endif
        if (*fmt == '%') {
            while (isspace(c = next(in)))
                ;
            if (c != '%') {
                back(in, c);
                return assigned;
            }
            fmt++;
            continue;
        }
        if (*fmt == 'n') {
#if defined(__V32CC_LONG_LONG__) && __V32CC_LONG_LONG__ == 64
            if (!suppress && wide)
                *va_arg(ap, long long *) = in->count;
            else
#endif
            if (!suppress)
                *va_arg(ap, int *) = in->count;
            fmt++;
            continue;
        }
        if (*fmt != 'c' && *fmt != '[') {
            while (isspace(c = next(in)))
                ;
            back(in, c);
        }
        c = next(in);
        if (c == EOF)
            return assigned ? assigned : EOF;
        back(in, c);
        switch (*fmt) {
        case 'c':
            out = suppress ? NULL : va_arg(ap, char *);
            for (n = width ? width : 1; n > 0; n--) {
                c = next(in);
                if (c == EOF)
                    return assigned;
                if (out)
                    *out++ = c;
            }
            if (!suppress)
                assigned++;
            break;
        case 's':
            out = suppress ? NULL : va_arg(ap, char *);
            n = 0;
            while ((c = next(in)) != EOF && !isspace(c) && (!width || n < width)) {
                if (out)
                    *out++ = c;
                n++;
            }
            back(in, c);
            if (out)
                *out = 0;
            if (!suppress)
                assigned++;
            break;
        case '[': {
            const char *set = fmt + 1, *end;
            int negate = 0;
            if (*set == '^') {
                negate = 1;
                set++;
            }
            end = scanset_end(set);
            out = suppress ? NULL : va_arg(ap, char *);
            n = 0;
            while ((c = next(in)) != EOF && in_scanset(set, end, c, negate) && (!width || n < width)) {
                if (out)
                    *out++ = c;
                n++;
            }
            back(in, c);
            if (n == 0)
                return assigned;
            if (out)
                *out = 0;
            if (!suppress)
                assigned++;
            fmt = end;                  /* at the ']' */
            break;
        }
        case 'd': case 'i': case 'u': case 'o': case 'x': case 'X': case 'p':
            base = *fmt == 'o' ? 8 : (*fmt == 'x' || *fmt == 'X' || *fmt == 'p') ? 16 : (*fmt == 'i' ? 0 : 10);
            neg = 0;
            value = 0;
#if defined(__V32CC_LONG_LONG__) && __V32CC_LONG_LONG__ == 64
            wvalue = 0;
#endif
            digits = 0;
            n = 0;                       /* characters used, against width */
            c = next(in);
            n++;
            if (c == '-' || c == '+') {
                neg = c == '-';
                c = next(in);
                n++;
            }
            if (c == '0' && (!width || n < width) && (base == 0 || base == 16)) {
                int c2 = next(in);
                n++;
                if (c2 == 'x' || c2 == 'X') {
                    base = 16;
                    c = next(in);
                    n++;
                } else {
                    if (base == 0)
                        base = 8;
                    back(in, c2);
                    n--;
                    digits = 1;          /* the 0 itself */
                }
            }
            if (base == 0)
                base = 10;
            while (c != EOF && digit_value(c) < base && (!width || n <= width)) {
                value = value * base + digit_value(c);
#if defined(__V32CC_LONG_LONG__) && __V32CC_LONG_LONG__ == 64
                if (wide)
                    wvalue = wvalue * (unsigned)base + (unsigned)digit_value(c);
#endif
                digits++;
                c = next(in);
                n++;
            }
            back(in, c);
            if (digits == 0)
                return assigned;
#if defined(__V32CC_LONG_LONG__) && __V32CC_LONG_LONG__ == 64
            if (!suppress && wide) {
                *va_arg(ap, long long *) = neg ? -(long long)wvalue : (long long)wvalue;
                assigned++;
            } else
#endif
            if (!suppress) {
                *va_arg(ap, int *) = neg ? -(int)value : (int)value;
                assigned++;
            }
            break;
        case 'f': case 'e': case 'g': case 'E': case 'G': case 'a': case 'A': case 'F': {
            int len = 0, seen_dot = 0, seen_e = 0, last_e = 0;
            num[0] = 0;
            c = next(in);
            if (c == '+' || c == '-') {
                num[len++] = c;
                c = next(in);
            }
            if (c == 'i' || c == 'I' || c == 'n' || c == 'N') {         /* inf, infinity, nan */
                unsigned bits = 0;
                int is_inf = c == 'i' || c == 'I', want = is_inf ? 3 : 3, got = 1;
                const char *word = is_inf ? "inf" : "nan";
                while (got < want && (c = next(in)) != EOF && (c | 32) == word[got])
                    got++;
                if (got < want)
                    return assigned;
                if (is_inf) {                                           /* the rest of "infinity" is optional */
                    const char *rest = "inity";
                    int r = 0;
                    while (rest[r] && (c = next(in)) != EOF && (c | 32) == rest[r])
                        r++;
                    if (r < 5 && r > 0 && rest[r])
                        ;                                               /* leave a partial "infin" consumed */
                    else if (r == 0)
                        back(in, c);
                }
                bits = is_inf ? 0x7F800000u : 0x7FC00000u;
                if (num[0] == '-')
                    bits |= 0x80000000u;
                if (!suppress) {
                    *va_arg(ap, unsigned *) = bits;
                    assigned++;
                }
                break;
            }
            if (c == '0') {
                int c2 = next(in);
                if (c2 == 'x' || c2 == 'X') {                           /* %a input: 0x1.8p+1 */
                    unsigned mant = 0;
                    int exp2 = 0, nd = 0, dotseen = 0, any = 0, esign = 1, ev = 0;
                    while ((c = next(in)) != EOF) {
                        if (c == '.' && !dotseen) {
                            dotseen = 1;
                        } else if (digit_value(c) < 16) {
                            any = 1;
                            if (nd < 7) {                               /* 28 bits is enough for a float */
                                mant = mant * 16 + digit_value(c);
                                if (nd || mant)
                                    nd++;
                                if (dotseen)
                                    exp2 -= 4;
                            } else if (!dotseen) {
                                exp2 += 4;
                            }
                        } else {
                            break;
                        }
                    }
                    if (!any)
                        return assigned;
                    if (c == 'p' || c == 'P') {
                        c = next(in);
                        if (c == '-' || c == '+') {
                            esign = c == '-' ? -1 : 1;
                            c = next(in);
                        }
                        while (c >= '0' && c <= '9') {
                            ev = ev * 10 + (c - '0');
                            c = next(in);
                        }
                        exp2 += esign * ev;
                    }
                    back(in, c);
                    if (!suppress) {
                        float f = (float)mant;
                        while (exp2 > 0 && f < 3.0e38f) {
                            f *= 2;
                            exp2--;
                        }
                        while (exp2 < 0 && exp2 > -300) {
                            f *= 0.5f;
                            exp2++;
                        }
                        *va_arg(ap, float *) = num[0] == '-' ? -f : f;
                        assigned++;
                    }
                    break;
                }
                num[len++] = '0';                                       /* a plain decimal number starting with 0 */
                c = c2;
            }
            while (c != EOF && len < 79 && (!width || len < width)) {
                if ((c == '+' || c == '-') && last_e) {
                    ;
                } else if (c >= '0' && c <= '9') {
                    ;
                } else if (c == '.' && !seen_dot && !seen_e) {
                    seen_dot = 1;
                } else if ((c == 'e' || c == 'E') && !seen_e && len > 0 && num[len - 1] != '+' && num[len - 1] != '-') {
                    seen_e = 1;
                } else {
                    break;
                }
                last_e = c == 'e' || c == 'E';
                num[len++] = c;
                c = next(in);
            }
            back(in, c);
            num[len] = 0;
            if (len == 0 || !(isdigit((unsigned char)num[len - 1]) || num[len - 1] == '.'))
                return assigned;
            if (!suppress) {
                *va_arg(ap, float *) = (float)strtod(num, NULL);
                assigned++;
            }
            break;
        }
        default:
            return assigned;
        }
        fmt++;
    }
    return assigned;
}

int vsscanf(const char *s, const char *fmt, va_list ap)
{
    struct src in;
    in.s = s;
    in.f = NULL;
    in.count = 0;
    return scan(&in, fmt, ap);
}

int vfscanf(FILE *f, const char *fmt, va_list ap)
{
    struct src in;
    int r, took = V32_RLOCK(f->__lock);
    in.s = NULL;
    in.f = f;
    in.count = 0;
    r = scan(&in, fmt, ap);
    V32_RUNLOCK(f->__lock, took);
    return r;
}

int vscanf(const char *fmt, va_list ap) { return vfscanf(stdin, fmt, ap); }

int sscanf(const char *s, const char *fmt, ...)
{
    va_list ap;
    int r;
    va_start(ap, fmt);
    r = vsscanf(s, fmt, ap);
    va_end(ap);
    return r;
}

int fscanf(FILE *f, const char *fmt, ...)
{
    va_list ap;
    int r;
    va_start(ap, fmt);
    r = vfscanf(f, fmt, ap);
    va_end(ap);
    return r;
}

int scanf(const char *fmt, ...)
{
    va_list ap;
    int r;
    va_start(ap, fmt);
    r = vfscanf(stdin, fmt, ap);
    va_end(ap);
    return r;
}
