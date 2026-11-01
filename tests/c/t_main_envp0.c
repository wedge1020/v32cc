/* main(argc, argv, envp) with v32_main_args but no v32_main_envp: envp is NULL, argc and argv still come from the hook */
#include "check.h"

static char *args[2] = { "prog", 0 };

char **v32_main_args(int *argc, char **argv)
{
    (void) argv;
    *argc = 1;
    return args;
}

int main(int argc, char **argv, char **envp)
{
    CHECK(argc == 1);
    CHECK(argv[0][0] == 'p');
    CHECK(envp == 0);
    return 0;
}
