#ifndef _V32CC_HOSTED_SYS_SHM_H
#define _V32CC_HOSTED_SYS_SHM_H
/* System V shared memory.  Sizes are in words (a char is a word), so sizeof gives the right number.  With no MMU a segment is at
 * the same address in every process, shmat's second argument must be NULL (or that address), and SHM_RDONLY asks for less
 * permission but does not stop a write. */
#include <sys/ipc.h>
#include <time.h>

#define SHM_RDONLY   010000
#define SHM_DEST     01000      /* in shm_perm.mode: removed, waiting for the last detach */
#define SHM_STAT_ANY 15         /* shmctl(index, ...): the segment in table slot index (as ipcs does) */

typedef unsigned int shmatt_t;

struct shmid_ds {
    struct ipc_perm shm_perm;
    size_t shm_segsz;
    time_t shm_atime;
    time_t shm_dtime;
    time_t shm_ctime;
    pid_t shm_cpid;
    pid_t shm_lpid;
    shmatt_t shm_nattch;
};

int shmget(key_t key, size_t size, int shmflg);
void *shmat(int shmid, const void *shmaddr, int shmflg);        /* (void *)-1 on error */
int shmdt(const void *shmaddr);
int shmctl(int shmid, int cmd, struct shmid_ds *buf);
#endif
