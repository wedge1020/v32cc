/* adjacent string literals are one literal, in expressions and in initializers */
#include "check.h"

const char g1[] = "ab" "cd";
char g2[] = "x""y""z";
char g3[8] = "p" "q";
char g4[] = "a\x01""F" "\x02" ":";
const char *gp = "left" "right";
struct S { char name[6]; int n; } gs = { "ab" "c", 5 };
char *names[] = { "one" "1", "two" "2" };

int main(void)
{
    char l1[] = "ab" "cd" "e";
    char l2[10] = "12" "34";
    int i;

    CHECK(sizeof(g1) == 5 && g1[0] == 'a' && g1[3] == 'd' && g1[4] == 0);
    CHECK(sizeof(g2) == 4 && g2[2] == 'z' && g2[3] == 0);
    CHECK(g3[0] == 'p' && g3[1] == 'q' && g3[2] == 0 && g3[7] == 0);
    CHECK(sizeof(g4) == 6 && g4[1] == 1 && g4[2] == 'F' && g4[3] == 2 && g4[4] == ':');      /* \x01 then F, not \x01F */
    CHECK(gp[0] == 'l' && gp[4] == 'r' && gp[8] == 't' && gp[9] == 0);
    CHECK(gs.name[2] == 'c' && gs.name[3] == 0 && gs.n == 5);
    CHECK(names[0][3] == '1' && names[1][3] == '2' && names[1][4] == 0);
    CHECK(sizeof(l1) == 6 && l1[4] == 'e');
    CHECK(l2[3] == '4' && l2[4] == 0 && l2[9] == 0);
    for (i = 0; "a" "b"[i]; i++)
        ;
    CHECK(i == 2);
    CHECK(sizeof("ab" "cd") == 5);
    return 0;
}
