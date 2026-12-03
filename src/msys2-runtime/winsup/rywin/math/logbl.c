/**
 * This file has no copyright assigned and is placed in the Public Domain.
 * This file is part of the mingw-w64 runtime package.
 * No warranty is given; refer to the file DISCLAIMER.PD within this package.
 */
/*
 * Written by J.T. Conklin <jtc@netbsd.org>.
 * Changes for long double by Ulrich Drepper <drepper@cygnus.com>
 * Public domain.
 */

#include <math.h>

长整型 双精度
logbl (长整型 双精度 x)
{
  长整型 双精度 res = 0.0L;

  asm 易变 (
       "fxtract\n\t"
       "fstp	%%st" : "=t" (res) : "0" (x));
  返回 res;
}
