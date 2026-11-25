// Semantics probe 2 for the `compile` drop-in mode (see semantics.c): pointers, NULL, truth, strings, structs.
#include "string.h"
#include "misc.h"
int[48] r;
struct P { int x, y; };
union U { int i; float f; };
P gp = { 3, 4 };
int counter;
int f1(int a) { return a + 1; }
int f2(int a) { return a * 2; }
void bump(int* p) { *p = *p + 1; }
void main(void)
{
    int i = 0;
    int* p = NULL;
    int* q = &r[0];
    int* zero = (int*)0;
    r[i] = (p == NULL);      i++;
    r[i] = (int)NULL;        i++;
    if (p) r[i] = 1; else r[i] = 2;     i++;
    if (zero) r[i] = 1; else r[i] = 2;  i++;
    if (q) r[i] = 1; else r[i] = 2;     i++;
    r[i] = !p;               i++;
    r[i] = !zero;            i++;
    r[i] = !q;               i++;
    r[i] = p && 1;           i++;
    r[i] = zero || 0;        i++;
    while (p) { r[i] = 99; p = (int*)0; }  i++;
    int[10] text;
    strcpy(text, "abc");
    r[i] = strlen(text);     i++;
    r[i] = text[3];          i++;
    r[i] = "xyz"[1];         i++;
    r[i] = sizeof("hello");  i++;
    P a = gp;
    a.x = 10;
    r[i] = gp.x + a.x * 100; i++;
    P* pp = &a;
    pp->y += 5;
    r[i] = a.y;              i++;
    U u;
    u.f = 1.0;
    r[i] = u.i;              i++;
    int(int)* fp = &f1;
    r[i] = fp(5);            i++;
    fp = &f2;
    r[i] = fp(5);            i++;
    bump(&counter); bump(&counter);
    r[i] = counter;          i++;
    int k = 0;
    switch (k + 2) { case 1: r[i] = 1; break; case 2: r[i] = 2; case 3: r[i] = r[i] + 30; break; default: r[i] = 9; }
    i++;
    int s = 0, j;
    for (j = 0; j < 10; j++) { if (j == 3) continue; if (j == 8) break; s += j; }
    r[i] = s;                i++;
    j = 0;
    do { j++; } while (j < 5);
    r[i] = j;                i++;
    goto skip;
    r[i] = 77;
skip:
    i++;
    int big = 100000;
    r[i] = big * big;        i++;
    r[i] = -big / 7;         i++;
    r[i] = -big % 7;         i++;
    bool t = 5;
    r[i] = t;                i++;
    r[i] = (bool)0.5;        i++;
    r[i] = rand() == rand(); i++;
    r[i] = i;
}
void error_handler(void){}
