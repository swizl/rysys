整数
isinf (双精度 x)
{
  返回 __builtin_isinf_sign (x);
}

整数
isinff (浮点 x)
{
  返回 __builtin_isinf_sign (x);
}

整数
isinfl (长整型 双精度 x)
{
  返回 __builtin_isinf_sign (x);
}

/* Infinity as a constant value.  Should never actually be used any longer,
   but has been exported by Cygwin for ages so we keep it here for (probably
   unnecessary) backward compat. */
#include <float.h>
常量 双精度 __infinity[1] = { DBL_MAX+DBL_MAX };
