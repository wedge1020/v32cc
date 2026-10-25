#ifndef _V32CC_HOSTED_SYS_WAIT_H
#define _V32CC_HOSTED_SYS_WAIT_H
#include <sys/types.h>

/* A status word: exit code in bits 8..15 (0 if the process was killed), the signal in bits 0..6. */
#define WIFEXITED(s)    (((s) & 0x7f) == 0)
#define WEXITSTATUS(s)  (((s) >> 8) & 0xff)
#define WIFSIGNALED(s)  (((s) & 0x7f) != 0 && ((s) & 0x7f) != 0x7f)
#define WTERMSIG(s)     ((s) & 0x7f)
#define WIFSTOPPED(s)   (((s) & 0xff) == 0x7f)
#define WSTOPSIG(s)     WEXITSTATUS(s)
#define WNOHANG    1
#define WUNTRACED  2

pid_t wait(int *status);
pid_t waitpid(pid_t pid, int *status, int options);
#endif
