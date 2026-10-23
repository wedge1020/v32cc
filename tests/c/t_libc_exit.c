/* HOSTED: returning from main is exit(): the atexit handlers run before the machine halts */
#include "check.h"
#include <stdlib.h>

static int ran;

static void at_exit(void)
{
    ran++;
    CHECK(ran == 1);
}

int main(void)
{
    atexit(at_exit);
    CHECK(ran == 0);
    return 5;
}
