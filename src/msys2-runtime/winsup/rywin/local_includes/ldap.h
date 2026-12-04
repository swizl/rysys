/* ldap.h.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#pragma once

#pragma push_macro ("DECLSPEC_IMPORT")
#undef DECLSPEC_IMPORT
#define DECLSPEC_IMPORT
#include <winldap.h>
#include <ntldap.h>
#pragma pop_macro ("DECLSPEC_IMPORT")

类 cyg_ldap {
  PLDAP lh;
  PWCHAR def_context;
  PLDAPMessage msg, entry;
  PWCHAR *val;
  PWCHAR *attr;
  布尔类型 isAD;
  PLDAPSearch srch_id;
  cygsid last_fetched_sid;

  内联 整数 map_ldaperr_to_errno (ULONG lerr);
  内联 整数 wait (cygthread *thr);
  内联 整数 connect (PCWSTR domain);
  内联 整数 search (PWCHAR base, ULONG scope, PWCHAR filter, PWCHAR *attrs);
  内联 整数 next_page ();
  布尔类型 fetch_unix_sid_from_ad (uint32_t id, cygsid &sid, 布尔类型 group);
  PWCHAR fetch_unix_name_from_rfc2307 (uint32_t id, 布尔类型 group);

公开:
  cyg_ldap () : lh (NULL), def_context (NULL), msg (NULL), entry (NULL),
		val (NULL), isAD (假), srch_id (NULL),
		last_fetched_sid (NO_SID)
  {}
  ~cyg_ldap () { close (); }

  ULONG connect_ssl (PCWSTR domain);
  ULONG connect_non_ssl (PCWSTR domain);
  ULONG search_s (PWCHAR base, ULONG scope, PWCHAR filter, PWCHAR *attrs);
  ULONG next_page_s ();

  布尔类型 is_open () 常量 { 返回 !!lh; }
  运算符 PLDAP () 常量 { 返回 lh; }
  整数 open (PCWSTR in_domain);
  空 close ();
  PWCHAR get_string_attribute (PCWSTR name);
  uint32_t get_num_attribute (PCWSTR name);
  布尔类型 fetch_ad_account (PSID sid, 布尔类型 group, PCWSTR domain = NULL);
  整数 enumerate_ad_accounts (PCWSTR domain, 布尔类型 group);
  整数 next_account (cygsid &sid);
  uint32_t fetch_posix_offset_for_domain (PCWSTR domain);
  uid_t remap_uid (uid_t uid);
  gid_t remap_gid (gid_t gid);
  /* User only */
  gid_t get_primary_gid () { 返回 get_num_attribute (L"primaryGroupID"); }
  gid_t get_unix_uid () { 返回 get_num_attribute (L"uidNumber"); }
  PWCHAR get_account_name ()
	    { 返回 get_string_attribute (L"sAMAccountName"); }
  gid_t get_unix_gid () { 返回 get_num_attribute (L"gidNumber"); }
  PWCHAR get_profile_path ()
	    { 返回 get_string_attribute (L"profilePath"); }
};
