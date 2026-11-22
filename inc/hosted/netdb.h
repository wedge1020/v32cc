#ifndef _V32CC_HOSTED_NETDB_H
#define _V32CC_HOSTED_NETDB_H
#include <netinet/in.h>
struct hostent {
    char *h_name;
    char **h_aliases;
    int h_addrtype;
    int h_length;
    char **h_addr_list;
};
#define h_addr h_addr_list[0]
struct servent {
    char *s_name;
    char **s_aliases;
    int s_port;
    char *s_proto;
};
extern int h_errno;
#define HOST_NOT_FOUND 1
#define TRY_AGAIN      2
#define NO_RECOVERY    3
#define NO_DATA        4
struct hostent *gethostbyname(const char *name);
struct servent *getservbyname(const char *name, const char *proto);
int gethostname(char *name, size_t n);
#endif
