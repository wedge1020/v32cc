/* inttypes.c -- <inttypes.h>: intmax_t is a 32-bit int, so these are labs, ldiv, strtol and strtoul. */
#include <inttypes.h>
#include <stdlib.h>

intmax_t imaxabs(intmax_t v) { return v < 0 ? -v : v; }

imaxdiv_t imaxdiv(intmax_t numer, intmax_t denom)
{
    imaxdiv_t r;
    r.quot = numer / denom;
    r.rem = numer % denom;
    return r;
}

#if defined(__V32CC_LONG_LONG__) && __V32CC_LONG_LONG__ == 64
/* --long-long=64: intmax_t is the two-word long long */
intmax_t strtoimax(const char *s, char **end, int base) { return strtoll(s, end, base); }
uintmax_t strtoumax(const char *s, char **end, int base) { return strtoull(s, end, base); }
#else
intmax_t strtoimax(const char *s, char **end, int base) { return strtol(s, end, base); }
uintmax_t strtoumax(const char *s, char **end, int base) { return strtoul(s, end, base); }
#endif
