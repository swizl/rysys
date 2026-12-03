/* sec/helper.cc: NT security helper functions

   Written by Corinna Vinschen <corinna@vinschen.de>

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include <stdlib.h>
#include <stdarg.h>
#include <rywin/acl.h>
#include <sys/queue.h>
#include <authz.h>
#include <wchar.h>
#include "cygerrno.h"
#include "security.h"
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "pinfo.h"
#include "cygheap.h"
#include "ntdll.h"
#include "ldap.h"

/* General purpose security attribute objects for global use. */
静态 NO_COPY_RO SECURITY_DESCRIPTOR null_sdp =
	{ SECURITY_DESCRIPTOR_REVISION, 0, SE_DACL_PRESENT,
	  NULL, NULL, NULL, NULL };
SECURITY_ATTRIBUTES NO_COPY_RO sec_none =
	{ 大小 (SECURITY_ATTRIBUTES), NULL, TRUE };
SECURITY_ATTRIBUTES NO_COPY_RO sec_none_nih =
	{ 大小 (SECURITY_ATTRIBUTES), NULL, FALSE };
SECURITY_ATTRIBUTES NO_COPY_RO sec_all =
	{ 大小 (SECURITY_ATTRIBUTES), &null_sdp, TRUE };
SECURITY_ATTRIBUTES NO_COPY_RO sec_all_nih =
	{ 大小 (SECURITY_ATTRIBUTES), &null_sdp, FALSE };

MKSID (well_known_null_sid, "S-1-0-0",
       SECURITY_NULL_SID_AUTHORITY, 1, SECURITY_NULL_RID);
MKSID (well_known_world_sid, "S-1-1-0",
       SECURITY_WORLD_SID_AUTHORITY, 1, SECURITY_WORLD_RID);
MKSID (well_known_local_sid, "S-1-2-0",
       SECURITY_LOCAL_SID_AUTHORITY, 1, SECURITY_LOCAL_RID);
MKSID (well_known_console_logon_sid, "S-1-2-1",
       SECURITY_LOCAL_SID_AUTHORITY, 1, 1);
MKSID (well_known_creator_owner_sid, "S-1-3-0",
       SECURITY_CREATOR_SID_AUTHORITY, 1, SECURITY_CREATOR_OWNER_RID);
MKSID (well_known_creator_group_sid, "S-1-3-1",
       SECURITY_CREATOR_SID_AUTHORITY, 1, SECURITY_CREATOR_GROUP_RID);
MKSID (well_known_dialup_sid, "S-1-5-1",
       SECURITY_NT_AUTHORITY, 1, SECURITY_DIALUP_RID);
MKSID (well_known_network_sid, "S-1-5-2",
       SECURITY_NT_AUTHORITY, 1, SECURITY_NETWORK_RID);
MKSID (well_known_batch_sid, "S-1-5-3",
       SECURITY_NT_AUTHORITY, 1, SECURITY_BATCH_RID);
MKSID (well_known_interactive_sid, "S-1-5-4",
       SECURITY_NT_AUTHORITY, 1, SECURITY_INTERACTIVE_RID);
MKSID (well_known_service_sid, "S-1-5-6",
       SECURITY_NT_AUTHORITY, 1, SECURITY_SERVICE_RID);
MKSID (well_known_authenticated_users_sid, "S-1-5-11",
       SECURITY_NT_AUTHORITY, 1, SECURITY_AUTHENTICATED_USER_RID);
MKSID (well_known_this_org_sid, "S-1-5-15",
       SECURITY_NT_AUTHORITY, 1, 15);
MKSID (well_known_system_sid, "S-1-5-18",
       SECURITY_NT_AUTHORITY, 1, SECURITY_LOCAL_SYSTEM_RID);
MKSID (well_known_local_service_sid, "S-1-5-19",
       SECURITY_NT_AUTHORITY, 1, SECURITY_LOCAL_SERVICE_RID);
MKSID (well_known_network_service_sid, "S-1-5-20",
       SECURITY_NT_AUTHORITY, 1, SECURITY_NETWORK_SERVICE_RID);
MKSID (well_known_builtin_sid, "S-1-5-32",
       SECURITY_NT_AUTHORITY, 1, SECURITY_BUILTIN_DOMAIN_RID);
MKSID (well_known_admins_sid, "S-1-5-32-544",
       SECURITY_NT_AUTHORITY, 2, SECURITY_BUILTIN_DOMAIN_RID,
				 DOMAIN_ALIAS_RID_ADMINS);
MKSID (well_known_users_sid, "S-1-5-32-545",
       SECURITY_NT_AUTHORITY, 2, SECURITY_BUILTIN_DOMAIN_RID,
				 DOMAIN_ALIAS_RID_USERS);
MKSID (trusted_installer_sid,
       "S-1-5-80-956008885-3418522649-1831038044-1853292631-2271478464",
       SECURITY_NT_AUTHORITY, SECURITY_SERVICE_ID_RID_COUNT,
       SECURITY_SERVICE_ID_BASE_RID, 956008885U, 3418522649U, 1831038044U,
       1853292631U, 2271478464U);
MKSID (mandatory_medium_integrity_sid, "S-1-16-8192",
       SECURITY_MANDATORY_LABEL_AUTHORITY, 1, SECURITY_MANDATORY_MEDIUM_RID);
MKSID (mandatory_high_integrity_sid, "S-1-16-12288",
       SECURITY_MANDATORY_LABEL_AUTHORITY, 1, SECURITY_MANDATORY_HIGH_RID);
MKSID (mandatory_system_integrity_sid, "S-1-16-16384",
       SECURITY_MANDATORY_LABEL_AUTHORITY, 1, SECURITY_MANDATORY_SYSTEM_RID);
/* UNIX accounts on a Samba server have the SID prefix "S-1-22-1" */
#define SECURITY_SAMBA_UNIX_AUTHORITY {0,0,0,0,0,22}
MKSID (well_known_samba_unix_user_fake_sid, "S-1-22-1-0",
       SECURITY_SAMBA_UNIX_AUTHORITY, 2, 1, 0);

空
cygpsid::debug_print (常量 字符 *prefix) 常量
{
  字符 buf[256] 属性 ((unused));
  small_printf ("%s %s\r\n", prefix ?: "", string (buf) ?: "NULL");
}

布尔类型
cygpsid::运算符== (常量 字符 *nsidstr) 常量
{
  cygsid nsid (nsidstr);
  返回 psid == nsid;
}

uid_t
cygpsid::get_id (BOOL search_grp, 整数 *type, cyg_ldap *pldap)
{
    /* First try to get SID from group, then passwd */
  uid_t id = ILLEGAL_UID;

  如果 (search_grp)
    {
      结构体 group *gr;
      如果 (cygheap->user.groups.pgsid == psid)
	id = myself->gid;
      否则 如果 (sid_id_auth (psid) == 22 && cygheap->pg.nss_grp_db ())
	{
	  /* Samba UNIX group?  Try to map to Cygwin gid.  If there's no
	     mapping in the cache, try to fetch it from the configured
	     RFC 2307 domain (see last comment in cygheap_domain_info::init()
	     for more information) and add it to the mapping cache.
	     If this is a user, not a group, make sure to skip the subsequent
	     internal_getgrsid call, otherwise we end up with a fake group
	     entry for a UNIX user account. */
	  如果 (sid_sub_auth (psid, 0) == 2)
	    {
	      gid_t gid = sid_sub_auth_rid (psid);
	      gid_t map_gid = cygheap->ugid_cache.get_gid (gid);
	      如果 (map_gid == ILLEGAL_GID)
		{
		  如果 (pldap->open (cygheap->dom.get_rfc2307_domain ())
		      == NO_ERROR)
		    map_gid = pldap->remap_gid (gid);
		  如果 (map_gid == ILLEGAL_GID)
		    map_gid = MAP_UNIX_TO_CYGWIN_ID (gid);
		  cygheap->ugid_cache.add_gid (gid, map_gid);
		}
	      id = (uid_t) map_gid;
	    }
	}
      否则 如果 ((gr = internal_getgrsid (*这个, pldap)))
	id = gr->gr_gid;
      如果 ((gid_t) id != ILLEGAL_GID)
	{
	  如果 (type)
	    *type = GROUP;
	  返回 id;
	}
    }
  如果 (!search_grp || type)
    {
      结构体 passwd *pw;
      如果 (*这个 == cygheap->user.sid ())
	id = myself->uid;
      否则 如果 (sid_id_auth (psid) == 22 && sid_sub_auth (psid, 0) == 1
	       && cygheap->pg.nss_pwd_db ())
	{
	  /* Samba UNIX user.  See comment above. */
	  uid_t uid = sid_sub_auth_rid (psid);
	  uid_t map_uid = cygheap->ugid_cache.get_uid (uid);
	  如果 (map_uid == ILLEGAL_UID)
	    {
	      如果 (pldap->open (cygheap->dom.get_rfc2307_domain ()) == NO_ERROR)
		map_uid = pldap->remap_uid (uid);
	      如果 (map_uid == ILLEGAL_UID)
		map_uid = MAP_UNIX_TO_CYGWIN_ID (uid);
	      cygheap->ugid_cache.add_uid (uid, map_uid);
	    }
	  id = map_uid;
	}
      否则 如果 ((pw = internal_getpwsid (*这个, pldap)))
	id = pw->pw_uid;
      如果 (id != ILLEGAL_UID)
	{
	  如果 (type)
	    *type = USER;
	  返回 id;
	}
    }
  如果 (type)
    *type = 0; /* undefined type */
  返回 ILLEGAL_UID;
}

PWCHAR
cygpsid::pstring (PWCHAR nsidstr) 常量
{
  UNICODE_STRING sid;

  如果 (!psid || !nsidstr)
    返回 NULL;
  RtlInitEmptyUnicodeString (&sid, nsidstr, 256);
  RtlConvertSidToUnicodeString (&sid, psid, FALSE);
  返回 nsidstr + sid.Length / 大小 (WCHAR);
}

PWCHAR
cygpsid::string (PWCHAR nsidstr) 常量
{
  如果 (pstring (nsidstr))
    返回 nsidstr;
  返回 NULL;
}

字符 *
cygpsid::pstring (字符 *nsidstr) 常量
{
  字符 *t;
  DWORD i;

  如果 (!psid || !nsidstr)
    返回 NULL;
  strcpy (nsidstr, "S-1-");
  t = nsidstr + 大小 ("S-1-") - 1;
  t += __small_sprintf (t, "%u", sid_id_auth (psid));
  循环 (i = 0; i < sid_sub_auth_count (psid); ++i)
    t += __small_sprintf (t, "-%lu", sid_sub_auth (psid, i));
  返回 t;
}

字符 *
cygpsid::string (字符 *nsidstr) 常量
{
  如果 (pstring (nsidstr))
    返回 nsidstr;
  返回 NULL;
}

PSID
cygsid::get_sid (DWORD s, DWORD cnt, DWORD *r, 布尔类型 well_known)
{
  DWORD i;
  SID_IDENTIFIER_AUTHORITY sid_auth = { SECURITY_NULL_SID_AUTHORITY };
# define SECURITY_NT_AUTH 5

  /* 2015-10-22: Note that we let slip SIDs with a subauthority count of 0.
     There are systems, which generate the SID S-1-0 as group ownership SID,
     see https://cygwin.com/ml/cygwin/2015-10/msg00141.html. */
  如果 (s > 255 || cnt > SID_MAX_SUB_AUTHORITIES)
    {
      psid = NO_SID;
      返回 NULL;
    }
  sid_auth.Value[5] = s;
  set ();
  RtlInitializeSid (psid, &sid_auth, cnt);
  PISID dsid = (PISID) psid;
  循环 (i = 0; i < cnt; ++i)
    dsid->SubAuthority[i] = r[i];
  /* If the well_known flag isn't set explicitely, we check the SID
     for being a well-known SID ourselves. That's necessary because this
     cygsid is created from a SID string, usually from /etc/passwd or
     /etc/group.  The calling code just doesn't know if the SID is well-known
     or not.  All SIDs are well-known SIDs, except those in the non-unique NT
     authority range. */
  如果 (well_known)
    well_known_sid = well_known;
  否则
    well_known_sid = (s != SECURITY_NT_AUTH
		      || r[0] != SECURITY_NT_NON_UNIQUE);
  返回 psid;
}

常量 PSID
cygsid::getfromstr (PCWSTR nsidstr, 布尔类型 well_known)
{
  PWCHAR lasts;
  DWORD s, cnt = 0;
  DWORD r[SID_MAX_SUB_AUTHORITIES];

  如果 (nsidstr && !wcsncmp (nsidstr, L"S-1-", 4))
    {
      s = wcstoul (nsidstr + 4, &lasts, 10);
      当 (cnt < SID_MAX_SUB_AUTHORITIES && *lasts == '-')
	r[cnt++] = wcstoul (lasts + 1, &lasts, 10);
      如果 (!*lasts)
	返回 get_sid (s, cnt, r, well_known);
    }
  返回 psid = NO_SID;
}

常量 PSID
cygsid::getfromstr (常量 字符 *nsidstr, 布尔类型 well_known)
{
  字符 *lasts;
  DWORD s, cnt = 0;
  DWORD r[SID_MAX_SUB_AUTHORITIES];

  如果 (nsidstr && !strncmp (nsidstr, "S-1-", 4))
    {
      s = strtoul (nsidstr + 4, &lasts, 10);
      当 (cnt < SID_MAX_SUB_AUTHORITIES && *lasts == '-')
	r[cnt++] = strtoul (lasts + 1, &lasts, 10);
      如果 (!*lasts)
	返回 get_sid (s, cnt, r, well_known);
    }
  返回 psid = NO_SID;
}

常量 PSID
cygsid::create (DWORD auth, DWORD subauth_cnt, ...)
{
  va_list ap;
  PSID sid;

  如果 (subauth_cnt > SID_MAX_SUB_AUTHORITIES)
    返回 NULL;

  DWORD subauth[subauth_cnt];

  va_start (ap, subauth_cnt);
  循环 (DWORD i = 0; i < subauth_cnt; ++i)
    subauth[i] = va_arg (ap, DWORD);
  sid = get_sid (auth, subauth_cnt, subauth, 假);
  va_end (ap);
  返回 sid;
}

布尔类型
cygsid::append (DWORD rid)
{
  如果 (psid == NO_SID)
    返回 假;
  PISID dsid = (PISID) psid;
  如果 (dsid->SubAuthorityCount >= SID_MAX_SUB_AUTHORITIES)
    返回 假;
  dsid->SubAuthority[dsid->SubAuthorityCount++] = rid;
  返回 真;
}

cygsid *
cygsidlist::alloc_sids (整数 n)
{
  如果 (n > 0)
    返回 (cygsid *) cmalloc (HEAP_STR, n * 大小 (cygsid));
  否则
    返回 NULL;
}

空
cygsidlist::free_sids ()
{
  如果 (sids)
    cfree (sids);
  sids = NULL;
  cnt = maxcnt = 0;
  type = cygsidlist_empty;
}

BOOL
cygsidlist::add (常量 PSID nsi, 布尔类型 well_known)
{
  如果 (contains (nsi))
    返回 TRUE;
  如果 (cnt >= maxcnt)
    {
      cygsid *tmp = 新建 cygsid [2 * maxcnt];
      如果 (!tmp)
	返回 FALSE;
      maxcnt *= 2;
      循环 (整数 i = 0; i < cnt; ++i)
	tmp[i] = sids[i];
      删除 [] sids;
      sids = tmp;
    }
  如果 (well_known)
    sids[cnt++] *= nsi;
  否则
    sids[cnt++] = nsi;
  返回 TRUE;
}

PSECURITY_DESCRIPTOR
security_descriptor::malloc (size_t nsize)
{
  free ();
  如果 ((psd = (PSECURITY_DESCRIPTOR) ::malloc (nsize)))
    sd_size = nsize;
  返回 psd;
}

PSECURITY_DESCRIPTOR
security_descriptor::realloc (size_t nsize)
{
  PSECURITY_DESCRIPTOR tmp;

  /* Can't re-use buffer allocated by GetSecurityInfo. */
  如果 (psd && !sd_size)
    free ();
  如果 (!(tmp = (PSECURITY_DESCRIPTOR) ::realloc (psd, nsize)))
    返回 NULL;
  sd_size = nsize;
  返回 psd = tmp;
}

空
security_descriptor::free ()
{
  如果 (psd)
    {
      如果 (!sd_size)
	LocalFree (psd);
      否则
	::free (psd);
    }
  psd = NULL;
  sd_size = 0;
}

#undef TEXT
#define TEXT(q) L##q

/* Index must match the corresponding foo_PRIVILEGE value, see security.h. */
静态 常量 结构体 {
  常量 宽字符 *name;
  布尔类型		 high_integrity; /* UAC: High Mandatory Label required to
				    be allowed to enable this privilege in
				    the user token. */
} cygpriv[] =
{
  { L"",				假 },
  { L"",				假 },
  { SE_CREATE_TOKEN_NAME,		真  },
  { SE_ASSIGNPRIMARYTOKEN_NAME,		真  },
  { SE_LOCK_MEMORY_NAME,		假 },
  { SE_INCREASE_QUOTA_NAME,		真  },
  { SE_MACHINE_ACCOUNT_NAME,		假 },
  { SE_TCB_NAME,			真  },
  { SE_SECURITY_NAME,			真  },
  { SE_TAKE_OWNERSHIP_NAME,		真  },
  { SE_LOAD_DRIVER_NAME,		真  },
  { SE_SYSTEM_PROFILE_NAME,		真  },
  { SE_SYSTEMTIME_NAME,			真  },
  { SE_PROF_SINGLE_PROCESS_NAME,	真  },
  { SE_INC_BASE_PRIORITY_NAME,		真  },
  { SE_CREATE_PAGEFILE_NAME,		真  },
  { SE_CREATE_PERMANENT_NAME,		假 },
  { SE_BACKUP_NAME,			真  },
  { SE_RESTORE_NAME,			真  },
  { SE_SHUTDOWN_NAME,			假 },
  { SE_DEBUG_NAME,			真  },
  { SE_AUDIT_NAME,			假 },
  { SE_SYSTEM_ENVIRONMENT_NAME,		真  },
  { SE_CHANGE_NOTIFY_NAME,		假 },
  { SE_REMOTE_SHUTDOWN_NAME,		真  },
  { SE_UNDOCK_NAME,			假 },
  { SE_SYNC_AGENT_NAME,			假 },
  { SE_ENABLE_DELEGATION_NAME,		假 },
  { SE_MANAGE_VOLUME_NAME,		真  },
  { SE_IMPERSONATE_NAME,		真  },
  { SE_CREATE_GLOBAL_NAME,		假 },
  { SE_TRUSTED_CREDMAN_ACCESS_NAME,	假 },
  { SE_RELABEL_NAME,			真  },
  { SE_INC_WORKING_SET_NAME,		假 },
  { SE_TIME_ZONE_NAME,			真  },
  { SE_CREATE_SYMBOLIC_LINK_NAME,	真  }
};

布尔类型
privilege_luid (常量 PWCHAR pname, LUID &luid, 布尔类型 &high_integrity)
{
  ULONG idx;
  循环 (idx = SE_CREATE_TOKEN_PRIVILEGE;
       idx <= SE_MAX_WELL_KNOWN_PRIVILEGE;
       ++idx)
    如果 (!wcscmp (cygpriv[idx].name, pname))
      {
	luid.HighPart = 0;
	luid.LowPart = idx;
	high_integrity = cygpriv[idx].high_integrity;
	返回 真;
      }
  返回 假;
}

静态 常量 宽字符 *
特权名 (常量 LUID &priv_luid)
{
  如果 (priv_luid.HighPart || priv_luid.LowPart < SE_CREATE_TOKEN_PRIVILEGE
      || priv_luid.LowPart > SE_MAX_WELL_KNOWN_PRIVILEGE)
    返回 L"<unknown privilege>";
  返回 cygpriv[priv_luid.LowPart].name;
}

整数
set_privilege (HANDLE token, DWORD privilege, 布尔类型 enable)
{
  整数 ret = -1;
  TOKEN_PRIVILEGES new_priv, orig_priv;
  ULONG size;
  NTSTATUS status;

  new_priv.PrivilegeCount = 1;
  new_priv.Privileges[0].Luid.HighPart = 0L;
  new_priv.Privileges[0].Luid.LowPart = privilege;
  new_priv.Privileges[0].Attributes = enable ? SE_PRIVILEGE_ENABLED : 0;

  status = NtAdjustPrivilegesToken (token, FALSE, &new_priv, 大小 orig_priv,
				    &orig_priv, &size);
  如果 (!NT_SUCCESS (status))
    {
      __seterrno_from_nt_status (status);
      跳转 out;
    }

  /* If orig_priv.PrivilegeCount is 0, the privilege hasn't been changed. */
  如果 (!orig_priv.PrivilegeCount)
    ret = enable ? 1 : 0;
  否则
    ret = (orig_priv.Privileges[0].Attributes & SE_PRIVILEGE_ENABLED) ? 1 : 0;

out:
  如果 (ret < 0)
    debug_printf ("%d = set_privilege((token %p) %W, %d)", ret, token,
		  特权名 (new_priv.Privileges[0].Luid), enable);
  返回 ret;
}

/* This is called very early in process initialization.  The code must
   not depend on anything. */
空
set_cygwin_privileges (HANDLE token)
{
  /* Setting these rights at process startup allows processes running under
     user tokens which are in the administrstors group to have root-like
     permissions. */
  /* Allow to access all files, independent of their ACL settings. */
  set_privilege (token, SE_RESTORE_PRIVILEGE, 真);
  set_privilege (token, SE_BACKUP_PRIVILEGE, 真);
  /* Allow full access to other user's processes. */
  set_privilege (token, SE_DEBUG_PRIVILEGE, 真);
#if 0
  /* Allow to create global shared memory.  This isn't required anymore since
     Cygwin 1.7.  It uses its own subdirectories in the global NT namespace
     which isn't affected by the SE_CREATE_GLOBAL_PRIVILEGE restriction. */
  set_privilege (token, SE_CREATE_GLOBAL_PRIVILEGE, 真);
#endif
}

布尔类型
sec_acl (PACL acl, 布尔类型 original, 布尔类型 admins, PSID sid1, PSID sid2, DWORD access2)
{
  NTSTATUS status;
  size_t acl_len = MAX_DACL_LEN (5);
  LPVOID pAce;
  cygpsid psid;

#ifdef DEBUGGING
  如果 ((无符号 长整型) acl % 4)
    api_fatal ("Incorrectly aligned incoming ACL buffer!");
#endif
  status = RtlCreateAcl (acl, acl_len, ACL_REVISION);
  如果 (!NT_SUCCESS (status))
    {
      debug_printf ("RtlCreateAcl: %y", status);
      返回 假;
    }
  如果 (sid1)
    {
      status = RtlAddAccessAllowedAce (acl, ACL_REVISION, GENERIC_ALL, sid1);
      如果 (!NT_SUCCESS (status))
	debug_printf ("RtlAddAccessAllowedAce(sid1) %y", status);
    }
  如果 (original && (psid = cygheap->user.saved_sid ())
      && psid != sid1 && psid != well_known_system_sid)
    {
      status = RtlAddAccessAllowedAce (acl, ACL_REVISION, GENERIC_ALL, psid);
      如果 (!NT_SUCCESS (status))
	debug_printf ("RtlAddAccessAllowedAce(original) %y", status);
    }
  如果 (sid2)
    {
      status = RtlAddAccessAllowedAce (acl, ACL_REVISION, access2, sid2);
      如果 (!NT_SUCCESS (status))
	debug_printf ("RtlAddAccessAllowedAce(sid2) %y", status);
    }
  如果 (admins)
    {
      status = RtlAddAccessAllowedAce (acl, ACL_REVISION, GENERIC_ALL,
				       well_known_admins_sid);
      如果 (!NT_SUCCESS (status))
	debug_printf ("RtlAddAccessAllowedAce(admin) %y", status);
    }
  status = RtlAddAccessAllowedAce (acl, ACL_REVISION, GENERIC_ALL,
				   well_known_system_sid);
  如果 (!NT_SUCCESS (status))
    debug_printf ("RtlAddAccessAllowedAce(system) %y", status);
  status = RtlFirstFreeAce (acl, &pAce);
  如果 (NT_SUCCESS (status) && pAce)
    acl->AclSize = (字符 *) pAce - (字符 *) acl;
  否则
    debug_printf ("RtlFirstFreeAce: %y", status);

  返回 真;
}

PSECURITY_ATTRIBUTES
__sec_user (PVOID sa_buf, PSID sid1, PSID sid2, DWORD access2, BOOL inherit)
{
  PSECURITY_ATTRIBUTES psa = (PSECURITY_ATTRIBUTES) sa_buf;
  PISECURITY_DESCRIPTOR psd = (PISECURITY_DESCRIPTOR)
			     ((字符 *) sa_buf + 大小 (*psa));
  PACL acl = (PACL) ((字符 *) sa_buf + 大小 (*psa) + 大小 (*psd));
  NTSTATUS status;

#ifdef DEBUGGING
  如果 ((无符号 长整型) sa_buf % 4)
    api_fatal ("Incorrectly aligned incoming SA buffer!");
#endif
  如果 (!sec_acl (acl, 真, 真, sid1, sid2, access2))
    返回 inherit ? &sec_none : &sec_none_nih;

  RtlCreateSecurityDescriptor (psd, SECURITY_DESCRIPTOR_REVISION);
  status = RtlSetDaclSecurityDescriptor (psd, TRUE, acl, FALSE);
  如果 (!NT_SUCCESS (status))
    debug_printf ("RtlSetDaclSecurityDescriptor %y", status);

  psa->nLength = 大小 (SECURITY_ATTRIBUTES);
  psa->lpSecurityDescriptor = psd;
  psa->bInheritHandle = inherit;
  返回 psa;
}

/* Helper function to create a file security descriptor which allows
   full access to admins, system, and the sid given as parameter.  See
   try_to_bin for how it's used. */

PSECURITY_DESCRIPTOR
_recycler_sd (空 *buf, 布尔类型 users, 布尔类型 dir)
{
  NTSTATUS status;
  PISECURITY_DESCRIPTOR psd = (PISECURITY_DESCRIPTOR) buf;

  如果 (!psd)
    返回 NULL;
  RtlCreateSecurityDescriptor (psd, SECURITY_DESCRIPTOR_REVISION);
  PACL dacl = (PACL) (psd + 1);
  RtlCreateAcl (dacl, MAX_DACL_LEN (3), ACL_REVISION);
  RtlAddAccessAllowedAceEx (dacl, ACL_REVISION,
			    dir ? SUB_CONTAINERS_AND_OBJECTS_INHERIT
				: NO_INHERITANCE,
			    FILE_ALL_ACCESS, well_known_admins_sid);
  RtlAddAccessAllowedAceEx (dacl, ACL_REVISION,
			    dir ? SUB_CONTAINERS_AND_OBJECTS_INHERIT
				: NO_INHERITANCE,
			    FILE_ALL_ACCESS, well_known_system_sid);
  如果 (users)
    RtlAddAccessAllowedAceEx (dacl, ACL_REVISION, INHERIT_NO_PROPAGATE,
			      FILE_GENERIC_READ | FILE_GENERIC_EXECUTE
			      | FILE_APPEND_DATA | FILE_WRITE_ATTRIBUTES,
			      well_known_users_sid);
  否则
    RtlAddAccessAllowedAceEx (dacl, ACL_REVISION,
			      dir ? SUB_CONTAINERS_AND_OBJECTS_INHERIT
				  : NO_INHERITANCE,
			      FILE_ALL_ACCESS, cygheap->user.sid ());
  LPVOID ace;
  status = RtlFirstFreeAce (dacl, &ace);
  如果 (!NT_SUCCESS (status))
    {
      debug_printf ("RtlFirstFreeAce: %y", status);
      返回 NULL;
    }
  dacl->AclSize = (字符 *) ace - (字符 *) dacl;
  RtlSetDaclSecurityDescriptor (psd, TRUE, dacl, FALSE);
  /* If the directory DACL is not marked as protected, shell32 thinks
     the recycle dir is corrupted.  As soon as Explorer accesses the
     Recycler, the user will get a GUI dialog "The Recycle Bin on X:\
     is corrupted. Do you want to empty the Recycle Bin for this drive?"
     Of course we want to avoid that. */
  如果 (dir)
    psd->Control |= SE_DACL_PROTECTED;
  返回 psd;
}

/* Helper function to create an event security descriptor which only allows
   specific access to everyone.  Only the creating process has all access
   rights. */

PSECURITY_DESCRIPTOR
_everyone_sd (空 *buf, ACCESS_MASK access)
{
  NTSTATUS status;
  PISECURITY_DESCRIPTOR psd = (PISECURITY_DESCRIPTOR) buf;

  如果 (psd)
    {
      RtlCreateSecurityDescriptor (psd, SECURITY_DESCRIPTOR_REVISION);
      PACL dacl = (PACL) (psd + 1);
      RtlCreateAcl (dacl, MAX_DACL_LEN (1), ACL_REVISION);
      status = RtlAddAccessAllowedAce (dacl, ACL_REVISION, access,
				       well_known_world_sid);
      如果 (!NT_SUCCESS (status))
	{
	  debug_printf ("RtlAddAccessAllowedAce: %y", status);
	  返回 NULL;
	}
      LPVOID ace;
      status = RtlFirstFreeAce (dacl, &ace);
      如果 (!NT_SUCCESS (status))
	{
	  debug_printf ("RtlFirstFreeAce: %y", status);
	  返回 NULL;
	}
      dacl->AclSize = (字符 *) ace - (字符 *) dacl;
      RtlSetDaclSecurityDescriptor (psd, TRUE, dacl, FALSE);
    }
  返回 psd;
}

静态 NO_COPY SRWLOCK authz_lock = SRWLOCK_INIT;
#define AUTHZ_LOCK()    (AcquireSRWLockExclusive (&authz_lock))
#define AUTHZ_UNLOCK()  (ReleaseSRWLockExclusive (&authz_lock))

静态 NO_COPY SRWLOCK user_ctx_lock = SRWLOCK_INIT;
#define USER_CTX_LOCK()    (AcquireSRWLockExclusive (&user_ctx_lock))
#define USER_CTX_UNLOCK()  (ReleaseSRWLockExclusive (&user_ctx_lock))

静态 NO_COPY SRWLOCK slist_lock = SRWLOCK_INIT;
#define SLIST_LOCK()    (AcquireSRWLockExclusive (&slist_lock))
#define SLIST_UNLOCK()  (ReleaseSRWLockExclusive (&slist_lock))

静态 LUID authz_dummy_luid = { 0 };

类 authz_ctx_cache_entry
{
  SLIST_ENTRY (authz_ctx_cache_entry)	ctx_next;
  cygsid				sid;
  AUTHZ_CLIENT_CONTEXT_HANDLE		ctx_hdl;

  authz_ctx_cache_entry ()
  : sid (NO_SID), ctx_hdl (NULL)
  {
    ctx_next.sle_next = NULL;
  }
  authz_ctx_cache_entry (布尔类型)
  : sid (NO_SID), ctx_hdl (NULL)
  {
    ctx_next.sle_next = NULL;
  }
  空 set (PSID psid, AUTHZ_CLIENT_CONTEXT_HANDLE hdl)
  {
    sid = psid;
    ctx_hdl = hdl;
  }
  布尔类型 is (PSID psid) 常量 { 返回 RtlEqualSid (sid, psid); }
  AUTHZ_CLIENT_CONTEXT_HANDLE context () 常量 { 返回 ctx_hdl; }

  友元 类 authz_ctx_cache;
};

类 authz_ctx_cache
{
  SLIST_HEAD (, authz_ctx_cache_entry) ctx_list;

  AUTHZ_CLIENT_CONTEXT_HANDLE context (PSID);

  友元 类 authz_ctx;
};

类 authz_ctx
{
  AUTHZ_RESOURCE_MANAGER_HANDLE authz_hdl;
  AUTHZ_CLIENT_CONTEXT_HANDLE user_ctx_hdl;
  authz_ctx_cache ctx_cache;
  运算符 AUTHZ_RESOURCE_MANAGER_HANDLE ();

  友元 类 authz_ctx_cache;
公开:
  布尔类型 get_user_attribute (mode_t *, PSECURITY_DESCRIPTOR, PSID);
};

/* Authz handles are not inheritable. */
静态 NO_COPY authz_ctx authz;

authz_ctx::运算符 AUTHZ_RESOURCE_MANAGER_HANDLE ()
{
  如果 (!authz_hdl)
    {
      /* Create handle to Authz resource manager */
      AUTHZ_LOCK ();
      如果 (!authz_hdl
	  && !AuthzInitializeResourceManager (AUTHZ_RM_FLAG_NO_AUDIT,
					      NULL, NULL, NULL, NULL,
					      &authz_hdl))
	debug_printf ("AuthzInitializeResourceManager, %E");
      AUTHZ_UNLOCK ();
    }
  返回 authz_hdl;
}

AUTHZ_CLIENT_CONTEXT_HANDLE
authz_ctx_cache::context (PSID user_sid)
{
  authz_ctx_cache_entry *entry;
  AUTHZ_CLIENT_CONTEXT_HANDLE ctx_hdl = NULL;

  SLIST_FOREACH (entry, &ctx_list, ctx_next)
    {
      如果 (entry->is (user_sid))
	返回 entry->context ();
    }
  entry = 新建 authz_ctx_cache_entry (真);
  /* If the user is the current user, prefer to create the context from the
     token, as outlined in MSDN. */
  如果 (RtlEqualSid (user_sid, cygheap->user.sid ())
      && !AuthzInitializeContextFromToken (0, cygheap->user.issetuid ()
					   ?  cygheap->user.primary_token ()
					   : hProcToken,
					   authz, NULL, authz_dummy_luid,
					   NULL, &ctx_hdl))
    debug_printf ("AuthzInitializeContextFromToken, %E");
  /* In any other case, create the context from the user SID. */
  否则 如果 (!AuthzInitializeContextFromSid (0, user_sid, authz, NULL,
					   authz_dummy_luid, NULL, &ctx_hdl))
    debug_printf ("AuthzInitializeContextFromSid, %E");
  否则
    {
      entry->set (user_sid, ctx_hdl);
      SLIST_LOCK ();
      SLIST_INSERT_HEAD (&ctx_list, entry, ctx_next);
      SLIST_UNLOCK ();
      返回 entry->context ();
    }
  删除 entry;
  返回 NULL;
}

/* Ask Authz for the effective user permissions of the user with SID user_sid
   on the object with security descriptor psd.  We're caching the handles for
   the Authz resource manager and the user contexts. */
布尔类型
authz_ctx::get_user_attribute (mode_t *attribute, PSECURITY_DESCRIPTOR psd,
			       PSID user_sid)
{
  /* If the owner is the main user of the process token (not some impersonated
     user), cache the user context in the global user_ctx_hdl variable. */
  AUTHZ_CLIENT_CONTEXT_HANDLE ctx_hdl = NULL;
  如果 (RtlEqualSid (user_sid, cygheap->user.sid ())
      && !cygheap->user.issetuid ())
    {
      /* Avoid lock in default case. */
      如果 (!user_ctx_hdl)
	{
	  USER_CTX_LOCK ();
	  /* Check user_ctx_hdl again under lock to avoid overwriting
	     user_ctx_hdl if it has already been initialized. */
	  如果 (!user_ctx_hdl
	      && !AuthzInitializeContextFromToken (0, hProcToken, authz, NULL,
						   authz_dummy_luid, NULL,
						   &user_ctx_hdl))
	    debug_printf ("AuthzInitializeContextFromToken, %E");
	  USER_CTX_UNLOCK ();
	}
      如果 (user_ctx_hdl)
	ctx_hdl = user_ctx_hdl;
    }
  如果 (!ctx_hdl && !(ctx_hdl = ctx_cache.context (user_sid)))
    返回 假;
  /* All set, check access. */
  ACCESS_MASK access = 0;
  DWORD error = 0;
  AUTHZ_ACCESS_REQUEST req = {
    .DesiredAccess		= MAXIMUM_ALLOWED,
    .PrincipalSelfSid		= NULL,
    .ObjectTypeList		= NULL,
    .ObjectTypeListLength	= 0,
    .OptionalArguments		= NULL
  };
  AUTHZ_ACCESS_REPLY repl = {
    .ResultListLength		= 1,
    .GrantedAccessMask		= &access,
    .SaclEvaluationResults	= NULL,
    .Error			= &error
  };
  如果 (AuthzAccessCheck (0, ctx_hdl, &req, NULL, psd, NULL, 0, &repl, NULL))
    {
      如果 (access & FILE_READ_BITS)
	*attribute |= S_IROTH;
      如果 (access & FILE_WRITE_BITS)
	*attribute |= S_IWOTH;
      如果 (access & FILE_EXEC_BITS)
	*attribute |= S_IXOTH;
      返回 真;
    }
  返回 假;
}

布尔类型
authz_get_user_attribute (mode_t *attribute, PSECURITY_DESCRIPTOR psd,
			  PSID user_sid)
{
  *attribute = 0;
  返回 authz.get_user_attribute (attribute, psd, user_sid);
}
