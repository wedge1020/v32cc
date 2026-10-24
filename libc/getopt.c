/* getopt.c -- getopt(3): single-letter options, "ab:c::" strings, clustering ("-abc"), "--" and the error messages. */
#include <stdio.h>
#include <string.h>
#include <unistd.h>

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
