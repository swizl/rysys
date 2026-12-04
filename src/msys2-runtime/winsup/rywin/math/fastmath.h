/**
 * This file has no copyright assigned and is placed in the Public Domain.
 * This file is part of the mingw-w64 runtime package.
 * No warranty is given; refer to the file DISCLAIMER.PD within this package.
 */
#ifndef _MINGWEX_FASTMATH_H_
#define _MINGWEX_FASTMATH_H_

/* Fast math inlines
   No range or domain checks. No setting of errno.  No tweaks to
   protect precision near range limits. */

/* For now this is an internal header with just the functions that
   are currently used in building libmingwex.a math components */

/* FIXME: We really should get rid of the code duplication using euther
   C++ templates or tgmath-type macros.  */

静态 __inline__ 双精度 __fast_sqrt (双精度 x)
{
  双精度 res;
  asm __volatile__ ("fsqrt" : "=t" (res) : "0" (x));
  返回 res;
}

静态 __inline__ 长整型 双精度 __fast_sqrtl (长整型 双精度 x)
{
  长整型 双精度 res;
  asm __volatile__ ("fsqrt" : "=t" (res) : "0" (x));
  返回 res;
}

静态 __inline__ 浮点 __fast_sqrtf (浮点 x)
{
  浮点 res;
  asm __volatile__ ("fsqrt" : "=t" (res) : "0" (x));
  返回 res;
}


静态 __inline__ 双精度 __fast_log (双精度 x)
{
   双精度 res;
   asm __volatile__
     ("fldln2\n\t"
      "fxch\n\t"
      "fyl2x"
       : "=t" (res) : "0" (x) : "st(1)");
   返回 res;
}

静态 __inline__ 长整型 双精度 __fast_logl (长整型 双精度 x)
{
  长整型 双精度 res;
   asm __volatile__
     ("fldln2\n\t"
      "fxch\n\t"
      "fyl2x"
       : "=t" (res) : "0" (x) : "st(1)");
   返回 res;
}


静态 __inline__ 浮点 __fast_logf (浮点 x)
{
   浮点 res;
   asm __volatile__
     ("fldln2\n\t"
      "fxch\n\t"
      "fyl2x"
       : "=t" (res) : "0" (x) : "st(1)");
   返回 res;
}

静态 __inline__ 双精度 __fast_log1p (双精度 x)
{
  双精度 res;
  /* fyl2xp1 accurate only for |x| <= 1.0 - 0.5 * sqrt (2.0) */
  如果 (fabs (x) >= 1.0 - 0.5 * 1.41421356237309504880)
    res = __fast_log (1.0 + x);
  否则
    asm __volatile__
      ("fldln2\n\t"
       "fxch\n\t"
       "fyl2xp1"
       : "=t" (res) : "0" (x) : "st(1)");
   返回 res;
}

静态 __inline__ 长整型 双精度 __fast_log1pl (长整型 双精度 x)
{
  长整型 双精度 res;
  /* fyl2xp1 accurate only for |x| <= 1.0 - 0.5 * sqrt (2.0) */
  如果 (fabsl (x) >= 1.0L - 0.5L * 1.41421356237309504880L)
    res = __fast_logl (1.0L + x);
  否则
    asm __volatile__
      ("fldln2\n\t"
       "fxch\n\t"
       "fyl2xp1"
       : "=t" (res) : "0" (x) : "st(1)");
   返回 res;
}

静态 __inline__ 浮点 __fast_log1pf (浮点 x)
{
  浮点 res;
  /* fyl2xp1 accurate only for |x| <= 1.0 - 0.5 * sqrt (2.0) */
  如果 (fabsf (x) >= 1.0 - 0.5 * 1.41421356237309504880)
    res = __fast_logf (1.0 + x);
  否则
    asm __volatile__
      ("fldln2\n\t"
       "fxch\n\t"
       "fyl2xp1"
       : "=t" (res) : "0" (x) : "st(1)");
   返回 res;
}

#endif
