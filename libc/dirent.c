/* dirent.c -- opendir/readdir/closedir over read(): a v32nix directory is a file of 32-word entries (inode number, then 30
 * characters of name, then a spare word), the way xv6's are.  Entries with inode 0 are free slots. */
#include <dirent.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <sys/stat.h>

#define DIRENT_WORDS 32
#define DIRSIZ_V32 30

DIR *opendir(const char *path)
{
    DIR *d;
    struct stat st;
    int fd = open(path, O_RDONLY);
    if (fd < 0)
        return NULL;
    if (fstat(fd, &st) == 0 && !S_ISDIR(st.st_mode)) {
        close(fd);
        errno = ENOTDIR;
        return NULL;
    }
    d = (DIR *)malloc(sizeof *d);
    if (!d) {
        close(fd);
        errno = ENOMEM;
        return NULL;
    }
    d->fd = fd;
    d->pos = d->n = d->at = 0;
    return d;
}

struct dirent *readdir(DIR *d)
{
    for (;;) {
        int *e, i;
        if (d->at >= d->n) {
            int got = (int)read(d->fd, d->buf, sizeof d->buf);
            if (got < DIRENT_WORDS)
                return NULL;
            d->n = got / DIRENT_WORDS;
            d->at = 0;
        }
        e = d->buf + d->at * DIRENT_WORDS;
        d->at++;
        d->pos++;
        if (e[0] == 0)
            continue;
        d->ent.d_ino = e[0];
        d->ent.d_type = DT_UNKNOWN;
        for (i = 0; i < DIRSIZ_V32 && e[1 + i]; i++)
            d->ent.d_name[i] = (char)e[1 + i];
        d->ent.d_name[i] = 0;
        return &d->ent;
    }
}

int closedir(DIR *d)
{
    int r = close(d->fd);
    free(d);
    return r;
}

void rewinddir(DIR *d)
{
    lseek(d->fd, 0, SEEK_SET);
    d->pos = d->n = d->at = 0;
}

long telldir(DIR *d) { return d->pos; }

void seekdir(DIR *d, long pos)
{
    lseek(d->fd, (off_t)(pos * DIRENT_WORDS), SEEK_SET);
    d->pos = (int)pos;
    d->n = d->at = 0;
}

int dirfd(DIR *d) { return d->fd; }

int alphasort(const struct dirent **a, const struct dirent **b)
{
    return strcmp((*a)->d_name, (*b)->d_name);
}

int scandir(const char *path, struct dirent ***list, int (*filter)(const struct dirent *),
            int (*compar)(const struct dirent **, const struct dirent **))
{
    DIR *d = opendir(path);
    struct dirent *e, **names = NULL, **t;
    int n = 0, cap = 0;
    if (!d)
        return -1;
    while ((e = readdir(d)) != NULL) {
        if (filter && !filter(e))
            continue;
        if (n == cap) {
            cap = cap ? cap * 2 : 16;
            t = (struct dirent **)realloc(names, (size_t)cap);
            if (!t) {
                closedir(d);
                return -1;
            }
            names = t;
        }
        names[n] = (struct dirent *)malloc(sizeof(struct dirent));
        if (!names[n]) {
            closedir(d);
            return -1;
        }
        *names[n++] = *e;
    }
    closedir(d);
    if (compar && n > 1)
        qsort(names, (size_t)n, 1, (int (*)(const void *, const void *))compar);
    *list = names;
    return n;
}
