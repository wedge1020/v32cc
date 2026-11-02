/* pwd.c -- the user and group databases, /etc/passwd and /etc/group, read with stdio. */
#include <pwd.h>
#include <grp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LINE 256
static FILE *pwf, *grf;

static char *field(char **p)
{
    char *s = *p, *e = strchr(s, ':');
    if (e) {
        *e = 0;
        *p = e + 1;
    } else {
        *p = s + strlen(s);
        e = strchr(s, '\n');
        if (e)
            *e = 0;
    }
    return s;
}

void setpwent(void)
{
    if (pwf)
        fclose(pwf);
    pwf = NULL;
}

void endpwent(void) { setpwent(); }

struct passwd *getpwent(void)
{
    static struct passwd pw;
    static char line[LINE];
    char *p;
    if (!pwf && !(pwf = fopen("/etc/passwd", "r")))
        return NULL;
    while (fgets(line, LINE, pwf)) {
        if (line[0] == '#' || line[0] == '\n')
            continue;
        p = line;
        pw.pw_name = field(&p);
        pw.pw_passwd = field(&p);
        pw.pw_uid = atoi(field(&p));
        pw.pw_gid = atoi(field(&p));
        pw.pw_gecos = field(&p);
        pw.pw_dir = field(&p);
        pw.pw_shell = field(&p);
        return &pw;
    }
    return NULL;
}

struct passwd *getpwnam(const char *name)
{
    struct passwd *pw;
    setpwent();
    while ((pw = getpwent()) != NULL)
        if (strcmp(pw->pw_name, name) == 0)
            break;
    endpwent();
    return pw;
}

struct passwd *getpwuid(uid_t uid)
{
    struct passwd *pw;
    setpwent();
    while ((pw = getpwent()) != NULL)
        if (pw->pw_uid == uid)
            break;
    endpwent();
    return pw;
}

void setgrent(void)
{
    if (grf)
        fclose(grf);
    grf = NULL;
}

void endgrent(void) { setgrent(); }

struct group *getgrent(void)
{
    static struct group gr;
    static char line[LINE];
    static char *members[16];
    char *p, *list;
    int n;
    if (!grf && !(grf = fopen("/etc/group", "r")))
        return NULL;
    while (fgets(line, LINE, grf)) {
        if (line[0] == '#' || line[0] == '\n')
            continue;
        p = line;
        gr.gr_name = field(&p);
        gr.gr_passwd = field(&p);
        gr.gr_gid = atoi(field(&p));
        list = field(&p);
        n = 0;
        while (*list && n < 15) {
            members[n++] = list;
            list = strchr(list, ',');
            if (!list)
                break;
            *list++ = 0;
        }
        members[n] = NULL;
        gr.gr_mem = members;
        return &gr;
    }
    return NULL;
}

/* initgroups: the groups that list `user` as a member, plus `group`, become the process's supplementary groups (needs the superuser; at most 16) */
int initgroups(const char *user, gid_t group)
{
    gid_t list[16];
    struct group *g;
    int n = 0, i, j, seen;

    list[n++] = group;
    setgrent();
    while ((g = getgrent()) != NULL && n < 16) {
        seen = 0;
        for (i = 0; g->gr_mem[i]; i++)
            if (strcmp(g->gr_mem[i], user) == 0)
                seen = 1;
        for (j = 0; j < n; j++)
            if (list[j] == g->gr_gid)
                seen = 0;
        if (seen)
            list[n++] = g->gr_gid;
    }
    endgrent();
    return setgroups(n, list);
}

struct group *getgrnam(const char *name)
{
    struct group *g;
    setgrent();
    while ((g = getgrent()) != NULL)
        if (strcmp(g->gr_name, name) == 0)
            break;
    endgrent();
    return g;
}

struct group *getgrgid(gid_t gid)
{
    struct group *g;
    setgrent();
    while ((g = getgrent()) != NULL)
        if (g->gr_gid == gid)
            break;
    endgrent();
    return g;
}
