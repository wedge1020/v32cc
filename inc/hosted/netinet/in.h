#ifndef _V32CC_HOSTED_NETINET_IN_H
#define _V32CC_HOSTED_NETINET_IN_H
#include <sys/socket.h>
typedef unsigned int in_addr_t;
typedef unsigned int in_port_t;
struct in_addr {
    in_addr_t s_addr;
};
struct sockaddr_in {
    sa_family_t sin_family;
    in_port_t sin_port;
    struct in_addr sin_addr;
    char sin_zero[8];
};
#define INADDR_ANY      ((in_addr_t)0)
#define INADDR_LOOPBACK ((in_addr_t)0x7F000001)
#define IPPROTO_TCP 6
#define IPPROTO_UDP 17
/* the machine is not byte-oriented: these keep the value as it is, which is what a program talking to itself needs */
#define htons(x) ((unsigned)(x))
#define ntohs(x) ((unsigned)(x))
#define htonl(x) ((unsigned)(x))
#define ntohl(x) ((unsigned)(x))
#endif
