/* without a v32_main_args hook, argc is 0 and argv is NULL */
#include "check.h"

int main(int argc, char **argv)
{
    CHECK(argc == 0);
    CHECK(argv == 0);
    return 0;
}
