/* init.cc

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include "cygtls.h"
#include "ntdll.h"
#include "shared_info.h"

静态 DWORD _my_oldfunc;

静态 字符 *search_for  = (字符 *) cygthread::stub;
无符号 threadfunc_ix[8];

静态 布尔类型 dll_finished_loading;
#define OLDFUNC_OFFSET -1

静态 空
线程函数前端 (VOID *arg)
{
  _cygtls::call ((DWORD (*)  (空 *, 空 *)) TlsGetValue (_my_oldfunc), arg);
}

/* If possible, redirect the thread entry point to a cygwin routine which
   adds tls stuff to the stack. */
静态 空
调整线程函数 ()
{
  整数 i;
  字符 **ebp = (字符 **) __builtin_frame_address (0);
  如果 (!threadfunc_ix[0])
    {
      字符 **peb;
      字符 **top = (字符 **) NtCurrentTeb()->Tib.StackBase;
      循环 (peb = ebp, i = 0; peb < top && i < 7; peb++)
	如果 (*peb == search_for)
	  threadfunc_ix[i++] = peb - ebp;
      如果 (0 && !threadfunc_ix[0])
	{
	  try_to_debug ();
	  返回;
	}
    }

  如果 (threadfunc_ix[0])
    {
      字符 *threadfunc = NULL;

      NtQueryInformationThread (NtCurrentThread (),
				ThreadQuerySetWin32StartAddress,
				&threadfunc, 大小 threadfunc, NULL);
      如果 (!search_for || threadfunc == search_for)
	{
	  search_for = NULL;
	  循环 (i = 0; threadfunc_ix[i]; i++)
	    如果 (!threadfunc || ebp[threadfunc_ix[i]] == threadfunc)
	       ebp[threadfunc_ix[i]] = (字符 *) 线程函数前端;
	  TlsSetValue (_my_oldfunc, threadfunc);
	}
    }
}

空 dll_crt0_0 ();

#ifdef __日月_musl运行库__
/* rysys musl 移植层（lib/../../musl-rywin/dll/ry_dll_init.c）：
 * 合成 envp/auxv、初始化 musl 的 TLS/环境/stdio。必须在 DLL_PROCESS_ATTACH
 * 阶段、任何 libc 调用之前完成。 */
外部 "C" 空 ry_dll_global_init ();
/* 对称的收尾：atexit 回调、全局析构、musl stdio 冲刷。 */
外部 "C" 空 ry_dll_global_fini ();
#endif

/* Non-static fake variable so GCC doesn't second-guess if we *really*
   need the alloca'd space in the DLL_PROCESS_ATTACH case below... */
空 *alloca_dummy;

外部 "C" BOOL
dll_entry (HANDLE h, DWORD reason, 空 *static_load)
{
  BOOL test_stack_marker;

  开关 (reason)
    {
    情况 DLL_PROCESS_ATTACH:
#ifdef __日月_musl运行库__
      ry_dll_global_init ();
#endif
      init_console_handler (假);

      cygwin_hmodule = (HMODULE) h;
      dynamically_loaded = (static_load == NULL);

      /* Starting with adding the POSIX-1.2008 per-thread locale functionality,
	 we need an initalized _REENT area even for the functions called from
	 dll_crt0_0.  Most importantly, we need the _REENT->_locale pointer
	 initialized to NULL, so subsequent calls to locale-specific functions
	 will always fall back to __global_locale, rather then crash due to
	 _REENT->_locale having an arbitrary value. */
      alloca_dummy = alloca (__CYGTLS_PADSIZE__);
      ZeroMemory (alloca_dummy, __CYGTLS_PADSIZE__);
      memcpy (_REENT, _GLOBAL_REENT, 大小 (结构体 _reent));

      dll_crt0_0 ();
      _my_oldfunc = TlsAlloc ();
      dll_finished_loading = 真;
      中断;
    情况 DLL_PROCESS_DETACH:
#ifdef __日月_musl运行库__
      ry_dll_global_fini ();
#endif
      如果 (dynamically_loaded)
	shared_destroy ();
      中断;
    情况 DLL_THREAD_ATTACH:
      如果 (dll_finished_loading)
	调整线程函数 ();
      中断;
    情况 DLL_THREAD_DETACH:
      如果 (dll_finished_loading
	  && (PVOID) &_my_tls > (PVOID) &test_stack_marker
	  && _my_tls.isinitialized ())
	_my_tls.remove (0);
      中断;
    }

  返回 TRUE;
}
