#ifndef _V32CC_HOSTED_SYS_TYPES_H
#define _V32CC_HOSTED_SYS_TYPES_H
#include <stddef.h>
typedef int off_t;                      /* words */
typedef int pid_t;
typedef int uid_t;
typedef int gid_t;
typedef int mode_t;
typedef int ssize_t;
typedef int ino_t;
typedef int dev_t;
typedef int nlink_t;
typedef int blksize_t;
typedef int blkcnt_t;
typedef int clockid_t;
typedef int useconds_t;
typedef int key_t;
typedef unsigned int u_int;
typedef unsigned int u_long;
typedef unsigned int u_short;
typedef unsigned int u_char;
typedef unsigned short ushort;          /* (as glibc: union semun is usually written with it) */
#endif
