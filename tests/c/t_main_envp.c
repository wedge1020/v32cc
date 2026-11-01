/* main(argc, argv, envp): the third parameter comes from the program's v32_main_envp hook (NULL when there is none) */
#include "check.h"

static char *args[2] = { "prog", 0 };
static char *env[3] = { "A=1", "B=2", 0 };

char **v32_main_args(int *argc, char **argv)
{
    CHECK(argv == 0);
    *argc = 1;
    return args;
}

char **v32_main_envp(void)
{
    return env;
}

int main(int argc, char **argv, char **envp)
{
    CHECK(argc == 1);
    CHECK(argv[0][0] == 'p');
    CHECK(envp == env);
    CHECK(envp[1][0] == 'B');
    CHECK(envp[2] == 0);
    return 0;
}
