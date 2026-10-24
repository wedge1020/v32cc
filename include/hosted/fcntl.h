#ifndef _V32CC_HOSTED_FCNTL_H
#define _V32CC_HOSTED_FCNTL_H
/* Only the constants: there are no file descriptors, use <stdio.h>. */
#define O_RDONLY 0
#define O_WRONLY 1
#define O_RDWR   2
#define O_CREAT  0100
#define O_TRUNC  01000
#define O_APPEND 02000
#endif
