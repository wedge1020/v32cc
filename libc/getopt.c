/* getopt.c -- getopt(3): single-letter options, "ab:c::" strings, clustering ("-abc"), "--" and the error messages; and GNU's
 * getopt_long / getopt_long_only (--name, --name=value, --name value, unambiguous abbreviations).  No permutation: the first operand
 * ends the options. */
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <getopt.h>

char *optarg;
int optind = 1, opterr = 1, optopt;
static int nextchar;            /* position inside a cluster of options; 0 = start of a new argument */

int getopt(int argc, char *const argv[], const char *optstring)
{
    char *arg, *p;
    int c;
    optarg = NULL;
    if (optind == 0) {                              /* the caller asks for a restart */
        optind = 1;
        nextchar = 0;
    }
    if (!nextchar) {
        if (optind >= argc)
            return -1;
        arg = argv[optind];
        if (!arg || arg[0] != '-' || arg[1] == 0)
            return -1;
        if (arg[1] == '-' && arg[2] == 0) {
            optind++;
            return -1;
        }
        nextchar = 1;
    }
    arg = argv[optind];
    c = arg[nextchar++];
    optopt = c;
    p = c == ':' ? NULL : strchr(optstring, c);
    if (!p) {
        if (opterr && optstring[0] != ':')
            fprintf(stderr, "%s: invalid option -- '%c'\n", argv[0], c);
        if (!arg[nextchar]) {
            optind++;
            nextchar = 0;
        }
        return '?';
    }
    if (p[1] == ':') {
        if (arg[nextchar]) {                        /* -ovalue */
            optarg = arg + nextchar;
        } else if (p[2] != ':') {                   /* -o value */
            if (optind + 1 >= argc) {
                optind++;
                nextchar = 0;
                if (opterr && optstring[0] != ':')
                    fprintf(stderr, "%s: option requires an argument -- '%c'\n", argv[0], c);
                return optstring[0] == ':' ? ':' : '?';
            }
            optarg = argv[++optind];
        }
        optind++;
        nextchar = 0;
        return c;
    }
    if (!arg[nextchar]) {
        optind++;
        nextchar = 0;
    }
    return c;
}

/* one long option at argv[optind] (after its dashes: name); returns what getopt_long returns */
static int long_option(int argc, char *const argv[], const char *optstring, const char *name, const struct option *lo, int *longindex)
{
    const char *eq = strchr(name, '=');
    size_t n = eq ? (size_t)(eq - name) : strlen(name);
    int i, found = -1, exact = 0, ambiguous = 0;
    for (i = 0; lo[i].name; i++) {
        if (strncmp(lo[i].name, name, n))
            continue;
        if (strlen(lo[i].name) == n) {
            found = i;
            exact = 1;
            break;
        }
        if (found < 0)
            found = i;
        else if (lo[i].has_arg != lo[found].has_arg || lo[i].flag != lo[found].flag || lo[i].val != lo[found].val)
            ambiguous = 1;
    }
    optind++;
    if (found < 0 || (ambiguous && !exact)) {
        if (opterr && optstring[0] != ':')
            fprintf(stderr, "%s: %s option '--%.*s'\n", argv[0], found < 0 ? "unrecognized" : "ambiguous", (int)n, name);
        optopt = 0;
        return '?';
    }
    if (longindex)
        *longindex = found;
    if (lo[found].has_arg == no_argument) {
        if (eq) {
            if (opterr && optstring[0] != ':')
                fprintf(stderr, "%s: option '--%s' doesn't allow an argument\n", argv[0], lo[found].name);
            optopt = lo[found].val;
            return '?';
        }
    } else if (eq) {
        optarg = (char *)eq + 1;
    } else if (lo[found].has_arg == required_argument) {
        if (optind >= argc) {
            if (opterr && optstring[0] != ':')
                fprintf(stderr, "%s: option '--%s' requires an argument\n", argv[0], lo[found].name);
            optopt = lo[found].val;
            return optstring[0] == ':' ? ':' : '?';
        }
        optarg = argv[optind++];
    }
    if (lo[found].flag) {
        *lo[found].flag = lo[found].val;
        return 0;
    }
    return lo[found].val;
}

static int getopt_long_common(int argc, char *const argv[], const char *optstring, const struct option *longopts, int *longindex,
                              int long_only)
{
    char *arg;
    if (optind == 0) {
        optind = 1;
        nextchar = 0;
    }
    optarg = NULL;
    if (!nextchar && optind < argc) {
        arg = argv[optind];
        if (arg && arg[0] == '-' && arg[1] == '-' && arg[2])
            return long_option(argc, argv, optstring, arg + 2, longopts, longindex);
        if (long_only && arg && arg[0] == '-' && arg[1] && arg[1] != '-') {
            /* -name is a long option when one matches it; otherwise the short options */
            const char *eq = strchr(arg + 1, '=');
            size_t n = eq ? (size_t)(eq - arg - 1) : strlen(arg + 1);
            int i;
            for (i = 0; longopts[i].name; i++)
                if (!strncmp(longopts[i].name, arg + 1, n) && (n > 1 || !strchr(optstring, arg[1])))
                    return long_option(argc, argv, optstring, arg + 1, longopts, longindex);
        }
    }
    return getopt(argc, argv, optstring);
}

int getopt_long(int argc, char *const argv[], const char *optstring, const struct option *longopts, int *longindex)
{
    return getopt_long_common(argc, argv, optstring, longopts, longindex, 0);
}

int getopt_long_only(int argc, char *const argv[], const char *optstring, const struct option *longopts, int *longindex)
{
    return getopt_long_common(argc, argv, optstring, longopts, longindex, 1);
}
