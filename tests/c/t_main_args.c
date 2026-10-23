/* main(argc, argv) is filled in by the program's v32_main_args hook; main's value goes to v32_main_exit */
#include "check.h"

static char *args[3] = { "prog", "-x", 0 };
static int seen_default_argc = -1;
static int exit_status = -1;

char **v32_main_args(int *argc, char **argv)
{
    seen_default_argc = *argc;         /* the defaults are argc 0, argv NULL */
    CHECK(argv == 0);
    *argc = 2;
    return args;
}

void v32_main_exit(int status)
{
    exit_status = status;
    CHECK(status == 42);
}

int main(int argc, char **argv)
{
    CHECK(seen_default_argc == 0);
    CHECK(argc == 2);
    CHECK(argv[0][0] == 'p');
    CHECK(argv[1][1] == 'x');
    CHECK(argv[2] == 0);
    return 42;
}
