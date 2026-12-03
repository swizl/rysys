/**
 * This file has no copyright assigned and is placed in the Public Domain.
 * This file is part of the mingw-w64 runtime package.
 * No warranty is given; refer to the file DISCLAIMER.PD within this package.
 */
长整型 双精度 atan2l (长整型 双精度 y, 长整型 双精度 x);

长整型 双精度
atan2l (长整型 双精度 y, 长整型 双精度 x)
{
  长整型 双精度 res = 0.0L;
  asm 易变 ("fpatan" : "=t" (res) : "u" (y), "0" (x) : "st(1)");
  返回 res;
}
