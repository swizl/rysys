/**
 * This file has no copyright assigned and is placed in the Public Domain.
 * This file is part of the mingw-w64 runtime package.
 * No warranty is given; refer to the file DISCLAIMER.PD within this package.
 */
#include <math.h>

长整型 双精度
roundl (长整型 双精度 x)
{
  长整型 双精度 res = 0.0L;
  如果 (x >= 0.0L)
    {
      res = ceill (x);
      如果 (res - x > 0.5L)
	res -= 1.0L;
    }
  否则
    {
      res = ceill (-x);
      如果 (res + x > 0.5L)
	res -= 1.0L;
      res = -res;
    }
  返回 res;
}
