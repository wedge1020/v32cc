/* stdint.h -- on Vircon32 every object is one 32-bit word, also an int8_t or a uint16_t (sizeof is 1, an array of
 * them is not packed).  The fixed-width types up to 16 bits do keep their range: a value stored in one wraps to 8 or
 * 16 bits (__int8 / __int16 are v32cc's names for these types), and in arithmetic they promote to int.  A plain
 * char, short or int is a whole word, as in the stock compiler. */
#ifndef _V32CC_STDINT_H
#define _V32CC_STDINT_H

typedef signed __int8 int8_t;
typedef signed __int16 int16_t;
typedef int int32_t;
typedef int int64_t;                /* 32 bits only */
typedef unsigned __int8 uint8_t;
typedef unsigned __int16 uint16_t;
typedef unsigned int uint32_t;
typedef unsigned int uint64_t;      /* 32 bits only */
typedef int intptr_t;
typedef unsigned int uintptr_t;
typedef int intmax_t;
typedef unsigned int uintmax_t;

#define INT8_MIN (-128)
#define INT16_MIN (-32768)
#define INT32_MIN (-2147483647 - 1)
#define INT64_MIN (-2147483647 - 1)
#define INT8_MAX 127
#define INT16_MAX 32767
#define INT32_MAX 2147483647
#define INT64_MAX 2147483647
#define UINT8_MAX 255
#define UINT16_MAX 65535
#define UINT32_MAX 4294967295u
#define UINT64_MAX 4294967295u
#define INTPTR_MIN (-2147483647 - 1)
#define INTPTR_MAX 2147483647
#define UINTPTR_MAX 4294967295u
#define SIZE_MAX 4294967295u

#endif
