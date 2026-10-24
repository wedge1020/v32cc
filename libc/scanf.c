/* scanf.c -- the scanf family: scanf, fscanf, sscanf and their v- forms.  Conversions: d i u o x X c s [set] f e g E G
 * n %, with a width, `*` (assignment suppression) and h/l/ll/L (which change nothing: every integer is a word). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdarg.h>

struct src {
    const char *s;              /* a string, or ... */
    FILE *f;                    /* ... a stream */
    int count;                  /* characters consumed */
};

static int next(struct src *in)
{
    int c;
    if (in->f)
        c = fgetc(in->f);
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
        ungetc(c, in->f);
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
        while (*fmt == 'h' || *fmt == 'l' || *fmt == 'L' || *fmt == 'j' || *fmt == 'z' || *fmt == 't')
            fmt++;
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
                digits++;
                c = next(in);
                n++;
            }
            back(in, c);
            if (digits == 0)
                return assigned;
            if (!suppress) {
                *va_arg(ap, int *) = neg ? -(int)value : (int)value;
                assigned++;
            }
            break;
        case 'f': case 'e': case 'g': case 'E': case 'G': case 'a': {
            int len = 0, seen_dot = 0, seen_e = 0, last_e = 0;
            while ((c = next(in)) != EOF && len < 79 && (!width || len < width)) {
                if ((c == '+' || c == '-') && (len == 0 || last_e)) {
                    ;
                } else if (c >= '0' && c <= '9') {
                    ;
                } else if (c == '.' && !seen_dot && !seen_e) {
                    seen_dot = 1;
                } else if ((c == 'e' || c == 'E') && !seen_e && len > 0) {
                    seen_e = 1;
                } else {
                    break;
                }
                last_e = c == 'e' || c == 'E';
                num[len++] = c;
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
    in.s = NULL;
    in.f = f;
    in.count = 0;
    return scan(&in, fmt, ap);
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
