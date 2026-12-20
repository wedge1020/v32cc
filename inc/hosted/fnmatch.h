#ifndef _V32CC_HOSTED_FNMATCH_H
#define _V32CC_HOSTED_FNMATCH_H
#define FNM_NOMATCH    1
#define FNM_NOESCAPE   2                /* backslash is an ordinary character */
#define FNM_PATHNAME   1                /* a slash is matched only by a slash, never by * ? [ ] */
#define FNM_PERIOD     4                /* a leading period (or one after a slash with FNM_PATHNAME) is matched only by a period */
#define FNM_LEADING_DIR 8               /* (GNU) the pattern may match only the part before a slash */
#define FNM_CASEFOLD   16               /* (GNU) letters match in either case */
int fnmatch(const char *pattern, const char *string, int flags);
#endif
