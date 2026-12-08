#ifndef _V32CC_HOSTED_FCNTL_H
#define _V32CC_HOSTED_FCNTL_H
#include <sys/types.h>
#include <sys/stat.h>

#define O_RDONLY    0
#define O_WRONLY    1
#define O_RDWR      2
#define O_ACCMODE   3
#define O_CREAT     0100
#define O_EXCL      0200
#define O_NOCTTY    0400
#define O_TRUNC     01000
#define O_APPEND    02000
#define O_NONBLOCK  04000
#define O_SYNC      010000
#define O_ASYNC     020000      /* SIGIO to the descriptor's owner (F_SETOWN) when input arrives */
#define FASYNC      O_ASYNC

#define F_DUPFD   0
#define F_GETFD   1
#define F_SETFD   2
#define F_GETFL   3
#define F_SETFL   4
#define F_GETLK   5
#define F_SETLK   6
#define F_SETLKW  7
#define F_SETOWN  8             /* a process id, or minus a process group */
#define F_GETOWN  9
#define F_RDLCK   0
#define F_WRLCK   1
#define F_UNLCK   2
#define FD_CLOEXEC 1

#ifndef SEEK_SET
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
#endif

/* five words, in this order: the kernel reads and writes them at the address F_GETLK/F_SETLK/F_SETLKW are given.
 * Ranges are in words.  l_len 0 = to the end of the file; negative = the range before l_start. */
struct flock {
    int   l_type;       /* F_RDLCK, F_WRLCK, F_UNLCK */
    int   l_whence;     /* SEEK_SET, SEEK_CUR, SEEK_END */
    off_t l_start;
    off_t l_len;
    pid_t l_pid;        /* F_GETLK: the holder of the conflicting lock */
};

int open(const char *path, int flags, ...);
int creat(const char *path, mode_t mode);
int fcntl(int fd, int cmd, ...);
#endif
