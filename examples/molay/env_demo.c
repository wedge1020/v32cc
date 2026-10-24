/* env_demo.c -- the environment: environ, getenv, setenv, putenv; and getopt for the arguments. */
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>

extern char **environ;

int main(int ac, char *av[])
{
    int c, verbose = 0;
    char *name = NULL, **p;

    while ((c = getopt(ac, av, "vn:")) != -1)
        switch (c) {
        case 'v': verbose = 1; break;
        case 'n': name = optarg; break;
        default: fprintf(stderr, "usage: %s [-v] [-n name]\n", av[0]); return 2;
        }
    if (name)
        setenv("DEMO_NAME", name, 1);
    putenv("DEMO_FLAG=on");
    for (p = environ; *p; p++)
        if (verbose || strncmp(*p, "DEMO_", 5) == 0)
            puts(*p);
    for (; optind < ac; optind++)
        printf("%s=%s\n", av[optind], getenv(av[optind]) ? getenv(av[optind]) : "(unset)");
    return 0;
}
