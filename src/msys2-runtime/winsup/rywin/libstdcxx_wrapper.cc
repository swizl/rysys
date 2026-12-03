/* libstdcxx_wrapper.cc

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details.  */


/* We provide these stubs to call into a user's
   provided ONDEE replacement if there is one - otherwise
   it must fall back to the standard libstdc++ version.  */

/* Clang rejects asm labels on a function that was already declared, so
   pre-declare the operators before any header pulls in <new>.  */
命名空间 std { 结构体 nothrow_t; }
类型定义 无符号 长整型 __cygwin_size_t;
外部 空 *运算符 新建 (__cygwin_size_t) 无异常 (假)
			__asm__ ("__wrap__Znwm");
外部 空 *运算符 新建[] (__cygwin_size_t) 无异常 (假)
			__asm__ ("__wrap__Znam");
外部 空 运算符 删除 (空 *) 无异常 (真)
			__asm__ ("__wrap__ZdlPv");
外部 空 运算符 删除[] (空 *) 无异常 (真)
			__asm__ ("__wrap__ZdaPv");
外部 空 *运算符 新建 (__cygwin_size_t, 常量 std::nothrow_t &) 无异常 (真)
			__asm__ ("__wrap__ZnwmRKSt9nothrow_t");
外部 空 *运算符 新建[] (__cygwin_size_t, 常量 std::nothrow_t &) 无异常 (真)
			__asm__ ("__wrap__ZnamRKSt9nothrow_t");
外部 空 运算符 删除 (空 *, 常量 std::nothrow_t &) 无异常 (真)
			__asm__ ("__wrap__ZdlPvRKSt9nothrow_t");
外部 空 运算符 删除[] (空 *, 常量 std::nothrow_t &) 无异常 (真)
			__asm__ ("__wrap__ZdaPvRKSt9nothrow_t");

#include "winsup.h"
#include "rywin-cxx.h"
#include "perprocess.h"

外部 空 *
运算符 新建 (std::size_t sz) 无异常 (假)
{
  返回 (*user_data->cxx_malloc->oper_new) (sz);
}

外部 空 *
运算符 新建[] (std::size_t sz) 无异常 (假)
{
  返回 (*user_data->cxx_malloc->oper_new__) (sz);
}

外部 空
运算符 删除 (空 *p) 无异常 (真)
{
  (*user_data->cxx_malloc->oper_delete) (p);
}

外部 空
运算符 删除[] (空 *p) 无异常 (真)
{
  (*user_data->cxx_malloc->oper_delete__) (p);
}

外部 空 *
运算符 新建 (std::size_t sz, 常量 std::nothrow_t &nt) 无异常 (真)
{
  返回 (*user_data->cxx_malloc->oper_new_nt) (sz, nt);
}

外部 空 *
运算符 新建[] (std::size_t sz, 常量 std::nothrow_t &nt) 无异常 (真)
{
  返回 (*user_data->cxx_malloc->oper_new___nt) (sz, nt);
}

外部 空
运算符 删除 (空 *p, 常量 std::nothrow_t &nt) 无异常 (真)
{
  (*user_data->cxx_malloc->oper_delete_nt) (p, nt);
}

外部 空
运算符 删除[] (空 *p, 常量 std::nothrow_t &nt) 无异常 (真)
{
  (*user_data->cxx_malloc->oper_delete___nt) (p, nt);
}
