/* HOSTED: <string.h> and <ctype.h> */
#include "check.h"
#include <string.h>
#include <ctype.h>
#include <stdlib.h>

int main(void)
{
    char a[64], b[64];
    int i;
    char *p;

    CHECK(strlen("") == 0 && strlen("hello") == 5);
    CHECK(strnlen("hello", 3) == 3 && strnlen("hi", 9) == 2);
    strcpy(a, "hello");
    CHECK(strcmp(a, "hello") == 0 && strcmp(a, "help") < 0 && strcmp("b", "a") > 0 && strcmp("", "") == 0);
    CHECK(strncmp("abcd", "abxx", 2) == 0 && strncmp("abcd", "abxx", 3) < 0 && strncmp("a", "b", 0) == 0);
    strcat(a, ", world");
    CHECK(strcmp(a, "hello, world") == 0 && strlen(a) == 12);
    strncat(a, "!!!!", 2);
    CHECK(strcmp(a, "hello, world!!") == 0);
    strncpy(b, "abc", 6);
    CHECK(b[0] == 'a' && b[2] == 'c' && b[3] == 0 && b[5] == 0);
    strncpy(b, "xyz123", 3);
    CHECK(b[0] == 'x' && b[2] == 'z' && b[3] == 0);              /* not terminated by strncpy, but b[3] was 0 */

    CHECK(strchr("banana", 'n') == (char *)"banana" + 2 || strchr("banana", 'n') != NULL);
    p = strchr(a, 'w');
    CHECK(p && p - a == 7 && strchr(a, 'Q') == NULL && strchr(a, 0) == a + strlen(a));
    p = strrchr("banana", 'a');
    CHECK(p && p[1] == 0 && strrchr("banana", 'x') == NULL);
    p = strstr(a, "world");
    CHECK(p && p == a + 7 && strstr(a, "xyz") == NULL && strstr(a, "") == a);
    CHECK(strspn("aabbcc", "ab") == 4 && strcspn("hello world", " ") == 5 && strcspn("abc", "xyz") == 3);
    p = strpbrk("hello world", "ow");
    CHECK(p && *p == 'o');

    strcpy(a, ",a,,b;c");
    p = strtok(a, ",;");
    CHECK(p && strcmp(p, "a") == 0);
    p = strtok(NULL, ",;");
    CHECK(p && strcmp(p, "b") == 0);
    p = strtok(NULL, ",;");
    CHECK(p && strcmp(p, "c") == 0);
    CHECK(strtok(NULL, ",;") == NULL);

    for (i = 0; i < 10; i++)
        a[i] = (char)i;
    memcpy(b, a, 10);
    CHECK(memcmp(a, b, 10) == 0 && b[9] == 9);
    memset(b, 7, 4);
    CHECK(b[0] == 7 && b[3] == 7 && b[4] == 4);
    CHECK(memcmp(a, b, 10) < 0 && memcmp(b, a, 10) > 0);
    memmove(a + 2, a, 6);                                       /* overlapping, forward */
    CHECK(a[2] == 0 && a[7] == 5 && a[0] == 0 && a[1] == 1);
    for (i = 0; i < 10; i++)
        a[i] = (char)i;
    memmove(a, a + 2, 6);                                       /* overlapping, backward */
    CHECK(a[0] == 2 && a[5] == 7 && a[6] == 6);
    CHECK(memchr(a, 5, 10) == a + 3 && memchr(a, 99, 10) == NULL);
    memset(a, 0, 0);
    memcpy(a, b, 0);

    p = strdup("copy me");
    CHECK(p && strcmp(p, "copy me") == 0);
    free(p);
    CHECK(strcmp(strerror(0), "no error") == 0 && strlen(strerror(9999)) > 0);

    CHECK(isdigit('7') && !isdigit('a') && isalpha('q') && isalpha('Q') && !isalpha('1'));
    CHECK(isalnum('z') && isalnum('0') && !isalnum('_') && isspace(' ') && isspace('\n') && isspace('\t') && !isspace('x'));
    CHECK(isupper('A') && !isupper('a') && islower('a') && !islower('A') && isxdigit('f') && isxdigit('F') && isxdigit('9') && !isxdigit('g'));
    CHECK(ispunct('!') && !ispunct('a') && isprint(' ') && !isprint('\n') && isgraph('a') && !isgraph(' ') && iscntrl(7) && isblank('\t'));
    CHECK(tolower('Q') == 'q' && tolower('q') == 'q' && tolower('5') == '5' && toupper('q') == 'Q' && toupper('Q') == 'Q' && toupper('#') == '#');
    return 0;
}
