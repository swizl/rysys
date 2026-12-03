/**
 * This file has no copyright assigned and is placed in the Public Domain.
 * This file is part of the mingw-w64 runtime package.
 * No warranty is given; refer to the file DISCLAIMER.PD within this package.
 */
#include <math.h>

长整型 双精度
fmaxl (长整型 双精度 _x, 长整型 双精度  _y)
{
  返回 (__builtin_isgreaterequal (_x, _y) || __builtin_isnan (_y))
	 ?  _x : _y;
}
