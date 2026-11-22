#ifndef _V32CC_HOSTED_SCHED_H
#define _V32CC_HOSTED_SCHED_H
/* sched_yield: give the CPU to another thread or process (v32nix's yield, system call 70); 0 on a bare console */
int sched_yield(void);
#endif
