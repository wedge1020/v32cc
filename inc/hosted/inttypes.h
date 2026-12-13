#ifndef _V32CC_HOSTED_INTTYPES_H
#define _V32CC_HOSTED_INTTYPES_H
/* <inttypes.h> (C99).  Every integer is one word, so the length modifiers of the format macros are empty; the 64-bit types are 32 bits
 * (see <stdint.h>).  wcstoimax and wcstoumax are not provided (no wcstol family, see <wchar.h>). */
#include <stdint.h>
#include <stddef.h>

/* fprintf: PRId, PRIi, PRIo, PRIu, PRIx, PRIX for 8, 16, 32, 64, LEAST/FAST of those, MAX and PTR */
#define PRId8 "d"
#define PRId16 "d"
#define PRId32 "d"
#define PRId64 "d"
#define PRIdLEAST8 "d"
#define PRIdLEAST16 "d"
#define PRIdLEAST32 "d"
#define PRIdLEAST64 "d"
#define PRIdFAST8 "d"
#define PRIdFAST16 "d"
#define PRIdFAST32 "d"
#define PRIdFAST64 "d"
#define PRIdMAX "d"
#define PRIdPTR "d"
#define PRIi8 "i"
#define PRIi16 "i"
#define PRIi32 "i"
#define PRIi64 "i"
#define PRIiLEAST8 "i"
#define PRIiLEAST16 "i"
#define PRIiLEAST32 "i"
#define PRIiLEAST64 "i"
#define PRIiFAST8 "i"
#define PRIiFAST16 "i"
#define PRIiFAST32 "i"
#define PRIiFAST64 "i"
#define PRIiMAX "i"
#define PRIiPTR "i"
#define PRIo8 "o"
#define PRIo16 "o"
#define PRIo32 "o"
#define PRIo64 "o"
#define PRIoLEAST8 "o"
#define PRIoLEAST16 "o"
#define PRIoLEAST32 "o"
#define PRIoLEAST64 "o"
#define PRIoFAST8 "o"
#define PRIoFAST16 "o"
#define PRIoFAST32 "o"
#define PRIoFAST64 "o"
#define PRIoMAX "o"
#define PRIoPTR "o"
#define PRIu8 "u"
#define PRIu16 "u"
#define PRIu32 "u"
#define PRIu64 "u"
#define PRIuLEAST8 "u"
#define PRIuLEAST16 "u"
#define PRIuLEAST32 "u"
#define PRIuLEAST64 "u"
#define PRIuFAST8 "u"
#define PRIuFAST16 "u"
#define PRIuFAST32 "u"
#define PRIuFAST64 "u"
#define PRIuMAX "u"
#define PRIuPTR "u"
#define PRIx8 "x"
#define PRIx16 "x"
#define PRIx32 "x"
#define PRIx64 "x"
#define PRIxLEAST8 "x"
#define PRIxLEAST16 "x"
#define PRIxLEAST32 "x"
#define PRIxLEAST64 "x"
#define PRIxFAST8 "x"
#define PRIxFAST16 "x"
#define PRIxFAST32 "x"
#define PRIxFAST64 "x"
#define PRIxMAX "x"
#define PRIxPTR "x"
#define PRIX8 "X"
#define PRIX16 "X"
#define PRIX32 "X"
#define PRIX64 "X"
#define PRIXLEAST8 "X"
#define PRIXLEAST16 "X"
#define PRIXLEAST32 "X"
#define PRIXLEAST64 "X"
#define PRIXFAST8 "X"
#define PRIXFAST16 "X"
#define PRIXFAST32 "X"
#define PRIXFAST64 "X"
#define PRIXMAX "X"
#define PRIXPTR "X"

/* fscanf: SCNd, SCNi, SCNo, SCNu, SCNx (an int8_t or int16_t object is a whole word too: a value is stored in full, not wrapped) */
#define SCNd8 "d"
#define SCNd16 "d"
#define SCNd32 "d"
#define SCNd64 "d"
#define SCNdLEAST8 "d"
#define SCNdLEAST16 "d"
#define SCNdLEAST32 "d"
#define SCNdLEAST64 "d"
#define SCNdFAST8 "d"
#define SCNdFAST16 "d"
#define SCNdFAST32 "d"
#define SCNdFAST64 "d"
#define SCNdMAX "d"
#define SCNdPTR "d"
#define SCNi8 "i"
#define SCNi16 "i"
#define SCNi32 "i"
#define SCNi64 "i"
#define SCNiLEAST8 "i"
#define SCNiLEAST16 "i"
#define SCNiLEAST32 "i"
#define SCNiLEAST64 "i"
#define SCNiFAST8 "i"
#define SCNiFAST16 "i"
#define SCNiFAST32 "i"
#define SCNiFAST64 "i"
#define SCNiMAX "i"
#define SCNiPTR "i"
#define SCNo8 "o"
#define SCNo16 "o"
#define SCNo32 "o"
#define SCNo64 "o"
#define SCNoLEAST8 "o"
#define SCNoLEAST16 "o"
#define SCNoLEAST32 "o"
#define SCNoLEAST64 "o"
#define SCNoFAST8 "o"
#define SCNoFAST16 "o"
#define SCNoFAST32 "o"
#define SCNoFAST64 "o"
#define SCNoMAX "o"
#define SCNoPTR "o"
#define SCNu8 "u"
#define SCNu16 "u"
#define SCNu32 "u"
#define SCNu64 "u"
#define SCNuLEAST8 "u"
#define SCNuLEAST16 "u"
#define SCNuLEAST32 "u"
#define SCNuLEAST64 "u"
#define SCNuFAST8 "u"
#define SCNuFAST16 "u"
#define SCNuFAST32 "u"
#define SCNuFAST64 "u"
#define SCNuMAX "u"
#define SCNuPTR "u"
#define SCNx8 "x"
#define SCNx16 "x"
#define SCNx32 "x"
#define SCNx64 "x"
#define SCNxLEAST8 "x"
#define SCNxLEAST16 "x"
#define SCNxLEAST32 "x"
#define SCNxLEAST64 "x"
#define SCNxFAST8 "x"
#define SCNxFAST16 "x"
#define SCNxFAST32 "x"
#define SCNxFAST64 "x"
#define SCNxMAX "x"
#define SCNxPTR "x"

#ifdef __V32_INT64
/* --long-long=64: the 64-bit types and intmax_t are long long, printed and read with ll */
#undef PRId64
#define PRId64 "lld"
#undef PRIdLEAST64
#define PRIdLEAST64 "lld"
#undef PRIdFAST64
#define PRIdFAST64 "lld"
#undef PRIdMAX
#define PRIdMAX "lld"
#undef PRIi64
#define PRIi64 "lli"
#undef PRIiLEAST64
#define PRIiLEAST64 "lli"
#undef PRIiFAST64
#define PRIiFAST64 "lli"
#undef PRIiMAX
#define PRIiMAX "lli"
#undef PRIo64
#define PRIo64 "llo"
#undef PRIoLEAST64
#define PRIoLEAST64 "llo"
#undef PRIoFAST64
#define PRIoFAST64 "llo"
#undef PRIoMAX
#define PRIoMAX "llo"
#undef PRIx64
#define PRIx64 "llx"
#undef PRIxLEAST64
#define PRIxLEAST64 "llx"
#undef PRIxFAST64
#define PRIxFAST64 "llx"
#undef PRIxMAX
#define PRIxMAX "llx"
#undef PRIu64
#define PRIu64 "llu"
#undef PRIuLEAST64
#define PRIuLEAST64 "llu"
#undef PRIuFAST64
#define PRIuFAST64 "llu"
#undef PRIuMAX
#define PRIuMAX "llu"
#undef PRIX64
#define PRIX64 "llX"
#undef PRIXLEAST64
#define PRIXLEAST64 "llX"
#undef PRIXFAST64
#define PRIXFAST64 "llX"
#undef PRIXMAX
#define PRIXMAX "llX"
#undef SCNd64
#define SCNd64 "lld"
#undef SCNdLEAST64
#define SCNdLEAST64 "lld"
#undef SCNdFAST64
#define SCNdFAST64 "lld"
#undef SCNdMAX
#define SCNdMAX "lld"
#undef SCNi64
#define SCNi64 "lli"
#undef SCNiLEAST64
#define SCNiLEAST64 "lli"
#undef SCNiFAST64
#define SCNiFAST64 "lli"
#undef SCNiMAX
#define SCNiMAX "lli"
#undef SCNo64
#define SCNo64 "llo"
#undef SCNoLEAST64
#define SCNoLEAST64 "llo"
#undef SCNoFAST64
#define SCNoFAST64 "llo"
#undef SCNoMAX
#define SCNoMAX "llo"
#undef SCNx64
#define SCNx64 "llx"
#undef SCNxLEAST64
#define SCNxLEAST64 "llx"
#undef SCNxFAST64
#define SCNxFAST64 "llx"
#undef SCNxMAX
#define SCNxMAX "llx"
#undef SCNu64
#define SCNu64 "llu"
#undef SCNuLEAST64
#define SCNuLEAST64 "llu"
#undef SCNuFAST64
#define SCNuFAST64 "llu"
#undef SCNuMAX
#define SCNuMAX "llu"
#endif

typedef struct { intmax_t quot, rem; } imaxdiv_t;
intmax_t imaxabs(intmax_t v);
imaxdiv_t imaxdiv(intmax_t numer, intmax_t denom);
intmax_t strtoimax(const char *s, char **end, int base);
uintmax_t strtoumax(const char *s, char **end, int base);

#endif
