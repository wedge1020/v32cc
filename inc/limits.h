#ifndef _V32CC_LIMITS_H
#define _V32CC_LIMITS_H

/* Every type takes one 32-bit word, so CHAR_BIT is 32 and sizeof(T) * CHAR_BIT is a type's storage width.
   Plain char is a whole word that never wraps: CHAR_MIN/CHAR_MAX are the int range. signed char, unsigned char,
   short and unsigned short wrap at 8 and 16 bits, and their limits say so (matching stdint.h's INT8_MAX etc.),
   so masks, tables and loops written with them behave as expected. UCHAR_MAX != 2^CHAR_BIT - 1 as a result:
   a documented departure from ISO C on this word-addressed target (docs/CONFORMANCE.md). */
#define CHAR_BIT 32
#define SCHAR_MIN (-128)
#define SCHAR_MAX 127
#define UCHAR_MAX 255
#define CHAR_MIN (-2147483647 - 1)
#define CHAR_MAX 2147483647
#define SHRT_MIN (-32768)
#define SHRT_MAX 32767
#define USHRT_MAX 65535
#define INT_MIN (-2147483647 - 1)
#define INT_MAX 2147483647
#define UINT_MAX 4294967295u
#define LONG_MIN (-2147483647 - 1)
#define LONG_MAX 2147483647
#define ULONG_MAX 4294967295u
#if defined(__V32CC_LONG_LONG__) && __V32CC_LONG_LONG__ == 64     /* --long-long=64: two words */
#define LLONG_MIN (-9223372036854775807LL - 1)
#define LLONG_MAX 9223372036854775807LL
#define ULLONG_MAX 18446744073709551615ULL
#else
#define LLONG_MIN (-2147483647 - 1)
#define LLONG_MAX 2147483647
#define ULLONG_MAX 4294967295u
#endif
#define MB_LEN_MAX 1

/* POSIX */
#define SSIZE_MAX INT_MAX
#define PATH_MAX 256
#define NAME_MAX 30             /* v32nix: DIRSIZ */
#define PIPE_BUF 256
#define OPEN_MAX 16
#define ARG_MAX 2048
#define LINE_MAX 1024
#define CHILD_MAX 16
#define NGROUPS_MAX 8
#define _POSIX_PATH_MAX 256

#endif
