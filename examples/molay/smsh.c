/* smsh.c -- a small shell: read a line, split it into words, fork, exec, wait; cd and variables built in. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <errno.h>

#define MAXARGS 20
#define DFL_PROMPT "> "

extern char **environ;

char *next_cmd(char *prompt, FILE *fp)
{
    char *buf = malloc(512);
    printf("%s", prompt);
    if (fgets(buf, 512, fp) == NULL) {
        free(buf);
        return NULL;
    }
    return buf;
}

char **splitline(char *line)
{
    char **args = calloc(MAXARGS + 1, sizeof(char *));
    int n = 0;
    char *tok = strtok(line, " \t\n");
    while (tok && n < MAXARGS) {
        args[n++] = tok;
        tok = strtok(NULL, " \t\n");
    }
    args[n] = NULL;
    return args;
}

int execute(char **argv)
{
    int pid, child_info = -1;

    if (argv[0] == NULL)
        return 0;
    if ((pid = fork()) == -1)
        perror("fork");
    else if (pid == 0) {
        signal(SIGINT, SIG_DFL);
        signal(SIGQUIT, SIG_DFL);
        execvp(argv[0], argv);
        perror("cannot execute command");
        exit(1);
    } else {
        if (wait(&child_info) == -1)
            perror("wait");
    }
    return child_info;
}

int builtin(char **args, int *resultp)
{
    if (strcmp(args[0], "cd") == 0) {
        *resultp = chdir(args[1] ? args[1] : getenv("HOME") ? getenv("HOME") : "/");
        return 1;
    }
    if (strcmp(args[0], "export") == 0 && args[1]) {
        char *eq = strchr(args[1], '=');
        if (eq) {
            *eq = 0;
            setenv(args[1], eq + 1, 1);
        }
        *resultp = 0;
        return 1;
    }
    if (strcmp(args[0], "env") == 0) {
        char **p;
        for (p = environ; *p; p++)
            puts(*p);
        *resultp = 0;
        return 1;
    }
    return 0;
}

int main(void)
{
    char *cmdline, **arglist;
    int result;

    signal(SIGINT, SIG_IGN);
    signal(SIGQUIT, SIG_IGN);
    while ((cmdline = next_cmd(DFL_PROMPT, stdin)) != NULL) {
        if ((arglist = splitline(cmdline)) != NULL) {
            if (arglist[0] && !builtin(arglist, &result))
                result = execute(arglist);
            free(arglist);
        }
        free(cmdline);
    }
    return 0;
}
