/* VC-2: explicit unsigned char / signed char / short / unsigned short wrap and sign-extend as in C
 * (plain char stays a whole word).  VC-3: a function definition without a return type is int.
 * VC-4: the __ATOMIC_* order constants. */
#include "check.h"

typedef unsigned char uchar;
typedef unsigned short ushort;

twice(int x) { return x * 2; }                  /* implicit int (VC-3) */
static plus1(int x) { return x + 1; }

int main(void)
{
    unsigned char c = 255;
    unsigned char d = (unsigned char)300;
    signed char f = (signed char)200;
    short t = (short)40000;
    unsigned short s = 65535;
    uchar u = 250;
    ushort w = 65530;
    short neg = -5;
    int i;
    int v = 0;

    c++;
    s += 2;
    CHECK(c == 0);
    CHECK(d == 44);
    CHECK(f == -56);
    CHECK(t == -25536);
    CHECK(s == 1);
    for (i = 0; i < 10; i++) { u++; w++; }
    CHECK(u == 4);
    CHECK(w == 4);
    CHECK(neg == -5);
    CHECK(neg + 70000 == 69995);
    c = 200; c += 100;
    CHECK(c == 44);
    f = 127; f++;
    CHECK(f == -128);
    t = 32767; t++;
    CHECK(t == -32768);
    CHECK((unsigned char)-1 == 255);
    CHECK((signed char)-1 == -1);
    CHECK((unsigned short)-1 == 65535);
    CHECK(((unsigned char)0x1FF) >> 4 == 15);

    CHECK(twice(21) == 42);
    CHECK(plus1(1) == 2);

    __atomic_store_n(&v, 5, __ATOMIC_RELEASE);
    CHECK(__atomic_load_n(&v, __ATOMIC_ACQUIRE) == 5);
    CHECK(__atomic_fetch_add(&v, 2, __ATOMIC_SEQ_CST) == 5);
    CHECK(__ATOMIC_RELAXED == 0 && __ATOMIC_SEQ_CST == 5);
    CHECK(v == 7);
    return 0;
}
