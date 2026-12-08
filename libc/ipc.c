/* ipc.c -- System V IPC (<sys/ipc.h>, <sys/msg.h>, <sys/shm.h>, <sys/sem.h>): wrappers over the system calls of
 * <sys/syscall.h>, and ftok.  Without a kernel every call fails with ENOSYS. */
#include <errno.h>
#include <stdarg.h>
#include <sys/ipc.h>
#include <sys/msg.h>
#include <sys/shm.h>
#include <sys/sem.h>
#include <sys/stat.h>
#include <sys/syscall.h>

int __v32_have_kernel(void);
int __v32_syscall(int n, int a, int b, int c);
int __v32_result(int r, int def);

#define SYS(n, a, b, c) __v32_syscall(n, (int)(a), (int)(b), (int)(c))
#define CALL(def, n, a, b, c) __v32_result(SYS(n, a, b, c), def)
#define NOKERNEL(ret) do { if (!__v32_have_kernel()) { errno = ENOSYS; return ret; } } while (0)

key_t ftok(const char *path, int proj_id)
{
    struct stat st;

    if (stat(path, &st) < 0)
        return (key_t)-1;
    return (key_t)(((proj_id & 0xff) << 24) | ((st.st_dev & 0xff) << 16) | (st.st_ino & 0xffff));
}

/* (a plain -1 from a kernel is "not permitted" for the ctl calls: that is the number of EPERM) */
int shmget(key_t key, size_t size, int shmflg) { NOKERNEL(-1); return CALL(EINVAL, SYS_shmget, key, size, shmflg); }
void *shmat(int shmid, const void *shmaddr, int shmflg) { NOKERNEL((void *)-1); return (void *)CALL(EINVAL, SYS_shmat, shmid, shmaddr, shmflg); }
int shmdt(const void *shmaddr) { NOKERNEL(-1); return CALL(EINVAL, SYS_shmdt, shmaddr, 0, 0); }
int shmctl(int shmid, int cmd, struct shmid_ds *buf) { NOKERNEL(-1); return CALL(EPERM, SYS_shmctl, shmid, cmd, buf); }
int semget(key_t key, int nsems, int semflg) { NOKERNEL(-1); return CALL(EINVAL, SYS_semget, key, nsems, semflg); }
int semop(int semid, struct sembuf *sops, size_t nsops) { NOKERNEL(-1); return CALL(EINVAL, SYS_semop, semid, sops, nsops); }

int semctl(int semid, int semnum, int cmd, ...)
{
    int block[4];
    va_list ap;

    NOKERNEL(-1);
    block[0] = semid;
    block[1] = semnum;
    block[2] = cmd;
    block[3] = 0;
    if (cmd == SETVAL || cmd == SETALL || cmd == GETALL || cmd == IPC_STAT || cmd == IPC_SET || cmd == SEM_STAT_ANY) {
        va_start(ap, cmd);
        block[3] = va_arg(ap, int);     /* the union semun: one word, whichever member it holds */
        va_end(ap);
    }
    return CALL(EPERM, SYS_semctl, block, 0, 0);
}

int msgget(key_t key, int msgflg) { NOKERNEL(-1); return CALL(EINVAL, SYS_msgget, key, msgflg, 0); }
int msgctl(int msqid, int cmd, struct msqid_ds *buf) { NOKERNEL(-1); return CALL(EPERM, SYS_msgctl, msqid, cmd, buf); }

int msgsnd(int msqid, const void *msgp, size_t msgsz, int msgflg)
{
    int block[4];

    NOKERNEL(-1);
    block[0] = msqid;
    block[1] = (int)msgp;
    block[2] = msgsz;
    block[3] = msgflg;
    return CALL(EINVAL, SYS_msgsnd, block, 0, 0);
}

ssize_t msgrcv(int msqid, void *msgp, size_t msgsz, long msgtyp, int msgflg)
{
    int block[5];

    NOKERNEL(-1);
    block[0] = msqid;
    block[1] = (int)msgp;
    block[2] = msgsz;
    block[3] = msgtyp;
    block[4] = msgflg;
    return CALL(EINVAL, SYS_msgrcv, block, 0, 0);
}
