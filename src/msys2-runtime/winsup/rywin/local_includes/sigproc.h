/* sigproc.h

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#pragma once
#include <signal.h>
#include "sync.h"

#ifdef __日月_musl运行库__
/* Cygwin 的 sigset_t 是单个掩码字（见 newlib_compat.h）。 */
#define __sigset_to_ulong(s)	((无符号 长整型) (s))
#else
#define __sigset_to_ulong(s)	((无符号 长整型) (s))
#endif

#ifdef _NSIG
枚举
{
  __SIGFLUSH	    = -(_NSIG + 1),
  __SIGSTRACE	    = -(_NSIG + 2),
  __SIGCOMMUNE	    = -(_NSIG + 3),
  __SIGPENDING	    = -(_NSIG + 4),
  __SIGDELETE	    = -(_NSIG + 5),	/* Not currently used */
  __SIGFLUSHFAST    = -(_NSIG + 6),
  __SIGHOLD	    = -(_NSIG + 7),
  __SIGNOHOLD	    = -(_NSIG + 8),
  __SIGSETPGRP	    = -(_NSIG + 9),
  __SIGTHREADEXIT   = -(_NSIG + 10),
  __SIGPENDINGALL   = -(_NSIG + 11),
};
#endif

#define SIG_BAD_MASK (1 << (SIGKILL - 1))

枚举 procstuff
{
  PROC_ADD_CHILD	  = 1,	// set up a new child
  PROC_ATTACH_CHILD	  = 2,	// attach child or reattach after exec
  PROC_EXEC_CLEANUP	  = 3,	// cleanup waiting children after exec
  PROC_CLEARWAIT	  = 4,	// clear all waits - signal arrived
  PROC_WAIT		  = 5,	// setup for wait() for subproc
  PROC_EXECING		  = 6,	// used to get a lock when execing
  PROC_NOTHING		  = 7	// nothing, really
};

结构体 sigpacket
{
  siginfo_t si;
  pid_t pid;
  类 _cygtls *sigtls;
  sigset_t *mask;
  联合体
  {
    HANDLE wakeup;
    HANDLE thread_handle;
  };
  结构体 sigpacket *next;
  结构体 sigpacket *prev;
  整数 process ();
  整数 setup_handler (空 *, 结构体 sigaction&, _cygtls *);
};

空 sig_dispatch_pending (布尔类型 fast = 假);
空 set_signal_mask (sigset_t&, sigset_t);
整数 handle_sigprocmask (整数 sig, 常量 sigset_t *set,
				  sigset_t *oldset, sigset_t& opmask);

空 sig_clear (整数, 布尔类型);
空 sig_set_pending (整数);
整数 handle_sigsuspend (sigset_t);

整数 proc_subproc (DWORD, uintptr_t);

类 _pinfo;
空 proc_terminate ();
空 sigproc_init ();
布尔类型 pid_exists (pid_t);
sigset_t sig_send (_pinfo *, siginfo_t&, 类 _cygtls * = NULL);
sigset_t sig_send (_pinfo *, 整数, 类 _cygtls * = NULL);
空 signal_fixup_after_exec ();
空 sigalloc ();

整数 kill_pgrp (pid_t, siginfo_t&);
空 exit_thread (DWORD) 属性 ((noreturn));
空 setup_signal_exit (整数);
整数 sigwait_common (常量 sigset_t *, siginfo_t *, PLARGE_INTEGER);

类 no_thread_exit_protect
{
  静态 布尔类型 flag;
  布尔类型 modify;
公开:
  no_thread_exit_protect (整数) {flag = 真; modify = 真;}
  ~no_thread_exit_protect ()
  {
    如果 (modify)
      flag = 假;
  }
  no_thread_exit_protect () {modify = 假;}
  运算符 整数 () {返回 flag;}
};


外部 "C" 空 sigdelayed ();

外部 字符 myself_nowait_dummy[];

外部 结构体 sigaction *global_sigs;

类 lock_signals
{
  布尔类型 worked;
公开:
  lock_signals ()
  {
    worked = (布尔类型) __sigset_to_ulong (sig_send (NULL, __SIGHOLD)) == 0;
  }
  运算符 整数 () 常量
  {
    返回 worked;
  }
  空 dont_bother ()
  {
    worked = 假;
  }
  ~lock_signals ()
  {
    如果 (worked)
      sig_send (NULL, __SIGNOHOLD);
  }
};

类 lock_pthread
{
  布尔类型 bother;
公开:
  lock_pthread (): bother (1)
  {
    pthread::atforkprepare ();
  }
  空 dont_bother ()
  {
    bother = 假;
  }
  ~lock_pthread ()
  {
    如果 (bother)
      pthread::atforkparent ();
  }
};

类 hold_everything
{
  布尔类型& ischild;
  /* Note the order of the locks below.  It is important,
     to avoid races, that the lock order be preserved.

     pthread is first because it serves as a master lock
     against other forks being attempted while this one is active.

     signals is next to stop signal processing for the duration
     of the fork.

     process is last.  If it is put before signals, then a deadlock
     could be introduced if the process attempts to exit due to a signal. */
  lock_pthread pthread;
  lock_signals signals;
  lock_process process;

公开:
  hold_everything (布尔类型& x): ischild (x) {}
  运算符 整数 () 常量 {返回 signals;}

  ~hold_everything()
  {
    如果 (ischild)
      {
	pthread.dont_bother ();
	process.dont_bother ();
	signals.dont_bother ();
      }
  }

};

#define myself_nowait ((_pinfo *) myself_nowait_dummy)
