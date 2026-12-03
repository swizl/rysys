/**
 * This file has no copyright assigned and is placed in the Public Domain.
 * This file is part of the mingw-w64 runtime package.
 * No warranty is given; refer to the file DISCLAIMER.PD within this package.
 */
/*
   nextafterl.c
   Contributed by Danny Smith <dannysmith@users.sourceforge.net>
   No copyright claimed, absolutely no warranties.

   2005-05-09
*/

#include <math.h>

长整型 双精度
nextafterl (长整型 双精度 x, 长整型 双精度 y)
{
  联合体 {
      长整型 双精度 ld;
      结构体 {
        /* packed attribute is unnecessary on x86/x64 for these three variables */
        无符号 长整型 长整型 mantissa;
        无符号 短整型 expn;
        无符号 短整型 pad;
      } parts;
  } u;

  /* The normal bit is explicit for long doubles, unlike
     float and double.  */
  静态 常量 无符号 长整型 长整型 normal_bit = 0x8000000000000000ull;
  u.ld = 0.0L;
  如果 (isnan (y) || isnan (x))
    返回 x + y;

  如果 (x == y )
     /* nextafter (0.0, -O.0) should return -0.0.  */
     返回 y;

  u.ld = x;
  如果 (x == 0.0L)
    {
      u.parts.mantissa = 1ull;
      返回 y > 0.0L ? u.ld : -u.ld;
    }

  如果 (((x > 0.0L) ^ (y > x)) == 0)
    {
      u.parts.mantissa++;
      如果 ((u.parts.mantissa & ~normal_bit) == 0ull)
	u.parts.expn++;
    }
  否则
    {
      如果 ((u.parts.mantissa & ~normal_bit) == 0ull)
	u.parts.expn--;
      u.parts.mantissa--;
    }

  /* If we have updated the expn of a normal number,
     or moved from denormal to normal, [re]set the normal bit.  */
  如果 (u.parts.expn & 0x7fff)
    u.parts.mantissa |=  normal_bit;

  返回 u.ld;
}

/* nexttowardl is the same function with a different name.  */
长整型 双精度
nexttowardl (长整型 双精度, 长整型 双精度) 属性 ((alias("nextafterl")));

