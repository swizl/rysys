/* exception.h

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#pragma once

#define exception_list void
类型定义 结构体 _DISPATCHER_CONTEXT *PDISPATCHER_CONTEXT;

类 exception
{
  静态 EXCEPTION_DISPOSITION myfault (EXCEPTION_RECORD *, exception_list *,
					CONTEXT *, PDISPATCHER_CONTEXT);
  静态 EXCEPTION_DISPOSITION handle (EXCEPTION_RECORD *, exception_list *,
				       CONTEXT *, PDISPATCHER_CONTEXT);
公开:
  exception () 属性 ((always_inline))
  {
    /* Install SEH handler. */
    汇编 易变 ("\n\
    1:									\n\
      .seh_handler							  \
	_ZN9exception6handleEP17_EXCEPTION_RECORDPvP8_CONTEXTP19_DISPATCHER_CONTEXT,	  \
	@except								\n\
      .seh_handlerdata							\n\
      .long 1								\n\
      .rva 1b, 1b, 1b, 1b						\n\
      .text								\n");
  };
  ~exception () 属性 ((always_inline))
  {
    汇编 易变 ("\n\
      nop								\n\
    2:									\n\
      nop								\n");
  }
};

LONG CALLBACK myfault_altstack_handler (EXCEPTION_POINTERS *);

类 cygwin_exception
{
  PUINT_PTR framep;
  PCONTEXT ctx;
  EXCEPTION_RECORD *e;
  HANDLE h;
  空 dump_exception ();
  空 open_stackdumpfile ();
公开:
  cygwin_exception (PUINT_PTR in_framep, PCONTEXT in_ctx = NULL, EXCEPTION_RECORD *in_e = NULL):
    framep (in_framep), ctx (in_ctx), e (in_e), h (NULL) {}
  空 dumpstack ();
  PCONTEXT context () 常量 {返回 ctx;}
  EXCEPTION_RECORD *exception_record () 常量 {返回 e;}
};
