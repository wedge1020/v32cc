/* HOSTED -- the scanf family */
#include <stdio.h>
#include <string.h>
#include "check.h"

int main(void)
{
    int a, b, n;
    unsigned u;
    char s[20], t[20], c;
    float f;
    FILE *fp;

    CHECK(sscanf("12 -34", "%d %d", &a, &b) == 2 && a == 12 && b == -34);
    CHECK(sscanf("  7abc", "%d%s", &a, s) == 2 && a == 7 && strcmp(s, "abc") == 0);
    CHECK(sscanf("ff 0x1F 017 99", "%x %i %i %i", &a, &b, &n, &u) == 4 && a == 255 && b == 31 && n == 15 && u == 99);
    CHECK(sscanf("755", "%o", &a) == 1 && a == 493);
    CHECK(sscanf("hello world", "%3s %s", s, t) == 2 && strcmp(s, "hel") == 0 && strcmp(t, "lo") == 0);
    CHECK(sscanf("abc", "%c%c", &c, &s[0]) == 2 && c == 'a' && s[0] == 'b');
    CHECK(sscanf("12345", "%2d%3d", &a, &b) == 2 && a == 12 && b == 345);
    CHECK(sscanf("x=3,y=4", "x=%d,y=%d", &a, &b) == 2 && a == 3 && b == 4);
    CHECK(sscanf("x=3,z=4", "x=%d,y=%d", &a, &b) == 1);
    CHECK(sscanf("abc", "%d", &a) == 0);
    CHECK(sscanf("", "%d", &a) == EOF);
    CHECK(sscanf("10 20", "%*d %d", &a) == 1 && a == 20);
    CHECK(sscanf("100%", "%d%%", &a) == 1 && a == 100);
    CHECK(sscanf("12 ab", "%d %n%s", &a, &n, s) == 2 && n == 3 && strcmp(s, "ab") == 0);
    CHECK(sscanf("key: value", "%[a-z]: %[^\n]", s, t) == 2 && strcmp(s, "key") == 0 && strcmp(t, "value") == 0);
    CHECK(sscanf("3.5 -0.25 1e2", "%f %f %f", &f, &f, &f) == 3 && f == 100.0f);
    CHECK(sscanf("2.5", "%f", &f) == 1 && f == 2.5f);

    fp = fopen("in.txt", "w");
    fputs("5 6\nname\n", fp);
    fclose(fp);
    fp = fopen("in.txt", "r");
    CHECK(fscanf(fp, "%d %d", &a, &b) == 2 && a == 5 && b == 6);
    CHECK(fscanf(fp, "%s", s) == 1 && strcmp(s, "name") == 0);
    CHECK(fscanf(fp, "%d", &a) == EOF);
    fclose(fp);
    return 0;
}
