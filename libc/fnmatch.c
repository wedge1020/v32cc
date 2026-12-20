/* fnmatch.c -- shell wildcard matching: * ? [set] [!set] [^set] [a-z] [[:alpha:]] and backslash (fnmatch(3), FNM_PATHNAME, FNM_PERIOD, FNM_NOESCAPE,
 * FNM_LEADING_DIR and FNM_CASEFOLD).  glob.c uses it. */
#include <ctype.h>
#include <string.h>
#include <fnmatch.h>

static int fold(int c, int flags)
{
    return (flags & FNM_CASEFOLD) ? tolower(c) : c;
}

static int in_class(const char *name, int c)
{
    if (!strcmp(name, "alpha")) return isalpha(c);
    if (!strcmp(name, "digit")) return isdigit(c);
    if (!strcmp(name, "alnum")) return isalnum(c);
    if (!strcmp(name, "upper")) return isupper(c);
    if (!strcmp(name, "lower")) return islower(c);
    if (!strcmp(name, "space")) return isspace(c);
    if (!strcmp(name, "blank")) return c == ' ' || c == '\t';
    if (!strcmp(name, "punct")) return ispunct(c);
    if (!strcmp(name, "print")) return isprint(c);
    if (!strcmp(name, "graph")) return isgraph(c);
    if (!strcmp(name, "cntrl")) return iscntrl(c);
    if (!strcmp(name, "xdigit")) return isxdigit(c);
    return 0;
}

/* p points just after the '['.  Returns the pointer after the closing ']' and sets *ok to whether c is in the set; NULL when the set is not closed
 * (the '[' is then an ordinary character). */
static const char *bracket(const char *p, int c, int flags, int *ok)
{
    int neg = 0, found = 0, first = 1, lo, hi;
    const char *q;

    if (*p == '!' || *p == '^') {
        neg = 1;
        p++;
    }
    for (;;) {
        if (*p == 0)
            return NULL;
        if (*p == ']' && !first)
            break;
        first = 0;
        if (p[0] == '[' && p[1] == ':' && (q = strstr(p + 2, ":]")) != NULL) {
            char name[16];
            int n = (int)(q - (p + 2));
            if (n > 0 && n < (int)sizeof name) {
                memcpy(name, p + 2, (size_t)n);
                name[n] = 0;
                if (in_class(name, c))
                    found = 1;
                p = q + 2;
                continue;
            }
        }
        if (*p == '\\' && !(flags & FNM_NOESCAPE) && p[1])
            p++;
        lo = (unsigned char)*p++;
        hi = lo;
        if (*p == '-' && p[1] && p[1] != ']') {
            p++;
            if (*p == '\\' && !(flags & FNM_NOESCAPE) && p[1])
                p++;
            hi = (unsigned char)*p++;
        }
        if (fold(lo, flags) <= fold(c, flags) && fold(c, flags) <= fold(hi, flags))
            found = 1;
    }
    *ok = found != neg;
    return p + 1;
}

static int match(const char *p, const char *s, int flags, const char *start)
{
    int c, ok;
    const char *e;

    for (;;) {
        c = (unsigned char)*p++;
        switch (c) {
        case 0:
            if (*s == 0)
                return 0;
            return ((flags & FNM_LEADING_DIR) && *s == '/') ? 0 : FNM_NOMATCH;
        case '?':
            if (*s == 0 || ((flags & FNM_PATHNAME) && *s == '/'))
                return FNM_NOMATCH;
            if ((flags & FNM_PERIOD) && *s == '.' && (s == start || ((flags & FNM_PATHNAME) && s[-1] == '/')))
                return FNM_NOMATCH;
            s++;
            break;
        case '*':
            while (*p == '*')
                p++;
            if ((flags & FNM_PERIOD) && *s == '.' && (s == start || ((flags & FNM_PATHNAME) && s[-1] == '/')))
                return FNM_NOMATCH;
            if (*p == 0) {
                if (flags & FNM_PATHNAME)
                    return strchr(s, '/') && !(flags & FNM_LEADING_DIR) ? FNM_NOMATCH : 0;
                return 0;
            }
            for (; *s; s++) {
                if (match(p, s, flags, start) == 0)
                    return 0;
                if ((flags & FNM_PATHNAME) && *s == '/')
                    return FNM_NOMATCH;
            }
            return match(p, s, flags, start);
        case '[':
            if (*s == 0 || ((flags & FNM_PATHNAME) && *s == '/'))
                return FNM_NOMATCH;
            if ((flags & FNM_PERIOD) && *s == '.' && (s == start || ((flags & FNM_PATHNAME) && s[-1] == '/')))
                return FNM_NOMATCH;
            e = bracket(p, (unsigned char)*s, flags, &ok);
            if (e == NULL) {                    /* no closing ]: an ordinary [ */
                if (*s != '[')
                    return FNM_NOMATCH;
                s++;
                break;
            }
            if (!ok)
                return FNM_NOMATCH;
            p = e;
            s++;
            break;
        case '\\':
            if (!(flags & FNM_NOESCAPE) && *p)
                c = (unsigned char)*p++;
            /* fall through */
        default:
            if (fold(c, flags) != fold((unsigned char)*s, flags))
                return FNM_NOMATCH;
            s++;
            break;
        }
    }
}

int fnmatch(const char *pattern, const char *string, int flags)
{
    return match(pattern, string, flags, string);
}
