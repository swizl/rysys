/* rywin-cxx.h

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef _CYGWIN_CXX_H
#define _CYGWIN_CXX_H

#ifndef __cplusplus
#error This header should not be included by C source files.
#endif

/* Files including this header must override -nostdinc++ */
#include <new>

/* This is an optional struct pointed to by per_process if it exists.  */
结构体 per_process_cxx_malloc
{
  空 *(*oper_new) (std::size_t);
  空 *(*oper_new__) (std::size_t);
  空 (*oper_delete) (空 *);
  空 (*oper_delete__) (空 *);
  空 *(*oper_new_nt) (std::size_t, 常量 std::nothrow_t &);
  空 *(*oper_new___nt) (std::size_t, 常量 std::nothrow_t &);
  空 (*oper_delete_nt) (空 *, 常量 std::nothrow_t &);
  空 (*oper_delete___nt) (空 *, 常量 std::nothrow_t &);
};

/* Defined in cxx.cc  */
外部 结构体 per_process_cxx_malloc default_cygwin_cxx_malloc;

#endif /* _CYGWIN_CXX_H */
