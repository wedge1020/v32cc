#ifndef _V32CC_HOSTED_SYS_SELECT_H
#define _V32CC_HOSTED_SYS_SELECT_H
#include <sys/types.h>
#include <sys/time.h>
#define FD_SETSIZE 32
typedef struct { unsigned bits; } fd_set;
#define FD_ZERO(s)     ((s)->bits = 0)
#define FD_SET(fd, s)  ((s)->bits |= 1u << (fd))
#define FD_CLR(fd, s)  ((s)->bits &= ~(1u << (fd)))
#define FD_ISSET(fd, s) (((s)->bits >> (fd)) & 1)
int select(int nfds, fd_set *readfds, fd_set *writefds, fd_set *exceptfds, struct timeval *timeout);
#endif
