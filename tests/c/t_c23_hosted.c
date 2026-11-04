/* HOSTED: nullptr is the value of NULL, which is 0 with --hosted (t_c23_syntax.c has the stock -1) */
#include "check.h"
#include <stddef.h>

int main(void)
{
    int x = 0;
    int *p = nullptr;
    void *q = nullptr;
    CHECK(p == nullptr && q == NULL && p == NULL);
    CHECK((long)(void *)nullptr == 0);
    CHECK(!p && !q);
    p = &x;
    CHECK(p != nullptr && p);
    p = NULL;
    CHECK(p == nullptr);
    CHECK(_Generic(nullptr, void *: 1, default: 2) == 1);
    return 0;
}
