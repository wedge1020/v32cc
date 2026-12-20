/* glob.c -- glob(3): the names that a wildcard pattern matches, found by walking the directories (fnmatch.c does the matching).  Each component
 * of the pattern that has a wildcard in it is matched against the entries of the directory so far; the others are taken as they are and the
 * whole name is checked at the end.  Names that start with a period are matched only by a pattern that starts with one.  No braces, no ~. */
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <glob.h>
#include <fnmatch.h>
#include <sys/stat.h>

struct gstate {
    char **v;                           /* the matches so far */
    size_t n, cap;
    int flags;
    int (*errfunc)(const char *, int);
    int err;                            /* GLOB_NOSPACE or GLOB_ABORTED: stops everything */
};

static int has_magic(const char *s, int flags)
{
    for (; *s; s++) {
        if (*s == '*' || *s == '?' || *s == '[')
            return 1;
        if (*s == '\\' && !(flags & GLOB_NOESCAPE) && s[1])
            s++;
    }
    return 0;
}

static void unescape(char *dst, const char *src, int flags)
{
    for (; *src; src++) {
        if (*src == '\\' && !(flags & GLOB_NOESCAPE) && src[1])
            src++;
        *dst++ = *src;
    }
    *dst = 0;
}

static void add(struct gstate *g, const char *path)
{
    char *copy;
    if (g->err)
        return;
    if (g->n + 2 > g->cap) {
        size_t nc = g->cap ? g->cap * 2 : 16;
        char **nv = realloc(g->v, nc * sizeof(char *));
        if (!nv) {
            g->err = GLOB_NOSPACE;
            return;
        }
        g->v = nv;
        g->cap = nc;
    }
    copy = strdup(path);
    if (!copy) {
        g->err = GLOB_NOSPACE;
        return;
    }
    g->v[g->n++] = copy;
}

static int cmp(const void *a, const void *b)
{
    return strcmp(*(char *const *)a, *(char *const *)b);
}

/* prefix: the path so far ("" or ends with '/'); rest: the components still to match */
static void expand(struct gstate *g, const char *prefix, const char *rest)
{
    size_t n, pl;
    char *comp, *path, *lit;
    const char *next;
    struct stat st;

    while (rest[0] == '/')              /* a run of slashes is one */
        rest++;
    if (g->err)
        return;
    if (rest[0] == 0) {                 /* the pattern ended (possibly with a slash): the path must exist */
        if (prefix[0] && lstat(prefix, &st) == 0)
            add(g, prefix);
        return;
    }
    next = strchr(rest, '/');
    n = next ? (size_t)(next - rest) : strlen(rest);
    pl = strlen(prefix);
    comp = malloc(n + 1);
    path = malloc(pl + n + 3);
    if (!comp || !path) {
        free(comp);
        free(path);
        g->err = GLOB_NOSPACE;
        return;
    }
    memcpy(comp, rest, n);
    comp[n] = 0;
    if (!has_magic(comp, g->flags)) {
        lit = malloc(n + 1);
        if (!lit) {
            g->err = GLOB_NOSPACE;
        } else {
            unescape(lit, comp, g->flags);
            strcpy(path, prefix);
            strcat(path, lit);
            free(lit);
            if (next == NULL) {
                if (lstat(path, &st) == 0)
                    add(g, path);
            } else {
                strcat(path, "/");
                expand(g, path, next + 1);
            }
        }
    } else {
        DIR *d = opendir(pl ? prefix : ".");
        struct dirent *e;
        if (!d) {
            if (g->errfunc && g->errfunc(pl ? prefix : ".", 0))
                g->err = GLOB_ABORTED;
            else if (g->flags & GLOB_ERR)
                g->err = GLOB_ABORTED;
        } else {
            while ((e = readdir(d)) != NULL && !g->err) {
                char *ep;
                if (fnmatch(comp, e->d_name, FNM_PERIOD | ((g->flags & GLOB_NOESCAPE) ? FNM_NOESCAPE : 0)) != 0)
                    continue;
                ep = malloc(pl + strlen(e->d_name) + 2);
                if (!ep) {
                    g->err = GLOB_NOSPACE;
                    break;
                }
                strcpy(ep, prefix);
                strcat(ep, e->d_name);
                if (next == NULL) {
                    add(g, ep);
                } else if (stat(ep, &st) == 0 && S_ISDIR(st.st_mode)) {
                    strcat(ep, "/");
                    expand(g, ep, next + 1);
                }
                free(ep);
            }
            closedir(d);
        }
    }
    free(comp);
    free(path);
}

int glob(const char *pattern, int flags, int (*errfunc)(const char *, int), glob_t *pglob)
{
    struct gstate g;
    size_t i, first, offs = 0, total;
    char **nv;

    memset(&g, 0, sizeof g);
    g.flags = flags;
    g.errfunc = errfunc;
    if (!(flags & GLOB_APPEND)) {
        pglob->gl_pathc = 0;
        pglob->gl_pathv = NULL;
        if (!(flags & GLOB_DOOFFS))
            pglob->gl_offs = 0;
    }
    if (flags & GLOB_DOOFFS)
        offs = pglob->gl_offs;
    if (pattern[0] == '/')
        expand(&g, "/", pattern + 1);
    else
        expand(&g, "", pattern);
    if (g.err) {
        for (i = 0; i < g.n; i++)
            free(g.v[i]);
        free(g.v);
        return g.err;
    }
    if (g.n == 0) {
        free(g.v);
        if (!(flags & GLOB_NOCHECK))
            return GLOB_NOMATCH;
        g.v = malloc(2 * sizeof(char *));
        if (!g.v)
            return GLOB_NOSPACE;
        g.v[0] = strdup(pattern);
        if (!g.v[0])
            return GLOB_NOSPACE;
        g.n = 1;
    } else {
        if (flags & GLOB_MARK) {
            struct stat st;
            for (i = 0; i < g.n; i++)
                if (stat(g.v[i], &st) == 0 && S_ISDIR(st.st_mode) && g.v[i][strlen(g.v[i]) - 1] != '/') {
                    char *m = realloc(g.v[i], strlen(g.v[i]) + 2);
                    if (m) {
                        strcat(m, "/");
                        g.v[i] = m;
                    }
                }
        }
    }
    if (!(flags & GLOB_NOSORT) && g.n > 1)       /* after the marks: "d/" sorts as the name it ends up as */
        qsort(g.v, g.n, sizeof(char *), cmp);
    first = (flags & GLOB_APPEND) ? pglob->gl_pathc : 0;
    total = (flags & GLOB_APPEND ? offs : offs) + first + g.n + 1;
    nv = realloc(pglob->gl_pathv, total * sizeof(char *));
    if (!nv) {
        for (i = 0; i < g.n; i++)
            free(g.v[i]);
        free(g.v);
        return GLOB_NOSPACE;
    }
    if (!(flags & GLOB_APPEND))
        for (i = 0; i < offs; i++)
            nv[i] = NULL;
    for (i = 0; i < g.n; i++)
        nv[offs + first + i] = g.v[i];
    nv[offs + first + g.n] = NULL;
    pglob->gl_pathv = nv;
    pglob->gl_pathc = first + g.n;
    free(g.v);
    return 0;
}

void globfree(glob_t *pglob)
{
    size_t i;
    if (!pglob->gl_pathv)
        return;
    for (i = 0; i < pglob->gl_pathc; i++)
        free(pglob->gl_pathv[pglob->gl_offs + i]);
    free(pglob->gl_pathv);
    pglob->gl_pathv = NULL;
    pglob->gl_pathc = 0;
}
