/* exceptions.cc

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#define CYGTLS_HANDLE
#include "winsup.h"
#include "miscfuncs.h"
#include <imagehlp.h>
#include <stdlib.h>
#include <stdarg.h>
#include <syslog.h>
#include <wchar.h>

#include "cygtls.h"
#include "pinfo.h"
#include "sigproc.h"
#include "shared_info.h"
#include "perprocess.h"
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#include "child_info.h"
#include "ntdll.h"
#include "exception.h"
#include "posix_timer.h"
#include "gcc_seh.h"
#include "rywin/exit_process.h"

/* Define macros for CPU-agnostic register access.  The _CX_foo
   macros are for access into CONTEXT, the _MC_foo ones for access into
   mcontext. The idea is to access the registers in terms of their job,
   not in terms of their name on the given target. */
#ifdef __x86_64__
#define _CX_instPtr	Rip
#define _CX_stackPtr	Rsp
#define _CX_framePtr	Rbp
/* For special register access inside mcontext. */
#define _MC_retReg	rax
#define _MC_instPtr	rip
#define _MC_stackPtr	rsp
#define _MC_uclinkReg	rbx	/* MUST be callee-saved reg */
#else
#error unimplemented for this target
#endif

#define CALL_HANDLER_RETRY_OUTER 10
#define CALL_HANDLER_RETRY_INNER 10
#define DUMPSTACK_FRAME_LIMIT    32

PWCHAR debugger_command;
PWCHAR dumper_command;
外部 uint8_t _sigbe;
外部 uint8_t _sigdelayed_end;

静态 BOOL ctrl_c_handler (DWORD);

静态 常量 结构体
{
  NTSTATUS code;
  常量 字符 *name;
} status_info[] =
{
#define X(s) s, #s
  { X (STATUS_ABANDONED_WAIT_0) },
  { X (STATUS_ACCESS_VIOLATION) },
  { X (STATUS_ARRAY_BOUNDS_EXCEEDED) },
  { X (STATUS_BREAKPOINT) },
  { X (STATUS_CONTROL_C_EXIT) },
  { X (STATUS_DATATYPE_MISALIGNMENT) },
  { X (STATUS_FLOAT_DENORMAL_OPERAND) },
  { X (STATUS_FLOAT_DIVIDE_BY_ZERO) },
  { X (STATUS_FLOAT_INEXACT_RESULT) },
  { X (STATUS_FLOAT_INVALID_OPERATION) },
  { X (STATUS_FLOAT_OVERFLOW) },
  { X (STATUS_FLOAT_STACK_CHECK) },
  { X (STATUS_FLOAT_UNDERFLOW) },
  { X (STATUS_GUARD_PAGE_VIOLATION) },
  { X (STATUS_ILLEGAL_INSTRUCTION) },
  { X (STATUS_INTEGER_DIVIDE_BY_ZERO) },
  { X (STATUS_INTEGER_OVERFLOW) },
  { X (STATUS_INVALID_DISPOSITION) },
  { X (STATUS_IN_PAGE_ERROR) },
  { X (STATUS_NONCONTINUABLE_EXCEPTION) },
  { X (STATUS_NO_MEMORY) },
  { X (STATUS_PENDING) },
  { X (STATUS_PRIVILEGED_INSTRUCTION) },
  { X (STATUS_SINGLE_STEP) },
  { X (STATUS_STACK_OVERFLOW) },
  { X (STATUS_TIMEOUT) },
  { X (STATUS_USER_APC) },
  { X (STATUS_WAIT_0) },
  { 0, 0 }
#undef X
};

/* Initialization code.  */

空
init_console_handler (布尔类型 install_handler)
{
  BOOL res;

  SetConsoleCtrlHandler (ctrl_c_handler, FALSE);
  SetConsoleCtrlHandler (NULL, FALSE);
  如果 (install_handler)
    res = SetConsoleCtrlHandler (ctrl_c_handler, TRUE);
  否则
    res = SetConsoleCtrlHandler (NULL, TRUE);
  如果 (!res)
    system_printf ("SetConsoleCtrlHandler failed, %E");
}

外部 "C" 空
error_start_init (常量 字符 *buf)
{
  如果 (!buf || !*buf)
    返回;
  如果 (!debugger_command &&
      !(debugger_command = (PWCHAR) malloc ((2 * NT_MAX_PATH + 20)
					    * 大小 (WCHAR))))
    返回;

  PWCHAR cp = debugger_command
	      + sys_mbstowcs (debugger_command, NT_MAX_PATH, buf) - 1;
  cp = wcpcpy (cp, L" \"");
  wcpcpy (cp, global_progname);
  循环 (PWCHAR p = wcschr (cp, L'\\'); p; p = wcschr (p, L'\\'))
    *p = L'/';
  wcscat (cp, L"\"");
}

外部 "C" 空
dumper_init (空)
{
  WCHAR dll_dir[PATH_MAX];
  如果 (!GetModuleFileNameW (cygwin_hmodule, dll_dir, PATH_MAX))
    返回;

  /* Strip off last path component ("\\cygwin1.dll") */
  PWCHAR w = wcsrchr (dll_dir, L'\\');
  如果 (!w)
    返回;

  *w = L'\0';

  /* Calculate the length of the command, allowing for an appended DWORD PID and
     terminating null */
  整数 cmd_len = 1 + wcslen(dll_dir) + 11 + 5 + 1 + wcslen(global_progname) + 1 + 10 + 1;
  如果 (cmd_len > 32767)
    {
      /* If this comes to more than the 32,767 characters CreateProcess() can
           accept, we can't work, so don't set dumper_command */
      返回;
    }

  dumper_command = (PWCHAR) malloc(cmd_len * 大小 (WCHAR));

  PWCHAR cp = dumper_command;
  cp = wcpcpy (cp, L"\"");
  cp = wcpcpy (cp, dll_dir);
  cp = wcpcpy (cp, L"\\dumper.exe");
  cp = wcpcpy (cp, L"\" -n ");
  cp = wcpcpy (cp, L"\"");
  cp = wcpcpy (cp, global_progname);
  wcscat (cp, L"\"");
}

空
cygwin_exception::open_stackdumpfile ()
{
  /* If we have no executable name, or if the CWD handle is NULL,
     which means, the CWD is a virtual path, don't even try to open
     a stackdump file. */
  如果 (myself->progname[0] && cygheap->cwd.get_handle ())
    {
      常量 WCHAR *p;
      /* write to progname.stackdump if possible */
      如果 (!myself->progname[0])
	p = L"unknown";
      否则 如果 ((p = wcsrchr (myself->progname, L'\\')))
	p++;
      否则
	p = myself->progname;

      WCHAR corefile[wcslen (p) + 大小 (".stackdump")];
      wcpcpy (wcpcpy(corefile, p), L".stackdump");
      UNICODE_STRING ucore;
      OBJECT_ATTRIBUTES attr;
      /* Create the UNICODE variation of <progname>.stackdump. */
      RtlInitUnicodeString (&ucore, corefile);
      /* Create an object attribute which refers to <progname>.stackdump
	 in Cygwin's cwd.  Stick to caseinsensitivity. */
      InitializeObjectAttributes (&attr, &ucore, OBJ_CASE_INSENSITIVE,
				  cygheap->cwd.get_handle (), NULL);
      IO_STATUS_BLOCK io;
      NTSTATUS status;
      /* Try to open it to dump the stack in it. */
      status = NtCreateFile (&h, GENERIC_WRITE | SYNCHRONIZE, &attr, &io,
			     NULL, FILE_ATTRIBUTE_NORMAL, 0, FILE_OVERWRITE_IF,
			     FILE_SYNCHRONOUS_IO_NONALERT
			     | FILE_OPEN_FOR_BACKUP_INTENT, NULL, 0);
      如果 (NT_SUCCESS (status))
	{
	  如果 (!myself->cygstarted)
	    system_printf ("Dumping stack trace to %S", &ucore);
	  否则
	    debug_printf ("Dumping stack trace to %S", &ucore);
	  SetStdHandle (STD_ERROR_HANDLE, h);
	}
    }
}

/* Utilities for dumping the stack, etc.  */

空
cygwin_exception::dump_exception ()
{
  常量 字符 *exception_name = NULL;

  循环 (整数 i = 0; status_info[i].name; i++)
    {
      如果 (status_info[i].code == (NTSTATUS) e->ExceptionCode)
	{
	  exception_name = status_info[i].name;
	  中断;
	}
    }

#ifdef __x86_64__
  如果 (exception_name)
    small_printf ("Exception: %s at rip=%012X\r\n", exception_name, ctx->Rip);
  否则
    small_printf ("Signal %d at rip=%012X\r\n", e->ExceptionCode, ctx->Rip);
  small_printf ("rax=%016X rbx=%016X rcx=%016X\r\n",
		ctx->Rax, ctx->Rbx, ctx->Rcx);
  small_printf ("rdx=%016X rsi=%016X rdi=%016X\r\n",
		ctx->Rdx, ctx->Rsi, ctx->Rdi);
  small_printf ("r8 =%016X r9 =%016X r10=%016X\r\n",
		ctx->R8, ctx->R9, ctx->R10);
  small_printf ("r11=%016X r12=%016X r13=%016X\r\n",
		ctx->R11, ctx->R12, ctx->R13);
  small_printf ("r14=%016X r15=%016X\r\n", ctx->R14, ctx->R15);
  small_printf ("rbp=%016X rsp=%016X\r\n", ctx->Rbp, ctx->Rsp);
  small_printf ("program=%W, pid %u, thread %s\r\n",
		myself->progname, myself->pid, mythreadname ());
  small_printf ("cs=%04x ds=%04x es=%04x fs=%04x gs=%04x ss=%04x\r\n",
		ctx->SegCs, ctx->SegDs, ctx->SegEs, ctx->SegFs,
		ctx->SegGs, ctx->SegSs);
#else
#error unimplemented for this target
#endif
}

/* A class for manipulating the stack. */
类 stack_info
{
  整数 walk ();			/* Uses the "old" method */
  字符 *next_offset () {返回 *((字符 **) sf.AddrFrame.Offset);}
  布尔类型 needargs;
  PUINT_PTR dummy_frame;
  CONTEXT c;
  UNWIND_HISTORY_TABLE hist;
  __tlsstack_t *sigstackptr;
公开:
  STACKFRAME sf;		 /* For storing the stack information */
  空 init (PUINT_PTR, 布尔类型, PCONTEXT); /* Called the first time that stack info is needed */

  /* Postfix ++ iterates over the stack, returning zero when nothing is left. */
  整数 运算符 ++(整数) { 返回 walk (); }
};

/* The number of parameters used in STACKFRAME */
#define NPARAMS (sizeof (thestack.sf.Params) / sizeof (thestack.sf.Params[0]))

/* This is the main stack frame info for this process. */
静态 NO_COPY stack_info thestack;

/* Initialize everything needed to start iterating. */
空
stack_info::init (PUINT_PTR framep, 布尔类型 wantargs, PCONTEXT ctx)
{
  memset (&hist, 0, 大小 hist);
  如果 (ctx)
    memcpy (&c, ctx, 大小 c);
  否则
    {
      memset (&c, 0, 大小 c);
      c.ContextFlags = CONTEXT_ALL;
    }
  sigstackptr = _my_tls.stackptr;
  memset (&sf, 0, 大小 (sf));
  如果 (ctx)
    sf.AddrFrame.Offset = (UINT_PTR) framep;
  否则
    {
      dummy_frame = framep;
      sf.AddrFrame.Offset = (UINT_PTR) &dummy_frame;
    }
  如果 (framep)
    sf.AddrReturn.Offset = framep[1];
  sf.AddrFrame.Mode = AddrModeFlat;
  needargs = wantargs;
}

外部 "C" 空 _cygwin_exit_return ();

静态 内联 空
__unwind_single_frame (PCONTEXT ctx)
{
  PRUNTIME_FUNCTION f;
  ULONG64 imagebase;
  UNWIND_HISTORY_TABLE hist = {0};
  DWORD64 establisher;
  PVOID hdl;

  f = RtlLookupFunctionEntry (ctx->_CX_instPtr, &imagebase, &hist);
  如果 (f)
    RtlVirtualUnwind (0, imagebase, ctx->_CX_instPtr, f, ctx, &hdl,
		      &establisher, NULL);
  否则
    {
      ctx->_CX_instPtr = *(ULONG_PTR *) ctx->_CX_stackPtr;
      ctx->_CX_stackPtr += 8;
    }
}

/* Walk the stack.

   On 32 bit we're doing this by looking at successive stored 'ebp' frames.
   This is not foolproof. */
整数
stack_info::walk ()
{
  如果 (!c._CX_instPtr)
    返回 0;

  sf.AddrPC.Offset = c._CX_instPtr;
  sf.AddrStack.Offset = c._CX_stackPtr;
  sf.AddrFrame.Offset = c._CX_framePtr;

  如果 ((c._CX_instPtr >= (DWORD64)&_sigbe)
      && (c._CX_instPtr < (DWORD64)&_sigdelayed_end))
    {
      /* _sigbe and sigdelayed don't have SEH unwinding data, so virtually
         unwind the tls sigstack */
      c._CX_instPtr = sigstackptr[-1];
      sigstackptr--;
      返回 1;
    }
  __unwind_single_frame (&c);
  如果 (needargs && c._CX_instPtr)
    {
      PULONG_PTR p = (PULONG_PTR) c._CX_stackPtr;
      循环 (无符号 i = 0; i < NPARAMS; ++i)
	sf.Params[i] = p[i + 1];
    }
  返回 1;
}

/*
  Walk the list of modules in the current process to find the one containing
   'func_va'.

   This implementation requires no allocation of memory and minimal system
   calls, so it should be safe in the context of an exception handler.
*/
静态 字符 *
prettyprint_va (PVOID func_va)
{
  静态 字符 buf[256];
  buf[0] = '\0';

  PLIST_ENTRY head = &NtCurrentTeb()->Peb->Ldr->InMemoryOrderModuleList;
  循环 (PLIST_ENTRY x = head->Flink; x != head; x = x->Flink)
    {
      PLDR_DATA_TABLE_ENTRY mod = CONTAINING_RECORD (x, LDR_DATA_TABLE_ENTRY,
						     InMemoryOrderLinks);
      如果 ((func_va < mod->DllBase) ||
	  (func_va > (PVOID)((DWORD_PTR)mod->DllBase + mod->SizeOfImage)))
	继续;

      __small_sprintf (buf, "%S+0x%x", &mod->BaseDllName,
		       (DWORD_PTR)func_va - (DWORD_PTR)mod->DllBase);
      中断;
    }

  返回 buf;
}

空
cygwin_exception::dumpstack ()
{
  静态 布尔类型 already_dumped;

  __try
    {
      如果 (already_dumped || cygheap->rlim_core == 0Ul)
	返回;
      already_dumped = 真;
      open_stackdumpfile ();

      如果 (e)
	dump_exception ();

      整数 i;

      thestack.init (framep, 1, ctx);	/* Initialize from the input CONTEXT */
      small_printf ("Stack trace:\r\nFrame         Function      Args\r\n");
      循环 (i = 0; i < DUMPSTACK_FRAME_LIMIT && thestack++; i++)
	{
	  small_printf ("%012X  %012X", thestack.sf.AddrFrame.Offset,
			thestack.sf.AddrPC.Offset);
	  循环 (无符号 j = 0; j < NPARAMS; j++)
	    small_printf ("%s%012X", j == 0 ? " (" : ", ",
			  thestack.sf.Params[j]);
	  small_printf (") %s\r\n", prettyprint_va((PVOID)thestack.sf.AddrPC.Offset));
	}
      small_printf ("End of stack trace%s\r\n",
		    i == DUMPSTACK_FRAME_LIMIT ?
		    " (more stack frames may be present)" : "");

      small_printf ("Loaded modules:\r\n");
      PLIST_ENTRY head = &NtCurrentTeb()->Peb->Ldr->InMemoryOrderModuleList;
      循环 (PLIST_ENTRY x = head->Flink; x != head; x = x->Flink)
	{
	  PLDR_DATA_TABLE_ENTRY mod = CONTAINING_RECORD (x, LDR_DATA_TABLE_ENTRY,
							 InMemoryOrderLinks);
	  small_printf ("%012X %S\r\n", mod->DllBase, &mod->BaseDllName);
	}

      如果 (h)
	NtClose (h);
    }
  __except (NO_ERROR) {}
  __endtry
}

布尔类型
_cygtls::inside_kernel (CONTEXT *cx, 布尔类型 inside_cygwin)
{
  整数 res;
  MEMORY_BASIC_INFORMATION m;

  如果 (!isinitialized ())
    返回 真;

  memset (&m, 0, 大小 m);
  如果 (!VirtualQuery ((LPCVOID) cx->_CX_instPtr, &m, 大小 m))
    sigproc_printf ("couldn't get memory info, pc %p, %E", cx->_CX_instPtr);

  size_t size = (windows_system_directory_length + 6) * 大小 (WCHAR);
  PWCHAR checkdir = (PWCHAR) alloca (size);
  memset (checkdir, 0, size);

# define h ((HMODULE) m.AllocationBase)
  如果 (!h || m.State != MEM_COMMIT)	/* Be defensive */
    res = 真;
  否则 如果 (h == hntdll)
    res = 真;				/* Calling GetModuleFilename on ntdll.dll
					   can hang */
  否则 如果 (h == cygwin_hmodule && inside_cygwin)
    res = 真;
  否则 如果 (h == user_data->hmodule)
    res = 假;
  否则 如果 (!GetModuleFileNameW (h, checkdir,
				windows_system_directory_length + 6))
    res = 假;
  否则
    {
      /* Skip potential long path prefix. */
      如果 (!wcsncmp (checkdir, L"\\\\?\\", 4))
	checkdir += 4;
      res = wcsncasecmp (windows_system_directory, checkdir,
			 windows_system_directory_length) == 0;
    }
  sigproc_printf ("pc %p, h %p, inside_kernel %d", cx->_CX_instPtr, h, res);
# undef h
  返回 res;
}

/* Temporary (?) function for external callers to get a stack dump */
外部 "C" 空
rywin_stackdump ()
{
  CONTEXT c;
  c.ContextFlags = CONTEXT_FULL;
  RtlCaptureContext (&c);
  cygwin_exception exc ((PUINT_PTR) c._CX_framePtr, &c);
  exc.dumpstack ();
}

静态
整数 exec_prepared_command (PWCHAR command)
{
  如果 (!command)
    返回 0;
  debug_printf ("executing prepared command '%W'", command);

  PWCHAR dbg_end = wcschr (command, L'\0');
  __small_swprintf (dbg_end, L" %u", GetCurrentProcessId ());

  LONG prio = GetThreadPriority (GetCurrentThread ());
  SetThreadPriority (GetCurrentThread (), THREAD_PRIORITY_HIGHEST);
  PROCESS_INFORMATION pi = {NULL, 0, 0, 0};

  STARTUPINFOW si = {0, NULL, NULL, NULL, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		     NULL, NULL, NULL, NULL};
  si.lpReserved = NULL;
  si.lpDesktop = NULL;
  si.dwFlags = 0;
  si.cb = 大小 (si);

  /* FIXME: need to know handles of all running threads to
     suspend_all_threads_except (current_thread_id);
  */

  /* If the tty mutex is owned, we will fail to start any cygwin app
     until the trapped app exits.  However, this will only release any
     the mutex if it is owned by this thread so that may be problematic. */

  lock_ttys::release ();

  /* prevent recursive exception handling */
  PWCHAR rawenv = GetEnvironmentStringsW () ;
  循环 (PWCHAR p = rawenv; *p != L'\0'; p = wcschr (p, L'\0') + 1)
    {
      如果 (wcsncmp (p, L"MSYS=", wcslen (L"MSYS=")) == 0)
	{
	  PWCHAR q = wcsstr (p, L"error_start") ;
	  /* replace 'error_start=...' with '_rror_start=...' */
	  如果 (q)
	    {
	      *q = L'_' ;
	      SetEnvironmentVariableW (L"MSYS", p + wcslen (L"MSYS=")) ;
	    }
	  中断;
	}
    }
  FreeEnvironmentStringsW (rawenv);

  /* timeout from waiting for debugger to attach after 10 seconds */
  ULONGLONG timeout = GetTickCount64() + 10*1000;

  console_printf ("*** starting '%W' for pid %u, tid %u\r\n",
		  command,
		  cygwin_pid (GetCurrentProcessId ()), GetCurrentThreadId ());
  BOOL dbg;
  dbg = CreateProcessW (NULL,
			command,
			NULL,
			NULL,
			FALSE,
			CREATE_NEW_CONSOLE | CREATE_NEW_PROCESS_GROUP,
			NULL,
			NULL,
			&si,
			&pi);

  /* We want to stop here and wait until the error_start process attaches.  But
     we can't wait here for the error_start process to exit, as if it's a
     debugger, it might want to continue this thread.  So we busy wait until a
     debugger attaches, which stops this process, after which it can decide if
     we continue or not.

     Note that this is still racy: if the error_start process does it's work too
     fast, we don't notice that it attached and get stuck here.  So we also
     apply a timeout to ensure we exit eventually.
  */

  *dbg_end = L'\0';
  如果 (!dbg)
    system_printf ("Failed to start, %E");
  否则
    {
      当 (!being_debugged () && GetTickCount64() < timeout)
	Sleep (0);
      Sleep (2000);
    }

  console_printf ("*** continuing pid %u\r\n",
		  cygwin_pid (GetCurrentProcessId ()));

  SetThreadPriority (GetCurrentThread (), prio);
  返回 dbg;
}

外部 "C" 整数
try_to_debug ()
{
  /* If already being debugged, break into the debugger (Note that this function
     can be called from places other than an exception) */
  如果 (being_debugged ())
    {
      外部 空 break_here ();
      break_here ();
      返回 0;
    }

  /* Otherwise, invoke the JIT debugger, if set */
  返回 exec_prepared_command (debugger_command);
}

/* myfault exception handler. */
EXCEPTION_DISPOSITION
exception::myfault (EXCEPTION_RECORD *e, exception_list *frame, CONTEXT *in,
		    PDISPATCHER_CONTEXT dispatch)
{
  PSCOPE_TABLE table = (PSCOPE_TABLE) dispatch->HandlerData;
  RtlUnwindEx (frame,
	       (字符 *) dispatch->ImageBase + table->ScopeRecord[0].JumpTarget,
	       e, 0, in, dispatch->HistoryTable);
  /* NOTREACHED, make gcc happy. */
  返回 ExceptionContinueSearch;
}

/* If another exception occurs while running a signal handler on an alternate
   signal stack, the normal SEH handlers are skipped, because the OS exception
   handling considers the current (alternate) stack "broken".  However, it
   still calls vectored exception handlers.

   TODO: What we do here is to handle only __try/__except blocks in Cygwin.
         "Normal" exceptions will simply exit the process.  Still, better
	 than nothing... */
LONG
myfault_altstack_handler (EXCEPTION_POINTERS *exc)
{
  _cygtls& me = _my_tls;

  如果 (me.andreas)
    {
      CONTEXT *c = exc->ContextRecord;

      /* Unwind the stack manually and call RtlRestoreContext.  This
	 is necessary because RtlUnwindEx checks the stack for validity,
	 which, as outlined above, fails for the alternate stack. */
      当 (c->_CX_stackPtr < me.andreas->frame)
	__unwind_single_frame (c);
      c->_CX_instPtr = me.andreas->ret;
      RtlRestoreContext (c, NULL);
    }
  返回 EXCEPTION_CONTINUE_SEARCH;
}

/* Main exception handler. */
EXCEPTION_DISPOSITION
exception::handle (EXCEPTION_RECORD *e, exception_list *frame, CONTEXT *in,
		   PDISPATCHER_CONTEXT dispatch)
{
  静态 整数 NO_COPY debugging = 0;
  _cygtls& me = _my_tls;

  如果 (debugging && ++debugging < 500000)
    {
      SetThreadPriority (hMainThread, THREAD_PRIORITY_NORMAL);
      返回 ExceptionContinueExecution;
    }

  /* If we're exiting, tell Windows to keep looking for an
     exception handler.  */
  如果 (exit_state || (e->ExceptionFlags & ~EXCEPTION_SOFTWARE_ORIGINATE))
    返回 ExceptionContinueSearch;

  siginfo_t si = {};
  si.si_code = SI_KERNEL;
  /* Coerce win32 value to posix value.  */
  开关 ((NTSTATUS) e->ExceptionCode)
    {
    情况 STATUS_FLOAT_DIVIDE_BY_ZERO:
      si.si_signo = SIGFPE;
      si.si_code = FPE_FLTDIV;
      中断;
    情况 STATUS_FLOAT_DENORMAL_OPERAND:
    情况 STATUS_FLOAT_INVALID_OPERATION:
      si.si_signo = SIGFPE;
      si.si_code = FPE_FLTINV;
      中断;
    情况 STATUS_FLOAT_STACK_CHECK:
      si.si_signo = SIGFPE;
      si.si_code = FPE_FLTSUB;
      中断;
    情况 STATUS_FLOAT_INEXACT_RESULT:
      si.si_signo = SIGFPE;
      si.si_code = FPE_FLTRES;
      中断;
    情况 STATUS_FLOAT_OVERFLOW:
      si.si_signo = SIGFPE;
      si.si_code = FPE_FLTOVF;
      中断;
    情况 STATUS_FLOAT_UNDERFLOW:
      si.si_signo = SIGFPE;
      si.si_code = FPE_FLTUND;
      中断;
    情况 STATUS_INTEGER_DIVIDE_BY_ZERO:
      si.si_signo = SIGFPE;
      si.si_code = FPE_INTDIV;
      中断;
    情况 STATUS_INTEGER_OVERFLOW:
      si.si_signo = SIGFPE;
      si.si_code = FPE_INTOVF;
      中断;

    情况 STATUS_ILLEGAL_INSTRUCTION:
      si.si_signo = SIGILL;
      si.si_code = ILL_ILLOPC;
      中断;

    情况 STATUS_PRIVILEGED_INSTRUCTION:
      si.si_signo = SIGILL;
      si.si_code = ILL_PRVOPC;
      中断;

    情况 STATUS_NONCONTINUABLE_EXCEPTION:
      si.si_signo = SIGILL;
      si.si_code = ILL_ILLADR;
      中断;

    情况 STATUS_TIMEOUT:
      si.si_signo = SIGALRM;
      中断;

    情况 STATUS_GUARD_PAGE_VIOLATION:
      si.si_signo = SIGBUS;
      si.si_code = BUS_OBJERR;
      中断;

    情况 STATUS_DATATYPE_MISALIGNMENT:
      si.si_signo = SIGBUS;
      si.si_code = BUS_ADRALN;
      中断;

    情况 STATUS_ACCESS_VIOLATION:
      开关 (mmap_is_attached_or_noreserve ((空 *)e->ExceptionInformation[1],
					     1))
	{
	情况 MMAP_NORESERVE_COMMITED:
	  返回 ExceptionContinueExecution;
	情况 MMAP_RAISE_SIGBUS:	/* MAP_NORESERVE page, commit failed, or
				   access to mmap page beyond EOF. */
	  si.si_signo = SIGBUS;
	  si.si_code = BUS_OBJERR;
	  中断;
	默认:
	  MEMORY_BASIC_INFORMATION m;
	  VirtualQuery ((PVOID) e->ExceptionInformation[1], &m, 大小 m);
	  si.si_signo = SIGSEGV;
	  si.si_code = m.State == MEM_FREE ? SEGV_MAPERR : SEGV_ACCERR;
	  中断;
	}
      中断;

    情况 STATUS_STACK_OVERFLOW:
      /* If we encounter a stack overflow, and if the thread has no alternate
         stack, don't even try to call a signal handler.  This is in line with
	 Linux behaviour and also makes a lot of sense on Windows. */
      如果 (me.altstack.ss_flags)
	global_sigs[SIGSEGV].sa_handler = SIG_DFL;
      fallthrough;
    情况 STATUS_ARRAY_BOUNDS_EXCEEDED:
    情况 STATUS_IN_PAGE_ERROR:
    情况 STATUS_NO_MEMORY:
    情况 STATUS_INVALID_DISPOSITION:
      si.si_signo = SIGSEGV;
      si.si_code = SEGV_MAPERR;
      中断;

    情况 STATUS_CONTROL_C_EXIT:
      si.si_signo = SIGINT;
      中断;

    情况 STATUS_INVALID_HANDLE:
      /* CloseHandle will throw this exception if it is given an
	 invalid handle.  We don't care about the exception; we just
	 want CloseHandle to return an error.  This can be revisited
	 if gcc ever supports Windows style structured exception
	 handling.  */
      返回 ExceptionContinueExecution;

    情况 STATUS_GCC_THROW:
    情况 STATUS_GCC_UNWIND:
    情况 STATUS_GCC_FORCED:
      /* According to a comment in the GCC function
	 _Unwind_RaiseException(), GCC expects us to continue all the
	 (continuable) GCC exceptions that reach us. */
      返回 ExceptionContinueExecution;

    默认:
      /* If we don't recognize the exception, we have to assume that
	 we are doing structured exception handling, and we let
	 something else handle it.  */
      返回 ExceptionContinueSearch;
    }

  debug_printf ("In cygwin_except_handler exception %y at %p sp %p",
		e->ExceptionCode, in->_CX_instPtr, in->_CX_stackPtr);
  debug_printf ("In cygwin_except_handler signal %d at %p",
		si.si_signo, in->_CX_instPtr);

  PUINT_PTR framep = (PUINT_PTR) in->_CX_framePtr;
  /* Sometimes, when a stack is screwed up, the frame pointer tends to be NULL.
     In that case, base the stacktrace on the stack pointer.  In most cases,
     it allows to generate useful stack trace. */
  如果 (!framep)
    framep = (PUINT_PTR) in->_CX_stackPtr;

  如果 (exit_state >= ES_SIGNAL_EXIT
      && (NTSTATUS) e->ExceptionCode != STATUS_CONTROL_C_EXIT)
    api_fatal ("Exception during process exit");
  否则 如果 (try_to_debug ())
    {
      debugging = 1;
      /* If a JIT debugger just attached, replay the exception for the benefit
	 of that */
      返回 ExceptionContinueExecution;
    }

  cygwin_exception exc (framep, in, e);
  si.si_cyg = (空 *) &exc;
  /* POSIX requires that for SIGSEGV and SIGBUS, si_addr should be set to the
     address of faulting memory reference.  For SIGILL and SIGFPE these should
     be the address of the faulting instruction.  Other signals are apparently
     undefined so we just set those to the faulting instruction too.  */
  si.si_addr = (si.si_signo == SIGSEGV || si.si_signo == SIGBUS)
	       ? (空 *) e->ExceptionInformation[1] : (空 *) in->_CX_instPtr;
  me.incyg = me.incyg + 1;
  sig_send (NULL, si, &me);	/* Signal myself */
  如果 ((NTSTATUS) e->ExceptionCode == STATUS_STACK_OVERFLOW)
    {
      /* If we catched a stack overflow, and if the signal handler didn't exit
	 or longjmp, we're back here and about to continue, supposed to run the
	 offending instruction again.  That works on Linux, but not on Windows.
	 In case of a stack overflow we're not immediately returning to the
	 system exception handler, but to NTDLL::__stkchk.  __stkchk will then
	 terminate the applicaton.  So what we do here is to signal our current
	 process again, but this time with SIG_DFL action.  This creates a
	 stackdump and then exits through our own means. */
      global_sigs[SIGSEGV].sa_handler = SIG_DFL;
      sig_send (NULL, si, &me);
    }
  me.incyg = me.incyg - 1;
  e->ExceptionFlags = 0;
  返回 ExceptionContinueExecution;
}

/* Utilities to call a user supplied exception handler.  */

#define SIG_NONMASKABLE	(SIGTOMASK (SIGKILL) | SIGTOMASK (SIGSTOP))

/* Non-raceable sigsuspend
   Note: This implementation is based on the Single UNIX Specification
   man page.  This indicates that sigsuspend always returns -1 and that
   attempts to block unblockable signals will be silently ignored.
   This is counter to what appears to be documented in some UNIX
   man pages, e.g. Linux.  */
整数
handle_sigsuspend (sigset_t tempmask)
{
  sigset_t oldmask = _my_tls.sigmask;	// Remember for restoration

  set_signal_mask (_my_tls.sigmask, tempmask);
  sigproc_printf ("oldmask %ly, newmask %ly", oldmask, tempmask);

  pthread_testcancel ();
  cygwait (NULL, cw_infinite, cw_cancel | cw_cancel_self | cw_sig_eintr);

  set_sig_errno (EINTR);	// Per POSIX

  /* A signal dispatch function will have been added to our stack and will
     be hit eventually.  Set the old mask to be restored when the signal
     handler returns and indicate its presence by modifying deltamask. */

  _my_tls.deltamask |= SIG_NONMASKABLE;
  _my_tls.oldmask = oldmask;	// Will be restored by signal handler
  返回 -1;
}

外部 DWORD exec_exit;		// Possible exit value for exec

外部 "C" {
静态 空
sig_handle_tty_stop (整数 sig, siginfo_t *, 空 *)
{
  /* Silently ignore attempts to suspend if there is no accommodating
     cygwin parent to deal with this behavior. */
  如果 (!myself->cygstarted)
    InterlockedAnd ((LONG *) &myself->process_state, ~PID_STOPPED);
  否则
    {
      _my_tls.incyg = 1;
      myself->stopsig = sig;
      myself->alert_parent (sig);
      sigproc_printf ("process %d stopped by signal %d", myself->pid, sig);
      /* FIXME! This does nothing to suspend anything other than the main
	 thread. */
      /* Use special cygwait parameter to handle SIGCONT.
         _main_tls.current_sig will be cleared under lock when SIGCONT is
	 detected.  */
      pthread::suspend_all_except_self ();
      DWORD res = cygwait (NULL, cw_infinite, cw_sig_cont);
      pthread::resume_all ();
      开关 (res)
	{
	情况 WAIT_SIGNALED:
	  myself->stopsig = SIGCONT;
	  myself->alert_parent (SIGCONT);
	  中断;
	默认:
	  api_fatal ("WaitSingleObject returned %d", res);
	  中断;
	}
      _my_tls.incyg = 0;
    }
}
} /* end extern "C" */

#ifdef __x86_64__
静态 LONG CALLBACK
singlestep_handler (EXCEPTION_POINTERS *ep)
{
  如果 (_my_tls.suspend_on_exception)
    {
      _my_tls.in_singlestep_handler = 真;
      RtlWakeAddressSingle ((空 *) &_my_tls.in_singlestep_handler);
      当 (_my_tls.suspend_on_exception)
	; /* Don't call yield() to prevent the thread
	     from being suspended in the kernel. */
      如果 (ep->ExceptionRecord->ExceptionCode == (DWORD) STATUS_SINGLE_STEP)
	返回 EXCEPTION_CONTINUE_EXECUTION;
    }
  返回 EXCEPTION_CONTINUE_SEARCH;
}
#endif

布尔类型
_cygtls::interrupt_now (CONTEXT *cx, siginfo_t& si, 空 *handler,
			结构体 sigaction& siga)
{
  布尔类型 interrupted;

  /* Delay the interrupt if we are
     1) somehow inside the DLL
     2) in a Windows DLL.  */
  如果 (incyg || inside_kernel (cx))
    interrupted = 假;
  否则
    {
#ifdef __x86_64__
      /* When the Rip points to an instruction that causes an exception,
	 modifying Rip and calling ResumeThread() may sometimes result in
	 a crash. To prevent this, advance execution by a single instruction
	 by setting the trap flag (TF) before calling ResumeThread(). This
	 will trigger either STATUS_SINGLE_STEP or the exception caused by
	 the instruction that Rip originally pointed to. By suspending the
	 targeted thread within singlestep_handler(), Rip no longer points
	 to the problematic instruction, allowing safe handling of the
	 interrupt.  As a result, Rip can be adjusted appropriately,
	 and the thread can resume execution without unexpected crashes. */
      如果 (!inside_kernel (cx, 真))
	{
	  HANDLE h_veh = AddVectoredExceptionHandler (0, singlestep_handler);
	  cx->EFlags |= 0x100; /* Set TF (setup single step execution) */
	  SetThreadContext (*这个, cx);
	  suspend_on_exception = 真;
	  in_singlestep_handler = 假;
	  布尔类型 bool_false = 假;
	  NTSTATUS status = STATUS_SUCCESS;
	  ResumeThread (*这个);
	  当 (!in_singlestep_handler && NT_SUCCESS (status))
	    {
	      LARGE_INTEGER timeout;
	      timeout.QuadPart = -100000ULL; /* 10ms */
	      status = RtlWaitOnAddress (&in_singlestep_handler, &bool_false,
					 大小 (布尔类型), &timeout);
	      如果 (status == STATUS_TIMEOUT)
		中断;
	    }
	  SuspendThread (*这个);
	  GetThreadContext (*这个, cx);
	  RemoveVectoredExceptionHandler (h_veh);
	  suspend_on_exception = 假;
	  如果 (!NT_SUCCESS (status) || status == STATUS_TIMEOUT)
	    返回 假; /* Not interrupted */
	}
#endif
      DWORD64 &ip = cx->_CX_instPtr;
      push (ip);
      interrupt_setup (si, handler, siga);
      ip = pop ();
      SetThreadContext (*这个, cx); /* Restart the thread in a new location */
      interrupted = 真;
    }
  返回 interrupted;
}

空
_cygtls::interrupt_setup (siginfo_t& si, 空 *handler, 结构体 sigaction& siga)
{
  push ((__tlsstack_t) sigdelayed);
  deltamask = siga.sa_mask & ~SIG_NONMASKABLE;
  sa_flags = siga.sa_flags;
  func = (空 (*) (整数, siginfo_t *, 空 *)) handler;
  如果 (siga.sa_flags & SA_RESETHAND)
    siga.sa_handler = SIG_DFL;
  saved_errno = -1;		// Flag: no errno to save
  如果 (handler == sig_handle_tty_stop)
    {
      myself->stopsig = 0;
      InterlockedOr ((LONG *) &myself->process_state, PID_STOPPED);
    }

  infodata = si;
  /* current_sig should always be last thing set to avoid race */
  这个->current_sig = si.si_signo;

  如果 (incyg)
    set_signal_arrived ();

  如果 (!have_execed && !(myself->exec_sendsig && !ch_spawn.iscygwin ()))
    proc_subproc (PROC_CLEARWAIT, 1);
  sigproc_printf ("armed signal_arrived %p, signal %d",
		  signal_arrived, si.si_signo);
}

外部 "C" 空
set_sig_errno (整数 e)
{
  *_my_tls.errno_addr = e;
  _my_tls.saved_errno = e;
}

整数
sigpacket::setup_handler (空 *handler, 结构体 sigaction& siga, _cygtls *tls)
{
  CONTEXT cx;
  布尔类型 interrupted = 假;

  如果 (tls->current_sig)
    {
      sigproc_printf ("trying to send signal %d but signal %d already armed",
		      si.si_signo, tls->current_sig);
      跳转 out;
    }

  循环 (整数 n = 0; n < CALL_HANDLER_RETRY_OUTER; n++)
    {
      循环 (整数 i = 0; i < CALL_HANDLER_RETRY_INNER; i++)
	{
	  tls->lock ();
	  如果 (tls->incyg)
	    {
	      sigproc_printf ("controlled interrupt. stackptr %p, stack %p, "
			      "stackptr[-1] %p",
			      tls->stackptr, tls->stack, tls->stackptr[-1]);
	      tls->interrupt_setup (si, handler, siga);
	      interrupted = 真;
	      tls->unlock ();
	      跳转 out;
	    }

	  DWORD res;
	  HANDLE hth = (HANDLE) *tls;
	  如果 (!hth)
	    {
	      tls->unlock ();
	      sigproc_printf ("thread handle NULL, not set up yet?");
	    }
	  否则
	    {
	      /* Suspend the thread which will receive the signal.
		 If one of these conditions is not true we loop.
		 If the thread is already suspended (which can occur when a
		 program has called SuspendThread on itself) then just queue
		 the signal. */
	      sigproc_printf ("suspending thread, tls %p, _main_tls %p",
			      tls, _main_tls);
	      res = SuspendThread (hth);
	      /* Just set pending if thread is already suspended */
	      如果 (res)
		{
		  tls->unlock ();
		  ResumeThread (hth);
		  跳转 out;
		}
	      cx.ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER;
	      如果 (!GetThreadContext (hth, &cx))
		sigproc_printf ("couldn't get context of thread, %E");
	      否则
		interrupted = tls->interrupt_now (&cx, si, handler, siga);

	      tls->unlock ();
	      ResumeThread (hth);
	      如果 (interrupted)
		跳转 out;
	    }

	  sigproc_printf ("couldn't interrupt.  trying again.");
	  yield ();
	}
      /* Hit here if we couldn't deliver the signal.  Take a more drastic
	 action before trying again. */
      Sleep (1);
    }

out:
  sigproc_printf ("signal %d %sdelivered", si.si_signo,
		  interrupted ? "" : "not ");
  返回 interrupted;
}

静态 内联 布尔类型
has_visible_window_station ()
{
  HWINSTA station_hdl;
  USEROBJECTFLAGS uof;
  DWORD len;

  /* Check if the process is associated with a visible window station.
     These are processes running on the local desktop as well as processes
     running in terminal server sessions.
     Processes running in a service session not explicitely associated
     with the desktop (using the "Allow service to interact with desktop"
     property) are running in an invisible window station. */
  如果 ((station_hdl = GetProcessWindowStation ())
      && GetUserObjectInformationW (station_hdl, UOI_FLAGS, &uof,
				    大小 uof, &len)
      && (uof.dwFlags & WSF_VISIBLE))
    返回 真;
  返回 假;
}

/* Keyboard interrupt handler.  */
静态 BOOL
ctrl_c_handler (DWORD type)
{
  静态 布尔类型 saw_close;

  /* Remove early or we could overthrow the threadlist in cygheap.
     Deleting this line causes ash to SEGV if CTRL-C is hit repeatedly.
     I am not exactly sure why that is.  Maybe it's just because this
     adds some early serialization to ctrl_c_handler which prevents
     multiple simultaneous calls? */
  _my_tls.remove (INFINITE);

#if 0
  如果 (type == CTRL_C_EVENT || type == CTRL_BREAK_EVENT)
    proc_subproc (PROC_KILLFORKED, 0);
#endif

  /* Return FALSE to prevent an "End task" dialog box from appearing
     for each Cygwin process window that's open when the computer
     is shut down or console window is closed. */

  如果 (type == CTRL_SHUTDOWN_EVENT)
    {
#if 0
      /* Don't send a signal.  Only NT service applications and their child
	 processes will receive this event and the services typically already
	 handle the shutdown action when getting the SERVICE_CONTROL_SHUTDOWN
	 control message. */
      sig_send (NULL, SIGTERM);
#endif
      返回 FALSE;
    }

  如果 (myself->ctty != CTTY_UNINITIALIZED)
    {
      如果 (type == CTRL_CLOSE_EVENT)
	{
	  sig_send (NULL, SIGHUP);
	  saw_close = 真;
	  返回 FALSE;
	}
      如果 (!saw_close && type == CTRL_LOGOFF_EVENT)
	{
	  /* The CTRL_LOGOFF_EVENT is sent when *any* user logs off.
	     The below code sends a SIGHUP only if it is not performing the
	     default activity for SIGHUP.  Note that it is possible for two
	     SIGHUP signals to arrive if a process group leader is exiting
	     too.  Getting this 100% right is saved for a future cygwin mailing
	     list goad.  */
	  如果 (global_sigs[SIGHUP].sa_handler != SIG_DFL)
	    {
	      sig_send (myself, SIGHUP);
	      返回 TRUE;
	    }
	  返回 FALSE;
	}
    }

  如果 (ch_spawn.set_saw_ctrl_c ())
    {
      如果 (myself->process_state & PID_NOTCYGWIN)
	sigExeced = SIGINT;
      返回 TRUE;
    }

  /* We're only the process group leader when we have a valid pinfo structure.
     If we don't have one, then the parent "stub" will handle the signal. */
  如果 (!pinfo (cygwin_pid (GetCurrentProcessId ())))
    返回 TRUE;

  如果 (type == CTRL_C_EVENT && !myself->is_cygwin_inferior_being_debugged ()
      && ::cygheap->ctty && !cygheap->ctty->need_console_handler ())
    /* Ctrl-C is handled in fhandler_console::cons_master_thread(). */
    返回 TRUE;

  tty_min *t = cygwin_shared->tty.get_cttyp ();

  如果 (!t)
    返回 TRUE;

  /* If process group leader is non-cygwin process or not exist,
     send signal to myself. */
  pinfo pi (t->getpgid ());
  如果 ((!pi || (pi->process_state & PID_NOTCYGWIN))
      && (!have_execed || have_execed_cygwin)
      && t->getpgid () == myself->pgid
      && type == CTRL_C_EVENT)
    {
      t->output_stopped = 假;
      sig_send(myself, SIGINT);
    }

  /* Ignore this if we're not the process group leader since it should be
     handled *by* the process group leader. */
  如果 (t && (!have_execed || have_execed_cygwin)
      && t->getpgid () == myself->pid &&
      (GetTickCount64 () - t->last_ctrl_c) >= MIN_CTRL_C_SLOP)
    /* Otherwise we just send a SIGINT to the process group and return TRUE
       (to indicate that we have handled the signal).  At this point, type
       should be a CTRL_C_EVENT or CTRL_BREAK_EVENT. */
    {
      整数 sig = SIGINT;
      /* If intr and quit are both mapped to ^C, send SIGQUIT on ^BREAK */
      如果 (type == CTRL_BREAK_EVENT
	  && t->ti.c_cc[VINTR] == 3 && t->ti.c_cc[VQUIT] == 3)
	sig = SIGQUIT;
      t->last_ctrl_c = GetTickCount64 ();
      t->kill_pgrp (sig);
      t->output_stopped = 假;
      t->last_ctrl_c = GetTickCount64 ();
      返回 TRUE;
    }

  返回 TRUE;
}

/* Function used by low level sig wrappers. */
外部 "C" 空
set_process_mask (sigset_t newmask)
{
  set_signal_mask (_my_tls.sigmask, newmask);
}

外部 "C" 整数
sighold (整数 sig)
{
  /* check that sig is in right range */
  如果 (sig < 0 || sig >= _NSIG)
    {
      set_errno (EINVAL);
      syscall_printf ("signal %d out of range", sig);
      返回 -1;
    }
  sigset_t mask = _my_tls.sigmask;
  sigaddset (&mask, sig);
  set_signal_mask (_my_tls.sigmask, mask);
  返回 0;
}

外部 "C" 整数
sigrelse (整数 sig)
{
  /* check that sig is in right range */
  如果 (sig < 0 || sig >= _NSIG)
    {
      set_errno (EINVAL);
      syscall_printf ("signal %d out of range", sig);
      返回 -1;
    }
  sigset_t mask = _my_tls.sigmask;
  sigdelset (&mask, sig);
  set_signal_mask (_my_tls.sigmask, mask);
  返回 0;
}

外部 "C" _sig_func_ptr
sigset (整数 sig, _sig_func_ptr func)
{
  sig_dispatch_pending ();
  _sig_func_ptr prev;

  /* check that sig is in right range */
  如果 (sig < 0 || sig >= _NSIG || sig == SIGKILL || sig == SIGSTOP)
    {
      set_errno (EINVAL);
      syscall_printf ("SIG_ERR = sigset (%d, %p)", sig, func);
      返回 (_sig_func_ptr) SIG_ERR;
    }

  sigset_t mask = _my_tls.sigmask;
  /* If sig was in the signal mask return SIG_HOLD, otherwise return the
     previous disposition. */
  如果 (sigismember (&mask, sig))
    prev = SIG_HOLD;
  否则
    prev = global_sigs[sig].sa_handler;
  /* If func is SIG_HOLD, add sig to the signal mask, otherwise set the
     disposition to func and remove sig from the signal mask. */
  如果 (func == SIG_HOLD)
    sigaddset (&mask, sig);
  否则
    {
      /* No error checking.  The test which could return SIG_ERR has already
	 been made above. */
      signal (sig, func);
      sigdelset (&mask, sig);
    }
  set_signal_mask (_my_tls.sigmask, mask);
  返回 prev;
}

外部 "C" 整数
sigignore (整数 sig)
{
  返回 sigset (sig, SIG_IGN) == SIG_ERR ? -1 : 0;
}

/* Update the signal mask for this process and return the old mask.
   Called from call_signal_handler */
外部 "C" sigset_t
set_process_mask_delta ()
{
  sigset_t newmask, oldmask;

  如果 (_my_tls.deltamask & SIG_NONMASKABLE)
    oldmask = _my_tls.oldmask; /* from handle_sigsuspend */
  否则
    oldmask = _my_tls.sigmask;
  newmask = (oldmask | _my_tls.deltamask) & ~SIG_NONMASKABLE;
  _my_tls.deltamask = 0;
  sigproc_printf ("oldmask %lx, newmask %lx, deltamask %lx", oldmask, newmask,
		  _my_tls.deltamask);
  _my_tls.sigmask = newmask;
  返回 oldmask;
}

/* Set the signal mask for this process.
   Note that some signals are unmaskable, as in UNIX.  */

空
set_signal_mask (sigset_t& setmask, sigset_t newmask)
{
  newmask &= ~SIG_NONMASKABLE;
  sigset_t mask_bits = setmask & ~newmask;
  sigproc_printf ("setmask %lx, newmask %lx, mask_bits %lx", setmask, newmask,
		  mask_bits);
  setmask = newmask;
  如果 (mask_bits)
    sig_dispatch_pending (真);
}


DWORD
dumpstack_overflow_wrapper (PVOID arg)
{
  cygwin_exception *exc = (cygwin_exception *) arg;
  SetThreadName (GetCurrentThreadId (), "__dumpstack_overflow");
  exc->dumpstack ();
  返回 0;
}

/* Exit due to a signal.  Should only be called from the signal thread.  */
外部 "C" {
静态 空
signal_exit (整数 sig, siginfo_t *si, 空 *)
{
  debug_printf ("exiting due to signal %d", sig);
  exit_state = ES_SIGNAL_EXIT;

    开关 (sig)
      {
      情况 SIGABRT:
      情况 SIGBUS:
      情况 SIGFPE:
      情况 SIGILL:
      情况 SIGQUIT:
      情况 SIGSEGV:
      情况 SIGSYS:
      情况 SIGTRAP:
      情况 SIGXCPU:
      情况 SIGXFSZ:
	如果 (try_to_debug ())
	  中断;

	如果 (cygheap->rlim_core == 0Ul)
	  中断;

	sig |= __WCOREFLAG; /* Set flag in exit status to show that we've "dumped core" */

	/* If core dump size is >1MB, try to invoke dumper to write a
	   .core file */
	如果 (cygheap->rlim_core > 1024*1024)
	  {
	    如果 (exec_prepared_command (dumper_command))
	      中断;
	    /* If that failed, fall-through to... */
	  }

	/* Otherwise write a .stackdump */
	如果 (si->si_code != SI_USER && si->si_cyg)
	  {
	    cygwin_exception *exc = (cygwin_exception *) si->si_cyg;
	    如果 ((NTSTATUS) exc->exception_record ()->ExceptionCode
		== STATUS_STACK_OVERFLOW)
	      {
		/* We're handling a stack overflow so we're running low
		   on stack (surprise!)  The dumpstack method needs lots
		   of stack for buffers.  So what we do here is to run
		   dumpstack in another thread with its own stack. */
		HANDLE thread = CreateThread (&sec_none_nih, 0,
					      dumpstack_overflow_wrapper,
					      exc, 0, NULL);
		如果 (thread)
		  {
		    WaitForSingleObject (thread, INFINITE);
		    CloseHandle (thread);
		  }
	      }
	    否则
	      ((cygwin_exception *) si->si_cyg)->dumpstack ();
	  }
	否则
	  {
	    CONTEXT c;
	    c.ContextFlags = CONTEXT_FULL;
	    RtlCaptureContext (&c);
	    cygwin_exception exc ((PUINT_PTR) __builtin_frame_address (0), &c);
	    exc.dumpstack ();
	  }
	中断;
      }

  lock_process until_exit (真);

  如果 (have_execed || exit_state > ES_PROCESS_LOCKED)
    {
      debug_printf ("recursive exit?");
      myself.exit (sig);
    }

  /* Starve other threads in a vain attempt to stop them from doing something
     stupid. */
  SetThreadPriority (GetCurrentThread (), THREAD_PRIORITY_TIME_CRITICAL);

  sigproc_printf ("about to call do_exit (%x)", sig);
  do_exit (sig);
}
} /* extern "C" */

/* As above, but before exiting due to api_fatal */
外部 "C"
空
api_fatal_debug ()
{
  如果 (try_to_debug ())
    返回;

  如果 (cygheap->rlim_core == 0Ul)
    返回;

  如果 (cygheap->rlim_core > 1024*1024)
    如果 (exec_prepared_command (dumper_command))
      返回;

  rywin_stackdump();
}

/* Attempt to carefully handle SIGCONT when we are stopped. */
空
_cygtls::handle_SIGCONT ()
{
  如果 (NOTSTATE (myself, PID_STOPPED))
    返回;

  lock ();
  current_sig = SIGCONT;
  set_signal_arrived (); /* alert sig_handle_tty_stop */
  unlock ();

  /* Make sure that SIGCONT has been recognized before exiting the loop. */
  当 (current_sig == SIGCONT)
    yield ();

  myself->stopsig = 0;
  InterlockedAnd ((LONG *) &myself->process_state, ~PID_STOPPED);
}

内联 静态 布尔类型
is_stop_or_cont (整数 sig)
{
  开关 (sig)
    {
    情况 SIGSTOP:
    情况 SIGTSTP:
    情况 SIGTTIN:
    情况 SIGTTOU:
    情况 SIGCONT:
      返回 真;
    默认:
      中断;
    }
  返回 假;
}

整数
sigpacket::process ()
{
  整数 rc = 1;
  布尔类型 issig_wait = 假;
  结构体 sigaction& thissig = global_sigs[si.si_signo];
  空 *handler = have_execed ? NULL : (空 *) thissig.sa_handler;

  threadlist_t *tl_entry = NULL;
  _cygtls *tls = NULL;

  /* Don't try to send signals if we're just starting up since signal masks
     may not be available.  */
  如果 (!cygwin_finished_initializing || exit_state > ES_EXIT_STARTING)
    {
      rc = -1;
      跳转 done;
    }

  sigproc_printf ("signal %d processing", si.si_signo);

  myself->rusage_self.ru_nsignals++;

  如果 (si.si_signo == SIGCONT)
    {
      /* Carefully tell sig_handle_tty_stop to wake up.
	 Make sure that any pending signal is handled before trying to
	 send a new one. */
      如果 (_main_tls->current_sig)
	{
	  rc = -1;
	  跳转 done;
	}
      _main_tls->handle_SIGCONT ();
    }

  /* SIGKILL is special.  It always goes through.  */
  如果 (si.si_signo == SIGKILL)
    {
      tl_entry = cygheap->find_tls (_main_tls);
      tls = _main_tls;
    }
  否则 如果 (ISSTATE (myself, PID_STOPPED))
    {
      如果 (si.si_signo == SIGSTOP)
	rc = 1;		/* Ignore (discard) SIGSTOP */
      否则
	rc = -1;	/* Don't send signals when stopped */
      跳转 done;
    }
  否则 如果 (!sigtls)
    {
      tl_entry = cygheap->find_tls (si.si_signo, issig_wait);
      如果 (tl_entry)
	{
	  tls = tl_entry->thread;
	  sigproc_printf ("using tls %p", tls);
	}
    }
  否则
    {
      tl_entry = cygheap->find_tls (sigtls);
      如果 (tl_entry)
	{
	  tls = tl_entry->thread;
	  tl_entry->thread->lock ();
	  如果 (sigismember (&tls->sigwait_mask, si.si_signo))
	    issig_wait = 真;
	  否则 如果 (!sigismember (&tls->sigmask, si.si_signo)
		   && !sigismember (&tls->deltamask, si.si_signo))
	    issig_wait = 假;
	  否则
	    tls = NULL;
	  tl_entry->thread->unlock ();
	}
    }

  /* !tls means no threads available to catch a signal. */
  如果 (!tls)
    {
      sigproc_printf ("signal %d blocked", si.si_signo);
      rc = -1;
      跳转 done;
    }

  /* Do stuff for gdb */
  如果 ((HANDLE) *tls)
    tls->signal_debugger (si);

  tls->lock ();
  如果 (issig_wait && tls->sigwait_mask != 0)
    {
      tls->sigwait_mask = 0;
      tls->unlock ();
      跳转 dosig;
    }
  tls->unlock ();

  如果 (handler == SIG_IGN)
    {
      如果 (si.si_code == SI_TIMER)
	((timer_tracker *) si.si_tid)->disarm_overrun_event ();
      sigproc_printf ("signal %d ignored", si.si_signo);
      跳转 done;
    }

  如果 (si.si_signo == SIGKILL)
    跳转 exit_sig;
  如果 (si.si_signo == SIGSTOP)
    跳转 stop;

  如果 (handler == (空 *) SIG_DFL)
    {
      如果 (si.si_signo == SIGCHLD || si.si_signo == SIGIO
	  || si.si_signo == SIGCONT || si.si_signo == SIGWINCH
	  || si.si_signo == SIGURG)
	{
	  如果 (si.si_code == SI_TIMER)
	    ((timer_tracker *) si.si_tid)->disarm_overrun_event ();
	  sigproc_printf ("signal %d default is currently ignore", si.si_signo);
	  跳转 done;
	}

      如果 (si.si_signo == SIGTSTP || si.si_signo == SIGTTIN
	  || si.si_signo == SIGTTOU)
	跳转 stop;

      跳转 exit_sig;
    }

  如果 (handler == (空 *) SIG_ERR)
    跳转 exit_sig;

  跳转 dosig;

stop:
  如果 (tls != _main_tls)
    {
      cygheap->unlock_tls (tl_entry);
      tl_entry = cygheap->find_tls (_main_tls);
      tls = _main_tls;
    }
  handler = (空 *) sig_handle_tty_stop;
  thissig = global_sigs[SIGSTOP];
  跳转 dosig;

exit_sig:
  handler = (空 *) signal_exit;
  thissig.sa_flags |= SA_SIGINFO;
  /* Don't run signal_exit on alternate stack. */
  thissig.sa_flags &= ~SA_ONSTACK;

dosig:
  如果 (have_execed && (ch_spawn.iscygwin () || !is_stop_or_cont (si.si_signo)))
    {
      开关 (si.si_signo)
        {
        情况 SIGUSR1:
        情况 SIGUSR2:
        情况 SIGCONT:
        情况 SIGSTOP:
        情况 SIGTSTP:
        情况 SIGTTIN:
        情况 SIGTTOU:
          system_printf ("Suppressing signal %d to win32 process (pid %u)",
              (整数)si.si_signo, (无符号 整数)GetProcessId(ch_spawn));
          跳转 done;
        默认:
          sigproc_printf ("terminating captive process");
          如果 (::cygheap->ctty)
	    ::cygheap->ctty->cleanup_before_exit ();
          rc = exit_process_tree (ch_spawn, 128 + (sigExeced = si.si_signo));
          跳转 done;
        }
    }
  /* Dispatch to the appropriate function. */
  sigproc_printf ("signal %d, signal handler %p", si.si_signo, handler);
  rc = setup_handler (handler, thissig, tls);

done:
  cygheap->unlock_tls (tl_entry);
  sigproc_printf ("returning %d", rc);
  返回 rc;

}

静态 空
altstack_wrapper (整数 sig, siginfo_t *siginfo, ucontext_t *sigctx,
		  空 (*handler) (整数, siginfo_t *, 空 *))
{
  siginfo_t si = *siginfo;
  ULONG guard_size = 0;
  DWORD old_prot = (DWORD) -1;
  PTEB teb = NtCurrentTeb ();
  PVOID old_limit = NULL;

  /* Check if we're just handling a stack overflow.  If so... */
  如果 (sig == SIGSEGV && si.si_cyg
      && ((cygwin_exception *) si.si_cyg)->exception_record ()->ExceptionCode
	  == (DWORD) STATUS_STACK_OVERFLOW)
    {
      /* ...restore guard pages in original stack as if MSVCRT::_resetstkovlw
	 has been called.

	 Compute size of guard pages.  If SetThreadStackGuarantee returns 0,
	 use the default guard page size. */
      SetThreadStackGuarantee (&guard_size);
      如果 (!guard_size)
	guard_size = wincap.def_guard_page_size ();
      否则
	guard_size += wincap.page_size ();
      old_limit = teb->Tib.StackLimit;
      /* Amazing but true: This VirtualProtect call automatically fixes the
	 value of teb->Tib.StackLimit on some systems.*/
      如果 (VirtualProtect (teb->Tib.StackLimit, guard_size,
			  PAGE_READWRITE | PAGE_GUARD, &old_prot)
	  && old_limit == teb->Tib.StackLimit)
	teb->Tib.StackLimit = (caddr_t) old_limit + guard_size;
    }
  handler (sig, &si, sigctx);
  如果 (old_prot != (DWORD) -1)
    {
      /* Typically the handler would exit or at least perform a siglongjmp
	 trying to overcome a SEGV condition.  However, if we return from a
	 segv handler after a stack overflow, we're dead.  While on Linux the
	 process returns to the offending code and thus the handler is called
	 ad infinitum, on Windows the NTDLL::__stkchk function will simply kill
	 the process.  So what we do here is to remove the guard pages again so
	 we can return to exception::handle.  exception::handle will then call
	 sig_send again, this time with SIG_DFL action, so at least we get a
	 stackdump. */
      如果 (VirtualProtect ((caddr_t) teb->Tib.StackLimit - guard_size,
			  guard_size, old_prot, &old_prot))
	teb->Tib.StackLimit = old_limit;
    }
}

整数
_cygtls::call_signal_handler ()
{
  ucontext_t context1 = context;

  整数 this_sa_flags = SA_RESTART;
  当 (1)
    {
      lock ();
      如果 (!current_sig || exit_state > ES_EXIT_STARTING)
	{
	  unlock ();
	  中断;
	}

      /* Pop the stack if the next "return address" is sigdelayed, since
	 this function is doing what sigdelayed would have done anyway. */
      如果 (retaddr () == (__tlsstack_t) sigdelayed)
	pop ();

      debug_only_printf ("dealing with signal %d", current_sig);
      this_sa_flags = sa_flags;

      sigset_t this_oldmask = set_process_mask_delta ();

      如果 (infodata.si_code == SI_TIMER)
	{
	  timer_tracker *tt = (timer_tracker *)
			      infodata.si_tid;
	  infodata.si_overrun = tt->disarm_overrun_event ();
	}

      /* Save information locally on stack to pass to handler. */
      整数 thissig = current_sig;
      siginfo_t thissi = infodata;
      空 (*thisfunc) (整数, siginfo_t *, 空 *) = func;

      ucontext_t *thiscontext = NULL;

      /* Only make a context for SA_SIGINFO handlers */
      如果 (this_sa_flags & SA_SIGINFO)
	{
	  context1.uc_link = 0;
	  context1.uc_flags = 0;
	  如果 (thissi.si_cyg)
	    memcpy (&context1.uc_mcontext,
		    ((cygwin_exception *) thissi.si_cyg)->context (),
		    大小 (CONTEXT));
	  否则
	    {
	      /* Software-generated signal.  We're fetching the current
		 context, unwind to the caller and in case we're called
		 from sigdelayed, fix the instruction pointer accordingly. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
	      RtlCaptureContext ((PCONTEXT) &context1.uc_mcontext);
#pragma GCC diagnostic pop
	      __unwind_single_frame ((PCONTEXT) &context1.uc_mcontext);
	      如果 (stackptr > stack)
		{
#ifdef __x86_64__
		  context1.uc_mcontext.rip = retaddr ();
#else
#error unimplemented for this target
#endif
		}
	    }

	  如果 (this_sa_flags & SA_ONSTACK
	      && !_my_tls.altstack.ss_flags
	      && _my_tls.altstack.ss_sp)
	    {
	      context1.uc_stack = _my_tls.altstack;
	      context1.uc_stack.ss_flags = SS_ONSTACK;
	    }
	  否则
	    {
	      context1.uc_stack.ss_sp = NtCurrentTeb ()->Tib.StackBase;
	      context1.uc_stack.ss_flags = 0;
	      如果 (!NtCurrentTeb ()->DeallocationStack)
		context1.uc_stack.ss_size
		  = (uintptr_t) NtCurrentTeb ()->Tib.StackLimit
		    - (uintptr_t) NtCurrentTeb ()->Tib.StackBase;
	      否则
		context1.uc_stack.ss_size
		  = (uintptr_t) NtCurrentTeb ()->DeallocationStack
		    - (uintptr_t) NtCurrentTeb ()->Tib.StackBase;
	    }
	  context1.uc_sigmask = context1.uc_mcontext.oldmask = this_oldmask;

	  context1.uc_mcontext.cr2 = (thissi.si_signo == SIGSEGV
				      || thissi.si_signo == SIGBUS)
				     ? (uintptr_t) thissi.si_addr : 0;

	  thiscontext = &context1;
	}

      整数 this_errno = saved_errno;
      reset_signal_arrived ();
      无符号 incyg_orig = incyg;
      incyg = 0;
      current_sig = 0;	/* Flag that we can accept another signal */

      /* We have to fetch the original return address from the signal stack
        prior to calling the signal handler.  This avoids filling up the
        signal stack if the signal handler longjumps (longjmp/setcontext). */
      __tlsstack_t orig_retaddr = pop ();
      __tlsstack_t *orig_stackptr = stackptr;
      unlock ();	/* unlock signal stack */

      /* Alternate signal stack requested for this signal and alternate signal
	 stack set up for this thread? */
      如果 (this_sa_flags & SA_ONSTACK
	  && !_my_tls.altstack.ss_flags
	  && _my_tls.altstack.ss_sp)
	{
	  /* Yes, use alternate signal stack.

	    NOTE:

	    We DO NOT change the TEB's stack addresses and we DO NOT move the
	    _cygtls area to the alternate stack.  This seems to work fine,
	    but there may be Windows functions not working correctly under
	    these circumstances.

	    On the other hand, if a Windows function crashed and we're handling
	    this here, moving the TEB stack addresses may be fatal.

	    If the current code does not work as expected in the "usual"
	    POSIX circumstances, this problem must be revisited. */

	  /* Compute new stackbase.  We start from the high address, aligned
	     to 16 byte. */
	  uintptr_t new_sp = ((uintptr_t) _my_tls.altstack.ss_sp
			      + _my_tls.altstack.ss_size) & ~0xf;
	  /* Copy context1 to the alternate signal stack area, because the
	     context1 allocated in the normal stack area is not accessible
	     from the signal handler that uses alternate signal stack. */
	  thiscontext = (ucontext_t *) ((new_sp - 大小 (ucontext_t)) & ~0xf);
	  memcpy (thiscontext, &context1, 大小 (ucontext_t));
	  new_sp = (uintptr_t) thiscontext;

	  /* In assembler: Save regs on new stack, move to alternate stack,
	     call thisfunc, revert stack regs. */
#ifdef __x86_64__
	  /* Clobbered regs: rcx, rdx, r8, r9, r10, r11, rbp, rsp */
	  __asm__ ("\n\
		   movq  %[NEW_SP], %%rax  # Load alt stack into rax	\n\
		   subq  $0x60, %%rax      # Make room on alt stack	\n\
					   # for clobbered regs and	\n\
					   # required shadow space	\n\
		   movq  %%rcx, 0x20(%%rax)# Save clobbered regs	\n\
		   movq  %%rdx, 0x28(%%rax)				\n\
		   movq  %%r8,  0x30(%%rax)				\n\
		   movq  %%r9,  0x38(%%rax)				\n\
		   movq  %%r10, 0x40(%%rax)				\n\
		   movq  %%r11, 0x48(%%rax)				\n\
		   movq  %%rbp, 0x50(%%rax)				\n\
		   movq  %%rsp, 0x58(%%rax)				\n\
		   movl  %[SIG], %%ecx     # thissig to 1st arg reg	\n\
		   leaq  %[SI], %%rdx      # &thissi to 2nd arg reg	\n\
		   movq  %[CTX], %%r8      # thiscontext to 3rd arg reg	\n\
		   movq  %[FUNC], %%r9     # thisfunc to r9		\n\
		   leaq  %[WRAPPER], %%r10 # wrapper address to r10	\n\
		   movq  %%rax, %%rsp      # Move alt stack into rsp	\n\
		   call  *%%r10            # Call wrapper		\n\
		   movq  %%rsp, %%rax      # Restore clobbered regs	\n\
		   movq  0x58(%%rax), %%rsp				\n\
		   movq  0x50(%%rax), %%rbp				\n\
		   movq  0x48(%%rax), %%r11				\n\
		   movq  0x40(%%rax), %%r10				\n\
		   movq  0x38(%%rax), %%r9				\n\
		   movq  0x30(%%rax), %%r8				\n\
		   movq  0x28(%%rax), %%rdx				\n\
		   movq  0x20(%%rax), %%rcx				\n"
		   : : [NEW_SP]	"o" (new_sp),
		       [SIG]	"o" (thissig),
		       [SI]	"o" (thissi),
		       [CTX]	"o" (thiscontext),
		       [FUNC]	"o" (thisfunc),
		       [WRAPPER] "o" (altstack_wrapper)
		   : "memory");
#else
#error unimplemented for this target
#endif
	  memcpy (&context1, thiscontext, 大小 (ucontext_t));
	}
      否则
	/* No alternate signal stack requested or available, just call
	   signal handler. */
	thisfunc (thissig, &thissi, thiscontext);

      lock ();
      开关 (stackptr - orig_stackptr)
	{
	情况 2:	/* sigdelayed + added retaddr, pop sigdelayed */
	  pop ();
	  fallthrough;
	情况 1:	/* added retaddr */
	  {
	    __tlsstack_t added_retaddr = pop();
	    push (orig_retaddr);
	    push (added_retaddr);
	  }
	  中断;
	情况 0:
	  push (orig_retaddr);
	  中断;
	默认:
	  api_fatal ("Signal stack corrupted (%D)?", stackptr - orig_stackptr);
	}
      unlock ();

      incyg = incyg_orig;

      set_signal_mask (_my_tls.sigmask, (this_sa_flags & SA_SIGINFO)
					? context1.uc_sigmask : this_oldmask);
      如果 (this_errno >= 0)
	set_errno (this_errno);
    }
  context = context1;

  /* FIXME: Since 2011 this return statement always returned 1 (meaning
     SA_RESTART is effective) if the thread we're running in is not the
     main thread.  We're disabling this check to enable EINTR behaviour
     on system calls not running in the main thread.  It's not quite clear
     if that has undesired side-effects, therefore this comment. */
  返回 this_sa_flags & SA_RESTART;
}

空
_cygtls::signal_debugger (siginfo_t& si)
{
  HANDLE th;
  /* If si.si_cyg is set then the signal was already sent to the debugger. */
  如果 (isinitialized () && !si.si_cyg && (th = (HANDLE) *这个)
      && being_debugged () && SuspendThread (th) >= 0)
    {
      CONTEXT c;
      c.ContextFlags = CONTEXT_FULL;
      如果 (GetThreadContext (th, &c))
	{
	  如果 (incyg)
	    c._CX_instPtr = retaddr ();
	  memcpy (&context.uc_mcontext, &c, 大小 (CONTEXT));
	  /* Enough space for 64 bit addresses */
	  字符 sigmsg[2 * 大小 (_CYGWIN_SIGNAL_STRING
				  " ffffffff ffffffffffffffff")];
	  __small_sprintf (sigmsg, _CYGWIN_SIGNAL_STRING " %d %y %p",
			   si.si_signo, thread_id, &context.uc_mcontext);
	  OutputDebugString (sigmsg);
	}
      ResumeThread (th);
    }
}

外部 "C" 整数
setcontext (常量 ucontext_t *ucp)
{
  PCONTEXT ctx = (PCONTEXT) &ucp->uc_mcontext;
  set_signal_mask (_my_tls.sigmask, ucp->uc_sigmask);
  RtlRestoreContext (ctx, NULL);
  /* If we got here, something was wrong. */
  set_errno (EINVAL);
  返回 -1;
}

外部 "C" 整数
getcontext (ucontext_t *ucp)
{
  PCONTEXT ctx = (PCONTEXT) &ucp->uc_mcontext;
  RtlCaptureContext (ctx);
  __unwind_single_frame (ctx);
  /* Successful getcontext is supposed to return 0.  If we don't set the
     return register to 0 here, there's a chance that code like this:

       if (getcontext (&ctx) != 0)

     assumes that getcontext failed after calling setcontext (&ctx). */
  ucp->uc_mcontext._MC_retReg = 0;
  ucp->uc_sigmask = ucp->uc_mcontext.oldmask = _my_tls.sigmask;
  /* Do not touch any other member of ucontext_t. */
  返回 0;
}

外部 "C" 整数
swapcontext (ucontext_t *oucp, 常量 ucontext_t *ucp)
{
  PCONTEXT ctx = (PCONTEXT) &oucp->uc_mcontext;
  ctx->ContextFlags = CONTEXT_FULL;
  RtlCaptureContext (ctx);
  __unwind_single_frame (ctx);
  /* See comment in getcontext. */
  oucp->uc_mcontext._MC_retReg = 0;
  oucp->uc_sigmask = oucp->uc_mcontext.oldmask = _my_tls.sigmask;
  返回 setcontext (ucp);
}

/* Trampoline function to set the context to uc_link.  The pointer to the
   address of uc_link is stored in a callee-saved register, referenced by
   _MC_uclinkReg from the C code.  If uc_link is NULL, call exit. */
#ifdef __x86_64__
/* _MC_uclinkReg == %rbx */
__asm__ ("				\n\
	.global	__cont_link_context	\n\
	.seh_proc __cont_link_context	\n\
__cont_link_context:			\n\
	.seh_endprologue		\n\
	movq	%rbx, %rsp		\n\
	movq	(%rsp), %rcx		\n\
	# align stack and subtract shadow space	\n\
	andq	$~0xf, %rsp		\n\
	subq	$0x20, %rsp		\n\
	testq	%rcx, %rcx		\n\
	je	1f			\n\
	call	setcontext		\n\
	movq	$0xff, %rcx		\n\
1:					\n\
	call	cygwin_exit		\n\
	nop				\n\
	.seh_endproc			\n\
	");

#else
#error unimplemented for this target
#endif

/* makecontext is modelled after GLibc's makecontext.  The stack from uc_stack
   is prepared so that it starts with a pointer to the linked context uc_link,
   followed by the arguments to func, and finally at the bottom the "return"
   address set to __cont_link_context.  In the ucp context, rbx/ebx is set to
   point to the stack address where the pointer to uc_link is stored.  The
   requirement to make this work is that rbx/ebx are callee-saved registers
   per the ABI.  If any function is called which doesn't follow the ABI
   conventions, e.g. assembler code, this method will break.  But that's ok. */
外部 "C" 空
makecontext (ucontext_t *ucp, 空 (*func) (空), 整数 argc, ...)
{
  外部 空 __cont_link_context (空);
  uintptr_t *sp;
  va_list ap;

  /* Initialize sp to the top of the stack. */
  sp = (uintptr_t *) ((uintptr_t) ucp->uc_stack.ss_sp + ucp->uc_stack.ss_size);
  /* Subtract slots required for arguments and the pointer to uc_link. */
  sp -= (argc + 1);
  /* Align. */
  sp = (uintptr_t *) ((uintptr_t) sp & ~0xf);
  /* Subtract one slot for setting the return address. */
  --sp;
  /* Set return address to the trampolin function __cont_link_context. */
  sp[0] = (uintptr_t) __cont_link_context;
  /* Fetch arguments and store them on the stack.

     x86_64:

     - Store first four args in the AMD64 ABI arg registers.

     - Note that the stack is not short by these four register args.  The
       reason is the shadow space for these regs required by the AMD64 ABI.

     - The definition of makecontext only allows for "int" sized arguments to
       func, 32 bit, likely for historical reasons.  However, the argument
       slots on x86_64 are 64 bit anyway, so we can fetch and store the args
       as 64 bit values, and func can request 64 bit args without violating
       the definition.  This potentially allows porting 32 bit applications
       providing pointer values to func without additional porting effort. */
  va_start (ap, argc);
  循环 (整数 i = 0; i < argc; ++i)
#ifdef __x86_64__
    开关 (i)
      {
      情况 0:
	ucp->uc_mcontext.rcx = va_arg (ap, uintptr_t);
	中断;
      情况 1:
	ucp->uc_mcontext.rdx = va_arg (ap, uintptr_t);
	中断;
      情况 2:
	ucp->uc_mcontext.r8 = va_arg (ap, uintptr_t);
	中断;
      情况 3:
	ucp->uc_mcontext.r9 = va_arg (ap, uintptr_t);
	中断;
      默认:
	sp[i + 1] = va_arg (ap, uintptr_t);
	中断;
      }
#else
#error unimplemented for this target
#endif
  va_end (ap);
  /* Store pointer to uc_link at the top of the stack. */
  sp[argc + 1] = (uintptr_t) ucp->uc_link;
  /* Last but not least set the register in the context at ucp so that a
     subsequent setcontext or swapcontext picks up the right values:
     - Set instruction pointer to the target function.
     - Set stack pointer to the just computed stack pointer value.
     - Set Cygwin-specific uclink register to the address of the pointer
       to uc_link. */
  ucp->uc_mcontext._MC_instPtr = (uint64_t) func;
  ucp->uc_mcontext._MC_stackPtr = (uint64_t) sp;
  ucp->uc_mcontext._MC_uclinkReg = (uint64_t) (sp + argc + 1);
}
