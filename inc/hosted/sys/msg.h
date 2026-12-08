#ifndef _V32CC_HOSTED_SYS_MSG_H
#define _V32CC_HOSTED_SYS_MSG_H
/* System V message queues.  A message is the program's own struct: `long mtype;` (greater than 0) followed by the text, and the
 * sizes given to msgsnd and msgrcv count the text only, in words (a char is a word). */
#include <sys/ipc.h>
#include <time.h>

#define MSG_NOERROR  010000     /* msgrcv: cut a message that is too long */
#define MSG_EXCEPT   020000     /* msgrcv with msgtyp > 0: the first of any other type */
#define MSG_STAT_ANY 13         /* msgctl(index, ...): the queue in table slot index (as ipcs does) */

typedef unsigned long msgqnum_t;
typedef unsigned long msglen_t;

struct msqid_ds {
    struct ipc_perm msg_perm;
    time_t msg_stime;
    time_t msg_rtime;
    time_t msg_ctime;
    unsigned long __msg_cbytes;         /* words waiting */
    msgqnum_t msg_qnum;
    msglen_t msg_qbytes;
    pid_t msg_lspid;
    pid_t msg_lrpid;
};

int msgget(key_t key, int msgflg);
int msgsnd(int msqid, const void *msgp, size_t msgsz, int msgflg);
ssize_t msgrcv(int msqid, void *msgp, size_t msgsz, long msgtyp, int msgflg);
int msgctl(int msqid, int cmd, struct msqid_ds *buf);
#endif
