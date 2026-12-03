/* grp.cc

   Original stubs by Jason Molenda of Cygnus Support, crash@cygnus.com
   First implementation by Gunther Ebert, gunther.ebert@ixos-leipzig.de

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include <lm.h>
#include <ntsecapi.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "cygerrno.h"
#include "pinfo.h"
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#include "ntdll.h"
#include "miscfuncs.h"
#include "ldap.h"
#include "tls_pbuf.h"

静态 字符 * NO_COPY_RO null_ptr;

布尔类型
pwdgrp::parse_group ()
{
  pg_grp &grp = group ()[curr_lines];
  grp.g.gr_name = next_str (':');
  如果 (!*grp.g.gr_name)
    返回 假;
  grp.g.gr_passwd = next_str (':');
  /* Note that lptr points to the first byte of the gr_gid field.
     We deliberately ignore the gr_gid and gr_mem entries when copying
     the buffer content since they are not referenced anymore. */
  grp.len = lptr - grp.g.gr_name;
  如果 (!next_num (grp.g.gr_gid))
    返回 假;
  /* Don't generate gr_mem entries. */
  grp.g.gr_mem = &null_ptr;
  cygsid csid;
  如果 (csid.getfromgr_passwd (&grp.g))
    RtlCopySid (SECURITY_MAX_SID_SIZE, grp.sid, csid);
  返回 真;
}

muto NO_COPY pwdgrp::pglock;

空
pwdgrp::init_grp ()
{
  pwdgrp_buf_elem_size = 大小 (pg_grp);
  parse = &pwdgrp::parse_group;
}

结构体 group *
pwdgrp::find_group (cygpsid &sid)
{
  循环 (ULONG i = 0; i < curr_lines; i++)
    如果 (sid == group ()[i].sid)
      返回 &group ()[i].g;
  返回 NULL;
}

结构体 group *
pwdgrp::find_group (常量 字符 *name)
{
  循环 (ULONG i = 0; i < curr_lines; i++)
    如果 (strcasematch (group ()[i].g.gr_name, name))
      返回 &group ()[i].g;
  返回 NULL;
}

结构体 group *
pwdgrp::find_group (gid_t gid)
{
  循环 (ULONG i = 0; i < curr_lines; i++)
    如果 (gid == group ()[i].g.gr_gid)
      返回 &group ()[i].g;
  返回 NULL;
}

结构体 group *
internal_getgrsid (cygpsid &sid, cyg_ldap *pldap)
{
  结构体 group *ret;

  cygheap->pg.nss_init ();
  /* Check caches first. */
  如果 (cygheap->pg.nss_cygserver_caching ()
      && (ret = cygheap->pg.grp_cache.cygserver.find_group (sid)))
    返回 ret;
  如果 (cygheap->pg.nss_grp_files ()
      && (ret = cygheap->pg.grp_cache.file.find_group (sid)))
    返回 ret;
  如果 (cygheap->pg.nss_grp_db ()
      && (ret = cygheap->pg.grp_cache.win.find_group (sid)))
    返回 ret;
  /* Ask sources afterwards. */
  如果 (cygheap->pg.nss_cygserver_caching ()
      && (ret = cygheap->pg.grp_cache.cygserver.add_group_from_cygserver (sid)))
    返回 ret;
  如果 (cygheap->pg.nss_grp_files ())
    {
      cygheap->pg.grp_cache.file.check_file ();
      如果 ((ret = cygheap->pg.grp_cache.file.add_group_from_file (sid)))
	返回 ret;
    }
  如果 (cygheap->pg.nss_grp_db ())
    返回 cygheap->pg.grp_cache.win.add_group_from_windows (sid, pldap);
  返回 NULL;
}

/* Like internal_getgrsid but return only already cached data,
   NULL otherwise. */
静态 结构体 group *
internal_getgrsid_cachedonly (cygpsid &sid)
{
  结构体 group *ret;

  /* Check caches only. */
  如果 (cygheap->pg.nss_cygserver_caching ()
      && (ret = cygheap->pg.grp_cache.cygserver.find_group (sid)))
    返回 ret;
  如果 (cygheap->pg.nss_grp_files ()
      && (ret = cygheap->pg.grp_cache.file.find_group (sid)))
    返回 ret;
  如果 (cygheap->pg.nss_grp_db ()
      && (ret = cygheap->pg.grp_cache.win.find_group (sid)))
    返回 ret;
  返回 NULL;
}

/* Called from internal_getgroups.  The full information required to create
   a group account entry is already available from the LookupAccountSids
   call.  internal_getgrfull passes all available info into
   pwdgrp::fetch_account_from_line, thus avoiding a LookupAccountSid call
   for each group.  This is quite a bit faster, especially in slower
   environments. */
静态 结构体 group * 属性((used))
internal_getgrfull (fetch_acc_t &full_acc, cyg_ldap *pldap)
{
  结构体 group *ret;

  cygheap->pg.nss_init ();
  /* Skip local caches, internal_getgroups already called
     internal_getgrsid_cachedonly. */
  如果 (cygheap->pg.nss_cygserver_caching ()
      && (ret = cygheap->pg.grp_cache.cygserver.add_group_from_cygserver
							(full_acc.sid)))
    返回 ret;
  如果 (cygheap->pg.nss_grp_files ())
    {
      cygheap->pg.grp_cache.file.check_file ();
      如果 ((ret = cygheap->pg.grp_cache.file.add_group_from_file
							(full_acc.sid)))
	返回 ret;
    }
  如果 (cygheap->pg.nss_grp_db ())
    返回 cygheap->pg.grp_cache.win.add_group_from_windows (full_acc, pldap);
  返回 NULL;
}

/* This function gets only called from mkgroup via rywin_internal. */
结构体 group *
internal_getgrsid_from_db (cygpsid &sid)
{
  cygheap->pg.nss_init ();
  返回 cygheap->pg.grp_cache.win.add_group_from_windows (sid);
}

结构体 group *
internal_getgrnam (常量 字符 *name, cyg_ldap *pldap)
{
  结构体 group *ret;

  cygheap->pg.nss_init ();
  /* Check caches first. */
  如果 (cygheap->pg.nss_cygserver_caching ()
      && (ret = cygheap->pg.grp_cache.cygserver.find_group (name)))
    返回 ret;
  如果 (cygheap->pg.nss_grp_files ()
      && (ret = cygheap->pg.grp_cache.file.find_group (name)))
    返回 ret;
  如果 (cygheap->pg.nss_grp_db ()
      && (ret = cygheap->pg.grp_cache.win.find_group (name)))
    返回 ret;
  /* Ask sources afterwards. */
  如果 (cygheap->pg.nss_cygserver_caching ()
      && (ret = cygheap->pg.grp_cache.cygserver.add_group_from_cygserver (name)))
    返回 ret;
  如果 (cygheap->pg.nss_grp_files ())
    {
      cygheap->pg.grp_cache.file.check_file ();
      如果 ((ret = cygheap->pg.grp_cache.file.add_group_from_file (name)))
	返回 ret;
    }
  如果 (cygheap->pg.nss_grp_db ())
    返回 cygheap->pg.grp_cache.win.add_group_from_windows (name, pldap);
  返回 NULL;
}

结构体 group *
internal_getgrgid (gid_t gid, cyg_ldap *pldap)
{
  结构体 group *ret;

  cygheap->pg.nss_init ();
  /* Check caches first. */
  如果 (cygheap->pg.nss_cygserver_caching ()
      && (ret = cygheap->pg.grp_cache.cygserver.find_group (gid)))
    返回 ret;
  如果 (cygheap->pg.nss_grp_files ()
      && (ret = cygheap->pg.grp_cache.file.find_group (gid)))
    返回 ret;
  如果 (cygheap->pg.nss_grp_db ()
      && (ret = cygheap->pg.grp_cache.win.find_group (gid)))
    返回 ret;
  /* Ask sources afterwards. */
  如果 (cygheap->pg.nss_cygserver_caching ()
      && (ret = cygheap->pg.grp_cache.cygserver.add_group_from_cygserver (gid)))
    返回 ret;
  如果 (cygheap->pg.nss_grp_files ())
    {
      cygheap->pg.grp_cache.file.check_file ();
      如果 ((ret = cygheap->pg.grp_cache.file.add_group_from_file (gid)))
	返回 ret;
    }
  如果 (cygheap->pg.nss_grp_db () || gid == ILLEGAL_GID)
    返回 cygheap->pg.grp_cache.win.add_group_from_windows (gid, pldap);
  返回 NULL;
}

外部 "C" 整数
getgrgid_r (gid_t gid, 结构体 group *grp, 字符 *buffer, size_t bufsize,
	    结构体 group **result)
{
  *result = NULL;

  如果 (!grp || !buffer)
    返回 ERANGE;

  结构体 group *tempgr = internal_getgrgid (gid);
  pthread_testcancel ();
  如果 (!tempgr)
    返回 0;

  /* Check needed buffer size.  Deliberately ignore gr_mem. */
  size_t needsize = strlen (tempgr->gr_name) + strlen (tempgr->gr_passwd)
		    + 2 + 大小 (字符 *);
  如果 (needsize > bufsize)
    返回 ERANGE;

  /* Make a copy of tempgr.  Deliberately ignore gr_mem. */
  *result = grp;
  grp->gr_gid = tempgr->gr_gid;
  buffer = stpcpy (grp->gr_name = buffer, tempgr->gr_name);
  buffer = stpcpy (grp->gr_passwd = buffer + 1, tempgr->gr_passwd);
  grp->gr_mem = (字符 **) (buffer + 1);
  grp->gr_mem[0] = NULL;
  返回 0;
}

/* getgrgid/getgrnam are not reentrant. */
静态 结构体 {
  结构体 group g;
  字符 *buf;
  size_t bufsiz;
} app_gr;

静态 结构体 group *
getgr_cp (结构体 group *tempgr)
{
  如果 (!tempgr)
    返回 NULL;
  pg_grp *gr = (pg_grp *) tempgr;
  如果 (app_gr.bufsiz < gr->len)
    {
      字符 *newbuf = (字符 *) realloc (app_gr.buf, gr->len);
      如果 (!newbuf)
        {
          set_errno (ENOMEM);
          返回 NULL;
        }
      app_gr.buf = newbuf;
      app_gr.bufsiz = gr->len;
    }
  memcpy (app_gr.buf, gr->g.gr_name, gr->len);
  memcpy (&app_gr.g, &gr->g, 大小 gr->g);
  ptrdiff_t diff = app_gr.buf - gr->g.gr_name;
  app_gr.g.gr_name += diff;
  app_gr.g.gr_passwd += diff;
  返回 &app_gr.g;
}

外部 "C" 结构体 group *
getgrgid (gid_t gid)
{
  结构体 group *tempgr = internal_getgrgid (gid);
  pthread_testcancel ();
  返回 getgr_cp (tempgr);
}

外部 "C" 整数
getgrnam_r (常量 字符 *nam, 结构体 group *grp, 字符 *buffer,
	    size_t bufsize, 结构体 group **result)
{
  *result = NULL;

  如果 (!grp || !buffer)
    返回 ERANGE;

  结构体 group *tempgr = internal_getgrnam (nam);
  pthread_testcancel ();
  如果 (!tempgr)
    返回 0;

  /* Check needed buffer size.  Deliberately ignore gr_mem. */
  size_t needsize = strlen (tempgr->gr_name) + strlen (tempgr->gr_passwd)
		    + 2 + 大小 (字符 *);
  如果 (needsize > bufsize)
    返回 ERANGE;

  /* Make a copy of tempgr.  Deliberately ignore gr_mem. */
  *result = grp;
  grp->gr_gid = tempgr->gr_gid;
  buffer = stpcpy (grp->gr_name = buffer, tempgr->gr_name);
  buffer = stpcpy (grp->gr_passwd = buffer + 1, tempgr->gr_passwd);
  grp->gr_mem = (字符 **) (buffer + 1);
  grp->gr_mem[0] = NULL;
  返回 0;
}

外部 "C" 结构体 group *
getgrnam (常量 字符 *name)
{
  结构体 group *tempgr = internal_getgrnam (name);
  pthread_testcancel ();
  返回 getgr_cp (tempgr);
}

/* getgrent functions are not reentrant. */
静态 gr_ent grent;

空 *
gr_ent::enumerate_caches ()
{
  开关 (max)
    {
    情况 0:
      如果 (cygheap->pg.nss_cygserver_caching ())
	{
	  pwdgrp &grc = cygheap->pg.grp_cache.cygserver;
	  如果 (cnt < grc.cached_groups ())
	    返回 &grc.group ()[cnt++].g;
	}
      cnt = 0;
      max = 1;
      fallthrough;
    情况 1:
      如果 (from_files)
	{
	  pwdgrp &grf = cygheap->pg.grp_cache.file;
	  grf.check_file ();
	  如果 (cnt < grf.cached_groups ())
	    返回 &grf.group ()[cnt++].g;
	}
      cnt = 0;
      max = 2;
      fallthrough;
    情况 2:
      如果 (from_db)
	{
	  pwdgrp &grw = cygheap->pg.grp_cache.win;
	  如果 (cnt < grw.cached_groups ())
	    返回 &grw.group ()[cnt++].g;
	}
      中断;
    }
  cnt = max = 0;
  返回 NULL;
}

空 *
gr_ent::enumerate_local ()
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
	  否则
	    ret = NetLocalGroupEnum (NULL, 0, (PBYTE *) &buf,
				     MAX_PREFERRED_LENGTH,
				     &max, &total, &resume);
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
	  cygsid sid;
	  DWORD slen = SECURITY_MAX_SID_SIZE;
	  WCHAR dom[DNLEN + 1];
	  DWORD dlen = DNLEN + 1;
	  SID_NAME_USE acc_type;

	  如果 (!LookupAccountNameW (NULL,
				 ((PLOCALGROUP_INFO_0) buf)[cnt++].lgrpi0_name,
				 sid, &slen, dom, &dlen, &acc_type))
	    继续;
	  /* Skip builtin groups if we're enumerating AD as well to avoid
	     duplication. Don't skip "Power Users" and "Device Owners"
	     accounts, they don't show up in AD enumeration. */
	  如果 (cygheap->dom.member_machine ()
	      && nss_db_enum_primary ()
	      && sid_id_auth (sid) == 5 /* SECURITY_NT_AUTHORITY */
	      && sid_sub_auth (sid, 0) == SECURITY_BUILTIN_DOMAIN_RID
	      && sid_sub_auth (sid, 1) != DOMAIN_ALIAS_RID_POWER_USERS
	      && sid_sub_auth (sid, 1) != DOMAIN_ALIAS_RID_DEVICE_OWNERS)
	    继续;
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

结构体 group *
gr_ent::getgrent (空)
{
  如果 (state == rewound)
    setent (真);
  否则
    clear_cache ();
  返回 (结构体 group *) getent ();
}

外部 "C" 空
setgrent ()
{
  grent.setgrent ();
}

外部 "C" 结构体 group *
getgrent (空)
{
  返回 grent.getgrent ();
}

外部 "C" 空
endgrent (空)
{
  grent.endgrent ();
}

/* *_filtered functions are called from mkgroup */
空 *
setgrent_filtered (整数 enums, PCWSTR enum_tdoms)
{
  gr_ent *gr = 新建 gr_ent;
  如果 (gr)
    gr->setgrent (enums, enum_tdoms);
  返回 (空 *) gr;
}

空 *
getgrent_filtered (空 *gr)
{
  返回 (空 *) ((gr_ent *) gr)->getgrent ();
}

空
endgrent_filtered (空 *gr)
{
  ((gr_ent *) gr)->endgrent ();
}

整数
internal_getgroups (整数 gidsetsize, gid_t *grouplist, cyg_ldap *pldap)
{
  NTSTATUS status;
  HANDLE tok;
  ULONG size;
  PTOKEN_GROUPS groups;
  PSID *sidp_buf;
  ULONG scnt;
  PLSA_REFERENCED_DOMAIN_LIST dlst = NULL;
  PLSA_TRANSLATED_NAME nlst = NULL;

  tmp_pathbuf tp;
  结构体 group *grp;
  整数 cnt = 0;

  如果 (cygheap->user.groups.issetgroups ())
    {
      循环 (整数 pg = 0; pg < cygheap->user.groups.sgsids.count (); ++pg)
	如果 ((grp = internal_getgrsid (cygheap->user.groups.sgsids.sids[pg],
				      pldap)))
	  {
	    如果 (cnt < gidsetsize)
	      grouplist[cnt] = grp->gr_gid;
	    ++cnt;
	    如果 (gidsetsize && cnt > gidsetsize)
	      {
		cnt = -1;
		中断;
	      }
	  }
      跳转 out;
    }

  /* If impersonated, use impersonation token. */
  tok = cygheap->user.issetuid () ? cygheap->user.primary_token ()
				  : hProcToken;

  /* Fetch groups from user token. */
  groups = (PTOKEN_GROUPS) tp.w_get ();
  status = NtQueryInformationToken (tok, TokenGroups, groups, 2 * NT_MAX_PATH,
				    &size);
  如果 (!NT_SUCCESS (status))
    {
      debug_printf ("NtQueryInformationToken(TokenGroups) %y", status);
      跳转 out;
    }
  /* Iterate over the group list and check which of them are already cached.
     Those are simply copied to grouplist.  The non-cached ones are collected
     in sidp_buf for a later call to LsaLookupSids. */
  sidp_buf = (PSID *) tp.w_get ();
  scnt = 0;
  循环 (DWORD pg = 0; pg < groups->GroupCount; ++pg)
    {
      cygpsid sid = groups->Groups[pg].Sid;
      如果 ((groups->Groups[pg].Attributes
	  & (SE_GROUP_ENABLED | SE_GROUP_INTEGRITY_ENABLED)) == 0
	  || sid == well_known_world_sid)
	继续;
      如果 ((grp = internal_getgrsid_cachedonly (sid)))
	{
	  如果 (cnt < gidsetsize)
	    grouplist[cnt] = grp->gr_gid;
	  ++cnt;
	  如果 (gidsetsize && cnt > gidsetsize)
	    {
	      cnt = -1;
	      跳转 out;
	    }
	}
      否则
	sidp_buf[scnt++] = sid;
    }
  /* If there are non-cached groups left, try to fetch them. */
  如果 (scnt > 0)
    {
      /* Don't call LsaLookupSids if we're not utilizing the Windows account
	 DBs.  If we don't have access to the AD, which is one good reason to
	 disable passwd/group: db in nsswitch.conf, then the subsequent call
	 to LsaLookupSids will take 5 - 10 seconds in some environments. */
      如果 (!cygheap->pg.nss_grp_db ())
	{
	  循环 (DWORD pg = 0; pg < scnt; ++pg)
	    {
	      cygpsid sid = sidp_buf[pg];
	      如果 ((grp = internal_getgrsid (sid, NULL)))
		{
		  如果 (cnt < gidsetsize)
		    grouplist[cnt] = grp->gr_gid;
		  ++cnt;
		  如果 (gidsetsize && cnt > gidsetsize)
		    {
		      cnt = -1;
		      中断;
		    }
		}
	    }
	  跳转 out;
	}
      /* Otherwise call LsaLookupSids and call internal_getgrfull on the
	 returned groups.  This performs a lot better than calling
	 internal_getgrsid on each group. */
      status = STATUS_ACCESS_DENIED;
      HANDLE lsa = lsa_open_policy (NULL, POLICY_LOOKUP_NAMES);
      如果 (!lsa)
	{
	  debug_printf ("POLICY_LOOKUP_NAMES right not given?");
	  跳转 out;
	}
      status = LsaLookupSids (lsa, scnt, sidp_buf, &dlst, &nlst);
      lsa_close_policy (lsa);
      如果 (NT_SUCCESS (status))
	{
	  循环 (ULONG ncnt = 0; ncnt < scnt; ++ncnt)
	    {
	      静态 UNICODE_STRING empty = { 0, 0, (PWSTR) L"" };
	      fetch_acc_t full_acc =
		{
		  .sid = sidp_buf[ncnt],
		  .name = &nlst[ncnt].Name,
		  .dom = &empty,
		  .acc_type = nlst[ncnt].Use
		};

	      如果 (nlst[ncnt].DomainIndex >= 0)
	        full_acc.dom = &dlst->Domains[nlst[ncnt].DomainIndex].Name;
	      如果 ((grp = internal_getgrfull (full_acc, pldap)))
		{
		  如果 (cnt < gidsetsize)
		    grouplist[cnt] = grp->gr_gid;
		  ++cnt;
		  如果 (gidsetsize && cnt > gidsetsize)
		    {
		      cnt = -1;
		      中断;
		    }
		}
	    }
	}
    }

out:
  如果 (dlst)
    LsaFreeMemory (dlst);
  如果 (nlst)
    LsaFreeMemory (nlst);
  如果 (cnt == -1)
    set_errno (EINVAL);
  返回 cnt;
}

外部 "C" 整数
getgroups (整数 gidsetsize, gid_t *grouplist)
{
  cyg_ldap cldap;

  返回 internal_getgroups (gidsetsize, grouplist, &cldap);
}

/* Core functionality of initgroups and getgrouplist. */
静态 空
get_groups (常量 字符 *user, gid_t gid, cygsidlist &gsids)
{
  cyg_ldap cldap;

  cygheap->user.deimpersonate ();
  结构体 passwd *pw = internal_getpwnam (user, &cldap);
  结构体 group *grp = internal_getgrgid (gid, &cldap);
  cygsid usersid, grpsid;
  如果 (usersid.getfrompw (pw))
    get_server_groups (gsids, usersid, NO_CHK_DISABLED);
  如果 (gid != ILLEGAL_GID && grpsid.getfromgr (grp))
    gsids += grpsid;
  cygheap->user.reimpersonate ();
}

外部 "C" 整数
initgroups (常量 字符 *user, gid_t gid)
{
  assert (user != NULL);
  cygsidlist tmp_gsids (cygsidlist_auto, 12);
  get_groups (user, gid, tmp_gsids);
  cygsidlist new_gsids (cygsidlist_alloc, tmp_gsids.count ());
  循环 (整数 i = 0; i < tmp_gsids.count (); i++)
    new_gsids.sids[i] = tmp_gsids.sids[i];
  new_gsids.count (tmp_gsids.count ());
  cygheap->user.groups.update_supp (new_gsids);
  syscall_printf ( "0 = initgroups(%s, %u)", user, gid);
  返回 0;
}

外部 "C" 整数
getgrouplist (常量 字符 *user, gid_t gid, gid_t *groups, 整数 *ngroups)
{
  整数 ret = 0;
  整数 cnt = 0;
  结构体 group *grp;
  cyg_ldap cldap;

  /* Note that it's not defined if groups or ngroups may be NULL!
     GLibc does not check the pointers on entry and just uses them.
     FreeBSD calls assert for ngroups and allows a NULL groups if
     *ngroups is 0.  We follow FreeBSD's lead here, but always allow
     a NULL groups pointer. */
  assert (user != NULL);
  assert (ngroups != NULL);

  cygsidlist tmp_gsids (cygsidlist_auto, 12);
  get_groups (user, gid, tmp_gsids);
  循环 (整数 i = 0; i < tmp_gsids.count (); i++)
    如果 ((grp = internal_getgrsid (tmp_gsids.sids[i], &cldap)) != NULL)
      {
	如果 (groups && cnt < *ngroups)
	  groups[cnt] = grp->gr_gid;
	++cnt;
      }
  如果 (cnt > *ngroups)
    ret = -1;
  否则
    ret = cnt;
  *ngroups = cnt;

  syscall_printf ( "%d = getgrouplist(%s, %u, %p, %d)",
		  ret, user, gid, groups, *ngroups);
  返回 ret;
}

/* setgroups: standards? */
外部 "C" 整数
setgroups (整数 ngroups, 常量 gid_t *grouplist)
{
  syscall_printf ("setgroups (%d)", ngroups);
  如果 (ngroups < 0 || (ngroups > 0 && !grouplist))
    {
      set_errno (EINVAL);
      返回 -1;
    }

  cygsidlist gsids (cygsidlist_alloc, ngroups);
  结构体 group *grp;
  cyg_ldap cldap;

  如果 (ngroups && !gsids.sids)
    返回 -1;

  循环 (整数 gidx = 0; gidx < ngroups; ++gidx)
    {
      如果 ((grp = internal_getgrgid (grouplist[gidx], &cldap))
	  && gsids.addfromgr (grp))
	继续;
      debug_printf ("No sid found for gid %u", grouplist[gidx]);
      gsids.free_sids ();
      set_errno (EINVAL);
      返回 -1;
    }
  cygheap->user.groups.update_supp (gsids);
  返回 0;
}
