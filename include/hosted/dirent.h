#ifndef _V32CC_HOSTED_DIRENT_H
#define _V32CC_HOSTED_DIRENT_H
#include <sys/types.h>

/* A directory is read with read(): v32nix's directories are files of 32-word entries (an inode number, then DIRSIZ = 30
 * characters of name, then a spare word).  opendir/readdir turn them into this. */
#define NAME_MAX_V32 30
struct dirent {
    ino_t d_ino;
    int d_type;
    char d_name[256];
};
#define DT_UNKNOWN 0
#define DT_DIR     4
#define DT_REG     8

typedef struct __v32_dir DIR;
struct __v32_dir {
    int fd;
    int pos;                            /* entries read so far */
    int n, at;                          /* entries in buf, next one to give */
    int buf[32 * 8];
    struct dirent ent;
};

DIR *opendir(const char *path);
struct dirent *readdir(DIR *d);
int closedir(DIR *d);
void rewinddir(DIR *d);
long telldir(DIR *d);
void seekdir(DIR *d, long pos);
int dirfd(DIR *d);
int scandir(const char *path, struct dirent ***list, int (*filter)(const struct dirent *),
            int (*compar)(const struct dirent **, const struct dirent **));
int alphasort(const struct dirent **a, const struct dirent **b);

#endif
