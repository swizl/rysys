/* ldap.cc: Helper functions for ldap access to Active Directory.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include <lm.h>
#include <dsgetdc.h>
#include <iptypes.h>
#include <sys/param.h>
#include "ldap.h"
#include "cygerrno.h"
#include "security.h"
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#include "registry.h"
#include "pinfo.h"
#include "tls_pbuf.h"

#define CYG_LDAP_ENUM_PAGESIZE	100	/* entries per page */

静态 PWCHAR rootdse_attr[] =
{
  (PWCHAR) L"defaultNamingContext",
  (PWCHAR) L"supportedCapabilities",
  NULL
};

静态 常量 PCWSTR std_user_attr[] =
{
  L"sAMAccountName",
  L"objectSid",
  L"primaryGroupID",
  L"uidNumber",
  L"profilePath",
  L"cygwinUnixUid",		/* TODO */
  /* windows scheme */
  L"displayName",
  L"homeDrive",
  L"homeDirectory",
  /* cygwin scheme */
  L"cygwinGecos",
  L"cygwinHome",
  L"cygwinShell",
  /* unix scheme */
  L"gecos",
  L"unixHomeDirectory",
  L"loginShell",
  /* desc scheme */
  L"description"
};

静态 PWCHAR group_attr[] =
{
  (PWCHAR) L"sAMAccountName",
  (PWCHAR) L"objectSid",
  (PWCHAR) L"gidNumber",
  (PWCHAR) L"cygwinUnixGid",	/* TODO */
  NULL
};

PWCHAR tdom_attr[] =
{
  (PWCHAR) L"trustPosixOffset",
  NULL
};

PWCHAR sid_attr[] =
{
  (PWCHAR) L"objectSid",
  NULL
};

PWCHAR rfc2307_uid_attr[] =
{
  (PWCHAR) L"uid",
  NULL
};

PWCHAR rfc2307_gid_attr[] =
{
  (PWCHAR) L"cn",
  NULL
};

/* ================================================================= */
/* Helper method of cygheap_pwdgrp class.  It sets the user attribs  */
/* from the settings in nsswitch.conf.				     */
/* ================================================================= */

#define user_attr	(cygheap->pg.ldap_user_attr)

空
cygheap_pwdgrp::init_ldap_user_attr ()
{
  ldap_user_attr = (PWCHAR *)
    ccalloc_abort (HEAP_BUF, 大小 (std_user_attr) / 大小 (*std_user_attr)
			     + 3 * NSS_SCHEME_MAX + 1, 大小 (PWCHAR));
  memcpy (ldap_user_attr, std_user_attr, 大小 (std_user_attr));
  uint16_t freeattr_idx = 大小 (std_user_attr) / 大小 (*std_user_attr);
  循环 (uint16_t idx = 0; idx < NSS_SCHEME_MAX; ++idx)
    {
      如果 (home_scheme[idx].method == NSS_SCHEME_FREEATTR)
	ldap_user_attr[freeattr_idx++] = home_scheme[idx].attrib;
      如果 (shell_scheme[idx].method == NSS_SCHEME_FREEATTR)
	ldap_user_attr[freeattr_idx++] = shell_scheme[idx].attrib;
      如果 (gecos_scheme[idx].method == NSS_SCHEME_FREEATTR)
	ldap_user_attr[freeattr_idx++] = gecos_scheme[idx].attrib;
    }
}

/* ================================================================= */
/* Helper methods.						     */
/* ================================================================= */

内联 整数
cyg_ldap::map_ldaperr_to_errno (ULONG lerr)
{
  开关 (lerr)
    {
    情况 LDAP_SUCCESS:
      返回 NO_ERROR;
    情况 LDAP_NO_RESULTS_RETURNED:
      /* LdapMapErrorToWin32 maps LDAP_NO_RESULTS_RETURNED to ERROR_MORE_DATA,
	 which in turn is mapped to EMSGSIZE by geterrno_from_win_error.  This
	 is SO wrong, especially considering that LDAP_MORE_RESULTS_TO_RETURN
	 is mapped to ERROR_MORE_DATA as well :-P */
      返回 ENMFILE;
    默认:
      中断;
    }
  返回 geterrno_from_win_error (LdapMapErrorToWin32 (lerr));
}

内联 整数
cyg_ldap::wait (cygthread *thr)
{
  如果 (!thr)
    返回 EIO;
  如果 (cygwait (*thr, cw_infinite, cw_sig | cw_sig_restart) != WAIT_OBJECT_0)
    {
      thr->terminate_thread ();
      返回 EIO;
    }
  thr->detach ();
  返回 0;
}

/* ================================================================= */
/* Helper struct and functions for interruptible LDAP initalization. */
/* ================================================================= */

结构体 cyg_ldap_init {
  cyg_ldap *that;
  PCWSTR domain;
  布尔类型 ssl;
  ULONG ret;
};

ULONG
cyg_ldap::connect_ssl (PCWSTR domain)
{
  ULONG ret;

  如果 (!(lh = ldap_sslinitW ((PWCHAR) domain, LDAP_SSL_PORT, 1)))
    {
      debug_printf ("ldap_init(%W) error 0x%02x", domain, LdapGetLastError ());
      返回 LdapGetLastError ();
    }
  如果 ((ret = ldap_bind_s (lh, NULL, NULL, LDAP_AUTH_NEGOTIATE)) != LDAP_SUCCESS)
    debug_printf ("ldap_bind(%W) 0x%02x", domain, ret);
  否则 如果 ((ret = ldap_search_sW (lh, NULL, LDAP_SCOPE_BASE,
				  (PWCHAR) L"(objectclass=*)", rootdse_attr,
				  0, &msg))
      != LDAP_SUCCESS)
    debug_printf ("ldap_search(%W, ROOTDSE) error 0x%02x", domain, ret);
  返回 ret;
}

ULONG
cyg_ldap::connect_non_ssl (PCWSTR domain)
{
  ULONG ret;

  如果 (!(lh = ldap_initW ((PWCHAR) domain, LDAP_PORT)))
    {
      debug_printf ("ldap_init(%W) error 0x%02x", domain, LdapGetLastError ());
      返回 LdapGetLastError ();
    }
  如果 ((ret = ldap_set_option (lh, LDAP_OPT_SIGN, LDAP_OPT_ON))
      != LDAP_SUCCESS)
    debug_printf ("ldap_set_option(LDAP_OPT_SIGN) error 0x%02x", ret);
  如果 ((ret = ldap_set_option (lh, LDAP_OPT_ENCRYPT, LDAP_OPT_ON))
      != LDAP_SUCCESS)
    debug_printf ("ldap_set_option(LDAP_OPT_ENCRYPT) error 0x%02x", ret);
  如果 ((ret = ldap_bind_s (lh, NULL, NULL, LDAP_AUTH_NEGOTIATE)) != LDAP_SUCCESS)
    debug_printf ("ldap_bind(%W) 0x%02x", domain, ret);
  否则 如果 ((ret = ldap_search_sW (lh, NULL, LDAP_SCOPE_BASE,
				  (PWCHAR) L"(objectclass=*)", rootdse_attr,
				  0, &msg))
      != LDAP_SUCCESS)
    debug_printf ("ldap_search(%W, ROOTDSE) error 0x%02x", domain, ret);
  返回 ret;
}

静态 DWORD
ldap_init_thr (LPVOID param)
{
  cyg_ldap_init *cl = (cyg_ldap_init *) param;
  cl->ret = cl->ssl ? cl->that->connect_ssl (cl->domain)
		    : cl->that->connect_non_ssl (cl->domain);
  返回 0;
}

内联 整数
cyg_ldap::connect (PCWSTR domain)
{
  /* FIXME?  connect_ssl can take ages even when failing, so we're trying to
     do everything the non-SSL (but still encrypted) way. */
  cyg_ldap_init cl = { 这个, domain, 假, NO_ERROR };
  cygthread *thr = 新建 cygthread (ldap_init_thr, &cl, "ldap_init");
  返回 wait (thr) ?: map_ldaperr_to_errno (cl.ret);
}

/* ================================================================= */
/* Helper struct and functions for interruptible LDAP search.        */
/* ================================================================= */

结构体 cyg_ldap_search {
  cyg_ldap *that;
  PWCHAR base;
  ULONG scope;
  PWCHAR filter;
  PWCHAR *attrs;
  ULONG ret;
};

ULONG
cyg_ldap::search_s (PWCHAR base, ULONG scope, PWCHAR filter, PWCHAR *attrs)
{
  ULONG ret;

  如果 ((ret = ldap_search_sW (lh, base, scope, filter, attrs, 0, &msg))
      != LDAP_SUCCESS)
    debug_printf ("ldap_search_sW(%W,%W) error 0x%02x", base, filter, ret);
  返回 ret;
}

静态 DWORD
ldap_search_thr (LPVOID param)
{
  cyg_ldap_search *cl = (cyg_ldap_search *) param;
  cl->ret = cl->that->search_s (cl->base, cl->scope, cl->filter, cl->attrs);
  返回 0;
}

内联 整数
cyg_ldap::search (PWCHAR base, ULONG scope, PWCHAR filter, PWCHAR *attrs)
{
  cyg_ldap_search cl = { 这个, base, scope, filter, attrs, NO_ERROR };
  cygthread *thr = 新建 cygthread (ldap_search_thr, &cl, "ldap_search");
  返回 wait (thr) ?: map_ldaperr_to_errno (cl.ret);
}

/* ================================================================= */
/* Helper struct and functions for interruptible LDAP page search.        */
/* ================================================================= */

结构体 cyg_ldap_next_page {
  cyg_ldap *that;
  ULONG ret;
};

ULONG
cyg_ldap::next_page_s ()
{
  ULONG total;
  ULONG ret;

  做
    {
      ret = ldap_get_next_page_s (lh, srch_id, NULL, CYG_LDAP_ENUM_PAGESIZE,
				  &total, &msg);
    }
  当 (ret == LDAP_SUCCESS && ldap_count_entries (lh, msg) == 0);
  如果 (ret && ret != LDAP_NO_RESULTS_RETURNED)
    debug_printf ("ldap_result() error 0x%02x", ret);
  返回 ret;
}

静态 DWORD
ldap_next_page_thr (LPVOID param)
{
  cyg_ldap_next_page *cl = (cyg_ldap_next_page *) param;
  cl->ret = cl->that->next_page_s ();
  返回 0;
}

内联 整数
cyg_ldap::next_page ()
{
  cyg_ldap_next_page cl = { 这个, NO_ERROR };
  cygthread *thr = 新建 cygthread (ldap_next_page_thr, &cl, "ldap_next_page");
  返回 wait (thr) ?: map_ldaperr_to_errno (cl.ret);
}

/* ================================================================= */
/* Public methods.						     */
/* ================================================================= */

整数
cyg_ldap::open (PCWSTR domain)
{
  整数 ret = NO_ERROR;

  /* Already open? */
  如果 (lh)
    返回 NO_ERROR;

  如果 ((ret = connect (domain)) != NO_ERROR)
    跳转 err;
  /* Prime `ret' and fetch ROOTDSE search result. */
  ret = EIO;
  如果 (!(entry = ldap_first_entry (lh, msg)))
    {
      debug_printf ("No ROOTDSE entry for %W", domain);
      跳转 err;
    }
  如果 (!(val = ldap_get_valuesW (lh, entry, rootdse_attr[0])))
    {
      debug_printf ("No %W value for %W", rootdse_attr[0], domain);
      跳转 err;
    }
  如果 (!(def_context = wcsdup (val[0])))
    {
      debug_printf ("wcsdup(%W, %W) %d", domain, rootdse_attr[0],
					 get_errno ());
      跳转 err;
    }
  ldap_value_freeW (val);
  如果 ((val = ldap_get_valuesW (lh, entry, rootdse_attr[1])))
    {
      循环 (ULONG idx = 0; idx < ldap_count_valuesW (val); ++idx)
	如果 (!wcscmp (val[idx], LDAP_CAP_ACTIVE_DIRECTORY_OID_W))
	  {
	    isAD = 真;
	    中断;
	  }
    }
  ldap_value_freeW (val);
  val = NULL;
  ldap_msgfree (msg);
  msg = entry = NULL;
  返回 NO_ERROR;
err:
  close ();
  返回 ret;
}

空
cyg_ldap::close ()
{
  如果 (srch_id != NULL)
    ldap_search_abandon_page (lh, srch_id);
  如果 (lh)
    ldap_unbind (lh);
  如果 (msg)
    ldap_msgfree (msg);
  如果 (val)
    ldap_value_freeW (val);
  如果 (def_context)
    free (def_context);
  lh = NULL;
  msg = entry = NULL;
  val = NULL;
  def_context = NULL;
  srch_id = NULL;
  last_fetched_sid = NO_SID;
}

PWCHAR
cyg_ldap::get_string_attribute (PCWSTR name)
{
  如果 (val)
    ldap_value_freeW (val);
  val = ldap_get_valuesW (lh, entry, (PWCHAR) name);
  如果 (val)
    返回 val[0];
  返回 NULL;
}

uint32_t
cyg_ldap::get_num_attribute (PCWSTR name)
{
  PWCHAR ret = get_string_attribute (name);
  如果 (ret)
    返回 (uint32_t) wcstoul (ret, NULL, 10);
  返回 (uint32_t) -1;
}

#define ACCOUNT_FILTER_START	L"(&(|(&(objectCategory=Person)" \
				       "(objectClass=User))" \
				     "(objectClass=Group))" \
				   "(objectSid="

#define ACCOUNT_FILTER_END	L"))"

布尔类型
cyg_ldap::fetch_ad_account (PSID sid, 布尔类型 group, PCWSTR domain)
{
  WCHAR filter[大小 (ACCOUNT_FILTER_START) + 大小 (ACCOUNT_FILTER_END)
	       + 3 * SECURITY_MAX_SID_SIZE + 1];
  PWCHAR f, base = NULL;
  LONG len = (LONG) RtlLengthSid (sid);
  PBYTE s = (PBYTE) sid;
  静态 WCHAR hex_wchars[] = L"0123456789abcdef";
  tmp_pathbuf tp;

  如果 (last_fetched_sid == sid)
    返回 真;

  如果 (open (NULL) != NO_ERROR)
    返回 假;

  如果 (msg)
    {
      ldap_msgfree (msg);
      msg = entry = NULL;
    }
  如果 (val)
    {
      ldap_value_freeW (val);
      val = NULL;
    }
  f = wcpcpy (filter, ACCOUNT_FILTER_START);
  当 (len-- > 0)
    {
      *f++ = L'\\';
      *f++ = hex_wchars[*s >> 4];
      *f++ = hex_wchars[*s++ & 0xf];
    }
  wcpcpy (f, ACCOUNT_FILTER_END);
  如果 (domain)
    {
      /* FIXME:  This is a hack.  The most correct solution is probably to
         open a connection to the DC of the trusted domain.  But this always
	 takes extra time, so we're trying to avoid it.  If this results in
	 problems, we know what to do. */
      base = tp.w_get ();
      PWCHAR b = base;
      循环 (PCWSTR dotp = domain; dotp && *dotp; domain = dotp)
	{
	  dotp = wcschr (domain, L'.');
	  如果 (b > base)
	    *b++ = L',';
	  b = wcpcpy (b, L"DC=");
	  b = dotp ? wcpncpy (b, domain, dotp++ - domain) : wcpcpy (b, domain);
	}
      debug_printf ("naming context <%W>", base);
    }
  否则
    {
      /* def_context is only valid after open. */
      base = def_context;
    }
  如果 (!user_attr)
    cygheap->pg.init_ldap_user_attr ();
  attr = group ? group_attr : user_attr;
  如果 (search (base, LDAP_SCOPE_SUBTREE, filter, attr) != 0)
      返回 假;
  如果 (!(entry = ldap_first_entry (lh, msg)))
    {
      debug_printf ("No entry for %W in base %W", filter, base);
      返回 假;
    }
  last_fetched_sid = sid;
  返回 真;
}

整数
cyg_ldap::enumerate_ad_accounts (PCWSTR domain, 布尔类型 group)
{
  整数 ret;
  tmp_pathbuf tp;
  PCWSTR filter;

  close ();
  如果 ((ret = open (domain)) != NO_ERROR)
    返回 ret;

  如果 (!group)
    filter = L"(&(objectCategory=Person)"
		"(objectClass=User)"
		/* 512 == ADS_UF_NORMAL_ACCOUNT
		   Without checking this flag we'd enumerate undesired accounts
		   like, e.g., interdomain trusts. */
	        "(userAccountControl:" LDAP_MATCHING_RULE_BIT_AND ":=512)"
	        "(objectSid=*))";
  否则 如果 (!domain)
    /* From the local domain, we fetch well-known groups. */
    filter = L"(&(objectClass=Group)"
		"(objectSid=*))";
  否则
    /* From foreign domains, we don't. */
    filter = L"(&(objectClass=Group)"
		/* 1 == BUILTIN_LOCAL_GROUP */
		"(!(groupType:" LDAP_MATCHING_RULE_BIT_AND ":=1))"
		"(objectSid=*))";
  如果 (!user_attr)
    cygheap->pg.init_ldap_user_attr ();
  attr = group ? group_attr : user_attr;
  srch_id = ldap_search_init_pageW (lh, def_context, LDAP_SCOPE_SUBTREE,
				    (PWCHAR) filter, attr, 0, NULL, NULL,
				    INFINITE, CYG_LDAP_ENUM_PAGESIZE, NULL);
  如果 (srch_id == NULL)
    {
      debug_printf ("ldap_search_init_pageW(%W,%W) error 0x%02x",
		    def_context, filter, LdapGetLastError ());
      返回 map_ldaperr_to_errno (LdapGetLastError ());
    }
  返回 NO_ERROR;
}

整数
cyg_ldap::next_account (cygsid &sid)
{
  ULONG ret;
  PLDAP_BERVAL *bval;

  如果 (entry)
    {
      如果 ((entry = ldap_next_entry (lh, entry))
	  && (bval = ldap_get_values_lenW (lh, entry, (PWCHAR) L"objectSid")))
	{
	  last_fetched_sid = sid = (PSID) bval[0]->bv_val;
	  ldap_value_free_len (bval);
	  返回 NO_ERROR;
	}
      ldap_msgfree (msg);
      msg = entry = NULL;
    }
  ret = next_page ();
  如果 (ret == NO_ERROR)
    {
      如果 ((entry = ldap_first_entry (lh, msg))
	  && (bval = ldap_get_values_lenW (lh, entry, (PWCHAR) L"objectSid")))
	{
	  last_fetched_sid = sid = (PSID) bval[0]->bv_val;
	  ldap_value_free_len (bval);
	  返回 NO_ERROR;
	}
      ret = EIO;
    }
  ldap_search_abandon_page (lh, srch_id);
  srch_id = NULL;
  返回 ret;
}

#define SYSTEM_CONTAINER	L"CN=System,"

#define PSX_OFFSET_FILTER	L"(&(objectClass=trustedDomain)(name=%W))"
#define PSX_OFFSET_FILTER_FLAT	L"(&(objectClass=trustedDomain)(flatName=%W))"

/* Return UINT32_MAX on error to allow differing between not being able
   to fetch a value and a real 0 offset. */
uint32_t
cyg_ldap::fetch_posix_offset_for_domain (PCWSTR domain)
{
  WCHAR base[wcslen (def_context) + 大小 (SYSTEM_CONTAINER) / 大小 (WCHAR)];
  WCHAR filter[大小 (PSX_OFFSET_FILTER_FLAT) + wcslen (domain) + 1];

  如果 (msg)
    {
      ldap_msgfree (msg);
      msg = entry = NULL;
    }
  如果 (val)
    {
      ldap_value_freeW (val);
      val = NULL;
    }
  /* As base, use system container within default naming context to restrict
     the search to this container only. */
  wcpcpy (wcpcpy (base, SYSTEM_CONTAINER), def_context);
  /* If domain name has no dot, it's a Netbios name.  In that case, filter
     by flatName rather than by name. */
  __small_swprintf (filter, wcschr (domain, L'.') ? PSX_OFFSET_FILTER
						  : PSX_OFFSET_FILTER_FLAT,
		    domain);
  如果 (search (base, LDAP_SCOPE_ONELEVEL, filter, attr = tdom_attr) != 0)
    返回 UINT32_MAX;
  如果 (!(entry = ldap_first_entry (lh, msg)))
    {
      debug_printf ("No entry for %W in def_context %W", filter, def_context);
      返回 UINT32_MAX;
    }
  返回 get_num_attribute (tdom_attr[0]);
}

#define UXID_FILTER_GRP L"(&(objectClass=Group)" \
			   "(gidNumber=%u))"

#define UXID_FILTER_USR L"(&(objectCategory=Person)" \
			   "(objectClass=User)" \
			   "(uidNumber=%u))"

布尔类型
cyg_ldap::fetch_unix_sid_from_ad (uint32_t id, cygsid &sid, 布尔类型 group)
{
  WCHAR filter[MAX (大小 (UXID_FILTER_GRP), 大小 (UXID_FILTER_USR)) + 16];
  PLDAP_BERVAL *bval;

  如果 (msg)
    {
      ldap_msgfree (msg);
      msg = entry = NULL;
    }
  __small_swprintf (filter, group ? UXID_FILTER_GRP : UXID_FILTER_USR, id);
  如果 (search (def_context, LDAP_SCOPE_SUBTREE, filter, sid_attr) != 0)
    返回 假;
  如果 ((entry = ldap_first_entry (lh, msg))
      && (bval = ldap_get_values_lenW (lh, entry, (PWCHAR) L"objectSid")))
    {
      sid = (PSID) bval[0]->bv_val;
      ldap_value_free_len (bval);
      返回 真;
    }
  返回 假;
}

#define PSXID_FILTER_GRP L"(&(objectClass=posixGroup)" \
			    "(gidNumber=%u))"

#define PSXID_FILTER_USR L"(&(objectClass=posixAccount)" \
			    "(uidNumber=%u))"

PWCHAR
cyg_ldap::fetch_unix_name_from_rfc2307 (uint32_t id, 布尔类型 group)
{
  WCHAR filter[MAX (大小 (PSXID_FILTER_GRP), 大小 (PSXID_FILTER_USR)) + 16];

  如果 (msg)
    {
      ldap_msgfree (msg);
      msg = entry = NULL;
    }
  如果 (val)
    {
      ldap_value_freeW (val);
      val = NULL;
    }
  attr = group ? rfc2307_gid_attr : rfc2307_uid_attr;
  __small_swprintf (filter, group ? PSXID_FILTER_GRP : PSXID_FILTER_USR, id);
  如果 (search (def_context, LDAP_SCOPE_SUBTREE, filter, attr) != 0)
    返回 NULL;
  如果 (!(entry = ldap_first_entry (lh, msg)))
    {
      debug_printf ("No entry for %W in def_context %W", filter, def_context);
      返回 NULL;
    }
  返回 get_string_attribute (attr[0]);
}

uid_t
cyg_ldap::remap_uid (uid_t uid)
{
  cygsid user (NO_SID);
  PWCHAR name;
  结构体 passwd *pw;

  如果 (isAD)
    {
      如果 (fetch_unix_sid_from_ad (uid, user, 假)
	  && user != NO_SID
	  && (pw = internal_getpwsid (user, 这个)))
	返回 pw->pw_uid;
    }
  否则 如果 ((name = fetch_unix_name_from_rfc2307 (uid, 假)))
    {
      字符 *mbname = NULL;
      sys_wcstombs_alloc (&mbname, HEAP_NOTHEAP, name);
      如果 ((pw = internal_getpwnam (mbname)))
	返回 pw->pw_uid;
    }
  返回 ILLEGAL_UID;
}

gid_t
cyg_ldap::remap_gid (gid_t gid)
{
  cygsid group (NO_SID);
  PWCHAR name;
  结构体 group *gr;

  如果 (isAD)
    {
      如果 (fetch_unix_sid_from_ad (gid, group, 真)
	  && group != NO_SID
	  && (gr = internal_getgrsid (group, 这个)))
	返回 gr->gr_gid;
    }
  否则 如果 ((name = fetch_unix_name_from_rfc2307 (gid, 真)))
    {
      字符 *mbname = NULL;
      sys_wcstombs_alloc (&mbname, HEAP_NOTHEAP, name);
      如果 ((gr = internal_getgrnam (mbname)))
	返回 gr->gr_gid;
    }
  返回 ILLEGAL_GID;
}
