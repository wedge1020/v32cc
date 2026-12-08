#ifndef _V32CC_HOSTED_SYS_IPC_H
#define _V32CC_HOSTED_SYS_IPC_H
/* System V IPC: keys and permissions.  The values are Linux's; a record is a word per member.  Shared memory (<sys/shm.h>) and
 * semaphores (<sys/sem.h>) need a kernel that has them (v32nix); there are no message queues (<sys/msg.h>). */
#include <sys/types.h>

#define IPC_PRIVATE ((key_t)0)
#define IPC_CREAT   01000
#define IPC_EXCL    02000
#define IPC_NOWAIT  04000

#define IPC_RMID    0
#define IPC_SET     1
#define IPC_STAT    2

struct ipc_perm {
    key_t __key;
    uid_t uid;
    gid_t gid;
    uid_t cuid;
    gid_t cgid;
    mode_t mode;
    int __seq;
};

/* a key from a file that exists and a number whose low 8 bits are not zero; (key_t)-1 and errno when the file cannot be read */
key_t ftok(const char *path, int proj_id);
#endif
