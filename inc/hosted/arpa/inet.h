#ifndef _V32CC_HOSTED_ARPA_INET_H
#define _V32CC_HOSTED_ARPA_INET_H
#include <netinet/in.h>
in_addr_t inet_addr(const char *s);
char *inet_ntoa(struct in_addr a);
int inet_aton(const char *s, struct in_addr *a);
#endif
