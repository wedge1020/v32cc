#ifndef _V32CC_HOSTED_SYS_UIO_H
#define _V32CC_HOSTED_SYS_UIO_H
#include <sys/types.h>
struct iovec {
    void *iov_base;
    size_t iov_len;
};
#define IOV_MAX 16
/* One read() or write() per element, in order (not one atomic transfer: two processes writing a pipe can interleave between the
 * elements); a short transfer ends the call.  The result is the total, or -1 with errno when nothing was transferred. */
ssize_t readv(int fd, const struct iovec *iov, int iovcnt);
ssize_t writev(int fd, const struct iovec *iov, int iovcnt);
#endif
