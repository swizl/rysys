/**
 * This file has no copyright assigned and is placed in the Public Domain.
 * This file is part of the mingw-w64 runtime package.
 * No warranty is given; refer to the file DISCLAIMER.PD within this package.
 */
/*
   nexttoward.c
   Contributed by Danny Smith <dannysmith@users.sourceforge.net>
   No copyright claimed, absolutely no warranties.

   2005-05-10
*/

#include <math.h>

双精度
nexttoward (双精度 x, 长整型 双精度 y)
{
  联合体
  {
    双精度 d;
    无符号 长整型 长整型 ll;
  } u;

  长整型 双精度 xx = x;

  如果 (isnan (y) || isnan (x))
    返回 x + y;

  如果 (xx == y)
     /* nextafter (0.0, -O.0) should return -0.0.  */
     返回 y;
  u.d = x;
  如果 (x == 0.0)
    {
      u.ll = 1;
      返回 y > 0.0L ? u.d : -u.d;
    }

  /* Non-extended encodings are lexicographically ordered,
     with implicit "normal" bit.  */
  如果 (((x > 0.0) ^ (y > xx)) == 0)
    u.ll++;
  否则
    u.ll--;
  返回 u.d;
}
