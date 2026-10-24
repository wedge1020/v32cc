#ifndef _V32CC_HOSTED_PWD_H
#define _V32CC_HOSTED_PWD_H
#include <sys/types.h>
/* The user database is the text file /etc/passwd (name:password:uid:gid:gecos:home:shell), read with stdio. */
struct passwd {
    char *pw_name;
    char *pw_passwd;
    uid_t pw_uid;
    gid_t pw_gid;
    char *pw_gecos;
    char *pw_dir;
    char *pw_shell;
};
struct passwd *getpwnam(const char *name);
struct passwd *getpwuid(uid_t uid);
struct passwd *getpwent(void);
void setpwent(void);
void endpwent(void);
#endif
