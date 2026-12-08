#ifndef _V32CC_HOSTED_SYS_SEM_H
#define _V32CC_HOSTED_SYS_SEM_H
/* System V semaphore sets.  As on Linux the program defines `union semun` itself:
 *     union semun { int val; struct semid_ds *buf; unsigned short *array; };      */
#include <sys/ipc.h>
#include <time.h>

#define GETPID       11
#define GETVAL       12
#define GETALL       13
#define GETNCNT      14
#define GETZCNT      15
#define SETVAL       16
#define SETALL       17
#define SEM_STAT_ANY 20         /* semctl(index, 0, ..., arg): the set in table slot index (as ipcs does) */

#define SEM_UNDO     010000

#define _SEM_SEMUN_UNDEFINED 1

struct sembuf {
    unsigned short sem_num;
    short sem_op;
    short sem_flg;
};

struct semid_ds {
    struct ipc_perm sem_perm;
    time_t sem_otime;
    time_t sem_ctime;
    unsigned long sem_nsems;
};

int semget(key_t key, int nsems, int semflg);
int semop(int semid, struct sembuf *sops, size_t nsops);
int semctl(int semid, int semnum, int cmd, ...);
#endif
