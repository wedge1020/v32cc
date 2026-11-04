/* stdarg.h -- variable arguments for v32cc (Vircon32: every argument is a whole number of words,
 * stored in order, so the argument list is just an array of words). */
#ifndef _V32CC_STDARG_H
#define _V32CC_STDARG_H

typedef __builtin_va_list va_list;      /* the compiler knows __builtin_va_list: int * */

/* va_start(ap) (C23) and va_start(ap, last): the compiler finds the last named parameter itself */
#define va_start(ap, ...) ((ap) = (int *)__builtin_va_start_args())
#define va_arg(ap, type) (*(type *)((ap += sizeof(type)) - sizeof(type)))
#define va_end(ap) ((void)((ap) = 0))
#define va_copy(dst, src) ((dst) = (src))

#define __builtin_va_start(ap, ...) va_start(ap)
#define __builtin_va_arg(ap, type) va_arg(ap, type)
#define __builtin_va_end(ap) va_end(ap)
#define __builtin_va_copy(dst, src) va_copy(dst, src)

#endif
