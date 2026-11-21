#ifndef _V32CC_HOSTED_SYS_FILE_H
#define _V32CC_HOSTED_SYS_FILE_H
#include <fcntl.h>                  /* the usual BSD habit: <sys/file.h> also gives O_*, F_* and SEEK_* */
#define LOCK_SH 1
#define LOCK_EX 2
#define LOCK_NB 4
#define LOCK_UN 8
int flock(int fd, int operation);
#endif
