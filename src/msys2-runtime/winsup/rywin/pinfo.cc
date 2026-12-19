/* pinfo.cc: process table support

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include "miscfuncs.h"
#include <stdlib.h>
#include "cygerrno.h"
#include "security.h"
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "sigproc.h"
#include "pinfo.h"
#include "perprocess.h"
#include "environ.h"
#include "ntdll.h"
#include "shared_info.h"
#include "cygheap.h"
#include "cygmalloc.h"
#include "cygtls.h"
#include "tls_pbuf.h"
#include "child_info.h"
#include "dll_init.h"

类 pinfo_basic: 公开 _pinfo
{
公开:
  pinfo_basic();
};

pinfo_basic::pinfo_basic ()
{
  dwProcessId = GetCurrentProcessId ();
  PWCHAR pend = wcpncpy (progname, global_progname,
			 大小 (progname) / 大小 (WCHAR) - 1);
  *pend = L'\0';
  /* Default uid/gid are needed very early to initialize shared user info. */
  uid = ILLEGAL_UID;
  gid = ILLEGAL_GID;
}

pinfo_basic myself_initial NO_COPY;

pinfo NO_COPY myself (静态转换<_pinfo *> (&myself_initial));	// Avoid myself != NULL checks

/* Setup the pinfo structure for this process.  There may already be a
   _pinfo for this "pid" if h != NULL. */

空
pinfo::thisproc (HANDLE h)
{
  procinfo = NULL;
  布尔类型 execed = !!h;

  DWORD flags = PID_IN_USE | PID_ACTIVE;
  /* Forked process or process started from non-Cygwin parent needs a pid. */
  如果 (!execed)
    {
      cygheap->pid = create_cygwin_pid ();
      flags |= PID_NEW;
      h = INVALID_HANDLE_VALUE;
    }
  /* spawnve'd process got pid in parent, cygheap->pid has been set in
     child_info_spawn::handle_spawn. */

  init (cygheap->pid, flags, h);
  InterlockedOr ((LONG *) &procinfo->process_state, PID_IN_USE);
  procinfo->dwProcessId = myself_initial.dwProcessId;
  procinfo->sendsig = myself_initial.sendsig;
  wcscpy (procinfo->progname, myself_initial.progname);
  如果 (!execed)
    create_winpid_symlink ();
  procinfo->exec_sendsig = NULL;
  procinfo->exec_dwProcessId = 0;
  debug_printf ("myself dwProcessId %u", procinfo->dwProcessId);
}

/* Initialize the process table entry for the current task.
   This is not called for forked tasks, only execed ones.  */
空
pinfo_init (字符 **envp, 整数 envc)
{
  如果 (envp)
    {
      environ_init (envp, envc);
      /* spawn has already set up a pid structure for us so we'll use that */
      InterlockedOr ((LONG *) &myself->process_state, PID_CYGPARENT);
    }
  否则
    {
      /* Invent our own pid.  */

      myself.thisproc (NULL);
      myself->pgid = myself->sid = myself->pid;
      myself->ctty = CTTY_UNINITIALIZED;
      myself->uid = ILLEGAL_UID;
      myself->gid = ILLEGAL_GID;
      environ_init (NULL, 0);	/* call after myself has been set up */
      myself->nice = winprio_to_nice (GetPriorityClass (GetCurrentProcess ()));
      myself->sched_policy = SCHED_OTHER;
      myself->sched_reset_on_fork = 假;
      myself->ppid = 1;		/* always set last */
      debug_printf ("Set nice to %d", myself->nice);
    }

  InterlockedOr ((LONG *) &myself->process_state, PID_ACTIVE);
  InterlockedAnd ((LONG *) &myself->process_state,
		  ~(PID_INITIALIZING | PID_EXITED | PID_REAPED));
  如果 (being_debugged ())
    InterlockedOr ((LONG *) &myself->process_state, PID_DEBUGGED);
  myself.preserve ();
  debug_printf ("pid %d, pgid %d, process_state %y",
		myself->pid, myself->pgid, myself->process_state);
}

DWORD
pinfo::status_exit (DWORD x)
{
  开关 ((NTSTATUS) x)
    {
    情况 STATUS_DLL_NOT_FOUND:
      {
	path_conv pc;
	如果 (!procinfo)
	   pc.check ("/dev/null", PC_POSIX);
	否则
	  {
	    UNICODE_STRING uc;
	    RtlInitUnicodeString(&uc, procinfo->progname);
	    pc.check (&uc, PC_POSIX);
	  }
	small_printf ("%s: error while loading shared libraries: %s: cannot "
		      "open shared object file: No such file or directory\n",
		      pc.get_posix (), find_first_notloaded_dll (pc));
	x = 127 << 8;
      }
      中断;
    情况 STATUS_ILLEGAL_DLL_PSEUDO_RELOCATION: /* custom error value */
      /* We've already printed the error message in pseudo-reloc.c */
      x = 127 << 8;
      中断;
    情况 STATUS_ACCESS_VIOLATION:
      x = SIGSEGV;
      中断;
    情况 STATUS_ILLEGAL_INSTRUCTION:
      x = SIGILL;
      中断;
    情况 STATUS_NO_MEMORY:
      /* If the PATH environment variable is longer than about 30K and the full
	 Windows environment is > 32K, startup of an exec'ed process fails with
	 STATUS_NO_MEMORY.  This happens with all Cygwin executables, as well
	 as, for instance, notepad, but it does not happen with CMD for some
	 reason (but note, the environment *in* CMD is broken and shortened).
	 This occurs at a point where there's no return to the exec'ing parent
	 process, so we have to find some way to inform the user what happened.

	 FIXME: For now, just return with SIGBUS set.  Maybe it's better to add
	 a lengthy small_printf instead. */
      x = SIGBUS;
      中断;
    情况 STATUS_CONTROL_C_EXIT:
      x = SIGINT;
      中断;
    默认:
      debug_printf ("*** STATUS_%y\n", x);
      x = 127 << 8;
    }
  返回 EXITCODE_SET | x;
}

# define self (*这个)
空
pinfo::set_exit_code (DWORD x)
{
  如果 (x >= 0xc0000000UL)
    self->exitcode = status_exit (x);
  否则
    self->exitcode = EXITCODE_SET | (sigExeced ?: (x & 0xff) << 8);
}

空
pinfo::maybe_set_exit_code_from_windows ()
{
  DWORD x = 0xdeadbeef;
  DWORD oexitcode = self->exitcode;

  如果 (hProcess && !(self->exitcode & EXITCODE_SET))
    {
      WaitForSingleObject (hProcess, INFINITE);	/* just to be safe, in case
						   process hasn't quite exited
						   after closing pipe */
      /* 等待期间 exec 存根可能已把 exec 后进程的真实退出码写入共享内存；
	 此时保留共享值，不能用存根进程自身的 Windows 退出码覆盖。 */
      如果 (!(self->exitcode & EXITCODE_SET))
	{
	  GetExitCodeProcess (hProcess, &x);
	  set_exit_code (x);
	}
    }
  sigproc_printf ("pid %d, exit value - old %y, windows %y, cygwin %y",
		  self->pid, oexitcode, x, self->exitcode);
}

空
pinfo::exit (DWORD n)
{
  debug_only_printf ("winpid %d, exit %d", GetCurrentProcessId (), n);
  proc_terminate ();
  lock_process until_exit (真);
  cygthread::terminate ();

  如果 (n != EXITCODE_NOSET)
    self->exitcode = EXITCODE_SET | n;/* We're really exiting.  Record the UNIX exit code. */
  否则
    maybe_set_exit_code_from_windows ();	/* may block */
  exit_state = ES_FINAL;

  如果 (CTTY_IS_VALID (myself->ctty) && !iscons_dev (myself->ctty))
    {
      lock_ttys here;
      tty *t = cygwin_shared->tty[device::minor(myself->ctty)];
      如果 (!t->slave_alive ())
	t->setpgid (0);
    }

  /* FIXME:  There is a potential race between an execed process and its
     parent here.  I hated to add a mutex just for that, though.  */
  结构体 rusage r;
  fill_rusage (&r, GetCurrentProcess ());
  add_rusage (&self->rusage_self, &r);
  整数 exitcode = self->exitcode & 0xffff;
  如果 (!self->cygstarted)
    exitcode = ((exitcode & 0xff) << 8) | ((exitcode >> 8) & 0xff);
  sigproc_printf ("Calling dlls.cleanup_forkables n %y, exitcode %y", n, exitcode);
  dlls.cleanup_forkables ();
  sigproc_printf ("Calling ExitProcess n %y, exitcode %y", n, exitcode);
  如果 (!TerminateProcess (GetCurrentProcess (), exitcode))
    system_printf ("TerminateProcess failed, %E");
  ExitProcess (exitcode);
}
# undef self

/* Return next free Cygwin PID between 2 and MAX_PID, round-robin.  Each new
   PID is checked that it doesn't collide with an existing PID.  For that,
   just check if the "cygpid.PID" section exists. */
pid_t
create_cygwin_pid ()
{
  pid_t pid = 0;
  WCHAR sym_name[24];
  UNICODE_STRING sym_str;
  OBJECT_ATTRIBUTES attr;
  HANDLE sym_hdl;
  NTSTATUS status;

  做
    {
      做
	{
	  pid = ((uint32_t) InterlockedIncrement (&cygwin_shared->pid_src))
		% MAX_PID;
	}
      当 (pid < 2);
      __small_swprintf (sym_name, L"cygpid.%u", pid);
      RtlInitUnicodeString (&sym_str, sym_name);
      InitializeObjectAttributes (&attr, &sym_str, OBJ_CASE_INSENSITIVE,
				  get_shared_parent_dir (), NULL);
      /* We just want to know if the section (and thus the process) still
         exists.  Instead of actually opening the section, try to open
	 it as symlink.  NtOpenSymbolicLinkObject will always returns an
	 error:
	 - STATUS_OBJECT_NAME_NOT_FOUND if the section doesn't exist,
	   so the slot is free and we can use this pid.
	 - STATUS_OBJECT_TYPE_MISMATCH if the section exists, so we have
	   to skip this pid and loop to try the next one.
	  As side-effect we never have to close the section handle and thus
	  we don't influence the lifetime of the section. */
      status = NtOpenSymbolicLinkObject (&sym_hdl, SYMBOLIC_LINK_QUERY, &attr);
    }
  当 (status == STATUS_OBJECT_TYPE_MISMATCH);
  返回 pid;
}

/* Convert Windows WINPID into Cygwin PID.  Utilize the "winpid.WINPID"
   symlinks created for each process.  The symlink contains the Cygwin
   PID as target.  Return 0 if no "winpid.WINPID" symlink exists for
   this WINPID. */
pid_t
cygwin_pid (DWORD dwProcessId)
{
  WCHAR sym_name[24];
  WCHAR pid_name[12];
  UNICODE_STRING sym_str;
  UNICODE_STRING pid_str;
  OBJECT_ATTRIBUTES attr;
  HANDLE sym_hdl;
  NTSTATUS status;

  __small_swprintf (sym_name, L"winpid.%u", dwProcessId);
  RtlInitUnicodeString (&sym_str, sym_name);
  InitializeObjectAttributes (&attr, &sym_str, OBJ_CASE_INSENSITIVE,
			      get_shared_parent_dir (), NULL);
  status = NtOpenSymbolicLinkObject (&sym_hdl, SYMBOLIC_LINK_QUERY, &attr);
  如果 (!NT_SUCCESS (status))
    返回 0;
  RtlInitEmptyUnicodeString (&pid_str, pid_name,
			     大小 pid_name - 大小 (WCHAR));
  status = NtQuerySymbolicLinkObject (sym_hdl, &pid_str, NULL);
  NtClose (sym_hdl);
  如果 (!NT_SUCCESS (status))
    {
      system_printf ("NtOpenSymbolicLinkObject: %y, PID %u, ret 0",
		     status, dwProcessId);
      返回 0;
    }
  pid_str.Buffer[pid_str.Length / 大小 (WCHAR)] = L'\0';
  pid_t ret = (pid_t) wcstoul (pid_str.Buffer, NULL, 10);
  返回 ret;
}

/* Create "winpid.WINPID" symlinks with the Cygwin PID of that process as
   target.  This is used to find the Cygwin PID for a given Windows WINPID. */
空
pinfo::create_winpid_symlink ()
{
  WCHAR sym_name[24];
  WCHAR pid_name[24];
  UNICODE_STRING sym_str;
  UNICODE_STRING pid_str;
  OBJECT_ATTRIBUTES attr;

  __small_swprintf (sym_name, L"winpid.%u", procinfo->dwProcessId);
  RtlInitUnicodeString (&sym_str, sym_name);
  __small_swprintf (pid_name, L"%u", procinfo->pid);
  RtlInitUnicodeString (&pid_str, pid_name);
  InitializeObjectAttributes (&attr, &sym_str, OBJ_CASE_INSENSITIVE,
			      get_shared_parent_dir (),
			      everyone_sd (SYMBOLIC_LINK_QUERY));
  NtCreateSymbolicLinkObject (&winpid_hdl, SYMBOLIC_LINK_ALL_ACCESS,
			      &attr, &pid_str);
}

内联 空
pinfo::_pinfo_release ()
{
  如果 (procinfo)
    {
      空 *unmap_procinfo = procinfo;
      procinfo = NULL;
      UnmapViewOfFile (unmap_procinfo);
    }
  HANDLE close_h;
  如果 (h)
    {
      close_h = h;
      h = NULL;
      ForceCloseHandle1 (close_h, pinfo_shared_handle);
    }
}

空
pinfo::init (pid_t n, DWORD flag, HANDLE h0)
{
  shared_locations shloc;
  h = NULL;
  如果 (myself && n == myself->pid)
    {
      procinfo = myself;
      destroy = 0;
      返回;
    }

  整数 createit = (flag & PID_IN_USE);
  DWORD access = FILE_MAP_READ
		 | (flag & (PID_IN_USE | PID_MAP_RW) ? FILE_MAP_WRITE : 0);
  如果 (!h0 || myself.h)
    shloc = (flag & PID_IN_USE) ? SH_JUSTCREATE : SH_JUSTOPEN;
  否则
    {
      shloc = SH_MYSELF;
      如果 (h0 == INVALID_HANDLE_VALUE)
	h0 = NULL;
    }

  procinfo = NULL;
  PSECURITY_ATTRIBUTES sa_buf = (PSECURITY_ATTRIBUTES) alloca (1024);
  PSECURITY_ATTRIBUTES sec_attribs = sec_user_nih (sa_buf, cygheap->user.sid(),
						   well_known_world_sid,
						   FILE_MAP_READ);

  循环 (整数 i = 0; i < 20; i++)
    {
      布尔类型 created;

      procinfo = (_pinfo *) open_shared (L"cygpid", n, h0, 大小 (_pinfo),
					 shloc, created, sec_attribs, access);
      如果 (!h0)
	{
	  如果 (createit)
	    __seterrno ();
	  返回;
	}

      如果 (!procinfo)
	{
	  如果 (exit_state)
	    返回;

	  如果 (GetLastError () == ERROR_INVALID_HANDLE)
	    api_fatal ("MapViewOfFileEx h0 %p, i %d failed, %E", h0, i);

	  debug_printf ("MapViewOfFileEx h0 %p, i %d failed, %E", h0, i);
	  yield ();
	  继续;
	}

      /* Just fetching info for ps or /proc, don't do anything rash. */
      如果 (!created && !(flag & PID_NEW) && !procinfo->ppid
	  && (flag & PID_PROCINFO))
	中断;

      如果 (!created && createit && (procinfo->process_state & PID_REAPED))
	{
	  memset (procinfo, 0, 大小 (*procinfo));
	  created = 真;	/* Lie that we created this - just reuse old
				   shared memory */
	}

      如果 (procinfo->process_state & PID_REAPED)
	{
	  set_errno (ESRCH);
	  中断;
	}

      /* In certain pathological cases, it is possible for the shared memory
	 region to exist for a while after a process has exited.  This should
	 only be a brief occurrence, so rather than introduce some kind of
	 locking mechanism, just loop.  */
      如果 (!created && createit
	  && (procinfo->process_state & (PID_EXITED | PID_REAPED)))
	{
	  debug_printf ("looping because pid %d, procinfo->pid %d, "
			"procinfo->dwProcessid %u has PID_EXITED|PID_REAPED set",
			n, procinfo->pid, procinfo->dwProcessId);
	  跳转 loop;
	}

      如果 (flag & PID_NEW)
	procinfo->start_time = time (NULL);
      如果 (created)
	procinfo->pid = n;

      h = h0;	/* Success! */
      中断;

    loop:
      _pinfo_release ();
      如果 (h0)
	yield ();
    }

  如果 (h)
    {
      destroy = 1;
      ProtectHandle1 (h, pinfo_shared_handle);
    }
  否则
    {
      h = h0;
      _pinfo_release ();
    }
  如果 (shloc == SH_MYSELF)
    cygheap->shared_regions.myself_shared_addr = procinfo;
}

空
pinfo::set_acl()
{
  PACL acl_buf = (PACL) alloca (1024);
  SECURITY_DESCRIPTOR sd;
  NTSTATUS status;

  sec_acl (acl_buf, 真, 真, cygheap->user.sid (),
	   well_known_world_sid, FILE_MAP_READ);
  RtlCreateSecurityDescriptor (&sd, SECURITY_DESCRIPTOR_REVISION);
  status = RtlSetDaclSecurityDescriptor (&sd, TRUE, acl_buf, FALSE);
  如果 (!NT_SUCCESS (status))
    debug_printf ("RtlSetDaclSecurityDescriptor %y", status);
  否则 如果 ((status = NtSetSecurityObject (h, DACL_SECURITY_INFORMATION, &sd)))
    debug_printf ("NtSetSecurityObject %y", status);
}

空
pinfo_minimal::set_inheritance (布尔类型 inherit)
{
  DWORD i_flag = inherit ? HANDLE_FLAG_INHERIT : 0;

  SetHandleInformation (rd_proc_pipe, HANDLE_FLAG_INHERIT, i_flag);
  SetHandleInformation (hProcess, HANDLE_FLAG_INHERIT, i_flag);
  SetHandleInformation (h, HANDLE_FLAG_INHERIT, i_flag);
}

pinfo::pinfo (HANDLE parent, pinfo_minimal& from, pid_t pid):
  pinfo_minimal (), destroy (假), procinfo (NULL), waiter_ready (假),
  wait_thread (NULL)
{
  /* cygheap_exec_info::record_children set the inheritance of the required
     child handles so just copy them over... */
  rd_proc_pipe = from.rd_proc_pipe;
  hProcess = from.hProcess;
  h = from.h;
  /* ...and reset their inheritance. */
  set_inheritance (假);
  init (pid, PID_MAP_RW, h);
}

常量 字符 *
_pinfo::_ctty (字符 *buf)
{
  如果 (!CTTY_IS_VALID (ctty))
    stpcpy (buf, "no ctty");
  否则
    {
      device d;
      d.parse (ctty);
      __small_sprintf (buf, "ctty %s", d.name ());
    }
  返回 buf;
}

布尔类型
_pinfo::set_ctty (fhandler_termios *fh, 整数 flags)
{
  tty_min& tc = *fh->tc ();
  debug_printf ("old %s, ctty device number %y, tc.ntty device number %y flags & O_NOCTTY %y", __ctty (), ctty, tc.ntty, flags & O_NOCTTY);
  如果 (fh && (!CTTY_IS_VALID (ctty) || ctty == tc.ntty) && !(flags & O_NOCTTY))
    {
      如果 (tc.getsid () && tc.getsid () != sid && ctty == CTTY_RELEASED)
	; /* Do nothing if another session is associated with the TTY. */
      否则
	{
	  ctty = tc.ntty;
	  如果 (cygheap->ctty != fh->archetype)
	    {
	      debug_printf ("cygheap->ctty %p, archetype %p",
			    cygheap->ctty, fh->archetype);
	      如果 (!cygheap->ctty)
		syscall_printf ("ctty was NULL");
	      否则
		{
		  syscall_printf ("ctty %p, usecount %d", cygheap->ctty,
				  cygheap->ctty->archetype_usecount (0));
		  cygheap->ctty->close ();
		}
	      cygheap->ctty = (fhandler_termios *) fh->archetype;
	      如果 (cygheap->ctty)
		{
		  fh->archetype_usecount (1);
		  /* guard ctty fh */
		  report_tty_counts (cygheap->ctty, "ctty", "");
		}
	    }
	}

      lock_ttys here;
      syscall_printf ("attaching %s sid %d, pid %d, pgid %d, tty->pgid %d, tty->sid %d",
		      __ctty (), sid, pid, pgid, tc.getpgid (), tc.getsid ());
      如果 (!cygwin_finished_initializing && !myself->cygstarted
	  && pgid == pid && tc.getpgid () && tc.getsid ()
	  /* Even GDB starts app via CreateProcess which changes cygstarted.
	     This results in setting the wrong pgid here, so just skip this
	     under debugger. */
	  && !being_debugged ())
	pgid = tc.getpgid ();

      /* May actually need to do this:

	 if (sid == pid && !tc.getsid () || !procinfo (tc.getsid ())->exists)

	 but testing for process existence is expensive so we avoid it until
	 an obvious bug surfaces. */
      如果 (sid == pid && !tc.getsid ())
	tc.setsid (sid);
      如果 (CTTY_IS_VALID (ctty))
	sid = tc.getsid ();
      /* See above */
      如果 ((!tc.getpgid () || being_debugged ()) && pgid == pid)
	tc.setpgid (pgid);
    }
  debug_printf ("cygheap->ctty now %p, archetype %p", cygheap->ctty, fh ? fh->archetype : NULL);
  返回 CTTY_IS_VALID (ctty);
}

/* Test to determine if a process really exists and is processing signals.
 */
布尔类型
_pinfo::exists ()
{
  返回 process_state && !(process_state & (PID_EXITED | PID_REAPED));
}

布尔类型
_pinfo::alive ()
{
  HANDLE h = OpenProcess (PROCESS_QUERY_LIMITED_INFORMATION, 假,
			  dwProcessId);
  如果 (h)
    CloseHandle (h);
  返回 !!h;
}

静态 commune_result
通信进程信号信息 ()
{
  commune_result res = { 0 };

  res.pnd = sig_send (myself, __SIGPENDINGALL, NULL);
  res.blk = cygheap->compute_sigblkmask ();
  循环 (整数 sig = 1; sig < NSIG; ++sig)
    如果 (global_sigs[sig].sa_handler == SIG_IGN)
      res.ign |= SIGTOMASK (sig);
  返回 res;
}

DWORD
commune_process (空 *arg)
{
  siginfo_t& si = *((siginfo_t *) arg);
  tmp_pathbuf tp;
  字符 *path = tp.c_get ();
  DWORD nr;
  HANDLE& tothem = si._si_commune._si_write_handle;
  HANDLE process_sync =
    OpenSemaphore (SYNCHRONIZE, 假, shared_name (path, "commune", si.si_pid));
  如果 (process_sync)		// FIXME: this test shouldn't be necessary
    ProtectHandle (process_sync);

  lock_process now;
  如果 (si._si_commune._si_code & PICOM_EXTRASTR)
    si._si_commune._si_str = (字符 *) (&si + 1);

  开关 (si._si_commune._si_code)
    {
    情况 PICOM_CMDLINE:
      {
	sigproc_printf ("processing PICOM_CMDLINE");
	无符号 n = 0;
	整数 argc = __argv0_orig ? 1 : __argc_safe;
	常量 字符 *argv[argc + 1];

	循环 (整数 i = 0; i < argc; i++)
	  {
	    argv[i] = __argv[i] ?: "";
	    n += strlen (argv[i]) + 1;
	  }
	argv[argc] = NULL;
	如果 (!WritePipeOverlapped (tothem, &n, 大小 n, &nr, 1000L))
	  sigproc_printf ("WritePipeOverlapped sizeof argv failed, %E");
	否则 循环 (整数 i = 0; i < argc; i++)
	  如果 (!WritePipeOverlapped (tothem, __argv[i],
				    strlen (__argv[i]) + 1, &nr, 1000L))
	    {
	      sigproc_printf ("WritePipeOverlapped arg %d failed, %E", i);
	      中断;
	    }
	中断;
      }
    情况 PICOM_CWD:
      {
	sigproc_printf ("processing PICOM_CWD");
	无符号 整数 n = strlen (cygheap->cwd.get (path, 1, 1, NT_MAX_PATH)) + 1;
	如果 (!WritePipeOverlapped (tothem, &n, 大小 n, &nr, 1000L))
	  sigproc_printf ("WritePipeOverlapped sizeof cwd failed, %E");
	否则 如果 (!WritePipeOverlapped (tothem, path, n, &nr, 1000L))
	  sigproc_printf ("WritePipeOverlapped cwd failed, %E");
	中断;
      }
    情况 PICOM_ROOT:
      {
	sigproc_printf ("processing PICOM_ROOT");
	无符号 n;
	如果 (cygheap->root.exists ())
	  n = strlen (strcpy (path, cygheap->root.posix_path ())) + 1;
	否则
	  n = strlen (strcpy (path, "/")) + 1;
	如果 (!WritePipeOverlapped (tothem, &n, 大小 n, &nr, 1000L))
	  sigproc_printf ("WritePipeOverlapped sizeof root failed, %E");
	否则 如果 (!WritePipeOverlapped (tothem, path, n, &nr, 1000L))
	  sigproc_printf ("WritePipeOverlapped root failed, %E");
	中断;
      }
    情况 PICOM_SIGINFO:
      {
	sigproc_printf ("processing PICOM_SIGINFO");
	commune_result cr = 通信进程信号信息 ();
	如果 (!WritePipeOverlapped (tothem, &cr, 大小 cr, &nr, 1000L))
	  sigproc_printf ("WritePipeOverlapped siginfo failed, %E");
	中断;
      }
    情况 PICOM_FDS:
      {
	sigproc_printf ("processing PICOM_FDS");
	无符号 整数 n = 0;
	整数 fd;
	cygheap_fdenum cfd;
	当 ((fd = cfd.next ()) >= 0)
	  n += 大小 (整数);
	cfd.rewind ();
	如果 (!WritePipeOverlapped (tothem, &n, 大小 n, &nr, 1000L))
	  sigproc_printf ("WritePipeOverlapped sizeof fds failed, %E");
	否则
	  当 ((fd = cfd.next ()) >= 0)
	    如果 (!WritePipeOverlapped (tothem, &fd, 大小 fd, &nr, 1000L))
	      {
		sigproc_printf ("WritePipeOverlapped fd %d failed, %E", fd);
		中断;
	      }
	中断;
      }
    情况 PICOM_PIPE_FHANDLER:
      {
	sigproc_printf ("processing PICOM_PIPE_FHANDLER");
	int64_t unique_id = si._si_commune._si_pipe_unique_id;
	无符号 整数 n = 0;
	cygheap_fdenum cfd;
	当 (cfd.next () >= 0)
	  如果 (cfd->get_unique_id () == unique_id)
	    {
	      fhandler_pipe *fh = cfd;
	      n = 大小 *fh;
	      如果 (!WritePipeOverlapped (tothem, &n, 大小 n, &nr, 1000L))
		sigproc_printf ("WritePipeOverlapped sizeof hdl failed, %E");
	      否则 如果 (!WritePipeOverlapped (tothem, fh, n, &nr, 1000L))
		sigproc_printf ("WritePipeOverlapped hdl failed, %E");
	      中断;
	    }
	如果 (!n && !WritePipeOverlapped (tothem, &n, 大小 n, &nr, 1000L))
	  sigproc_printf ("WritePipeOverlapped sizeof hdl failed, %E");
	中断;
      }
    情况 PICOM_FILE_PATHCONV:
      {
	sigproc_printf ("processing PICOM_FILE_PATHCONV");
	整数 fd = si._si_commune._si_fd;
	uint32_t flags = si._si_commune._si_flags;
	无符号 整数 n = 0;
	cygheap_fdget cfd (fd);
	如果 (cfd >= 0
	    && (!(flags & FFH_LINKAT)
		|| (cfd->get_flags () & (O_TMPFILE | O_EXCL))
		    != (O_TMPFILE | O_EXCL)))
	  {
	    fhandler_base *fh = cfd;
	    空 *ser_buf = fh->pc.serialize (fh->get_handle (), n);
	    如果 (!WritePipeOverlapped (tothem, &n, 大小 n, &nr, 1000L))
	      sigproc_printf ("WritePipeOverlapped sizeof hdl failed, %E");
	    否则 如果 (!WritePipeOverlapped (tothem, ser_buf, n, &nr, 1000L))
	      sigproc_printf ("WritePipeOverlapped hdl failed, %E");
	    cfree (ser_buf);
	  }
	否则 如果 (!WritePipeOverlapped (tothem, &n, 大小 n, &nr, 1000L))
	  sigproc_printf ("WritePipeOverlapped sizeof hdl failed, %E");
	中断;
      }
    情况 PICOM_FD:
      {
	sigproc_printf ("processing PICOM_FD");
	整数 fd = si._si_commune._si_fd;
	无符号 整数 n = 0;
	cygheap_fdget cfd (fd);
	如果 (cfd < 0)
	  n = strlen (strcpy (path, "")) + 1;
	否则
	  n = strlen (cfd->get_proc_fd_name (path)) + 1;
	如果 (!WritePipeOverlapped (tothem, &n, 大小 n, &nr, 1000L))
	  sigproc_printf ("WritePipeOverlapped sizeof fd failed, %E");
	否则 如果 (!WritePipeOverlapped (tothem, path, n, &nr, 1000L))
	  sigproc_printf ("WritePipeOverlapped fd failed, %E");
	中断;
      }
    情况 PICOM_ENVIRON:
      {
	sigproc_printf ("processing PICOM_ENVIRON");
	无符号 n = 0;
	字符 **env = environ;
	如果 (env)
	  循环 (字符 **e = env; *e; e++)
	    n += strlen (*e) + 1;
	如果 (!WritePipeOverlapped (tothem, &n, 大小 n, &nr, 1000L))
	  sigproc_printf ("WritePipeOverlapped sizeof argv failed, %E");
	否则 如果 (env)
	  循环 (字符 **e = env; *e; e++)
	    如果 (!WritePipeOverlapped (tothem, *e, strlen (*e) + 1, &nr, 1000L))
	      {
	        sigproc_printf ("WritePipeOverlapped arg %d failed, %E",
				e - env);
	        中断;
	      }
	中断;
      }
    }
  如果 (process_sync)
    {
      DWORD res = WaitForSingleObject (process_sync, 5000);
      如果 (res != WAIT_OBJECT_0)
	sigproc_printf ("WFSO failed - %u, %E", res);
      否则
	sigproc_printf ("synchronized with pid %d", si.si_pid);
      ForceCloseHandle (process_sync);
    }
  CloseHandle (tothem);
  _my_tls._ctinfo->auto_release ();
  返回 0;
}

commune_result
_pinfo::commune_request (__uint32_t code, ...)
{
  DWORD nr;
  commune_result res = { 0 };
  va_list args;
  siginfo_t si = {0};
  HANDLE& hp = si._si_commune._si_process_handle;
  HANDLE& fromthem = si._si_commune._si_read_handle;
  HANDLE request_sync = NULL;

  如果 (!pid)
    {
      set_errno (ESRCH);
      跳转 err;
    }
  如果 (ISSTATE (这个, PID_NOTCYGWIN))
    {
      set_errno (ENOTSUP);
      跳转 err;
    }

  va_start (args, code);
  si._si_commune._si_code = code;
  开关 (code)
    {
    情况 PICOM_PIPE_FHANDLER:
      si._si_commune._si_pipe_unique_id = va_arg (args, int64_t);
      中断;

    情况 PICOM_FD:
    情况 PICOM_FILE_PATHCONV:
      si._si_commune._si_fd = va_arg (args, 整数);
      si._si_commune._si_flags = va_arg (args, uint32_t);
      中断;

    中断;
    }
  va_end (args);

  字符 name_buf[MAX_PATH];
  request_sync = CreateSemaphore (&sec_none_nih, 0, INT32_MAX,
				  shared_name (name_buf, "commune", myself->pid));
  如果 (!request_sync)
    跳转 err;
  ProtectHandle (request_sync);

  si.si_signo = __SIGCOMMUNE;
  如果 (__sigset_to_ulong (sig_send (这个, si)))
    {
      ForceCloseHandle (request_sync);	/* don't signal semaphore since there was apparently no receiving process */
      request_sync = NULL;
      跳转 err;
    }

  DWORD n;
  开关 (code)
    {
    情况 PICOM_CMDLINE:
    情况 PICOM_CWD:
    情况 PICOM_ENVIRON:
    情况 PICOM_ROOT:
    情况 PICOM_FDS:
    情况 PICOM_FD:
    情况 PICOM_PIPE_FHANDLER:
    情况 PICOM_FILE_PATHCONV:
      如果 (!ReadPipeOverlapped (fromthem, &n, 大小 n, &nr, 1000L)
	  || nr != 大小 n)
	{
	  __seterrno ();
	  跳转 err;
	}
      如果 (!n)
	res.s = NULL;
      否则
	{
	  res.s = (字符 *) cmalloc_abort (HEAP_COMMUNE, n);
	  字符 *p;
	  循环 (p = res.s;
	       n && ReadPipeOverlapped (fromthem, p, n, &nr, 1000L);
	       p += nr, n -= nr)
	    继续;
	  如果 (n)
	    {
	      __seterrno ();
	      跳转 err;
	    }
	  res.n = p - res.s;
	}
      中断;
    情况 PICOM_SIGINFO:
      如果 (!ReadPipeOverlapped (fromthem, &res, 大小 res, &nr, 1000L)
	  || nr != 大小 res)
	{
	  __seterrno ();
	  跳转 err;
	}
      中断;
    }
  跳转 out;

err:
  memset (&res, 0, 大小 (res));

out:
  如果 (request_sync)
    {
      LONG res;
      ReleaseSemaphore (request_sync, 1, &res);
      ForceCloseHandle (request_sync);
    }
  如果 (hp)
    CloseHandle (hp);
  如果 (fromthem)
    CloseHandle (fromthem);
  返回 res;
}

fhandler_pipe *
_pinfo::pipe_fhandler (int64_t unique_id, size_t &n)
{
  如果 (!pid)
    返回 NULL;
  如果 (pid == myself->pid)
    返回 NULL;
  commune_result cr = commune_request (PICOM_PIPE_FHANDLER, unique_id);
  n = cr.n;
  返回 (fhandler_pipe *) cr.s;
}

空 *
_pinfo::file_pathconv (整数 fd, uint32_t flags, size_t &n)
{
  如果 (!pid)
    返回 NULL;
  如果 (pid == myself->pid)
    返回 NULL;
  commune_result cr = commune_request (PICOM_FILE_PATHCONV, fd, flags);
  n = cr.n;
  返回 (空 *) cr.s;
}

字符 *
_pinfo::fd (整数 fd, size_t &n)
{
  字符 *s;
  如果 (!pid)
    返回 NULL;
  如果 (pid != myself->pid)
    {
      commune_result cr = commune_request (PICOM_FD, fd);
      s = cr.s;
      n = cr.n;
    }
  否则
    {
      cygheap_fdget cfd (fd);
      如果 (cfd < 0)
	s = cstrdup ("");
      否则
	s = cfd->get_proc_fd_name ((字符 *) cmalloc_abort (HEAP_COMMUNE, NT_MAX_PATH));
      n = strlen (s) + 1;
    }
  返回 s;
}

字符 *
_pinfo::fds (size_t &n)
{
  字符 *s;
  如果 (!pid)
    返回 NULL;
  如果 (pid != myself->pid)
    {
      commune_result cr = commune_request (PICOM_FDS);
      s = cr.s;
      n = cr.n;
    }
  否则
    {
      n = 0;
      整数 fd;
      cygheap_fdenum cfd (真);
      当 ((fd = cfd.next ()) >= 0)
	n += 大小 (整数);
      cfd.rewind ();
      s = (字符 *) cmalloc_abort (HEAP_COMMUNE, n);
      整数 *p = (整数 *) s;
      当 ((fd = cfd.next ()) >= 0 && (字符 *) p - s < (整数) n)
	*p++ = fd;
    }
  返回 s;
}

字符 *
_pinfo::root (size_t& n)
{
  字符 *s;
  如果 (!pid)
    返回 NULL;
  如果 (pid != myself->pid && !ISSTATE (这个, PID_NOTCYGWIN))
    {
      commune_result cr = commune_request (PICOM_ROOT);
      s = cr.s;
      n = cr.n;
    }
  否则
    {
      如果 (cygheap->root.exists ())
	s = cstrdup (cygheap->root.posix_path ());
      否则
	s = cstrdup ("/");
      n = strlen (s) + 1;
    }
  返回 s;
}

整数
_pinfo::siginfo (sigset_t &pnd, sigset_t &blk, sigset_t &ign)
{
  commune_result cr;

  如果 (!pid)
    返回 -1;
  如果 (pid != myself->pid && !ISSTATE (这个, PID_NOTCYGWIN))
    cr = commune_request (PICOM_SIGINFO);
  否则
    cr = 通信进程信号信息 ();
  pnd = cr.pnd;
  blk = cr.blk;
  ign = cr.ign;
  返回 -1;
}

静态 HANDLE
打开通信进程参数 (DWORD pid, PRTL_USER_PROCESS_PARAMETERS prupp)
{
  HANDLE proc;
  NTSTATUS status;
  PROCESS_BASIC_INFORMATION pbi;
  PEB lpeb;

  proc = OpenProcess (PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_READ,
		      FALSE, pid);
  如果 (!proc)
    返回 NULL;
  status = NtQueryInformationProcess (proc, ProcessBasicInformation,
				      &pbi, 大小 pbi, NULL);
  如果 (NT_SUCCESS (status)
      && ReadProcessMemory (proc, pbi.PebBaseAddress, &lpeb, 大小 lpeb, NULL)
      && ReadProcessMemory (proc, lpeb.ProcessParameters, prupp, 大小 *prupp,
			    NULL))
	返回 proc;
  NtClose (proc);
  返回 NULL;
}

字符 *
_pinfo::cwd (size_t& n)
{
  字符 *s = NULL;
  如果 (!pid)
    返回 NULL;
  如果 (ISSTATE (这个, PID_NOTCYGWIN))
    {
      RTL_USER_PROCESS_PARAMETERS rupp;
      HANDLE proc = 打开通信进程参数 (dwProcessId, &rupp);

      n = 0;
      如果 (!proc)
	返回 NULL;

      tmp_pathbuf tp;
      PWCHAR cwd = tp.w_get ();

      如果 (ReadProcessMemory (proc, rupp.CurrentDirectoryName.Buffer,
			     cwd, rupp.CurrentDirectoryName.Length,
			     NULL))
	{
	  /* Drop trailing backslash, add trailing \0 in passing. */
	  cwd[rupp.CurrentDirectoryName.Length / 大小 (WCHAR) - 1]
	  = L'\0';
	  s = (字符 *) cmalloc_abort (HEAP_COMMUNE, NT_MAX_PATH);
	  mount_table->conv_to_posix_path (cwd, s, 0);
	  n = strlen (s) + 1;
	}
      NtClose (proc);
    }
  否则 如果 (pid != myself->pid)
    {
      commune_result cr = commune_request (PICOM_CWD);
      s = cr.s;
      n = cr.n;
    }
  否则
    {
      s = (字符 *) cmalloc_abort (HEAP_COMMUNE, NT_MAX_PATH);
      cygheap->cwd.get (s, 1, 1, NT_MAX_PATH);
      n = strlen (s) + 1;
    }
  返回 s;
}

字符 *
_pinfo::cmdline (size_t& n)
{
  字符 *s = NULL;
  如果 (!pid)
    返回 NULL;
  如果 (ISSTATE (这个, PID_NOTCYGWIN))
    {
      RTL_USER_PROCESS_PARAMETERS rupp;
      HANDLE proc = 打开通信进程参数 (dwProcessId, &rupp);

      n = 0;
      如果 (!proc)
	返回 NULL;

      tmp_pathbuf tp;
      PWCHAR cmdline = tp.w_get ();

      如果 (ReadProcessMemory (proc, rupp.CommandLine.Buffer, cmdline,
			     rupp.CommandLine.Length, NULL))
	{
	  /* Add trailing \0. */
	  cmdline[rupp.CommandLine.Length / 大小 (WCHAR)]
	  = L'\0';
	  n = sys_wcstombs_alloc (&s, HEAP_COMMUNE, cmdline,
				  rupp.CommandLine.Length
				  / 大小 (WCHAR));
	  /* Quotes & Spaces post-processing. */
	  布尔类型 in_quote = 假;
	  循环 (字符 *c = s; *c; ++c)
	    如果 (*c == '"')
	      in_quote = !in_quote;
	    否则 如果 (*c == ' ' && !in_quote)
	     *c = '\0';
	}
      NtClose (proc);
    }
  否则 如果 (pid != myself->pid)
    {
      commune_result cr = commune_request (PICOM_CMDLINE);
      s = cr.s;
      n = cr.n;
    }
  否则
    {
      n = 0;
      整数 argc = __argv0_orig ? 1 : __argc_safe;

      循环 (整数 i = 0; i < argc; ++i)
	n += strlen (__argv[i]) + 1;
      字符 *p;
      p = s = (字符 *) cmalloc_abort (HEAP_COMMUNE, n);
      循环 (整数 i = 0; i < argc; ++i)
	p = stpcpy (p, __argv[i]) + 1;
    }
  返回 s;
}


字符 *
_pinfo::environ (size_t& n)
{
  字符 **env = NULL;
  如果 (!pid)
    返回 NULL;
  如果 (ISSTATE (这个, PID_NOTCYGWIN))
    {
      RTL_USER_PROCESS_PARAMETERS rupp;
      HANDLE proc = 打开通信进程参数 (dwProcessId, &rupp);

      如果 (!proc)
        返回 NULL;

      MEMORY_BASIC_INFORMATION mbi;
      SIZE_T envsize;
      PWCHAR envblock;
      如果 (!VirtualQueryEx (proc, rupp.Environment, &mbi, 大小(mbi)))
        {
          NtClose (proc);
          返回 NULL;
        }

      SIZE_T read;
      envsize = (ptrdiff_t) mbi.RegionSize
                - ((ptrdiff_t) rupp.Environment - (ptrdiff_t) mbi.BaseAddress);
      envblock = (PWCHAR) cmalloc_abort (HEAP_COMMUNE, envsize);

      如果 (ReadProcessMemory (proc, rupp.Environment, envblock, envsize, &read))
        env = win32env_to_cygenv (envblock, 假);

      NtClose (proc);
    }
  否则 如果 (pid != myself->pid)
    {
      commune_result cr = commune_request (PICOM_ENVIRON);
      n = cr.n;
      返回 cr.s;
    }
  否则
    env = ::environ;

  如果 (env == NULL)
    返回 NULL;

  n = 0;
  循环 (字符 **e = env; *e; e++)
    n += strlen (*e) + 1;

  字符 *p, *s;
  p = s = (字符 *) cmalloc_abort (HEAP_COMMUNE, n);
  循环 (字符 **e = env; *e; e++)
    p = stpcpy (p, *e) + 1;
  返回 s;
}

/* This is the workhorse which waits for the write end of the pipe
   created during new process creation.  If the pipe is closed or a zero
   is received on the pipe, it is assumed that the cygwin pid has exited.
   Otherwise, various "signals" can be sent to the parent to inform the
   parent to perform a certain action. */
静态 DWORD
进程等待者 (空 *arg)
{
  pinfo vchild = *(pinfo *) arg;
  ((pinfo *) arg)->waiter_ready = 真;

  siginfo_t si = {0};
  si.si_signo = SIGCHLD;
  si.si_code = CLD_EXITED;
  si.si_pid = vchild->pid;
#if 0	// FIXME: This is tricky to get right
  si.si_utime = pchildren[rc]->rusage_self.ru_utime;
  si.si_stime = pchildren[rc].rusage_self.ru_stime;
#endif
  pid_t pid = vchild->pid;
  布尔类型 its_me = vchild == myself;

  循环 (;;)
    {
      DWORD nb;
      字符 buf = '\0';

      如果 (!ReadFile (vchild.rd_proc_pipe, &buf, 1, &nb, NULL)
	  && GetLastError () != ERROR_BROKEN_PIPE)
	{
	  system_printf ("error on read of child wait pipe %p, %E", vchild.rd_proc_pipe);
	  中断;
	}

      如果 (!its_me && have_execed_cygwin)
	中断;

      si.si_uid = vchild->uid;

      开关 (buf)
	{
	情况 __ALERT_ALIVE:
	  继续;
	情况 0:
	  /* Child exited.  Do some cleanup and signal myself.  */
	  vchild.maybe_set_exit_code_from_windows ();
	  如果 (WIFEXITED (vchild->exitcode))
	    si.si_code = CLD_EXITED;
	  否则 如果 (WCOREDUMP (vchild->exitcode))
	    si.si_code = CLD_DUMPED;
	  否则
	    si.si_code = CLD_KILLED;
	  si.si_status = vchild->exitcode;
	  vchild->process_state = PID_EXITED;
	  /* This should always be last.  Do not use vchild-> beyond this point */
	  中断;
	情况 SIGTTIN:
	情况 SIGTTOU:
	情况 SIGTSTP:
	情况 SIGSTOP:
	  如果 (ISSTATE (myself, PID_NOCLDSTOP))	// FIXME: No need for this flag to be in _pinfo any longer
	    继续;
	  /* Child stopped.  Signal myself.  */
	  si.si_code = CLD_STOPPED;
	  中断;
	情况 SIGCONT:
	  继续;
	默认:
	  system_printf ("unknown value %d on proc pipe", buf);
	  继续;
	}

      如果 (its_me && ch_spawn.signal_myself_exited ())
	中断;

      /* Send a SIGCHLD to myself.   We do this here, rather than in proc_subproc
	 to avoid the proc_subproc lock since the signal thread will eventually
	 be calling proc_subproc and could unnecessarily block. */
      sig_send (myself_nowait, si);

      /* If we're just stopped or got a continue signal, keep looping.
	 Otherwise, return this thread to the pool. */
      如果 (buf != '\0')
	sigproc_printf ("looping");
      否则
	中断;
    }

  sigproc_printf ("exiting wait thread for pid %d", pid);
  vchild.wait_thread = NULL;
  _my_tls._ctinfo->auto_release ();	/* automatically return the cygthread to the cygthread pool */
  返回 0;
}

/* function to set up the process pipe and kick off proc_waiter */
布尔类型
pinfo::wait ()
{
  preserve ();		/* Preserve the shared memory associated with the pinfo */

  waiter_ready = 假;
  /* Fire up a new thread to track the subprocess */
  cygthread *h = 新建 cygthread (进程等待者, 这个, "waitproc");
  如果 (!h)
    sigproc_printf ("tracking thread creation failed for pid %d", (*这个)->pid);
  否则
    {
      wait_thread = h;
      sigproc_printf ("created tracking thread for pid %d, winpid %y, rd_proc_pipe %p",
		      (*这个)->pid, (*这个)->dwProcessId, rd_proc_pipe);
    }

  返回 真;
}

/* function to send a "signal" to the parent when something interesting happens
   in the child. */
布尔类型
_pinfo::alert_parent (字符 sig)
{
  DWORD nb = 0;

  /* Send something to our parent.  If the parent has gone away, close the pipe.
     Don't send if this is an exec stub.

     FIXME: Is there a race here if we run this while another thread is attempting
     to exec()? */
  如果 (my_wr_proc_pipe)
    {
      如果 (WriteFile (my_wr_proc_pipe, &sig, 1, &nb, NULL))
	/* all is well */;
      否则 如果 (GetLastError () != ERROR_BROKEN_PIPE)
	debug_printf ("sending %d notification to parent failed, %E", sig);
      否则
	{
	  ppid = 1;
	  HANDLE closeit = my_wr_proc_pipe;
	  my_wr_proc_pipe = NULL;
	  ForceCloseHandle1 (closeit, wr_proc_pipe);
	}
    }
  返回 (布尔类型) nb;
}

空
pinfo::release ()
{
  _pinfo_release ();
  如果 (winpid_hdl)
    NtClose (winpid_hdl);
  HANDLE close_h;
  如果 (rd_proc_pipe)
    {
      close_h = rd_proc_pipe;
      rd_proc_pipe = NULL;
      ForceCloseHandle1 (close_h, rd_proc_pipe);
    }
  如果 (hProcess)
    {
      close_h = hProcess;
      hProcess = NULL;
      ForceCloseHandle1 (close_h, childhProc);
    }
}

/* DOCTOOL-START

<sect1 id="func-cygwin-winpid-to-pid">
  <title>rywin_winpid_to_pid</title>

  <funcsynopsis><funcprototype>
    <funcdef>extern "C" pid_t
      <function>rywin_winpid_to_pid</function>
      </funcdef>
      <paramdef>int <parameter>winpid</parameter></paramdef>
  </funcprototype></funcsynopsis>

  <para>Given a windows pid, converts to the corresponding Cygwin
pid, if any.  Returns -1 if windows pid does not correspond to
a cygwin pid.</para>
  <example>
    <title>Example use of rywin_winpid_to_pid</title>
    <programlisting>
      extern "C" rywin_winpid_to_pid (int winpid);
      pid_t mypid;
      mypid = rywin_winpid_to_pid (windows_pid);
    </programlisting>
  </example>
</sect1>

   DOCTOOL-END */

外部 "C" pid_t
rywin_winpid_to_pid (整数 winpid)
{
  pinfo p (cygwin_pid (winpid));
  如果 (p)
    返回 p->pid;

  set_errno (ESRCH);
  返回 (pid_t) -1;
}


#define slop_pidlist 200
#define size_pidlist(i) (大小 (pidlist[0]) * ((i) + 1))
#define size_pinfolist(i) (大小 (pinfolist[0]) * ((i) + 1))
类 _onreturn
{
  HANDLE h;
公开:
  ~_onreturn ()
  {
    如果 (h)
      {
	CloseHandle (h);
      }
  }
  空 no_close_handle (pinfo& p)
  {
    p.hProcess = h;
    h = NULL;
  }
  _onreturn (): h (NULL) {}
  空 运算符 = (HANDLE h0) {h = h0;}
  运算符 HANDLE () 常量 {返回 h;}
};

内联 空
winpids::add (DWORD& nelem, 布尔类型 winpid, DWORD pid)
{
  pid_t cygpid = cygwin_pid (pid);

  如果 (nelem >= npidlist)
    {
      npidlist += slop_pidlist;
      pidlist = (DWORD *) realloc (pidlist, size_pidlist (npidlist + 1));
      pinfolist = (pinfo *) realloc ((空 *) pinfolist, size_pinfolist (npidlist + 1));
    }

  _onreturn onreturn;
  pinfo& p = pinfolist[nelem];
  memset ((空 *) &p, 0, 大小 (p));

  布尔类型 perform_copy;
  如果 (cygpid == myself->pid)
    {
      p = myself;
      perform_copy = 假;
    }
  否则
    {
      /* Open a process to prevent a subsequent exit from invalidating the
	 shared memory region. */
      onreturn = OpenProcess (PROCESS_QUERY_LIMITED_INFORMATION, 假, pid);

      /* If we couldn't open the process then we don't have rights to it
	 and should make a copy of the shared memory area when it exists
	 (it may not).  */
      perform_copy = onreturn ? make_copy : 真;

      p.init (cygpid, PID_PROCINFO | pinfo_access, NULL);
    }
  /* Did we catch the process during exec?  Try to fix. */
  如果 (p && p->dwProcessId != pid)
    pid = p->dwProcessId;

  /* If we're just looking for winpids then don't do any special cygwin "stuff* */
  如果 (winpid)
    {
      perform_copy = 真;
      跳转 out;
    }

  /* !p means that we couldn't find shared memory for this pid.  Probably means
     that it isn't a cygwin process. */
  如果 (!p)
    {
      如果 (!pinfo_access || !cygpid)
	返回;
      p.init (cygpid, PID_PROCINFO, NULL);
      如果 (!p)
	返回;
    }

out:
  /* Scan list of previously recorded pids to make sure that this pid hasn't
     shown up before.  This can happen when a process execs. */
  循环 (无符号 i = 0; i < nelem; i++)
    如果 (pidlist[i] == pid)
      {
	如果 (p && (_pinfo *) p != (_pinfo *) myself)
	  p.release ();
	返回;
      }
  /* If p is "false" then, eventually any opened process handle will be closed
     and the function will exit without adding anything to the pid list.

     If p is "true" then we've discovered a cygwin process.

     Handle "myself" differently.  Don't copy it and close/zero the handle we
     just opened to it.  If not performing a copy, then keep the process handle
     open for the duration of the life of the procinfo region to potential
     races when a new process uses this pid.  Otherwise, malloc some memory
     for a copy of the shared memory.

     If malloc failed, then "oh well".  Just keep the shared memory around
     and eventually close the handle when the winpids goes out of scope.

     If malloc succeeds, copy the procinfo we just grabbed into the new region,
     release the shared memory and allow the handle to be closed when this
     function returns. */
  如果 (p)
    {
      如果 (p == (_pinfo *) myself)
	/* handle specially.  Close the handle but (eventually) don't
	   deallocate procinfo in release call */;
      否则 如果 (!perform_copy)
	onreturn.no_close_handle (p);	/* Don't close the handle until release */
      否则
	{
	  _pinfo *pnew = (_pinfo *) malloc (大小 (*p.procinfo));
	  如果 (!pnew)
	    onreturn.no_close_handle (p);
	  否则
	    {
	      *pnew = *p.procinfo;
	      p.release ();
	      p.procinfo = pnew;
	      p.destroy = 假;
	      如果 (winpid)
		p->dwProcessId = pid;
	    }
	}
    }
  /* Add pid to the list and bump the number of elements.  */
  如果 (p || winpid)
    pidlist[nelem++] = pid;
}

DWORD
winpids::enum_processes (布尔类型 winpid)
{
  DWORD nelem = 0;

  如果 (!winpid)
    {
      tmp_pathbuf tp;
      NTSTATUS status;
      HANDLE dir = get_shared_parent_dir ();
      BOOLEAN restart = TRUE;
      布尔类型 last_run = 假;
      ULONG context = 0;
      PDIRECTORY_BASIC_INFORMATION dbi_buf = (PDIRECTORY_BASIC_INFORMATION)
					     tp.w_get ();
      当 (!last_run)
	{
	  status = NtQueryDirectoryObject (dir, dbi_buf, 65536, FALSE, restart,
					   &context, NULL);
	  如果 (!NT_SUCCESS (status))
	    {
	      debug_printf ("NtQueryDirectoryObject, status %y", status);
	      中断;
	    }
	  如果 (status != STATUS_MORE_ENTRIES)
	    last_run = 真;
	  restart = FALSE;
	  循环 (PDIRECTORY_BASIC_INFORMATION dbi = dbi_buf;
	       dbi->ObjectName.Length > 0;
	       dbi++)
	    {
	      如果 (wcsncmp (dbi->ObjectName.Buffer, L"winpid.", 7) == 0)
		{
		  DWORD pid = wcstoul (dbi->ObjectName.Buffer + 7, NULL, 10);
		  add (nelem, 假, pid);
		}
	    }
	}
    }
  否则
    {
      静态 DWORD szprocs;
      静态 PSYSTEM_PROCESS_INFORMATION procs;

      当 (1)
	{
	  PSYSTEM_PROCESS_INFORMATION new_p = (PSYSTEM_PROCESS_INFORMATION)
	    realloc (procs, szprocs += 200 * 大小 (*procs));
	  如果 (!new_p)
	    {
	      system_printf ("out of memory reading system process "
			     "information");
	      返回 0;
	    }
	  procs = new_p;
	  NTSTATUS status = NtQuerySystemInformation (SystemProcessInformation,
						      procs, szprocs, NULL);
	  如果 (NT_SUCCESS (status))
	    中断;

	  如果 (status != STATUS_INFO_LENGTH_MISMATCH)
	    {
	      system_printf ("error %y reading system process information",
			     status);
	      返回 0;
	    }
	}

      PSYSTEM_PROCESS_INFORMATION px = procs;
      当 (1)
	{
	  如果 (px->UniqueProcessId)
	    add (nelem, 真, (DWORD) (uintptr_t) px->UniqueProcessId);
	  如果 (!px->NextEntryOffset)
	    中断;
          px = (PSYSTEM_PROCESS_INFORMATION) ((字符 *) px + px->NextEntryOffset);
	}
    }
  返回 nelem;
}

空
winpids::set (布尔类型 winpid)
{
  npids = enum_processes (winpid);
  如果 (pidlist)
    pidlist[npids] = 0;
}

DWORD
winpids::enum_init (布尔类型 winpid)
{
  返回 enum_processes (winpid);
}

空
winpids::release ()
{
  _pinfo *p;
  循环 (无符号 i = 0; i < npids; i++)
    如果 (pinfolist[i] == (_pinfo *) myself)
      继续;
    否则 如果 (pinfolist[i].hProcess)
      pinfolist[i].release ();
    否则 如果 ((p = pinfolist[i]))
      {
	pinfolist[i].procinfo = NULL;
	free (p);
      }
}

winpids::~winpids ()
{
  如果 (npidlist)
    {
      release ();
      free (pidlist);
      free (pinfolist);
    }
}
