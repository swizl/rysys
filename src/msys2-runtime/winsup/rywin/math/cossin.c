/**
 * This file has no copyright assigned and is placed in the Public Domain.
 * This file is part of the mingw-w64 runtime package.
 * No warranty is given; refer to the file DISCLAIMER.PD within this package.
 */

空 sincos (双精度 __x, 双精度 *p_sin, 双精度 *p_cos);
空 sincosl (长整型 双精度 __x, 长整型 双精度 *p_sin, 长整型 双精度 *p_cos);
空 sincosf (浮点 __x, 浮点 *p_sin, 浮点 *p_cos);

空 sincos (双精度 __x, 双精度 *p_sin, 双精度 *p_cos)
{
  长整型 双精度 c, s;

  __asm__ __volatile__ ("fsincos\n\t"
    "fnstsw    %%ax\n\t"
    "testl     $0x400, %%eax\n\t"
    "jz        1f\n\t"
    "fldpi\n\t"
    "fadd      %%st(0)\n\t"
    "fxch      %%st(1)\n\t"
    "2: fprem1\n\t"
    "fnstsw    %%ax\n\t"
    "testl     $0x400, %%eax\n\t"
    "jnz       2b\n\t"
    "fstp      %%st(1)\n\t"
    "fsincos\n\t"
    "1:" : "=t" (c), "=u" (s) : "0" (__x));
  *p_sin = (双精度) s;
  *p_cos = (双精度) c;
}

空 sincosf (浮点 __x, 浮点 *p_sin, 浮点 *p_cos)
{
  长整型 双精度 c, s;

  __asm__ __volatile__ ("fsincos\n\t"
    "fnstsw    %%ax\n\t"
    "testl     $0x400, %%eax\n\t"
    "jz        1f\n\t"
    "fldpi\n\t"
    "fadd      %%st(0)\n\t"
    "fxch      %%st(1)\n\t"
    "2: fprem1\n\t"
    "fnstsw    %%ax\n\t"
    "testl     $0x400, %%eax\n\t"
    "jnz       2b\n\t"
    "fstp      %%st(1)\n\t"
    "fsincos\n\t"
    "1:" : "=t" (c), "=u" (s) : "0" (__x));
  *p_sin = (浮点) s;
  *p_cos = (浮点) c;
}

空 sincosl (长整型 双精度 __x, 长整型 双精度 *p_sin, 长整型 双精度 *p_cos)
{
  长整型 双精度 c, s;

  __asm__ __volatile__ ("fsincos\n\t"
    "fnstsw    %%ax\n\t"
    "testl     $0x400, %%eax\n\t"
    "jz        1f\n\t"
    "fldpi\n\t"
    "fadd      %%st(0)\n\t"
    "fxch      %%st(1)\n\t"
    "2: fprem1\n\t"
    "fnstsw    %%ax\n\t"
    "testl     $0x400, %%eax\n\t"
    "jnz       2b\n\t"
    "fstp      %%st(1)\n\t"
    "fsincos\n\t"
    "1:" : "=t" (c), "=u" (s) : "0" (__x));
  *p_sin = s;
  *p_cos = c;
}
