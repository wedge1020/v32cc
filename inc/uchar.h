/* uchar.h -- types for UTF-16 and UTF-32 text (C11 / C23).  Types only: there are no mbrtoc16 / c16rtomb functions.
 * A char16_t or char32_t is one 32-bit word, like every other type; u"" and U"" literals are arrays of them. */
#ifndef _V32CC_UCHAR_H
#define _V32CC_UCHAR_H

typedef unsigned int char16_t;
typedef unsigned int char32_t;
typedef unsigned char char8_t;

#endif
