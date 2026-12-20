#ifndef _V32CC_HOSTED_SYS_SYSCALL_H
#define _V32CC_HOSTED_SYS_SYSCALL_H
/* The system calls the C library makes when it runs under an operating system (v32nix).  They go through the kernel's gate
 * (see libc/kernel.c): up to three arguments, every argument and result one word; a call that needs more arguments takes a
 * pointer to a block of them.  A negative result means failure: -1, or -errno (a small negative number, see <errno.h>).
 *
 * 1..23 are v32nix's numbers today (inc/syscall.h there); 24 and up are what the C library would like to find (see
 * docs/POSIX.md for what each one does).  A kernel that numbers them differently only has to change this file. */

#define SYS_fork       1
#define SYS_exit       2
#define SYS_wait       3                /* wait(int *status) */
#define SYS_pipe       4
#define SYS_read       5
#define SYS_kill       6                /* kill(pid, sig): the signal is the second argument (xv6 ignores it) */
#define SYS_exec       7                /* exec(path, argv, envp) */
#define SYS_fstat      8
#define SYS_chdir      9
#define SYS_dup       10
#define SYS_getpid    11
#define SYS_sbrk      12
#define SYS_sleep     13                /* in ticks, 1/60 s */
#define SYS_uptime    14
#define SYS_open      15                /* open(path, flags, mode) */
#define SYS_write     16
#define SYS_mknod     17
#define SYS_unlink    18
#define SYS_link      19
#define SYS_mkdir     20                /* mkdir(path, mode) */
#define SYS_close     21
#define SYS_halt      22
#define SYS_mount     23

#define SYS_lseek     24                /* lseek(fd, offset, whence): offsets are in words */
#define SYS_dup2      25
#define SYS_waitpid   26                /* waitpid(pid, int *status, options) */
#define SYS_getppid   27
#define SYS_stat      28                /* stat(path, struct stat *), in the layout of <sys/stat.h> */
#define SYS_lstat     29
#define SYS_chmod     30
#define SYS_chown     31                /* chown(path, uid, gid) */
#define SYS_umask     32
#define SYS_rename    33
#define SYS_rmdir     34
#define SYS_getcwd    35                /* getcwd(buf, size) */
#define SYS_fcntl     36                /* fcntl(fd, cmd, arg) */
#define SYS_ioctl     37                /* ioctl(fd, request, arg): termios, window size */
#define SYS_time      38                /* seconds since 1970 */
#define SYS_gettimeofday 39             /* gettimeofday(struct timeval *) */
#define SYS_alarm     40                /* alarm(seconds): returns the seconds that were left */
#define SYS_pause     41
#define SYS_sigaction 42                /* sigaction(sig, const struct sigaction *, struct sigaction *) */
#define SYS_sigprocmask 43              /* sigprocmask(how, const sigset_t *, sigset_t *) */
#define SYS_sigreturn 44                /* leaves a signal handler (the handler returns to sa_restorer, which calls this) */
#define SYS_sigpending 45
#define SYS_sigsuspend 46
#define SYS_setitimer 47                /* setitimer(which, const struct itimerval *, struct itimerval *) */
#define SYS_getitimer 48
#define SYS_select    49                /* select(int *block): nfds, readfds, writefds, exceptfds, timeout */
#define SYS_poll      50                /* poll(struct pollfd *, nfds, timeout in ms) */
#define SYS_getuid    51
#define SYS_geteuid   52
#define SYS_getgid    53
#define SYS_getegid   54
#define SYS_setuid    55
#define SYS_setgid    56
#define SYS_utime     57                /* utime(path, const struct utimbuf *) */
#define SYS_symlink   58
#define SYS_readlink  59                /* readlink(path, buf, size) */
#define SYS_access    60
#define SYS_truncate  61                /* truncate(path, length) */
#define SYS_ftruncate 62
#define SYS_fsync     63
#define SYS_uname     64                /* uname(struct utsname *) */
#define SYS_times     65                /* times(struct tms *): ticks */
#define SYS_getpgrp   66
#define SYS_setpgid   67
#define SYS_setsid    68
#define SYS_nice      69
/* 70 is v32nix's yield; 71..74 are v32nix's (D61): the effective ids alone, and the supplementary groups; 75 and 76 are
 * v32nix's too; 77 and 78 are its FIFOs and file locks (D79); 79..91 are its sockets (D80) and 92..98 its threads and
 * futexes (D81); 99 is mountinfo, 100..106 System V shared memory and semaphores (D94) and 107..110
 * message queues (D95) */
#define SYS_seteuid   71
#define SYS_setegid   72
#define SYS_getgroups 73                /* getgroups(n, list): the count; n = 0 only counts */
#define SYS_setgroups 74                /* setgroups(n, list): the superuser only */
#define SYS_mkfifo    77                /* mkfifo(path, mode) */
#define SYS_flock     78                /* flock(fd, op) */
#define SYS_yield     70                /* sched_yield() */
#define SYS_socket      79              /* socket(domain, type, protocol) */
#define SYS_bind        80              /* bind(fd, addr, len): lengths in words */
#define SYS_listen      81
#define SYS_accept      82              /* accept(fd, addr, socklen_t *lenp) */
#define SYS_connect     83
#define SYS_sendto      84              /* sendto(int *blk): fd, buf, n, flags, addr, len */
#define SYS_recvfrom    85              /* recvfrom(int *blk): fd, buf, n, flags, addr, lenp */
#define SYS_shutdown    86              /* the socket call (v32nix's own header names it SYS_sockshutdown: its 76 is the machine's) */
#define SYS_getsockname 87
#define SYS_getpeername 88
#define SYS_setsockopt  89              /* setsockopt(int *blk): fd, level, name, value, len */
#define SYS_getsockopt  90              /* getsockopt(int *blk): fd, level, name, value, lenp */
#define SYS_socketpair  91              /* socketpair(domain, type, int sv[2]) */
#define SYS_thread_create 92            /* thread_create(int *blk): start, sp, arg, tls; the new tid */
#define SYS_thread_exit   93            /* thread_exit(value): does not return */
#define SYS_thread_join   94            /* thread_join(tid, int *value) */
#define SYS_thread_detach 95
#define SYS_gettid        96            /* gettid(what): 0 the thread id, 1 the thread word (tls) */
#define SYS_futex_wait    97            /* futex_wait(int *addr, expected, ticks): ticks 0 = no limit */
#define SYS_futex_wake    98            /* futex_wake(int *addr, n): how many it woke */
#define SYS_mountinfo     99            /* v32nix's: mountinfo(int *buf, max); df uses it, the library does not */
#define SYS_shmget       100            /* System V shared memory and semaphores (<sys/shm.h>, <sys/sem.h>) */
#define SYS_shmat        101            /* shmat(id, addr, flags): the address */
#define SYS_shmdt        102
#define SYS_shmctl       103
#define SYS_semget       104
#define SYS_semop        105            /* semop(id, struct sembuf *, n) */
#define SYS_semctl       106            /* semctl(int *blk): id, num, cmd, arg */
#define SYS_msgget       107            /* System V message queues (<sys/msg.h>) */
#define SYS_msgsnd       108            /* msgsnd(int *blk): id, msgp, size, flags */
#define SYS_msgrcv       109            /* msgrcv(int *blk): id, msgp, size, type, flags */
#define SYS_msgctl       110
#define SYS_sync         111            /* v32nix D98: sync() */
#define SYS_getsid       112            /* v32nix D98: getsid(pid) */

#endif
