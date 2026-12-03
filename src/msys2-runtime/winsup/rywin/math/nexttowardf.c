/**
 * This file has no copyright assigned and is placed in the Public Domain.
 * This file is part of the mingw-w64 runtime package.
 * No warranty is given; refer to the file DISCLAIMER.PD within this package.
 */
/*
   nexttowardf.c
   Contributed by Danny Smith <dannysmith@users.sourceforge.net>
   No copyright claimed, absolutely no warranties.

   2005-05-10
*/

#include <math.h>

浮点
nexttowardf (浮点 x, 长整型 双精度 y)
{
  联合体
  {
    浮点 f;
    无符号 整数 i;
  } u;

  长整型 双精度 xx = x;

  如果 (isnan (y) || isnan (x))
    返回 x + y;
  如果 (xx == y )
     /* nextafter (0.0, -O.0) should return -0.0.  */
     返回 y;
  u.f = x;
  如果 (x == 0.0F)
    {
      u.i = 1;
      返回 y > 0.0L ? u.f : -u.f;
    }
  如果 (((x > 0.0F) ^ (y > xx)) == 0)
    u.i++;
  否则
    u.i--;
  返回 u.f;
}
