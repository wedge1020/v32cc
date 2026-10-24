#ifndef _V32CC_HOSTED_UNISTD_H
#define _V32CC_HOSTED_UNISTD_H
#include <sys/types.h>

/* The little of POSIX a console has: there are no processes, users or descriptors.  Files are the stdio ones. */
extern char **environ;                  /* always empty */
int unlink(const char *path);           /* remove() */
int access(const char *path, int mode); /* 0 if the file exists */
int isatty(int fd);                     /* 1 for 0, 1 and 2 */
pid_t getpid(void);                     /* 1 */
uid_t getuid(void);                     /* 0 */
gid_t getgid(void);
uid_t geteuid(void);
void sleep_frames(int frames);          /* not POSIX: wait for that many video frames */

#define F_OK 0
#define R_OK 4
#define W_OK 2
#define X_OK 1
#define STDIN_FILENO  0
#define STDOUT_FILENO 1
#define STDERR_FILENO 2

#endif
