/* utmp.c -- getutent and friends: fixed-size records in /var/run/utmp (path changeable with utmpname). */
#include <utmp.h>
#include <stdio.h>
#include <string.h>

static char *path = UTMP_FILE;
static FILE *fp;
static struct utmp last;

int utmpname(const char *file)
{
    static char name[128];
    strncpy(name, file, sizeof name - 1);
    path = name;
    endutent();
    return 0;
}

void setutent(void)
{
    if (fp)
        rewind(fp);
}

void endutent(void)
{
    if (fp)
        fclose(fp);
    fp = NULL;
}

struct utmp *getutent(void)
{
    if (!fp && !(fp = fopen(path, "r+")) && !(fp = fopen(path, "r")))
        return NULL;
    if (fread(&last, sizeof last, 1, fp) != 1)
        return NULL;
    return &last;
}

struct utmp *getutid(const struct utmp *u)
{
    struct utmp *p;
    setutent();
    while ((p = getutent()) != NULL)
        if (p->ut_type == u->ut_type && (u->ut_type < INIT_PROCESS || memcmp(p->ut_id, u->ut_id, 4) == 0))
            return p;
    return NULL;
}

struct utmp *getutline(const struct utmp *u)
{
    struct utmp *p;
    setutent();
    while ((p = getutent()) != NULL)
        if ((p->ut_type == LOGIN_PROCESS || p->ut_type == USER_PROCESS) && strncmp(p->ut_line, u->ut_line, UT_LINESIZE) == 0)
            return p;
    return NULL;
}

struct utmp *pututline(const struct utmp *u)
{
    struct utmp *p = getutid(u);
    if (!fp && !(fp = fopen(path, "r+")) && !(fp = fopen(path, "w+")))
        return NULL;
    if (p)
        fseek(fp, -(long)sizeof last, SEEK_CUR);
    else
        fseek(fp, 0, SEEK_END);
    if (fwrite(u, sizeof *u, 1, fp) != 1)
        return NULL;
    fflush(fp);
    last = *u;
    return &last;
}
