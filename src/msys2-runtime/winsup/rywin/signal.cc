/* signal.cc

   Written by Steve Chamberlain of Cygnus Support, sac@cygnus.com
   Significant changes by Sergey Okhapkin <sos@prospect.com.ru>

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include <stdlib.h>
#include <unistd.h>
#include <sys/cygwin.h>
#include <sys/signalfd.h>
#include <sys/reent.h> /* needed for __stdio_exit_handler declaration */
#include "pinfo.h"
#include "sigproc.h"
#include "cygtls.h"
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#include "cygwait.h"
#include "posix_timer.h"

#define _SA_NORESTART	0x8000

静态 整数 sigaction_worker (整数, 常量 结构体 sigaction *, 结构体 sigaction *, 布尔类型);

#define sigtrapped(func) ((func) != SIG_IGN && (func) != SIG_DFL)

外部 "C" _sig_func_ptr
signal (整数 sig, _sig_func_ptr func)
{
  sig_dispatch_pending ();
  _sig_func_ptr prev;

  /* check that sig is in right range */
  如果 (sig <= 0 || sig >= _NSIG || sig == SIGKILL || sig == SIGSTOP)
    {
      set_errno (EINVAL);
      syscall_printf ("SIG_ERR = signal (%d, %p)", sig, func);
      返回 (_sig_func_ptr) SIG_ERR;
    }

  prev = global_sigs[sig].sa_handler;
  结构体 sigaction& gs = global_sigs[sig];
  如果 (gs.sa_flags & _SA_NORESTART)
    gs.sa_flags &= ~SA_RESTART;
  否则
    gs.sa_flags |= SA_RESTART;

  gs.sa_mask = SIGTOMASK (sig);
  gs.sa_handler = func;
  gs.sa_flags &= ~SA_SIGINFO;

  syscall_printf ("%p = signal (%d, %p)", prev, sig, func);
  返回 prev;
}

外部 "C" 整数
clock_nanosleep (clockid_t clk_id, 整数 flags, 常量 结构体 timespec *rqtp,
		 结构体 timespec *rmtp)
{
  常量 布尔类型 abstime = (flags & TIMER_ABSTIME) ? 真 : 假;
  整数 res = 0;
  sig_dispatch_pending ();
  pthread_testcancel ();

  __try
    {
      如果 (!valid_timespec (*rqtp))
	返回 EINVAL;
    }
  __except (NO_ERROR)
    {
      返回 EFAULT;
    }
  __endtry

  /* Explicitly disallowed by POSIX. Needs to be checked first to avoid
     being caught by the following test. */
  如果 (clk_id == CLOCK_THREAD_CPUTIME_ID)
    返回 EINVAL;

  /* support for CPU-time clocks is optional */
  如果 (CLOCKID_IS_PROCESS (clk_id) || CLOCKID_IS_THREAD (clk_id))
    返回 ENOTSUP;
  /* All other valid clocks are valid */
  如果 (clk_id >= MAX_CLOCKS)
    返回 EINVAL;

  LARGE_INTEGER timeout;

  timeout.QuadPart = (LONGLONG) rqtp->tv_sec * NS100PERSEC
		     + ((LONGLONG) rqtp->tv_nsec + (NSPERSEC/NS100PERSEC) - 1)
		       / (NSPERSEC/NS100PERSEC);

  如果 (abstime)
    {
      结构体 timespec tp;

      clock_gettime (clk_id, &tp);
      /* Check for immediate timeout */
      如果 (tp.tv_sec > rqtp->tv_sec
	  || (tp.tv_sec == rqtp->tv_sec && tp.tv_nsec > rqtp->tv_nsec))
	返回 0;

      开关 (clk_id)
	{
	情况 CLOCK_REALTIME_COARSE:
	情况 CLOCK_REALTIME:
	  timeout.QuadPart += FACTOR;
	  中断;
	默认:
	  /* other clocks need to be handled with a relative timeout */
	  timeout.QuadPart -= tp.tv_sec * NS100PERSEC
			      + tp.tv_nsec / (NSPERSEC/NS100PERSEC);
	  timeout.QuadPart *= -1LL;
	  中断;
	}
    }
  否则 /* !abstime */
    timeout.QuadPart *= -1LL;

  syscall_printf ("clock_nanosleep (%ld.%09ld)", rqtp->tv_sec, rqtp->tv_nsec);

  整数 rc = cygwait (NULL, &timeout, cw_sig_eintr | cw_cancel | cw_cancel_self);
  如果 (rc == WAIT_SIGNALED)
    res = EINTR;

  /* according to POSIX, rmtp is used only if !abstime */
  如果 (rmtp && !abstime)
    {
      __try
	{
	  rmtp->tv_sec = (time_t) (timeout.QuadPart / NS100PERSEC);
	  rmtp->tv_nsec = (长整型) ((timeout.QuadPart % NS100PERSEC)
				  * (NSPERSEC/NS100PERSEC));
	}
      __except (NO_ERROR)
	{
	  res = EFAULT;
	}
      __endtry
    }

  syscall_printf ("%d = clock_nanosleep(%lu, %d, %ld.%09ld, %ld.%09.ld)",
		  res, clk_id, flags, rqtp->tv_sec, rqtp->tv_nsec,
		  rmtp ? rmtp->tv_sec : 0, rmtp ? rmtp->tv_nsec : 0);
  返回 res;
}

外部 "C" 整数
nanosleep (常量 结构体 timespec *rqtp, 结构体 timespec *rmtp)
{
  整数 res = clock_nanosleep (CLOCK_REALTIME, 0, rqtp, rmtp);
  如果 (res != 0)
    {
      set_errno (res);
      返回 -1;
    }
  返回 0;
}

外部 "C" 无符号 整数
sleep (无符号 整数 seconds)
{
  结构体 timespec req, rem;
  req.tv_sec = seconds;
  req.tv_nsec = 0;
  如果 (clock_nanosleep (CLOCK_REALTIME, 0, &req, &rem))
    返回 rem.tv_sec + (rem.tv_nsec > 0);
  返回 0;
}

外部 "C" 整数
usleep (useconds_t useconds)
{
  结构体 timespec req;
  req.tv_sec = useconds / USPERSEC;
  req.tv_nsec = (useconds % USPERSEC) * (NSPERSEC/USPERSEC);
  整数 res = clock_nanosleep (CLOCK_REALTIME, 0, &req, NULL);
  如果 (res != 0)
    {
      set_errno (res);
      返回 -1;
    }
  返回 0;
}

外部 "C" 整数
sigprocmask (整数 how, 常量 sigset_t *set, sigset_t *oldset)
{
  整数 res = handle_sigprocmask (how, set, oldset, _my_tls.sigmask);
  如果 (res)
    {
      set_errno (res);
      res = -1;
    }
  syscall_printf ("%R = sigprocmask (%d, %p, %p)", res, how, set, oldset);
  返回 res;
}

整数
handle_sigprocmask (整数 how, 常量 sigset_t *set, sigset_t *oldset, sigset_t& opmask)
{
  /* check that how is in right range if set is not NULL */
  如果 (set && how != SIG_BLOCK && how != SIG_UNBLOCK && how != SIG_SETMASK)
    {
      syscall_printf ("Invalid how value %d", how);
      返回 EINVAL;
    }

  __try
    {
      如果 (oldset)
	*oldset = opmask;

      如果 (set)
	{
	  sigset_t newmask = opmask;
	  开关 (how)
	    {
	    情况 SIG_BLOCK:
	      /* add set to current mask */
	      newmask |= *set;
	      中断;
	    情况 SIG_UNBLOCK:
	      /* remove set from current mask */
	      newmask &= ~*set;
	      中断;
	    情况 SIG_SETMASK:
	      /* just set it */
	      newmask = *set;
	      中断;
	    }
	  set_signal_mask (opmask, newmask);
	}
    }
  __except (EFAULT)
    {
      返回 EFAULT;
    }
  __endtry
  返回 0;
}

整数
_pinfo::kill (siginfo_t& si)
{
  整数 res;
  DWORD this_process_state;
  pid_t this_pid;

  sig_dispatch_pending ();

  如果 (exists ())
    {
      布尔类型 sendSIGCONT;
      this_process_state = process_state;
      如果 ((sendSIGCONT = (si.si_signo < 0)))
	si.si_signo = -si.si_signo;

      如果 (si.si_signo == 0)
	res = 0;
      否则 如果 ((res = (整数) sig_send (这个, si)))
	{
	  sigproc_printf ("%d = sig_send, %E ", res);
	  res = -1;
	}
      否则 如果 (sendSIGCONT)
	{
	  siginfo_t si2 = {0};
	  si2.si_signo = SIGCONT;
	  si2.si_code = SI_KERNEL;
	  sig_send (这个, si2);
	}
      this_pid = pid;
    }
  否则 如果 (process_state == PID_EXITED)
    {
      this_process_state = process_state;
      this_pid = pid;
      res = 0;
    }
  否则
    {
      set_errno (ESRCH);
      this_process_state = 0;
      this_pid = 0;
      res = -1;
    }

  syscall_printf ("%d = _pinfo::kill (%d), pid %d, process_state %y", res,
		  si.si_signo, this_pid, this_process_state);
  返回 res;
}

外部 "C" 整数
raise (整数 sig)
{
  pthread *thread = _my_tls.tid;
  如果 (!thread || !__isthreaded)
    返回 kill (myself->pid, sig);

  /* Make sure to return -1 and set errno, as on Linux. */
  整数 err = pthread_kill (thread, sig);
  如果 (err)
    set_errno (err);
  返回 err ? -1 : 0;
}

静态 整数
kill0 (pid_t pid, siginfo_t& si)
{
  syscall_printf ("kill (%d, %d)", pid, si.si_signo);
  /* check that sig is in right range */
  如果 (si.si_signo < 0 || si.si_signo >= _NSIG)
    {
      set_errno (EINVAL);
      syscall_printf ("signal %d out of range", si.si_signo);
      返回 -1;
    }
  如果 (pid > 0)
    {
      pinfo p (pid);
      如果 (!p)
	{
	  set_errno (ESRCH);
	  返回 -1;
	}
      返回 p->kill (si);
    }
  返回 kill_pgrp (-pid, si);
}

整数
kill (pid_t pid, 整数 sig)
{
  siginfo_t si = {0};
  si.si_signo = sig;
  si.si_code = SI_USER;
  返回 kill0 (pid, si);
}

整数
kill_pgrp (pid_t pid, siginfo_t& si)
{
  整数 res = 0;
  整数 found = 0;
  整数 killself = 0;

  sigproc_printf ("pid %d, signal %d", pid, si.si_signo);

  winpids pids ((DWORD) PID_MAP_RW);
  循环 (无符号 i = 0; i < pids.npids; i++)
    {
      _pinfo *p = pids[i];

      如果 (!p || !p->exists ())
	继续;

      /* Is it a process we want to kill?  */
      如果 ((pid == 0 && (p->pgid != myself->pgid || p->ctty != myself->ctty)) ||
	  (pid > 1 && p->pgid != pid) ||
	  (si.si_signo < 0 && NOTSTATE (p, PID_STOPPED)))
	继续;
      sigproc_printf ("killing pid %d, pgrp %d, p->%s, %s", p->pid, p->pgid,
		      p->__ctty (), myctty ());
      如果 (p == myself)
	killself++;
      否则 如果 (p->kill (si))
	res = -1;
      found++;
    }

  如果 (killself && !exit_state && myself->kill (si))
    res = -1;

  如果 (!found)
    {
      set_errno (ESRCH);
      res = -1;
    }
  syscall_printf ("%R = kill(%d, %d)", res, pid, si.si_signo);
  返回 res;
}

外部 "C" 整数
killpg (pid_t pgrp, 整数 sig)
{
  返回 kill (-pgrp, sig);
}

外部 "C" 空
abort (空)
{
  _my_tls.incyg = _my_tls.incyg + 1;
  sig_dispatch_pending ();
  /* Ensure that SIGABRT can be caught regardless of blockage. */
  sigset_t sig_mask;
  sigfillset (&sig_mask);
  sigdelset (&sig_mask, SIGABRT);
  set_signal_mask (_my_tls.sigmask, sig_mask);

  raise (SIGABRT);
  _my_tls.call_signal_handler (); /* Call any signal handler */

  /* Flush all streams as per SUSv2.  */
  如果 (__stdio_exit_handler)
    (*__stdio_exit_handler) ();
  do_exit (SIGABRT);	/* signal handler didn't exit.  Goodbye. */
}

静态 整数
sigaction_worker (整数 sig, 常量 结构体 sigaction *newact,
		  结构体 sigaction *oldact, 布尔类型 isinternal)
{
  整数 res = -1;
  __try
    {
      sig_dispatch_pending ();
      /* check that sig is in right range */
      如果 (sig <= 0 || sig >= _NSIG)
	set_errno (EINVAL);
      否则
	{
	  结构体 sigaction oa = global_sigs[sig];

	  如果 (!newact)
	    sigproc_printf ("signal %d, newact %p, oa %p",
			    sig, newact, oa, oa.sa_handler);
	  否则
	    {
	      sigproc_printf ("signal %d, newact %p (handler %p), oa %p",
			      sig, newact, newact->sa_handler, oa,
			      oa.sa_handler);
	      如果 (sig == SIGKILL || sig == SIGSTOP)
		{
		  set_errno (EINVAL);
		  __leave;
		}
	      结构体 sigaction na = *newact;
	      结构体 sigaction& gs = global_sigs[sig];
	      如果 (!isinternal)
		na.sa_flags &= ~_SA_INTERNAL_MASK;
	      gs = na;
	      如果 (!(gs.sa_flags & SA_NODEFER))
		gs.sa_mask |= SIGTOMASK(sig);
	      如果 (gs.sa_handler == SIG_IGN)
		sig_clear (sig, 真);
	      如果 (gs.sa_handler == SIG_DFL && sig == SIGCHLD)
		sig_clear (sig, 真);
	      如果 (sig == SIGCHLD)
		{
		  InterlockedAnd ((LONG *)&myself->process_state,
				  ~PID_NOCLDSTOP);
		  如果 (gs.sa_flags & SA_NOCLDSTOP)
		    InterlockedOr ((LONG *) &myself->process_state,
				   PID_NOCLDSTOP);
		}
	    }

	    如果 (oldact)
	      {
		*oldact = oa;
		oa.sa_flags &= ~_SA_INTERNAL_MASK;
	      }
	    res = 0;
	}
    }
  __except (EFAULT) {}
  __endtry
  返回 res;
}

外部 "C" 整数
sigaction (整数 sig, 常量 结构体 sigaction *newact, 结构体 sigaction *oldact)
{
  整数 res = sigaction_worker (sig, newact, oldact, 假);
  syscall_printf ("%R = sigaction(%d, %p, %p)", res, sig, newact, oldact);
  返回 res;
}

外部 "C" 整数
sigaddset (sigset_t *set, 常量 整数 sig)
{
  /* check that sig is in right range */
  如果 (sig <= 0 || sig >= _NSIG)
    {
      set_errno (EINVAL);
      syscall_printf ("SIG_ERR = sigaddset signal %d out of range", sig);
      返回 -1;
    }

  *set |= SIGTOMASK (sig);
  返回 0;
}

外部 "C" 整数
sigdelset (sigset_t *set, 常量 整数 sig)
{
  /* check that sig is in right range */
  如果 (sig <= 0 || sig >= _NSIG)
    {
      set_errno (EINVAL);
      syscall_printf ("SIG_ERR = sigdelset signal %d out of range", sig);
      返回 -1;
    }

  *set &= ~SIGTOMASK (sig);
  返回 0;
}

外部 "C" 整数
sigismember (常量 sigset_t *set, 整数 sig)
{
  /* check that sig is in right range */
  如果 (sig <= 0 || sig >= _NSIG)
    {
      set_errno (EINVAL);
      syscall_printf ("SIG_ERR = sigdelset signal %d out of range", sig);
      返回 -1;
    }

  如果 (*set & SIGTOMASK (sig))
    返回 1;
  否则
    返回 0;
}

外部 "C" 整数
sigemptyset (sigset_t *set)
{
  *set = (sigset_t) 0;
  返回 0;
}

外部 "C" 整数
sigfillset (sigset_t *set)
{
  *set = ~((sigset_t) 0);
  返回 0;
}

外部 "C" 整数
sigsuspend (常量 sigset_t *set)
{
  整数 res = handle_sigsuspend (*set);
  syscall_printf ("%R = sigsuspend(%p)", res, set);
  返回 res;
}

外部 "C" 整数
sigpause (整数 signal_mask)
{
  整数 res = handle_sigsuspend ((sigset_t) signal_mask);
  syscall_printf ("%R = sigpause(%y)", res, signal_mask);
  返回 res;
}

外部 "C" 整数
__xpg_sigpause (整数 sig)
{
  整数 res;
  sigset_t signal_mask;
  sigprocmask (0, NULL, &signal_mask);
  sigdelset (&signal_mask, sig);
  res = handle_sigsuspend (signal_mask);
  syscall_printf ("%R = __xpg_sigpause(%y)", res, sig);
  返回 res;
}

外部 "C" 整数
pause (空)
{
  整数 res = handle_sigsuspend (_my_tls.sigmask);
  syscall_printf ("%R = pause()", res);
  返回 res;
}

外部 "C" 整数
siginterrupt (整数 sig, 整数 flag)
{
  结构体 sigaction act;
  整数 res = sigaction_worker (sig, NULL, &act, 假);
  如果 (res == 0)
    {
      如果 (flag)
	{
	  act.sa_flags &= ~SA_RESTART;
	  act.sa_flags |= _SA_NORESTART;
	}
      否则
	{
	  act.sa_flags &= ~_SA_NORESTART;
	  act.sa_flags |= SA_RESTART;
	}
      res = sigaction_worker (sig, &act, NULL, 真);
    }
  syscall_printf ("%R = siginterrupt(%d, %y)", sig, flag);
  返回 res;
}

整数
sigwait_common (常量 sigset_t *set, siginfo_t *info, PLARGE_INTEGER waittime)
{
  整数 res = -1;

  pthread_testcancel ();

  __try
    {
      set_signal_mask (_my_tls.sigwait_mask, *set);
      sig_dispatch_pending (真);

do_wait:
      开关 (cygwait (NULL, waittime,
		       cw_sig_eintr | cw_cancel | cw_cancel_self))
	{
	情况 WAIT_SIGNALED:
	  如果 (!sigismember (set, _my_tls.infodata.si_signo))
	    set_errno (EINTR);
	  否则
	    {
	      _my_tls.lock ();
	      如果 (_my_tls.infodata.si_code == SI_TIMER)
		{
		  timer_tracker *tt = (timer_tracker *)
				      _my_tls.infodata.si_tid;
		  _my_tls.infodata.si_overrun = tt->disarm_overrun_event ();
		}
	      如果 (info)
		*info = _my_tls.infodata;
	      res = _my_tls.infodata.si_signo;
	      _my_tls.current_sig = 0;
	      如果 (_my_tls.retaddr () == (__tlsstack_t) sigdelayed)
		_my_tls.pop ();
	      _my_tls.unlock ();
	    }
	  中断;
	情况 WAIT_TIMEOUT:
	  _my_tls.lock ();
	  如果 (_my_tls.sigwait_mask == 0)
	    {
	      /* sigpacket::process() already started.
	         Will surely be signalled soon. */
	      waittime = cw_infinite;
	      _my_tls.unlock ();
	      跳转 do_wait;
	    }
	  _my_tls.sigwait_mask = 0;
	  _my_tls.unlock ();
	  set_errno (EAGAIN);
	  中断;
	默认:
	  __seterrno ();
	  中断;
	}
    }
  __except (EFAULT)
    {
      res = -1;
    }
  __endtry
  sigproc_printf ("returning signal %d", res);
  返回 res;
}

外部 "C" 整数
sigtimedwait (常量 sigset_t *set, siginfo_t *info, 常量 timespec *timeout)
{
  LARGE_INTEGER waittime;

  如果 (timeout)
    {
      如果 (!valid_timespec (*timeout))
	{
	  set_errno (EINVAL);
	  返回 -1;
	}
      /* convert timespec to 100ns units */
      waittime.QuadPart = (LONGLONG) timeout->tv_sec * NS100PERSEC
                          + ((LONGLONG) timeout->tv_nsec + (NSPERSEC/NS100PERSEC) - 1)
			    / (NSPERSEC/NS100PERSEC);
      /* negate waittime to code as duration for NtSetTimer() below cygwait() */
      waittime.QuadPart = -waittime.QuadPart;
    }

  返回 sigwait_common (set, info, timeout ? &waittime : cw_infinite);
}

外部 "C" 整数
sigwait (常量 sigset_t *set, 整数 *sig_ptr)
{
  整数 sig;

  做
    {
      sig = sigwait_common (set, NULL, cw_infinite);
    }
  当 (sig == -1 && get_errno () == EINTR);
  如果 (sig > 0)
    *sig_ptr = sig;
  返回 sig > 0 ? 0 : get_errno ();
}

外部 "C" 整数
sigwaitinfo (常量 sigset_t *set, siginfo_t *info)
{
  返回 sigwait_common (set, info, cw_infinite);
}

/* FIXME: SUSv3 says that this function should block until the signal has
   actually been delivered.  Currently, this will only happen when sending
   signals to the current process.  It will not happen when sending signals
   to other processes.  */
外部 "C" 整数
sigqueue (pid_t pid, 整数 sig, 常量 联合体 sigval value)
{
  siginfo_t si = {0};
  pinfo dest (pid);
  如果 (!dest)
    {
      set_errno (ESRCH);
      返回 -1;
    }
  如果 (sig == 0)
    返回 0;
  如果 (sig < 0 || sig >= _NSIG)
    {
      set_errno (EINVAL);
      返回 -1;
    }
  si.si_signo = sig;
  si.si_code = SI_QUEUE;
  si.si_value = value;
  返回 (整数) sig_send (dest, si);
}

外部 "C" 整数
sigaltstack (常量 stack_t *ss, stack_t *oss)
{
  _cygtls& me = _my_tls;

  __try
    {
      如果 (ss)
	{
	  如果 (me.altstack.ss_flags == SS_ONSTACK)
	    {
	      /* An attempt was made to modify an active stack. */
	      set_errno (EPERM);
	      返回 -1;
	    }
	  如果 (ss->ss_flags == SS_DISABLE)
	    {
	      me.altstack.ss_sp = NULL;
	      me.altstack.ss_flags = 0;
	      me.altstack.ss_size = 0;
	    }
	  否则
	    {
	      如果 (ss->ss_flags)
		{
		  /* The ss argument is not a null pointer, and the ss_flags
		     member pointed to by ss contains flags other than
		     SS_DISABLE. */
		  set_errno (EINVAL);
		  返回 -1;
		}
	      如果 (ss->ss_size < MINSIGSTKSZ)
		{
		  /* The size of the alternate stack area is less than
		     MINSIGSTKSZ. */
		  set_errno (ENOMEM);
		  返回 -1;
		}
	      memcpy (&me.altstack, ss, 大小 *ss);
	    }
	}
      如果 (oss)
	{
	  字符 stack_marker;
	  memcpy (oss, &me.altstack, 大小 *oss);
	  /* Check if the current stack is the alternate signal stack.  If so,
	     set ss_flags accordingly.  We do this here rather than setting
	     ss_flags in _cygtls::call_signal_handler since the signal handler
	     calls longjmp, so we never return to reset the flag. */
	  如果 (!me.altstack.ss_flags && me.altstack.ss_sp)
	    {
	      如果 (&stack_marker >= (字符 *) me.altstack.ss_sp
		  && &stack_marker < (字符 *) me.altstack.ss_sp
				     + me.altstack.ss_size)
		oss->ss_flags = SS_ONSTACK;
	    }
	}
    }
  __except (EFAULT)
    {
      返回 EFAULT;
    }
  __endtry
  返回 0;
}

外部 "C" 整数
signalfd (整数 fd_in, 常量 sigset_t *mask, 整数 flags)
{
  整数 ret = -1;
  fhandler_signalfd *fh;

  debug_printf ("signalfd (%d, %p, %y)", fd_in, mask, flags);

  如果 ((flags & ~(SFD_NONBLOCK | SFD_CLOEXEC)) != 0)
    {
      set_errno (EINVAL);
      跳转 done;
    }

  如果 (fd_in != -1)
    {
      /* Change signal mask. */
      cygheap_fdget fd (fd_in);

      如果 (fd < 0)
	跳转 done;
      fh = fd->is_signalfd ();
      如果 (!fh)
	{
	  set_errno (EINVAL);
	  跳转 done;
	}
      __try
        {
	  如果 (fh->signalfd (mask, flags) == 0)
	    ret = fd_in;
	}
      __except (EINVAL) {}
      __endtry
    }
  否则
    {
      /* Create new signalfd descriptor. */
      cygheap_fdnew fd;

      如果 (fd < 0)
	跳转 done;
      fh = (fhandler_signalfd *) build_fh_dev (*signalfd_dev);
      如果 (fh && fh->signalfd (mask, flags) == 0)
	{
	  fd = fh;
	  如果 (fd <= 2)
	    set_std_handle (fd);
	  ret = fd;
	}
      否则
	删除 fh;
    }

done:
  syscall_printf ("%R = signalfd (%d, %p, %y)", ret, fd_in, mask, flags);
  返回 ret;
}
