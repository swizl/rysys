/* cxx.cc

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#if (__GNUC__ >= 3)

#include "winsup.h"
#include "rywin-cxx.h"

/* These implementations of operators new and delete are used internally by
   the DLL, and are kept separate from the user's/libstdc++'s versions by
   use of LD's --wrap option.  */

空 *
运算符 新建 (std::size_t s)
{
  空 *p = calloc (1, s);
  返回 p;
}

空
运算符 删除 (空 *p)
{
  free (p);
}

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wc++14-compat"
空
运算符 删除 (空 *p, size_t)
{
  ::运算符 删除(p);
}
#pragma GCC diagnostic pop

空 *
运算符 新建[] (std::size_t s)
{
  返回 ::运算符 新建 (s);
}

空
运算符 删除[] (空 *p)
{
  ::运算符 删除 (p);
}

/* Nothrow versions, provided only for completeness in the fallback array.  */

空 *
运算符 新建 (std::size_t s, 常量 std::nothrow_t &)
{
  空 *p = calloc (1, s);
  返回 p;
}

空
运算符 删除 (空 *p, 常量 std::nothrow_t &)
{
  free (p);
}

空 *
运算符 新建[] (std::size_t s, 常量 std::nothrow_t &nt)
{
  返回 ::运算符 新建 (s, nt);
}

空
运算符 删除[] (空 *p, 常量 std::nothrow_t &nt)
{
  ::运算符 删除 (p, nt);
}


外部 "C" 空
__cxa_pure_virtual (空)
{
  api_fatal ("pure virtual method called");
}

/* These routines are made available as last-resort fallbacks
   for the application.  Should not be used in practice; the
   entries in this struct get overwritten by each DLL as it
   is loaded, and libstdc++ will override the whole lot first
   thing of all.   */

结构体 per_process_cxx_malloc default_cygwin_cxx_malloc =
{
  &(运算符 新建),
  &(运算符 新建[]),
  &(运算符 删除),
  &(运算符 删除[]),
  &(运算符 新建),
  &(运算符 新建[]),
  &(运算符 删除),
  &(运算符 删除[]),
};


#endif
