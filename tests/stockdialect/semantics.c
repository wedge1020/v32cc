// Semantics probe for the `compile` drop-in mode: every result below is stored in r[] and the stock compiler's
// program and v32cc's must leave the same words (tests/realcheck.py runs this directory too).
#include "math.h"
int[64] r;
int n;
float fr;
struct S { int a, b; };
int sideeffect(int x) { n = n + 1; return x; }
void main(void)
{
    int a = -7, b = 2, c = 0x7FFFFFFF, z = 33, one = 1;
    float f = -2.75, g = 0.00000001, h = 123456.789;
    int* p = &r[0];
    int i = 0;
    r[i] = a / b;            i++;    // signed division rounds toward zero
    r[i] = a % b;            i++;
    r[i] = -a / b;           i++;
    r[i] = a / -b;           i++;
    r[i] = c + one;          i++;    // overflow wraps
    r[i] = one << 31;        i++;
    r[i] = one << z;         i++;    // count >= 32
    r[i] = a >> one;         i++;
    r[i] = (a >> 1) >> 1;    i++;
    r[i] = ~a;               i++;
    r[i] = !a;               i++;
    r[i] = !0;               i++;
    r[i] = a < b;            i++;
    r[i] = (a < b) + (b < a) * 2;    i++;
    r[i] = f;                i++;    // float -> int
    r[i] = -f;               i++;
    r[i] = (int)(f * 2);     i++;
    r[i] = h;                i++;
    r[i] = g * 100000000.0;         i++;
    r[i] = 7 / 2.0;          i++;
    r[i] = 'A' + '\n' + '\t' + '\\' + '\0' + '\x41';    i++;
    r[i] = sizeof(int) + sizeof(float) * 10 + sizeof(S) * 100;    i++;
    r[i] = (a && 0) || (b && sideeffect(3));    i++;
    r[i] = n;                i++;
    r[i] = (0 && sideeffect(1));    i++;
    r[i] = n;                i++;
    r[i] = b == 2;           i++;
    r[i] = a++ + ++a;        i++;
    r[i] = a;                i++;
    float q = 1.5; q++; ++q; q--;
    fr = q;
    r[i] = q * 100;          i++;
    r[i] = (int)sqrt(2.0) * 1000;      i++;
    r[i] = (int)(sqrt(2.0) * 1000);    i++;
    r[i] = (int)(sin(pi / 6) * 1000000);    i++;
    r[i] = (int)(atan2(1, 1) * 1000000);    i++;
    r[i] = abs(a) + fabs(f) * 4;   i++;
    r[i] = p == &r[0];       i++;
    r[i] = (p + 3) - p;      i++;
    r[i] = *(p + 1) == r[1]; i++;
    int x = 5;
    x += 3; x -= 1; x *= 3; x /= 2; x %= 7; x <<= 3; x >>= 1; x &= 0xF; x |= 0x30; x ^= 0x5;
    r[i] = x;                i++;
    r[i] = 0x10 | 010;       i++;    // octal
    r[i] = -2147483647 - 1;  i++;
    r[i] = (float)7 / 2 * 10;    i++;
    r[i] = 3 > 2 > 1;        i++;
    r[i] = i;
}
void error_handler(void){}
