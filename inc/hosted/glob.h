#ifndef _V32CC_HOSTED_GLOB_H
#define _V32CC_HOSTED_GLOB_H
#include <stddef.h>
typedef struct {
    size_t gl_pathc;                    /* how many names matched */
    char **gl_pathv;                    /* the names, then a null pointer (after gl_offs null pointers with GLOB_DOOFFS) */
    size_t gl_offs;
} glob_t;
#define GLOB_ERR      1                 /* stop at a directory that cannot be read: GLOB_ABORTED */
#define GLOB_MARK     2                 /* a slash after each name that is a directory */
#define GLOB_NOSORT   4
#define GLOB_DOOFFS   8
#define GLOB_NOCHECK  16                /* no match: the pattern itself is the result */
#define GLOB_APPEND   32
#define GLOB_NOESCAPE 64
#define GLOB_NOSPACE  1
#define GLOB_ABORTED  2
#define GLOB_NOMATCH  3
/* No braces and no ~ (the shell of the system, sh, does neither either); names that start with a period are matched only by a period. */
int glob(const char *pattern, int flags, int (*errfunc)(const char *path, int err), glob_t *pglob);
void globfree(glob_t *pglob);
#endif
