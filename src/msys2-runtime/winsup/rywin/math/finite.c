#include <math.h>

整数
finite (双精度 x)
{
  返回 __builtin_isfinite (x);
}

整数
finitef (浮点 x)
{
  返回 __builtin_isfinite (x);
}

整数
finitel (长整型 双精度 x)
{
  返回 __builtin_isfinite (x);
}
