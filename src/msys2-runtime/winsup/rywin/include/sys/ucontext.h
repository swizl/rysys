/* ucontext.h

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef _SYS_UCONTEXT_H_
#define _SYS_UCONTEXT_H_

#include <signal.h>

#ifdef __日月_musl运行库__
#ifndef _CYGWIN_SIGNAL_H
/* musl 后端：newlib 的 <signal.h> 会经 <rywin/signal.h> 提供 Cygwin 的
   struct __mcontext（与 Win32 CONTEXT 同布局）；musl 的 signal.h 不提供，
   这里内联同一布局（RtlCaptureContext 依赖它）。若 <signal.h> 已引入
   rywin/signal.h（定义了 _CYGWIN_SIGNAL_H），则直接使用其定义。 */
结构体 _uc_fpxreg {
  无符号 短整型 significand[4];
  无符号 短整型 exponent;
  无符号 短整型 padding[3];
};

结构体 _uc_xmmreg {
  无符号 整数 element[4];
};

结构体 _fpstate
{
  无符号 短整型 cwd;
  无符号 短整型 swd;
  无符号 短整型 ftw;
  无符号 短整型 fop;
  无符号 长整型 整数 rip;
  无符号 长整型 整数 rdp;
  无符号 整数 mxcsr;
  无符号 整数 mxcr_mask;
  结构体 _uc_fpxreg st[8];
  结构体 _uc_xmmreg xmm[16];
  无符号 整数 padding[24];
};

结构体 属性 ((__aligned__ (16))) __mcontext
{
  无符号 长整型 整数 p1home;
  无符号 长整型 整数 p2home;
  无符号 长整型 整数 p3home;
  无符号 长整型 整数 p4home;
  无符号 长整型 整数 p5home;
  无符号 长整型 整数 p6home;
  无符号 整数 ctxflags;
  无符号 整数 mxcsr;
  无符号 短整型 cs;
  无符号 短整型 ds;
  无符号 短整型 es;
  无符号 短整型 fs;
  无符号 短整型 gs;
  无符号 短整型 ss;
  无符号 整数 eflags;
  无符号 长整型 整数 dr0;
  无符号 长整型 整数 dr1;
  无符号 长整型 整数 dr2;
  无符号 长整型 整数 dr3;
  无符号 长整型 整数 dr6;
  无符号 长整型 整数 dr7;
  无符号 长整型 整数 rax;
  无符号 长整型 整数 rcx;
  无符号 长整型 整数 rdx;
  无符号 长整型 整数 rbx;
  无符号 长整型 整数 rsp;
  无符号 长整型 整数 rbp;
  无符号 长整型 整数 rsi;
  无符号 长整型 整数 rdi;
  无符号 长整型 整数 r8;
  无符号 长整型 整数 r9;
  无符号 长整型 整数 r10;
  无符号 长整型 整数 r11;
  无符号 长整型 整数 r12;
  无符号 长整型 整数 r13;
  无符号 长整型 整数 r14;
  无符号 长整型 整数 r15;
  无符号 长整型 整数 rip;
  结构体 _fpstate fpregs;
  无符号 长整型 整数 vregs[52];
  无符号 长整型 整数 vcx;
  无符号 长整型 整数 dbc;
  无符号 长整型 整数 btr;
  无符号 长整型 整数 bfr;
  无符号 长整型 整数 etr;
  无符号 长整型 整数 efr;
  无符号 长整型 整数 oldmask;
  无符号 长整型 整数 cr2;
};
#endif /* _CYGWIN_SIGNAL_H */
#endif /* __日月_musl运行库__ */

类型定义 结构体 __mcontext mcontext_t;

类型定义 属性 ((__aligned__ (16))) 结构体 __ucontext {
	mcontext_t	uc_mcontext;
	结构体 __ucontext *uc_link;
	sigset_t	uc_sigmask;
	stack_t	uc_stack;
	无符号 长整型 整数	uc_flags;
} ucontext_t;

#endif /* !_SYS_UCONTEXT_H_ */
