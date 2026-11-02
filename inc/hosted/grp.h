#ifndef _V32CC_HOSTED_GRP_H
#define _V32CC_HOSTED_GRP_H
#include <sys/types.h>
/* /etc/group: name:password:gid:member,member */
struct group {
    char *gr_name;
    char *gr_passwd;
    gid_t gr_gid;
    char **gr_mem;
};
struct group *getgrnam(const char *name);
struct group *getgrgid(gid_t gid);
struct group *getgrent(void);
void setgrent(void);
void endgrent(void);
int setgroups(int size, const gid_t *list);         /* the superuser only (v32nix D61) */
int initgroups(const char *user, gid_t group);      /* the groups of /etc/group that list user as a member, plus group; needs the superuser */
#endif
