/**
 * This file has no copyright assigned and is placed in the Public Domain.
 * This file is part of the mingw-w64 runtime package.
 * No warranty is given; refer to the file DISCLAIMER.PD within this package.
 */
#include <math.h>
#include <float.h>
#include <errno.h>

/*
This implementation is based largely on Cephes library
function cabsl (cmplxl.c), which bears the following notice:

Cephes Math Library Release 2.1:  January, 1989
Copyright 1984, 1987, 1989 by Stephen L. Moshier
Direct inquiries to 30 Frost Street, Cambridge, MA 02140
*/

/*
   Modified for use in libmingwex.a
   02 Sept 2002  Danny Smith  <dannysmith@users.sourceforege.net>
   Calls to ldexpl replaced by logbl and calls to frexpl replaced
   by scalbnl to avoid duplicated range checks.
*/

#define PRECL 32

长整型 双精度
hypotl (长整型 双精度 x, 长整型 双精度 y)
{
  整数 exx;
  整数 eyy;
  整数  scale;
  长整型 双精度 xx =fabsl(x);
  长整型 双精度 yy =fabsl(y);
  如果 (!isfinite(xx) || !isfinite(yy))
    {
      /* Annex F.9.4.3, hypot returns +infinity if
         either component is an infinity, even when the
         other component is NaN.  */
      返回 (isinf(xx) || isinf(yy)) ? INFINITY : NAN;
    }

  如果 (xx == 0.0L)
     返回 yy;
  如果 (yy == 0.0L)
     返回 xx;

  /* Get exponents */
  exx =  logbl (xx);
  eyy =  logbl (yy);

  /* Check if large differences in scale */
  scale = exx - eyy;
  如果 ( scale > PRECL)
     返回 xx;
  如果 ( scale < -PRECL)
     返回 yy;

  /* Exponent of approximate geometric mean (x 2) */
  scale = (exx + eyy) >> 1;

  /*  Rescale: Geometric mean is now about 2 */  
  x = scalbnl(xx, -scale);
  y = scalbnl(yy, -scale);

  xx = sqrtl(x * x  + y * y);

  /* Check for overflow and underflow */
  exx = logbl(xx);   
  exx += scale;
    如果 (exx > LDBL_MAX_EXP)
    {
      errno = ERANGE; 
      返回 INFINITY;
    }
  如果 (exx < LDBL_MIN_EXP)
    返回 0.0L;

  /* Undo scaling */
  返回 (scalbnl (xx, scale));
}
