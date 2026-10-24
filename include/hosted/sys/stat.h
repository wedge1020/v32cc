#ifndef _V32CC_HOSTED_SYS_STAT_H
#define _V32CC_HOSTED_SYS_STAT_H
#include <sys/types.h>

struct stat {
    mode_t st_mode;
    off_t st_size;                      /* in words */
    int st_nlink;
    uid_t st_uid;
    gid_t st_gid;
    int st_mtime;
};

#define S_IFREG 0100000
#define S_IFDIR 0040000
#define S_ISREG(m) (((m) & 0170000) == S_IFREG)
#define S_ISDIR(m) (((m) & 0170000) == S_IFDIR)

int stat(const char *path, struct stat *st);    /* 0, or -1 when there is no such file */

#endif
