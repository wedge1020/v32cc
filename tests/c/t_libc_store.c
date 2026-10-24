/* HOSTED -- a backing store behind stdio (files that outlive the program), here a toy one made of arrays */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <sys/stat.h>
#include <unistd.h>
#include <signal.h>
#include "check.h"

#define N 4
static char names[N][16];
static int *blobs[N];
static int lens[N];
static int saves;
static int fail_writes;

static int find(const char *name)
{
    int i;
    for (i = 0; i < N; i++)
        if (names[i][0] && strcmp(names[i], name) == 0)
            return i;
    return -1;
}

static int st_load(const char *name, int **data, int *len)
{
    int i = find(name);
    if (i < 0)
        return 0;
    *data = lens[i] ? (int *)malloc(lens[i]) : NULL;
    if (lens[i])
        memcpy(*data, blobs[i], lens[i]);
    *len = lens[i];
    return 1;
}

static int st_save(const char *name, const int *data, int len)
{
    int i = find(name);
    if (fail_writes) { errno = ENOSPC; return -1; }
    if (i < 0)
        for (i = 0; i < N && names[i][0]; i++)
            ;
    if (i == N) { errno = ENOSPC; return -1; }
    strcpy(names[i], name);
    free(blobs[i]);
    blobs[i] = len ? (int *)malloc(len) : NULL;
    if (len)
        memcpy(blobs[i], data, len);
    lens[i] = len;
    saves++;
    return 0;
}

static int st_erase(const char *name)
{
    int i = find(name);
    if (i < 0) { errno = ENOENT; return -1; }
    names[i][0] = 0;
    return 0;
}

static int st_rename(const char *from, const char *to)
{
    int i = find(from), j = find(to);
    if (i < 0) { errno = ENOENT; return -1; }
    if (j >= 0 && j != i)
        names[j][0] = 0;
    strcpy(names[i], to);
    return 0;
}

static int st_size(const char *name) { int i = find(name); return i < 0 ? -1 : lens[i]; }
static int st_writable(void) { return 0; }

static struct v32_store store = { st_load, st_save, st_erase, st_rename, st_size, st_writable };

int main(void)
{
    FILE *f, *g;
    struct stat st;
    int i, c;

    v32_file_add("rom.txt", (const int *)"abc", 3);     /* memory files are not the store's */

    v32_set_store(&store);
    CHECK(fopen("save.dat", "r") == NULL && errno == ENOENT);

    f = fopen("save.dat", "w");
    CHECK(f != NULL);
    for (i = 0; i < 100; i++)
        fputc(i * 3, f);
    CHECK(saves == 0);                                  /* written back when closed ... */
    CHECK(fclose(f) == 0);
    CHECK(saves == 1 && lens[0] == 100 && blobs[0][99] == 297);

    f = fopen("save.dat", "r");
    CHECK(f != NULL);
    for (i = 0; i < 100; i++)
        if (fgetc(f) != i * 3)
            break;
    CHECK(i == 100 && fgetc(f) == EOF);
    fclose(f);
    CHECK(saves == 1);                                  /* a read-only open does not write */

    f = fopen("save.dat", "a");
    fputc(7, f);
    fflush(f);                                          /* ... or flushed */
    CHECK(saves == 2 && lens[0] == 101);
    fputc(8, f);
    rewind(f);                                          /* ... or rewound */
    CHECK(saves == 3 && lens[0] == 102);
    fclose(f);
    CHECK(saves == 3);

    f = fopen("score", "w+");
    fprintf(f, "%d\n", 12345);
    rewind(f);
    CHECK(fscanf(f, "%d", &i) == 1 && i == 12345);
    fclose(f);

    f = fopen("save.dat", "r+");
    g = fopen("save.dat", "r");
    CHECK(f && g);
    fputc(1000, f);                                     /* two streams share one copy */
    CHECK(fgetc(g) == 1000);
    fclose(f);
    CHECK(fgetc(g) == 3);
    fclose(g);

    CHECK(stat("save.dat", &st) == 0 && st.st_size == 102 && S_ISREG(st.st_mode));
    CHECK(stat("rom.txt", &st) == 0 && st.st_size == 3);
    CHECK(stat("nothing", &st) == -1 && errno == ENOENT);
    CHECK(access("save.dat", F_OK) == 0 && access("nothing", F_OK) == -1);

    CHECK(rename("save.dat", "old.dat") == 0);
    CHECK(fopen("save.dat", "r") == NULL);
    f = fopen("old.dat", "r");
    CHECK(f && fgetc(f) == 1000);
    fclose(f);
    CHECK(remove("old.dat") == 0 && fopen("old.dat", "r") == NULL);
    CHECK(unlink("old.dat") == -1 && errno == ENOENT);

    fail_writes = 1;
    f = fopen("full", "w");
    fputc(1, f);
    CHECK(fclose(f) == EOF);                            /* a failed write-back is reported */
    fail_writes = 0;

    CHECK(signal(SIGINT, SIG_IGN) == SIG_DFL && raise(SIGINT) == 0);
    CHECK(isatty(1) && getpid() == 1);
    return 0;
}
