/* passwd.cc: getpwnam () and friends

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include <lm.h>
#include <stdlib.h>
#include <stdio.h>
#include "cygerrno.h"
#include "security.h"
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "pinfo.h"
#include "cygheap.h"
#include "shared_info.h"
#include "miscfuncs.h"
#include "ldap.h"
#include "tls_pbuf.h"

/* Parse /etc/passwd line into passwd structure. */
布尔类型
pwdgrp::parse_passwd ()
{
  pg_pwd &res = passwd ()[curr_lines];
  res.p.pw_name = next_str (':');
  res.p.pw_passwd = next_str (':');
  如果 (!next_num (res.p.pw_uid))
    返回 假;
  如果 (!next_num (res.p.pw_gid))
    返回 假;
  res.p.pw_comment = NULL;
  res.p.pw_gecos = next_str (':');
  res.p.pw_dir =  next_str (':');
  res.p.pw_shell = next_str (':');
  cygsid csid;
  如果 (csid.getfrompw_gecos (&res.p))
    RtlCopySid (SECURITY_MAX_SID_SIZE, res.sid, csid);
  /* lptr points to the \0 after pw_shell.  Increment by one to get the correct
     required buffer len in getpw_cp. */
  res.len = lptr - res.p.pw_name + 1;
  返回 真;
}

空
pwdgrp::init_pwd ()
{
  pwdgrp_buf_elem_size = 大小 (pg_pwd);
  parse = &pwdgrp::parse_passwd;
}

结构体 passwd *
pwdgrp::find_user (cygpsid &sid)
{
  循环 (ULONG i = 0; i < curr_lines; i++)
    如果 (sid == passwd ()[i].sid)
      返回 &passwd ()[i].p;
  返回 NULL;
}

结构体 passwd *
pwdgrp::find_user (常量 字符 *name)
{
  循环 (ULONG i = 0; i < curr_lines; i++)
    /* on Windows NT user names are case-insensitive */
    如果 (strcasematch (name, passwd ()[i].p.pw_name))
      返回 &passwd ()[i].p;
  返回 NULL;
}

结构体 passwd *
pwdgrp::find_user (uid_t uid)
{
  循环 (ULONG i = 0; i < curr_lines; i++)
    如果 (uid == passwd ()[i].p.pw_uid)
      返回 &passwd ()[i].p;
  返回 NULL;
}

结构体 passwd *
internal_getpwsid (cygpsid &sid, cyg_ldap *pldap)
{
  结构体 passwd *ret;

  cygheap->pg.nss_init ();
  /* Check caches first. */
  如果 (cygheap->pg.nss_cygserver_caching ()
      && (ret = cygheap->pg.pwd_cache.cygserver.find_user (sid)))
    返回 ret;
  如果 (cygheap->pg.nss_pwd_files ()
      && (ret = cygheap->pg.pwd_cache.file.find_user (sid)))
    返回 ret;
  如果 (cygheap->pg.nss_pwd_db ()
      && (ret = cygheap->pg.pwd_cache.win.find_user (sid)))
    返回 ret;
  /* Ask sources afterwards. */
  如果 (cygheap->pg.nss_cygserver_caching ()
      && (ret = cygheap->pg.pwd_cache.cygserver.add_user_from_cygserver (sid)))
    返回 ret;
  如果 (cygheap->pg.nss_pwd_files ())
    {
      cygheap->pg.pwd_cache.file.check_file ();
      如果 ((ret = cygheap->pg.pwd_cache.file.add_user_from_file (sid)))
	返回 ret;
    }
  如果 (cygheap->pg.nss_pwd_db ())
    返回 cygheap->pg.pwd_cache.win.add_user_from_windows (sid, pldap);
  返回 NULL;
}

/* This function gets only called from mkpasswd via rywin_internal. */
结构体 passwd *
internal_getpwsid_from_db (cygpsid &sid)
{
  cygheap->pg.nss_init ();
  返回 cygheap->pg.pwd_cache.win.add_user_from_windows (sid);
}

结构体 passwd *
internal_getpwnam (常量 字符 *name, cyg_ldap *pldap)
{
  结构体 passwd *ret;

  cygheap->pg.nss_init ();
  /* Check caches first. */
  如果 (cygheap->pg.nss_cygserver_caching ()
      && (ret = cygheap->pg.pwd_cache.cygserver.find_user (name)))
    返回 ret;
  如果 (cygheap->pg.nss_pwd_files ()
      && (ret = cygheap->pg.pwd_cache.file.find_user (name)))
    返回 ret;
  如果 (cygheap->pg.nss_pwd_db ()
      && (ret = cygheap->pg.pwd_cache.win.find_user (name)))
    返回 ret;
  /* Ask sources afterwards. */
  如果 (cygheap->pg.nss_cygserver_caching ()
      && (ret = cygheap->pg.pwd_cache.cygserver.add_user_from_cygserver (name)))
    返回 ret;
  如果 (cygheap->pg.nss_pwd_files ())
    {
      cygheap->pg.pwd_cache.file.check_file ();
      如果 ((ret = cygheap->pg.pwd_cache.file.add_user_from_file (name)))
	返回 ret;
    }
  如果 (cygheap->pg.nss_pwd_db ())
    返回 cygheap->pg.pwd_cache.win.add_user_from_windows (name, pldap);
  返回 NULL;
}

结构体 passwd *
internal_getpwuid (uid_t uid, cyg_ldap *pldap)
{
  结构体 passwd *ret;

  cygheap->pg.nss_init ();
  /* Check caches first. */
  如果 (cygheap->pg.nss_cygserver_caching ()
      && (ret = cygheap->pg.pwd_cache.cygserver.find_user (uid)))
    返回 ret;
  如果 (cygheap->pg.nss_pwd_files ()
      && (ret = cygheap->pg.pwd_cache.file.find_user (uid)))
    返回 ret;
  如果 (cygheap->pg.nss_pwd_db ()
      && (ret = cygheap->pg.pwd_cache.win.find_user (uid)))
    返回 ret;
  /* Ask sources afterwards. */
  如果 (cygheap->pg.nss_cygserver_caching ()
      && (ret = cygheap->pg.pwd_cache.cygserver.add_user_from_cygserver (uid)))
    返回 ret;
  如果 (cygheap->pg.nss_pwd_files ())
    {
      cygheap->pg.pwd_cache.file.check_file ();
      如果 ((ret = cygheap->pg.pwd_cache.file.add_user_from_file (uid)))
	返回 ret;
    }
  如果 (cygheap->pg.nss_pwd_db () || uid == ILLEGAL_UID)
    返回 cygheap->pg.pwd_cache.win.add_user_from_windows (uid, pldap);
  返回 NULL;
}

/* getpwuid/getpwnam are not reentrant. */
静态 结构体 {
  结构体 passwd p;
  字符 *buf;
  size_t bufsiz;
} app_pw;

静态 结构体 passwd *
getpw_cp (结构体 passwd *temppw)
{
  如果 (!temppw)
    返回 NULL;
  pg_pwd *pw = (pg_pwd *) temppw;
  如果 (app_pw.bufsiz < pw->len)
    {
      字符 *newbuf = (字符 *) realloc (app_pw.buf, pw->len);
      如果 (!newbuf)
	{
	  set_errno (ENOMEM);
	  返回 NULL;
	}
      app_pw.buf = newbuf;
      app_pw.bufsiz = pw->len;
    }
  memcpy (app_pw.buf, pw->p.pw_name, pw->len);
  memcpy (&app_pw.p, &pw->p, 大小 pw->p);
  ptrdiff_t diff = app_pw.buf - pw->p.pw_name;
  app_pw.p.pw_name += diff;
  app_pw.p.pw_passwd += diff;
  app_pw.p.pw_gecos += diff;
  app_pw.p.pw_dir += diff;
  app_pw.p.pw_shell += diff;
  返回 &app_pw.p;
}

外部 "C" 结构体 passwd *
getpwuid (uid_t uid)
{
  结构体 passwd *temppw = internal_getpwuid (uid);
  pthread_testcancel ();
  返回 getpw_cp (temppw);
}

外部 "C" 整数
getpwuid_r (uid_t uid, 结构体 passwd *pwd, 字符 *buffer, size_t bufsize, 结构体 passwd **result)
{
  *result = NULL;

  如果 (!pwd || !buffer)
    返回 ERANGE;

  结构体 passwd *temppw = internal_getpwuid (uid);
  pthread_testcancel ();
  如果 (!temppw)
    返回 0;

  /* check needed buffer size. */
  size_t needsize = strlen (temppw->pw_name) + strlen (temppw->pw_passwd)
		    + strlen (temppw->pw_gecos) + strlen (temppw->pw_dir)
		    + strlen (temppw->pw_shell) + 5;
  如果 (needsize > bufsize)
    返回 ERANGE;

  /* make a copy of temppw */
  *result = pwd;
  pwd->pw_uid = temppw->pw_uid;
  pwd->pw_gid = temppw->pw_gid;
  buffer = stpcpy (pwd->pw_name = buffer, temppw->pw_name);
  buffer = stpcpy (pwd->pw_passwd = buffer + 1, temppw->pw_passwd);
  buffer = stpcpy (pwd->pw_gecos = buffer + 1, temppw->pw_gecos);
  buffer = stpcpy (pwd->pw_dir = buffer + 1, temppw->pw_dir);
  stpcpy (pwd->pw_shell = buffer + 1, temppw->pw_shell);
  pwd->pw_comment = NULL;
  返回 0;
}

外部 "C" 结构体 passwd *
getpwnam (常量 字符 *name)
{
  结构体 passwd *temppw = internal_getpwnam (name);
  pthread_testcancel ();
  返回 getpw_cp (temppw);
}


/* the max size buffer we can expect to
 * use is returned via sysconf with _SC_GETPW_R_SIZE_MAX.
 * This may need updating! - Rob Collins April 2001.
 */
外部 "C" 整数
getpwnam_r (常量 字符 *nam, 结构体 passwd *pwd, 字符 *buffer, size_t bufsize, 结构体 passwd **result)
{
  *result = NULL;

  如果 (!pwd || !buffer || !nam)
    返回 ERANGE;

  结构体 passwd *temppw = internal_getpwnam (nam);
  pthread_testcancel ();

  如果 (!temppw)
    返回 0;

  /* check needed buffer size. */
  size_t needsize = strlen (temppw->pw_name) + strlen (temppw->pw_passwd)
		    + strlen (temppw->pw_gecos) + strlen (temppw->pw_dir)
		    + strlen (temppw->pw_shell) + 5;
  如果 (needsize > bufsize)
    返回 ERANGE;

  /* make a copy of temppw */
  *result = pwd;
  pwd->pw_uid = temppw->pw_uid;
  pwd->pw_gid = temppw->pw_gid;
  buffer = stpcpy (pwd->pw_name = buffer, temppw->pw_name);
  buffer = stpcpy (pwd->pw_passwd = buffer + 1, temppw->pw_passwd);
  buffer = stpcpy (pwd->pw_gecos = buffer + 1, temppw->pw_gecos);
  buffer = stpcpy (pwd->pw_dir = buffer + 1, temppw->pw_dir);
  stpcpy (pwd->pw_shell = buffer + 1, temppw->pw_shell);
  pwd->pw_comment = NULL;
  返回 0;
}

/* getpwent functions are not reentrant. */
静态 pw_ent pwent;

空
pg_ent::clear_cache ()
{
  如果 (pg.curr_lines)
    {
      如果 (state > from_file)
	cfree (group ? grp.g.gr_name : pwd.p.pw_name);
      pg.curr_lines = 0;
    }
}

空
pg_ent::setent (布尔类型 _group, 整数 _enums, PCWSTR _enum_tdoms)
{
  cygheap->dom.init ();
  endent (_group);
  如果 (!_enums && !_enum_tdoms)
    {
      /* This is the default, when called from the usual setpwent/setgrent
         functions. */
      enums = cygheap->pg.nss_db_enums ();
      enum_tdoms = cygheap->pg.nss_db_enum_tdoms ();
      如果 (_group)
	{
	  from_files = cygheap->pg.nss_grp_files ();
	  from_db = cygheap->pg.nss_grp_db ();
	}
      否则
	{
	  from_files = cygheap->pg.nss_pwd_files ();
	  from_db = cygheap->pg.nss_pwd_db ();
	}
    }
  否则
    {
      /* This case is when called from mkpasswd/mkgroup via rywin_internal. */
      enums = _enums;
      enum_tdoms = _enum_tdoms;
      from_files = 假;
      from_db = 真;
    }
  state = from_cache;
}

空 *
pg_ent::getent (空)
{
  空 *entry;

  开关 (state)
    {
    情况 rewound:
      state = from_cache;
      fallthrough;
    情况 from_cache:
      如果 (nss_db_enum_caches ()
	  && (entry = enumerate_caches ()))
	返回 entry;
      state = from_file;
      fallthrough;
    情况 from_file:
      如果 (from_files
	  && nss_db_enum_files ()
	  && (entry = enumerate_file ()))
	返回 entry;
      state = from_builtin;
      fallthrough;
    情况 from_builtin:
      如果 (from_db
	  && nss_db_enum_builtin ()
	  && (entry = enumerate_builtin ()))
	返回 entry;
      state = from_local;
      fallthrough;
    情况 from_local:
      如果 (from_db
	  && nss_db_enum_local ()
	  /* Domain controller?  If so, sam and ad are one and the same
	     and "local ad" would list all domain accounts twice without
	     this test. */
	  && (cygheap->dom.account_flat_name ()[0] != L'@'
	      || !nss_db_enum_primary ())
	  && (entry = enumerate_local ()))
	返回 entry;
      state = from_sam;
      fallthrough;
    情况 from_sam:
      如果 (from_db
	  && nss_db_enum_local ()
	  /* Domain controller?  If so, sam and ad are one and the same
	     and "local ad" would list all domain accounts twice without
	     this test. */
	  && (cygheap->dom.account_flat_name ()[0] != L'@'
	      || !nss_db_enum_primary ())
	  && (entry = enumerate_sam ()))
	返回 entry;
      state = from_ad;
      fallthrough;
    情况 from_ad:
      如果 (cygheap->dom.member_machine ()
	  && from_db
	  && (entry = enumerate_ad ()))
	返回 entry;
      state = finished;
      fallthrough;
    情况 finished:
      中断;
    }
  返回 NULL;
}

空
pg_ent::endent (布尔类型 _group)
{
  如果 (buf)
    {
      如果 (state == from_file)
	free (buf);
      否则 如果 (state == from_local || state == from_sam)
	NetApiBufferFree (buf);
      buf = NULL;
    }
  如果 (!pg.curr_lines)
    {
      如果 ((group = _group))
	{
	  pg.init_grp ();
	  pg.pwdgrp_buf = (空 *) &grp;
	}
      否则
	{
	  pg.init_pwd ();
	  pg.pwdgrp_buf = (空 *) &pwd;
	}
      pg.max_lines = 1;
    }
  否则
    clear_cache ();
  cldap.close ();
  rl.close ();
  cnt = max = resume = 0;
  enums = 0;
  enum_tdoms = NULL;
  state = rewound;
}

空 *
pg_ent::enumerate_file ()
{
  空 *entry;

  如果 (!cnt)
    {
      pwdgrp &prf = group ? cygheap->pg.grp_cache.file
			  : cygheap->pg.pwd_cache.file;
      如果 (prf.check_file ())
	{
	  如果 (!buf)
	    buf = (字符 *) malloc (NT_MAX_PATH);
	  如果 (buf
	      && !rl.init (prf.file_attr (), buf, NT_MAX_PATH))
	    {
	      free (buf);
	      buf = NULL;
	    }
	}
    }
  ++cnt;
  如果 ((entry = pg.add_account_post_fetch (rl.gets (), 假)))
    返回 entry;
  rl.close ();
  free (buf);
  buf = NULL;
  cnt = max = resume = 0;
  返回 NULL;
}

空 *
pg_ent::enumerate_builtin ()
{
  静态 cygpsid *pwd_builtins[] = {
    &well_known_system_sid,
    &well_known_local_service_sid,
    &well_known_network_service_sid,
    &well_known_admins_sid,
    &trusted_installer_sid,
    NULL
  };
  静态 cygpsid *grp_builtins[] = {
    &well_known_system_sid,
    &trusted_installer_sid,
    NULL
  };

  cygpsid **builtins = group ? grp_builtins : pwd_builtins;
  如果 (!builtins[cnt])
    {
      cnt = max = resume = 0;
      返回 NULL;
    }
  cygsid sid (*builtins[cnt++]);
  fetch_user_arg_t arg;
  arg.type = SID_arg;
  arg.sid = &sid;
  字符 *line = pg.fetch_account_from_windows (arg);
  返回 pg.add_account_post_fetch (line, 假);
}

空 *
pg_ent::enumerate_sam ()
{
  当 (真)
    {
      如果 (!cnt)
	{
	  DWORD total;
	  NET_API_STATUS ret;

	  如果 (buf)
	    {
	      NetApiBufferFree (buf);
	      buf = NULL;
	    }
	  如果 (resume == ULONG_MAX)
	    ret = ERROR_NO_MORE_ITEMS;
	  否则 如果 (group)
	    ret = NetGroupEnum (NULL, 2, (PBYTE *) &buf, MAX_PREFERRED_LENGTH,
				&max, &total, &resume);
	  否则
	    ret = NetUserEnum (NULL, 20, FILTER_NORMAL_ACCOUNT, (PBYTE *) &buf,
			       MAX_PREFERRED_LENGTH, &max, &total,
			       (PDWORD) &resume);
	  如果 (ret == NERR_Success)
	    resume = ULONG_MAX;
	  否则 如果 (ret != ERROR_MORE_DATA)
	    {
	      cnt = max = resume = 0;
	      返回 NULL;
	    }
	}
      当 (cnt < max)
	{
	  cygsid sid (cygheap->dom.account_sid ());
	  sid_sub_auth (sid, sid_sub_auth_count (sid)) =
	    group ? ((PGROUP_INFO_2) buf)[cnt].grpi2_group_id
		  : ((PUSER_INFO_20) buf)[cnt].usri20_user_id;
	  ++cnt;
	  ++sid_sub_auth_count (sid);
	  fetch_user_arg_t arg;
	  arg.type = SID_arg;
	  arg.sid = &sid;
	  字符 *line = pg.fetch_account_from_windows (arg);
	  如果 (line)
	    返回 pg.add_account_post_fetch (line, 假);
	}
      cnt = 0;
    }
}

空 *
pg_ent::enumerate_ad ()
{
  当 (真)
    {
      如果 (!cnt)
	{
	  PDS_DOMAIN_TRUSTSW td;

	  如果 (!resume)
	    {
	      ++resume;
	      如果 (!nss_db_enum_primary ()
		  || cldap.enumerate_ad_accounts (NULL, group) != NO_ERROR)
		继续;
	      RtlInitUnicodeString (&dom, cygheap->dom.primary_flat_name ());
	    }
	  否则 如果 ((td = cygheap->dom.trusted_domain (resume - 1)))
	    {
	      ++resume;
	      /* Ignore primary domain in list of trusted domains only if all
		 trusted domains are enumerated anyway.  This handles an
		 annoying backward compatibility problem in mkpasswd/mkgroup.
		 Without this test, `mkpasswd -d PRIMARY_DOMAIN' wouldn't
		 work as expected. */
	      如果 (((enums & ENUM_TDOMS_ALL) && td->Flags & DS_DOMAIN_PRIMARY)
		  || !td->DomainSid
		  || (!nss_db_enum_tdom (td->NetbiosDomainName)
		      && !nss_db_enum_tdom (td->DnsDomainName))
		      || cldap.enumerate_ad_accounts (td->DnsDomainName, group)
			 != NO_ERROR)
		继续;
	      RtlInitUnicodeString (&dom, td->NetbiosDomainName);
	    }
	  否则
	    {
	      cldap.close ();
	      返回 NULL;
	    }
	}
      ++cnt;
      cygsid sid;
      整数 ret = cldap.next_account (sid);
      如果 (ret == NO_ERROR)
	{
	  fetch_acc_t full;
	  fetch_user_arg_t arg;
	  UNICODE_STRING name;

	  arg.type = FULL_acc_arg;
	  arg.full_acc = &full;
	  full.sid = sid;
	  RtlInitUnicodeString (&name,
				cldap.get_string_attribute (L"sAMAccountName"));
	  full.name = &name;
	  full.dom = &dom;
	  如果 (sid_sub_auth (sid, 0) == SECURITY_BUILTIN_DOMAIN_RID)
	    full.acc_type = SidTypeAlias;
	  否则
	    full.acc_type = group ? SidTypeGroup : SidTypeUser;
	  字符 *line = pg.fetch_account_from_windows (arg, 假, &cldap);
	  如果 (line)
	    返回 pg.add_account_post_fetch (line, 假);
	  ret = EIO;
	}
      如果 (ret != ENMFILE)
	{
	  cldap.close ();
	  set_errno (ret);
	  返回 NULL;
	}
      cnt = 0;
    }
}

空 *
pw_ent::enumerate_caches ()
{
  开关 (max)
    {
    情况 0:
      如果 (cygheap->pg.nss_cygserver_caching ())
	{
	  pwdgrp &prc = cygheap->pg.pwd_cache.cygserver;
	  如果 (cnt < prc.cached_users ())
	    返回 &prc.passwd ()[cnt++].p;
	}
      cnt = 0;
      max = 1;
      fallthrough;
    情况 1:
      如果 (from_files)
	{
	  pwdgrp &prf = cygheap->pg.pwd_cache.file;
	  prf.check_file ();
	  如果 (cnt < prf.cached_users ())
	    返回 &prf.passwd ()[cnt++].p;
	}
      cnt = 0;
      max = 2;
      fallthrough;
    默认:
      如果 (from_db)
	{
	  pwdgrp &prw = cygheap->pg.pwd_cache.win;
	  如果 (cnt < prw.cached_users ())
	    返回 &prw.passwd ()[cnt++].p;
	}
      中断;
    }
  cnt = max = 0;
  返回 NULL;
}

空 *
pw_ent::enumerate_local ()
{
  返回 NULL;
}

结构体 passwd *
pw_ent::getpwent (空)
{
  如果 (state == rewound)
    setent (假);
  否则
    clear_cache ();
  返回 (结构体 passwd *) getent ();
}

外部 "C" 空
setpwent ()
{
  pwent.setpwent ();
}

外部 "C" 结构体 passwd *
getpwent (空)
{
  返回 pwent.getpwent ();
}

外部 "C" 空
endpwent (空)
{
  pwent.endpwent ();
}

/* *_filtered functions are called from mkpasswd */
空 *
setpwent_filtered (整数 enums, PCWSTR enum_tdoms)
{
  pw_ent *pw = 新建 pw_ent;
  如果 (pw)
    pw->setpwent (enums, enum_tdoms);
  返回 (空 *) pw;
}

空 *
getpwent_filtered (空 *pw)
{
  返回 (空 *) ((pw_ent *) pw)->getpwent ();
}

空
endpwent_filtered (空 *pw)
{
  ((pw_ent *) pw)->endpwent ();
}

外部 "C" 整数
setpassent (整数)
{
  返回 0;
}

静态 空
_getpass_close_fd (空 *arg)
{
  如果 (arg)
    fclose ((FILE *) arg);
}

外部 "C" 字符 *
getpass (常量 字符 * prompt)
{
  字符 *pass = _my_tls.locals.pass;
  结构体 termios ti, newti;
  布尔类型 tc_set = 假;

  /* Try to use controlling tty in the first place.  Use stdin and stderr
     only as fallback. */
  FILE *in = stdin, *err = stderr;
  FILE *tty = fopen ("/dev/tty", "w+b");
  pthread_cleanup_push  (_getpass_close_fd, tty);
  如果 (tty)
    {
      /* Set close-on-exec for obvious reasons. */
      fcntl (fileno (tty), F_SETFD, fcntl (fileno (tty), F_GETFD) | FD_CLOEXEC);
      in = err = tty;
    }

  /* Make sure to notice if stdin is closed. */
  如果 (fileno (in) >= 0)
    {
      flockfile (in);
      /* Change tty attributes if possible. */
      如果 (!tcgetattr (fileno (in), &ti))
	{
	  newti = ti;
	  newti.c_lflag &= ~(ECHO | ISIG); /* No echo, no signal handling. */
	  如果 (!tcsetattr (fileno (in), TCSANOW, &newti))
	    tc_set = 真;
	}
      fputs (prompt, err);
      fflush (err);
      fgets (pass, _PASSWORD_LEN, in);
      fprintf (err, "\n");
      如果 (tc_set)
	tcsetattr (fileno (in), TCSANOW, &ti);
      funlockfile (in);
      字符 *crlf = strpbrk (pass, "\r\n");
      如果 (crlf)
	*crlf = '\0';
    }
  pthread_cleanup_pop (1);
  返回 pass;
}
