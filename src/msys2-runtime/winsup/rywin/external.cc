/* external.cc: Interface to Cygwin internals from external programs.

   Written by Christopher Faylor <cgf@cygnus.com>

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include "sigproc.h"
#include "pinfo.h"
#include "shared_info.h"
#include "rywin_version.h"
#include "cygerrno.h"
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#include "heap.h"
#include "cygtls.h"
#include "child_info.h"
#include "environ.h"
#include "cygserver_setpwd.h"
#include "pwdgrp.h"
#include "exception.h"
#include <unistd.h>
#include <stdlib.h>
#include <wchar.h>
#include <iptypes.h>

child_info *get_cygwin_startup_info ();
静态 空 exit_process (UINT, 布尔类型) 属性((noreturn));

静态 winpids pids;

静态 external_pinfo *
fillout_pinfo (pid_t pid, 整数 winpid)
{
  BOOL nextpid;
  静态 external_pinfo ep;
  静态 字符 ep_progname_long_buf[NT_MAX_PATH];

  如果 ((nextpid = !!(pid & CW_NEXTPID)))
    pid ^= CW_NEXTPID;


  静态 无符号 整数 i;
  如果 (!pids.npids || !nextpid)
    {
      pids.set (winpid);
      i = 0;
    }

  如果 (!pid)
    i = 0;

  memset (&ep, 0, 大小 ep);
  当 (i < pids.npids)
    {
      DWORD thispid = pids.winpid (i);
      _pinfo *p = pids[i];
      i++;

      /* Native Windows process not started from Cygwin have no procinfo
	 attached.  They don't have a real Cygwin PID either.  We fake a
	 Cygwin PID beyond MAX_PID. */
      如果 (!p)
	{
	  如果 (!nextpid && thispid + MAX_PID != (DWORD) pid)
	    继续;
	  ep.pid = thispid + MAX_PID;
	  ep.dwProcessId = thispid;
	  ep.process_state = PID_IN_USE;
	  ep.ctty = CTTY_UNINITIALIZED;
	  中断;
	}
      否则 如果 (nextpid || p->pid == pid)
	{
	  ep.ctty = (!CTTY_IS_VALID (p->ctty) || iscons_dev (p->ctty))
		    ? p->ctty : device::minor (p->ctty);
	  ep.pid = p->pid;
	  ep.ppid = p->ppid;
	  ep.dwProcessId = p->dwProcessId;
	  ep.uid = p->uid;
	  ep.gid = p->gid;
	  ep.pgid = p->pgid;
	  ep.sid = p->sid;
	  ep.umask = 0;
	  ep.start_time = p->start_time;
	  ep.rusage_self = p->rusage_self;
	  ep.rusage_children = p->rusage_children;
	  ep.progname[0] = '\0';
	  sys_wcstombs(ep.progname, MAX_PATH, p->progname);
	  ep.strace_mask = 0;
	  ep.version = EXTERNAL_PINFO_VERSION;

	  ep.process_state = p->process_state;

	  ep.uid32 = p->uid;
	  ep.gid32 = p->gid;

	  ep.progname_long = ep_progname_long_buf;
	  mount_table->conv_to_posix_path (p->progname, ep.progname_long, 0);
	  中断;
	}
    }

  如果 (!ep.pid)
    {
      i = 0;
      pids.reset ();
      返回 NULL;
    }
  返回 &ep;
}

静态 内联 uintptr_t
get_cygdrive_info (字符 *user, 字符 *system, 字符 *user_flags,
		   字符 *system_flags)
{
  整数 res = mount_table->get_cygdrive_info (user, system, user_flags,
					    system_flags);
  返回 (res == ERROR_SUCCESS) ? 1 : 0;
}

静态 布尔类型
check_ntsec (常量 字符 *filename)
{
  如果 (!filename)
    返回 真;
  path_conv pc (filename);
  返回 pc.has_acls ();
}

/* Copy cygwin environment variables to the Windows environment. */
静态 PWCHAR
create_winenv (常量 字符 * 常量 *env)
{
  整数 unused_envc;
  PWCHAR envblock = NULL;
  字符 **envp = build_env (env ?: environ, envblock, unused_envc, 假,
			   NULL, 真);
  PWCHAR p = envblock;

  如果 (envp)
    {
      循环 (字符 **e = envp; *e; e++)
	cfree (*e);
      cfree (envp);
    }
  /* If we got an env block, just return pointer to win env. */
  如果 (env)
    返回 envblock;
  /* Otherwise sync win env of current process with its posix env. */
  如果 (!p)
    返回 NULL;
  当 (*p)
    {
      PWCHAR eq = wcschr (p, L'=');
      如果 (eq)
	{
	  *eq = L'\0';
	  SetEnvironmentVariableW (p, ++eq);
	  p = eq;
	}
      p = wcschr (p, L'\0') + 1;
    }
  free (envblock);
  返回 NULL;
}

/*
 * Cygwin-specific wrapper for win32 ExitProcess and TerminateProcess.
 * It ensures that the correct exit code, derived from the specified
 * status value, will be made available to this process's parent (if
 * that parent is also a cygwin process). If useTerminateProcess is
 * true, then TerminateProcess(GetCurrentProcess(),...) will be used;
 * otherwise, ExitProcess(...) is called.
 *
 * Used by startup code for cygwin processes which is linked statically
 * into applications, and is not part of the cygwin DLL -- which is why
 * this interface is exposed. "Normal" programs should use ANSI exit(),
 * ANSI abort(), or POSIX _exit(), rather than this function -- because
 * calling ExitProcess or TerminateProcess, even through this wrapper,
 * skips much of the cygwin process cleanup code.
 */
静态 空
exit_process (UINT status, 布尔类型 useTerminateProcess)
{
  pid_t pid = getpid ();
  external_pinfo *ep = fillout_pinfo (pid, 1);
  DWORD dwpid = ep ? ep->dwProcessId : pid;
  pinfo p (pid, PID_MAP_RW);
  如果 (ep)
    pid = ep->pid;
  如果 ((dwpid == GetCurrentProcessId()) && (p->pid == pid))
    p.set_exit_code ((DWORD)status);
  如果 (useTerminateProcess)
    TerminateProcess (GetCurrentProcess(), status);
  /* avoid 'else' clause to silence warning */
  ExitProcess (status);
}


外部 "C" uintptr_t
rywin_internal (cygwin_getinfo_types t, ...)
{
  va_list arg;
  uintptr_t res = (uintptr_t) -1;
  va_start (arg, t);

  开关 (t)
    {
      情况 CW_LOCK_PINFO:
	res = 1;
	中断;

      情况 CW_UNLOCK_PINFO:
	res = 1;
	中断;

      情况 CW_GETTHREADNAME:
	res = (uintptr_t) cygthread::name (va_arg (arg, DWORD));
	中断;

      情况 CW_SETTHREADNAME:
	{
	  set_errno (ENOSYS);
	  res = 0;
	}
	中断;

      情况 CW_GETPINFO:
	res = (uintptr_t) fillout_pinfo (va_arg (arg, DWORD), 0);
	中断;

      情况 CW_GETVERSIONINFO:
	res = (uintptr_t) cygwin_version_strings;
	中断;

      情况 CW_READ_V1_MOUNT_TABLES:
	set_errno (ENOSYS);
	res = 1;
	中断;

      情况 CW_USER_DATA:
	res = (uintptr_t) &__cygwin_user_data;
	中断;

      情况 CW_PERFILE:
	perfile_table = va_arg (arg, 结构体 __cygwin_perfile *);
	res = 0;
	中断;

      情况 CW_GET_CYGDRIVE_PREFIXES:
	{
	  字符 *user = va_arg (arg, 字符 *);
	  字符 *system = va_arg (arg, 字符 *);
	  res = get_cygdrive_info (user, system, NULL, NULL);
	}
	中断;

      情况 CW_GETPINFO_FULL:
	res = (uintptr_t) fillout_pinfo (va_arg (arg, pid_t), 1);
	中断;

      情况 CW_INIT_EXCEPTIONS:
	/* noop */ /* init_exceptions (va_arg (arg, exception_list *)); */
	res = 0;
	中断;

      情况 CW_GET_CYGDRIVE_INFO:
	{
	  字符 *user = va_arg (arg, 字符 *);
	  字符 *system = va_arg (arg, 字符 *);
	  字符 *user_flags = va_arg (arg, 字符 *);
	  字符 *system_flags = va_arg (arg, 字符 *);
	  res = get_cygdrive_info (user, system, user_flags, system_flags);
	}
	中断;

      情况 CW_SET_CYGWIN_REGISTRY_NAME:
      情况 CW_GET_CYGWIN_REGISTRY_NAME:
	res = 0;
	中断;

      情况 CW_STRACE_TOGGLE:
	{
	  pid_t pid = va_arg (arg, pid_t);
	  pinfo p (pid);
	  如果 (p)
	    {
	      sig_send (p, __SIGSTRACE);
	      res = 0;
	    }
	  否则
	    {
	      set_errno (ESRCH);
	      res = (uintptr_t) -1;
	    }
	}
	中断;

      情况 CW_STRACE_ACTIVE:
	{
	  res = strace.active ();
	}
	中断;

      情况 CW_CYGWIN_PID_TO_WINPID:
	{
	  pinfo p (va_arg (arg, pid_t));
	  res = p ? p->dwProcessId : 0;
	}
	中断;

      情况 CW_WINPID_TO_CYGWIN_PID:
	{
	  DWORD winpid = va_arg (arg, DWORD);
	  pid_t pid = cygwin_pid (winpid);
	  res = pid ?: winpid + MAX_PID;
	}
	中断;

      情况 CW_MAX_CYGWIN_PID:
	res = MAX_PID;
	中断;

      情况 CW_EXTRACT_DOMAIN_AND_USER:
	{
	  WCHAR nt_domain[MAX_DOMAIN_NAME_LEN + 1];
	  WCHAR nt_user[UNLEN + 1];

	  结构体 passwd *pw = va_arg (arg, 结构体 passwd *);
	  字符 *domain = va_arg (arg, 字符 *);
	  字符 *user = va_arg (arg, 字符 *);
	  extract_nt_dom_user (pw, nt_domain, nt_user);
	  如果 (domain)
	    sys_wcstombs (domain, MAX_DOMAIN_NAME_LEN + 1, nt_domain);
	  如果 (user)
	    sys_wcstombs (user, UNLEN + 1, nt_user);
	  res = 0;
	}
	中断;

      情况 CW_CMDLINE_ALLOC:
	{
	  size_t n;
	  字符 *cmdline_cheap;
	  字符 *cmdline = NULL;

	  pid_t pid = va_arg (arg, pid_t);
	  pinfo p (pid);
	  cmdline_cheap = (p ? p->cmdline (n) : NULL);
	  如果 (cmdline_cheap)
	    {
	      cmdline = (字符 *) malloc (n + 1);
	      如果 (cmdline)
		{
		  memcpy (cmdline, cmdline_cheap, n);
		  cmdline[n] = '\0';
		}
	      cfree (cmdline_cheap);
	    }
	  res = (uintptr_t) cmdline;
	}
	中断;

      情况 CW_CHECK_NTSEC:
	{
	  字符 *filename = va_arg (arg, 字符 *);
	  res = check_ntsec (filename);
	}
	中断;

      情况 CW_GET_ERRNO_FROM_WINERROR:
	{
	  整数 error = va_arg (arg, 整数);
	  整数 deferrno = va_arg (arg, 整数);
	  res = geterrno_from_win_error (error, deferrno);
	}
	中断;

      情况 CW_GET_POSIX_SECURITY_ATTRIBUTE:
	{
	  path_conv dummy;
	  security_descriptor sd;
	  整数 attribute = va_arg (arg, 整数);
	  PSECURITY_ATTRIBUTES psa = va_arg (arg, PSECURITY_ATTRIBUTES);
	  空 *sd_buf = va_arg (arg, 空 *);
	  DWORD sd_buf_size = va_arg (arg, DWORD);
	  set_security_attribute (dummy, attribute, psa, sd);
	  如果 (!psa->lpSecurityDescriptor)
	    res = sd.size ();
	  否则
	    {
	      psa->lpSecurityDescriptor = sd_buf;
	      res = sd.copy (sd_buf, sd_buf_size);
	    }
	}
	中断;

      情况 CW_GET_SHMLBA:
	{
	  res = wincap.allocation_granularity ();
	}
	中断;

      情况 CW_GET_UID_FROM_SID:
	{
	  cygpsid psid = va_arg (arg, PSID);
	  res = psid.get_uid (NULL);
	}
	中断;

      情况 CW_GET_GID_FROM_SID:
	{
	  cygpsid psid = va_arg (arg, PSID);
	  res = psid.get_gid (NULL);
	}
	中断;

      情况 CW_GET_BINMODE:
	{
	  常量 字符 *path = va_arg (arg, 常量 字符 *);
	  path_conv p (path, PC_SYM_FOLLOW | PC_NULLEMPTY);
	  如果 (p.error)
	    {
	      set_errno (p.error);
	      res = (无符号 长整型) -1;
	    }
	  否则
	    res = p.binmode ();
	}
	中断;

      情况 CW_HOOK:
	{
	  常量 字符 *name = va_arg (arg, 常量 字符 *);
	  常量 空 *hookfn = va_arg (arg, 常量 空 *);
	  WORD subsys;
	  res = (uintptr_t) hook_or_detect_cygwin (name, hookfn, subsys);
	}
	中断;

      情况 CW_ARGV:
	{
	  child_info_spawn *ci = (child_info_spawn *) get_cygwin_startup_info ();
	  res = (uintptr_t) (ci ? ci->moreinfo->argv : NULL);
	}
	中断;

      情况 CW_ENVP:
	{
	  child_info_spawn *ci = (child_info_spawn *) get_cygwin_startup_info ();
	  res = (uintptr_t) (ci ? ci->moreinfo->envp : NULL);
	}
	中断;

      情况 CW_DEBUG_SELF:
	error_start_init (va_arg (arg, 常量 字符 *));
	res = try_to_debug ();
	中断;

      情况 CW_SYNC_WINENV:
	create_winenv (NULL);
	res = 0;
	中断;

      情况 CW_CYGTLS_PADSIZE:
	res = __CYGTLS_PADSIZE__;
	中断;

      情况 CW_SET_DOS_FILE_WARNING:
	res = 0;
	中断;

      情况 CW_SET_PRIV_KEY:
	{
	  常量 字符 *passwd = va_arg (arg, 常量 字符 *);
	  常量 字符 *username = va_arg (arg, 常量 字符 *);
	  res = setlsapwd (passwd, username);
	}
	中断;

      情况 CW_SETERRNO:
	{
	  常量 字符 *file = va_arg (arg, 常量 字符 *);
	  整数 line = va_arg (arg, 整数);
	  seterrno(file, line);
	  res = 0;
	}
	中断;

      情况 CW_EXIT_PROCESS:
	{
	  UINT status = va_arg (arg, UINT);
	  整数 useTerminateProcess = va_arg (arg, 整数);
	  exit_process (status, !!useTerminateProcess); /* no return */
	}
      情况 CW_SET_EXTERNAL_TOKEN:
	{
	  HANDLE token = va_arg (arg, HANDLE);
	  整数 type = va_arg (arg, 整数);
	  set_imp_token (token, type);
	  res = 0;
	}
	中断;

      情况 CW_GET_INSTKEY:
	{
	  PWCHAR dest = va_arg (arg, PWCHAR);
	  wcscpy (dest, cygheap->installation_key_buf);
	  res = 0;
	}
	中断;

      情况 CW_INT_SETLOCALE:
	{
	  外部 空 internal_setlocale ();
	  internal_setlocale ();
	  res = 0;
	}
	中断;

      情况 CW_CVT_MNT_OPTS:
	{
	  外部 布尔类型 fstab_read_flags (字符 **, 无符号 &, 布尔类型);
	  字符 **option_string = va_arg (arg, 字符 **);
	  如果 (!option_string || !*option_string)
	    set_errno (EINVAL);
	  否则
	    {
	      无符号 *pflags = va_arg (arg, 无符号 *);
	      无符号 flags = pflags ? *pflags : 0;
	      如果 (fstab_read_flags (option_string, flags, 真))
		{
		  如果 (pflags)
		    *pflags = flags;
		  res = 0;
		}
	    }
	}
	中断;

      情况 CW_LST_MNT_OPTS:
	{
	  外部 字符 *fstab_list_flags ();
	  字符 **option_string = va_arg (arg, 字符 **);
	  如果 (!option_string)
	    set_errno (EINVAL);
	  否则
	    {
	      *option_string = fstab_list_flags ();
	      如果 (*option_string)
		res = 0;
	    }
	}
	中断;

      情况 CW_STRERROR:
	{
	  整数 err = va_arg (arg, 整数);
	  res = (uintptr_t) strerror (err);
	}
	中断;

      情况 CW_CVT_ENV_TO_WINENV:
	{
	  字符 **posix_env = va_arg (arg, 字符 **);
	  res = (uintptr_t) create_winenv (posix_env);
	}
	中断;

      情况 CW_ALLOC_DRIVE_MAP:
	{
	  dos_drive_mappings *ddm = 新建 dos_drive_mappings (WITH_FLOPPIES);
	  res = (uintptr_t) ddm;
	}
	中断;

      情况 CW_MAP_DRIVE_MAP:
	{
	  dos_drive_mappings *ddm = va_arg (arg, dos_drive_mappings *);
	  宽字符 *pathbuf = va_arg (arg, 宽字符 *);
	  如果 (ddm && pathbuf)
	    res = (uintptr_t) ddm->fixup_if_match (pathbuf);
	}
	中断;

      情况 CW_FREE_DRIVE_MAP:
	{
	  dos_drive_mappings *ddm = va_arg (arg, dos_drive_mappings *);
	  如果 (ddm)
	    删除 ddm;
	  res = 0;
	}
	中断;

      情况 CW_SETENT:
	{
	  整数 group = va_arg (arg, 整数);
	  整数 enums = va_arg (arg, 整数);
	  PCWSTR enum_tdoms = va_arg (arg, PCWSTR);
	  如果 (group)
	    res = (uintptr_t) setgrent_filtered (enums, enum_tdoms);
	  否则
	    res = (uintptr_t) setpwent_filtered (enums, enum_tdoms);
	}
	中断;

      情况 CW_GETENT:
	{
	  整数 group = va_arg (arg, 整数);
	  空 *obj = va_arg (arg, 空 *);
	  如果 (obj)
	    {
	      如果 (group)
		res = (uintptr_t) getgrent_filtered (obj);
	      否则
		res = (uintptr_t) getpwent_filtered (obj);
	    }
	}
	中断;

      情况 CW_ENDENT:
	{
	  整数 group = va_arg (arg, 整数);
	  空 *obj = va_arg (arg, 空 *);
	  如果 (obj)
	    {
	      如果 (group)
		endgrent_filtered (obj);
	      否则
		endpwent_filtered (obj);
	      res = 0;
	    }
	}
	中断;

      情况 CW_GETNSSSEP:
	res = (uintptr_t) NSS_SEPARATOR_STRING;
	中断;

      情况 CW_GETNSS_PWD_SRC:
	res = (uintptr_t) cygheap->pg.nss_pwd_src ();
	中断;

      情况 CW_GETNSS_GRP_SRC:
	res = (uintptr_t) cygheap->pg.nss_grp_src ();
	中断;

      情况 CW_GETPWSID:
	{
	  整数 db_only = va_arg (arg, 整数);
	  PSID psid = va_arg (arg, PSID);
	  cygpsid sid (psid);
	  res = (uintptr_t) (db_only ? internal_getpwsid_from_db (sid)
				     : internal_getpwsid (sid));
	}
	中断;

      情况 CW_GETGRSID:
	{
	  整数 db_only = va_arg (arg, 整数);
	  PSID psid = va_arg (arg, PSID);
	  cygpsid sid (psid);
	  res = (uintptr_t) (db_only ? internal_getgrsid_from_db (sid)
				     : internal_getgrsid (sid));
	}
	中断;

      情况 CW_CYGNAME_FROM_WINNAME:
	{
	  /* This functionality has been added mainly for sshd.  Sshd
	     calls getpwnam() with the username of the non-privileged
	     user used for privilege separation.  This is usually a
	     fixed string "sshd".  However, when using usernames from
	     the Windows DBs, it's no safe bet anymore if the username
	     is "sshd", it could also be "DOMAIN+sshd".  So what we do
	     here is this:

	     Sshd calls rywin_internal (CW_CYGNAME_FROM_WINNAME,
					 "sshd",
					 username_buffer,
					 sizeof username_buffer);

	     If this call succeeds, sshd expects the correct Cygwin
	     username of the unprivileged sshd account in username_buffer.

	     The below code checks for a Windows username matching the
	     incoming username, and then fetches the Cygwin username with
	     the matching SID.  This is our username used for privsep then.

	     Of course, other applications with similar needs can use the
	     same method. */
	  常量 字符 *winname = va_arg (arg, 常量 字符 *);
	  字符 *buffer = va_arg (arg, 字符 *);
	  size_t buflen = va_arg (arg, size_t);

	  如果 (!winname || !buffer || !buflen)
	    中断;

	  WCHAR name[UNLEN + 1];
	  sys_mbstowcs (name, 大小 name, winname);

	  cygsid sid;
	  DWORD slen = SECURITY_MAX_SID_SIZE;
	  WCHAR dom[DNLEN + 1];
	  DWORD dlen = DNLEN + 1;
	  SID_NAME_USE acc_type;

	  如果 (!LookupAccountNameW (NULL, name, sid, &slen, dom, &dlen,
				   &acc_type))
	    中断;

	  结构体 passwd *pw = internal_getpwsid (sid);
	  如果 (!pw)
	    中断;

	  buffer[0] = '\0';
	  strncat (buffer, pw->pw_name, buflen - 1);
	  res = 0;
	}
	中断;

      情况 CW_FIXED_ATEXIT:
	res = 0;
	中断;

      情况 CW_EXCEPTION_RECORD_FROM_SIGINFO_T:
	{
	  siginfo_t *si = va_arg(arg, siginfo_t *);
	  EXCEPTION_RECORD *er = va_arg(arg, EXCEPTION_RECORD *);
	  如果 (si && si->si_cyg && er)
	    {
	      memcpy(er, ((cygwin_exception *)si->si_cyg)->exception_record(),
		     大小(EXCEPTION_RECORD));
	      res = 0;
	    }
	}
	中断;

      情况 CW_CYGHEAP_PROFTHR_ALL:
	{
	  类型定义 空 (*func_t) (HANDLE);
	  外部 空 cygheap_profthr_all (func_t);

	  func_t profthr_byhandle = va_arg(arg, func_t);
	  cygheap_profthr_all (profthr_byhandle);
	  res = 0;
	}
	中断;

      默认:
	set_errno (ENOSYS);
    }
  va_end (arg);
  返回 res;
}
