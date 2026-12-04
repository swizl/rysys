/* pwdgrp.h

   Stuff common to pwd and grp handling.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#pragma once

#include "sync.h"
#include "ldap.h"
#include "miscfuncs.h"
#include "userinfo.h"

/* These functions are needed to allow searching and walking through
   the passwd and group lists */
外部 结构体 passwd *internal_getpwsid (cygpsid &, cyg_ldap * = NULL);
外部 结构体 passwd *internal_getpwsid_from_db (cygpsid &sid);
外部 结构体 passwd *internal_getpwnam (常量 字符 *, cyg_ldap * = NULL);
外部 结构体 passwd *internal_getpwuid (uid_t, cyg_ldap * = NULL);
外部 结构体 group *internal_getgrsid (cygpsid &, cyg_ldap * = NULL);
外部 结构体 group *internal_getgrsid_from_db (cygpsid &sid);
外部 结构体 group *internal_getgrgid (gid_t, cyg_ldap * = NULL);
外部 结构体 group *internal_getgrnam (常量 字符 *, cyg_ldap * = NULL);

外部 整数 internal_getgroups (整数, gid_t *, cyg_ldap *);

/* These functions are called from mkpasswd/mkgroup via rywin_internal. */
空 *setpwent_filtered (整数 enums, PCWSTR enum_tdoms);
空 *getpwent_filtered (空 *gr);
空 endpwent_filtered (空 *gr);
空 *setgrent_filtered (整数 enums, PCWSTR enum_tdoms);
空 *getgrent_filtered (空 *gr);
空 endgrent_filtered (空 *gr);

/* NOTE: The below sid members were cygsid's originally.  Don't do that.
   cygsid's are pointer based.  When adding new entries to the passwd or
   group caches, a crealloc call potenitally moves the entries and then
   the cygsid pointers point into neverneverland. */
结构体 pg_pwd
{
  结构体 passwd p;
  BYTE sid[SECURITY_MAX_SID_SIZE];
  size_t len;
};

结构体 pg_grp
{
  结构体 group g;
  BYTE sid[SECURITY_MAX_SID_SIZE];
  size_t len;
};

类 pwdgrp
{
  友元 类 pg_ent;
  友元 类 pw_ent;
  友元 类 gr_ent;

  无符号 pwdgrp_buf_elem_size;
  空 *pwdgrp_buf;
  布尔类型 (pwdgrp::*parse) ();
  UNICODE_STRING path;
  OBJECT_ATTRIBUTES attr;
  LARGE_INTEGER last_modified;
  字符 *lptr;
  ULONG curr_lines;
  ULONG max_lines;
  静态 muto pglock;

  布尔类型 parse_passwd ();
  布尔类型 parse_group ();
  字符 *add_line (字符 *);
  字符 *raw_ptr () 常量 {返回 lptr;}
  字符 *next_str (字符);
  布尔类型 next_num (无符号 长整型&);
  布尔类型 next_num (无符号 整数& i)
  {
    无符号 长整型 x;
    布尔类型 res = next_num (x);
    i = (无符号 整数) x;
    返回 res;
  }
  内联 布尔类型 next_num (整数& i)
  {
    无符号 长整型 x;
    布尔类型 res = next_num (x);
    i = (整数) x;
    返回 res;
  }
  空 *add_account_post_fetch (字符 *line, 布尔类型 lock);
  空 *add_account_from_file (cygpsid &sid);
  空 *add_account_from_file (常量 字符 *name);
  空 *add_account_from_file (uint32_t id);
  空 *add_account_from_windows (cygpsid &sid, cyg_ldap *pldap = NULL);
  空 *add_account_from_windows (常量 字符 *name, cyg_ldap *pldap = NULL);
  空 *add_account_from_windows (uint32_t id, cyg_ldap *pldap = NULL);
  空 *add_account_from_cygserver (cygpsid &sid);
  空 *add_account_from_cygserver (常量 字符 *name);
  空 *add_account_from_cygserver (uint32_t id);
  布尔类型 construct_sid_from_name (cygsid &sid, 宽字符 *name, 宽字符 *sep);
  字符 *fetch_account_from_line (fetch_user_arg_t &arg, 常量 字符 *line);
  字符 *fetch_account_from_file (fetch_user_arg_t &arg);
  字符 *fetch_account_from_windows (fetch_user_arg_t &arg,
				    布尔类型 ugid_caching = 假,
				    cyg_ldap *pldap = NULL);
  字符 *fetch_account_from_cygserver (fetch_user_arg_t &arg);

公开:
  ULONG cached_users () 常量 { 返回 curr_lines; }
  ULONG cached_groups () 常量 { 返回 curr_lines; }
  POBJECT_ATTRIBUTES file_attr () { 返回 &attr; }
  布尔类型 check_file ();

  空 init_pwd ();
  布尔类型 is_passwd () 常量 { 返回 pwdgrp_buf_elem_size == 大小 (pg_pwd); }
  pg_pwd *passwd () 常量 { 返回 (pg_pwd *) pwdgrp_buf; };
  结构体 passwd *add_user_from_cygserver (cygpsid &sid)
    { 返回 (结构体 passwd *) add_account_from_cygserver (sid); }
  结构体 passwd *add_user_from_cygserver (常量 字符 *name)
    { 返回 (结构体 passwd *) add_account_from_cygserver (name); }
  结构体 passwd *add_user_from_cygserver (uint32_t id)
    { 返回 (结构体 passwd *) add_account_from_cygserver (id); }
  结构体 passwd *add_user_from_file (cygpsid &sid)
    { 返回 (结构体 passwd *) add_account_from_file (sid); }
  结构体 passwd *add_user_from_file (常量 字符 *name)
    { 返回 (结构体 passwd *) add_account_from_file (name); }
  结构体 passwd *add_user_from_file (uint32_t id)
    { 返回 (结构体 passwd *) add_account_from_file (id); }
  结构体 passwd *add_user_from_windows (cygpsid &sid, cyg_ldap *pldap = NULL)
    { 返回 (结构体 passwd *) add_account_from_windows (sid, pldap); }
  结构体 passwd *add_user_from_windows (常量 字符 *name,
					cyg_ldap* pldap = NULL)
    { 返回 (结构体 passwd *) add_account_from_windows (name, pldap); }
  结构体 passwd *add_user_from_windows (uint32_t id, cyg_ldap *pldap = NULL)
    { 返回 (结构体 passwd *) add_account_from_windows (id, pldap); }
  结构体 passwd *find_user (cygpsid &sid);
  结构体 passwd *find_user (常量 字符 *name);
  结构体 passwd *find_user (uid_t uid);

  空 init_grp ();
  布尔类型 is_group () 常量 { 返回 pwdgrp_buf_elem_size == 大小 (pg_grp); }
  pg_grp *group () 常量 { 返回 (pg_grp *) pwdgrp_buf; };
  结构体 group *add_group_from_cygserver (cygpsid &sid)
    { 返回 (结构体 group *) add_account_from_cygserver (sid); }
  结构体 group *add_group_from_cygserver (常量 字符 *name)
    { 返回 (结构体 group *) add_account_from_cygserver (name); }
  结构体 group *add_group_from_cygserver (uint32_t id)
    { 返回 (结构体 group *) add_account_from_cygserver (id); }
  结构体 group *add_group_from_file (cygpsid &sid)
    { 返回 (结构体 group *) add_account_from_file (sid); }
  结构体 group *add_group_from_file (常量 字符 *name)
    { 返回 (结构体 group *) add_account_from_file (name); }
  结构体 group *add_group_from_file (uint32_t id)
    { 返回 (结构体 group *) add_account_from_file (id); }
  结构体 group *add_group_from_windows (cygpsid &sid, cyg_ldap *pldap = NULL)
    { 返回 (结构体 group *) add_account_from_windows (sid, pldap); }
  结构体 group *add_group_from_windows (常量 字符 *name,
					cyg_ldap *pldap = NULL)
    { 返回 (结构体 group *) add_account_from_windows (name, pldap); }
  结构体 group *add_group_from_windows (uint32_t id, cyg_ldap *pldap = NULL)
    { 返回 (结构体 group *) add_account_from_windows (id, pldap); }
  结构体 group *add_group_from_windows (fetch_acc_t &full_acc,
					cyg_ldap *pldap = NULL);
  结构体 group *find_group (cygpsid &sid);
  结构体 group *find_group (常量 字符 *name);
  结构体 group *find_group (gid_t gid);
};

类 pg_ent
{
保护:
  pwdgrp         pg;
  布尔类型           group;
  pg_pwd         pwd;
  pg_grp         grp;
  NT_readline    rl;
  cyg_ldap       cldap;
  PCHAR          buf;
  ULONG          cnt;
  ULONG          max;
  ULONG_PTR      resume;
  整数            enums;		/* ENUM_xxx values defined in sys/cygwin.h. */
  PCWSTR         enum_tdoms;
  布尔类型           from_files;
  布尔类型           from_db;
  UNICODE_STRING dom;
  枚举 {
    rewound = 0,
    from_cache,
    from_file,
    from_builtin,
    from_local,
    from_sam,
    from_ad,
    finished
  } state;

  空 clear_cache ();
  内联 布尔类型 nss_db_enum_caches () 常量 { 返回 !!(enums & ENUM_CACHE); }
  内联 布尔类型 nss_db_enum_files () 常量 { 返回 !!(enums & ENUM_FILES); }
  内联 布尔类型 nss_db_enum_builtin () 常量 { 返回 !!(enums & ENUM_BUILTIN); }
  内联 布尔类型 nss_db_enum_local () 常量 { 返回 !!(enums & ENUM_LOCAL); }
  内联 布尔类型 nss_db_enum_primary () 常量 { 返回 !!(enums & ENUM_PRIMARY); }
  内联 布尔类型 nss_db_enum_tdom (PWCHAR domain)
    {
      如果 (enums & ENUM_TDOMS_ALL)
        返回 真;
      如果 (!(enums & ENUM_TDOMS) || !enum_tdoms || !domain)
        返回 假;
      循环 (PCWSTR td = enum_tdoms; td && *td; td = wcschr (td, L'\0'))
        如果 (!wcscasecmp (td, domain))
          返回 真;
      返回 假;
    }
  虚函数 空 *enumerate_caches () = 0;
  虚函数 空 *enumerate_file ();
  虚函数 空 *enumerate_builtin ();
  虚函数 空 *enumerate_local () = 0;
  虚函数 空 *enumerate_sam ();
  虚函数 空 *enumerate_ad ();

公开:
  空 setent (布尔类型 _group, 整数 _enums = 0, PCWSTR _enum_tdoms = NULL);
  空 *getent ();
  空 endent (布尔类型 _group);
};

类 pw_ent : 公开 pg_ent
{
  空 *enumerate_caches ();
  空 *enumerate_local ();
公开:
  内联 空 setpwent (整数 _enums = 0, PCWSTR _enum_tdoms = NULL)
    { setent (假, _enums, _enum_tdoms); }
  结构体 passwd *getpwent ();
  内联 空 endpwent () { endent (假); }
};

类 gr_ent : 公开 pg_ent
{
  空 *enumerate_caches ();
  空 *enumerate_local ();
公开:
  内联 空 setgrent (整数 _enums = 0, PCWSTR _enum_tdoms = NULL)
    { setent (真, _enums, _enum_tdoms); }
  结构体 group *getgrent ();
  内联 空 endgrent () { endent (真); }
};

/* These inline methods have to be defined here so that pg_pwd and pg_grp
   are defined. */
内联 BOOL cygsid::getfrompw (常量 结构体 passwd *pw)
  { 返回 (*这个 = pw ? (PSID) ((pg_pwd *) pw)->sid : NO_SID) != NO_SID; }

内联 BOOL cygsid::getfromgr (常量 结构体 group *gr)
  { 返回 (*这个 = gr ? (PSID) ((pg_grp *) gr)->sid : NO_SID) != NO_SID; }

/* Use these functions if you just need the PSID. */
内联 PSID sidfromuid (uid_t uid, cyg_ldap *pldap)
  {
    结构体 passwd *pw = internal_getpwuid (uid, pldap);
    如果 (pw)
      返回 (PSID) ((pg_pwd *) pw)->sid;
    返回 NO_SID;
  }
内联 PSID sidfromgid (gid_t gid, cyg_ldap *pldap)
  {
    结构体 group *gr = internal_getgrgid (gid, pldap);
    如果 (gr)
      返回 (PSID) ((pg_grp *) gr)->sid;
    返回 NO_SID;
  }
