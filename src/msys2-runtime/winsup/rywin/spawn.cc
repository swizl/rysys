/* spawn.cc

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include <stdlib.h>
#include <unistd.h>
#include <process.h>
#include <sys/wait.h>
#include <wchar.h>
#include <ctype.h>
#include <sys/cygwin.h>
#include "cygerrno.h"
#include "security.h"
#include "sigproc.h"
#include "pinfo.h"
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#include "child_info.h"
#include "environ.h"
#include "cygtls.h"
#include "tls_pbuf.h"
#include "winf.h"
#include "ntdll.h"
#include "shared_info.h"

/* Add .exe to PROG if not already present and see if that exists.
   If not, return PROG (converted from posix to win32 rules if necessary).
   The result is always BUF.

   Returns (possibly NULL) suffix */

静态 常量 字符 *
可能后缀 (常量 字符 *prog, path_conv& buf, 整数& err, 无符号 opt)
{
  常量 字符 *ext;

  err = 0;
  debug_printf ("prog '%s'", prog);
  buf.check (prog,
	     PC_SYM_FOLLOW | PC_SYM_NOFOLLOW_REP | PC_NULLEMPTY | PC_POSIX,
	     stat_suffixes);

  如果 (buf.isdir ())
    {
      err = EACCES;
      ext = NULL;
    }
  否则 如果 (!buf.exists ())
    {
      err = ENOENT;
      ext = NULL;
    }
  否则 如果 (buf.known_suffix ())
    ext = buf.get_win32 () + (buf.known_suffix () - buf.get_win32 ());
  否则
    ext = strchr (buf.get_win32 (), '\0');

  debug_printf ("buf %s, suffix found '%s'", (字符 *) buf.get_win32 (), ext);
  返回 ext;
}

/* Find an executable name, possibly by appending known executable suffixes
   to it.  The path_conv struct 'buf' is filled and contains both, win32 and
   posix path of the target file.  Any found suffix is returned in known_suffix.
   Eventually the posix path in buf is overwritten with the exact path as it
   gets constructed for the path search.  The reason is that the path is used
   to create argv[0] in av::setup, and this requires that the filename stays
   intact, instead of being resolved if the file is a symlink.

   If the file is not found and !FE_NNF then the POSIX version of name is
   placed in buf and returned.  Otherwise the contents of buf is undefined
   and NULL is returned.  */
常量 字符 *
find_exec (常量 字符 *name, path_conv& buf, 常量 字符 *search,
	   无符号 opt, 常量 字符 **known_suffix)
{
  常量 字符 *suffix = "";
  常量 字符 *retval = NULL;
  tmp_pathbuf tp;
  字符 *tmp_path;
  字符 *tmp = tp.c_get ();
  布尔类型 has_slash = !!strpbrk (name, "/\\");
  整数 err = 0;
  布尔类型 eopath = 假;

  debug_printf ("find_exec (%s)", name);

  /* Check to see if file can be opened as is first. */
  如果 ((has_slash || opt & FE_CWD)
      && (suffix = 可能后缀 (name, buf, err, opt)) != NULL)
    {
      /* Overwrite potential symlink target with original path.
	 See comment preceeding this method. */
      tmp_path = tmp;
      如果 (!has_slash)
	tmp_path = stpcpy (tmp, "./");
      stpcpy (tmp_path, name);
      buf.set_posix (tmp);
      retval = buf.get_posix ();
      跳转 out;
    }

  常量 字符 *path;
  /* If it starts with a slash, it's a PATH-like pathlist.  Otherwise it's
     the name of an environment variable. */
  如果 (strchr (search, '/'))
    *stpncpy (tmp, search, NT_MAX_PATH - 1) = '\0';
  否则 如果 (has_slash || isdrive (name))
    跳转 errout;
  /* Search the current directory when PATH is absent. This feature is
     added for Linux compatibility, but it is deprecated. POSIX notes
     that a conforming application shall use an explicit path name to
     specify the current working directory. */
  否则 如果 (!(path = getenv (search)) || !*path)
    strcpy (tmp, ".");
  否则
    *stpncpy (tmp, path, NT_MAX_PATH - 1) = '\0';

  path = tmp;
  debug_printf ("searchpath %s", path);

  tmp_path = tp.c_get ();
  做
    {
      字符 *eotmp = strccpy (tmp_path, &path, ':');
      如果 (*path)
	path++;
      否则
	eopath = 真;
      /* An empty path or '.' means the current directory, but we've
	 already tried that.  */
      如果 ((opt & FE_CWD) && (tmp_path[0] == '\0'
			     || (tmp_path[0] == '.' && tmp_path[1] == '\0')))
	继续;
      /* An empty path means the current directory. This feature is
	 added for Linux compatibility, but it is deprecated. POSIX
	 notes that a conforming application shall use an explicit
	 pathname to specify the current working directory. */
      否则 如果 (tmp_path[0] == '\0')
	eotmp = stpcpy (tmp_path, ".");

      *eotmp++ = '/';
      stpcpy (eotmp, name);

      debug_printf ("trying %s", tmp_path);

      整数 err1;

      如果 ((suffix = 可能后缀 (tmp_path, buf, err1, opt)) != NULL)
	{
	  如果 (buf.has_acls () && check_file_access (buf, X_OK, 真))
	    继续;
	  /* Overwrite potential symlink target with original path.
	     See comment preceeding this method. */
	  buf.set_posix (tmp_path);
	  retval = buf.get_posix ();
	  跳转 out;
	}

    }
  当 (!eopath);

 errout:
  /* Couldn't find anything in the given path.
     Take the appropriate action based on FE_NNF. */
  如果 (!(opt & FE_NNF))
    {
      buf.check (name, PC_SYM_FOLLOW | PC_POSIX);
      retval = buf.get_posix ();
    }

 out:
  debug_printf ("%s = find_exec (%s)", (字符 *) buf.get_posix (), name);
  如果 (known_suffix)
    *known_suffix = suffix ?: strchr (buf.get_win32 (), '\0');
  如果 (!retval && err)
    set_errno (err);
  返回 retval;
}

/* Utility for child_info_spawn::worker.  */

静态 HANDLE
handle (整数 fd, 布尔类型 writing)
{
  HANDLE h;
  cygheap_fdget cfd (fd);

  如果 (cfd < 0)
    h = INVALID_HANDLE_VALUE;
  否则 如果 (cfd->close_on_exec ())
    h = INVALID_HANDLE_VALUE;
  否则 如果 (!writing)
    h = cfd->get_handle_nat ();
  否则
    h = cfd->get_output_handle_nat ();

  返回 h;
}

整数
iscmd (常量 字符 *argv0, 常量 字符 *what)
{
  整数 n;
  n = strlen (argv0) - strlen (what);
  如果 (n >= 2 && argv0[1] != ':')
    返回 0;
  返回 n >= 0 && strcasematch (argv0 + n, what) &&
	 (n == 0 || isdirsep (argv0[n - 1]));
}

#define ILLEGAL_SIG_FUNC_PTR ((_sig_func_ptr) (-2))
结构体 system_call_handle
{
  _sig_func_ptr oldint;
  _sig_func_ptr oldquit;
  sigset_t oldmask;
  __pthread_cleanup_handler cleanup_handler;

  布尔类型 is_system_call ()
  {
    返回 oldint != ILLEGAL_SIG_FUNC_PTR;
  }
  system_call_handle (布尔类型 issystem)
  {
    如果 (!issystem)
      oldint = ILLEGAL_SIG_FUNC_PTR;
    否则
      {
	sig_send (NULL, __SIGHOLD);
	oldint = NULL;
      }
  }
  空 arm()
  {
    如果 (is_system_call ())
      {
	sigset_t child_block;
	oldint = signal (SIGINT,  SIG_IGN);
	oldquit = signal (SIGQUIT, SIG_IGN);
	sigemptyset (&child_block);
	sigaddset (&child_block, SIGCHLD);
	sigprocmask (SIG_BLOCK, &child_block, &oldmask);
	sig_send (NULL, __SIGNOHOLD);

	cleanup_handler = { system_call_handle::cleanup, 这个, NULL };
	_pthread_cleanup_push (&cleanup_handler);
      }
  }
  ~system_call_handle ()
  {
    如果 (is_system_call ())
      _pthread_cleanup_pop (1);
  }
  静态 空 cleanup (空 *arg)
  {
# define this_ ((system_call_handle *) arg)
    如果 (this_->is_system_call ())
      {
	signal (SIGINT, this_->oldint);
	signal (SIGQUIT, this_->oldquit);
	sigprocmask (SIG_SETMASK, &(this_->oldmask), NULL);
      }
  }
# undef this_
};

child_info_spawn NO_COPY ch_spawn;

外部 "C" 空 __posix_spawn_sem_release (空 *sem, 整数 error);

外部 DWORD mutex_timeout; /* defined in fhandler_termios.cc */

整数
child_info_spawn::worker (常量 字符 *prog_arg, 常量 字符 *常量 *argv,
			  常量 字符 *常量 envp[], 整数 mode,
			  整数 in__stdin, 整数 in__stdout)
{
  布尔类型 rc;
  整数 res = -1;

  /* Environment variable MSYS2_ARG_CONV_EXCL contains a list
     of ';' separated argument prefixes to pass un-modified.
     A value of * means don't convert any arguments. */
  字符* msys2_arg_conv_excl_env = getenv("MSYS2_ARG_CONV_EXCL");
  字符* msys2_arg_conv_excl = NULL;
  size_t msys2_arg_conv_excl_count = 0;
  如果 (msys2_arg_conv_excl_env)
    {
      msys2_arg_conv_excl = (字符*)alloca (strlen(msys2_arg_conv_excl_env)+1);
      strcpy (msys2_arg_conv_excl, msys2_arg_conv_excl_env);
      msys2_arg_conv_excl_count = string_split_delimited (msys2_arg_conv_excl, ';');
    }

  /* Check if we have been called from exec{lv}p or spawn{lv}p and mask
     mode to keep only the spawn mode. */
  布尔类型 p_type_exec = !!(mode & _P_PATH_TYPE_EXEC);
  mode = _P_MODE (mode);

  如果 (prog_arg == NULL)
    {
      syscall_printf ("prog_arg is NULL");
      set_errno (EFAULT);	/* As on Linux. */
      返回 -1;
    }
  如果 (!prog_arg[0])
    {
      syscall_printf ("prog_arg is empty");
      set_errno (ENOENT);	/* Per POSIX */
      返回 -1;
    }

  syscall_printf ("mode = %d, prog_arg = %.9500s", mode, prog_arg);

  /* FIXME: This is no error condition on Linux. */
  如果 (argv == NULL)
    {
      syscall_printf ("argv is NULL");
      set_errno (EINVAL);
      返回 -1;
    }

  av newargv;
  linebuf cmd;
  PWCHAR envblock = NULL;
  path_conv real_path;
  布尔类型 reset_sendsig = 假;

  tmp_pathbuf tp;
  PWCHAR runpath = tp.w_get ();
  整数 c_flags;

  STARTUPINFOW si = {};

  fhandler_termios::spawn_worker term_spawn_worker;

  system_call_handle system_call (mode == _P_SYSTEM);

  __try
    {
      child_info_types chtype;
      如果 (mode == _P_OVERLAY)
	chtype = _CH_EXEC;
      否则
	chtype = _CH_SPAWN;

      moreinfo = cygheap_exec_info::alloc ();

      /* CreateProcess takes one long string that is the command line (sigh).
	 We need to quote any argument that has whitespace or embedded "'s.  */

      整数 ac;
      循环 (ac = 0; argv[ac]; ac++)
	;

      整数 err;
      常量 字符 *ext;
      如果 ((ext = 可能后缀 (prog_arg, real_path, err, FE_NADA)) == NULL)
	{
	  set_errno (err);
	  res = -1;
	  __leave;
	}

      res = newargv.setup (prog_arg, real_path, ext, ac, argv, p_type_exec);

      如果 (res)
	__leave;

      如果 (!real_path.iscygexec () && ::cygheap->cwd.get_error ())
	{
	  small_printf ("Error: Current working directory %s.\n"
			"Can't start native Windows application from here.\n\n",
			::cygheap->cwd.get_error_desc ());
	  set_errno (::cygheap->cwd.get_error ());
	  res = -1;
	  __leave;
	}

      如果 (real_path.iscygexec ())
	{
	  moreinfo->argc = newargv.argc;
	  moreinfo->argv = newargv;
	}
      否则
	{
	  循环 (整数 i = 0; i < newargv.argc; i++)
	    {
	      //convert argv to win32
	      整数 newargvlen = strlen (newargv[i]);
	      字符 *tmpbuf = (字符 *)malloc (newargvlen + 1);
	      memcpy (tmpbuf, newargv[i], newargvlen + 1);
	      tmpbuf = arg_heuristic_with_exclusions(tmpbuf, msys2_arg_conv_excl, msys2_arg_conv_excl_count);
	      debug_printf("newargv[%d] = %s", i, newargv[i]);
	      newargv.replace (i, tmpbuf);
	      free (tmpbuf);
	    }
	}
      如果 ((wincmdln || !real_path.iscygexec ())
	   && !cmd.fromargv (newargv, real_path.get_win32 (),
			     real_path.iscygexec ()))
	{
	  res = -1;
	  __leave;
	}


      如果 (mode != _P_OVERLAY || !real_path.iscygexec ()
	  || !DuplicateHandle (GetCurrentProcess (), myself.shared_handle (),
			       GetCurrentProcess (), &moreinfo->myself_pinfo,
			       0, TRUE, DUPLICATE_SAME_ACCESS))
	moreinfo->myself_pinfo = NULL;
      否则
	VerifyHandle (moreinfo->myself_pinfo);

      PROCESS_INFORMATION pi;
      pi.hProcess = pi.hThread = NULL;
      pi.dwProcessId = pi.dwThreadId = 0;

      c_flags = GetPriorityClass (GetCurrentProcess ());
      sigproc_printf ("priority class %d", c_flags);

      /* Per MSDN, this must be specified even if lpEnvironment is set to NULL,
	 otherwise UNICODE characters in the parent environment are not copied
	 correctly to the child.  Omitting it may scramble %PATH% on non-English
	 systems. */
      c_flags |= CREATE_UNICODE_ENVIRONMENT;

      /* Add CREATE_DEFAULT_ERROR_MODE flag for non-Cygwin processes so they
	 get the default error mode instead of inheriting the mode Cygwin
	 uses.  This allows things like Windows Error Reporting/JIT debugging
	 to work with processes launched from a Cygwin shell. */
      如果 (winjitdebug && !real_path.iscygexec ())
	c_flags |= CREATE_DEFAULT_ERROR_MODE;

      /* We're adding the CREATE_BREAKAWAY_FROM_JOB flag here to workaround
	 issues with the "Program Compatibility Assistant (PCA) Service".
	 For some reason, when starting long running sessions from mintty(*),
	 the affected svchost.exe process takes more and more memory and at one
	 point takes over the CPU.  At this point the machine becomes
	 unresponsive.  The only way to get back to normal is to stop the
	 entire mintty session, or to stop the PCA service.  However, a process
	 which is controlled by PCA is part of a compatibility job, which
	 allows child processes to break away from the job.  This helps to
	 avoid this issue.

	 First we call IsProcessInJob.  It fetches the information whether or
	 not we're part of a job 20 times faster than QueryInformationJobObject.

	 (*) Note that this is not mintty's fault.  It has just been observed
	 with mintty in the first place.  See the archives for more info:
	 http://cygwin.com/ml/cygwin-developers/2012-02/msg00018.html */
      JOBOBJECT_BASIC_LIMIT_INFORMATION jobinfo;
      BOOL is_in_job;

      如果 (IsProcessInJob (GetCurrentProcess (), NULL, &is_in_job)
	  && is_in_job
	  && QueryInformationJobObject (NULL, JobObjectBasicLimitInformation,
				     &jobinfo, 大小 jobinfo, NULL)
	  && (jobinfo.LimitFlags & (JOB_OBJECT_LIMIT_BREAKAWAY_OK
				    | JOB_OBJECT_LIMIT_SILENT_BREAKAWAY_OK)))
	{
	  debug_printf ("Add CREATE_BREAKAWAY_FROM_JOB");
	  c_flags |= CREATE_BREAKAWAY_FROM_JOB;
	}

      如果 (mode == _P_DETACH)
	c_flags |= DETACHED_PROCESS;
      否则
	fhandler_console::need_invisible ();

      如果 (mode != _P_OVERLAY)
	myself->exec_sendsig = NULL;
      否则
	{
	  /* Reset sendsig so that any process which wants to send a signal
	     to this pid will wait for the new process to become active.
	     Save the old value in case the exec fails.  */
	  如果 (!myself->exec_sendsig)
	    {
	      myself->exec_sendsig = myself->sendsig;
	      myself->exec_dwProcessId = myself->dwProcessId;
	      myself->sendsig = NULL;
	      reset_sendsig = 真;
	    }
	}

      USHORT len = real_path.get_nt_native_path ()->Length / 大小 (WCHAR);
      如果 (RtlEqualUnicodePathPrefix (real_path.get_nt_native_path (),
				     &ro_u_natp, FALSE))
	{
	  runpath = real_path.get_wide_win32_path (runpath);
	  /* If the executable path length is < MAX_PATH, make sure the long
	     path win32 prefix is removed from the path to make subsequent
	     not long path aware native Win32 child processes happy. */
	  如果 (len < MAX_PATH + 4)
	    {
	      如果 (runpath[5] == ':')
		runpath += 4;
	      否则 如果 (len < MAX_PATH + 6)
		*(runpath += 6) = L'\\';
	    }
	}
      否则 如果 (len < NT_MAX_PATH - ro_u_globalroot.Length / 大小 (WCHAR))
	{
	  UNICODE_STRING rpath;

	  RtlInitEmptyUnicodeString (&rpath, runpath,
				     (NT_MAX_PATH - 1) * 大小 (WCHAR));
	  RtlCopyUnicodeString (&rpath, &ro_u_globalroot);
	  RtlAppendUnicodeStringToString (&rpath,
					  real_path.get_nt_native_path ());
	}
      否则
	{
	  set_errno (ENAMETOOLONG);
	  res = -1;
	  __leave;
	}

      cygbench ("spawn-worker");

      如果 (!real_path.iscygexec())
	::cygheap->fdtab.set_file_pointers_for_exec ();

      /* If we switch the user, merge the user's Windows environment. */
      布尔类型 switch_user = ::cygheap->user.issetuid ()
			 && (::cygheap->user.saved_uid
			     != ::cygheap->user.real_uid);
      布尔类型 keep_posix = (iscmd (argv[0], "strace.exe")
			|| iscmd (argv[0], "strace")) ? 真 : real_path.iscygexec ();
      moreinfo->envp = build_env (envp, envblock, moreinfo->envc,
				  real_path.iscygexec (),
				  switch_user ? ::cygheap->user.primary_token ()
					      : NULL,
				  keep_posix);
      如果 (!moreinfo->envp || !envblock)
	{
	  set_errno (E2BIG);
	  res = -1;
	  __leave;
	}
      set (chtype, real_path.iscygexec ());
      __stdin = in__stdin;
      __stdout = in__stdout;
      record_children ();

      si.lpReserved2 = (LPBYTE) 这个;
      si.cbReserved2 = 大小 (*这个);

      /* Depends on set call above.
	 Some file types might need extra effort in the parent after CreateProcess
	 and before copying the datastructures to the child.  So we have to start
	 the child in suspend state, unfortunately, to avoid a race condition. */
      如果 (!newargv.win16_exe
	  && (!iscygwin () || mode != _P_OVERLAY
	      || ::cygheap->fdtab.need_fixup_before ()))
	c_flags |= CREATE_SUSPENDED;
      /* If a native application should be spawned, we test here if the spawning
	 process is running in a console and, if so, if it's a foreground or
	 background process.  If it's a background process, we start the native
	 process with the CREATE_NEW_PROCESS_GROUP flag set.  This lets the native
	 process ignore Ctrl-C by default.  If we don't do that, pressing Ctrl-C
	 in a console will break native processes running in the background,
	 because the Ctrl-C event is sent to all processes in the console, unless
	 they ignore it explicitely.  CREATE_NEW_PROCESS_GROUP does that for us. */
      pid_t ctty_pgid =
	::cygheap->ctty ? ::cygheap->ctty->tc_getpgid () : 0;
      如果 (!iscygwin () && ctty_pgid && ctty_pgid != myself->pgid)
	c_flags |= CREATE_NEW_PROCESS_GROUP;

      如果 (mode == _P_DETACH)
	/* all set */;
      否则 如果 (mode != _P_OVERLAY || !my_wr_proc_pipe)
	prefork ();
      否则
	wr_proc_pipe = my_wr_proc_pipe;

      /* Don't allow child to inherit these handles if it's not a Cygwin program.
	 wr_proc_pipe will be injected later.  parent won't be used by the child
	 so there is no reason for the child to have it open as it can confuse
	 ps into thinking that children of windows processes are all part of
	 the same "execed" process.
	 FIXME: Someday, make it so that parent is never created when starting
	 non-Cygwin processes. */
      如果 (!iscygwin ())
	{
	  SetHandleInformation (wr_proc_pipe, HANDLE_FLAG_INHERIT, 0);
	  SetHandleInformation (parent, HANDLE_FLAG_INHERIT, 0);
	}
      /* FIXME: racy */
      如果 (mode != _P_OVERLAY)
	SetHandleInformation (my_wr_proc_pipe, HANDLE_FLAG_INHERIT, 0);
      parent_winpid = GetCurrentProcessId ();

      PSECURITY_ATTRIBUTES sa = (PSECURITY_ATTRIBUTES) alloca (1024);
      如果 (!sec_user_nih (sa, cygheap->user.sid (),
			 well_known_authenticated_users_sid,
			 PROCESS_QUERY_LIMITED_INFORMATION))
	sa = &sec_none_nih;

      如果 (!real_path.iscygexec () && mode == _P_OVERLAY)
	{
	  LONG pidflags = PID_NOTCYGWIN;
	  如果 (c_flags & CREATE_NEW_PROCESS_GROUP)
	    pidflags |= PID_NEW_PG;
	  InterlockedOr ((LONG *) &myself->process_state, pidflags);
	}

      整数 fileno_stdin = in__stdin < 0 ? 0 : in__stdin;
      整数 fileno_stdout = in__stdout < 0 ? 1 : in__stdout;
      整数 fileno_stderr = 2;

      布尔类型 no_pcon = mode != _P_OVERLAY && mode != _P_WAIT;
      term_spawn_worker.setup (iscygwin (), handle (fileno_stdin, 假),
			       real_path, no_pcon, reset_sendsig, envblock);

      /* Set up needed handles for stdio */
      si.dwFlags = STARTF_USESTDHANDLES;
      si.hStdInput = handle (fileno_stdin, 假);
      si.hStdOutput = handle (fileno_stdout, 真);
      si.hStdError = handle (fileno_stderr, 真);

      si.cb = 大小 (si);

      如果 (!iscygwin ())
	init_console_handler (CTTY_IS_VALID (myself->ctty));

    loop:
      /* When ruid != euid we create the new process under the current original
	 account and impersonate in child, this way maintaining the different
	 effective vs. real ids.
	 FIXME: If ruid != euid and ruid != saved_uid we currently give
	 up on ruid. The new process will have ruid == euid. */
      ::cygheap->user.deimpersonate ();

      cygpid = (mode != _P_OVERLAY) ? create_cygwin_pid () : myself->pid;

      cygheap->lock ();
      refresh_cygheap ();
      宽字符 wcmd[(size_t) cmd];
      如果 (!::cygheap->user.issetuid ()
	  || (::cygheap->user.saved_uid == ::cygheap->user.real_uid
	      && ::cygheap->user.saved_gid == ::cygheap->user.real_gid
	      && !::cygheap->user.groups.issetgroups ()
	      && !::cygheap->user.setuid_to_restricted))
	{
	  rc = CreateProcessW (runpath,		/* image name w/ full path */
			       cmd.wcs (wcmd),	/* what was passed to exec */
			       sa,		/* process security attrs */
			       sa,		/* thread security attrs */
			       TRUE,		/* inherit handles */
			       c_flags,
			       envblock,	/* environment */
			       NULL,
			       &si,
			       &pi);
	}
      否则
	{
	  /* Give access to myself */
	  如果 (mode == _P_OVERLAY)
	    myself.set_acl();

	  HWINSTA hwst = NULL;
	  HWINSTA hwst_orig = GetProcessWindowStation ();
	  HDESK hdsk = NULL;
	  HDESK hdsk_orig = GetThreadDesktop (GetCurrentThreadId ());
	  /* Don't create WindowStation and Desktop for restricted child. */
	  如果 (!::cygheap->user.setuid_to_restricted)
	    {
	      PSECURITY_ATTRIBUTES sa;
	      WCHAR sid[128];
	      WCHAR wstname[1024] = { L'\0' };

	      sa = sec_user ((PSECURITY_ATTRIBUTES) alloca (1024),
			     ::cygheap->user.sid ());
	      /* We're creating a window station per user, not per logon
		 session.  It doesn't make sense in terms of security to
		 create a new window station for every logon of the same user.
		 It just fills up the system with window stations. */
	      hwst = CreateWindowStationW (::cygheap->user.get_windows_id (sid),
					   0, GENERIC_READ | GENERIC_WRITE, sa);
	      如果 (!hwst)
		system_printf ("CreateWindowStation failed, %E");
	      否则 如果 (!SetProcessWindowStation (hwst))
		system_printf ("SetProcessWindowStation failed, %E");
	      否则 如果 (!(hdsk = CreateDesktopW (L"Default", NULL, NULL, 0,
						GENERIC_ALL, sa)))
		system_printf ("CreateDesktop failed, %E");
	      否则
		{
		  wcpcpy (wcpcpy (wstname, sid), L"\\Default");
		  si.lpDesktop = wstname;
		  debug_printf ("Desktop: %W", si.lpDesktop);
		}
	    }

	  rc = CreateProcessAsUserW (::cygheap->user.primary_token (),
			       runpath,		/* image name w/ full path */
			       cmd.wcs (wcmd),	/* what was passed to exec */
			       sa,		/* process security attrs */
			       sa,		/* thread security attrs */
			       TRUE,		/* inherit handles */
			       c_flags,
			       envblock,	/* environment */
			       NULL,
			       &si,
			       &pi);
	  如果 (hwst)
	    {
	      SetProcessWindowStation (hwst_orig);
	      CloseWindowStation (hwst);
	    }
	  如果 (hdsk)
	    {
	      SetThreadDesktop (hdsk_orig);
	      CloseDesktop (hdsk);
	    }
	}

      如果 (mode != _P_OVERLAY)
	SetHandleInformation (my_wr_proc_pipe, HANDLE_FLAG_INHERIT,
			      HANDLE_FLAG_INHERIT);

      /* Set errno now so that debugging messages from it appear before our
	 final debugging message [this is a general rule for debugging
	 messages].  */
      如果 (!rc)
	{
	  __seterrno ();
	  syscall_printf ("CreateProcess failed, %E");
	  /* If this was a failed exec, restore the saved sendsig. */
	  如果 (reset_sendsig)
	    {
	      myself->sendsig = myself->exec_sendsig;
	      myself->exec_sendsig = NULL;
	    }
	  InterlockedAnd ((LONG *) &myself->process_state,
			  ~(PID_NOTCYGWIN|PID_NEW_PG));
	  /* Reset handle inheritance to default when the execution of a'
	     non-Cygwin process fails.  Only need to do this for _P_OVERLAY
	     since the handle will be closed otherwise.  Don't need to do
	     this for 'parent' since it will be closed in every case.
	     See FIXME above. */
	  如果 (!iscygwin () && mode == _P_OVERLAY)
	    SetHandleInformation (wr_proc_pipe, HANDLE_FLAG_INHERIT,
				  HANDLE_FLAG_INHERIT);
	  如果 (wr_proc_pipe == my_wr_proc_pipe)
	    wr_proc_pipe = NULL; /* We still own it: don't nuke in destructor */

	  /* Restore impersonation. In case of _P_OVERLAY this isn't
	     allowed since it would overwrite child data. */
	  如果 (mode != _P_OVERLAY)
	    ::cygheap->user.reimpersonate ();

	  res = -1;
	  cygheap->unlock ();
	  __leave;
	}

      /* The CREATE_SUSPENDED case is handled below */
      如果 (iscygwin () && !(c_flags & CREATE_SUSPENDED))
	strace.write_childpid (pi.dwProcessId);

      /* Fixup the parent data structures if needed and resume the child's
	 main thread. */
      如果 (::cygheap->fdtab.need_fixup_before ())
	::cygheap->fdtab.fixup_before_exec (pi.dwProcessId);

      /* Print the original program name here so the user can see that too.  */
      syscall_printf ("pid %d, prog_arg %s, cmd line %.9500s)",
		      rc ? cygpid : (无符号 整数) -1, prog_arg, (常量 字符 *) cmd);

      /* Name the handle similarly to proc_subproc. */
      ProtectHandle1 (pi.hProcess, childhProc);

      /* Start the child running for non-cygwin process*/
      如果 (!iscygwin () && (c_flags & CREATE_SUSPENDED))
	{
	  /* Inject a non-inheritable wr_proc_pipe handle into child so that we
	     can accurately track when the child exits without keeping this
	     process waiting around for it to exit.  */
	  DuplicateHandle (GetCurrentProcess (), wr_proc_pipe, pi.hProcess,
			   NULL, 0, 假, DUPLICATE_SAME_ACCESS);
	  ResumeThread (pi.hThread);
	  term_spawn_worker.wait_for_resume_if_necessary (pi);
	}

      如果 (mode == _P_OVERLAY)
	{
	  myself->dwProcessId = pi.dwProcessId;
	  strace.execing = 1;
	  myself.hProcess = hExeced = pi.hProcess;
	  HANDLE old_winpid_hdl = myself.shared_winpid_handle ();
	  /* We have to create a new winpid symlink on behalf of the child
	     process. For Cygwin processes we also have to create a reference
	     in the child. */
	  myself.create_winpid_symlink ();
	  如果 (real_path.iscygexec ())
	    DuplicateHandle (GetCurrentProcess (),
			     myself.shared_winpid_handle (),
			     pi.hProcess, NULL, 0, 0, DUPLICATE_SAME_ACCESS);
	  NtClose (old_winpid_hdl);
	  real_path.get_wide_win32_path (myself->progname); // FIXME: race?
	  sigproc_printf ("new process name %W", myself->progname);
	}
      否则
	{
	  myself->set_has_pgid_children ();
	  ProtectHandle (pi.hThread);
	  pinfo child (cygpid,
		       PID_IN_USE |
		       (real_path.iscygexec () ? 0 : PID_NOTCYGWIN) |
		       ((c_flags & CREATE_NEW_PROCESS_GROUP) ? PID_NEW_PG : 0));
	  如果 (!child)
	    {
	      syscall_printf ("pinfo failed");
	      如果 (get_errno () != ENOMEM)
		set_errno (EAGAIN);
	      res = -1;
	      cygheap->unlock ();
	      __leave;
	    }
	  child->dwProcessId = pi.dwProcessId;
	  child.hProcess = pi.hProcess;

	  real_path.get_wide_win32_path (child->progname);
	  /* This introduces an unreferenced, open handle into the child.
	     The purpose is to keep the pid shared memory open so that all
	     of the fields filled out by child.remember do not disappear
	     and so there is not a brief period during which the pid is
	     not available. */
	  DuplicateHandle (GetCurrentProcess (), child.shared_handle (),
			   pi.hProcess, NULL, 0, 0, DUPLICATE_SAME_ACCESS);
	  如果 (!real_path.iscygexec ())
	    {
	      /* If the child process is not a Cygwin process, we have to
		 create a new winpid symlink and induce it into the child
		 process as well to keep it over the lifetime of the child. */
	      child.create_winpid_symlink ();
	      DuplicateHandle (GetCurrentProcess (),
			       child.shared_winpid_handle (),
			       pi.hProcess, NULL, 0, 0, DUPLICATE_SAME_ACCESS);
	    }
	  child->start_time = time (NULL); /* Register child's starting time. */
	  child->nice = myself->nice;
	  child->sched_policy = myself->sched_policy;
	  child->sched_reset_on_fork = 假;
	  postfork (child);
	  如果 (mode != _P_DETACH
	      && (!child.remember () || !child.attach ()))
	    {
	      /* FIXME: Child in strange state now */
	      CloseHandle (pi.hProcess);
	      ForceCloseHandle (pi.hThread);
	      res = -1;
	      cygheap->unlock ();
	      __leave;
	    }
	}

      /* Start the child running for cygwin process*/
      如果 (iscygwin () && (c_flags & CREATE_SUSPENDED))
	{
	  ResumeThread (pi.hThread);
	  strace.write_childpid (pi.dwProcessId);
	}
      ForceCloseHandle (pi.hThread);

      sigproc_printf ("spawned windows pid %d", pi.dwProcessId);

      布尔类型 synced;
      如果 ((mode == _P_DETACH || mode == _P_NOWAIT) && !iscygwin ())
	synced = 假;
      否则
	/* Just mark a non-cygwin process as 'synced'.  We will still eventually
	   wait for it to exit in maybe_set_exit_code_from_windows(). */
	synced = iscygwin () ? sync (pi.dwProcessId, pi.hProcess, INFINITE) : 真;
      cygheap->unlock ();

      开关 (mode)
	{
	情况 _P_OVERLAY:
	  /* sync() 在 exec 存根带 proc pipe 时关闭了子进程句柄（pi.hProcess = NULL）。
	     musl 客户端的 _exit 走原始 ExitProcess，不会写共享 exitcode，所以这里重新
	     打开 exec 后进程的句柄，供 myself.exit(EXITCODE_NOSET) 在 maybe_set 里
	     等待其退出并代写退出码，父进程 waitpid 才能拿到真实状态。 */
	  如果 (!pi.hProcess)
	    {
	      myself.hProcess = NULL;
	      myself.hProcess = OpenProcess (SYNCHRONIZE
					     | PROCESS_QUERY_LIMITED_INFORMATION,
					     假, pi.dwProcessId);
	    }
	  如果 (!synced)
	    {
	      如果 (!proc_retry (pi.hProcess))
		{
		  跳转 loop;
		}
	      close_all_files (真);
	    }
	  否则
	    {
	      close_all_files (iscygwin ());
	      如果 (!my_wr_proc_pipe
		  && WaitForSingleObject (pi.hProcess, 0) == WAIT_TIMEOUT)
		wait_for_myself ();
	    }
	  如果 (sem)
	    __posix_spawn_sem_release (sem, 0);
	  如果 (term_spawn_worker.need_cleanup ())
	    {
	      LONG prev_sigExeced = sigExeced;
	      当 (cygwait (pi.hProcess, 100) != WAIT_OBJECT_0)
		/* If child process does not exit in predetermined time
		   period, the process does not seem to be terminated by
		   the signal sigExeced. Therefore, clear sigExeced here. */
		prev_sigExeced =
		  InterlockedCompareExchange (&sigExeced, 0, prev_sigExeced);
	      term_spawn_worker.cleanup ();
	    }
	  /* Make sure that ctrl_c_handler() is not on going. Calling
	     init_console_handler(false) locks until returning from
	     ctrl_c_handler(). This insures that setting sigExeced
	     on Ctrl-C key has been completed. */
	  init_console_handler (假);
	  fhandler_termios::atexit_func ();
	  myself.exit (EXITCODE_NOSET);
	  中断;
	情况 _P_WAIT:
	情况 _P_SYSTEM:
	  system_call.arm ();
	  如果 (waitpid (cygpid, &res, 0) != cygpid)
	    res = -1;
	  term_spawn_worker.cleanup ();
	  中断;
	情况 _P_DETACH:
	  res = 0;	/* Lost all memory of this child. */
	  中断;
	情况 _P_NOWAIT:
	情况 _P_NOWAITO:
	情况 _P_VFORK:
	  res = cygpid;
	  中断;
	默认:
	  中断;
	}
    }
  __except (NO_ERROR)
    {
      如果 (get_errno () == ENOMEM)
	set_errno (E2BIG);
      否则
	set_errno (EFAULT);
      res = -1;
    }
  __endtry
  term_spawn_worker.cleanup ();
  这个->cleanup ();
  如果 (envblock)
    free (envblock);

  返回 (整数) res;
}

外部 "C" 整数
cwait (整数 *result, 整数 pid, 整数)
{
  返回 waitpid (pid, result, 0);
}

/*
* Helper function for spawn runtime calls.
* Doesn't search the path.
*/

外部 "C" 整数
spawnve (整数 mode, 常量 字符 *path, 常量 字符 *常量 *argv,
       常量 字符 *常量 *envp)
{
  静态 字符 *常量 empty_env[] = { NULL };

  整数 ret;

  syscall_printf ("spawnve (%s, %s, %p)", path, argv[0], envp);

  如果 (!envp)
    envp = empty_env;

  child_info_spawn ch_spawn_local (_CH_NADA);
  开关 (_P_MODE (mode))
    {
    情况 _P_OVERLAY:
      ch_spawn.worker (path, argv, envp, mode);
      /* Errno should be set by worker.  */
      ret = -1;
      中断;
    情况 _P_VFORK:
    情况 _P_NOWAIT:
    情况 _P_NOWAITO:
    情况 _P_WAIT:
    情况 _P_DETACH:
    情况 _P_SYSTEM:
      ret = ch_spawn_local.worker (path, argv, envp, mode);
      中断;
    默认:
      set_errno (EINVAL);
      ret = -1;
      中断;
    }
  返回 ret;
}

/*
* spawn functions as implemented in the MS runtime library.
* Most of these based on (and copied from) newlib/libc/posix/execXX.c
*/

外部 "C" 整数
spawnl (整数 mode, 常量 字符 *path, 常量 字符 *arg0, ...)
{
  整数 i;
  va_list args;
  常量 字符 *argv[256];

  va_start (args, arg0);
  argv[0] = arg0;
  i = 1;

  做
      argv[i] = va_arg (args, 常量 字符 *);
  当 (argv[i++] != NULL);

  va_end (args);

  返回 spawnve (mode, path, (字符 * 常量  *) argv, environ);
}

外部 "C" 整数
spawnle (整数 mode, 常量 字符 *path, 常量 字符 *arg0, ...)
{
  整数 i;
  va_list args;
  常量 字符 * 常量 *envp;
  常量 字符 *argv[256];

  va_start (args, arg0);
  argv[0] = arg0;
  i = 1;

  做
    argv[i] = va_arg (args, 常量 字符 *);
  当 (argv[i++] != NULL);

  envp = va_arg (args, 常量 字符 * 常量 *);
  va_end (args);

  返回 spawnve (mode, path, (字符 * 常量 *) argv, (字符 * 常量 *) envp);
}

外部 "C" 整数
spawnlp (整数 mode, 常量 字符 *file, 常量 字符 *arg0, ...)
{
  整数 i;
  va_list args;
  常量 字符 *argv[256];
  path_conv buf;

  va_start (args, arg0);
  argv[0] = arg0;
  i = 1;

  做
      argv[i] = va_arg (args, 常量 字符 *);
  当 (argv[i++] != NULL);

  va_end (args);

  返回 spawnve (mode | _P_PATH_TYPE_EXEC, find_exec (file, buf),
		  (字符 * 常量 *) argv, environ);
}

外部 "C" 整数
spawnlpe (整数 mode, 常量 字符 *file, 常量 字符 *arg0, ...)
{
  整数 i;
  va_list args;
  常量 字符 * 常量 *envp;
  常量 字符 *argv[256];
  path_conv buf;

  va_start (args, arg0);
  argv[0] = arg0;
  i = 1;

  做
    argv[i] = va_arg (args, 常量 字符 *);
  当 (argv[i++] != NULL);

  envp = va_arg (args, 常量 字符 * 常量 *);
  va_end (args);

  返回 spawnve (mode | _P_PATH_TYPE_EXEC, find_exec (file, buf),
		  (字符 * 常量 *) argv, envp);
}

外部 "C" 整数
spawnv (整数 mode, 常量 字符 *path, 常量 字符 * 常量 *argv)
{
  返回 spawnve (mode, path, argv, environ);
}

外部 "C" 整数
spawnvp (整数 mode, 常量 字符 *file, 常量 字符 * 常量 *argv)
{
  path_conv buf;
  返回 spawnve (mode | _P_PATH_TYPE_EXEC,
		  find_exec (file, buf, "PATH", FE_NNF) ?: "",
		  argv, environ);
}

外部 "C" 整数
spawnvpe (整数 mode, 常量 字符 *file, 常量 字符 * 常量 *argv,
	  常量 字符 * 常量 *envp)
{
  path_conv buf;
  返回 spawnve (mode | _P_PATH_TYPE_EXEC,
		  find_exec (file, buf, "PATH", FE_NNF) ?: "",
		  argv, envp);
}

整数
av::setup (常量 字符 *prog_arg, path_conv& real_path, 常量 字符 *ext,
	   整数 ac_in, 常量 字符 *常量 *av_in, 布尔类型 p_type_exec)
{
  常量 字符 *p;
  布尔类型 exeext = ascii_strcasematch (ext, ".exe");
  新建 (这个) av (ac_in, av_in);
  如果 (!argc)
    {
      set_errno (E2BIG);
      返回 -1;
    }
  如果 ((exeext && real_path.iscygexec ()) || ascii_strcasematch (ext, ".bat")
      || (!*ext && ((p = ext - 4) > real_path.get_win32 ())
	  && (ascii_strcasematch (p, ".bat") || ascii_strcasematch (p, ".cmd")
	      || ascii_strcasematch (p, ".btm"))))
    /* no extra checks needed */;
  否则
    当 (1)
      {
	字符 *pgm = NULL;
	字符 *arg1 = NULL;
	字符 *ptr, *buf;
	OBJECT_ATTRIBUTES attr;
	IO_STATUS_BLOCK io;
	HANDLE h;
	NTSTATUS status;
	LARGE_INTEGER size;

	status = NtOpenFile (&h, SYNCHRONIZE | GENERIC_READ,
			     real_path.get_object_attr (attr, sec_none_nih),
			     &io, FILE_SHARE_VALID_FLAGS,
			     FILE_SYNCHRONOUS_IO_NONALERT
			     | FILE_OPEN_FOR_BACKUP_INTENT
			     | FILE_NON_DIRECTORY_FILE);
	如果 (status == STATUS_IO_REPARSE_TAG_NOT_HANDLED)
	  {
	    /* This is most likely an app execution alias (such as the
	       Windows Store version of Python, i.e. not a Cygwin program */
	    real_path.set_cygexec (假);
	    中断;
	  }
	如果 (!NT_SUCCESS (status))
	  {
	    /* File is not readable?  Doesn't mean it's not executable.
	       Test for executability and if so, just assume the file is
	       a cygwin executable and go ahead. */
	    如果 (status == STATUS_ACCESS_DENIED && real_path.has_acls ()
		&& check_file_access (real_path, X_OK, 真) == 0)
	      {
		real_path.set_cygexec (真);
		中断;
	      }
	    SetLastError (RtlNtStatusToDosError (status));
	    跳转 err;
	  }
	如果 (!GetFileSizeEx (h, &size))
	  {
	    NtClose (h);
	    跳转 err;
	  }
	如果 (size.QuadPart > (LONGLONG) wincap.allocation_granularity ())
	  size.LowPart = wincap.allocation_granularity ();

	HANDLE hm = CreateFileMapping (h, &sec_none_nih, PAGE_READONLY,
				       0, 0, NULL);
	NtClose (h);
	如果 (!hm)
	  {
	    /* ERROR_FILE_INVALID indicates very likely an empty file. */
	    如果 (GetLastError () == ERROR_FILE_INVALID)
	      {
		debug_printf ("zero length file, treat as script.");
		跳转 just_shell;
	      }
	    跳转 err;
	  }
	/* Try to map the first 64K of the image.  That's enough for the local
	   tests, and it's enough for hook_or_detect_cygwin to compute the IAT
	   address. */
	buf = (字符 *) MapViewOfFile (hm, FILE_MAP_READ, 0, 0, size.LowPart);
	如果 (!buf)
	  {
	    CloseHandle (hm);
	    跳转 err;
	  }

	{
	  __try
	    {
	      如果 (buf[0] == 'M' && buf[1] == 'Z')
		{
		  WORD subsys;
		  无符号 off = (无符号 字符) buf[0x18] | (((无符号 字符) buf[0x19]) << 8);
		  win16_exe = off < 大小 (IMAGE_DOS_HEADER);
		  如果 (!win16_exe)
		    real_path.set_cygexec (hook_or_detect_cygwin (buf, NULL,
								  subsys, hm));
		  否则
		    real_path.set_cygexec (假);
		  UnmapViewOfFile (buf);
		  CloseHandle (hm);
		  中断;
		}
	    }
	  __except (NO_ERROR)
	    {
	      UnmapViewOfFile (buf);
	      CloseHandle (hm);
	      real_path.set_cygexec (假);
	      中断;
	    }
	  __endtry
	}
	CloseHandle (hm);

	debug_printf ("%s is possibly a script", real_path.get_win32 ());

	ptr = buf;
	如果 (*ptr++ == '#' && *ptr++ == '!')
	  {
	    ptr += strspn (ptr, " \t");
	    size_t len = strcspn (ptr, "\r\n");
	    当 (ptr[len - 1] == ' ' || ptr[len - 1] == '\t')
	      len--;
	    如果 (len)
	      {
		字符 *namebuf = (字符 *) alloca (len + 1);
		memcpy (namebuf, ptr, len);
		namebuf[len] = '\0';
		循环 (ptr = pgm = namebuf; *ptr; ptr++)
		  如果 (!arg1 && (*ptr == ' ' || *ptr == '\t'))
		    {
		      /* Null terminate the initial command and step over any
			 additional white space.  If we've hit the end of the
			 line, exit the loop.  Otherwise, we've found the first
			 argument. Position the current pointer on the last known
			 white space. */
		      *ptr = '\0';
		      字符 *newptr = ptr + 1;
		      newptr += strspn (newptr, " \t");
		      如果 (!*newptr)
			中断;
		      arg1 = newptr;
		      ptr = newptr - 1;
		    }
	      }
	  }
	UnmapViewOfFile (buf);
  just_shell:
	/* Check if script is executable.  Otherwise we start non-executable
	   scripts successfully, which is incorrect behaviour. */
	如果 (real_path.has_acls ()
	    && check_file_access (real_path, X_OK, 真) < 0)
	  返回 -1;	/* errno is already set. */

	如果 (!pgm)
	  {
	    如果 (!p_type_exec)
	      {
		/* Not called from exec[lv]p.  Don't try to treat as script. */
		debug_printf ("%s is not a valid executable",
			      real_path.get_win32 ());
		set_errno (ENOEXEC);
		返回 -1;
	      }
	    pgm = (字符 *) "/bin/sh";
	    arg1 = NULL;
	  }

	/* Replace argv[0] with the full path to the script if this is the
	   first time through the loop. */
	replace0_maybe (prog_arg);

	/* pointers:
	 * pgm	interpreter name
	 * arg1	optional string
	 */
	如果 (arg1)
	  unshift (arg1);

	find_exec (pgm, real_path, "PATH", FE_NADA, &ext);
	unshift (real_path.get_posix ());
      }
  如果 (real_path.iscygexec ())
    dup_all ();
  返回 0;

err:
  __seterrno ();
  返回 -1;
}

/* The following __posix_spawn_* functions are called from newlib's posix_spawn
   implementation.  The original code in newlib has been taken from FreeBSD,
   and the core code relies on specific, non-portable behaviour of vfork(2).
   Our replacement implementation uses a semaphore to synchronize parent and
   child process.  Note: __posix_spawn_fork in fork.cc is part of the set. */

/* Create an inheritable semaphore.  Set it to 0 (== non-signalled), so the
   parent can wait on the semaphore immediately. */
外部 "C" 整数
__posix_spawn_sem_create (空 **semp)
{
  HANDLE sem;
  OBJECT_ATTRIBUTES attr;
  NTSTATUS status;

  如果 (!semp)
    返回 EINVAL;
  InitializeObjectAttributes (&attr, NULL, OBJ_INHERIT, NULL, NULL);
  status = NtCreateSemaphore (&sem, SEMAPHORE_ALL_ACCESS, &attr, 0, INT_MAX);
  如果 (!NT_SUCCESS (status))
    返回 geterrno_from_nt_status (status);
  *semp = sem;
  返回 0;
}

/* Signal the semaphore.  "error" should be 0 if all went fine and the
   exec'd child process is up and running, a useful POSIX error code otherwise.
   After releasing the semaphore, the value of the semaphore reflects
   the error code + 1.  Thus, after WFMO in__posix_spawn_sem_wait_and_close,
   querying the value of the semaphore returns either 0 if all went well,
   or a value > 0 equivalent to the POSIX error code. */
外部 "C" 空
__posix_spawn_sem_release (空 *sem, 整数 error)
{
  ReleaseSemaphore (sem, error + 1, NULL);
}

/* Helper to check the semaphore value. */
静态 内联 整数
POSIX派生信号量查询 (空 *sem)
{
  SEMAPHORE_BASIC_INFORMATION sbi;

  NtQuerySemaphore (sem, SemaphoreBasicInformation, &sbi, 大小 sbi, NULL);
  返回 sbi.CurrentCount;
}

/* Called from parent to wait for fork/exec completion.  We're waiting for
   the semaphore as well as the child's process handle, so even if the
   child crashes without signalling the semaphore, we won't wait infinitely. */
外部 "C" 整数
__posix_spawn_sem_wait_and_close (空 *sem, 空 *proc)
{
  整数 ret = 0;
  HANDLE w4[2] = { sem, proc };

  开关 (WaitForMultipleObjects (2, w4, FALSE, INFINITE))
    {
    情况 WAIT_OBJECT_0:
      ret = POSIX派生信号量查询 (sem);
      中断;
    情况 WAIT_OBJECT_0 + 1:
      /* If we return here due to the child process dying, the semaphore is
	 very likely not signalled.  Check this here and return a valid error
	 code. */
      ret = POSIX派生信号量查询 (sem);
      如果 (ret == 0)
	ret = ECHILD;
      中断;
    默认:
      ret = geterrno_from_win_error ();
      中断;
    }

  CloseHandle (sem);
  返回 ret;
}

/* Replacement for execve/execvpe, called from forked child in newlib's
   posix_spawn.  The relevant difference is the additional semaphore
   so the worker method (which is not supposed to return on success)
   can signal the semaphore after sync'ing with the exec'd child. */
外部 "C" 整数
__posix_spawn_execvpe (常量 字符 *path, 字符 * 常量 *argv, 字符 *常量 *envp,
		       HANDLE sem, 整数 use_env_path)
{
  path_conv buf;

  静态 字符 *常量 empty_env[] = { NULL };
  如果 (!envp)
    envp = empty_env;
  ch_spawn.set_sem (sem);
  ch_spawn.worker (use_env_path ? (find_exec (path, buf, "PATH", FE_NNF) ?: "")
				: path,
		   argv, envp, _P_OVERLAY);
  __posix_spawn_sem_release (sem, errno);
  返回 -1;
}
