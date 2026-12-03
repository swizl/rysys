/* sigproc.cc: inter/intra signal and sub process handler

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include "miscfuncs.h"
#include <stdlib.h>
#include <sys/cygwin.h>
#include "cygerrno.h"
#include "sigproc.h"
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#include "child_info_magic.h"
#include "shared_info.h"
#include "cygtls.h"
#include "ntdll.h"
#include "exception.h"
#include <assert.h>

/*
 * Convenience defines
 */
#define WSSC		  60000	// Wait for signal completion
#define WPSP		  40000	// Wait for proc_subproc mutex

#define PIPE_DEPTH (wincap.allocation_granularity ()/ sizeof (sigpacket))

/*
 * Global variables
 */
结构体 sigaction *global_sigs;

常量 字符 *__sp_fn ;
整数 __sp_ln;

布尔类型 no_thread_exit_protect::flag;

/* Flag to sig_send that signal goes to current process but no wait is
   required. */
字符 NO_COPY myself_nowait_dummy[1] = {'0'};

/* All my children info.  Avoid expensive constructor ops at DLL
   startup.

   This class can allocate memory.  But there's no need to free it
   because only one instance of the class is created per process. */
类 child_procs {
    静态 常量 整数 _NPROCS = 1024;
    静态 常量 整数 _NPROCS_2 = 4095;
    整数 _count;
    uint8_t _procs[_NPROCS * 大小 (pinfo)] 属性 ((__aligned__));
    pinfo *_procs_2;
  公开:
    整数 count () 常量 { 返回 _count; }
    整数 add_one () { 返回 ++_count; }
    整数 del_one () { 返回 --_count; }
    整数 reset () { 返回 _count = 0; }
    pinfo &运算符[] (整数 idx)
    {
      如果 (idx >= _NPROCS)
	{
	  如果 (!_procs_2)
	    {
	      /* Use HeapAlloc to avoid propagating this memory area
		 to the child processes. */
	      _procs_2 = (pinfo *) HeapAlloc (GetProcessHeap (),
					      HEAP_GENERATE_EXCEPTIONS
					      | HEAP_ZERO_MEMORY,
					      (_NPROCS_2 + 1) * 大小 (pinfo));
	    }
	  返回 _procs_2[idx - _NPROCS];
	}
      返回 ((pinfo *) _procs)[idx];
    }
    整数 max_child_procs () 常量 { 返回 _NPROCS + _NPROCS_2; }
};
静态 NO_COPY child_procs chld_procs;

/* Start of queue for waiting threads. */
静态 NO_COPY waitq waitq_head;

/* Controls access to subproc stuff. */
静态 NO_COPY muto sync_proc_subproc;

_cygtls NO_COPY *_sig_tls;

静态 NO_COPY HANDLE my_sendsig;
静态 NO_COPY HANDLE my_readsig;

/* Used in select if a signalfd is part of the read descriptor set */
HANDLE NO_COPY my_pendingsigs_evt;

/* Used by sig_send() with __SIGFLUSHFAST */
静态 NO_COPY HANDLE sigflush_evt;
静态 NO_COPY HANDLE sigflush_done_evt;

/* Function declarations */
静态 整数 checkstate (waitq *);
静态 __inline__ 布尔类型 get_proc_lock (DWORD, DWORD);
静态 整数 remove_proc (整数);
静态 布尔类型 stopped_or_terminated (waitq *, _pinfo *);
静态 空 wait_sig (VOID *arg);

/* wait_sig bookkeeping */

类 pending_signals
{
  sigpacket sigs[SIGQUEUE_MAX];
  sigpacket start;
  整数 queue_left;
  SRWLOCK queue_lock;
  布尔类型 retry;
  空 lock () { AcquireSRWLockExclusive (&queue_lock); }
  空 unlock () { ReleaseSRWLockExclusive (&queue_lock); }

公开:
  pending_signals (): queue_left (SIGQUEUE_MAX), queue_lock (SRWLOCK_INIT) {}
  空 add (sigpacket&);
  布尔类型 pending () {retry = !!start.next; 返回 retry;}
  空 clear (整数 sig, 布尔类型 need_lock);
  空 clear (_cygtls *tls);
  友元 空 sig_dispatch_pending (布尔类型);
  友元 空 wait_sig (VOID *arg);
  友元 sigset_t sig_send (_pinfo *p, siginfo_t& si, _cygtls *tls);
};

静态 NO_COPY pending_signals sigq;

/* Functions */
空
sigalloc ()
{
  cygheap->sigs = global_sigs =
    (结构体 sigaction *) ccalloc_abort (HEAP_SIGS, _NSIG, 大小 (结构体 sigaction));
  global_sigs[SIGSTOP].sa_flags = SA_RESTART | SA_NODEFER;
}

空
signal_fixup_after_exec ()
{
  global_sigs = cygheap->sigs;
  /* Set up child's signal handlers */
  循环 (整数 i = 0; i < _NSIG; i++)
    {
      global_sigs[i].sa_mask = 0;
      如果 (global_sigs[i].sa_handler != SIG_IGN)
	{
	  global_sigs[i].sa_handler = SIG_DFL;
	  global_sigs[i].sa_flags &= ~ SA_SIGINFO;
	}
    }
}

/* Get the sync_proc_subproc muto to control access to
 * children, proc arrays.
 * Attempt to handle case where process is exiting as we try to grab
 * the mutex.
 */
静态 布尔类型
get_proc_lock (DWORD what, DWORD val)
{
  如果 (!cygwin_finished_initializing)
    返回 真;
  静态 NO_COPY 整数 lastwhat = -1;
  如果 (!sync_proc_subproc)
    {
      sigproc_printf ("sync_proc_subproc is NULL");
      返回 假;
    }
  如果 (sync_proc_subproc.acquire (WPSP))
    {
      lastwhat = what;
      返回 真;
    }
  system_printf ("Couldn't acquire %s for(%d,%d), last %d, %E",
		 sync_proc_subproc.name, what, val, lastwhat);
  返回 假;
}

静态 布尔类型
proc_can_be_signalled (_pinfo *p)
{
  如果 (!(p->exitcode & EXITCODE_SET))
    {
      如果 (ISSTATE (p, PID_INITIALIZING) ||
	  (((p)->process_state & (PID_ACTIVE | PID_IN_USE)) ==
	   (PID_ACTIVE | PID_IN_USE)))
	返回 真;
    }

  set_errno (ESRCH);
  返回 假;
}

布尔类型
pid_exists (pid_t pid)
{
  pinfo p (pid);
  返回 p && p->exists ();
}

/* Return true if this is one of our children, false otherwise.  */
静态 内联 布尔类型
mychild (整数 pid)
{
  循环 (整数 i = 0; i < chld_procs.count (); i++)
    如果 (chld_procs[i]->pid == pid)
      返回 真;
  返回 假;
}

/* Handle all subprocess requests
 */
整数
proc_subproc (DWORD what, uintptr_t val)
{
  整数 slot;
  整数 rc = 1;
  整数 potential_match;
  整数 clearing;
  waitq *w;

#define wval	 ((waitq *) val)
#define vchild (*((pinfo *) val))

  sigproc_printf ("args: %x, %d", what, val);

  如果 (!get_proc_lock (what, val))	// Serialize access to this function
    {
      system_printf ("couldn't get proc lock. what %d, val %d", what, val);
      跳转 out1;
    }

  开关 (what)
    {
    /* Add a new subprocess to the children arrays.
     * (usually called from the main thread)
     */
    情况 PROC_ADD_CHILD:
      /* Filled up process table? */
      如果 (chld_procs.count () >= chld_procs.max_child_procs ())
	{
	  sigproc_printf ("proc table overflow: hit %d processes, pid %d\n",
			  chld_procs.count (), vchild->pid);
	  rc = 0;
	  set_errno (EAGAIN);
	  中断;
	}

      如果 (vchild != myself)
	{
	  vchild->uid = myself->uid;
	  vchild->gid = myself->gid;
	  vchild->pgid = myself->pgid;
	  vchild->sid = myself->sid;
	  vchild->ctty = myself->ctty;
	  vchild->cygstarted = 真;
	  InterlockedOr ((LONG *)&vchild->process_state, PID_INITIALIZING);
	  vchild->ppid = myself->pid;	/* always set last */
	}
      中断;

    情况 PROC_ATTACH_CHILD:
      slot = chld_procs.count ();
      chld_procs[slot] = vchild;
      rc = chld_procs[slot].wait ();
      如果 (rc)
	{
	  sigproc_printf ("added pid %d to proc table, slot %d", vchild->pid,
			  slot);
	  chld_procs.add_one ();
	}
      中断;

    /* Handle a wait4() operation.  Allocates an event for the calling
     * thread which is signaled when the appropriate pid exits or stops.
     * (usually called from the main thread)
     */
    情况 PROC_WAIT:
      wval->ev = NULL;		// Don't know event flag yet

      如果 (wval->pid != -1 && wval->pid && !mychild (wval->pid))
	跳转 out;		// invalid pid.  flag no such child

      wval->status = 0;		// Don't know status yet
      sigproc_printf ("wval->pid %d, wval->options %d", wval->pid, wval->options);

      /* If the first time for this thread, create a new event, otherwise
       * reset the event.
       */
      如果 ((wval->ev = wval->thread_ev) == NULL)
	{
	  wval->ev = wval->thread_ev = CreateEvent (&sec_none_nih, TRUE, FALSE,
						    NULL);
	  ProtectHandle1 (wval->ev, wq_ev);
	}

      ResetEvent (wval->ev);
      w = waitq_head.next;
      waitq_head.next = wval;	/* Add at the beginning. */
      wval->next = w;		/* Link in rest of the list. */
      clearing = 假;
      跳转 scan_wait;

    情况 PROC_EXEC_CLEANUP:
      /* Cleanup backwards to eliminate redundant copying of chld_procs
	 array members inside remove_proc. */
      当 (chld_procs.count ())
	remove_proc (chld_procs.count () - 1);
      循环 (w = &waitq_head; w->next != NULL; w = w->next)
	CloseHandle (w->next->ev);
      中断;

    /* Clear all waiting threads.  Called from exceptions.cc prior to
       the main thread's dispatch to a signal handler function.
       (called from wait_sig thread) */
    情况 PROC_CLEARWAIT:
      /* Clear all "wait"ing threads. */
      如果 (val)
	sigproc_printf ("clear waiting threads");
      否则
	sigproc_printf ("looking for processes to reap, count %d",
			chld_procs.count ());
      clearing = val;

    scan_wait:
      /* Scan the linked list of wait()ing threads.  If a wait's parameters
	 match this pid, then activate it.  */
      循环 (w = &waitq_head; w->next != NULL; w = w->next)
	{
	  如果 ((potential_match = checkstate (w)) > 0)
	    sigproc_printf ("released waiting thread");
	  否则 如果 (!clearing && !(w->next->options & WNOHANG) && potential_match < 0)
	    sigproc_printf ("only found non-terminated children");
	  否则 如果 (potential_match <= 0)		// nothing matched
	    {
	      sigproc_printf ("waiting thread found no children");
	      HANDLE oldw = w->next->ev;
	      w->next->pid = 0;
	      如果 (clearing)
		w->next->status = -1;		/* flag that a signal was received */
	      否则 如果 (!potential_match || !(w->next->options & WNOHANG))
		w->next->ev = NULL;
	      如果 (!SetEvent (oldw))
		system_printf ("couldn't wake up wait event %p, %E", oldw);
	      w->next = w->next->next;
	    }
	  如果 (w->next == NULL)
	    中断;
	}

      如果 (!clearing)
	sigproc_printf ("finished processing terminated/stopped child");
      否则
	{
	  waitq_head.next = NULL;
	  sigproc_printf ("finished clearing");
	}

      如果 (global_sigs[SIGCHLD].sa_handler == (空 *) SIG_IGN)
	循环 (整数 i = 0; i < chld_procs.count (); i += remove_proc (i))
	  继续;
  }

out:
  sync_proc_subproc.release ();	// Release the lock
out1:
  sigproc_printf ("returning %d", rc);
  返回 rc;
#undef wval
#undef vchild
}

// FIXME: This is inelegant
空
_cygtls::remove_wq (DWORD wait)
{
  如果 (wq.thread_ev)
    {
      如果 (exit_state < ES_FINAL && waitq_head.next && sync_proc_subproc
	  && sync_proc_subproc.acquire (wait))
	{
	  ForceCloseHandle1 (wq.thread_ev, wq_ev);
	  wq.thread_ev = NULL;
	  循环 (waitq *w = &waitq_head; w->next != NULL; w = w->next)
	    如果 (w->next == &wq)
	      {
		w->next = wq.next;
		中断;
	      }
	  sync_proc_subproc.release ();
	}
    }

}

/* Terminate the wait_subproc thread.
   Called on process exit.
   Also called by spawn_guts to disassociate any subprocesses from this
   process.  Subprocesses will then know to clean up after themselves and
   will not become chld_procs.  */
空
proc_terminate ()
{
  sigproc_printf ("child_procs count %d", chld_procs.count ());
  如果 (chld_procs.count ())
    {
      sync_proc_subproc.acquire (WPSP);

      proc_subproc (PROC_CLEARWAIT, 1);

      /* Clean out proc processes from the pid list. */
      循环 (整数 i = 0; i < chld_procs.count (); i++)
	{
	  /* If we've execed then the execed process will handle setting ppid
	     to 1 iff it is a Cygwin process.  */
	  如果 (!have_execed || !have_execed_cygwin)
	    chld_procs[i]->ppid = 1;
	  如果 (chld_procs[i].wait_thread)
	    chld_procs[i].wait_thread->terminate_thread ();
	  /* Release memory associated with this process unless it is 'myself'.
	     'myself' is only in the chld_procs table when we've execed.  We
	     reach here when the next process has finished initializing but we
	     still can't free the memory used by 'myself' since it is used
	     later on during cygwin tear down.  */
	  如果 (chld_procs[i] != myself)
	    chld_procs[i].release ();
	}
      chld_procs.reset ();
      sync_proc_subproc.release ();
    }
  sigproc_printf ("leaving");
}

/* Clear pending signal */
空
sig_clear (整数 sig, 布尔类型 need_lock)
{
  sigq.clear (sig, need_lock);
}

/* Clear pending signals of specific si_signo.
   Called from sigpacket::process(). */
空
pending_signals::clear (整数 sig, 布尔类型 need_lock)
{
  sigpacket *q = &start;

  如果 (!sig)
    返回;

  如果 (need_lock)
    lock ();
  当 ((q = q->next))
    如果 (q->si.si_signo == sig)
      {
	q->si.si_signo = 0;
	q->prev->next = q->next;
	如果 (q->next)
	  q->next->prev = q->prev;
	queue_left++;
      }
  如果 (need_lock)
    unlock ();
}

/* Clear pending signals of specific thread.  Called under TLS lock from
   _cygtls::remove_pending_sigs. */
空
pending_signals::clear (_cygtls *tls)
{
  sigpacket *q = &start;

  lock ();
  当 ((q = q->next))
    如果 (q->sigtls == tls)
      {
	q->si.si_signo = 0;
	q->prev->next = q->next;
	如果 (q->next)
	  q->next->prev = q->prev;
	queue_left++;
      }
  unlock ();
}

/* Clear pending signals of specific thread.  Called from _cygtls::remove */
空
_cygtls::remove_pending_sigs ()
{
  sigq.clear (这个);
}

外部 "C" 整数
sigpending (sigset_t *mask)
{
  sigset_t outset = sig_send (myself, __SIGPENDING, &_my_tls);
  如果 (outset == SIG_BAD_MASK)
    返回 -1;
  *mask = outset;
  返回 0;
}

/* Force the wait_sig thread to wake up and scan for pending signals */
空
sig_dispatch_pending (布尔类型 fast)
{
  /* Non-atomically test for any signals pending and wake up wait_sig if any are
     found.  It's ok if there's a race here since the next call to this function
     should catch it.  */
  如果 (sigq.pending () && &_my_tls != _sig_tls)
    sig_send (myself, fast ? __SIGFLUSHFAST : __SIGFLUSH);
}

/* Signal thread initialization.  Called from dll_crt0_1.
   This routine starts the signal handling thread.  */
空
sigproc_init ()
{
  字符 char_sa_buf[1024];
  PSECURITY_ATTRIBUTES sa = sec_user_nih ((PSECURITY_ATTRIBUTES) char_sa_buf, cygheap->user.sid());
  DWORD err = fhandler_pipe::create (sa, &my_readsig, &my_sendsig,
				     PIPE_DEPTH * 大小 (sigpacket), "sigwait",
				     PIPE_ADD_PID);
  如果 (err)
    {
      SetLastError (err);
      api_fatal ("couldn't create signal pipe, %E");
    }
  ProtectHandle (my_readsig);
  myself->sendsig = my_sendsig;
  my_pendingsigs_evt = CreateEvent (NULL, TRUE, FALSE, NULL);
  sigflush_evt = CreateEvent (NULL, FALSE, FALSE, NULL);
  sigflush_done_evt = CreateEvent (NULL, FALSE, FALSE, NULL);
  如果 (!my_pendingsigs_evt)
    api_fatal ("couldn't create pending signal event, %E");

  /* sync_proc_subproc is used by proc_subproc.  It serializes
     access to the children and proc arrays.  */
  sync_proc_subproc.init ("sync_proc_subproc");
  新建 cygthread ((LPVOID_THREAD_START_ROUTINE) wait_sig, cygself, "sig");
}

/* Exit the current thread very carefully.
   See cgf-000017 in DevNotes for more details on why this is
   necessary.  */
空
exit_thread (DWORD res)
{
# undef ExitThread
  如果 (no_thread_exit_protect ())
    ExitThread (res);
  sigfillset (&_my_tls.sigmask);	/* No signals wanted */

  /* CV 2014-11-21: Disable the code sending a signal.  The problem with
     this code is that it allows deadlocks under signal-rich multithreading
     conditions.
     The original problem reported in 2012 couldn't be reproduced anymore,
     even disabling this code.  Tested on XP 32, Vista 32, W7 32, WOW64, 64,
     W8.1 WOW64, 64. */
#if 0
  lock_process for_now;			/* May block indefinitely when exiting. */
  HANDLE h;
  如果 (!DuplicateHandle (GetCurrentProcess (), GetCurrentThread (),
                        GetCurrentProcess (), &h,
                        0, FALSE, DUPLICATE_SAME_ACCESS))
    {
#ifdef DEBUGGING
      system_printf ("couldn't duplicate the current thread, %E");
#endif
      for_now.release ();
      ExitThread (res);
    }
  ProtectHandle1 (h, exit_thread);
  /* Tell wait_sig to wait for this thread to exit.  It can then release
     the lock below and close the above-opened handle. */
  siginfo_t si = {__SIGTHREADEXIT, SI_KERNEL};
  si.si_cyg = h;
  sig_send (myself_nowait, si, &_my_tls);
#endif
  ExitThread (res);
}

sigset_t
sig_send (_pinfo *p, 整数 sig, _cygtls *tls)
{
  siginfo_t si = {};
  si.si_signo = sig;
  si.si_code = SI_KERNEL;
  返回 sig_send (p, si, tls);
}

/* Send a signal to another process by raising its signal semaphore.
   If pinfo *p == NULL, send to the current process.
   If sending to this process, wait for notification that a signal has
   completed before returning.  */
sigset_t
sig_send (_pinfo *p, siginfo_t& si, _cygtls *tls)
{
  整数 rc = 1;
  布尔类型 its_me;
  HANDLE sendsig;
  HANDLE mtx;
  sigpacket pack;
  布尔类型 communing = si.si_signo == __SIGCOMMUNE;

  pack.wakeup = NULL;
  布尔类型 wait_for_completion = 假;
  如果 (!(its_me = p == NULL || p == myself || p == myself_nowait))
    {
      /* It is possible that the process is not yet ready to receive messages
       * or that it has exited.  Detect this.
       */
      如果 (!proc_can_be_signalled (p))	/* Is the process accepting messages? */
	{
	  sigproc_printf ("invalid pid %d(%x), signal %d",
			  p->pid, p->process_state, si.si_signo);
	  跳转 out;
	}
      wait_for_completion = 假;
    }
  否则
    {
      wait_for_completion = p != myself_nowait;
      p = myself;
    }

  /* If myself is the stub process, send signal to the child process
     rather than myself. The fact that myself->dwProcessId is not equal
     to the current process id indicates myself is the stub process. */
  如果 (its_me && myself->dwProcessId != GetCurrentProcessId ())
    {
      wait_for_completion = 假;
      its_me = 假;
    }

  如果 (its_me)
    sendsig = my_sendsig;
  否则
    {
      HANDLE dupsig;
      DWORD dwProcessId;
      如果 (!ISSTATE (p, PID_NOTCYGWIN))
	{
	  DWORD t0 = GetTickCount ();
	  当 (GetTickCount () - t0 < 100 && !p->sendsig)
	    yield ();
	}
      如果 (p->sendsig)
	{
	  dupsig = p->sendsig;
	  dwProcessId = p->dwProcessId;
	}
      否则
	{
	  dupsig = p->exec_sendsig;
	  dwProcessId = p->exec_dwProcessId;
	}
      如果 (!dupsig)
	{
	  set_errno (EAGAIN);
	  sigproc_printf ("sendsig handle never materialized");
	  跳转 out;
	}
      HANDLE hp = OpenProcess (PROCESS_DUP_HANDLE, 假, dwProcessId);
      如果 (!hp)
	{
	  __seterrno ();
	  sigproc_printf ("OpenProcess failed, %E");
	  跳转 out;
	}
      VerifyHandle (hp);
      如果 (!DuplicateHandle (hp, dupsig, GetCurrentProcess (), &sendsig, 0,
			    假, DUPLICATE_SAME_ACCESS) || !sendsig)
	{
	  __seterrno ();
	  sigproc_printf ("DuplicateHandle failed, %E");
	  CloseHandle (hp);
	  跳转 out;
	}
      VerifyHandle (sendsig);
      如果 (!communing)
	{
	  CloseHandle (hp);
	  DWORD flag = PIPE_NOWAIT;
	  /* Set PIPE_NOWAIT here to avoid blocking when sending a signal.
	     (Yes, I know MSDN says not to use this)
	     We can't ever block here because it causes a deadlock when
	     debugging with gdb.  */
	  BOOL res = SetNamedPipeHandleState (sendsig, &flag, NULL, NULL);
	  sigproc_printf ("%d = SetNamedPipeHandleState (%y, PIPE_NOWAIT, NULL, NULL)", res, sendsig);
	}
      否则
	{
	  si._si_commune._si_process_handle = hp;

	  HANDLE& tome = si._si_commune._si_write_handle;
	  HANDLE& fromthem = si._si_commune._si_read_handle;
	  如果 (!CreatePipeOverlapped (&fromthem, &tome, &sec_all_nih))
	    {
	      sigproc_printf ("CreatePipe for __SIGCOMMUNE failed, %E");
	      __seterrno ();
	      跳转 out;
	    }
	  如果 (!DuplicateHandle (GetCurrentProcess (), tome, hp, &tome, 0, 假,
				DUPLICATE_SAME_ACCESS | DUPLICATE_CLOSE_SOURCE))
	    {
	      sigproc_printf ("DuplicateHandle for __SIGCOMMUNE failed, %E");
	      __seterrno ();
	      跳转 out;
	    }
	}
    }

  sigproc_printf ("sendsig %p, pid %d, signal %d, its_me %d", sendsig, p->pid,
		  si.si_signo, its_me);

  sigset_t pending;
  如果 (!its_me)
    pack.mask = NULL;
  否则 如果 (si.si_signo == __SIGPENDING || si.si_signo == __SIGPENDINGALL)
    pack.mask = &pending;
  否则 如果 (si.si_signo == __SIGFLUSH || si.si_signo > 0)
    {
      threadlist_t *tl_entry = cygheap->find_tls (tls ? tls : _main_tls);
      pack.mask = tls ? &tls->sigmask : &_main_tls->sigmask;
      cygheap->unlock_tls (tl_entry);
    }
  否则
    pack.mask = NULL;

  pack.si = si;
  如果 (!pack.si.si_pid)
    pack.si.si_pid = myself->pid;
  如果 (!pack.si.si_uid)
    pack.si.si_uid = myself->uid;
  pack.pid = myself->pid;
  pack.sigtls = tls;
  如果 (wait_for_completion)
    {
      pack.wakeup = CreateEvent (&sec_none_nih, FALSE, FALSE, NULL);
      sigproc_printf ("wakeup %p", pack.wakeup);
      ProtectHandle (pack.wakeup);
    }

  字符 *leader;
  size_t packsize;
  如果 (!communing || !(si._si_commune._si_code & PICOM_EXTRASTR))
    {
      leader = (字符 *) &pack;
      packsize = 大小 (pack);
    }
  否则
    {
      size_t n = strlen (si._si_commune._si_str);
      packsize = 大小 (pack) + 大小 (n) + n;
      字符 *p = leader = (字符 *) alloca (packsize);
      memcpy (p, &pack, 大小 (pack)); p += 大小 (pack);
      memcpy (p, &n, 大小 (n)); p += 大小 (n);
      memcpy (p, si._si_commune._si_str, n); p += n;
    }

  字符 mtx_name[MAX_PATH];
  shared_name (mtx_name, "sig_send", p->pid);
  mtx = CreateMutex (&sec_none_nih, FALSE, mtx_name);
  WaitForSingleObject (mtx, INFINITE);

  如果 (its_me && (si.si_signo == __SIGFLUSHFAST || si.si_signo == __SIGFLUSH))
    {
      /* Currently, __SIGFLUSH is automatically processed in wait_sig() by
	 itself if pending signals exist. Therefore, sending __SIGFLUSH* is
	 not absolutely necessary. So, if there is not enough space in the
	 queue or the pipe, do not send __SIGFLUSHFAST to avoid deadlock.
	 Do the same for __SIGFLUSH. */
      IO_STATUS_BLOCK io;
      FILE_PIPE_LOCAL_INFORMATION fpli;
      fpli.WriteQuotaAvailable = 0;
      NtQueryInformationFile (my_sendsig, &io, &fpli, 大小 (fpli),
			      FilePipeLocalInformation);
      整数 pkts_in_pipe =
	PIPE_DEPTH - fpli.WriteQuotaAvailable / 大小 (sigpacket);
      如果 (sigq.queue_left < pkts_in_pipe + 2
	  || fpli.WriteQuotaAvailable < 大小 (sigpacket))
	{
	  ReleaseMutex (mtx);
	  CloseHandle (mtx);
	  ResetEvent (sigflush_done_evt);
	  SetEvent (sigflush_evt);
	  WaitForSingleObject (sigflush_done_evt, INFINITE);
	  rc = 0;
	  跳转 out;
	}
    }

  DWORD nb;
  BOOL res;
  /* Try multiple times to send if packsize != nb since that probably
     means that the pipe buffer is full.  */
  循环 (整数 i = 0; i < 100; i++)
    {
      res = WriteFile (sendsig, leader, packsize, &nb, NULL);
      如果 (!res || packsize == nb)
	中断;
      ReleaseMutex (mtx);
      Sleep (10);
      WaitForSingleObject (mtx, INFINITE);
      res = 0;
    }
  ReleaseMutex (mtx);
  CloseHandle (mtx);

  如果 (!res)
    {
      /* Couldn't send to the pipe.  This probably means that the
	 process is exiting.  */
      如果 (!its_me)
	{
	  sigproc_printf ("WriteFile for pipe %p failed, %E", sendsig);
	  ForceCloseHandle (sendsig);
	}
      否则 如果 (!p->exec_sendsig && !exit_state)
	system_printf ("error sending signal %d, pid %u, pipe handle %p, nb %u, packsize %u, %E",
		       si.si_signo, p->pid, sendsig, nb, packsize);
      如果 (GetLastError () == ERROR_BROKEN_PIPE)
	set_errno (ESRCH);
      否则
	__seterrno ();
      跳转 out;
    }


  /* No need to wait for signal completion unless this was a signal to
     this process.

     If it was a signal to this process, wait for a dispatched signal.
     Otherwise just wait for the wait_sig to signal that it has finished
     processing the signal.  */
  如果 (wait_for_completion)
    {
      sigproc_printf ("Waiting for pack.wakeup %p", pack.wakeup);
      rc = WaitForSingleObject (pack.wakeup, WSSC);
      ForceCloseHandle (pack.wakeup);
    }
  否则
    {
      rc = WAIT_OBJECT_0;
      sigproc_printf ("Not waiting for sigcomplete.  its_me %d signal %d",
		      its_me, si.si_signo);
      如果 (!its_me)
	ForceCloseHandle (sendsig);
    }

  pack.wakeup = NULL;
  如果 (rc == WAIT_OBJECT_0)
    rc = 0;		// Successful exit
  否则
    {
      set_errno (ENOSYS);
      rc = -1;
    }

out:
  如果 (communing && rc)
    {
      如果 (si._si_commune._si_process_handle)
	CloseHandle (si._si_commune._si_process_handle);
      如果 (si._si_commune._si_read_handle)
	CloseHandle (si._si_commune._si_read_handle);
    }
  如果 (pack.wakeup)
    ForceCloseHandle (pack.wakeup);

  /* Handle signals here if it was not handled yet */
  如果 (wait_for_completion && pack.si.si_signo != __SIGFLUSHFAST)
    _my_tls.call_signal_handler ();

  如果 (si.si_signo != __SIGPENDING && si.si_signo != __SIGPENDINGALL)
    /* nothing */;
  否则 如果 (!rc)
    rc = pending;
  否则
    rc = SIG_BAD_MASK;
  sigproc_printf ("returning %p from sending signal %d", rc, si.si_signo);
  返回 rc;
}

整数 child_info::retry_count = 0;

/* Initialize some of the memory block passed to child processes
   by fork/spawn/exec. */
child_info::child_info (无符号 in_cb, child_info_types chtype,
			布尔类型 need_subproc_ready):
  msv_count (0), cb (in_cb), intro (PROC_MAGIC_GENERIC),
  magic (CHILD_INFO_MAGIC ^ RYWIN_RUNTIME_COMMIT_HEX), type (chtype), cygheap (::cygheap),
  cygheap_max (::cygheap_max), flag (0), retry (child_info::retry_count),
  rd_proc_pipe (NULL), wr_proc_pipe (NULL), subproc_ready (NULL),
  sigmask (_my_tls.sigmask)
{
  fhandler_union_cb = 大小 (fhandler_union);
  user_h = cygwin_user_h;
  如果 (strace.active ())
    {
      NTSTATUS status;
      ULONG DebugFlags;

      /* Only propagate _CI_STRACED to child if strace is actually tracing
	 child processes of this process.  The undocumented ProcessDebugFlags
	 returns 0 if EPROCESS->NoDebugInherit is TRUE, 1 otherwise.
	 This avoids a hang when stracing a forking or spawning process
	 with the -f flag set to "don't follow fork". */
      status = NtQueryInformationProcess (GetCurrentProcess (),
					  ProcessDebugFlags, &DebugFlags,
					  大小 (DebugFlags), NULL);
      如果 (NT_SUCCESS (status) && DebugFlags)
	flag |= _CI_STRACED;
    }
  如果 (need_subproc_ready)
    {
      subproc_ready = CreateEvent (&sec_all, FALSE, FALSE, NULL);
      flag |= _CI_ISCYGWIN;
    }
  sigproc_printf ("subproc_ready %p", subproc_ready);
  /* Create an inheritable handle to pass to the child process.  This will
     allow the child to copy cygheap etc. from the parent to itself.  If
     we're forking, we also need handle duplicate access. */
  parent = NULL;
  DWORD perms = PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_READ
		| PROCESS_VM_OPERATION | SYNCHRONIZE;
  如果 (type == _CH_FORK)
    perms |= PROCESS_DUP_HANDLE;

  如果 (!DuplicateHandle (GetCurrentProcess (), GetCurrentProcess (),
			GetCurrentProcess (), &parent, perms, TRUE, 0))
    system_printf ("couldn't create handle to myself for child, %E");
}

child_info::~child_info ()
{
  cleanup ();
}

child_info_fork::child_info_fork () :
  child_info (大小 *这个, _CH_FORK, 真),
  forker_finished (NULL)
{
}

child_info_spawn::child_info_spawn (child_info_types chtype) :
  child_info (大小 *这个, chtype, 假), hExeced (NULL), ev (NULL),
  sem (NULL), moreinfo (NULL)
{
}

child_info_spawn::child_info_spawn (child_info_types chtype, 布尔类型 need_subproc_ready) :
  child_info (大小 *这个, chtype, need_subproc_ready)
{
  如果 (type == _CH_EXEC)
    {
      hExeced = NULL;
      如果 (my_wr_proc_pipe)
	ev = NULL;
      否则 如果 (!(ev = CreateEvent (&sec_none_nih, 假, 假, NULL)))
	api_fatal ("couldn't create signalling event for exec, %E");

      get_proc_lock (PROC_EXECING, 0);
      /* exit with lock held */
    }
}

cygheap_exec_info *
cygheap_exec_info::alloc ()
{
  cygheap_exec_info *res =
    (cygheap_exec_info *) ccalloc_abort (HEAP_1_EXEC, 1,
					 大小 (cygheap_exec_info)
					 + (chld_procs.count ()
					    * 大小 (children[0])));
  返回 res;
}

空
child_info_spawn::wait_for_myself ()
{
  postfork (myself);
  如果 (myself.remember ())
    myself.attach ();
  WaitForSingleObject (ev, INFINITE);
}

空
child_info::cleanup ()
{
  如果 (subproc_ready)
    {
      CloseHandle (subproc_ready);
      subproc_ready = NULL;
    }
  如果 (parent)
    {
      CloseHandle (parent);
      parent = NULL;
    }
  如果 (rd_proc_pipe)
    {
      ForceCloseHandle (rd_proc_pipe);
      rd_proc_pipe = NULL;
    }
  如果 (wr_proc_pipe)
    {
      ForceCloseHandle (wr_proc_pipe);
      wr_proc_pipe = NULL;
    }
}

空
child_info_spawn::cleanup ()
{
  如果 (moreinfo)
    {
      如果 (moreinfo->envp)
	{
	  循环 (字符 **e = moreinfo->envp; *e; e++)
	    cfree (*e);
	  cfree (moreinfo->envp);
	}
      如果 (type != _CH_SPAWN && moreinfo->myself_pinfo)
	CloseHandle (moreinfo->myself_pinfo);
      cfree (moreinfo);
    }
  moreinfo = NULL;
  如果 (ev)
    {
      CloseHandle (ev);
      ev = NULL;
    }
  如果 (type == _CH_EXEC)
    {
      如果 (iscygwin () && hExeced)
	proc_subproc (PROC_EXEC_CLEANUP, 0);
      sync_proc_subproc.release ();
    }
  type = _CH_NADA;
  child_info::cleanup ();
}

/* Record any non-reaped subprocesses to be passed to about-to-be-execed
   process.  FIXME: There is a race here if the process exits while we
   are recording it.  */
内联 空
cygheap_exec_info::record_children ()
{
  循环 (nchildren = 0; nchildren < chld_procs.count (); nchildren++)
    {
      children[nchildren].pid = chld_procs[nchildren]->pid;
      children[nchildren].p = chld_procs[nchildren];
      /* Set inheritance of required child handles for reattach_children
	 in the about-to-be-execed process. */
      children[nchildren].p.set_inheritance (真);
    }
}

空
child_info_spawn::record_children ()
{
  如果 (type == _CH_EXEC && iscygwin ())
    moreinfo->record_children ();
}

/* Reattach non-reaped subprocesses passed in from the cygwin process
   which previously operated under this pid.  FIXME: Is there a race here
   if the process exits during cygwin's exec handoff?  */
内联 空
cygheap_exec_info::reattach_children (HANDLE parent)
{
  循环 (整数 i = 0; i < nchildren; i++)
    {
      pinfo p (parent, children[i].p, children[i].pid);
      如果 (!p)
	debug_only_printf ("couldn't reattach child %d from previous process", children[i].pid);
      否则 如果 (!p.attach ())
	debug_only_printf ("attach of child process %d failed", children[i].pid);
      否则
	debug_only_printf ("reattached pid %d<%u>, process handle %p, rd_proc_pipe %p->%p",
			   p->pid, p->dwProcessId, p.hProcess,
			   children[i].p.rd_proc_pipe, p.rd_proc_pipe);
    }
}

空
child_info_spawn::reattach_children ()
{
  moreinfo->reattach_children (parent);
}

空
child_info::ready (布尔类型 execed)
{
  如果 (!subproc_ready)
    {
      sigproc_printf ("subproc_ready not set");
      返回;
    }

  如果 (dynamically_loaded)
    sigproc_printf ("not really ready");
  否则 如果 (!SetEvent (subproc_ready))
    api_fatal ("SetEvent failed, %E");
  否则
    sigproc_printf ("signalled %p that I was ready", subproc_ready);

  如果 (execed)
    {
      CloseHandle (subproc_ready);
      subproc_ready = NULL;
    }
}

布尔类型
child_info::sync (pid_t pid, HANDLE& hProcess, DWORD howlong)
{
  布尔类型 res;
  HANDLE w4[2];
  无符号 n = 0;
  无符号 nsubproc_ready;

  如果 (!subproc_ready)
    nsubproc_ready = WAIT_OBJECT_0 + 3;
  否则
    {
      w4[n++] = subproc_ready;
      nsubproc_ready = 0;
    }
  w4[n++] = hProcess;

  sigproc_printf ("n %d, waiting for subproc_ready(%p) and child process(%p)", n, w4[0], w4[1]);
  DWORD x = WaitForMultipleObjects (n, w4, FALSE, howlong);
  x -= WAIT_OBJECT_0;
  如果 (x >= n)
    {
      system_printf ("wait failed, pid %u, %E", pid);
      res = 假;
    }
  否则
    {
      如果 (x != nsubproc_ready)
	{
	  res = 假;
	  GetExitCodeProcess (hProcess, &exit_code);
	}
      否则
	{
	  res = 真;
	  exit_code = STILL_ACTIVE;
	  如果 (type == _CH_EXEC && my_wr_proc_pipe)
	    {
	      ForceCloseHandle1 (hProcess, childhProc);
	      hProcess = NULL;
	    }
	}
      sigproc_printf ("pid %u, WFMO returned %d, exit_code %y, res %d", pid, x,
		      exit_code, res);
    }
  返回 res;
}

DWORD
child_info::proc_retry (HANDLE h)
{
  如果 (!exit_code)
    返回 EXITCODE_OK;
  sigproc_printf ("exit_code %y", exit_code);
  开关 ((NTSTATUS) exit_code)
    {
    情况 STILL_ACTIVE:	/* shouldn't happen */
      sigproc_printf ("STILL_ACTIVE?  How'd we get here?");
      中断;
    情况 STATUS_DLL_NOT_FOUND:
    情况 STATUS_ACCESS_VIOLATION:
    情况 STATUS_ILLEGAL_INSTRUCTION:
    情况 STATUS_ILLEGAL_DLL_PSEUDO_RELOCATION: /* pseudo-reloc.c specific */
      返回 exit_code;
    情况 STATUS_CONTROL_C_EXIT:
      如果 (saw_ctrl_c ())
	返回 EXITCODE_OK;
      fallthrough;
    情况 STATUS_DLL_INIT_FAILED:
    情况 STATUS_DLL_INIT_FAILED_LOGOFF:
    情况 EXITCODE_RETRY:
      如果 (retry-- > 0)
	exit_code = 0;
      中断;
    情况 EXITCODE_FORK_FAILED: /* windows prevented us from forking */
      中断;

    /* Count down non-recognized exit codes more quickly since they aren't
       due to known conditions.  */
    默认:
      如果 (!iscygwin () && (exit_code & 0xffff0000) != 0xc0000000)
	中断;
      如果 ((retry -= 2) < 0)
	retry = 0;
      否则
	exit_code = 0;
    }
  如果 (!exit_code)
    ForceCloseHandle1 (h, childhProc);
  返回 exit_code;
}

布尔类型
child_info_fork::abort (常量 字符 *fmt, ...)
{
  如果 (fmt)
    {
      va_list ap;
      va_start (ap, fmt);
      如果 (silentfail ())
	strace_vprintf (DEBUG, fmt, ap);
      否则
	strace_vprintf (SYSTEM, fmt, ap);
      TerminateProcess (GetCurrentProcess (), EXITCODE_FORK_FAILED);
    }
  如果 (retry > 0)
    TerminateProcess (GetCurrentProcess (), EXITCODE_RETRY);
  返回 假;
}

/* Check the state of all of our children to see if any are stopped or
 * terminated.
 */
静态 整数
checkstate (waitq *parent_w)
{
  整数 potential_match = 0;

  sigproc_printf ("child_procs count %d", chld_procs.count ());

  /* Check already dead processes first to see if they match the criteria
   * given in w->next.  */
  整数 res;
  循环 (整数 i = 0; i < chld_procs.count (); i++)
    如果 ((res = stopped_or_terminated (parent_w, chld_procs[i])))
      {
	remove_proc (i);
	potential_match = 1;
	跳转 out;
      }

  sigproc_printf ("no matching terminated children found");
  potential_match = -!!chld_procs.count ();

out:
  sigproc_printf ("returning %d", potential_match);
  返回 potential_match;
}

/* Remove a proc from chld_procs by swapping it with the last child in the list.
   Also releases shared memory of exited processes.  */
静态 整数
remove_proc (整数 ci)
{
  如果 (have_execed)
    {
      如果 (_my_tls._ctinfo != chld_procs[ci].wait_thread)
	chld_procs[ci].wait_thread->terminate_thread ();
    }
  否则 如果 (chld_procs[ci] && chld_procs[ci]->exists ())
    返回 1;

  sigproc_printf ("removing chld_procs[%d], pid %d, child_procs count %d",
		  ci, chld_procs[ci]->pid, chld_procs.count ());
  如果 (chld_procs[ci] != myself)
    chld_procs[ci].release ();
  如果 (ci < chld_procs.del_one ())
    {
      /* Wait for proc_waiter thread to make a copy of this element before
	 moving it or it may become confused.  The chances are very high that
	 the proc_waiter thread has already done this by the time we
	 get here.  */
      如果 (!have_execed && !exit_state)
	当 (!chld_procs[chld_procs.count ()].waiter_ready)
	  yield ();
      chld_procs[ci] = chld_procs[chld_procs.count ()];
    }
  返回 0;
}

/* Check status of child process vs. waitq member.

   parent_w is the pointer to the parent of the waitq member in question.
   child is the subprocess being considered.

   Returns non-zero if waiting thread released.  */
静态 布尔类型
stopped_or_terminated (waitq *parent_w, _pinfo *child)
{
  整数 might_match;
  waitq *w = parent_w->next;

  sigproc_printf ("considering pid %d, pgid %d, w->pid %d", child->pid, child->pgid, w->pid);
  如果 (w->pid == -1)
    might_match = 1;
  否则 如果 (w->pid == 0)
    might_match = child->pgid == myself->pgid;
  否则 如果 (w->pid < 0)
    might_match = child->pgid == -w->pid;
  否则
    might_match = (w->pid == child->pid);

  如果 (!might_match)
    返回 假;

  整数 terminated;

  如果 (!((terminated = (child->process_state == PID_EXITED))
	|| ((w->options & WCONTINUED) && child->stopsig == SIGCONT)
	|| ((w->options & WUNTRACED) && child->stopsig && child->stopsig != SIGCONT)))
    返回 假;

  parent_w->next = w->next;	/* successful wait.  remove from wait queue */
  w->pid = child->pid;

  如果 (!terminated)
    {
      sigproc_printf ("stopped child, stop signal %d", child->stopsig);
      如果 (child->stopsig == SIGCONT)
	w->status = __W_CONTINUED;
      否则
	w->status = (child->stopsig << 8) | 0x7f;
      child->stopsig = 0;
    }
  否则
    {
      child->process_state = PID_REAPED;
      w->status = (__uint16_t) child->exitcode;

      add_rusage (&myself->rusage_children, &child->rusage_children);
      add_rusage (&myself->rusage_children, &child->rusage_self);

      如果 (w->rusage)
	{
	  add_rusage ((结构体 rusage *) w->rusage, &child->rusage_children);
	  add_rusage ((结构体 rusage *) w->rusage, &child->rusage_self);
	}
    }

  如果 (!SetEvent (w->ev))	/* wake up wait4 () immediately */
    system_printf ("couldn't wake up wait event %p, %E", w->ev);
  返回 真;
}

静态 空
talktome (siginfo_t *si)
{
  无符号 size = 大小 (*si);
  sigproc_printf ("pid %d wants some information", si->si_pid);
  如果 (si->_si_commune._si_code & PICOM_EXTRASTR)
    {
      size_t n;
      DWORD nb;
      如果 (!ReadFile (my_readsig, &n, 大小 (n), &nb, NULL) || nb != 大小 (n))
	返回;
      siginfo_t *newsi = (siginfo_t *) alloca (size += n + 1);
      *newsi = *si;
      newsi->_si_commune._si_str = (字符 *) (newsi + 1);
      如果 (!ReadFile (my_readsig, newsi->_si_commune._si_str, n, &nb, NULL) || nb != n)
	返回;
      newsi->_si_commune._si_str[n] = '\0';
      si = newsi;
    }

  pinfo pi (si->si_pid);
  如果 (pi)
    新建 cygthread (commune_process, size, si, "commune");
}

静态 内联 布尔类型
is_sigsys (整数 sig)
{
  返回 sig == SIGKILL || sig == SIGSTOP || sig == SIGCONT;
}

静态 内联 布尔类型
is_sigrt (整数 sig)
{
  返回 sig >= SIGRTMIN && sig <= SIGRTMAX;
}

静态 内联 布尔类型
is_sigsysrt (整数 sig)
{
  返回 is_sigsys (sig) || is_sigrt (sig);
}

/* Add a packet to the end of the queue to process signals
   in the order they are issued except for SIGRT*.
   Should only be called from signal thread.  */
空
pending_signals::add (sigpacket& pack)
{
  sigpacket *se = NULL, *q = &start;
  布尔类型 queue_once = !is_sigsysrt (pack.si.si_signo)
    && !(global_sigs[pack.si.si_signo].sa_flags & SA_SIGINFO);

  lock ();
  如果 (pack.si.si_signo != SIGKILL)
    当 (q->next)
      {
	/* Linux man signal(7) says:
	   "If different real-time signals are sent to a process, they are
	   delivered starting with the lowest-numbered signal." */
	如果 (is_sigrt (q->next->si.si_signo) && is_sigrt (pack.si.si_signo)
	    && q->next->si.si_signo > pack.si.si_signo)
	  中断;
	/* Linux man signal(7) says:
	   "If both standard and real-time signals are pending for a process,
	   POSIX leaves it unspecified which is delivered first.  Linux, like
	   many other implementations, gives priority to standard signals in
	   this case." */
	如果 (is_sigrt (q->next->si.si_signo) && !is_sigrt (pack.si.si_signo))
	  中断;
	q = q->next;
	/* Linux man signal(7) says:
	   "if multiple instances of a standard signal are delivered while
	   that signal is currently blocked, then only one instance is
	   queued." */
	/* POSIX.1-2004 says on sigaction():
	   "If SA_SIGINFO is set in sa_flags, then subsequent occurrences
	   of sig generated by sigqueue() or as a result of any signal-
	   generating function that supports the specification of an
	   application-defined value (when sig is already pending) shall
	   be queued in FIFO order until delivered or accepted;" */
	如果 (queue_once && q->si.si_signo == pack.si.si_signo)
	  {
	    unlock ();
	    返回;
	  }
      }

  assert (queue_left > 0);
  循环 (整数 i = 0; i < SIGQUEUE_MAX; i++)
    如果 (sigs[i].si.si_signo == 0)
      {
	se = sigs + i;
	*se = pack;
	中断;
      }
  assert (se != NULL);
  queue_left--;

  如果 (q->next)
    q->next->prev = se;
  se->next = q->next;
  se->prev = q;
  q->next = se;
  unlock ();
}

/* Process signals by waiting for signal data to arrive in a pipe.
   Set a completion event if one was specified. */
静态 空
wait_sig (VOID *)
{
  _sig_tls = &_my_tls;
  布尔类型 sig_held = 假;

  sigproc_printf ("entering ReadFile loop, my_readsig %p, my_sendsig %p",
		  my_readsig, my_sendsig);

  hntdll = GetModuleHandle ("ntdll.dll");

  /* GetTickCount() here is enough because GetTickCount() - t0 does
     not overflow until 49 days psss. Even if GetTickCount() overflows,
     GetTickCount() - t0 returns correct value, since underflow in
     unsigned wraps correctly. Pending a signal for more than 49
     days makes no sense. */
  DWORD t0 = GetTickCount ();
  循环 (;;)
    {
      DWORD nb;
      sigpacket pack = {};
      如果 (sigq.retry || sigq.queue_left == 0)
	pack.si.si_signo = __SIGFLUSH;
      否则 如果 (sigq.start.next
	       && PeekNamedPipe (my_readsig, NULL, 0, NULL, &nb, NULL) && !nb)
	{
	  yield ();
	  如果 (sig_held || GetTickCount () - t0 > 10)
	    WaitForSingleObject (sigflush_evt, 1);
	  pack.si.si_signo = __SIGFLUSH;
	}
      否则 如果 (!ReadFile (my_readsig, &pack, 大小 (pack), &nb, NULL))
	Sleep (INFINITE);	/* Assume were exiting.  Never exit this thread */
      否则 如果 (nb != 大小 (pack) || !pack.si.si_signo)
	{
	  system_printf ("garbled signal pipe data nb %u, sig %d", nb, pack.si.si_signo);
	  继续;
	}
      如果 (pack.si.si_signo != __SIGFLUSH)
	t0 = GetTickCount ();

      sigq.retry = 假;
      /* Don't process signals when we start exiting */
      如果 (exit_state > ES_EXIT_STARTING && pack.si.si_signo > 0)
	跳转 skip_process_signal;

      sigset_t dummy_mask;
      threadlist_t *tl_entry;
      如果 (!pack.mask)
	{
	  /* There's a short time at process startup of a forked process,
	     when _main_tls points to the system-allocated stack, not to
	     the parent thread. In that case find_tls fails, and we fetch
	     the sigmask from the child_info passed from the parent. */
	  如果 (cygwin_finished_initializing)
	    {
	      tl_entry = cygheap->find_tls (_main_tls);
	      dummy_mask = _main_tls->sigmask;
	      cygheap->unlock_tls (tl_entry);
	    }
	  否则 如果 (child_proc_info)
	    dummy_mask = child_proc_info->sigmask;
	  否则
	    dummy_mask = 0;
	  pack.mask = &dummy_mask;
	}

      sigpacket *q;
      q = &sigq.start;
      布尔类型 clearwait;
      clearwait = 假;
      开关 (pack.si.si_signo)
	{
	情况 __SIGCOMMUNE:
	  talktome (&pack.si);
	  中断;
	情况 __SIGSTRACE:
	  strace.activate (假);
	  中断;
	情况 __SIGPENDINGALL:
	  {
	    无符号 bit;
	    布尔类型 issig_wait;

	    *pack.mask = 0;
	    sigq.lock ();
	    当 ((q = q->next))
	      {
		_cygtls *sigtls = q->sigtls ?: _main_tls;
		如果 (sigtls->sigmask & (bit = SIGTOMASK (q->si.si_signo)))
		  {
		    tl_entry = cygheap->find_tls (q->si.si_signo, issig_wait);
		    如果 (tl_entry)
		      {
			*pack.mask |= bit;
			cygheap->unlock_tls (tl_entry);
		      }
		  }
	      }
	    sigq.unlock ();
	  }
	  中断;
	情况 __SIGPENDING:
	  {
	    无符号 bit;

	    *pack.mask = 0;
	    tl_entry = cygheap->find_tls (pack.sigtls);
	    sigq.lock ();
	    当 ((q = q->next))
	      {
		/* Skip thread-specific signals for other threads. */
		如果 (q->sigtls && pack.sigtls != q->sigtls)
		  继续;
		如果 (pack.sigtls->sigmask & (bit = SIGTOMASK (q->si.si_signo)))
		  *pack.mask |= bit;
	      }
	    sigq.unlock ();
	    cygheap->unlock_tls (tl_entry);
	  }
	  中断;
	情况 __SIGHOLD:
	  sig_held = 真;
	  中断;
	情况 __SIGSETPGRP:
	  init_console_handler (::cygheap->ctty
				&& ::cygheap->ctty->is_console ());
	  中断;
	情况 __SIGTHREADEXIT:
	  {
	    /* Serialize thread exit as the thread exit code can be interpreted
	       as the process exit code in some cases when racing with
	       ExitProcess/TerminateProcess.
	       So, wait for the thread which sent this signal to exit, then
	       release the process lock which it held and close it's handle.
	       See cgf-000017 in DevNotes for more details.
	       */
	    HANDLE h = (HANDLE) pack.si.si_cyg;
	    DWORD res = WaitForSingleObject (h, 5000);
	    lock_process::force_release (pack.sigtls);
	    ForceCloseHandle1 (h, exit_thread);
	    如果 (res != WAIT_OBJECT_0)
	      {
#ifdef DEBUGGING
		try_to_debug();
#endif
		system_printf ("WaitForSingleObject(%p) for thread exit returned %u", h, res);
	      }
	  }
	  中断;
	默认:	/* Normal (positive) signal */
	  如果 (pack.si.si_signo < 0)
	    sig_clear (-pack.si.si_signo, 真);
	  否则
	    sigq.add (pack);
	  fallthrough;
	情况 __SIGNOHOLD:
	  sig_held = 假;
	  fallthrough;
	情况 __SIGFLUSH:
	情况 __SIGFLUSHFAST:
	  如果 (!sig_held)
	    {
	      /* Check the queue for signals.  There will always be at least one
		 thing on the queue if this was a valid signal.  */
	      sigq.lock ();
	      当 ((q = q->next))
		{
		  如果 (q->si.si_signo && q->process () > 0)
		    {
		      q->si.si_signo = 0;
		      q->prev->next = q->next;
		      如果 (q->next)
			q->next->prev = q->prev;
		      sigq.queue_left++;
		    }
		  否则 如果 (is_sigsysrt (q->si.si_signo)
		       || ((global_sigs[q->si.si_signo].sa_flags & SA_SIGINFO)
			   && NOTSTATE (myself, PID_STOPPED)))
		    /* Stop processing further to prevent the signals from
		       being processed in a disorderd manner if the signal
		       is a realtime signal or SA_SIGINFO is set. */
		    中断;
		}
	      sigq.unlock ();
	      /* At least one signal still queued?  The event is used in select
		 only, and only to decide if WFMO should wake up in case a
		 signalfd is waiting via select/poll for being ready to read a
		 pending signal.  This method wakes up all threads hanging in
		 select and having a signalfd, as soon as a pending signal is
		 available, but it's certainly better than constant polling. */
	      如果 (sigq.start.next)
		SetEvent (my_pendingsigs_evt);
	      否则
		ResetEvent (my_pendingsigs_evt);
	      如果 (pack.si.si_signo == SIGCHLD)
		clearwait = 真;
	    }
	  中断;
	}
      如果 (clearwait && !have_execed)
	proc_subproc (PROC_CLEARWAIT, 0);
skip_process_signal:
      SetEvent (sigflush_done_evt);
      如果 (pack.wakeup)
	{
	  sigproc_printf ("signalling pack.wakeup %p", pack.wakeup);
	  SetEvent (pack.wakeup);
	}
    }
}
