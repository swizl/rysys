#ifndef _LOCAL_MATH_H_
#define _LOCAL_MATH_H_

/* This header is required to define the types used by some of the
   mingw-w64 based files in the math subdir. */

类型定义 联合体 __mingw_dbl_type_t {
  双精度 x;
  无符号 长整型 长整型 val;
  结构体 {
    无符号 整数 low, high;
  } lh;
} __mingw_dbl_type_t;

类型定义 联合体 __mingw_flt_type_t {
  浮点 x;
  无符号 整数 val;
} __mingw_flt_type_t;

类型定义 联合体 __mingw_ldbl_type_t
{
  长整型 双精度 x;
  结构体 {
    无符号 整数 low, high;
    整数 sign_exponent : 16;
    整数 res1 : 16;
    整数 res0 : 32;
  } lh;
} __mingw_ldbl_type_t;

类型定义 联合体 __mingw_fp_types_t
{
  长整型 双精度 *ld;
  双精度 *d;
  浮点 *f;
  __mingw_ldbl_type_t *ldt;
  __mingw_dbl_type_t *dt;
  __mingw_flt_type_t *ft;
} __mingw_fp_types_t;

#include_next <math.h>

#endif /* _LOCAL_MATH_H_ */
