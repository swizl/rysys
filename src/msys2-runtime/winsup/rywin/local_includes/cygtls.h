/* cygtls.h

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#pragma once

#include <signal.h>
#include <pwd.h>
#include <grp.h>
#include <time.h>
#define _NOMNTENT_FUNCS
#include <mntent.h>
#undef _NOMNTENT_FUNCS
#include <setjmp.h>
#include <ucontext.h>

#define CYGTLS_INITIALIZED 0xc763173f

#ifndef CYG_MAX_PATH
# define CYG_MAX_PATH 260
#endif

#ifndef UNLEN
# define UNLEN 256
#endif

/* Room for two full frames including an extra sigdelayed, plus an
   empty slot so stackptr never grows beyond the stack. */
#define TLS_STACK_SIZE 5

#include "cygthread.h"

#define TP_NUM_C_BUFS 50
#define TP_NUM_W_BUFS 50

#ifdef CYGTLS_HANDLE
#include "thread.h"
#endif

#pragma pack(push,8)

/* Defined here to support auto rebuild of tlsoffsets.h. */
类 tls_pathbuf
{
  /* Make sure that c_cnt and w_cnt are always the first two members of this
     class, and never change the size (32 bit), unless you also change the
     mov statements in sigbe! */
  联合体
    {
      结构体
	{
	  uint32_t c_cnt;
	  uint32_t w_cnt;
	};
      uint64_t _counters;
    };
  HANDLE tls_heap;
  字符  *c_buf[TP_NUM_C_BUFS];
  WCHAR *w_buf[TP_NUM_W_BUFS];

公开:
  空 clear () { memset (这个, 0, 大小 *这个); }
  空 create ();
  空 destroy ();
  友元 类 tmp_pathbuf;
  友元 类 san;
};

类 unionent
{
公开:
  字符 *name;
  字符 **list;
  短整型 port_proto_addrtype;
  短整型 h_len;
  联合体
  {
    字符 *s_proto;
    字符 **h_addr_list;
  };
  枚举 struct_type
  {
    t_hostent, t_protoent, t_servent
  };
};

结构体 _local_storage
{
  /* passwd.cc */
  字符 pass[_PASSWORD_LEN];

  /* dlfcn.cc */
  整数 dl_error;
  字符 dl_buffer[256];

  /* mount.cc */
  结构体 mntent mntbuf;
  整数 iteration;
  类 dos_drive_mappings *drivemappings;
  字符 mnt_type[80];
  字符 mnt_opts[80];
  字符 mnt_fsname[CYG_MAX_PATH];
  字符 mnt_dir[CYG_MAX_PATH];

  /* select.cc */
  结构体 {
    HANDLE  sockevt;
    整数     max_w4;
    LONG   *ser_num;			// note: malloced
    HANDLE *w4;				// note: malloced
  } select;

  /* strerror errno.cc */
  字符 strerror_buf[大小 ("Unknown error -2147483648")];
  字符 strerror_r_buf[大小 ("Unknown error -2147483648")];

  /* times.cc */
  字符 timezone_buf[20];

  /* strsig.cc */
  字符 signamebuf[大小 ("Unknown signal 4294967295   ")];

  /* net.cc */
  字符 *ntoa_buf;			// note: malloced
  unionent *hostent_buf;		// note: malloced
  unionent *protoent_buf;		// note: malloced
  unionent *servent_buf;		// note: malloced

  /* cygthread.cc */
  字符 unknown_thread_name[30];

  /* syscalls.cc */
  整数 setmode_file;
  整数 setmode_mode;

  /* thread.cc */
  HANDLE cw_timer;
  布尔类型 cw_timer_inuse;

  tls_pathbuf pathbufs;
  字符 ttybuf[32];
};

类型定义 结构体 struct_waitq
{
  整数 pid;
  整数 options;
  整数 status;
  HANDLE ev;
  空 *rusage;			/* pointer to potential rusage */
  结构体 struct_waitq *next;
  HANDLE thread_ev;
} waitq;

/* Changes to the below structure may require acompanying changes to the
   gawk parser in the shell script 'gentls_offsets' */

外部 "C" 整数 __sjfault (jmp_buf);
外部 "C" 整数 __ljfault (jmp_buf, 整数);

类型定义 uintptr_t __tlsstack_t;

结构体 threadlist_t;

类 _cygtls
{
公开: /* Do NOT remove this public: line, it's a marker for gentls_offsets. */
  /* offsetoff (class _cygtls, local_clib) *must* be 0. */
  结构体 _reent local_clib;
  结构体 _local_storage locals;
  /**/
  空 (*func) (整数, siginfo_t *, 空 *);
  整数 saved_errno;
  整数 sa_flags;
  sigset_t oldmask;
  sigset_t deltamask;
  整数 *errno_addr;
  sigset_t sigmask;
  sigset_t sigwait_mask;
  stack_t altstack;
  siginfo_t *sigwait_info;
  HANDLE signal_arrived;
  布尔类型 will_wait_for_signal;
#if defined(__日月_musl运行库__)
  长整型 __align;			/* Needed to align context to 16 byte. */
#endif
  /* context MUST be aligned to 16 byte, otherwise RtlCaptureContext fails.
     If you prepend cygtls members here, make sure context stays 16 byte
     aligned. The gentls_offsets script checks for that now and fails
     if the alignment is wrong. */
  ucontext_t context;
  DWORD thread_id;
  siginfo_t infodata;
  结构体 pthread *tid;
  类 cygthread *_ctinfo;
  类 san *andreas;
  waitq wq;
  易变 整数 current_sig;
  易变 无符号 incyg;
  易变 无符号 stacklock;
  __tlsstack_t *stackptr;
  __tlsstack_t stack[TLS_STACK_SIZE];
  无符号 initialized;
  易变 布尔类型 suspend_on_exception;
  易变 布尔类型 in_singlestep_handler;

公开: /* Do NOT remove this public: line, it's a marker for gentls_offsets. */
  空 init_thread (空 *, DWORD (*) (空 *, 空 *));
  静态 空 call (DWORD (*) (空 *, 空 *), 空 *);
  空 remove (DWORD);
  空 push (__tlsstack_t addr)
  {
    /* Make sure stackptr never points beyond stack (to initialized). */
    如果 (stackptr < (__tlsstack_t *) stack + TLS_STACK_SIZE - 1)
      *stackptr++ = (__tlsstack_t) addr;
  }
  __tlsstack_t pop ()
  {
    /* Make sure stackptr never points below stack (to itself). */
    如果 (stackptr > stack)
      --stackptr;
    返回 *stackptr;
  }
  __tlsstack_t retaddr () {返回 stackptr[-1];}
  布尔类型 isinitialized () 常量
  {
    返回 initialized == CYGTLS_INITIALIZED;
  }
  布尔类型 interrupt_now (CONTEXT *, siginfo_t&, 空 *, 结构体 sigaction&);
  空 interrupt_setup (siginfo_t&, 空 *, 结构体 sigaction&);

  布尔类型 inside_kernel (CONTEXT *, 布尔类型 inside_cygwin = 假);
  空 signal_debugger (siginfo_t&);

#ifdef CYGTLS_HANDLE
  运算符 HANDLE () 常量 {返回 tid ? tid->win32_obj_id : NULL;}
#endif
  整数 call_signal_handler ();
  空 remove_wq (DWORD);
  空 fixup_after_fork ();
  空 lock ()
  {
    当 (InterlockedExchange (&stacklock, 1))
      {
#ifdef __x86_64__
	__asm__ ("pause");
#else
#error unimplemented for this target
#endif
	Sleep (0);
      }
  }
  空 unlock () { stacklock = 0; }
  布尔类型 locked () { 返回 !!stacklock; }
  HANDLE get_signal_arrived (布尔类型 wait_for_lock = 真)
  {
    如果 (!signal_arrived)
      {
	如果 (wait_for_lock)
	  lock ();
	如果 (!signal_arrived)
	  signal_arrived = CreateEvent (NULL, 假, 假, NULL);
	如果 (wait_for_lock)
	  unlock ();
      }
    返回 signal_arrived;
  }
  空 wait_signal_arrived (布尔类型 setit, HANDLE& h)
  {
    如果 (!setit)
      will_wait_for_signal = 假;
    否则
      {
	h = get_signal_arrived ();
	will_wait_for_signal = 真;
      }
  }
  空 set_signal_arrived ()
  {
    SetEvent (get_signal_arrived (假));
  }
  空 reset_signal_arrived ()
  {
    如果 (signal_arrived)
      ResetEvent (signal_arrived);
  }
  空 unwait_signal_arrived ()
  {
    will_wait_for_signal = 假;
  }
  空 handle_SIGCONT ();
  静态 空 cleanup_early(结构体 _reent *);
私有:
  空 call2 (DWORD (*) (空 *, 空 *), 空 *, 空 *);
  空 remove_pending_sigs ();
};
#pragma pack(pop)

#include "cygerrno.h"
#include "ntdll.h"

#define _my_tls (*((_cygtls *) ((PBYTE) NtCurrentTeb()->Tib.StackBase \
		                - __CYGTLS_PADSIZE__)))
外部 _cygtls *_main_tls;
外部 _cygtls *_sig_tls;

类 san
{
  san *_clemente;
  uint64_t _cnt;
公开:
  DWORD64 ret;
  DWORD64 frame;

  san (PVOID _ret) 属性 ((always_inline))
  {
    _clemente = _my_tls.andreas;
    _my_tls.andreas = 这个;
    _cnt = _my_tls.locals.pathbufs._counters;
    /* myfault_altstack_handler needs the current stack pointer and the
       address of the _except block to restore the context correctly.
       See comment preceeding myfault_altstack_handler in exception.cc. */
    ret = (DWORD64) _ret;
    __asm__ 易变 ("movq %%rsp,%0": "=o" (frame));
  }
  ~san () 属性 ((always_inline))
  {
    _my_tls.andreas = _clemente;
  }
  /* This is the first thing called in the __except handler.  The attribute
     "returns_twice" makes sure that GCC disregards any register value set
     earlier in the function, so this call serves as a register barrier. */
  空 leave () 属性 ((returns_twice));
};

/* Exception handling macros. This is a handmade SEH try/except. */
#define __mem_barrier	__asm__ __volatile__ ("" ::: "memory")
#define __try \
  { \
    __label__ __l_try, __l_except, __l_endtry; \
    __mem_barrier; \
    san __sebastian (&&__l_except); \
    __asm__ 跳转 ("\n" \
      "  .seh_handler _ZN9exception7myfaultEP17_EXCEPTION_RECORDPvP8_CONTEXTP19_DISPATCHER_CONTEXT, @except						\n" \
      "  .seh_handlerdata						\n" \
      "  .long 1							\n" \
      "  .rva %l[__l_try],%l[__l_endtry],%l[__l_except],%l[__l_except]	\n" \
      "  .text							\n" \
      : : : : __l_try, __l_endtry, __l_except); \
    { \
      __l_try: \
	__mem_barrier;

#define __leave	\
      跳转 __l_endtry

#define __except(__errno) \
      跳转 __l_endtry; \
    } \
    { \
      __l_except: \
	__mem_barrier; \
	__sebastian.leave (); \
	如果 (__errno) \
	  set_errno (__errno);

#define __endtry \
    } \
    __l_endtry: \
      __mem_barrier; \
  }

类 wait_signal_arrived
{
公开:
  wait_signal_arrived (布尔类型 setit, HANDLE& h) { _my_tls.wait_signal_arrived (setit, h); }
  wait_signal_arrived (HANDLE& h) { _my_tls.wait_signal_arrived (真, h); }

  运算符 整数 () 常量 {返回 _my_tls.will_wait_for_signal;}
  /* Do not reset the signal_arrived event just because we leave the scope of
     this wait_signal_arrived object.  This may lead to all sorts of races.
     The only method actually resetting the signal_arrived event is
     _cygtls::call_signal_handler. */
  ~wait_signal_arrived () { _my_tls.unwait_signal_arrived (); }
};
/*gentls_offsets*/
