/**
 * This file has no copyright assigned and is placed in the Public Domain.
 * This file is part of the mingw-w64 runtime package.
 * No warranty is given; refer to the file DISCLAIMER.PD within this package.
 */
#include <math.h>
#include <errno.h>

长整型 双精度 ldexpl(长整型 双精度 x, 整数 expn)
{
  长整型 双精度 res = 0.0L;
  如果 (!isfinite (x) || x == 0.0L)
    返回 x;

  __asm__ __volatile__ ("fscale"
	    : "=t" (res)
	    : "0" (x), "u" ((长整型 双精度) expn));

  如果 (!isfinite (res) || res == 0.0L)
    errno = ERANGE;

  返回 res;
}
