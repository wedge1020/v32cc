/* HOSTED -- sockets (<sys/socket.h>, <netdb.h>): the constants and layouts, the failure with no kernel, and the calls on a
 * fake kernel (v32_set_syscall): arguments and blocks as the kernel expects them, errno, send/recv, socketpair, gethostbyname */
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <unistd.h>
#include <sys/syscall.h>
#include "check.h"

void v32_set_syscall(int (*fn)(int n, int a, int b, int c));

/* the fake kernel: remembers the last call and a copy of the block of a block call; answers with `answer` */
static int last_n, last_a, last_b, last_c, answer, calls, blk[6];

static int kernel(int n, int a, int b, int c)
{
    calls++;
    last_n = n; last_a = a; last_b = b; last_c = c;
    if (n == SYS_sendto || n == SYS_recvfrom)
        memcpy(blk, (int *)a, 6 * sizeof(int));
    if (n == SYS_setsockopt || n == SYS_getsockopt)
        memcpy(blk, (int *)a, 5 * sizeof(int));
    return n == SYS_open ? -ENOENT : answer;
}

int main(void)
{
    struct sockaddr_in sin;
    struct sockaddr sa;
    socklen_t len = 11;
    int one = 1, sv[2], buf[4], v = 0, c;
    struct hostent *h;

    CHECK(sizeof(struct sockaddr) == 15 && sizeof(struct sockaddr_in) == 11 && sizeof(struct sockaddr_un) == 109);
    CHECK(sizeof(struct in_addr) == 1);
    CHECK(SOMAXCONN == 8 && SO_REUSEADDR == 2 && SO_TYPE == 3 && SO_ERROR == 4 && SO_KEEPALIVE == 9 && SOL_SOCKET == 1);
    CHECK(MSG_PEEK == 2 && MSG_DONTWAIT == 0x40 && HOST_NOT_FOUND == 1);
    CHECK(SYS_socket == 79 && SYS_bind == 80 && SYS_listen == 81 && SYS_accept == 82 && SYS_connect == 83);
    CHECK(SYS_sendto == 84 && SYS_recvfrom == 85 && SYS_shutdown == 86 && SYS_getsockname == 87 && SYS_getpeername == 88);
    CHECK(SYS_setsockopt == 89 && SYS_getsockopt == 90 && SYS_socketpair == 91);
    CHECK(ECONNREFUSED == 111 && EPROTONOSUPPORT == 93 && EOPNOTSUPP == 95 && ENOTSUP == EOPNOTSUPP && EMSGSIZE == 90);
    CHECK(strcmp(strerror(EISCONN), "unknown error 106") != 0 && strcmp(strerror(EMSGSIZE), "unknown error 90") != 0);

    /* no kernel: ENOSYS */
    errno = 0; CHECK(socket(AF_INET, SOCK_STREAM, 0) == -1 && errno == ENOSYS);
    errno = 0; CHECK(bind(3, &sa, 11) == -1 && errno == ENOSYS);
    errno = 0; CHECK(listen(3, 5) == -1 && errno == ENOSYS);
    errno = 0; CHECK(accept(3, &sa, &len) == -1 && errno == ENOSYS);
    errno = 0; CHECK(connect(3, &sa, 11) == -1 && errno == ENOSYS);
    errno = 0; CHECK(send(3, buf, 4, 0) == -1 && errno == ENOSYS);
    errno = 0; CHECK(recv(3, buf, 4, 0) == -1 && errno == ENOSYS);
    errno = 0; CHECK(sendto(3, buf, 4, 0, &sa, 11) == -1 && errno == ENOSYS);
    errno = 0; CHECK(recvfrom(3, buf, 4, 0, &sa, &len) == -1 && errno == ENOSYS);
    errno = 0; CHECK(shutdown(3, SHUT_RDWR) == -1 && errno == ENOSYS);
    errno = 0; CHECK(setsockopt(3, SOL_SOCKET, SO_REUSEADDR, &one, 1) == -1 && errno == ENOSYS);
    errno = 0; CHECK(getsockopt(3, SOL_SOCKET, SO_TYPE, &v, &len) == -1 && errno == ENOSYS);
    errno = 0; CHECK(getsockname(3, &sa, &len) == -1 && errno == ENOSYS);
    errno = 0; CHECK(getpeername(3, &sa, &len) == -1 && errno == ENOSYS);
    errno = 0; CHECK(socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == -1 && errno == ENOSYS);

    /* a kernel: the simple calls pass their arguments through */
    v32_set_syscall(kernel);
    answer = 5;
    CHECK(socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP) == 5 && last_n == 79 && last_a == 2 && last_b == 2 && last_c == 17);
    answer = 0;
    CHECK(bind(4, (struct sockaddr *)&sin, 11) == 0 && last_n == 80 && last_a == 4 && last_b == (int)&sin && last_c == 11);
    CHECK(listen(4, SOMAXCONN) == 0 && last_n == 81 && last_a == 4 && last_b == 8);
    CHECK(accept(4, &sa, &len) == 0 && last_n == 82 && last_b == (int)&sa && last_c == (int)&len);
    CHECK(accept(4, NULL, NULL) == 0 && last_b == 0 && last_c == 0);
    CHECK(connect(4, &sa, 11) == 0 && last_n == 83 && last_b == (int)&sa && last_c == 11);
    CHECK(shutdown(4, SHUT_WR) == 0 && last_n == 86 && last_a == 4 && last_b == 1);
    CHECK(getsockname(4, &sa, &len) == 0 && last_n == 87 && last_b == (int)&sa && last_c == (int)&len);
    CHECK(getpeername(4, &sa, &len) == 0 && last_n == 88 && last_b == (int)&sa && last_c == (int)&len);

    /* the block calls */
    answer = 3;
    CHECK(sendto(4, buf, 3, MSG_DONTWAIT, &sa, 11) == 3 && last_n == 84 && last_b == 0 && last_c == 0);
    CHECK(blk[0] == 4 && blk[1] == (int)buf && blk[2] == 3 && blk[3] == 0x40 && blk[4] == (int)&sa && blk[5] == 11);
    CHECK(recvfrom(4, buf, 4, MSG_PEEK, &sa, &len) == 3 && last_n == 85);
    CHECK(blk[0] == 4 && blk[1] == (int)buf && blk[2] == 4 && blk[3] == 2 && blk[4] == (int)&sa && blk[5] == (int)&len);
    answer = 0;
    CHECK(setsockopt(4, SOL_SOCKET, SO_REUSEADDR, &one, 1) == 0 && last_n == 89);
    CHECK(blk[0] == 4 && blk[1] == 1 && blk[2] == 2 && blk[3] == (int)&one && blk[4] == 1);
    CHECK(getsockopt(4, SOL_SOCKET, SO_TYPE, &v, &len) == 0 && last_n == 90);
    CHECK(blk[0] == 4 && blk[1] == 1 && blk[2] == 3 && blk[3] == (int)&v && blk[4] == (int)&len);

    /* send and recv: no address */
    answer = 2;
    CHECK(send(5, buf, 2, 0) == 2 && last_n == 84 && blk[0] == 5 && blk[2] == 2 && blk[4] == 0 && blk[5] == 0);
    CHECK(recv(5, buf, 4, MSG_DONTWAIT) == 2 && last_n == 85 && blk[3] == 0x40 && blk[4] == 0 && blk[5] == 0);

    /* errors come back as -errno */
    answer = -ECONNREFUSED;
    errno = 0; CHECK(connect(4, &sa, 11) == -1 && errno == ECONNREFUSED);
    errno = 0; CHECK(sendto(4, buf, 1, 0, NULL, 0) == -1 && errno == ECONNREFUSED);
    answer = -1;
    errno = 0; CHECK(listen(4, 1) == -1 && errno == EBADF);
    errno = 0; CHECK(socket(99, 1, 0) == -1 && errno == EINVAL);

    /* socketpair: protocol must be 0, the kernel gets the address of sv */
    calls = 0;
    errno = 0; CHECK(socketpair(AF_UNIX, SOCK_STREAM, 6, sv) == -1 && errno == EPROTONOSUPPORT && calls == 0);
    answer = 0;
    CHECK(socketpair(AF_UNIX, SOCK_DGRAM, 0, sv) == 0 && last_n == 91 && last_a == 1 && last_b == 2 && last_c == (int)sv);

    /* gethostbyname: the hosts file is not there (the fake kernel says ENOENT) */
    h = gethostbyname("10.1.2.3");
    CHECK(h != NULL && h->h_addrtype == AF_INET && h->h_length == sizeof(struct in_addr));
    c = h ? ((struct in_addr *)h->h_addr)->s_addr == 0x0A010203 : 0;
    CHECK(c && h->h_addr_list[1] == NULL && h->h_aliases[0] == NULL && strcmp(h->h_name, "10.1.2.3") == 0);
    h_errno = 0;
    CHECK(gethostbyname("nosuchhost") == NULL && h_errno == HOST_NOT_FOUND);
    CHECK(getservbyname("echo", "tcp") == NULL);
    v32_set_syscall(NULL);
    return 0;
}
