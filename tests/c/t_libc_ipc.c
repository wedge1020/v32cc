/* HOSTED -- System V IPC (<sys/ipc.h>, <sys/msg.h>, <sys/shm.h>, <sys/sem.h>) on a fake kernel: the system call numbers and arguments, errno,
 * semctl's optional argument, ftok. */
#include <errno.h>
#include <string.h>
#include <sys/ipc.h>
#include <sys/msg.h>
#include <sys/shm.h>
#include <sys/sem.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include "check.h"

void v32_set_syscall(int (*fn)(int n, int a, int b, int c));

union semun { int val; struct semid_ds *buf; ushort *array; };

static int last_n, last_a, last_b, last_c, blk[4], reply;
static int segment[16], mblk[5];

static int fake(int n, int a, int b, int c)
{
    last_n = n;
    last_a = a;
    last_b = b;
    last_c = c;
    if (n == SYS_semctl)
        memcpy(blk, (int *)a, 4);
    if (n == SYS_msgsnd)
        memcpy(mblk, (int *)a, 4);
    if (n == SYS_msgrcv)
        memcpy(mblk, (int *)a, 5);
    if (n == SYS_stat) {
        struct stat *st = (struct stat *)b;

        if (strcmp((const char *)a, "/etc/motd") != 0)
            return -ENOENT;
        memset(st, 0, sizeof(*st));
        st->st_dev = 3;
        st->st_ino = 0x1234;
        return 0;
    }
    return reply;
}

int main(void)
{
    union semun u;
    ushort values[2];
    struct sembuf op;
    struct shmid_ds ds;
    key_t k;

    CHECK(shmget(1, 10, 0) == -1 && errno == ENOSYS);           /* no kernel yet */
    CHECK(shmat(1, 0, 0) == (void *)-1 && errno == ENOSYS);
    CHECK(msgget(1, 0) == -1 && errno == ENOSYS);
    v32_set_syscall(fake);

    reply = 33;
    CHECK(shmget(77, 10, IPC_CREAT | 0600) == 33);
    CHECK(last_n == SYS_shmget && last_a == 77 && last_b == 10 && last_c == (IPC_CREAT | 0600));
    reply = (int)segment;
    CHECK(shmat(33, 0, SHM_RDONLY) == (void *)segment);
    CHECK(last_n == SYS_shmat && last_c == SHM_RDONLY);
    reply = 0;
    CHECK(shmdt(segment) == 0 && last_n == SYS_shmdt && last_a == (int)segment);
    CHECK(shmctl(33, IPC_STAT, &ds) == 0 && last_n == SYS_shmctl && last_c == (int)&ds);
    CHECK(semget(5, 2, IPC_CREAT) == 0 && last_n == SYS_semget && last_b == 2);
    op.sem_num = 1;
    op.sem_op = -1;
    op.sem_flg = SEM_UNDO;
    CHECK(semop(4, &op, 1) == 0 && last_n == SYS_semop && last_b == (int)&op && last_c == 1);

    u.val = 9;
    CHECK(semctl(4, 1, SETVAL, u) == 0 && last_n == SYS_semctl);
    CHECK(blk[0] == 4 && blk[1] == 1 && blk[2] == SETVAL && blk[3] == 9);
    u.array = values;
    CHECK(semctl(4, 0, GETALL, u) == 0 && blk[3] == (int)values);
    reply = 6;
    CHECK(semctl(4, 1, GETVAL) == 6 && blk[2] == GETVAL && blk[3] == 0);

    reply = -EIDRM;
    CHECK(semop(4, &op, 1) == -1 && errno == EIDRM);
    CHECK(strcmp(strerror(EIDRM), "identifier removed") == 0);
    reply = -1;
    CHECK(semctl(4, 0, IPC_RMID) == -1 && errno == EPERM);
    reply = -EEXIST;
    CHECK(shmget(77, 1, IPC_CREAT | IPC_EXCL) == -1 && errno == EEXIST);
    reply = -EACCES;
    CHECK(shmat(33, 0, 0) == (void *)-1 && errno == EACCES);

    reply = 11;
    CHECK(msgget(8, IPC_CREAT | 0600) == 11 && last_n == SYS_msgget && last_a == 8 && last_b == (IPC_CREAT | 0600));
    reply = 0;
    CHECK(msgsnd(11, segment, 12, IPC_NOWAIT) == 0 && last_n == SYS_msgsnd);
    CHECK(mblk[0] == 11 && mblk[1] == (int)segment && mblk[2] == 12 && mblk[3] == IPC_NOWAIT);
    reply = 7;
    CHECK(msgrcv(11, segment, 12, -3L, MSG_NOERROR) == 7 && last_n == SYS_msgrcv);
    CHECK(mblk[0] == 11 && mblk[2] == 12 && mblk[3] == -3 && mblk[4] == MSG_NOERROR);
    reply = -ENOMSG;
    CHECK(msgrcv(11, segment, 12, 1, IPC_NOWAIT) == -1 && errno == ENOMSG);
    CHECK(strcmp(strerror(ENOMSG), "no message of desired type") == 0);
    reply = -1;
    CHECK(msgctl(11, IPC_RMID, 0) == -1 && errno == EPERM && last_n == SYS_msgctl);

    k = ftok("/etc/motd", 'a');
    CHECK(k == (('a' << 24) | (3 << 16) | 0x1234));
    CHECK(ftok("/nowhere", 'a') == (key_t)-1 && errno == ENOENT);
    return 0;
}
