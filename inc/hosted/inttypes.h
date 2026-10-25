#ifndef _V32CC_HOSTED_INTTYPES_H
#define _V32CC_HOSTED_INTTYPES_H
#include <stdint.h>
/* every integer is one word, so the length modifiers are empty */
#define PRId8 "d"
#define PRId16 "d"
#define PRId32 "d"
#define PRId64 "d"
#define PRIi32 "i"
#define PRIu8 "u"
#define PRIu16 "u"
#define PRIu32 "u"
#define PRIu64 "u"
#define PRIx32 "x"
#define PRIx64 "x"
#define PRIX32 "X"
#define PRIo32 "o"
#define SCNd32 "d"
#define SCNu32 "u"
#define SCNx32 "x"
typedef struct { int quot, rem; } imaxdiv_t;
#endif
