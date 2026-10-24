/* int8_t, uint8_t, int16_t, uint16_t keep their range; plain char/short/int stay whole words */
#include "check.h"
#include <stdint.h>

uint8_t g8 = 300;                     /* constant initializers wrap: 44 */
int8_t gs8 = 200;                     /* -56 */
uint16_t g16 = 70000;                 /* 4464 */
int16_t gs16 = 40000;                 /* -25536 */

struct S { uint8_t a; int8_t b; uint16_t c; int16_t d; int whole; };

uint8_t ret8(int v) { return v; }
int16_t ret16(int v) { return v; }
int take(uint8_t a, int8_t b) { return a * 1000 + b; }

int main(void)
{
    uint8_t u8 = 250;
    int8_t s8 = 120;
    uint16_t u16 = 65530;
    int16_t s16 = 32760;
    int whole;
    struct S s;
    uint8_t arr[3];
    uint8_t *p;
    char c = 1000;                    /* char is a whole word */
    int i;

    CHECK(g8 == 44 && gs8 == -56 && g16 == 4464 && gs16 == -25536);
    CHECK(sizeof(uint8_t) == 1 && sizeof(int16_t) == 1 && sizeof(struct S) == 5);
    CHECK(c == 1000);

    u8 = u8 + 10;                     /* 260 -> 4 */
    CHECK(u8 == 4);
    u8 += 255;                        /* 259 -> 3 */
    CHECK(u8 == 3);
    u8 -= 5;                          /* -2 -> 254 */
    CHECK(u8 == 254);
    u8 = 0;
    u8--;
    CHECK(u8 == 255);
    u8++;
    CHECK(u8 == 0);
    CHECK(++u8 == 1 && u8++ == 1 && u8 == 2);
    u8 = 200;
    u8 *= 2;                          /* 400 -> 144 */
    CHECK(u8 == 144);
    u8 <<= 1;                         /* 288 -> 32 */
    CHECK(u8 == 32);

    s8 = s8 + 10;                     /* 130 -> -126 */
    CHECK(s8 == -126);
    s8 = -128;
    s8--;                             /* wraps to 127 */
    CHECK(s8 == 127);
    s8++;
    CHECK(s8 == -128);
    s8 = (int8_t)0xFF;
    CHECK(s8 == -1);
    s8 = (int8_t)0x80;
    CHECK(s8 == -128 && s8 < 0);

    u16 += 10;                        /* 65540 -> 4 */
    CHECK(u16 == 4);
    s16 += 20;                        /* 32780 -> -32756 */
    CHECK(s16 == -32756);
    CHECK((uint16_t)-1 == 65535 && (int16_t)65535 == -1 && (uint8_t)-1 == 255 && (int8_t)255 == -1);

    /* arithmetic promotes to int: no wrapping inside an expression */
    u8 = 200;
    whole = u8 + u8;
    CHECK(whole == 400);
    CHECK(u8 * u8 == 40000);
    CHECK((uint8_t)(u8 + u8) == 144);
    u8 = 1;
    CHECK(u8 - 2 == -1);              /* int arithmetic, not unsigned */
    CHECK(u8 - 2 < 0);
    CHECK(-u8 == -1 && ~u8 == -2);
    s8 = -1;
    CHECK(s8 + 1 == 0 && s8 * 100 == -100);
    u8 = 255;
    CHECK(u8 > 254 && u8 == 255 && u8 / 2 == 127 && u8 % 16 == 15 && (u8 >> 4) == 15);
    CHECK(u8 == (uint8_t)255 && (uint8_t)(u8 + 1) == 0);

    /* conversions between the narrow types and the others */
    whole = -1;
    u8 = whole;
    CHECK(u8 == 255);
    u16 = whole;
    CHECK(u16 == 65535);
    u16 = u8;                         /* widening: nothing changes */
    CHECK(u16 == 255);
    s16 = s8;
    CHECK(s16 == -1);
    u8 = s16;                         /* narrowing a negative */
    CHECK(u8 == 255);
    s8 = 3.9f;                        /* from a float */
    CHECK(s8 == 3);
    u8 = 300.7f;
    CHECK(u8 == 44);
    s8 = u8;                          /* 44 fits */
    CHECK(s8 == 44);
    u8 = 200;
    s8 = u8;                          /* 200 does not */
    CHECK(s8 == -56);

    /* members, arrays, pointers, calls, returns */
    s.a = 257; s.b = 129; s.c = 65537; s.d = 32769; s.whole = 65537;
    CHECK(s.a == 1 && s.b == -127 && s.c == 1 && s.d == -32767 && s.whole == 65537);
    s.a += 255;
    CHECK(s.a == 0);
    for (i = 0; i < 3; i++)
        arr[i] = 255 + i;
    CHECK(arr[0] == 255 && arr[1] == 0 && arr[2] == 1);
    p = arr;
    *p = 511;
    p[1] += 600;
    CHECK(arr[0] == 255 && arr[1] == 88);
    CHECK(ret8(300) == 44 && ret8(-1) == 255 && ret16(70000) == 4464 && ret16(-1) == -1);
    CHECK(take(511, 255) == 255 * 1000 - 1);
    CHECK(take(-1, 128) == 255 * 1000 - 128);

    /* loops over the full range terminate by wrapping */
    {
        uint8_t k;
        int count = 0;
        for (k = 250; k != 4; k++)
            count++;
        CHECK(count == 10);
    }
    return 0;
}
