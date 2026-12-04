/* security.h: security declarations

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#pragma once

#include <accctrl.h>
#include <dsgetdc.h>

/* Special file attribute set in set_created_file_access to flag that a file
   has just been created.  Used in get_posix_access. */
#define S_JUSTCREATED	0x80000000

/* UID/GID */
空 uinfo_init ();
布尔类型 check_token_membership (PSID);

#define ILLEGAL_UID ((uid_t)-1)
#define ILLEGAL_GID ((gid_t)-1)

/* Offset for accounts in the primary domain of the machine. */
#define PRIMARY_POSIX_OFFSET		(0x00100000)

/* Fake POSIX offsets used in scenarios in which the account has no permission
   to fetch the POSIX offset, or when the admins have set the offset to an
   unreasonable low value.  The values are chosen in the hope that they won't
   collide with "real" offsets. */
#define NOACCESS_POSIX_OFFSET		(0xfe500000)
#define UNUSABLE_POSIX_OFFSET		(0xfea00000)

/* For UNIX accounts not mapped to Windows accounts via winbind, Samba returns
   SIDs of the form S-1-22-x-y, with x == 1 for users and x == 2 for groups,
   and y == UNIX uid/gid.  NFS returns no SIDs at all, but the plain UNIX
   uid/gid values.

   UNIX uid/gid values are mapped to Cygwin uid/gid values 0xff000000 +
   unix uid/gid.  This *might* collide with a posix_offset of some trusted
   domain, but it's *very* unlikely.  Define the mapping as macro. */
#define UNIX_POSIX_OFFSET		(0xff000000)
#define UNIX_POSIX_MASK			(0x00ffffff)
#define MAP_UNIX_TO_CYGWIN_ID(id)	(UNIX_POSIX_OFFSET \
					 | ((id) & UNIX_POSIX_MASK))

#define MAX_DACL_LEN(n) (sizeof (ACL) \
		   + (n) * (sizeof (ACCESS_ALLOWED_ACE) - sizeof (DWORD) \
			    + SECURITY_MAX_SID_SIZE))
#define SD_MIN_SIZE (sizeof (SECURITY_DESCRIPTOR) + MAX_DACL_LEN (1))
#define ACL_MAXIMUM_SIZE 65532	/* Yeah, right.  64K - sizeof (DWORD). */
#define SD_MAXIMUM_SIZE 65536
#define NO_SID ((PSID)NULL)

#ifndef SE_CREATE_TOKEN_PRIVILEGE
#define SE_CREATE_TOKEN_PRIVILEGE            2U
#define SE_ASSIGNPRIMARYTOKEN_PRIVILEGE      3U
#define SE_LOCK_MEMORY_PRIVILEGE             4U
#define SE_INCREASE_QUOTA_PRIVILEGE          5U
#define SE_MACHINE_ACCOUNT_PRIVILEGE         6U
#define SE_TCB_PRIVILEGE                     7U
#define SE_SECURITY_PRIVILEGE                8U
#define SE_TAKE_OWNERSHIP_PRIVILEGE          9U
#define SE_LOAD_DRIVER_PRIVILEGE            10U
#define SE_SYSTEM_PROFILE_PRIVILEGE         11U
#define SE_SYSTEMTIME_PRIVILEGE             12U
#define SE_PROF_SINGLE_PROCESS_PRIVILEGE    13U
#define SE_INC_BASE_PRIORITY_PRIVILEGE      14U
#define SE_CREATE_PAGEFILE_PRIVILEGE        15U
#define SE_CREATE_PERMANENT_PRIVILEGE       16U
#define SE_BACKUP_PRIVILEGE                 17U
#define SE_RESTORE_PRIVILEGE                18U
#define SE_SHUTDOWN_PRIVILEGE               19U
#define SE_DEBUG_PRIVILEGE                  20U
#define SE_AUDIT_PRIVILEGE                  21U
#define SE_SYSTEM_ENVIRONMENT_PRIVILEGE     22U
#define SE_CHANGE_NOTIFY_PRIVILEGE          23U
#define SE_REMOTE_SHUTDOWN_PRIVILEGE        24U
#define SE_UNDOCK_PRIVILEGE                 25U
#define SE_SYNC_AGENT_PRIVILEGE             26U
#define SE_ENABLE_DELEGATION_PRIVILEGE      27U
#define SE_MANAGE_VOLUME_PRIVILEGE          28U
#define SE_IMPERSONATE_PRIVILEGE            29U
#define SE_CREATE_GLOBAL_PRIVILEGE          30U
#define SE_TRUSTED_CREDMAN_ACCESS_PRIVILEGE 31U
#define SE_RELABEL_PRIVILEGE                32U
#define SE_INCREASE_WORKING_SET_PRIVILEGE   33U
#define SE_TIME_ZONE_PRIVILEGE              34U
#define SE_CREATE_SYMBOLIC_LINK_PRIVILEGE   35U

#define SE_MAX_WELL_KNOWN_PRIVILEGE SE_CREATE_SYMBOLIC_LINK_PRIVILEGE

#endif /* ! SE_CREATE_TOKEN_PRIVILEGE */

/* Added for debugging purposes. */
类型定义 结构体 {
  BYTE  Revision;
  BYTE  SubAuthorityCount;
  SID_IDENTIFIER_AUTHORITY IdentifierAuthority;
  DWORD SubAuthority[SID_MAX_SUB_AUTHORITIES];
} DBGSID, *PDBGSID;

/* Macro to define variable length SID structures */
#define MKSID(name, comment, authority, count, rid...) \
static NO_COPY struct  { \
  BYTE  Revision; \
  BYTE  SubAuthorityCount; \
  SID_IDENTIFIER_AUTHORITY IdentifierAuthority; \
  DWORD SubAuthority[count]; \
} name##_struct = { SID_REVISION, count, {authority}, {rid}}; \
cygpsid NO_COPY name = (PSID) &name##_struct;

#define FILE_READ_BITS   (FILE_READ_DATA | GENERIC_READ | GENERIC_ALL)
#define FILE_WRITE_BITS  (FILE_WRITE_DATA | GENERIC_WRITE | GENERIC_ALL)
#define FILE_EXEC_BITS   (FILE_EXECUTE | GENERIC_EXECUTE | GENERIC_ALL)

/* Convenience macros.  The Windows SID access functions are crude. */
#define sid_id_auth(s)		\
	(RtlIdentifierAuthoritySid (s)->Value[5])
#define sid_sub_auth_count(s)	\
	(*RtlSubAuthorityCountSid ((s)))
#define sid_sub_auth(s,i)	\
	(*RtlSubAuthoritySid ((s),(i)))
#define sid_sub_auth_rid(s)	\
	(*RtlSubAuthoritySid ((s), (*RtlSubAuthorityCountSid ((s)) - 1)))

#ifdef __cplusplus
外部 "C"
{
#endif
  /* We need these declarations, otherwise g++ complains that the below
     inline methods use an undefined function, if ntdll.h isn't included. */
  BOOLEAN RtlEqualSid (PSID, PSID);
  NTSTATUS RtlCopySid (ULONG, PSID, PSID);
#ifdef __cplusplus
}
#endif

类 cyg_ldap;

类 cygpsid {
保护:
  PSID psid;
公开:
  cygpsid () {}
  cygpsid (PSID nsid) { psid = nsid; }
  运算符 PSID () 常量 { 返回 psid; }
  常量 PSID 运算符= (PSID nsid) { 返回 psid = nsid;}
  uid_t get_id (BOOL search_grp, 整数 *type, cyg_ldap *pldap);
  整数 get_uid (cyg_ldap *pldap) { 返回 get_id (FALSE, NULL, pldap); }
  整数 get_gid (cyg_ldap *pldap) { 返回 get_id (TRUE, NULL, pldap); }

  PWCHAR pstring (PWCHAR nsidstr) 常量;
  PWCHAR string (PWCHAR nsidstr) 常量;
  字符 *pstring (字符 *nsidstr) 常量;
  字符 *string (字符 *nsidstr) 常量;

  布尔类型 运算符== (常量 PSID nsid) 常量
    {
      如果 (!psid || !nsid)
	返回 nsid == psid;
      返回 RtlEqualSid (psid, nsid);
    }
  布尔类型 运算符!= (常量 PSID nsid) 常量
    { 返回 !(*这个 == nsid); }
  布尔类型 运算符== (常量 字符 *nsidstr) 常量;
  布尔类型 运算符!= (常量 字符 *nsidstr) 常量
    { 返回 !(*这个 == nsidstr); }

  空 debug_print (常量 字符 *prefix = NULL) 常量;
};

类 cygsid : 公开 cygpsid {
  字符 sbuf[SECURITY_MAX_SID_SIZE];
  布尔类型 well_known_sid;

  常量 PSID getfromstr (PCWSTR nsidstr, 布尔类型 well_known);
  常量 PSID getfromstr (常量 字符 *nsidstr, 布尔类型 well_known);
  PSID get_sid (DWORD s, DWORD cnt, DWORD *r, 布尔类型 well_known);

  内联 常量 PSID assign (常量 PSID nsid, 布尔类型 well_known)
    {
      如果 (!nsid)
	psid = NO_SID;
      否则
	{
	  psid = (PSID) sbuf;
	  RtlCopySid (SECURITY_MAX_SID_SIZE, psid, nsid);
	  well_known_sid = well_known;
	}
      返回 psid;
    }

公开:
  内联 运算符 常量 PSID () { 返回 psid; }
  内联 布尔类型 is_well_known_sid () { 返回 well_known_sid; }

  /* Both, = and *= are assignment operators.  = creates a "normal" SID,
     *= marks the SID as being a well-known SID.  This difference is
     important when creating a SID list for LSA authentication. */
  内联 常量 PSID 运算符= (cygsid &nsid)
    { 返回 assign (nsid, nsid.well_known_sid); }
  内联 常量 PSID 运算符= (常量 PSID nsid)
    { 返回 assign (nsid, 假); }
  内联 常量 PSID 运算符= (PCWSTR nsidstr)
    { 返回 getfromstr (nsidstr, 假); }
  内联 常量 PSID 运算符= (常量 字符 *nsidstr)
    { 返回 getfromstr (nsidstr, 假); }
  内联 常量 PSID 运算符*= (cygsid &nsid)
    { 返回 assign (nsid, 真); }
  内联 常量 PSID 运算符*= (常量 PSID nsid)
    { 返回 assign (nsid, 真); }
  内联 常量 PSID 运算符*= (PCWSTR nsidstr)
    { 返回 getfromstr (nsidstr, 真); }
  内联 常量 PSID 运算符*= (常量 字符 *nsidstr)
    { 返回 getfromstr (nsidstr, 真); }

  内联 cygsid () : cygpsid ((PSID) sbuf), well_known_sid (假) {}
  内联 cygsid (常量 PSID nsid) { *这个 = nsid; }
  内联 cygsid (常量 字符 *nstrsid) { *这个 = nstrsid; }
  内联 cygsid (cygsid &nsid) { *这个 = nsid; }

  内联 PSID set () { 返回 psid = (PSID) sbuf; }

  内联 BOOL getfrompw_gecos (常量 结构体 passwd *pw)
    {
      字符 *sp = (pw && pw->pw_gecos) ? strrchr (pw->pw_gecos, ',') : NULL;
      返回 (*这个 = sp ? sp + 1 : sp) != NO_SID;
    }
  内联 BOOL getfromgr_passwd (常量 结构体 group *gr)
    {
      字符 *sp = (gr && gr->gr_passwd) ? gr->gr_passwd : NULL;
      返回 (*这个 = sp) != NO_SID;
    }

  常量 PSID create (DWORD auth, DWORD subauth_cnt, ...);
  布尔类型 append (DWORD rid);

  /* Implemented in pwdgrp.h. */
  BOOL getfrompw (常量 结构体 passwd *pw);
  BOOL getfromgr (常量 结构体 group *gr);

  空 debug_print (常量 字符 *prefix = NULL) 常量
    {
      字符 buf[256] 属性 ((unused));
      debug_printf ("%s %s%s", prefix ?: "", string (buf) ?: "NULL", well_known_sid ? " (*)" : " (+)");
    }
};

类型定义 枚举 { cygsidlist_empty, cygsidlist_alloc, cygsidlist_auto } cygsidlist_type;
类 cygsidlist {
  整数 maxcnt;
  整数 cnt;

  BOOL add (常量 PSID nsi, 布尔类型 well_known); /* Only with auto for now */

公开:
  cygsid *sids;
  cygsidlist_type type;

  cygsidlist (cygsidlist_type t, 整数 m)
  : maxcnt (m), cnt (0), type (t)
    {
      如果 (t == cygsidlist_alloc)
	sids = alloc_sids (m);
      否则
	sids = 新建 cygsid [m];
    }
  ~cygsidlist () { 如果 (type == cygsidlist_auto) 删除 [] sids; }

  BOOL addfromgr (结构体 group *gr) /* Only with alloc */
    { 返回 sids[cnt].getfromgr (gr) && ++cnt; }

  /* += adds a "normal" SID, *= adds a well-known SID.  See comment in class
     cygsid above. */
  BOOL 运算符+= (cygsid &si) { 返回 add ((PSID) si,
					     si.is_well_known_sid ()); }
  BOOL 运算符+= (常量 字符 *sidstr) { cygsid nsi (sidstr);
					 返回 add ((PSID) nsi,
						     nsi.is_well_known_sid ());
				       }
  BOOL 运算符+= (常量 PSID psid) { 返回 add (psid, 假); }
  BOOL 运算符*= (cygsid &si) { 返回 add ((PSID) si, 真); }
  BOOL 运算符*= (常量 字符 *sidstr) { cygsid nsi (sidstr);
					 返回 add ((PSID) nsi, 真); }
  BOOL 运算符*= (常量 PSID psid) { 返回 add (psid, 真); }

  空 count (整数 ncnt)
    { cnt = ncnt; }
  整数 count () 常量 { 返回 cnt; }
  整数 position (常量 PSID sid) 常量
    {
      循环 (整数 i = 0; i < cnt; ++i)
	如果 (sids[i] == sid)
	  返回 i;
      返回 -1;
    }

  BOOL contains (常量 PSID sid) 常量 { 返回 position (sid) >= 0; }
  cygsid *alloc_sids (整数 n);
  空 free_sids ();
  空 debug_print (常量 字符 *prefix = NULL) 常量
    {
      debug_printf ("-- begin sidlist ---");
      如果 (!cnt)
	debug_printf ("No elements");
      循环 (整数 i = 0; i < cnt; ++i)
	sids[i].debug_print (prefix);
      debug_printf ("-- ende sidlist ---");
    }
};

/* Wrapper class to allow simple deleting of buffer space allocated
   by read_sd() */
类 security_descriptor {
保护:
  PSECURITY_DESCRIPTOR psd;
  DWORD sd_size;
公开:
  security_descriptor () : psd (NULL), sd_size (0) {}
  ~security_descriptor () { free (); }

  PSECURITY_DESCRIPTOR malloc (size_t nsize);
  PSECURITY_DESCRIPTOR realloc (size_t nsize);
  空 free ();

  内联 DWORD size () 常量 { 返回 sd_size; }
  内联 DWORD copy (空 *buf, DWORD buf_size) 常量 {
    如果 (buf_size < size ())
      返回 sd_size;
    memcpy (buf, psd, sd_size);
    返回 0;
  }
  内联 运算符 常量 PSECURITY_DESCRIPTOR () { 返回 psd; }
  内联 运算符 PSECURITY_DESCRIPTOR *() { 返回 &psd; }
  内联 空 运算符 =(PSECURITY_DESCRIPTOR nsd) { psd = nsd; }
};

类 user_groups {
公开:
  cygsid pgsid;
  cygsidlist sgsids;
  BOOL ischanged;

  BOOL issetgroups () 常量 { 返回 (sgsids.type == cygsidlist_alloc); }
  空 update_supp (常量 cygsidlist &newsids)
    {
      sgsids.free_sids ();
      sgsids = newsids;
      ischanged = TRUE;
    }
  空 clear_supp ()
    {
      如果 (issetgroups ())
	{
	  sgsids.free_sids ();
	  ischanged = TRUE;
	}
    }
  空 update_pgrp (常量 PSID sid)
    {
      pgsid = sid;
      ischanged = TRUE;
    }
};

外部 cygpsid well_known_null_sid;
外部 cygpsid well_known_world_sid;
外部 cygpsid well_known_local_sid;
外部 cygpsid well_known_console_logon_sid;
外部 cygpsid well_known_creator_owner_sid;
外部 cygpsid well_known_creator_group_sid;
外部 cygpsid well_known_dialup_sid;
外部 cygpsid well_known_network_sid;
外部 cygpsid well_known_batch_sid;
外部 cygpsid well_known_interactive_sid;
外部 cygpsid well_known_service_sid;
外部 cygpsid well_known_authenticated_users_sid;
外部 cygpsid well_known_this_org_sid;
外部 cygpsid well_known_system_sid;
外部 cygpsid well_known_local_service_sid;
外部 cygpsid well_known_network_service_sid;
外部 cygpsid well_known_builtin_sid;
外部 cygpsid well_known_admins_sid;
外部 cygpsid well_known_users_sid;
外部 cygpsid trusted_installer_sid;
外部 cygpsid mandatory_medium_integrity_sid;
外部 cygpsid mandatory_high_integrity_sid;
外部 cygpsid mandatory_system_integrity_sid;
外部 cygpsid well_known_samba_unix_user_fake_sid;

布尔类型 privilege_luid (常量 PWCHAR pname, LUID &luid, 布尔类型 &high_integrity);

外部 内联 BOOL
well_known_sid_type (SID_NAME_USE type)
{
  返回 type == SidTypeAlias || type == SidTypeWellKnownGroup;
}

外部 内联 BOOL
legal_sid_type (SID_NAME_USE type)
{
  返回 type == SidTypeUser  || type == SidTypeGroup
      || type == SidTypeAlias || type == SidTypeWellKnownGroup;
}

类 path_conv;
/* File manipulation */
整数 get_file_attribute (HANDLE, path_conv &, mode_t &,
				  uid_t *, gid_t *);
整数 set_created_file_access (HANDLE, path_conv &, mode_t);
整数 get_object_sd (HANDLE, security_descriptor &);
整数 get_object_attribute (HANDLE, uid_t *, gid_t *, mode_t &);
整数 set_object_attribute (HANDLE, uid_t, gid_t, mode_t);
整数 create_object_sd_from_attribute (uid_t, gid_t, mode_t,
					    security_descriptor &);
整数 set_object_sd (HANDLE, security_descriptor &, 布尔类型);

整数 get_reg_attribute (HKEY hkey, mode_t &, uid_t *, gid_t *);
LONG get_file_sd (HANDLE fh, path_conv &, security_descriptor &, 布尔类型);
LONG set_file_sd (HANDLE fh, path_conv &, security_descriptor &, 布尔类型);
布尔类型 add_access_allowed_ace (PACL, DWORD, PSID, size_t &, DWORD);
布尔类型 add_access_denied_ace (PACL, DWORD, PSID, size_t &, DWORD);
整数 check_file_access (path_conv &, 整数, 布尔类型);
整数 check_registry_access (HANDLE, 整数, 布尔类型);

空 set_security_attribute (path_conv &pc, 整数 attribute,
			     PSECURITY_ATTRIBUTES psa,
			     security_descriptor &sd_buf);

布尔类型 authz_get_user_attribute (mode_t *attribute, PSECURITY_DESCRIPTOR psd,
			       PSID user_sid);

/* sec_acl.cc */
结构体 acl;
整数 searchace (结构体 acl *, 整数, 整数, uid_t id = ILLEGAL_UID);
PSECURITY_DESCRIPTOR set_posix_access (mode_t, uid_t, gid_t, 结构体 acl *, 整数,
				       security_descriptor &, 布尔类型);
整数 get_posix_access (PSECURITY_DESCRIPTOR, mode_t &, uid_t *, gid_t *,
		      结构体 acl *, 整数, 布尔类型 * = NULL);
整数 getacl (HANDLE, path_conv &, 整数, 结构体 acl *);
整数 setacl (HANDLE, path_conv &, 整数, 结构体 acl *, 布尔类型 &);

/* Set impersonation or restricted token.  */
空 set_imp_token (HANDLE token, 整数 type);
/* LSA private key storage authentication, same as when using service logons. */
HANDLE lsaprivkeyauth (结构体 passwd *pw);
/* Kerberos or MsV1 S4U logon. */
HANDLE s4uauth (布尔类型 logon, PCWSTR domain, PCWSTR user, NTSTATUS &ret_status);
/* Verify an existing token */
布尔类型 verify_token (HANDLE token, cygsid &usersid, user_groups &groups, 布尔类型 *pintern = NULL);
/* Get groups of a user */
枚举 acct_disabled_chk_t {
  NO_CHK_DISABLED = 0,
  CHK_DISABLED = 1
};

布尔类型 get_server_groups (cygsidlist &grp_list, PSID usersid,
			acct_disabled_chk_t check_account_disabled);

/* Extract U-domain\user field from passwd entry. */
空 extract_nt_dom_user (常量 结构体 passwd *pw, PWCHAR domain, PWCHAR user);
/* Get default logonserver for a domain. */
布尔类型 get_logon_server (PCWSTR domain, PWCHAR wserver, ULONG flags);

/* Fetch user profile path from registry, if it already exists. */
PWCHAR get_user_profile_directory (PCWSTR sidstr, PWCHAR path, SIZE_T path_len);

/* Load user profile if it's not already loaded. */
HANDLE load_user_profile (HANDLE token, 结构体 passwd *pw, cygpsid &sid);

HANDLE lsa_open_policy (PWCHAR server, ACCESS_MASK access);
空 lsa_close_policy (HANDLE lsa);

/* sec_helper.cc: Security helper functions. */
整数 set_privilege (HANDLE token, DWORD privilege, 布尔类型 enable);
空 set_cygwin_privileges (HANDLE token);

#define _push_thread_privilege(_priv, _val, _check) { \
    HANDLE _dup_token = NULL; \
    HANDLE _token = (cygheap->user.issetuid () && (_check)) \
		    ? cygheap->user.primary_token () : hProcToken; \
    if (!DuplicateTokenEx (_token, MAXIMUM_ALLOWED, NULL, \
			   SecurityImpersonation, TokenImpersonation, \
			   &_dup_token)) \
      debug_printf ("DuplicateTokenEx: %E"); \
    else if (!ImpersonateLoggedOnUser (_dup_token)) \
      debug_printf ("ImpersonateLoggedOnUser: %E"); \
    else \
      set_privilege (_dup_token, (_priv), (_val));

#define push_thread_privilege(_priv, _val) _push_thread_privilege(_priv,_val,1)
#define push_self_privilege(_priv, _val)   _push_thread_privilege(_priv,_val,0)

#define pop_thread_privilege() \
    if (_dup_token) \
      { \
	if (!cygheap->user.issetuid ()) \
	  RevertToSelf (); \
	else \
	  cygheap->user.reimpersonate (); \
	CloseHandle (_dup_token); \
      } \
  }

#define pop_self_privilege()		   pop_thread_privilege()

/* shared.cc: */

/* Various types of security attributes for use in Create* functions. */
外部 SECURITY_ATTRIBUTES sec_none, sec_none_nih, sec_all, sec_all_nih;
外部 SECURITY_ATTRIBUTES *__sec_user (PVOID, PSID, PSID,
						  DWORD, BOOL);

外部 PSECURITY_DESCRIPTOR _recycler_sd (空 *buf, 布尔类型 users, 布尔类型 dir);
#define recycler_sd(users,dir) \
  (_recycler_sd (alloca (sizeof (SECURITY_DESCRIPTOR) + MAX_DACL_LEN (3)), \
		 (users), \
		 (dir)))

外部 PSECURITY_DESCRIPTOR _everyone_sd (空 *buf, ACCESS_MASK access);
#define everyone_sd(access)	(_everyone_sd (alloca (SD_MIN_SIZE), (access)))

#define sec_none_cloexec(f) (((f) & O_CLOEXEC ? &sec_none_nih : &sec_none))

外部 布尔类型 sec_acl (PACL acl, 布尔类型 original, 布尔类型 admins, PSID sid1 = NO_SID,
		     PSID sid2 = NO_SID, DWORD access2 = 0);

ssize_t read_ea (HANDLE, path_conv &, 常量 字符 *,
			   字符 *, size_t);
整数 write_ea (HANDLE, path_conv &, 常量 字符 *, 常量 字符 *,
			size_t, 整数);

/* Note: sid1 is usually (read: currently always) the current user's
   effective sid (cygheap->user.sid ()). */
外部 内联 SECURITY_ATTRIBUTES *
sec_user_nih (SECURITY_ATTRIBUTES *sa_buf, PSID sid1, PSID sid2 = NULL,
	      DWORD access2 = 0)
{
  返回 __sec_user (sa_buf, sid1, sid2, access2, FALSE);
}

外部 内联 SECURITY_ATTRIBUTES *
sec_user (SECURITY_ATTRIBUTES *sa_buf, PSID sid1, PSID sid2 = NULL,
	  DWORD access2 = 0)
{
  返回 __sec_user (sa_buf, sid1, sid2, access2, TRUE);
}
