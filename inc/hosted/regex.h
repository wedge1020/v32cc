#ifndef _V32CC_HOSTED_REGEX_H
#define _V32CC_HOSTED_REGEX_H
#include <stddef.h>
/* POSIX regular expressions: basic (the default: grep, ed, sed) and extended (REG_EXTENDED: egrep, awk).  Beyond POSIX, as in GNU: \| \+ \?
 * in a basic expression, \< \> \b \B \w \W \s \S, and a back-reference in either kind.  A backtracking matcher: the leftmost match, and, when
 * the expression has two or more choices (an alternation, or ? * + {} twice), the longest of the matches at that place; with one choice the
 * greedy operator already gives the longest.  The work is capped (600 000 steps): a pathological expression then returns the best match so far. */
typedef int regoff_t;
typedef struct {
    size_t re_nsub;                     /* the number of parenthesised groups */
    void *__prog;
    int __cflags;
} regex_t;
typedef struct {
    regoff_t rm_so;                     /* offset of the start of the match, -1 if the group did not take part */
    regoff_t rm_eo;                     /* offset of the end */
} regmatch_t;
#define REG_EXTENDED 1
#define REG_ICASE    2
#define REG_NOSUB    8                  /* only whether it matches: regexec ignores nmatch and pmatch */
#define REG_NEWLINE  4                  /* . and [^..] do not match a newline; ^ and $ match at its sides */
#define REG_NOTBOL   1                  /* regexec: the start of the string is not the start of a line */
#define REG_NOTEOL   2
#define REG_NOMATCH  1
#define REG_BADPAT   2
#define REG_ECOLLATE 3
#define REG_ECTYPE   4
#define REG_EESCAPE  5
#define REG_ESUBREG  6
#define REG_EBRACK   7
#define REG_EPAREN   8
#define REG_EBRACE   9
#define REG_BADBR    10
#define REG_ERANGE   11
#define REG_ESPACE   12
#define REG_BADRPT   13
int regcomp(regex_t *preg, const char *pattern, int cflags);
int regexec(const regex_t *preg, const char *string, size_t nmatch, regmatch_t pmatch[], int eflags);
size_t regerror(int errcode, const regex_t *preg, char *errbuf, size_t errbuf_size);
void regfree(regex_t *preg);
#endif
