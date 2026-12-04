/* ucontext.h

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef _SYS_UCONTEXT_H_
#define _SYS_UCONTEXT_H_

#include <signal.h>

类型定义 结构体 __mcontext mcontext_t;

类型定义 属性 ((__aligned__ (16))) 结构体 __ucontext {
	mcontext_t	uc_mcontext;
	结构体 __ucontext *uc_link;
	sigset_t	uc_sigmask;
	stack_t	uc_stack;
	无符号 长整型 整数	uc_flags;
} ucontext_t;

#endif /* !_SYS_UCONTEXT_H_ */
