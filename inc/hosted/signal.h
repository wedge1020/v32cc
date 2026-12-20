#ifndef _V32CC_HOSTED_SIGNAL_H
#define _V32CC_HOSTED_SIGNAL_H
#include <sys/types.h>

/* Signals 1..31; a set is one word.  Without a kernel nothing is ever delivered: signal() remembers nothing. */
typedef int sig_atomic_t;
typedef unsigned int sigset_t;
typedef void (*sighandler_t)(int sig);
typedef sighandler_t __sighandler_t;

#define SIG_DFL ((sighandler_t)0)
#define SIG_IGN ((sighandler_t)1)
#define SIG_ERR ((sighandler_t)-1)

#define SIGHUP    1
#define SIGINT    2
#define SIGQUIT   3
#define SIGILL    4
#define SIGTRAP   5
#define SIGABRT   6
#define SIGBUS    7
#define SIGFPE    8
#define SIGKILL   9
#define SIGUSR1  10
#define SIGSEGV  11
#define SIGUSR2  12
#define SIGPIPE  13
#define SIGALRM  14
#define SIGTERM  15
#define SIGCHLD  17
#define SIGCONT  18
#define SIGSTOP  19
#define SIGTSTP  20
#define SIGTTIN  21
#define SIGTTOU  22
#define SIGWINCH 28
#define SIGIO    29          /* input is ready on a descriptor with O_ASYNC set (<fcntl.h>) */
#define SIGPOLL  SIGIO
#define NSIG     32

/* how <aio.h> says that an operation is over */
union sigval {
    int   sival_int;
    void *sival_ptr;
};

struct sigevent {
    union sigval sigev_value;
    int sigev_signo;
    int sigev_notify;                           /* SIGEV_SIGNAL, SIGEV_NONE or SIGEV_THREAD */
    void (*sigev_notify_function)(union sigval);
    void *sigev_notify_attributes;              /* ignored */
};

#define SIGEV_SIGNAL 0
#define SIGEV_NONE   1
#define SIGEV_THREAD 2

#define SA_NOCLDSTOP 1
#define SA_RESTART   0x10000000
#define SA_NODEFER   0x40000000
#define SA_RESETHAND 0x80000000
#define SA_SIGINFO   4

#define SIG_BLOCK    0
#define SIG_UNBLOCK  1
#define SIG_SETMASK  2

struct sigaction {
    sighandler_t sa_handler;
    sigset_t sa_mask;
    int sa_flags;
    void (*sa_restorer)(void);          /* where the handler returns to: calls SYS_sigreturn (set by sigaction()) */
};

sighandler_t signal(int sig, sighandler_t handler);
int raise(int sig);
int kill(pid_t pid, int sig);
int killpg(pid_t pgrp, int sig);        /* kill(-pgrp, sig); pgrp 0 is the caller's group */
int sigaction(int sig, const struct sigaction *act, struct sigaction *old);
int sigprocmask(int how, const sigset_t *set, sigset_t *old);
int sigpending(sigset_t *set);
int sigsuspend(const sigset_t *mask);
int sigemptyset(sigset_t *set);
int sigfillset(sigset_t *set);
int sigaddset(sigset_t *set, int sig);
int sigdelset(sigset_t *set, int sig);
int sigismember(const sigset_t *set, int sig);
char *strsignal(int sig);
void psignal(int sig, const char *s);
void __v32_sigreturn(void);

#endif
