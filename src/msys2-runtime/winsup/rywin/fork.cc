/* fork.cc

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include <stdio.h>
#include <unistd.h>
#include <stdlib.h>
#include "cygerrno.h"
#include "sigproc.h"
#include "pinfo.h"
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#include "child_info.h"
#include "cygtls.h"
#include "tls_pbuf.h"
#include "shared_info.h"
#include "dll_init.h"
#include "cygmalloc.h"
#include "ntdll.h"

#define NPIDS_HELD 4

/* Timeout to wait for child to start, parent to init child, etc.  */
/* FIXME: Once things stabilize, bump up to a few minutes.  */
#define FORK_WAIT_TIMEOUT (300 * 1000)     /* 300 seconds */

静态 整数 dofork (空 **proc, 布尔类型 *with_forkables);
类 frok
{
  frok (布尔类型 *forkables)
    : with_forkables (forkables)
  {}
  布尔类型 *with_forkables;
  布尔类型 load_dlls;
  child_info_fork ch;
  常量 字符 *errmsg;
  整数 child_pid;
  整数 this_errno;
  HANDLE hchild;
  整数 parent (易变 字符 *here);
  整数 child (易变 字符 *here);
  布尔类型 error (常量 字符 *fmt, ...);
  友元 整数 dofork (空 **proc, 布尔类型 *with_forkables);
};

静态 空
resume_child (HANDLE forker_finished)
{
  SetEvent (forker_finished);
  debug_printf ("signalled child");
  返回;
}

/* Notify parent that it is time for the next step. */
静态 空
sync_with_parent (常量 字符 *s, 布尔类型 hang_self)
{
  debug_printf ("signalling parent: %s", s);
  fork_info->ready (假);
  如果 (hang_self)
    {
      HANDLE h = fork_info->forker_finished;
      /* Wait for the parent to fill in our stack and heap.
	 Don't wait forever here.  If our parent dies we don't want to clog
	 the system.  If the wait fails, we really can't continue so exit.  */
      DWORD psync_rc = WaitForSingleObject (h, FORK_WAIT_TIMEOUT);
      debug_printf ("awake");
      开关 (psync_rc)
	{
	情况 WAIT_TIMEOUT:
	  api_fatal ("WFSO timed out %s", s);
	  中断;
	情况 WAIT_FAILED:
	  如果 (GetLastError () == ERROR_INVALID_HANDLE &&
	      WaitForSingleObject (fork_info->forker_finished, 1) != WAIT_FAILED)
	    中断;
	  api_fatal ("WFSO failed %s, fork_finished %p, %E", s,
		     fork_info->forker_finished);
	  中断;
	默认:
	  debug_printf ("no problems");
	  中断;
	}
    }
}

布尔类型
frok::error (常量 字符 *fmt, ...)
{
  DWORD exit_code = ch.exit_code;
  如果 (!exit_code && hchild)
    {
      exit_code = ch.proc_retry (hchild);
      如果 (!exit_code)
	返回 假;
    }
  如果 (exit_code != EXITCODE_FORK_FAILED)
    {
      va_list ap;
      静态 字符 buf[NT_MAX_PATH + 256];
      va_start (ap, fmt);
      __small_vsprintf (buf, fmt, ap);
      errmsg = buf;
    }
  返回 真;
}

/* Set up a pipe which will track the life of a "pid" through
   even after we've exec'ed.  */
空
child_info::prefork (布尔类型 detached)
{
  如果 (!detached)
    {
      如果 (!CreatePipe (&rd_proc_pipe, &wr_proc_pipe, &sec_none_nih, 16))
	api_fatal ("prefork: couldn't create pipe process tracker, %E");

      如果 (!SetHandleInformation (wr_proc_pipe, HANDLE_FLAG_INHERIT,
				 HANDLE_FLAG_INHERIT))
	api_fatal ("prefork: couldn't set process pipe(%p) inherit state, %E",
		   wr_proc_pipe);
      ProtectHandle1 (rd_proc_pipe, rd_proc_pipe);
      ProtectHandle1 (wr_proc_pipe, wr_proc_pipe);
    }
}

整数
frok::child (易变 字符 *here)
{
  HANDLE& hParent = ch.parent;

  sync_with_parent ("after longjmp", 真);
  debug_printf ("child is running.  pid %d, ppid %d, stack here %p",
		myself->pid, myself->ppid, __builtin_frame_address (0));
  sigproc_printf ("hParent %p, load_dlls %d", hParent, load_dlls);

  /* Make sure threadinfo information is properly set up. */
  如果 (&_my_tls != _main_tls)
    {
      _main_tls = &_my_tls;
      _main_tls->init_thread (NULL, NULL);
    }

  set_cygwin_privileges (hProcToken);
  clear_procimptoken ();
  cygheap->user.reimpersonate ();

#ifdef DEBUGGING
  如果 (GetEnvironmentVariableA ("FORKDEBUG", NULL, 0))
    try_to_debug ();
  字符 buf[80];
  /* This is useful for debugging fork problems.  Use gdb to attach to
     the pid reported here. */
  如果 (GetEnvironmentVariableA ("CYGWIN_FORK_SLEEP", buf, 大小 (buf)))
    {
      small_printf ("Sleeping %d after fork, pid %u\n", atoi (buf), GetCurrentProcessId ());
      Sleep (atoi (buf));
    }
#endif

  /* Incredible but true:  If we use sockets and SYSV IPC shared memory,
     there's a good chance that a duplicated socket in the child occupies
     memory which is needed to duplicate shared memory from the parent
     process, if the shared memory hasn't been duplicated already.
     The same goes very likely for "normal" mmap shared memory, too, but
     with SYSV IPC it was the first time observed.  So, *never* fixup
     fdtab before fixing up shared memory. */
  如果 (fixup_shms_after_fork ())
    api_fatal ("recreate_shm areas after fork failed");

  /* load dynamic dlls, if any, re-track main-executable and cygwin1.dll */
  dlls.load_after_fork (hParent);

  cygheap->fdtab.fixup_after_fork (hParent);

  /* Signal that we have successfully initialized, so the parent can
     - transfer data/bss for dynamically loaded dlls (if any), or
     - terminate the current fork call even if the child is initialized. */
  sync_with_parent ("performed fork fixups and dynamic dll loading", 真);

  ForceCloseHandle1 (fork_info->forker_finished, forker_finished);

  cygbench ("fork-child");
  ld_preload ();
  fixup_hooks_after_fork ();
  _my_tls.fixup_after_fork ();
  /* Clear this or the destructor will close them.  In the case of
     rd_proc_pipe that would be an invalid handle.  In the case of
     wr_proc_pipe it would be == my_wr_proc_pipe.  Both would be bad. */
  ch.rd_proc_pipe = ch.wr_proc_pipe = NULL;
  CloseHandle (hParent);
  hParent = NULL;
  cygwin_finished_initializing = 真;
  pthread::atforkchild ();
  返回 0;
}

整数
frok::parent (易变 字符 *stack_here)
{
  HANDLE forker_finished;
  DWORD rc;
  child_pid = -1;
  this_errno = 0;
  布尔类型 fix_impersonation = 假;
  pinfo child;

  /* Inherit scheduling parameters by default. */
  整数 child_nice = myself->nice;
  整数 child_sched_policy = myself->sched_policy;
  整数 c_flags = 0;

  /* Handle SCHED_RESET_ON_FORK flag. */
  如果 (myself->sched_reset_on_fork)
    {
      布尔类型 batch = (myself->sched_policy == SCHED_BATCH);
      布尔类型 idle = (myself->sched_policy == SCHED_IDLE);
      布尔类型 set_prio = 假;
      /* Reset negative nice values to zero. */
      如果 (myself->nice < 0)
	{
	  child_nice = 0;
	  set_prio = !idle;
	}
      /* Reset realtime policies to SCHED_OTHER. */
      如果 (!(myself->sched_policy == SCHED_OTHER || batch || idle))
	{
	  child_sched_policy = SCHED_OTHER;
	  set_prio = 真;
	}
      如果 (set_prio)
	c_flags = nice_to_winprio (child_nice, batch);
    }

  /* Always request a priority because otherwise anything above
     NORMAL_PRIORITY_CLASS would not be inherited. */
  如果 (!c_flags)
    c_flags = GetPriorityClass (GetCurrentProcess ());
  debug_printf ("priority class %d", c_flags);
  /* Per MSDN, this must be specified even if lpEnvironment is set to NULL,
     otherwise UNICODE characters in the parent environment are not copied
     correctly to the child.  Omitting it may scramble %PATH% on non-English
     systems. */
  c_flags |= CREATE_UNICODE_ENVIRONMENT;

  errmsg = NULL;
  hchild = NULL;

  /* If we don't have a console, then don't create a console for the
     child either.  */
  HANDLE console_handle = CreateFile ("CONOUT$", GENERIC_WRITE,
				      FILE_SHARE_READ | FILE_SHARE_WRITE,
				      &sec_none_nih, OPEN_EXISTING,
				      FILE_ATTRIBUTE_NORMAL, NULL);

  如果 (console_handle != INVALID_HANDLE_VALUE)
    CloseHandle (console_handle);
  否则
    c_flags |= DETACHED_PROCESS;

  /* Some file types (currently only sockets) need extra effort in the
     parent after CreateProcess and before copying the datastructures
     to the child. So we have to start the child in suspend state,
     unfortunately, to avoid a race condition. */
  如果 (cygheap->fdtab.need_fixup_before ())
    c_flags |= CREATE_SUSPENDED;

  /* Remember if we need to load dynamically linked dlls.
     We do this here so that this information will be available
     in the parent and, when the stack is copied, in the child. */
  load_dlls = dlls.reload_on_fork && dlls.loaded_dlls;

  forker_finished = CreateEvent (&sec_all, FALSE, FALSE, NULL);
  如果 (forker_finished == NULL)
    {
      this_errno = geterrno_from_win_error ();
      error ("unable to allocate forker_finished event");
      返回 -1;
    }

  ProtectHandleINH (forker_finished);

  ch.forker_finished = forker_finished;

  ch.stackbase = NtCurrentTeb ()->Tib.StackBase;
  ch.stackaddr = NtCurrentTeb ()->DeallocationStack;
  如果 (!ch.stackaddr)
    {
      /* If DeallocationStack is NULL, we're running on an application-provided
	 stack.  If so, the entire stack is committed anyway and StackLimit
	 points to the allocation address of the stack.  Mark in guardsize that
	 we must not set up guard pages. */
      ch.stackaddr = ch.stacklimit = NtCurrentTeb ()->Tib.StackLimit;
      ch.guardsize = (size_t) -1;
    }
  否则
    {
      /* Otherwise we're running on a system-allocated stack.  Since stack_here
	 is the address of the stack pointer we start the child with anyway, we
	 can set ch.stacklimit to this value rounded down to page size.  The
	 child will not need the rest of the stack anyway.  Guardsize depends
	 on whether we're running on a pthread or not.  If pthread, we fetch
	 the guardpage size from the pthread attribs, otherwise we use the
	 system default. */
      ch.stacklimit = (空 *) ((uintptr_t) stack_here & ~(wincap.page_size () - 1));
      ch.guardsize = (&_my_tls != _main_tls && _my_tls.tid)
		     ? _my_tls.tid->attr.guardsize
		     : wincap.def_guard_page_size ();
    }
  debug_printf ("stack - bottom %p, top %p, addr %p, guardsize %ly",
		ch.stackbase, ch.stacklimit, ch.stackaddr, ch.guardsize);

  PROCESS_INFORMATION pi;
  STARTUPINFOW si;

  memset (&si, 0, 大小 (si));
  si.cb = 大小 si;

  si.lpReserved2 = (LPBYTE) &ch;
  si.cbReserved2 = 大小 (ch);

  /* NEVER, EVER, call a function which in turn calls malloc&friends while this
     malloc lock is active! */
  __malloc_lock ();
  cygheap->lock ();
  布尔类型 locked = 真;

  /* Remove impersonation */
  cygheap->user.deimpersonate ();
  fix_impersonation = 真;
  ch.refresh_cygheap ();
  ch.prefork ();	/* set up process tracking pipes. */

  *with_forkables = dlls.setup_forkables (*with_forkables);

  ch.silentfail (!*with_forkables); /* fail silently without forkables */

  PSECURITY_ATTRIBUTES sa = (PSECURITY_ATTRIBUTES) alloca (1024);
  如果 (!sec_user_nih (sa, cygheap->user.saved_sid (),
		     well_known_authenticated_users_sid,
		     PROCESS_QUERY_LIMITED_INFORMATION))
    sa = &sec_none_nih;

  当 (1)
    {
      PCWCHAR forking_progname = NULL;
      如果 (dlls.main_executable)
        forking_progname = dll_list::buffered_shortname
			   (dlls.main_executable->forkedntname ());
      如果 (!forking_progname || !*forking_progname)
	forking_progname = myself->progname;

      syscall_printf ("CreateProcessW (%W, %W, 0, 0, 1, %y, 0, 0, %p, %p)",
		      forking_progname, myself->progname, c_flags, &si, &pi);

      hchild = NULL;
      /* cygwin1.dll may reuse the forking_progname buffer, even
	 in case of failure: don't reuse forking_progname later */
      rc = CreateProcessW (forking_progname,	/* image to run */
			   GetCommandLineW (),	/* Take same space for command
						   line as in parent to make
						   sure child stack is allocated
						   in the same memory location
						   as in parent. */
			   sa,
			   sa,
			   TRUE,		/* inherit handles */
			   c_flags,
			   NULL,		/* environ filled in later */
			   0,			/* use cwd */
			   &si,
			   &pi);

      如果 (rc)
	debug_printf ("forked pid %u", pi.dwProcessId);
      否则
	{
	  this_errno = geterrno_from_win_error ();
	  error ("CreateProcessW failed for '%W'", myself->progname);
	  dlls.release_forkables ();
	  memset (&pi, 0, 大小 (pi));
	  跳转 cleanup;
	}

      如果 (cygheap->fdtab.need_fixup_before ())
	{
	  cygheap->fdtab.fixup_before_fork (pi.dwProcessId);
	  ResumeThread (pi.hThread);
	}

      CloseHandle (pi.hThread);
      hchild = pi.hProcess;

      dlls.release_forkables ();

      /* Protect the handle but name it similarly to the way it will
	 be called in subproc handling. */
      ProtectHandle1 (hchild, childhProc);

      strace.write_childpid (pi.dwProcessId);

      /* Wait for subproc to initialize itself. */
      如果 (!ch.sync (pi.dwProcessId, hchild, FORK_WAIT_TIMEOUT))
	{
	  如果 (!error ("forked process %u died unexpectedly, retry %d, exit code %y",
		      pi.dwProcessId, ch.retry, ch.exit_code))
	    继续;
	  this_errno = EAGAIN;
	  跳转 cleanup;
	}
      中断;
    }

  /* Restore impersonation */
  cygheap->user.reimpersonate ();
  fix_impersonation = 假;

  child_pid = cygwin_pid (pi.dwProcessId);
  child.init (child_pid, PID_IN_USE | PID_NEW, NULL);

  如果 (!child)
    {
      this_errno = get_errno () == ENOMEM ? ENOMEM : EAGAIN;
      syscall_printf ("pinfo failed");
      跳转 cleanup;
    }

  child->nice = child_nice;
  child->sched_policy = child_sched_policy;
  child->sched_reset_on_fork = 假;

  /* Initialize things that are done later in dll_crt0_1 that aren't done
     for the forkee.  */
  wcscpy (child->progname, myself->progname);

  /* Fill in fields in the child's process table entry.  */
  child->dwProcessId = pi.dwProcessId;
  child.hProcess = hchild;
  ch.postfork (child);

  /* Hopefully, this will succeed.  The alternative to doing things this
     way is to reserve space prior to calling CreateProcess and then fill
     it in afterwards.  This requires more bookkeeping than I like, though,
     so we'll just do it the easy way.  So, terminate any child process if
     we can't actually record the pid in the internal table. */
  如果 (!child.remember ())
    {
      this_errno = EAGAIN;
#ifdef DEBUGGING0
      error ("child remember failed");
#endif
      跳转 cleanup;
    }

  /* CHILD IS STOPPED */
  debug_printf ("child is alive (but stopped)");


  /* Initialize, in order: stack, dll data, dll bss.
     data, bss, heap were done earlier (in dcrt0.cc)
     Note: variables marked as NO_COPY will not be copied since they are
     placed in a protected segment.  */

  常量 空 *impure_beg;
  常量 空 *impure_end;
  常量 字符 *impure;
  如果 (&_my_tls == _main_tls)
    impure_beg = impure_end = impure = NULL;
  否则
    {
      impure = "impure";
      impure_beg = _impure_ptr;
      impure_end = _impure_ptr + 1;
    }
  rc = child_copy (hchild, 真, !*with_forkables,
		   "stack", stack_here, ch.stackbase,
		   impure, impure_beg, impure_end,
		   NULL);

  cygheap->unlock ();
  __malloc_unlock ();
  locked = 假;
  如果 (!rc)
    {
      this_errno = get_errno ();
      error ("pid %u, exitval %p", pi.dwProcessId, ch.exit_code);
      跳转 cleanup;
    }

  /* Now fill data/bss of any DLLs that were linked into the program. */
  循环 (dll *d = dlls.istart (DLL_LINK); d; d = dlls.inext ())
    {
      debug_printf ("copying data/bss of a linked dll");
      如果 (!child_copy (hchild, 真, !*with_forkables,
		       "linked dll data", d->p.data_start, d->p.data_end,
		       "linked dll bss", d->p.bss_start, d->p.bss_end,
		       NULL))
	{
	  this_errno = get_errno ();
	  error ("couldn't copy linked dll data/bss");
	  跳转 cleanup;
	}
    }

  /* Start the child up, and then wait for it to
     perform fork fixups and dynamic dll loading (if any). */
  resume_child (forker_finished);
  如果 (!ch.sync (child->pid, hchild, FORK_WAIT_TIMEOUT))
    {
      this_errno = EAGAIN;
      error ("died waiting for dll loading");
      跳转 cleanup;
    }

  /* If DLLs were loaded in the parent, then the child has reloaded all
     of them and is now waiting to have all of the individual data and
     bss sections filled in. */
  如果 (load_dlls)
    {
      /* CHILD IS STOPPED */
      /* write memory of reloaded dlls */
      循环 (dll *d = dlls.istart (DLL_LOAD); d; d = dlls.inext ())
	{
	  debug_printf ("copying data/bss for a loaded dll");
	  如果 (!child_copy (hchild, 真, !*with_forkables,
			   "loaded dll data", d->p.data_start, d->p.data_end,
			   "loaded dll bss", d->p.bss_start, d->p.bss_end,
			   NULL))
	    {
	      this_errno = get_errno ();
#ifdef DEBUGGING
	      error ("copying data/bss for a loaded dll");
#endif
	      跳转 cleanup;
	    }
	}
    }

  /* Do not attach to the child before it has successfully initialized.
     Otherwise we may wait forever, or deliver an orphan SIGCHILD. */
  如果 (!child.attach ())
    {
      this_errno = EAGAIN;
#ifdef DEBUGGING0
      error ("child attach failed");
#endif
      跳转 cleanup;
    }

  /* Finally start the child up. */
  resume_child (forker_finished);

  ForceCloseHandle (forker_finished);
  forker_finished = NULL;

  返回 child_pid;

/* Common cleanup code for failure cases */
cleanup:
  /* release procinfo before hProcess in destructor */
  child.allow_remove ();

  如果 (fix_impersonation)
    cygheap->user.reimpersonate ();
  如果 (locked)
    {
      cygheap->unlock ();
      __malloc_unlock ();
    }

  /* Remember to de-allocate the fd table. */
  如果 (hchild)
    {
      TerminateProcess (hchild, 1);
      如果 (!child.hProcess) /* no child.procinfo */
	ForceCloseHandle1 (hchild, childhProc);
    }
  如果 (forker_finished)
    ForceCloseHandle (forker_finished);
  debug_printf ("returning -1");
  返回 -1;
}

外部 "C" 整数
fork ()
{
  布尔类型 with_forkables = 假; /* do not force hardlinks on first try */
  整数 res = dofork (NULL, &with_forkables);
  如果 (res >= 0)
    返回 res;
  如果 (with_forkables)
    返回 res; /* no need for second try when already enabled */
  with_forkables = 真; /* enable hardlinks for second try */
  返回 dofork (NULL, &with_forkables);
}


/* __posix_spawn_fork is called from newlib's posix_spawn implementation.
   The original code in newlib has been taken from FreeBSD, and the core
   code relies on specific, non-portable behaviour of vfork(2).  Our
   replacement implementation needs the forked child's HANDLE for
   synchronization, so __posix_spawn_fork returns it in proc. */
外部 "C" 整数
__posix_spawn_fork (空 **proc)
{
  布尔类型 with_forkables = 假; /* do not force hardlinks on first try */
  整数 res = dofork (proc, &with_forkables);
  如果 (res >= 0)
    返回 res;
  如果 (with_forkables)
    返回 res; /* no need for second try when already enabled */
  with_forkables = 真; /* enable hardlinks for second try */
  返回 dofork (proc, &with_forkables);
}

静态 整数
dofork (空 **proc, 布尔类型 *with_forkables)
{
  frok grouped (with_forkables);

  debug_printf ("entering");
  grouped.load_dlls = 0;

  整数 res;
  布尔类型 ischild = 假;

  myself->set_has_pgid_children ();

  如果 (grouped.ch.parent == NULL)
    返回 -1;
  如果 (grouped.ch.subproc_ready == NULL)
    {
      system_printf ("unable to allocate subproc_ready event, %E");
      返回 -1;
    }

  {
    hold_everything held_everything (ischild);
    /* This tmp_pathbuf constructor is required here because the below setjmp
       magic will otherwise not restore the original buffer count values in
       the thread-local storage.  A process forking too deeply will run into
       the problem to be out of temporary TLS path buffers. */
    tmp_pathbuf tp;

    如果 (!held_everything)
      {
	如果 (exit_state)
	  Sleep (INFINITE);
	set_errno (EAGAIN);
	返回 -1;
      }

    /* Put the dll list in topological dependency ordering, in
       hopes that the child will have a better shot at loading dlls
       properly if it only has to deal with one at a time.  */
    dlls.topsort ();

    ischild = !!setjmp (grouped.ch.jmp);

    易变 字符 * 易变 stackp;
#ifdef __x86_64__
    __asm__ 易变 ("movq %%rsp,%0": "=r" (stackp));
#else
#error unimplemented for this target
#endif

    如果 (!ischild)
      res = grouped.parent (stackp);
    否则
      {
	res = grouped.child (stackp);
	__in_forkee = FORKED;
	ischild = 真;	/* might have been reset by fork mem copy */
      }
  }

  如果 (ischild)
    {
      InterlockedOr ((LONG *) &myself->process_state, PID_ACTIVE);
      InterlockedAnd ((LONG *) &myself->process_state,
		      ~(PID_INITIALIZING | PID_EXITED | PID_REAPED));
    }
  否则 如果 (res < 0)
    {
      如果 (!grouped.errmsg)
	syscall_printf ("fork failed - child pid %d, errno %d", grouped.child_pid, grouped.this_errno);
      否则 如果 (grouped.ch.silentfail ())
	debug_printf ("child %d - %s, errno %d", grouped.child_pid,
		       grouped.errmsg, grouped.this_errno);
      否则
	system_printf ("child %d - %s, errno %d", grouped.child_pid,
		       grouped.errmsg, grouped.this_errno);

      set_errno (grouped.this_errno);
    }
  否则 如果 (proc)
    {
      /* Return child process handle to posix_fork. */
      *proc = grouped.hchild;
    }
  syscall_printf ("%R = fork()", res);
  返回 res;
}
#ifdef DEBUGGING
空
fork_init ()
{
}
#endif /*DEBUGGING*/


外部 "C" 整数
vfork ()
{
  debug_printf ("stub called");
  返回 fork ();
}

/* Copy memory from one process to another. */

布尔类型
child_copy (HANDLE hp, 布尔类型 write, 布尔类型 silentfail, ...)
{
  va_list args;
  va_start (args, silentfail);
  静态 常量 字符 *huh[] = {"read", "write"};

  字符 *what;
  当 ((what = va_arg (args, 字符 *)))
    {
      字符 *low = va_arg (args, 字符 *);
      字符 *high = va_arg (args, 字符 *);
      SIZE_T todo = high - low;
      字符 *here;

      循环 (here = low; here < high; here += todo)
	{
	  SIZE_T done = 0;
	  如果 (here + todo > high)
	    todo = high - here;
	  BOOL res;
	  如果 (write)
	    res = WriteProcessMemory (hp, here, here, todo, &done);
	  否则
	    res = ReadProcessMemory (hp, here, here, todo, &done);
	  debug_printf ("%s - hp %p low %p, high %p, res %d", what, hp, low, high, res);
	  如果 (!res || todo != done)
	    {
	      如果 (!res)
		__seterrno ();
	      如果 (silentfail)
		debug_printf ("%s %s copy failed, %p..%p, done %lu, windows pid %u, %E",
			     what, huh[write], low, high, done, myself->dwProcessId);
	      否则
		/* If this happens then there is a bug in our fork
		   implementation somewhere. */
		system_printf ("%s %s copy failed, %p..%p, done %lu, windows pid %u, %E",
			      what, huh[write], low, high, done, myself->dwProcessId);
	      跳转 err;
	    }
	}
    }

  va_end (args);
  debug_printf ("done");
  返回 真;

 err:
  va_end (args);
  TerminateProcess (hp, 1);
  set_errno (EAGAIN);
  返回 假;
}
