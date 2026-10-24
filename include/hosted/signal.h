#ifndef _V32CC_HOSTED_SIGNAL_H
#define _V32CC_HOSTED_SIGNAL_H
/* There are no signals on a console: signal() remembers nothing and returns SIG_DFL, raise() does nothing. */
typedef int sig_atomic_t;
typedef void (*__sighandler_t)(int sig);
#define SIG_DFL ((__sighandler_t)0)
#define SIG_IGN ((__sighandler_t)1)
#define SIG_ERR ((__sighandler_t)-1)
#define SIGHUP   1
#define SIGINT   2
#define SIGQUIT  3
#define SIGILL   4
#define SIGTRAP  5
#define SIGABRT  6
#define SIGFPE   8
#define SIGKILL  9
#define SIGBUS  10
#define SIGSEGV 11
#define SIGSYS  12
#define SIGPIPE 13
#define SIGALRM 14
#define SIGTERM 15
__sighandler_t signal(int sig, __sighandler_t handler);
int raise(int sig);
#endif
