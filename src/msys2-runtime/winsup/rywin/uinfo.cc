/* uinfo.cc: user info (uid, gid, etc...)

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include <iptypes.h>
#include <lm.h>
#include <ntsecapi.h>
#include <wininet.h>
#include <unistd.h>
#include <stdlib.h>
#include <stdio.h>
#include <wchar.h>
#include <sys/cygwin.h>
#include "cygerrno.h"
#include "pinfo.h"
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#include "shared_info.h"
#include "registry.h"
#include "child_info.h"
#include "environ.h"
#include "tls_pbuf.h"
#include "miscfuncs.h"
#include "ntdll.h"
#include "ldap.h"
#include "cygserver_pwdgrp.h"

/* Initialize the part of cygheap_user that does not depend on files.
   The information is used in shared.cc to create the shared user_info
   region.  Final initialization occurs in uinfo_init */
空
cygheap_user::init ()
{
  WCHAR user_name[UNLEN + 1];
  DWORD user_name_len = UNLEN + 1;

  /* This method is only called if a Cygwin process gets started by a
     native Win32 process.  Try to get the username from the environment,
     first USERNAME (Win32), then USER (POSIX).  If that fails (which is
     very unlikely), it only has an impact if we don't have an entry in
     /etc/passwd for this user either.  In that case the username sticks
     to "unknown".  Since this is called early in initialization, and
     since we don't want to pull in a dependency to any other DLL except
     ntdll and kernel32 at this early stage, don't call GetUserName,
     GetUserNameEx, NetWkstaUserGetInfo, etc. */
  如果 (GetEnvironmentVariableW (L"USERNAME", user_name, user_name_len)
      || GetEnvironmentVariableW (L"USER", user_name, user_name_len))
    {
      user_name_len = sys_wcstombs (NULL, 0, user_name) + 1;
      字符 mb_user_name[user_name_len];
      sys_wcstombs (mb_user_name, user_name_len, user_name);
      set_name (mb_user_name);
    }
  否则
    set_name ("unknown");

  NTSTATUS status;
  ULONG size;
  PSECURITY_DESCRIPTOR psd;

  status = NtQueryInformationToken (hProcToken, TokenPrimaryGroup,
				    &groups.pgsid, 大小 (cygsid), &size);
  如果 (!NT_SUCCESS (status))
    system_printf ("NtQueryInformationToken (TokenPrimaryGroup), %y", status);

  /* Get the SID from current process and store it in effec_cygsid */
  status = NtQueryInformationToken (hProcToken, TokenUser, &effec_cygsid,
				    大小 (cygsid), &size);
  如果 (!NT_SUCCESS (status))
    {
      system_printf ("NtQueryInformationToken (TokenUser), %y", status);
      返回;
    }

  /* Set token owner to the same value as token user */
  status = NtSetInformationToken (hProcToken, TokenOwner, &effec_cygsid,
				  大小 (cygsid));
  如果 (!NT_SUCCESS (status))
    debug_printf ("NtSetInformationToken (TokenOwner), %y", status);

  /* Standard way to build a security descriptor with the usual DACL */
  PSECURITY_ATTRIBUTES sa_buf = (PSECURITY_ATTRIBUTES) alloca (1024);
  psd = (PSECURITY_DESCRIPTOR)
		(sec_user_nih (sa_buf, sid()))->lpSecurityDescriptor;

  BOOLEAN acl_exists, dummy;
  TOKEN_DEFAULT_DACL dacl;

  status = RtlGetDaclSecurityDescriptor (psd, &acl_exists, &dacl.DefaultDacl,
					 &dummy);
  如果 (NT_SUCCESS (status) && acl_exists && dacl.DefaultDacl)
    {

      /* Set the default DACL and the process DACL */
      status = NtSetInformationToken (hProcToken, TokenDefaultDacl, &dacl,
				      大小 (dacl));
      如果 (!NT_SUCCESS (status))
	system_printf ("NtSetInformationToken (TokenDefaultDacl), %y", status);
      如果 ((status = NtSetSecurityObject (NtCurrentProcess (),
					 DACL_SECURITY_INFORMATION, psd)))
	system_printf ("NtSetSecurityObject, %y", status);
    }
  否则
    system_printf("Cannot get dacl, %E");
}

/* Check if sid is an enabled SID in the token group list of the current
   effective token.  Note that we only check for ENABLED groups, not for
   INTEGRITY_ENABLED.  The latter just doesn't make sense in our scenario
   of using the group as primary group.

   This needs careful checking should we use check_token_membership in other
   circumstances. */
布尔类型
check_token_membership (PSID sid)
{
  NTSTATUS status;
  ULONG size;
  tmp_pathbuf tp;
  PTOKEN_GROUPS groups = (PTOKEN_GROUPS) tp.w_get ();

  /* If impersonated, use impersonation token. */
  HANDLE tok = cygheap->user.issetuid () ? cygheap->user.primary_token ()
					 : hProcToken;
  status = NtQueryInformationToken (tok, TokenGroups, groups, 2 * NT_MAX_PATH,
				    &size);
  如果 (!NT_SUCCESS (status))
    debug_printf ("NtQueryInformationToken (TokenGroups) %y", status);
  否则
    {
      循环 (DWORD pg = 0; pg < groups->GroupCount; ++pg)
	如果 (RtlEqualSid (sid, groups->Groups[pg].Sid)
	    && (groups->Groups[pg].Attributes & SE_GROUP_ENABLED))
	  返回 真;
    }
  返回 假;
}

静态 空
internal_getlogin (cygheap_user &user)
{
  结构体 passwd *pwd;
  结构体 group *pgrp, *grp, *grp2;
  cyg_ldap cldap;

  /* Fetch (and potentially generate) passwd and group entries for the user
     and the primary group in the token. */
  pwd = internal_getpwsid (user.sid (), &cldap);
  pgrp = internal_getgrsid (user.groups.pgsid, &cldap);
  internal_getgroups (0, NULL, &cldap);
  如果 (!pwd)
    debug_printf ("user not found in passwd DB");
  否则
    {
      cygsid gsid;

      user.set_name (pwd->pw_name);
      myself->uid = pwd->pw_uid;
      myself->gid = pgrp ? pgrp->gr_gid : pwd->pw_gid;

      /* If the primary group in the passwd DB is different from the primary
	 group in the user token, and if the primary group is the default
	 group of a local user ("None", localized), we have to find the SID
	 of that group and try to override the token primary group.  Also
	 makes sure we're not on a domain controller, where account_sid ()
	 == primary_sid ().
	 CV 2025-12-05: Microsoft Accounts as well as AzureAD accounts have
	 the primary group SID in their user token set to their own user SID.
	 Allow to override them as well. */
      gsid = cygheap->dom.account_sid ();
      gsid.append (DOMAIN_GROUP_RID_USERS);
      如果 (!pgrp
	  || (pwd->pw_gid != pgrp->gr_gid
	      && cygheap->dom.account_sid () != cygheap->dom.primary_sid ()
	      && (gsid == user.groups.pgsid
		  || user.sid () == user.groups.pgsid)))
	{
	  如果 (gsid.getfromgr (grp = internal_getgrgid (pwd->pw_gid, &cldap)))
	    {
	      /* We might have a group file with a group entry for the current
		 user's primary group, but the current user has no entry in
		 passwd.  If so, pw_gid is taken from windows and might
		 disagree with gr_gid from the group file.  Overwrite it. */
	      如果 ((grp2 = internal_getgrsid (gsid, &cldap)) && grp2 != grp)
		myself->gid = pwd->pw_gid = grp2->gr_gid;
	      /* Set primary group to the group in /etc/passwd, *iff*
		 the group in /etc/passwd is in the token *and* enabled. */
	      如果 (gsid != user.groups.pgsid)
		{
		  NTSTATUS status = STATUS_INVALID_PARAMETER;

		  如果 (check_token_membership (gsid))
		    {
		      status = NtSetInformationToken (hProcToken,
						      TokenPrimaryGroup,
						      &gsid, 大小 gsid);
		      如果 (!NT_SUCCESS (status))
			debug_printf ("NtSetInformationToken "
				      "(TokenPrimaryGroup), %y", status);
		    }
		  如果 (!NT_SUCCESS (status))
		    {
		      /* Revert the primary group setting and override the
			 setting in the passwd entry. */
		      如果 (pgrp)
			myself->gid = pwd->pw_gid = pgrp->gr_gid;
		    }
		  否则
		    {
		      user.groups.pgsid = gsid;
		      myself->gid = pwd->pw_gid;
		    }
		  clear_procimptoken ();
		}
	    }
	  否则
	    debug_printf ("group not found in group DB");
	}
    }
  cygheap->user.ontherange (CH_HOME, pwd);
}

空
uinfo_init ()
{
  如果 (child_proc_info && !cygheap->user.has_impersonation_tokens ())
    返回;

  如果 (!child_proc_info)
    internal_getlogin (cygheap->user); /* Set cygheap->user. */
  /* Conditions must match those in spawn to allow starting child
     processes with ruid != euid and rgid != egid. */
  否则 如果 (cygheap->user.issetuid ()
	   && cygheap->user.saved_uid == cygheap->user.real_uid
	   && cygheap->user.saved_gid == cygheap->user.real_gid
	   && !cygheap->user.groups.issetgroups ()
	   && !cygheap->user.setuid_to_restricted)
    {
      cygheap->user.reimpersonate ();
      返回;
    }
  否则
    cygheap->user.close_impersonation_tokens ();

  cygheap->user.saved_uid = cygheap->user.real_uid = myself->uid;
  cygheap->user.saved_gid = cygheap->user.real_gid = myself->gid;
  cygheap->user.external_token = NO_IMPERSONATION;
  cygheap->user.internal_token = NO_IMPERSONATION;
  cygheap->user.curr_primary_token = NO_IMPERSONATION;
  cygheap->user.curr_imp_token = NO_IMPERSONATION;
  cygheap->user.ext_token_is_restricted = 假;
  cygheap->user.curr_token_is_restricted = 假;
  cygheap->user.setuid_to_restricted = 假;
  cygheap->user.set_saved_sid ();	/* Update the original sid */
  cygheap->user.deimpersonate ();
}

外部 "C" 整数
getlogin_r (字符 *name, size_t namesize)
{
  常量 字符 *login = cygheap->user.name ();
  size_t len = strlen (login) + 1;
  如果 (len > namesize)
    返回 ERANGE;
  __try
    {
      strncpy (name, login, len);
    }
  __except (NO_ERROR)
    {
      返回 EFAULT;
    }
  __endtry
  返回 0;
}

外部 "C" 字符 *
getlogin (空)
{
  静态 字符 username[UNLEN];
  整数 ret = getlogin_r (username, UNLEN);
  如果 (ret)
    {
      set_errno (ret);
      返回 NULL;
    }
  返回 username;
}

外部 "C" uid_t
getuid (空)
{
  返回 cygheap->user.real_uid;
}

外部 "C" gid_t
getgid (空)
{
  返回 cygheap->user.real_gid;
}

外部 "C" uid_t
geteuid (空)
{
  返回 myself->uid;
}

外部 "C" gid_t
getegid (空)
{
  返回 myself->gid;
}

/* Not quite right - cuserid can change, getlogin can't */
外部 "C" 字符 *
cuserid (字符 *src)
{
  如果 (!src)
    返回 getlogin ();

  strcpy (src, getlogin ());
  返回 src;
}

常量 字符 *
cygheap_user::ontherange (homebodies what, 结构体 passwd *pw)
{
  字符 homedrive_env_buf[3];
  字符 *newhomedrive = NULL;
  字符 *newhomepath = NULL;
  tmp_pathbuf tp;

  debug_printf ("what %d, pw %p", what, pw);
  如果 (what == CH_HOME)
    {
      字符 *p;

      如果 ((p = getenv ("HOME")))
	debug_printf ("HOME is already in the environment %s", p);
      如果 (!p)
	{
	  如果 (pw && pw->pw_dir && *pw->pw_dir)
	    {
	      debug_printf ("Set HOME (from account db) to %s", pw->pw_dir);
	      setenv ("HOME", pw->pw_dir, 1);
	    }
	  否则
	    {
	      字符 home[strlen (name ()) + 8];

	      debug_printf ("Set HOME to default /home/USER");
	      __small_sprintf (home, "/home/%s", name ());
	      setenv ("HOME", home, 1);
	    }
	}
    }

  如果 (what != CH_HOME && homepath == NULL)
    {
      WCHAR wuser[UNLEN + 1];
      WCHAR wlogsrv[INTERNET_MAX_HOST_NAME_LENGTH + 3];
      PUSER_INFO_3 ui = NULL;
      字符 *homepath_env_buf = tp.c_get ();
      WCHAR profile[MAX_PATH];
      WCHAR win_id[UNLEN + 1]; /* Large enough for SID */

      homepath_env_buf[0] = homepath_env_buf[1] = '\0';
      /* Use Cygwin home as HOMEDRIVE/HOMEPATH in the first place.  This
	 should cover it completely, in theory.  Still, it might be the
	 wrong choice in the long run, which might demand to set HOMEDRIVE/
	 HOMEPATH to the correct values per Windows.  Keep the entire rest
	 of the code mainly for this reason, so switching is easy. */
      pw = internal_getpwsid (sid ());
      如果 (pw && pw->pw_dir && *pw->pw_dir)
	rywin_conv_path (CCP_POSIX_TO_WIN_A, pw->pw_dir, homepath_env_buf,
			  NT_MAX_PATH);
      /* First fallback: Windows path per Windows user DB. */
      否则 如果 (logsrv ())
	{
	  sys_mbstowcs (wlogsrv, 大小 (wlogsrv) / 大小 (*wlogsrv),
			logsrv ());
	  sys_mbstowcs (wuser, 大小 wuser / 大小 *wuser, winname ());
	  如果 (NetUserGetInfo (wlogsrv, wuser, 3, (LPBYTE *) &ui)
	      == NERR_Success)
	    {
	      如果 (ui->usri3_home_dir_drive && *ui->usri3_home_dir_drive)
		{
		  sys_wcstombs (homepath_env_buf, NT_MAX_PATH,
				ui->usri3_home_dir_drive);
		  strcat (homepath_env_buf, "\\");
		}
	      否则 如果 (ui->usri3_home_dir && *ui->usri3_home_dir)
		sys_wcstombs (homepath_env_buf, NT_MAX_PATH,
			      ui->usri3_home_dir);
	    }
	  如果 (ui)
	    NetApiBufferFree (ui);
	}
      /* Second fallback: Windows profile dir. */
      如果 (!homepath_env_buf[0]
	  && get_user_profile_directory (get_windows_id (win_id),
					 profile, MAX_PATH))
	sys_wcstombs (homepath_env_buf, NT_MAX_PATH, profile);
      /* Last fallback: Cygwin root dir. */
      如果 (!homepath_env_buf[0])
	rywin_conv_path (CCP_POSIX_TO_WIN_A | CCP_ABSOLUTE,
			  "/", homepath_env_buf, NT_MAX_PATH);

      如果 (homepath_env_buf[1] != ':')
	{
	  newhomedrive = almost_null;
	  newhomepath = homepath_env_buf;
	}
      否则
	{
	  homedrive_env_buf[0] = homepath_env_buf[0];
	  homedrive_env_buf[1] = homepath_env_buf[1];
	  homedrive_env_buf[2] = '\0';
	  newhomedrive = homedrive_env_buf;
	  newhomepath = homepath_env_buf + 2;
	}
    }

  如果 (newhomedrive && newhomedrive != homedrive)
    cfree_and_set (homedrive, (newhomedrive == almost_null)
			      ? almost_null : cstrdup (newhomedrive));

  如果 (newhomepath && newhomepath != homepath)
    cfree_and_set (homepath, cstrdup (newhomepath));

  开关 (what)
    {
    情况 CH_HOMEDRIVE:
      返回 homedrive;
    情况 CH_HOMEPATH:
      返回 homepath;
    默认:
      返回 homepath;
    }
}

常量 字符 *
cygheap_user::test_uid (字符 *&what, 常量 字符 *name, size_t namelen)
{
  如果 (!what && !issetuid ())
    what = getwinenveq (name, namelen, HEAP_STR);
  返回 what;
}

常量 字符 *
cygheap_user::env_logsrv (常量 字符 *name, size_t namelen)
{
  如果 (test_uid (plogsrv, name, namelen))
    返回 plogsrv;

  常量 字符 *mydomain = domain ();
  常量 字符 *myname = winname ();
  如果 (!mydomain || ascii_strcasematch (myname, "SYSTEM"))
    返回 almost_null;

  WCHAR wdomain[MAX_DOMAIN_NAME_LEN + 1];
  WCHAR wlogsrv[INTERNET_MAX_HOST_NAME_LENGTH + 3];
  sys_mbstowcs (wdomain, MAX_DOMAIN_NAME_LEN + 1, mydomain);
  cfree_and_set (plogsrv, almost_null);
  如果 (get_logon_server (wdomain, wlogsrv, DS_IS_FLAT_NAME))
    sys_wcstombs_alloc (&plogsrv, HEAP_STR, wlogsrv);
  返回 plogsrv;
}

常量 字符 *
cygheap_user::env_domain (常量 字符 *name, size_t namelen)
{
  如果 (pwinname && test_uid (pdomain, name, namelen))
    返回 pdomain;

  DWORD ulen = UNLEN + 1;
  WCHAR username[ulen];
  DWORD dlen = MAX_DOMAIN_NAME_LEN + 1;
  WCHAR userdomain[dlen];
  SID_NAME_USE use;

  cfree_and_set (pwinname, almost_null);
  cfree_and_set (pdomain, almost_null);
  如果 (!LookupAccountSidW (NULL, sid (), username, &ulen,
			  userdomain, &dlen, &use))
    __seterrno ();
  否则
    {
      sys_wcstombs_alloc (&pwinname, HEAP_STR, username);
      sys_wcstombs_alloc (&pdomain, HEAP_STR, userdomain);
    }
  返回 pdomain;
}

常量 字符 *
cygheap_user::env_userprofile (常量 字符 *name, size_t namelen)
{
  如果 (test_uid (puserprof, name, namelen))
    返回 puserprof;

  /* User profile path is never longer than MAX_PATH. */
  WCHAR profile[MAX_PATH];
  WCHAR win_id[UNLEN + 1]; /* Large enough for SID */

  cfree_and_set (puserprof, almost_null);
  如果 (get_user_profile_directory (get_windows_id (win_id), profile, MAX_PATH))
    sys_wcstombs_alloc (&puserprof, HEAP_STR, profile);

  返回 puserprof;
}

常量 字符 *
cygheap_user::env_homepath (常量 字符 *name, size_t namelen)
{
  返回 ontherange (CH_HOMEPATH);
}

常量 字符 *
cygheap_user::env_homedrive (常量 字符 *name, size_t namelen)
{
  返回 ontherange (CH_HOMEDRIVE);
}

常量 字符 *
cygheap_user::env_name (常量 字符 *name, size_t namelen)
{
  如果 (!test_uid (pwinname, name, namelen))
    domain ();
  返回 pwinname;
}

常量 字符 *
cygheap_user::env_systemroot (常量 字符 *name, size_t namelen)
{
  如果 (!psystemroot)
    sys_wcstombs_alloc (&psystemroot, HEAP_STR, windows_directory);
  返回 psystemroot;
}

字符 *
pwdgrp::next_str (字符 c)
{
  字符 *res = lptr;
  lptr = strchrnul (lptr, c);
  如果 (*lptr)
    *lptr++ = '\0';
  返回 res;
}

布尔类型
pwdgrp::next_num (无符号 长整型& n)
{
  字符 *p = next_str (':');
  字符 *cp;
  n = strtoul (p, &cp, 10);
  返回 p != cp && !*cp;
}

字符 *
pwdgrp::add_line (字符 *eptr)
{
  如果 (eptr)
    {
      如果 (curr_lines >= max_lines)
	{
	  max_lines += 10;
	  pwdgrp_buf = crealloc_abort (pwdgrp_buf,
				       max_lines * pwdgrp_buf_elem_size);
	}
      lptr = eptr;
      如果 (!(这个->*parse) ())
	返回 NULL;
      curr_lines++;
    }
  返回 eptr;
}

空
cygheap_pwdgrp::init ()
{
  pwd_cache.cygserver.init_pwd ();
  pwd_cache.file.init_pwd ();
  pwd_cache.win.init_pwd ();
  grp_cache.cygserver.init_grp ();
  grp_cache.file.init_grp ();
  grp_cache.win.init_grp ();
  /* Default settings (excluding fallbacks):

     passwd: files db
     group:  files db
     db_enum: cache builtin
  */
  pwd_src = (NSS_SRC_FILES | NSS_SRC_DB);
  grp_src = (NSS_SRC_FILES | NSS_SRC_DB);
  enums = (ENUM_CACHE | ENUM_BUILTIN);
  enum_tdoms = NULL;
  caching = 真;	/* INTERNAL ONLY */
}

#define NSS_NCMP(s) (!strncmp(c, (s), sizeof(s)-1))
#define NSS_CMP(s) (!strncmp(c, (s), sizeof(s)-1) \
		    && strchr (" \t", c[sizeof(s)-1]))

/* The /etc/nsswitch.conf file is read exactly once by the root process of a
   process tree.  We can't afford methodical changes during the lifetime of a
   process tree. */
空
cygheap_pwdgrp::nss_init_line (常量 字符 *line)
{
  常量 字符 *c = line + strspn (line, " \t");
  字符 *comment = strchr (c, '#');
  如果 (comment)
    *comment = '\0';
  开关 (*c)
    {
    情况 'p':
    情况 'g':
      {
	uint32_t *src = NULL;
	如果 (NSS_NCMP ("passwd:"))
	  src = &pwd_src;
	否则 如果 (NSS_NCMP ("group:"))
	  src = &grp_src;
	c = strchr (c, ':') + 1;
	如果 (src)
	  {
	    *src = 0;
	    当 (*(c += strspn (c, " \t")))
	      {
		如果 (NSS_CMP ("files"))
		  {
		    *src |= NSS_SRC_FILES;
		    c += 5;
		  }
		否则 如果 (NSS_CMP ("db"))
		  {
		    *src |= NSS_SRC_DB;
		    c += 2;
		  }
		否则
		  {
		    c += strcspn (c, " \t");
		    debug_printf ("Invalid nsswitch.conf content: %s", line);
		  }
	      }
	    如果 (*src == 0)
	      *src = (NSS_SRC_FILES | NSS_SRC_DB);
	  }
      }
      中断;
    情况 'd':
      如果 (!NSS_NCMP ("db_"))
	{
	  debug_printf ("Invalid nsswitch.conf content: %s", line);
	  中断;
	}
      c += 3;
      如果 (NSS_NCMP ("enum:"))
	{
	  tmp_pathbuf tp;
	  字符 *tdoms = tp.c_get ();
	  字符 *td = tdoms;
	  整数 new_enums = ENUM_NONE;

	  td[0] = '\0';
	  c = strchr (c, ':') + 1;
	  c += strspn (c, " \t");
	  当 (!strchr (" \t", *c))
	    {
	      常量 字符 *e = c + strcspn (c, " \t");
	      如果 (NSS_CMP ("none"))
		new_enums = ENUM_NONE;
	      否则 如果 (NSS_CMP ("builtin"))
		new_enums |= ENUM_BUILTIN;
	      否则 如果 (NSS_CMP ("cache"))
		new_enums |= ENUM_CACHE;
	      否则 如果 (NSS_CMP ("files"))
		new_enums |= ENUM_FILES;
	      否则 如果 (NSS_CMP ("local"))
		new_enums |= ENUM_LOCAL;
	      否则 如果 (NSS_CMP ("primary"))
		new_enums |= ENUM_PRIMARY;
	      否则 如果 (NSS_CMP ("alltrusted"))
		new_enums |= ENUM_TDOMS | ENUM_TDOMS_ALL;
	      否则 如果 (NSS_CMP ("all"))
		new_enums |= ENUM_ALL;
	      否则
		{
		  td = stpcpy (stpncpy (td, c, e - c), " ");
		  new_enums |= ENUM_TDOMS;
		}
	      c = e;
	      c += strspn (c, " \t");
	    }
	  如果 ((new_enums & (ENUM_TDOMS | ENUM_TDOMS_ALL)) == ENUM_TDOMS)
	    {
	      如果 (td > tdoms)
		{
		  PWCHAR spc;
		  sys_mbstowcs_alloc (&enum_tdoms, HEAP_BUF, tdoms);
		  /* Convert string to REG_MULTI_SZ-style. */
		  当 ((spc = wcsrchr (enum_tdoms, L' ')))
		    *spc = L'\0';
		}
	      否则
		new_enums &= ~(ENUM_TDOMS | ENUM_TDOMS_ALL);
	    }
	  enums = new_enums;
	}
      否则
	{
	  nss_scheme_t *scheme = NULL;
	  如果 (NSS_NCMP ("home:"))
	    scheme = home_scheme;
	  否则 如果 (NSS_NCMP ("shell:"))
	    scheme = shell_scheme;
	  否则 如果 (NSS_NCMP ("gecos:"))
	    scheme = gecos_scheme;
	  如果 (scheme)
	    {
	      循环 (uint16_t idx = 0; idx < NSS_SCHEME_MAX; ++idx)
		scheme[idx].method = NSS_SCHEME_FALLBACK;

	      c = strchr (c, ':') + 1;
	      c += strspn (c, " \t");
	      循环 (uint16_t idx = 0; *c && idx < NSS_SCHEME_MAX; ++idx)
		{
		  如果 (NSS_CMP ("windows"))
		    scheme[idx].method = NSS_SCHEME_WINDOWS;
		  否则 如果 (NSS_CMP ("cygwin"))
		    scheme[idx].method = NSS_SCHEME_CYGWIN;
		  否则 如果 (NSS_CMP ("unix"))
		    scheme[idx].method = NSS_SCHEME_UNIX;
		  否则 如果 (NSS_CMP ("desc"))
		    scheme[idx].method = NSS_SCHEME_DESC;
		  否则 如果 (NSS_CMP ("env"))
		    scheme[idx].method = NSS_SCHEME_ENV;
		  否则 如果 (NSS_NCMP ("/"))
		    {
		      常量 字符 *e = c + strcspn (c, " \t");
		      scheme[idx].method = NSS_SCHEME_PATH;
		      sys_mbstowcs_alloc (&scheme[idx].attrib, HEAP_STR,
					  c, e - c);
		    }
		  否则 如果 (NSS_NCMP ("@") && isalnum ((无符号) *++c))
		    {
		      常量 字符 *e = c + strcspn (c, " \t");
		      scheme[idx].method = NSS_SCHEME_FREEATTR;
		      sys_mbstowcs_alloc (&scheme[idx].attrib, HEAP_STR,
					  c, e - c);
		    }
		  否则
		    {
		      debug_printf ("Invalid nsswitch.conf content: %s", line);
		      --idx;
		    }
		  c += strcspn (c, " \t");
		  c += strspn (c, " \t");
		}
	    }
	  否则
	      debug_printf ("Invalid nsswitch.conf content: %s", line);
	}
      中断;
    情况 '\0':
      中断;
    默认:
      debug_printf ("Invalid nsswitch.conf content: %s", line);
      中断;
    }
}

静态 字符 *
fetch_windows_home (cyg_ldap *pldap, PUSER_INFO_3 ui, cygpsid &sid,
		    PCWSTR dnsdomain)
{
  PCWSTR home_from_db = NULL;
  字符 *home = NULL;

  如果 (pldap)
    {
      如果 (pldap->fetch_ad_account (sid, 假, dnsdomain))
	{
#if 0
	  /* Disable preferring homeDrive for now.  The drive letter may not
	     be available when it's needed. */
	  home_from_db = pldap->get_string_attribute (L"homeDrive");
	  如果 (!home_from_db || !*home_from_db)
#endif
	  home_from_db = pldap->get_string_attribute (L"homeDirectory");
	}
    }
  否则 如果 (ui)
    {
#if 0
      /* Ditto. */
      如果 (ui->usri3_home_dir_drive && *ui->usri3_home_dir_drive)
	home_from_db = ui->usri3_home_dir_drive;
      否则
#endif
      如果 (ui->usri3_home_dir && *ui->usri3_home_dir)
	home_from_db = ui->usri3_home_dir;
    }
  如果 (home_from_db && *home_from_db)
    home = (字符 *) rywin_create_path (CCP_WIN_W_TO_POSIX, home_from_db);
  否则
    {
      /* The db fields are empty, so we have to evaluate the local profile
	 path, which is the same thing as the default home directory on
	 Windows.  So what we do here is to try to find out if the user
	 already has a profile on this machine.
	 Note that we don't try to generate the profile if it doesn't exist.
	 Think what would happen if we actually have the permissions to do
	 so and call getpwent... in a domain environment.  The problem is,
	 of course, that we can't know the profile path, unless the OS
	 created it.
	 The only reason this could occur is if a user account, which never
	 logged on to the machine before, tries to logon via a Cygwin service
	 like sshd. */
      WCHAR profile[MAX_PATH];
      WCHAR sidstr[128];

      如果 (get_user_profile_directory (sid.string (sidstr), profile, MAX_PATH))
	home = (字符 *) rywin_create_path (CCP_WIN_W_TO_POSIX, profile);
    }
  返回 home;
}

/* Local SAM accounts have only a handful attributes available to home users.
   Therefore, allow to fetch additional passwd/group attributes from the
   "Comment" field in XML short style.  For symmetry, this is also allowed
   from the equivalent "description" AD attribute. */
静态 字符 *
fetch_from_description (PCWSTR desc, PCWSTR search, size_t len)
{
  PWCHAR s, e;
  字符 *ret = NULL;

  如果 ((s = wcsstr (desc, L"<cygwin ")) && (e = wcsstr (s + 8, L"/>")))
    {
      s += 8;
      当 (s && s < e)
	{
	  当 (*s == L' ')
	    ++s;
	  如果 (!wcsncmp (s, search, len)) /* Found what we're searching? */
	    {
	      s += len;
	      如果 ((e = wcschr (s, L'"')))
		{
		  sys_wcstombs_alloc (&ret, HEAP_NOTHEAP, s, e - s);
		  s = e + 1;
		}
	      中断;
	    }
	  否则 /* Skip the current foo="bar" string. */
	    如果 ((s = wcschr (s, L'"')) && (s = wcschr (s + 1, L'"')))
	      ++s;
	}
    }
  返回 ret;
}

静态 字符 *
fetch_from_path (cyg_ldap *pldap, PUSER_INFO_3 ui, cygpsid &sid, PCWSTR str,
		 PCWSTR dom, PCWSTR dnsdomain, PCWSTR name, 布尔类型 full_qualified)
{
  tmp_pathbuf tp;
  PWCHAR wpath = tp.w_get ();
  PWCHAR w = wpath;
  PWCHAR we = wpath + NT_MAX_PATH - 1;
  字符 *home;
  字符 *ret = NULL;

  当 (*str && w < we)
    {
      如果 (*str != L'%')
	*w++ = *str++;
      否则
	{
	  开关 (*++str)
	    {
	    情况 L'u':
	      如果 (full_qualified)
		{
		  w = wcpncpy (w, dom, we - w);
		  如果 (w < we)
		    *w++ = NSS_SEPARATOR_CHAR;
		}
	      w = wcpncpy (w, name, we - w);
	      中断;
	    情况 L'U':
	      w = wcpncpy (w, name, we - w);
	      中断;
	    情况 L'D':
	      w = wcpncpy (w, dom, we - w);
	      中断;
	    情况 L'H':
	      home = fetch_windows_home (pldap, ui, sid, dnsdomain);
	      如果 (home)
		{
		  /* Drop one leading slash to accommodate home being an
		     absolute path.  We don't check for broken usage of
		     %H here, of course. */
		  如果 (w > wpath && w[-1] == L'/')
		    --w;
		  w += sys_mbstowcs (w, we - w, home) - 1;
		  free (home);
		}
	      中断;
	    情况 L'_':
	      *w++ = L' ';
	      中断;
	    默认:
	      *w++ = *str;
	      中断;
	    }
	  ++str;
	}
    }
  *w = L'\0';
  sys_wcstombs_alloc (&ret, HEAP_NOTHEAP, wpath);
  返回 ret;
}

静态 字符 *
fetch_home_env (空)
{
  /* If `HOME` is set, prefer it */
  常量 字符 *home = getenv ("HOME");
  如果 (home)
    {
      /* In the very early code path of `user_info::initialize ()`, the value
         of the environment variable `HOME` is still in its Windows form. */
      如果 (isdrive (home) || home[0] == '\\')
	返回 (字符 *) rywin_create_path (CCP_WIN_A_TO_POSIX, home);
      返回 strdup (home);
    }

  /* If `HOME` is unset, fall back to `HOMEDRIVE``HOMEPATH`
     (without a directory separator, as `HOMEPATH` starts with one). */
  常量 字符 *home_drive = getenv ("HOMEDRIVE");
  如果 (home_drive)
    {
      常量 字符 *home_path = getenv ("HOMEPATH");
      如果 (home_path)
	{
	  tmp_pathbuf tp;
	  字符 *p = tp.c_get (), *q;

	  // concatenate HOMEDRIVE and HOMEPATH
	  q = stpncpy (p, home_drive, NT_MAX_PATH);
	  strlcpy (q, home_path, NT_MAX_PATH - (q - p));
	  返回 (字符 *) rywin_create_path (CCP_WIN_A_TO_POSIX, p);
	}
    }

  /* If neither `HOME` nor `HOMEDRIVE``HOMEPATH` are set, fall back
     to `USERPROFILE`; In corporate setups, this might point to a
     disconnected network share, hence this is the last fall back. */
  home = getenv ("USERPROFILE");
  如果 (home)
    返回 (字符 *) rywin_create_path (CCP_WIN_A_TO_POSIX, home);

  返回 NULL;
}

字符 *
cygheap_pwdgrp::get_home (cyg_ldap *pldap, cygpsid &sid, PCWSTR dom,
			  PCWSTR dnsdomain, PCWSTR name, 布尔类型 full_qualified)
{
  PWCHAR val;
  字符 *home = NULL;

  循环 (uint16_t idx = 0; !home && idx < NSS_SCHEME_MAX; ++idx)
    {
      开关 (home_scheme[idx].method)
	{
	情况 NSS_SCHEME_FALLBACK:
	  返回 NULL;
	情况 NSS_SCHEME_WINDOWS:
	  如果 (pldap->fetch_ad_account (sid, 假, dnsdomain))
	    home = fetch_windows_home (pldap, NULL, sid, dnsdomain);
	  中断;
	情况 NSS_SCHEME_CYGWIN:
	  如果 (pldap->fetch_ad_account (sid, 假, dnsdomain))
	    {
	      val = pldap->get_string_attribute (L"cygwinHome");
	      如果 (val && *val)
		sys_wcstombs_alloc (&home, HEAP_NOTHEAP, val);
	    }
	  中断;
	情况 NSS_SCHEME_UNIX:
	  如果 (pldap->fetch_ad_account (sid, 假, dnsdomain))
	    {
	      val = pldap->get_string_attribute (L"unixHomeDirectory");
	      如果 (val && *val)
		sys_wcstombs_alloc (&home, HEAP_NOTHEAP, val);
	    }
	  中断;
	情况 NSS_SCHEME_DESC:
	  如果 (pldap->fetch_ad_account (sid, 假, dnsdomain))
	    {
	      val = pldap->get_string_attribute (L"description");
	      如果 (val && *val)
		home = fetch_from_description (val, L"home=\"", 6);
	    }
	  中断;
	情况 NSS_SCHEME_PATH:
	  home = fetch_from_path (pldap, NULL, sid, home_scheme[idx].attrib,
				  dom, dnsdomain, name, full_qualified);
	  中断;
	情况 NSS_SCHEME_FREEATTR:
	  如果 (pldap->fetch_ad_account (sid, 假, dnsdomain))
	    {
	      val = pldap->get_string_attribute (home_scheme[idx].attrib);
	      如果 (val && *val)
		{
		  如果 (isdrive (val) || *val == '\\')
		    home = (字符 *)
			   rywin_create_path (CCP_WIN_W_TO_POSIX, val);
		  否则
		    sys_wcstombs_alloc (&home, HEAP_NOTHEAP, val);
		}
	    }
	  中断;
	情况 NSS_SCHEME_ENV:
	  如果 (RtlEqualSid (sid, cygheap->user.sid ()))
	    home = fetch_home_env ();
	  中断;
	}
    }
  返回 home;
}

字符 *
cygheap_pwdgrp::get_home (PUSER_INFO_3 ui, cygpsid &sid, PCWSTR dom,
			  PCWSTR name, 布尔类型 full_qualified)
{
  字符 *home = NULL;

  循环 (uint16_t idx = 0; !home && idx < NSS_SCHEME_MAX; ++idx)
    {
      开关 (home_scheme[idx].method)
	{
	情况 NSS_SCHEME_FALLBACK:
	  返回 NULL;
	情况 NSS_SCHEME_WINDOWS:
	  home = fetch_windows_home (NULL, ui, sid, NULL);
	  中断;
	情况 NSS_SCHEME_CYGWIN:
	情况 NSS_SCHEME_UNIX:
	情况 NSS_SCHEME_FREEATTR:
	  中断;
	情况 NSS_SCHEME_DESC:
	  如果 (ui)
	    home = fetch_from_description (ui->usri3_comment, L"home=\"", 6);
	  中断;
	情况 NSS_SCHEME_PATH:
	  home = fetch_from_path (NULL, ui, sid, home_scheme[idx].attrib,
				  dom, NULL, name, full_qualified);
	  中断;
	情况 NSS_SCHEME_ENV:
	  如果 (RtlEqualSid (sid, cygheap->user.sid ()))
	    home = fetch_home_env ();
	  中断;
	}
    }
  返回 home;
}

字符 *
cygheap_pwdgrp::get_shell (cyg_ldap *pldap, cygpsid &sid, PCWSTR dom,
			   PCWSTR dnsdomain, PCWSTR name, 布尔类型 full_qualified)
{
  PWCHAR val;
  字符 *shell = NULL;

  循环 (uint16_t idx = 0; !shell && idx < NSS_SCHEME_MAX; ++idx)
    {
      开关 (shell_scheme[idx].method)
	{
	情况 NSS_SCHEME_FALLBACK:
	  返回 NULL;
	情况 NSS_SCHEME_WINDOWS:
	情况 NSS_SCHEME_ENV:
	  中断;
	情况 NSS_SCHEME_CYGWIN:
	  如果 (pldap->fetch_ad_account (sid, 假, dnsdomain))
	    {
	      val = pldap->get_string_attribute (L"cygwinShell");
	      如果 (val && *val)
		sys_wcstombs_alloc (&shell, HEAP_NOTHEAP, val);
	    }
	  中断;
	情况 NSS_SCHEME_UNIX:
	  如果 (pldap->fetch_ad_account (sid, 假, dnsdomain))
	    {
	      val = pldap->get_string_attribute (L"loginShell");
	      如果 (val && *val)
		sys_wcstombs_alloc (&shell, HEAP_NOTHEAP, val);
	    }
	  中断;
	情况 NSS_SCHEME_DESC:
	  如果 (pldap->fetch_ad_account (sid, 假, dnsdomain))
	    {
	      val = pldap->get_string_attribute (L"description");
	      如果 (val && *val)
		shell = fetch_from_description (val, L"shell=\"", 7);
	    }
	  中断;
	情况 NSS_SCHEME_PATH:
	  shell = fetch_from_path (pldap, NULL, sid, shell_scheme[idx].attrib,
				   dom, dnsdomain, name, full_qualified);
	  中断;
	情况 NSS_SCHEME_FREEATTR:
	  如果 (pldap->fetch_ad_account (sid, 假, dnsdomain))
	    {
	      val = pldap->get_string_attribute (shell_scheme[idx].attrib);
	      如果 (val && *val)
		{
		  如果 (isdrive (val) || *val == '\\')
		    shell = (字符 *)
			    rywin_create_path (CCP_WIN_W_TO_POSIX, val);
		  否则
		    sys_wcstombs_alloc (&shell, HEAP_NOTHEAP, val);
		}
	    }
	  中断;
	}
    }
  返回 shell;
}

字符 *
cygheap_pwdgrp::get_shell (PUSER_INFO_3 ui, cygpsid &sid, PCWSTR dom,
			   PCWSTR name, 布尔类型 full_qualified)
{
  字符 *shell = NULL;

  循环 (uint16_t idx = 0; !shell && idx < NSS_SCHEME_MAX; ++idx)
    {
      开关 (shell_scheme[idx].method)
	{
	情况 NSS_SCHEME_FALLBACK:
	  返回 NULL;
	情况 NSS_SCHEME_WINDOWS:
	情况 NSS_SCHEME_CYGWIN:
	情况 NSS_SCHEME_UNIX:
	情况 NSS_SCHEME_FREEATTR:
	情况 NSS_SCHEME_ENV:
	  中断;
	情况 NSS_SCHEME_DESC:
	  如果 (ui)
	    shell = fetch_from_description (ui->usri3_comment, L"shell=\"", 7);
	  中断;
	情况 NSS_SCHEME_PATH:
	  shell = fetch_from_path (NULL, ui, sid, shell_scheme[idx].attrib,
				   dom, NULL, name, full_qualified);
	  中断;
	}
    }
  返回 shell;
}

/* Helper function to replace colons with semicolons in pw_gecos field. */
静态 内联 空
colon_to_semicolon (字符 *str)
{
  字符 *cp = str;
  当 ((cp = strchr (cp, L':')) != NULL)
    *cp++ = L';';
}

字符 *
cygheap_pwdgrp::get_gecos (cyg_ldap *pldap, cygpsid &sid, PCWSTR dom,
			   PCWSTR dnsdomain, PCWSTR name, 布尔类型 full_qualified)
{
  PWCHAR val;
  字符 *gecos = NULL;

  循环 (uint16_t idx = 0; !gecos && idx < NSS_SCHEME_MAX; ++idx)
    {
      开关 (gecos_scheme[idx].method)
	{
	情况 NSS_SCHEME_FALLBACK:
	  返回 NULL;
	情况 NSS_SCHEME_WINDOWS:
	  如果 (pldap->fetch_ad_account (sid, 假, dnsdomain))
	    {
	      val = pldap->get_string_attribute (L"displayName");
	      如果 (val && *val)
		sys_wcstombs_alloc (&gecos, HEAP_NOTHEAP, val);
	    }
	  中断;
	情况 NSS_SCHEME_CYGWIN:
	  如果 (pldap->fetch_ad_account (sid, 假, dnsdomain))
	    {
	      val = pldap->get_string_attribute (L"cygwinGecos");
	      如果 (val && *val)
		sys_wcstombs_alloc (&gecos, HEAP_NOTHEAP, val);
	    }
	  中断;
	情况 NSS_SCHEME_UNIX:
	  如果 (pldap->fetch_ad_account (sid, 假, dnsdomain))
	    {
	      val = pldap->get_string_attribute (L"gecos");
	      如果 (val && *val)
		sys_wcstombs_alloc (&gecos, HEAP_NOTHEAP, val);
	    }
	  中断;
	情况 NSS_SCHEME_DESC:
	  如果 (pldap->fetch_ad_account (sid, 假, dnsdomain))
	    {
	      val = pldap->get_string_attribute (L"description");
	      如果 (val && *val)
		gecos = fetch_from_description (val, L"gecos=\"", 7);
	    }
	  中断;
	情况 NSS_SCHEME_PATH:
	  gecos = fetch_from_path (pldap, NULL, sid,
				   gecos_scheme[idx].attrib + 1,
				   dom, dnsdomain, name, full_qualified);
	  中断;
	情况 NSS_SCHEME_FREEATTR:
	  如果 (pldap->fetch_ad_account (sid, 假, dnsdomain))
	    {
	      val = pldap->get_string_attribute (gecos_scheme[idx].attrib);
	      如果 (val && *val)
		sys_wcstombs_alloc (&gecos, HEAP_NOTHEAP, val);
	    }
	  中断;
	情况 NSS_SCHEME_ENV:
	  中断;
	}
    }
  如果 (gecos)
    colon_to_semicolon (gecos);
  返回 gecos;
}

字符 *
cygheap_pwdgrp::get_gecos (PUSER_INFO_3 ui, cygpsid &sid, PCWSTR dom,
			   PCWSTR name, 布尔类型 full_qualified)
{
  字符 *gecos = NULL;

  循环 (uint16_t idx = 0; !gecos && idx < NSS_SCHEME_MAX; ++idx)
    {
      开关 (gecos_scheme[idx].method)
	{
	情况 NSS_SCHEME_FALLBACK:
	  返回 NULL;
	情况 NSS_SCHEME_WINDOWS:
	  如果 (ui && ui->usri3_full_name && *ui->usri3_full_name)
	    sys_wcstombs_alloc (&gecos, HEAP_NOTHEAP, ui->usri3_full_name);
	  中断;
	情况 NSS_SCHEME_CYGWIN:
	情况 NSS_SCHEME_UNIX:
	情况 NSS_SCHEME_FREEATTR:
	情况 NSS_SCHEME_ENV:
	  中断;
	情况 NSS_SCHEME_DESC:
	  如果 (ui)
	    gecos = fetch_from_description (ui->usri3_comment, L"gecos=\"", 7);
	  中断;
	情况 NSS_SCHEME_PATH:
	  gecos = fetch_from_path (NULL, ui, sid, gecos_scheme[idx].attrib + 1,
				   dom, NULL, name, full_qualified);
	  中断;
	}
    }
  如果 (gecos)
    colon_to_semicolon (gecos);
  返回 gecos;
}

空
cygheap_pwdgrp::_nss_init ()
{
  UNICODE_STRING path;
  OBJECT_ATTRIBUTES attr;
  NT_readline rl;
  tmp_pathbuf tp;
  字符 *buf = tp.c_get ();

  PCWSTR rel_path = L"\\etc\\nsswitch.conf";
  path.Length = cygheap->installation_root.Length
		+ wcslen (rel_path) * 大小 (WCHAR);
  path.MaximumLength = path.Length + 大小 (WCHAR);
  path.Buffer = (PWCHAR) alloca (path.MaximumLength);
  wcpcpy (wcpcpy (path.Buffer, cygheap->installation_root.Buffer), rel_path);
  InitializeObjectAttributes (&attr, &path, OBJ_CASE_INSENSITIVE,
			      NULL, NULL);
  如果 (rl.init (&attr, buf, NT_MAX_PATH))
    当 ((buf = rl.gets ()))
      nss_init_line (buf);
  nss_inited = 真;
}

/* Override the ParentIndex value of the PDS_DOMAIN_TRUSTSW entry with the
   PosixOffset. */
#define PosixOffset ParentIndex

布尔类型
cygheap_domain_info::init ()
{
  HANDLE lsa;
  NTSTATUS status;
  ULONG ret;
  /* We *have* to copy the information.  Apart from our wish to have the
     stuff in the cygheap, even when not calling LsaFreeMemory on the result,
     the data will be overwritten later.  From what I gather, the information
     is, in fact, stored on the stack. */
  PPOLICY_DNS_DOMAIN_INFO pdom;
  PPOLICY_ACCOUNT_DOMAIN_INFO adom;
  PDS_DOMAIN_TRUSTSW td;
  ULONG tdom_cnt;

  如果 (adom_name)
    返回 真;
  lsa = lsa_open_policy (NULL, POLICY_VIEW_LOCAL_INFORMATION);
  如果 (!lsa)
    {
      system_printf ("lsa_open_policy(NULL) failed");
      返回 假;
    }
  /* Fetch primary domain information from local LSA. */
  status = LsaQueryInformationPolicy (lsa, PolicyDnsDomainInformation,
				      (PVOID *) &pdom);
  如果 (status != STATUS_SUCCESS)
    {
      system_printf ("LsaQueryInformationPolicy(Primary) %y", status);
      返回 假;
    }
  /* Copy primary domain info to cygheap. */
  pdom_name = cwcsdup (pdom->Name.Buffer);
  pdom_dns_name = pdom->DnsDomainName.Length
		  ? cwcsdup (pdom->DnsDomainName.Buffer) : NULL;
  pdom_sid = pdom->Sid;
  LsaFreeMemory (pdom);
  /* Fetch account domain information from local LSA. */
  status = LsaQueryInformationPolicy (lsa, PolicyAccountDomainInformation,
				      (PVOID *) &adom);
  如果 (status != STATUS_SUCCESS)
    {
      system_printf ("LsaQueryInformationPolicy(Account) %y", status);
      返回 假;
    }
  /* Copy account domain info to cygheap.  If we're running on a DC the account
     domain is identical to the primary domain.  This leads to confusion when
     trying to compute the uid/gid values.  Therefore we invalidate the account
     domain name if we're running on a DC. */
  adom_sid = adom->DomainSid;
  adom_name = cwcsdup (pdom_sid == adom_sid ? L"@" : adom->DomainName.Buffer);
  LsaFreeMemory (adom);
  lsa_close_policy (lsa);
  如果 (cygheap->dom.member_machine ())
    {
      ret = DsEnumerateDomainTrustsW (NULL, DS_DOMAIN_DIRECT_INBOUND
					    | DS_DOMAIN_DIRECT_OUTBOUND
					    | DS_DOMAIN_IN_FOREST,
				      &td, &tdom_cnt);
      如果 (ret != ERROR_SUCCESS)
	{
	  SetLastError (ret);
	  debug_printf ("DsEnumerateDomainTrusts: %E");
	  返回 真;
	}
      如果 (tdom_cnt == 0)
	{
	  返回 真;
	}
      /* Copy trusted domain info to cygheap, setting PosixOffset on the fly. */
      tdom = (PDS_DOMAIN_TRUSTSW)
	cmalloc_abort (HEAP_BUF, tdom_cnt * 大小 (DS_DOMAIN_TRUSTSW));
      memcpy (tdom, td, tdom_cnt * 大小 (DS_DOMAIN_TRUSTSW));
      循环 (ULONG idx = 0; idx < tdom_cnt; ++idx)
	{
	  /* Copy... */
	  tdom[idx].NetbiosDomainName = cwcsdup (td[idx].NetbiosDomainName);
	  /* DnsDomainName as well as DomainSid can be NULL.  The reason is
	     usually a domain of type TRUST_TYPE_DOWNLEVEL.  This can be an
	     old pre-AD domain, or a Netware domain, etc.  If DnsDomainName
	     is NULL, just set it to NetbiosDomainName.  This simplifies
	     subsequent code which doesn't have to check for a NULL pointer. */
	  tdom[idx].DnsDomainName = td[idx].DnsDomainName
				    ? cwcsdup (td[idx].DnsDomainName)
				    : tdom[idx].NetbiosDomainName;
	  如果 (td[idx].DomainSid)
	    {
	      ULONG len = RtlLengthSid (td[idx].DomainSid);
	      tdom[idx].DomainSid = cmalloc_abort(HEAP_BUF, len);
	      RtlCopySid (len, tdom[idx].DomainSid, td[idx].DomainSid);
	    }
	  /* ...and set PosixOffset to 0.  This */
	  tdom[idx].PosixOffset = 0;
	}
      NetApiBufferFree (td);
      tdom_count = tdom_cnt;
    }
  /* If we have Microsoft Client for NFS installed, we make use of a name
     mapping server.  This can be either Active Directory to map uids/gids
     directly to Windows SIDs, or an AD LDS or other RFC 2307 compatible
     identity store.  The name of the mapping domain can be fetched from the
     registry key created by the NFS client installation and entered by the
     user via nfsadmin or the "Services For NFS" MMC snap-in.

     Reference:
     http://blogs.technet.com/b/filecab/archive/2012/10/09/nfs-identity-mapping-in-windows-server-2012.aspx
     Note that we neither support UNMP nor local passwd/group file mapping,
     nor UUUA.

     This function returns the mapping server from the aforementioned registry
     key, or, if none is configured, NULL, which will be resolved to the
     primary domain of the machine by the ldap_init function.

     The latter is useful to get an RFC 2307 mapping for Samba UNIX accounts,
     even if no NFS name mapping is configured on the machine.  Fortunately,
     the posixAccount and posixGroup schemas are already available in the
     Active Directory default setup. */
  reg_key reg (HKEY_LOCAL_MACHINE, KEY_READ,
	       L"SOFTWARE", L"Microsoft", L"ServicesForNFS", NULL);
  如果 (!reg.error ())
    {
      DWORD rfc2307 = reg.get_dword (L"Rfc2307", 0);
      如果 (rfc2307)
	{
	  rfc2307_domain_buf = (PWCHAR) ccalloc_abort (HEAP_STR, 257,
						       大小 (WCHAR));
	  reg.get_string (L"Rfc2307Domain", rfc2307_domain_buf, 257, L"");
	  如果 (!rfc2307_domain_buf[0])
	    {
	      cfree (rfc2307_domain_buf);
	      rfc2307_domain_buf = NULL;
	    }
	}
    }
  返回 真;
}

PDS_DOMAIN_TRUSTSW
cygheap_domain_info::add_domain (PCWSTR domain, PSID sid)
{
  PDS_DOMAIN_TRUSTSW new_tdom;
  cygsid tsid (sid);

  new_tdom = (PDS_DOMAIN_TRUSTSW) crealloc (tdom, (tdom_count + 1)
						  * 大小 (DS_DOMAIN_TRUSTSW));
  如果 (!new_tdom)
    返回 NULL;

  tdom = new_tdom;
  new_tdom = &tdom[tdom_count];
  new_tdom->DnsDomainName = new_tdom->NetbiosDomainName = cwcsdup (domain);
  --*RtlSubAuthorityCountSid (tsid);
  ULONG len = RtlLengthSid (tsid);
  new_tdom->DomainSid = cmalloc_abort(HEAP_BUF, len);
  RtlCopySid (len, new_tdom->DomainSid, tsid);
  new_tdom->PosixOffset = 0;
  ++tdom_count;
  返回 new_tdom;
}

/* Per session, so it changes potentially when switching the user context. */
静态 cygsid logon_sid ("");

静态 空
get_logon_sid ()
{
  如果 (PSID (logon_sid) == NO_SID)
    {
      NTSTATUS status;
      ULONG size;
      tmp_pathbuf tp;
      PTOKEN_GROUPS groups = (PTOKEN_GROUPS) tp.w_get ();

      status = NtQueryInformationToken (hProcToken, TokenGroups, groups,
					2 * NT_MAX_PATH, &size);
      如果 (!NT_SUCCESS (status))
	debug_printf ("NtQueryInformationToken (TokenGroups) %y", status);
      否则
	{
	  循环 (DWORD pg = 0; pg < groups->GroupCount; ++pg)
	    如果 (groups->Groups[pg].Attributes & SE_GROUP_LOGON_ID)
	      {
		logon_sid = groups->Groups[pg].Sid;
		中断;
	      }
	}
    }
}

/* Fetch special AzureAD and IIS APPPOOL groups, which are part of the token
   group list but *not* recognized by LookupAccountSid (ERROR_NONE_MAPPED). */
静态 cygsid azure_grp_sid (""), iis_apppool_grp_sid ("");

静态 空
get_azure_grp_sid ()
{
  如果 (PSID (azure_grp_sid) == NO_SID)
    {
      NTSTATUS status;
      ULONG size;
      tmp_pathbuf tp;
      PTOKEN_GROUPS groups = (PTOKEN_GROUPS) tp.w_get ();

      status = NtQueryInformationToken (hProcToken, TokenGroups, groups,
					2 * NT_MAX_PATH, &size);
      如果 (!NT_SUCCESS (status))
	debug_printf ("NtQueryInformationToken (TokenGroups) %y", status);
      否则
	{
	  循环 (DWORD pg = 0; pg < groups->GroupCount; ++pg)
	    如果 (sid_id_auth (groups->Groups[pg].Sid) == 12)
	      {
		azure_grp_sid = groups->Groups[pg].Sid;
		中断;
	      }
	}
    }
}

静态 空
get_iis_apppool_grp_sid ()
{
  如果 (PSID (iis_apppool_grp_sid) == NO_SID)
    {
      NTSTATUS status;
      ULONG size;
      tmp_pathbuf tp;
      PTOKEN_GROUPS groups = (PTOKEN_GROUPS) tp.w_get ();

      status = NtQueryInformationToken (hProcToken, TokenGroups, groups,
					2 * NT_MAX_PATH, &size);
      如果 (!NT_SUCCESS (status))
	debug_printf ("NtQueryInformationToken (TokenGroups) %y", status);
      否则
	{
	  循环 (DWORD pg = 0; pg < groups->GroupCount; ++pg)
	    {
	      PSID sid = groups->Groups[pg].Sid;
	      如果 (sid_id_auth (sid) == 5 &&
		  sid_sub_auth (sid, 0) == SECURITY_APPPOOL_ID_BASE_RID)
		{
		  iis_apppool_grp_sid = sid;
		  中断;
		}
	    }
	}
    }
}

空 *
pwdgrp::add_account_post_fetch (字符 *line, 布尔类型 lock)
{
  空 *ret = NULL;

  如果 (line)
    {
      如果 (lock)
	pglock.init ("pglock")->acquire ();
      如果 (add_line (line))
	ret = ((字符 *) pwdgrp_buf) + (curr_lines - 1) * pwdgrp_buf_elem_size;
      如果 (lock)
	pglock.release ();
    }
  返回 ret;
}

空 *
pwdgrp::add_account_from_file (cygpsid &sid)
{
  如果 (!path.MaximumLength)
    返回 NULL;
  fetch_user_arg_t arg;
  arg.type = SID_arg;
  arg.sid = &sid;
  字符 *line = fetch_account_from_file (arg);
  返回 (结构体 passwd *) add_account_post_fetch (line, 真);
}

空 *
pwdgrp::add_account_from_file (常量 字符 *name)
{
  如果 (!path.MaximumLength)
    返回 NULL;
  fetch_user_arg_t arg;
  arg.type = NAME_arg;
  arg.name = name;
  字符 *line = fetch_account_from_file (arg);
  返回 (结构体 passwd *) add_account_post_fetch (line, 真);
}

空 *
pwdgrp::add_account_from_file (uint32_t id)
{
  如果 (!path.MaximumLength)
    返回 NULL;
  fetch_user_arg_t arg;
  arg.type = ID_arg;
  arg.id = id;
  字符 *line = fetch_account_from_file (arg);
  返回 (结构体 passwd *) add_account_post_fetch (line, 真);
}

空 *
pwdgrp::add_account_from_windows (cygpsid &sid, cyg_ldap *pldap)
{
  fetch_user_arg_t arg;
  arg.type = SID_arg;
  arg.sid = &sid;
  字符 *line = fetch_account_from_windows (arg, 真, pldap);
  如果 (!line)
    返回 NULL;
  返回 add_account_post_fetch (line, 真);
}

空 *
pwdgrp::add_account_from_windows (常量 字符 *name, cyg_ldap *pldap)
{
  fetch_user_arg_t arg;
  arg.type = NAME_arg;
  arg.name = name;
  字符 *line = fetch_account_from_windows (arg, 真, pldap);
  如果 (!line)
    返回 NULL;
  返回 add_account_post_fetch (line, 真);
}

空 *
pwdgrp::add_account_from_windows (uint32_t id, cyg_ldap *pldap)
{
  fetch_user_arg_t arg;
  arg.type = ID_arg;
  arg.id = id;
  字符 *line = fetch_account_from_windows (arg, 真, pldap);
  如果 (!line)
    返回 NULL;
  返回 add_account_post_fetch (line, 真);
}

/* Called from internal_getgrfull, in turn called from internal_getgroups. */
结构体 group *
pwdgrp::add_group_from_windows (fetch_acc_t &full_acc, cyg_ldap *pldap)
{
  fetch_user_arg_t arg;
  arg.type = FULL_acc_arg;
  arg.full_acc = &full_acc;
  字符 *line = fetch_account_from_windows (arg, 真, pldap);
  如果 (!line)
    返回 NULL;
  返回 (结构体 group *) add_account_post_fetch (line, 真);
}

/* Check if file exists and if it has been written to since last checked.
   If file has been changed, invalidate the current cache.

   If the file doesn't exist when this function is called the first time,
   by the first Cygwin process in a process tree, the file will never be
   visited again by any process in this process tree.  This is important,
   because we cannot allow a change of UID/GID values for the lifetime
   of a process tree.

   If the file gets deleted or unreadable, the file cache will stay in
   place, but we won't try to read new accounts from the file.

   The return code indicates to the calling function if the file exists. */
布尔类型
pwdgrp::check_file ()
{
  FILE_BASIC_INFORMATION fbi;
  NTSTATUS status;

  如果 (!path.Buffer)
    {
      PCWSTR rel_path = is_group () ? L"\\etc\\group" : L"\\etc\\passwd";
      path.Length = cygheap->installation_root.Length
		    + wcslen (rel_path) * 大小 (WCHAR);
      path.MaximumLength = path.Length + 大小 (WCHAR);
      path.Buffer = (PWCHAR) cmalloc_abort (HEAP_BUF, path.MaximumLength);
      wcpcpy (wcpcpy (path.Buffer, cygheap->installation_root.Buffer),
	      rel_path);
      InitializeObjectAttributes (&attr, &path, OBJ_CASE_INSENSITIVE,
				  NULL, NULL);
    }
  否则 如果 (path.MaximumLength == 0) /* Indicates that the file doesn't exist. */
    返回 假;
  status = NtQueryAttributesFile (&attr, &fbi);
  如果 (!NT_SUCCESS (status))
    {
      如果 (last_modified.QuadPart)
	last_modified.QuadPart = 0LL;
      否则
	path.MaximumLength = 0;
      返回 假;
    }
  如果 (fbi.LastWriteTime.QuadPart > last_modified.QuadPart)
    {
      last_modified.QuadPart = fbi.LastWriteTime.QuadPart;
      如果 (curr_lines > 0)
	{
	  pglock.init ("pglock")->acquire ();
	  整数 curr = curr_lines;
	  curr_lines = 0;
	  循环 (整数 i = 0; i < curr; ++i)
	    cfree (is_group () ? 这个->group ()[i].g.gr_name
			 : 这个->passwd ()[i].p.pw_name);
	  pglock.release ();
	}
    }
  返回 真;
}

字符 *
pwdgrp::fetch_account_from_line (fetch_user_arg_t &arg, 常量 字符 *line)
{
  字符 *p, *e;

  开关 (arg.type)
    {
    情况 SID_arg:
      /* Ignore fields, just scan for SID string. */
      如果 (!(p = strstr (line, arg.name)) || p[arg.len] != ':')
	返回 NULL;
      中断;
    情况 NAME_arg:
      /* First field is always name. */
      如果 (!strncasematch (line, arg.name, arg.len) || line[arg.len] != ':')
	返回 NULL;
      中断;
    情况 ID_arg:
      /* Skip to third field. */
      如果 (!(p = strchr (line, ':')) || !(p = strchr (p + 1, ':')))
	返回 NULL;
      如果 (strtoul (p + 1, &e, 10) != arg.id || !e || *e != ':')
	返回 NULL;
      中断;
    默认:
      返回 NULL;
    }
  返回 cstrdup (line);
}

字符 *
pwdgrp::fetch_account_from_file (fetch_user_arg_t &arg)
{
  NT_readline rl;
  tmp_pathbuf tp;
  字符 *buf = tp.c_get ();
  字符 str[128];
  字符 *ret = NULL;

  /* Create search string. */
  开关 (arg.type)
    {
    情况 SID_arg:
      /* Override SID with SID string. */
      arg.sid->string (str);
      arg.name = str;
      fallthrough;
    情况 NAME_arg:
      arg.len = strlen (arg.name);
      中断;
    情况 ID_arg:
      中断;
    默认:
      返回 NULL;
    }
  如果 (rl.init (&attr, buf, NT_MAX_PATH))
    当 ((buf = rl.gets ()))
      如果 ((ret = fetch_account_from_line (arg, buf)))
	返回 ret;
  返回 NULL;
}

静态 ULONG
fetch_posix_offset (PDS_DOMAIN_TRUSTSW td, cyg_ldap *cldap)
{
  uint32_t id_val = UINT32_MAX;

  如果 (!td->PosixOffset && !(td->Flags & DS_DOMAIN_PRIMARY) && td->DomainSid)
    {
      如果 (cldap->open (NULL) == NO_ERROR)
	id_val = cldap->fetch_posix_offset_for_domain (td->DnsDomainName);
      如果 (id_val < PRIMARY_POSIX_OFFSET)
	{
	  /* If the offset is less than the primay domain offset, we're bound
	     to suffer collisions with system and local accounts.  Move offset
	     to a fixed replacement fake offset.  This may result in collisions
	     between other domains all of which were moved to this replacement
	     offset, but we can't fix all problems caused by careless admins. */
	  id_val = UNUSABLE_POSIX_OFFSET;
	}
      否则 如果 (id_val == UINT32_MAX)
	{
	  /* We're probably running under a local account, so we're not allowed
	     to fetch any information from AD beyond the most obvious.  Fake a
	     reasonable posix offset as above and hope for the best. */
	  id_val = NOACCESS_POSIX_OFFSET;
	}
      td->PosixOffset = id_val;
    }
  返回 td->PosixOffset;
}

/* If LookupAccountName fails, we check the name for a known constructed name
   with this function.  Return true if we could create a valid SID from name
   in sid.  sep is either a pointer to thr backslash in name, or NULL if name
   is not a qualified DOMAIN\\name string. */
布尔类型
pwdgrp::construct_sid_from_name (cygsid &sid, 宽字符 *name, 宽字符 *sep)
{
  无符号 长整型 rid;
  宽字符 *endptr;

  如果 (sep && wcscmp (name, L"no\\body") == 0)
    {
      /* Special case "nobody" for reproducible construction of a
	 nobody SID for WinFsp and similar services.  We use the
	 value 65534 which is -2 with 16 bit uid/gids. */
      sid.create (0, 1, 0xfffe);
      返回 真;
    }
  如果 (sep && wcscmp (name, L"AzureAD\\Group") == 0)
    {
      get_azure_grp_sid ();
      如果 (PSID (logon_sid) != NO_SID)
	{
	  sid = azure_grp_sid;
	  返回 真;
	}
      返回 假;
    }
  如果 (sep && wcscmp (name, L"IIS APPPOOL\\Group") == 0)
    {
      get_iis_apppool_grp_sid ();
      如果 (PSID (logon_sid) != NO_SID)
	{
	  sid = iis_apppool_grp_sid;
	  返回 真;
	}
      返回 假;
    }
  如果 (!sep && wcscmp (name, L"CurrentSession") == 0)
    {
      get_logon_sid ();
      如果 (PSID (logon_sid) == NO_SID)
	返回 假;
      sid = logon_sid;
      返回 真;
    }
  如果 (!sep && wcscmp (name, L"Authentication authority asserted identity") == 0)
    {
      sid.create (18, 1, 1);
      返回 真;
    }
  如果 (!sep && wcscmp (name, L"Service asserted identity") == 0)
    {
      sid.create (18, 1, 2);
      返回 真;
    }
  如果 (sep && wcsncmp (name, L"Unix_", 5) == 0)
    {
      整数 type;

      如果 (wcsncmp (name + 5, L"User\\", 5) == 0)
	type = 1;
      否则 如果 (wcsncmp (name + 5, L"Group\\", 6) == 0)
	type = 2;
      否则
	返回 假;

      rid = wcstoul (sep + 1, &endptr, 10);
      如果 (*endptr == L'\0')
	{
	  sid.create (22, 2, type, rid);
	  返回 真;
	}
      返回 假;
    }
  /* At this point we have to check if the domain name is one of the
     known domains, and if the account name is one of "User(DWORD)"
     or "Group(DWORD)". */
  如果 (sep)
    {
      宽字符 *numstr = NULL;
      布尔类型 have_domain = 假;

      如果 (wcsncmp (sep + 1, L"User(", 5) == 0)
	numstr = sep + 1 + 5;
      否则 如果 (wcsncmp (sep + 1, L"Group(", 6) == 0)
	numstr = sep + 1 + 6;
      如果 (!numstr)
	返回 假;
      rid = wcstoul (numstr, &endptr, 10);
      如果 (wcscmp (endptr, L")") != 0)
	返回 假;

      如果 (wcsncasecmp (name, cygheap->dom.account_flat_name (), sep - name)
	  == 0)
	{
	  sid = cygheap->dom.account_sid ();
	  have_domain = 真;
	}
      否则 如果 (wcsncasecmp (name, cygheap->dom.primary_flat_name (), sep - name)
	       == 0)
	{
	  sid = cygheap->dom.primary_sid ();
	  have_domain = 真;
	}
      否则
	{
	  PDS_DOMAIN_TRUSTSW td = NULL;

	  循环 (ULONG idx = 0; (td = cygheap->dom.trusted_domain (idx)); ++idx)
	    {
	      如果 (wcsncasecmp (name, td->NetbiosDomainName, sep - name) == 0)
		{
		  sid = td->DomainSid;
		  have_domain = 真;
		  中断;
		}
	    }
	}
      如果 (have_domain)
	{
	  sid.append (rid);
	  返回 真;
	}
    }
  返回 假;
}

字符 *
pwdgrp::fetch_account_from_windows (fetch_user_arg_t &arg, 布尔类型 ugid_caching, cyg_ldap *pldap)
{
  /* Used in LookupAccount calls. */
  WCHAR namebuf[DNLEN + 1 + UNLEN + 1], *name = namebuf;
  WCHAR dom[DNLEN + 1] = L"";
  cygsid csid;
  DWORD nlen = UNLEN + 1;
  DWORD dlen = DNLEN + 1;
  DWORD slen = SECURITY_MAX_SID_SIZE;
  cygpsid sid (NO_SID);
  SID_NAME_USE acc_type;
  BOOL ret = 假;
  /* Cygwin user name style. */
  布尔类型 fully_qualified_name = 假;
  /* Computed stuff. */
  uid_t uid = ILLEGAL_UID;
  gid_t gid = ILLEGAL_GID;
  布尔类型 is_domain_account = 真;
  PCWSTR domain = NULL;
  字符 *shell = NULL;
  字符 *home = NULL;
  字符 *gecos = NULL;
  /* Temporary stuff. */
  PWCHAR p;
  PWCHAR val;
  WCHAR sidstr[128];
  ULONG posix_offset = 0;
  uint32_t id_val;
  cyg_ldap loc_ldap;
  cyg_ldap *cldap = pldap ?: &loc_ldap;

  /* Initialize */
  如果 (!cygheap->dom.init ())
    返回 NULL;

  开关 (arg.type)
    {
    情况 FULL_acc_arg:
      {
	sid = arg.full_acc->sid;
	*wcpncpy (name, arg.full_acc->name->Buffer,
		  arg.full_acc->name->Length / 大小 (WCHAR)) = L'\0';
	*wcpncpy (dom, arg.full_acc->dom->Buffer,
		  arg.full_acc->dom->Length / 大小 (WCHAR)) = L'\0';
	acc_type = arg.full_acc->acc_type;
	ret = acc_type != SidTypeUnknown;
      }
      中断;
    情况 SID_arg:
      sid = *arg.sid;

      /* SIDs we want to filter out before hitting LookupAccountSidW.
	 If the latency of the AD connection is high, LookupAccountSidW
	 might take a long time before returning with ERROR_NONE_MAPPED. */

      /* Capability SIDs, just drop out, we don't handle them */
      如果 (sid_id_auth (sid) == 15 /* SECURITY_APP_PACKAGE_AUTHORITY */
	  && sid_sub_auth (sid, 0) == SECURITY_CAPABILITY_BASE_RID)
	返回 NULL;
      /* IIS APPPOOL */
      如果 (sid_id_auth (sid) == 5 /* SECURITY_NT_AUTHORITY */
	  && sid_sub_auth (sid, 0) == SECURITY_APPPOOL_ID_BASE_RID)
	中断;
      /* Samba user/group SIDs */
      如果 (sid_id_auth (sid) == 22)
	中断;

      ret = LookupAccountSidW (NULL, sid, name, &nlen, dom, &dlen, &acc_type);
      如果 (!ret
	  && cygheap->dom.member_machine ()
	  && sid_id_auth (sid) == 5 /* SECURITY_NT_AUTHORITY */
	  && sid_sub_auth (sid, 0) == SECURITY_BUILTIN_DOMAIN_RID)
	{
	  /* LookupAccountSid called on a non-DC cannot resolve aliases which
	     are not defined in the local SAM.  If we encounter an alias which
	     can't be resolved, and if we're a domain member machine, ask a DC.
	     Do *not* use LookupAccountSidW.  It can take ages when called on a
	     DC for some weird reason.  Use LDAP instead. */
	  如果 (cldap->fetch_ad_account (sid, 真)
	      && (val = cldap->get_account_name ()))
	    {
	      wcpcpy (name, val);
	      wcpcpy (dom, L"BUILTIN");
	      acc_type = SidTypeAlias;
	      ret = 真;
	    }
	}
      如果 (!ret)
	debug_printf ("LookupAccountSid(%W), %E", sid.string (sidstr));
      中断;
    情况 NAME_arg:
      布尔类型 fq_name;

      fq_name = 假;
      /* Copy over to wchar for search. */
      sys_mbstowcs (name, UNLEN + 1, arg.name);
      /* If the incoming name has a backslash or at sign, and neither backslash
	 nor at are the domain separator chars, the name is invalid. */
      如果 ((p = wcspbrk (name, L"\\@")) && *p != NSS_SEPARATOR_CHAR)
	{
	  debug_printf ("Invalid account name <%s> (backslash/at)", arg.name);
	  返回 NULL;
	}
      /* Replace domain separator char with backslash and make sure p is NULL
	 or points to the backslash. */
      如果 ((p = wcschr (name, NSS_SEPARATOR_CHAR)))
	{
	  fq_name = 真;
	  *p = L'\\';
	}
      sid = csid;
      ret = LookupAccountNameW (NULL, name, sid, &slen, dom, &dlen, &acc_type);
      /* If this is a name-only S-1-5-21 account *and* it's a machine account
	 on a domain member machine, then we found the wrong one.  Another
	 weird, but perfectly valid case is, if the group name is identical
	 to the domain name.  Try again with domain name prepended. */
      如果 (ret
	  && !fq_name
	  && sid_id_auth (sid) == 5 /* SECURITY_NT_AUTHORITY */
	  && sid_sub_auth (sid, 0) == SECURITY_NT_NON_UNIQUE
	  && cygheap->dom.member_machine ()
	  && (wcscasecmp (dom, cygheap->dom.account_flat_name ()) == 0
	      || acc_type == SidTypeDomain))
	{
	  p = wcpcpy (name, cygheap->dom.primary_flat_name ());
	  *p = L'\\';
	  sys_mbstowcs (p + 1, UNLEN + 1, arg.name);
	  slen = SECURITY_MAX_SID_SIZE;
	  dlen = DNLEN + 1;
	  sid = csid;
	  ret = LookupAccountNameW (NULL, name, sid, &slen, dom, &dlen,
				    &acc_type);
	}
      如果 (!ret)
	{
	  /* For accounts which can't be resolved by Windows, try if
	     it's one of the special names we use for special accounts. */
	  如果 (construct_sid_from_name (csid, name, p))
	    中断;
	  debug_printf ("LookupAccountNameW (%W), %E", name);
	  返回 NULL;
	}
      /* We can skip the backslash in the rest of this function. */
      如果 (p)
	name = p + 1;
      /* Last but not least, some validity checks on the name style. */
      如果 (!fq_name)
	{
	  /* AzureAD and IIS APPPOOL users must be prepended by "domain"
	     name. */
	  如果 (sid_id_auth (sid) == 12 ||
	      (sid_id_auth (sid) == 5 &&
	       sid_sub_auth (sid, 0) == SECURITY_APPPOOL_ID_BASE_RID))
	    返回 NULL;
	  /* name_only account is either builtin or primary domain, or
	     account domain on non-domain machines. */
	  如果 (sid_id_auth (sid) == 5 /* SECURITY_NT_AUTHORITY */
	      && sid_sub_auth (sid, 0) == SECURITY_NT_NON_UNIQUE)
	    {
	      如果 (cygheap->dom.member_machine ())
		{
		  如果 (wcscasecmp (dom, cygheap->dom.primary_flat_name ()) != 0)
		    {
		      debug_printf ("Invalid account name <%s> (name only/"
				    "non primary on domain machine)", arg.name);
		      返回 NULL;
		    }
		}
	      否则 如果 (wcscasecmp (dom, cygheap->dom.account_flat_name ()) != 0)
		{
		  debug_printf ("Invalid account name <%s> (name only/"
				"non machine on non-domain machine)", arg.name);
		  返回 NULL;
		}
	    }
	}
      否则
	{
	  /* AzureAD and IIS APPPOOL accounts should be fully qualifed either. */
	  如果 (sid_id_auth (sid) == 12 ||
	      (sid_id_auth (sid) == 5 &&
	       sid_sub_auth (sid, 0) == SECURITY_APPPOOL_ID_BASE_RID))
	    中断;
	  /* Otherwise, no fully_qualified for builtin accounts, except for
	     NT SERVICE, for which we require the prefix.  Note that there's
	     no equivalent test in the `if (!fq_name)' branch above, because
	     LookupAccountName never returns NT SERVICE accounts if they are
	     not prependend with the domain anyway. */
	  如果 (sid_id_auth (sid) != 5 /* SECURITY_NT_AUTHORITY */
	      || (sid_sub_auth (sid, 0) != SECURITY_NT_NON_UNIQUE
		  && sid_sub_auth (sid, 0) != SECURITY_SERVICE_ID_BASE_RID))
	    {
	      debug_printf ("Invalid account name <%s> (fully qualified/"
			    "not NON_UNIQUE or NT_SERVICE)", arg.name);
	      返回 NULL;
	    }
	  /* Domain member and domain == primary domain? */
	  如果 (cygheap->dom.member_machine ())
	    {
	      如果 (!wcscasecmp (dom, cygheap->dom.primary_flat_name ()))
		{
		  debug_printf ("Invalid account name <%s> (fully qualified/"
				"primary domain account)", arg.name);
		  返回 NULL;
		}
	    }
	  /* Not domain member and domain == account domain? */
	  否则 如果 (!wcscasecmp (dom, cygheap->dom.account_flat_name ()))
	    {
	      debug_printf ("Invalid account name <%s> (fully qualified/"
			    "local account)", arg.name);
	      返回 NULL;
	    }
	}
      中断;
    情况 ID_arg:
      /* Construct SID from ID using the SFU rules, just like the code below
         goes the opposite route. */
#ifndef INTERIX_COMPATIBLE
      /* Except for Builtin and Alias groups in the SECURITY_NT_AUTHORITY.
	 We create uid/gid values compatible with the old values generated
	 by mkpasswd/mkgroup. */
      如果 (arg.id < 0x200)
	csid.create (5, 1, arg.id & 0x1ff);
      否则 如果 (arg.id <= 0x3e7)
	csid.create (5, 2, 32, arg.id & 0x3ff);
      否则 如果 (arg.id == 0x3e8) /* Special case "Other Organization" */
	csid.create (5, 1, 1000);
      否则
#endif
      如果 (arg.id == 0xffe)
	{
	  /* OtherSession != Logon SID. */
	  get_logon_sid ();
	  /* LookupAccountSidW will fail. */
	  sid = csid = logon_sid;
	  sid_sub_auth_rid (sid) = 0;
	  中断;
	}
      否则 如果 (arg.id == 0xfff)
	{
	  /* CurrentSession == Logon SID. */
	  get_logon_sid ();
	  /* LookupAccountSidW will fail. */
	  sid = logon_sid;
	  中断;
	}
      否则 如果 (arg.id == 0x1000)
        {
	  /* AzureAD S-1-12-1-W-X-Y-Z user */
	  csid = cygheap->user.saved_sid ();
	}
      否则 如果 (arg.id == 0x1001)
        {
	  /* Special AzureAD group SID */
	  get_azure_grp_sid ();
	  /* LookupAccountSidW will fail. */
	  sid = csid = azure_grp_sid;
	  中断;
	}
      否则 如果 (arg.id == 0x1002)
        {
	  /* IIS APPPOOL S-1-5-82-* user */
	  csid = cygheap->user.saved_sid ();
	}
      否则 如果 (arg.id == 0x1003)
        {
	  /* Special IIS APPPOOL group SID */
	  get_iis_apppool_grp_sid ();
	  /* LookupAccountSidW will fail. */
	  sid = csid = iis_apppool_grp_sid;
	  中断;
	}
      否则 如果 (arg.id == 0xfffe)
	{
	  /* Special case "nobody" for reproducible construction of a
	     nobody SID for WinFsp and similar services.  We use the
	     value 65534 which is -2 with 16 bit uid/gids. */
	  csid.create (0, 1, 0xfffe);
	  sid = csid;
	  中断;
	}
      否则 如果 (arg.id < 0x10000)
	{
	  /* Nothing. */
	  debug_printf ("Invalid POSIX id %u", arg.id);
	  返回 NULL;
	}
      否则 如果 (arg.id < 0x20000)
	{
	  /* Well-Known Group */
	  arg.id -= 0x10000;
	  /* SECURITY_APP_PACKAGE_AUTHORITY */
	  如果 (arg.id >= 0xf20 && arg.id <= 0xf3f)
	    csid.create (15, 2, (arg.id >> 4) & 0xf, arg.id & 0xf);
	  否则
	    csid.create (arg.id >> 8, 1, arg.id & 0xff);
	}
      否则 如果 (arg.id >= 0x30000 && arg.id < 0x40000)
	{
	  /* Account domain user or group. */
	  csid = cygheap->dom.account_sid ();
	  csid.append (arg.id & 0xffff);
	}
      否则 如果 (arg.id < 0x60000)
	{
	  /* Builtin Alias */
	  csid.create (5, 2, arg.id >> 12, arg.id & 0xffff);
	}
      否则 如果 (arg.id < 0x70000)
	{
	  /* Mandatory Label. */
	  csid.create (16, 1, arg.id & 0xffff);
	}
      否则 如果 (arg.id < 0x80000)
	{
	  /* Identity assertion SIDs. */
	  csid.create (18, 1, arg.id & 0xffff);
	}
      否则 如果 (arg.id < PRIMARY_POSIX_OFFSET)
	{
	  /* Nothing. */
	  debug_printf ("Invalid POSIX id %u", arg.id);
	  返回 NULL;
	}
      否则 如果 (arg.id == ILLEGAL_UID)
	{
	  /* Just some fake. */
	  sid = csid.create (99, 1, 0);
	  中断;
	}
      否则 如果 (arg.id >= UNIX_POSIX_OFFSET)
	{
	  /* UNIX (unknown NFS or Samba) user account. */
	  csid.create (22, 2, is_group () ? 2 : 1,  arg.id & UNIX_POSIX_MASK);
	  /* LookupAccountSidW will fail. */
	  sid = csid;
	  中断;
	}
      否则
	{
	  /* Some trusted domain? */
	  PDS_DOMAIN_TRUSTSW td = NULL, this_td = NULL;

	  循环 (ULONG idx = 0; (td = cygheap->dom.trusted_domain (idx)); ++idx)
	    {
	      fetch_posix_offset (td, &loc_ldap);
	      如果 (td->PosixOffset > posix_offset && td->PosixOffset <= arg.id)
		posix_offset = (this_td = td)->PosixOffset;
	    }
	  如果 (this_td)
	    {
	      csid = this_td->DomainSid;
	      csid.append (arg.id - posix_offset);
	    }
	  否则
	    {
	      /* Primary domain */
	      csid = cygheap->dom.primary_sid ();
	      csid.append (arg.id - PRIMARY_POSIX_OFFSET);
	    }
	  posix_offset = 0;
	}
      sid = csid;
      ret = LookupAccountSidW (NULL, sid, name, &nlen, dom, &dlen, &acc_type);
      如果 (!ret)
	{
	  debug_printf ("LookupAccountSidW (%W), %E", sid.string (sidstr));
	  返回 NULL;
	}
      中断;
    }
  如果 (ret)
    {
      /* Builtin account?  SYSTEM, for instance, is returned as SidTypeUser,
	 if a process is running as LocalSystem service.
	 Microsoft Account?  These show up in the user's group list, using the
	 undocumented security authority 11.  Even though this is officially a
	 user account, it only matters as part of the group list, so we convert
	 it to a well-known group here. */
      如果 (acc_type == SidTypeUser
	  && (sid_sub_auth_count (sid) <= 3 || sid_id_auth (sid) == 11))
	{
	  acc_type = SidTypeWellKnownGroup;
	  home = cygheap->pg.get_home ((PUSER_INFO_3) NULL, sid, dom, name,
				       fully_qualified_name);
	}
      开关 ((整数) acc_type)
	{
	情况 SidTypeUser:
	  如果 (is_group ())
	    {
	      /* Don't allow users as group.  While this is technically
		 possible, it doesn't make sense in a POSIX scenario.

		 Microsoft Accounts as well as AzureAD accounts have the
		 primary group SID in their user token set to their own
		 user SID.

		 Those we let pass, but no others. */
	      布尔类型 its_ok = 假;
	      如果 (sid_id_auth (sid) == 12 ||
		  (sid_id_auth (sid) == 5 &&
		   sid_sub_auth (sid, 0) == SECURITY_APPPOOL_ID_BASE_RID))
		its_ok = 真;
	      否则 /* Microsoft Account */
		{
		  USER_INFO_24 *ui24;
		  如果 (NetUserGetInfo (NULL, name, 24, (PBYTE *) &ui24)
		      == NERR_Success)
		    {
		      如果 (ui24->usri24_internet_identity)
			its_ok = 真;
		      NetApiBufferFree (ui24);
		    }
		}
	      如果 (!its_ok)
		返回 NULL;
	    }
	  fallthrough;
	情况 SidTypeGroup:
	情况 SidTypeAlias:
	  /* Predefined alias? */
	  如果 (acc_type == SidTypeAlias
	      && sid_sub_auth (sid, 0) != SECURITY_NT_NON_UNIQUE)
	    {
#ifdef INTERIX_COMPATIBLE
	      posix_offset = 0x30000;
	      uid = 0x1000 * sid_sub_auth (sid, 0)
		    + (sid_sub_auth_rid (sid) & 0xffff);
#else
	      posix_offset = 0;
#endif
	      is_domain_account = 假;
	    }
	  /* Account domain account? */
	  否则 如果 (!wcscasecmp (dom, cygheap->dom.account_flat_name ()))
	    {
	      posix_offset = 0x30000;
	      如果 (cygheap->dom.member_machine ())
		fully_qualified_name = 真;
	      is_domain_account = 假;
	    }
	  /* Domain member machine? */
	  否则 如果 (cygheap->dom.member_machine ())
	    {
	      /* Primary domain account? */
	      如果 (!wcscasecmp (dom, cygheap->dom.primary_flat_name ()))
		{
		  posix_offset = PRIMARY_POSIX_OFFSET;
		  /* In theory domain should have been set to
		     cygheap->dom.primary_dns_name (), but it turns out that
		     not setting the domain here has advantages.  We open the
		     ldap connection to NULL (== some DC of our primary domain)
		     anyway.  So the domain is only used later on.  So, don't
		     set domain here to non-NULL, unless you're sure you have
		     also changed subsequent assumptions that domain is NULL
		     if it's a primary domain account. */
		}
	      否则
		{
		  /* No, fetch POSIX offset. */
		  PDS_DOMAIN_TRUSTSW td = NULL;

		  fully_qualified_name = 真;
		  循环 (ULONG idx = 0;
		       (td = cygheap->dom.trusted_domain (idx));
		       ++idx)
		    如果 (!wcscasecmp (dom, td->NetbiosDomainName))
		      {
			domain = td->DnsDomainName;
			中断;
		      }
		  如果 (!domain)
		    {
		      /* This shouldn't happen, in theory, but it does.  There
			 are cases where the user's logon domain does not show
			 up in the list of trusted domains.  We're desperately
			 trying to workaround that here by adding an entry for
			 this domain to the trusted domains and ask the DC for
			 a  posix_offset.  There's a good chance this doesn't
			 work either, but at least we tried, and the user can
			 work. */
		      debug_printf ("Unknown domain %W", dom);
		      td = cygheap->dom.add_domain (dom, sid);
		      如果 (td)
			domain = td->DnsDomainName;
		    }
		  如果 (domain)
		    posix_offset = fetch_posix_offset (td, &loc_ldap);
		}
	    }
	  /* AzureAD S-1-12-1-W-X-Y-Z and IIS APPOOL S-1-5-82-* user */
	  否则 如果 (sid_id_auth (sid) == 12)
	    {
	      uid = gid = 0x1000;
	      fully_qualified_name = 真;
	      home = cygheap->pg.get_home ((PUSER_INFO_3) NULL, sid, dom, name,
					   fully_qualified_name);
	      shell = cygheap->pg.get_shell ((PUSER_INFO_3) NULL, sid, dom,
					     name, fully_qualified_name);
	      gecos = cygheap->pg.get_gecos ((PUSER_INFO_3) NULL, sid, dom,
					     name, fully_qualified_name);
	      中断;
	    }
	  /* IIS APPOOL S-1-5-82-* user */
	  否则 如果 (sid_id_auth (sid) == 5 &&
		   sid_sub_auth (sid, 0) == SECURITY_APPPOOL_ID_BASE_RID)
	    {
	      uid = 0x1002;
	      gid = 0x1003;
	      fully_qualified_name = 真;
	      home = cygheap->pg.get_home ((PUSER_INFO_3) NULL, sid, dom, name,
					   fully_qualified_name);
	      shell = cygheap->pg.get_shell ((PUSER_INFO_3) NULL, sid, dom,
					     name, fully_qualified_name);
	      gecos = cygheap->pg.get_gecos ((PUSER_INFO_3) NULL, sid, dom,
					     name, fully_qualified_name);
	      中断;
	    }
	  /* If the domain returned by LookupAccountSid is not our machine
	     name, and if our machine is no domain member, we lose.  We have
	     nobody to ask for the POSIX offset. */
	  否则
	    {
	      debug_printf ("Unknown domain %W", dom);
	      返回 NULL;
	    }
	  /* Generate uid/gid values. */
	  如果 (uid == ILLEGAL_UID)
	    uid = posix_offset + sid_sub_auth_rid (sid);
	  如果 (!is_group () && acc_type == SidTypeUser)
	    {
	      /* Default primary group.  Make the educated guess that the user
		 is in group "Domain Users" or "None". */
	      gid = posix_offset + DOMAIN_GROUP_RID_USERS;
	    }

	  如果 (is_domain_account)
	    {
	      /* Skip this when creating group entries and for non-users. */
	      如果 (is_group() || acc_type != SidTypeUser)
		中断;
	      /* Fetch primary group from AD and overwrite the one we
		 just guessed above. */
	      如果 (cldap->fetch_ad_account (sid, 假, domain))
		{
		  如果 ((val = cldap->get_account_name ()))
		    wcscpy (name, val);
		  如果 ((id_val = cldap->get_primary_gid ()) != ILLEGAL_GID)
		    gid = posix_offset + id_val;
		}
	      home = cygheap->pg.get_home (cldap, sid, dom, domain,
					   name, fully_qualified_name);
	      shell = cygheap->pg.get_shell (cldap, sid, dom, domain,
					     name,
					     fully_qualified_name);
	      gecos = cygheap->pg.get_gecos (cldap, sid, dom, domain,
					     name, fully_qualified_name);
	      /* Check and, if necessary, add unix<->windows id mapping
		 on the fly, unless we're called from getpwent. */
	      如果 (ugid_caching && cldap->is_open ())
		{
		  id_val = cldap->get_unix_uid ();
		  如果 (id_val != ILLEGAL_UID
		      && cygheap->ugid_cache.get_uid (id_val)
			 == ILLEGAL_UID)
		    cygheap->ugid_cache.add_uid (id_val, uid);
		}
	    }
	  /* Otherwise check account domain (local SAM).*/
	  否则
	    {
	      NET_API_STATUS nas;
	      PUSER_INFO_3 ui;
	      PLOCALGROUP_INFO_1 gi;
	      字符 *pgrp = NULL;
	      字符 *uxid = NULL;

	      如果 (acc_type == SidTypeUser)
		{
		  nas = NetUserGetInfo (NULL, name, 3, (PBYTE *) &ui);
		  如果 (nas != NERR_Success)
		    {
		      debug_printf ("NetUserGetInfo(%W) %u", name, nas);
		      中断;
		    }
		  /* Overwrite name to be sure case is same as in SAM */
		  wcscpy (name, ui->usri3_name);
		  /* Fetch user attributes. */
		  home = cygheap->pg.get_home (ui, sid, dom, name,
					       fully_qualified_name);
		  shell = cygheap->pg.get_shell (ui, sid, dom, name,
						 fully_qualified_name);
		  gecos = cygheap->pg.get_gecos (ui, sid, dom, name,
						 fully_qualified_name);
		  uxid = fetch_from_description (ui->usri3_comment,
						 L"unix=\"", 6);
		  pgrp = fetch_from_description (ui->usri3_comment,
						 L"group=\"", 7);
		}
	      否则 /* acc_type == SidTypeAlias */
		{
		  nas = NetLocalGroupGetInfo (NULL, name, 1, (PBYTE *) &gi);
		  如果 (nas != NERR_Success)
		    {
		      debug_printf ("NetLocalGroupGetInfo(%W) %u", name, nas);
		      中断;
		    }
		  /* Overwrite name to be sure case is same as in SAM */
		  wcscpy (name, gi->lgrpi1_name);
		  /* Fetch unix gid from comment field. */
		  uxid = fetch_from_description (gi->lgrpi1_comment,
						 L"unix=\"", 6);
		}

	      如果 (acc_type == SidTypeUser)
		NetApiBufferFree (ui);
	      否则
		NetApiBufferFree (gi);
	      如果 (pgrp)
		{
		  /* Set primary group from the "Description" field.  Prepend
		     account domain if this is a domain member machine.  Do
		     this first, to find a local group even if a domain
		     group with this name exists.  Only if that doesn't
		     result in a valid group, try the group name without prefix
		     to catch builtin and alias groups. */
		  字符 gname[2 * DNLEN + strlen (pgrp) + 1], *gp = gname;
		  结构体 group *gr;

		  如果 (cygheap->dom.member_machine ())
		    {
		      gp = gname
			   + sys_wcstombs (gname, 大小 gname,
					   cygheap->dom.account_flat_name ());
		      *gp++ = NSS_SEPARATOR_CHAR;
		    }
		  stpcpy (gp, pgrp);
		  如果 ((gr = internal_getgrnam (gname, cldap)) ||
		      (cygheap->dom.member_machine ()
		       && (gr = internal_getgrnam (pgrp, cldap))))
		    gid = gr->gr_gid;
		}
	      字符 *e;
	      如果 (ugid_caching && uxid
		  && ((id_val = strtoul (uxid, &e, 10)), !*e))
		{
		  如果 (acc_type == SidTypeUser)
		    {
		      如果 (cygheap->ugid_cache.get_uid (id_val) == ILLEGAL_UID)
			cygheap->ugid_cache.add_uid (id_val, uid);
		    }
		  否则 如果 (cygheap->ugid_cache.get_gid (id_val) == ILLEGAL_GID)
		    cygheap->ugid_cache.add_gid (id_val, uid);
		}
	      如果 (pgrp)
		free (pgrp);
	      如果 (uxid)
		free (uxid);
	    }
	  中断;
	情况 SidTypeWellKnownGroup:
	  fully_qualified_name = (
		  /* NT SERVICE Account */
		  (sid_id_auth (sid) == 5 /* SECURITY_NT_AUTHORITY */
		      && sid_sub_auth (sid, 0) == SECURITY_SERVICE_ID_BASE_RID)
		  /* Microsoft Account */
		  || sid_id_auth (sid) == 11);
#ifdef INTERIX_COMPATIBLE
	  如果 (sid_id_auth (sid) == 5 /* SECURITY_NT_AUTHORITY */
	      && sid_sub_auth_count (sid) > 1)
	    {
	      uid = 0x1000 * sid_sub_auth (sid, 0)
		    + (sid_sub_auth_rid (sid) & 0xffff);
	      fully_qualified_name = 真;
	    }
	  否则
	    uid = 0x10000 + 0x100 * sid_id_auth (sid)
		  + (sid_sub_auth_rid (sid) & 0xff);
#else
	  如果 (sid_id_auth (sid) == 15 /* SECURITY_APP_PACKAGE_AUTHORITY */)
	    {
	      /* Filter out all SIDs not referring to an App Package, for
	         instance, Capability SIDs (S-1-15-3-...) */
	      如果 (sid_sub_auth (sid, 0) != SECURITY_APP_PACKAGE_BASE_RID)
		返回 NULL;
	      uid = 0x10000 + 0x100 * sid_id_auth (sid)
		    + 0x10 * SECURITY_APP_PACKAGE_BASE_RID
		    + (sid_sub_auth_rid (sid) & 0xf);
	    }
	  否则 如果 (sid_id_auth (sid) != 5 /* SECURITY_NT_AUTHORITY */)
	    uid = 0x10000 + 0x100 * sid_id_auth (sid)
		  + (sid_sub_auth_rid (sid) & 0xff);
	  否则 如果 (sid_sub_auth (sid, 0) < SECURITY_PACKAGE_BASE_RID
		   || sid_sub_auth (sid, 0) > SECURITY_MAX_BASE_RID)
	    uid = sid_sub_auth_rid (sid) & 0x7ff;
	  否则
	    {
	      uid = 0x1000 * sid_sub_auth (sid, 0)
		    + (sid_sub_auth_rid (sid) & 0xffff);
	    }
#endif
	  /* Special case for "NULL SID", S-1-0-0 and "Everyone", S-1-1-0.
	     Never return "NULL SID" or Everyone as user or group. */
	  如果 (uid == 0x10000 || uid == 0x10100)
	    返回 NULL;
	  中断;
	情况 SidTypeLogonSession:
	  /* Starting with Windows 10, LookupAccountSid/Name return valid
	     info for the login session with new SID_NAME_USE value
	     SidTypeLogonSession.  To return the same info as on
	     pre-Windows 10, we have to handle this type explicitely here
	     now and convert the name to "CurrentSession". */
	  get_logon_sid ();
	  如果 (PSID (logon_sid) == NO_SID)
	    返回 NULL;
	  如果 (RtlEqualSid (sid, logon_sid))
	    {
	      uid = 0xfff;
	      wcpcpy (name = namebuf, L"CurrentSession");
	    }
	  否则
	    {
	      uid = 0xffe;
	      wcpcpy (name = namebuf, L"OtherSession");
	    }
	  中断;
	情况 SidTypeLabel:
	  uid = 0x60000 + sid_sub_auth_rid (sid);
	  中断;
	默认:
	  返回 NULL;
	}
    }
  否则 如果 (sid_id_auth (sid) == 0 && sid_sub_auth (sid, 0) == 0xfffe)
    {
      /* Special case "nobody" for reproducible construction of a
	 nobody SID for WinFsp and similar services.  We use the
	 value 65534 which is -2 with 16 bit uid/gids. */
      uid = gid = 0xfffe;
      wcpcpy (dom, L"no");
      wcpcpy (name = namebuf, L"body");
      fully_qualified_name = 真;
      acc_type = SidTypeUnknown;
    }
  否则 如果 (sid_id_auth (sid) == 5 /* SECURITY_NT_AUTHORITY */
	   && sid_sub_auth (sid, 0) == SECURITY_APPPOOL_ID_BASE_RID)
    {
      /* Special IIS APPPOOL group SID which can't be resolved by
         LookupAccountSid (ERROR_NONE_MAPPED).  This is only allowed
	 as group entry, not as passwd entry. */
      如果 (is_passwd ())
	返回 NULL;
      uid = gid = 0x1003;
      wcpcpy (dom, L"IIS APPPOOL");
      wcpcpy (name = namebuf, L"Group");
      fully_qualified_name = 真;
      acc_type = SidTypeUnknown;
    }
  否则 如果 (sid_id_auth (sid) == 5 /* SECURITY_NT_AUTHORITY */
	   && sid_sub_auth (sid, 0) == SECURITY_LOGON_IDS_RID)
    {
      /* Logon ID. Mine or other? */
      get_logon_sid ();
      如果 (PSID (logon_sid) == NO_SID)
	返回 NULL;
      如果 (RtlEqualSid (sid, logon_sid))
	{
	  uid = 0xfff;
	  wcpcpy (name = namebuf, L"CurrentSession");
	}
      否则
	{
	  uid = 0xffe;
	  wcpcpy (name = namebuf, L"OtherSession");
	}
      acc_type = SidTypeUnknown;
    }
  否则 如果 (sid_id_auth (sid) == 12 /* AzureAD ID */
	   && sid_sub_auth (sid, 0) == 1 /* Azure ID base RID */)
    {
      /* Special AzureAD group SID which can't be resolved by
         LookupAccountSid (ERROR_NONE_MAPPED).  This is only allowed
	 as group entry, not as passwd entry. */
      如果 (is_passwd ())
	返回 NULL;
      uid = gid = 0x1001;
      wcpcpy (dom, L"AzureAD");
      wcpcpy (name = namebuf, L"Group");
      fully_qualified_name = 真;
      acc_type = SidTypeUnknown;
    }
  否则 如果 (sid_id_auth (sid) == 15 /* SECURITY_APP_PACKAGE_AUTHORITY */
	   && sid_sub_auth (sid, 0) == SECURITY_CAPABILITY_BASE_RID)
    /* Filter out Capability SIDs */
    返回 NULL;
  否则 如果 (sid_id_auth (sid) == 22)
    {
      /* Samba UNIX Users/Groups

         This *might* collide with a posix_offset of some trusted domain.
         It's just very unlikely. */
      uid = MAP_UNIX_TO_CYGWIN_ID (sid_sub_auth_rid (sid));
      /* Unfortunately we have no access to the file server from here,
	 so we can't generate correct user names. */
      p = wcpcpy (dom, L"Unix_");
      wcpcpy (p, sid_sub_auth (sid, 0) == 1 ? L"User" : L"Group");
      __small_swprintf (name = namebuf, L"%d", uid & UNIX_POSIX_MASK);
      fully_qualified_name = 真;
      acc_type = SidTypeUnknown;
    }
  否则
    {
      如果 (cygheap->dom.member_machine ()
	  && sid_id_auth (sid) == 5 /* SECURITY_NT_AUTHORITY */
	  && sid_sub_auth (sid, 0) == SECURITY_NT_NON_UNIQUE)
	{
	  /* Check if we know the domain.  If so, create a passwd/group
	     entry with domain prefix and RID as username. */
	  PDS_DOMAIN_TRUSTSW td = NULL;

	  sid_sub_auth_count (sid) = sid_sub_auth_count (sid) - 1;
	  如果 (RtlEqualSid (sid, cygheap->dom.primary_sid ()))
	    {
	      domain = cygheap->dom.primary_flat_name ();
	      posix_offset = PRIMARY_POSIX_OFFSET;
	    }
	  否则
	    循环 (ULONG idx = 0; (td = cygheap->dom.trusted_domain (idx)); ++idx)
	      如果 (td->DomainSid && RtlEqualSid (sid, td->DomainSid))
		{
		  domain = td->NetbiosDomainName;
		  posix_offset = fetch_posix_offset (td, &loc_ldap);
		  中断;
		}
	  sid_sub_auth_count (sid) = sid_sub_auth_count (sid) + 1;
	}
      如果 (domain)
	{
	  wcscpy (dom, domain);
	  __small_swprintf (name = namebuf, L"%W(%u)",
			    is_group () ? L"Group" : L"User",
			    sid_sub_auth_rid (sid));
	  uid = posix_offset + sid_sub_auth_rid (sid);
	}
      否则
	{
	  wcpcpy (dom, L"Unknown");
	  wcpcpy (name = namebuf, is_group () ? L"Group" : L"User");
	}
      fully_qualified_name = 真;
      acc_type = SidTypeUnknown;
    }

  tmp_pathbuf tp;
  字符 *linebuf = tp.c_get ();
  字符 *line = NULL;

  WCHAR posix_name[UNLEN + 1 + DNLEN + 1];
  p = posix_name;
  如果 (gid == ILLEGAL_GID)
    gid = uid;
  如果 (fully_qualified_name)
    p = wcpcpy (wcpcpy (p, dom), NSS_SEPARATOR_STRING);
  wcpcpy (p, name);

  如果 (is_group ())
    __small_sprintf (linebuf, "%W:%s:%u:",
		     posix_name, sid.string ((字符 *) sidstr), uid);
  /* For non-users, create a passwd entry which doesn't allow interactive
     logon.  Unless it's the SYSTEM account.  This conveniently allows to
     logon interactively as SYSTEM for debugging purposes. */
  否则 如果 (acc_type != SidTypeUser && sid != well_known_system_sid)
    __small_sprintf (linebuf, "%W:*:%u:%u:U-%W\\%W,%s:/:/sbin/nologin",
		     posix_name, uid, gid,
		     dom, name,
		     sid.string ((字符 *) sidstr));
  否则
    __small_sprintf (linebuf, "%W:*:%u:%u:%s%sU-%W\\%W,%s:%s%W:%s",
		     posix_name, uid, gid,
		     gecos ?: "", gecos ? "," : "",
		     dom, name,
		     sid.string ((字符 *) sidstr),
		     home ?: "/home/", home ? L"" : name,
		     shell ?: "/usr/bin/bash");
  如果 (gecos)
    free (gecos);
  如果 (home)
    free (home);
  如果 (shell)
    free (shell);
  line = cstrdup (linebuf);
  debug_printf ("line: <%s>", line);
  返回 line;
}

client_request_pwdgrp::client_request_pwdgrp (fetch_user_arg_t &arg, 布尔类型 group)
  : client_request (CYGSERVER_REQUEST_PWDGRP, &_parameters, 大小 (_parameters))
{
  size_t len = 0;
  字符 *p;

  _parameters.in.group = group;
  _parameters.in.type = arg.type;
  开关 (arg.type)
    {
    情况 SID_arg:
      RtlCopySid (大小 (DBGSID), (PSID) &_parameters.in.arg.sid, *arg.sid);
      len = RtlLengthSid (*arg.sid);
      中断;
    情况 NAME_arg:
      p = stpcpy (_parameters.in.arg.name, arg.name);
      len = p - _parameters.in.arg.name + 1;
      中断;
    情况 ID_arg:
      _parameters.in.arg.id = arg.id;
      len = 大小 (uint32_t);
      中断;
    默认:
      api_fatal ("Fetching account info from cygserver with wrong arg.type "
		 "%d", arg.type);
    }
  msglen (__builtin_offsetof (结构体 _pwdgrp_param_t::_pwdgrp_in_t, arg) + len);
}

字符 *
pwdgrp::fetch_account_from_cygserver (fetch_user_arg_t &arg)
{
  client_request_pwdgrp request (arg, is_group ());
  如果 (request.make_request () == -1 || request.error_code ())
    {
      /* Cygserver not running?  Don't try again.  This will automatically
	 avoid an endless loop in cygserver itself. */
      如果 (request.error_code () == ENOSYS)
	cygheap->pg.nss_disable_cygserver_caching ();
      返回 NULL;
    }
  如果 (!request.line ())
    返回 NULL;
  返回 cstrdup (request.line ());
}

空 *
pwdgrp::add_account_from_cygserver (cygpsid &sid)
{
  /* No, Everyone is no group in terms of POSIX. */
  如果 (sid_id_auth (sid) == 1 /* SECURITY_WORLD_SID_AUTHORITY */
      && sid_sub_auth (sid, 0) == SECURITY_WORLD_RID)
    返回 NULL;
  fetch_user_arg_t arg;
  arg.type = SID_arg;
  arg.sid = &sid;
  字符 *line = fetch_account_from_cygserver (arg);
  返回 add_account_post_fetch (line, 真);
}

空 *
pwdgrp::add_account_from_cygserver (常量 字符 *name)
{
  fetch_user_arg_t arg;
  arg.type = NAME_arg;
  arg.name = name;
  字符 *line = fetch_account_from_cygserver (arg);
  返回 add_account_post_fetch (line, 真);
}

空 *
pwdgrp::add_account_from_cygserver (uint32_t id)
{
  fetch_user_arg_t arg;
  arg.type = ID_arg;
  arg.id = id;
  字符 *line = fetch_account_from_cygserver (arg);
  返回 add_account_post_fetch (line, 真);
}
