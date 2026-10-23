/* stdint.h -- on Vircon32 every integer type is one 32-bit word, so the
 * "narrow" types are NOT truncated: uint8_t holds any 32-bit value. */
#ifndef _V32CC_STDINT_H
#define _V32CC_STDINT_H

typedef int int8_t;
typedef int int16_t;
typedef int int32_t;
typedef int int64_t;                /* 32 bits only */
typedef unsigned int uint8_t;
typedef unsigned int uint16_t;
typedef unsigned int uint32_t;
typedef unsigned int uint64_t;      /* 32 bits only */
typedef int intptr_t;
typedef unsigned int uintptr_t;
typedef int intmax_t;
typedef unsigned int uintmax_t;

#define INT8_MIN (-2147483647 - 1)
#define INT16_MIN (-2147483647 - 1)
#define INT32_MIN (-2147483647 - 1)
#define INT64_MIN (-2147483647 - 1)
#define INT8_MAX 2147483647
#define INT16_MAX 2147483647
#define INT32_MAX 2147483647
#define INT64_MAX 2147483647
#define UINT8_MAX 4294967295u
#define UINT16_MAX 4294967295u
#define UINT32_MAX 4294967295u
#define UINT64_MAX 4294967295u
#define INTPTR_MIN (-2147483647 - 1)
#define INTPTR_MAX 2147483647
#define UINTPTR_MAX 4294967295u
#define SIZE_MAX 4294967295u

#endif
