#ifndef _V32CC_HOSTED_SYS_RESOURCE_H
#define _V32CC_HOSTED_SYS_RESOURCE_H
#include <sys/types.h>
/* The limits of a v32nix process are fixed by its window and its tables: getrlimit tells them (RLIMIT_NOFILE 16, RLIMIT_STACK and
 * RLIMIT_DATA/RLIMIT_AS in words, RLIMIT_CORE 0, the rest unlimited).  setrlimit lowers the soft or hard value that getrlimit then
 * shows, and a child made by fork keeps it; nothing is enforced by the kernel, and a limit cannot be raised above the fixed one. */
typedef unsigned int rlim_t;
#define RLIM_INFINITY 0xFFFFFFFFu
#define RLIM_SAVED_MAX RLIM_INFINITY
#define RLIM_SAVED_CUR RLIM_INFINITY
struct rlimit {
    rlim_t rlim_cur;
    rlim_t rlim_max;
};
#define RLIMIT_CPU    0
#define RLIMIT_FSIZE  1
#define RLIMIT_DATA   2
#define RLIMIT_STACK  3
#define RLIMIT_CORE   4
#define RLIMIT_NOFILE 7
#define RLIMIT_AS     9
#define RLIM_NLIMITS  10
int getrlimit(int resource, struct rlimit *rl);
int setrlimit(int resource, const struct rlimit *rl);
#endif
