/* errno.c -- errno is per thread (<errno.h>: *__errno()).  Until a second thread exists it is one global and costs no system call;
 * after that, a thread other than the main one keeps it in its thread block (the kernel's thread word, gettid(1)). */
#include <errno.h>
#include "v32lock.h"

int __errno_global;

int *__errno(void)
{
    int w;
    if (__threaded && (w = __v32_gettid(1)) > 0)
        return &((struct __pthread *)w)->err;
    return &__errno_global;
}
