/* getopt.h -- getopt(3) and GNU's getopt_long (libc/getopt.c).  Options are not permuted: parsing stops at the first operand,
 * as POSIX getopt does (GNU's moves operands to the end unless POSIXLY_CORRECT is set). */
#ifndef _V32CC_GETOPT_H
#define _V32CC_GETOPT_H

#include <unistd.h>

struct option {
    const char *name;
    int has_arg;            /* no_argument, required_argument, optional_argument */
    int *flag;              /* NULL: getopt_long returns val; else *flag = val and it returns 0 */
    int val;
};

#define no_argument        0
#define required_argument  1
#define optional_argument  2

int getopt_long(int argc, char *const argv[], const char *optstring, const struct option *longopts, int *longindex);
int getopt_long_only(int argc, char *const argv[], const char *optstring, const struct option *longopts, int *longindex);

#endif
