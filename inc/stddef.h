#ifndef _V32CC_STDDEF_H
#define _V32CC_STDDEF_H

typedef unsigned int size_t;        /* sizes are counted in 32-bit words */
typedef int ptrdiff_t;
typedef int wchar_t;

#define offsetof(type, member) __builtin_offsetof(type, member)

#endif
