#ifndef _V32CC_FLOAT_H
#define _V32CC_FLOAT_H
/* <float.h> (C99/C11).  float, double and long double are all IEEE 754 binary32 on this machine, so the DBL_ and LDBL_ values are the
 * FLT_ ones (DBL_DIG is 6, not 15).  Arithmetic is done in the type's own precision (FLT_EVAL_METHOD 0), rounding is to nearest. */

#define FLT_ROUNDS 1
#define FLT_EVAL_METHOD 0
#define FLT_RADIX 2
#define DECIMAL_DIG 9

#define FLT_MANT_DIG 24
#define FLT_DIG 6
#define FLT_DECIMAL_DIG 9
#define FLT_MIN_EXP (-125)
#define FLT_MIN_10_EXP (-37)
#define FLT_MAX_EXP 128
#define FLT_MAX_10_EXP 38
#define FLT_MAX 3.40282347e+38F
#define FLT_EPSILON 1.19209290e-07F
#define FLT_MIN 1.17549435e-38F
#define FLT_TRUE_MIN 1.40129846e-45F
#define FLT_HAS_SUBNORM 1

#define DBL_MANT_DIG FLT_MANT_DIG
#define DBL_DIG FLT_DIG
#define DBL_DECIMAL_DIG FLT_DECIMAL_DIG
#define DBL_MIN_EXP FLT_MIN_EXP
#define DBL_MIN_10_EXP FLT_MIN_10_EXP
#define DBL_MAX_EXP FLT_MAX_EXP
#define DBL_MAX_10_EXP FLT_MAX_10_EXP
#define DBL_MAX FLT_MAX
#define DBL_EPSILON FLT_EPSILON
#define DBL_MIN FLT_MIN
#define DBL_TRUE_MIN FLT_TRUE_MIN
#define DBL_HAS_SUBNORM FLT_HAS_SUBNORM

#define LDBL_MANT_DIG FLT_MANT_DIG
#define LDBL_DIG FLT_DIG
#define LDBL_DECIMAL_DIG FLT_DECIMAL_DIG
#define LDBL_MIN_EXP FLT_MIN_EXP
#define LDBL_MIN_10_EXP FLT_MIN_10_EXP
#define LDBL_MAX_EXP FLT_MAX_EXP
#define LDBL_MAX_10_EXP FLT_MAX_10_EXP
#define LDBL_MAX FLT_MAX
#define LDBL_EPSILON FLT_EPSILON
#define LDBL_MIN FLT_MIN
#define LDBL_TRUE_MIN FLT_TRUE_MIN
#define LDBL_HAS_SUBNORM FLT_HAS_SUBNORM

#endif
