/**
 * This file has no copyright assigned and is placed in the Public Domain.
 * This file is part of the mingw-w64 runtime package.
 * No warranty is given; refer to the file DISCLAIMER.PD within this package.
 */
#include "cephes_mconf.h"

#ifndef _SET_ERRNO
#define _SET_ERRNO(x)
#endif

长整型 双精度 coshl(长整型 双精度 x)
{
  长整型 双精度 y;
  整数 x_class = fpclassify (x);
  如果 (x_class == FP_NAN)
    {
      errno = EDOM;
      返回 x;
    }
  否则 如果 (x_class == FP_INFINITE)
    {
       errno = ERANGE;
       返回 INFINITY;
    }
  x = fabsl (x);
  如果 (x > (MAXLOGL + LOGE2L))
    {
      errno = ERANGE;
#ifdef INFINITIES
      返回 (INFINITYL);
#else
      返回 (MAXNUML);
#endif
    }
  如果 (x >= (MAXLOGL - LOGE2L))
    {
      y = expl(0.5L * x);
      y = (0.5L * y) * y;
      返回 y;
    }
  y = expl(x);
  y = 0.5L * (y + 1.0L / y);
  返回 y;
}
