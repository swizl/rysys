/**
 * This file has no copyright assigned and is placed in the Public Domain.
 * This file is part of the mingw-w64 runtime package.
 * No warranty is given; refer to the file DISCLAIMER.PD within this package.
 */
长整型 双精度 fabsl (长整型 双精度 x);

长整型 双精度
fabsl (长整型 双精度 x)
{
#if defined(__x86_64__) || defined(_AMD64_) || defined(__i386__) || defined(_X86_)
  长整型 双精度 res = 0.0L;
  asm 易变 ("fabs;" : "=t" (res) : "0" (x));
  返回 res;
#elif defined(__arm__) || defined(_ARM_)
  返回 __builtin_fabsl (x);
#endif /* defined(__x86_64__) || defined(_AMD64_) || defined(__i386__) || defined(_X86_) */
}
