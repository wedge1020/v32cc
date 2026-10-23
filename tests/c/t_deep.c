/* deep expressions: the right operand needs more registers than exist, so binary operations spill */
#include "check.h"

int v0 = 3;
int v1 = 5;
int v2 = -7;
int v3 = 11;
int v4 = 2;
int v5 = 9;
int v6 = -4;
int v7 = 6;
int v8 = 13;
int v9 = -8;
int v10 = 1;
int v11 = 4;
int v12 = 15;
int v13 = -2;
int v14 = 10;
int v15 = 7;
int sink(int a, int b, int c, int d, int e, int f, int g, int h, int i, int j, int k, int l) { return a + b * 2 + c * 3 + l * 5 + k; }

int main(void)
{
    CHECK((v0 + (v1 - (v2 * (v3 + (v4 - (v5 * (v6 + (v7 - (v8 * (v9 + (v10 - (v11 * (v12 + (v13 - v14)))))))))))))) == -15588);
    CHECK((v0 - (v1 - (v2 - (v3 - (v4 - (v5 - (v6 - (v7 - (v8 - (v9 - (v10 - (v11 - (v12 - (v13 - (v14 - (v15 - v0)))))))))))))))) == 4);
    CHECK((v0 + (v1 - (v2 + (v3 - (v4 + (v5 - (v6 + (v7 - (v8 + (v9 - (v10 + (v11 - (v12 + (v13 - (v14 + (v15 - (v0 + (v1 - v2)))))))))))))))))) == 24);
    CHECK((v0 * (v1 + (v2 * (v3 + (v4 * (v5 + (v6 * (v7 + (v8 * (v9 + (v10 * (v11 + (v12 * (v13 + (v14 * v15))))))))))))))) == 2219358);
    CHECK((v0 < (v1 + (v2 * (v3 - (v4 + (v5 * (v6 - (v7 + (v8 * (v9 - (v10 + (v11 * (v12 - v13))))))))))))) == 1);
    CHECK(sink(1, 2, 3, 4, 5, 6, 7, 8, 9, 10, (v0 + (v1 - (v2 + (v3 - (v4 + (v5 - (v6 + (v7 - (v8 + (v9 - (v10 + (v11 - (v12 + v13))))))))))))), (v0 + (v1 + (v2 + (v3 + (v4 + (v5 + (v6 + (v7 + (v8 + (v9 + (v10 + (v11 + v12))))))))))))) == 290);
    return 0;
}
