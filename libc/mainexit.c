/* mainexit.c -- with --hosted, returning from main is exit(main's value): the start-up code calls this instead of halting.
 * It is its own archive member, linked only when the program does not define v32_main_exit itself. */
#include <stdlib.h>

void v32_main_exit(int status)
{
    exit(status);
}
