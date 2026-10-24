/* env.c -- the environment: environ, getenv, setenv, putenv, unsetenv, clearenv.  The table starts empty; a kernel that
 * passes an environment to a new program (exec's third argument) hands it to v32_set_environ before main runs. */
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>

static char *empty[1];
char **environ = empty;
static int own;                 /* the table was allocated here and may be changed in place */
static int cap;

void v32_set_environ(char **envp)
{
    environ = envp ? envp : empty;
    own = 0;
}

static int name_len(const char *s)
{
    int n = 0;
    while (s[n] && s[n] != '=')
        n++;
    return n;
}

static int find(const char *name, size_t len)
{
    int i;
    for (i = 0; environ[i]; i++)
        if (strncmp(environ[i], name, len) == 0 && environ[i][len] == '=')
            return i;
    return -1;
}

static int make_own(int extra)
{
    int n = 0, i;
    char **t;
    while (environ[n])
        n++;
    if (own && n + extra + 1 <= cap)
        return 0;
    cap = (n + extra + 1) * 2 + 8;
    t = (char **)malloc((size_t)cap);
    if (!t) {
        errno = ENOMEM;
        return -1;
    }
    for (i = 0; i <= n; i++)
        t[i] = environ[i];
    environ = t;
    own = 1;
    return 0;
}

char *getenv(const char *name)
{
    int i = find(name, strlen(name));
    return i < 0 ? NULL : environ[i] + strlen(name) + 1;
}

int putenv(char *string)
{
    size_t len = name_len(string);
    int i;
    if (!string[len]) {
        errno = EINVAL;
        return -1;
    }
    if (make_own(1) < 0)
        return -1;
    i = find(string, len);
    if (i < 0) {
        for (i = 0; environ[i]; i++)
            ;
        environ[i + 1] = NULL;
    }
    environ[i] = string;
    return 0;
}

int setenv(const char *name, const char *value, int overwrite)
{
    size_t nl = strlen(name), vl = strlen(value);
    char *s;
    int i;
    if (nl == 0 || strchr(name, '=')) {
        errno = EINVAL;
        return -1;
    }
    if (!overwrite && find(name, nl) >= 0)
        return 0;
    s = (char *)malloc(nl + vl + 2);
    if (!s) {
        errno = ENOMEM;
        return -1;
    }
    memcpy(s, name, nl);
    s[nl] = '=';
    strcpy(s + nl + 1, value);
    if (make_own(1) < 0) {
        free(s);
        return -1;
    }
    i = find(name, nl);
    if (i < 0) {
        for (i = 0; environ[i]; i++)
            ;
        environ[i + 1] = NULL;
    }
    environ[i] = s;
    return 0;
}

int unsetenv(const char *name)
{
    size_t nl = strlen(name);
    int i;
    if (nl == 0 || strchr(name, '=')) {
        errno = EINVAL;
        return -1;
    }
    if (make_own(0) < 0)
        return -1;
    while ((i = find(name, nl)) >= 0) {
        for (; environ[i]; i++)
            environ[i] = environ[i + 1];
    }
    return 0;
}

int clearenv(void)
{
    environ = empty;
    own = 0;
    return 0;
}
