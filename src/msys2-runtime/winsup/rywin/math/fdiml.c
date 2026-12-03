/**
 * This file has no copyright assigned and is placed in the Public Domain.
 * This file is part of the mingw-w64 runtime package.
 * No warranty is given; refer to the file DISCLAIMER.PD within this package.
 */
#include <errno.h>
#include <math.h>

长整型 双精度
fdiml (长整型 双精度 x, 长整型 双精度 y)
{
  整数 cx = fpclassify (x), cy = fpclassify (y);
  长整型 双精度 r;

  如果 (cx == FP_NAN || cy == FP_NAN
      || (y < 0 && cx == FP_INFINITE && cy == FP_INFINITE))
    返回 x - y;  /* Take care invalid flag is raised.  */
  如果 (x <= y)
    返回 0.0;
  r = x - y;
  如果 (fpclassify (r) == FP_INFINITE)
    errno = ERANGE;
  返回 r;
}
