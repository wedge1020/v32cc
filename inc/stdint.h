/* stdint.h -- on Vircon32 every object is one 32-bit word, also an int8_t or a uint16_t (sizeof is 1, an array of
 * them is not packed).  The fixed-width types up to 16 bits do keep their range: a value stored in one wraps to 8 or
 * 16 bits (__int8 / __int16 are v32cc's names for these types), and in arithmetic they promote to int.  A plain
 * char, short or int is a whole word, as in the stock compiler. */
#ifndef _V32CC_STDINT_H
#define _V32CC_STDINT_H

typedef signed __int8 int8_t;
typedef signed __int16 int16_t;
typedef int int32_t;
typedef unsigned __int8 uint8_t;
typedef unsigned __int16 uint16_t;
typedef unsigned int uint32_t;
#if defined(__V32CC_LONG_LONG__) && __V32CC_LONG_LONG__ == 64
#define __V32_INT64 1                   /* --long-long=64: the 64-bit types are long long (two words) */
typedef long long int64_t;
typedef unsigned long long uint64_t;
typedef long long intmax_t;
typedef unsigned long long uintmax_t;
#else
typedef int int64_t;                /* 32 bits only (--long-long=64 makes them 64) */
typedef unsigned int uint64_t;      /* 32 bits only */
typedef int intmax_t;
typedef unsigned int uintmax_t;
#endif
typedef int intptr_t;
typedef unsigned int uintptr_t;
/* at least / fastest N bits: the exact types above (C99 7.18.1.2-3; bison's tables use int_least8_t) */
typedef int8_t int_least8_t;
typedef int16_t int_least16_t;
typedef int32_t int_least32_t;
typedef int64_t int_least64_t;
typedef uint8_t uint_least8_t;
typedef uint16_t uint_least16_t;
typedef uint32_t uint_least32_t;
typedef uint64_t uint_least64_t;
typedef int int_fast8_t;
typedef int int_fast16_t;
typedef int int_fast32_t;
typedef int64_t int_fast64_t;
typedef unsigned int uint_fast8_t;
typedef unsigned int uint_fast16_t;
typedef unsigned int uint_fast32_t;
typedef uint64_t uint_fast64_t;

#define INT8_MIN (-128)
#define INT16_MIN (-32768)
#define INT32_MIN (-2147483647 - 1)
#ifdef __V32_INT64
#define INT64_MIN (-9223372036854775807LL - 1)
#define INT64_MAX 9223372036854775807LL
#define UINT64_MAX 18446744073709551615ULL
#else
#define INT64_MIN (-2147483647 - 1)
#define INT64_MAX 2147483647
#define UINT64_MAX 4294967295u
#endif
#define INT8_MAX 127
#define INT16_MAX 32767
#define INT32_MAX 2147483647
#define UINT8_MAX 255
#define UINT16_MAX 65535
#define UINT32_MAX 4294967295u
#define INTPTR_MIN (-2147483647 - 1)
#define INTPTR_MAX 2147483647
#define UINTPTR_MAX 4294967295u
#define SIZE_MAX 4294967295u
#define INT_LEAST8_MIN INT8_MIN
#define INT_LEAST16_MIN INT16_MIN
#define INT_LEAST32_MIN INT32_MIN
#define INT_LEAST64_MIN INT64_MIN
#define INT_LEAST8_MAX INT8_MAX
#define INT_LEAST16_MAX INT16_MAX
#define INT_LEAST32_MAX INT32_MAX
#define INT_LEAST64_MAX INT64_MAX
#define UINT_LEAST8_MAX UINT8_MAX
#define UINT_LEAST16_MAX UINT16_MAX
#define UINT_LEAST32_MAX UINT32_MAX
#define UINT_LEAST64_MAX UINT64_MAX
#define INT_FAST8_MIN INT32_MIN
#define INT_FAST16_MIN INT32_MIN
#define INT_FAST32_MIN INT32_MIN
#define INT_FAST64_MIN INT64_MIN
#define INT_FAST8_MAX INT32_MAX
#define INT_FAST16_MAX INT32_MAX
#define INT_FAST32_MAX INT32_MAX
#define INT_FAST64_MAX INT64_MAX
#define UINT_FAST8_MAX UINT32_MAX
#define UINT_FAST16_MAX UINT32_MAX
#define UINT_FAST32_MAX UINT32_MAX
#define UINT_FAST64_MAX UINT64_MAX
#define INTMAX_MIN INT64_MIN
#define INTMAX_MAX INT64_MAX
#define UINTMAX_MAX UINT64_MAX
#define INT8_C(c) (c)
#define INT16_C(c) (c)
#define INT32_C(c) (c)
#ifdef __V32_INT64
#define INT64_C(c) (c ## LL)
#define UINT64_C(c) (c ## ULL)
#define INTMAX_C(c) (c ## LL)
#define UINTMAX_C(c) (c ## ULL)
#else
#define INT64_C(c) (c)
#define UINT64_C(c) (c ## u)
#define INTMAX_C(c) (c)
#define UINTMAX_C(c) (c ## u)
#endif
#define UINT8_C(c) (c ## u)
#define UINT16_C(c) (c ## u)
#define UINT32_C(c) (c ## u)

#endif
