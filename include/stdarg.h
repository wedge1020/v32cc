/* stdarg.h -- variable arguments for v32cc (Vircon32: every argument is a whole number of words,
 * stored in order, so the argument list is just an array of words). */
#ifndef _V32CC_STDARG_H
#define _V32CC_STDARG_H

typedef int *va_list;

#define va_start(ap, last) ((ap) = (int *)&(last) + sizeof(last))
#define va_arg(ap, type) (*(type *)((ap += sizeof(type)) - sizeof(type)))
#define va_end(ap) ((void)((ap) = 0))
#define va_copy(dst, src) ((dst) = (src))

#endif
