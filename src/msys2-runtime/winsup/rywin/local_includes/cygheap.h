/* cygheap.h: Cygwin heap manager.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "clock.h"
#include "cygheap_malloc.h"
#include "pwdgrp.h"

#define incygheap(s) (cygheap && ((char *) (s) >= (char *) cygheap) && ((char *) (s) <= ((char *) cygheap_max)))

结构体 _cmalloc_entry
{
  联合体
  {
    无符号 b;
    字符 *ptr;
  };
  结构体 _cmalloc_entry *prev;
  字符 data[0];
};

结构体 cygheap_root_mount_info
{
  字符 posix_path[CYG_MAX_PATH];
  无符号 posix_pathlen;
  字符 native_path[CYG_MAX_PATH];
  无符号 native_pathlen;
  布尔类型 caseinsensitive;
};

/* CGF: FIXME This doesn't belong here */

类 cygheap_root
{
  /* Root directory information.
     This is used after a chroot is called. */
  结构体 cygheap_root_mount_info *m;

公开:
  布尔类型 posix_ok (常量 字符 *path)
  {
    如果 (!m)
      返回 1;
    返回 path_prefix_p (m->posix_path, path, m->posix_pathlen,
			  m->caseinsensitive);
  }
  布尔类型 ischroot_native (常量 字符 *path)
  {
    如果 (!m)
      返回 1;
    返回 strncasematch (m->native_path, path, m->native_pathlen)
	    && (path[m->native_pathlen] == '\\' || !path[m->native_pathlen]);
  }
  常量 字符 *unchroot (常量 字符 *path)
  {
    如果 (!m)
      返回 path;
    常量 字符 *p = path + m->posix_pathlen;
    如果 (!*p)
      p = "/";
    返回 p;
  }
  布尔类型 exists () {返回 !!m;}
  空 set (常量 字符 *, 常量 字符 *, 布尔类型);
  size_t posix_length () 常量 { 返回 m->posix_pathlen; }
  常量 字符 *posix_path () 常量 { 返回 m->posix_path; }
  size_t native_length () 常量 { 返回 m->native_pathlen; }
  常量 字符 *native_path () 常量 { 返回 m->native_path; }
};

枚举 homebodies
{
  CH_HOMEDRIVE,
  CH_HOMEPATH,
  CH_HOME
};

类 cygheap_user
{
  /* Extendend user information.
     The information is derived from the internal_getlogin call
     when on a NT system. */
  字符  *pname;		/* user's name */
  字符  *plogsrv;       /* Logon server, may be FQDN */
  字符  *pdomain;       /* Logon domain of the user */
  字符  *homedrive;	/* User's home drive */
  字符  *homepath;	/* User's home path */
  字符  *psystemroot;	/* Value of SYSTEMROOT */
  字符  *pwinname;	/* User's name as far as Windows knows it */
  字符  *puserprof;	/* User profile */
  cygsid effec_cygsid;  /* buffer for user's SID */
  cygsid saved_cygsid;  /* Remains intact even after impersonation */
公开:
  uid_t saved_uid;      /* Remains intact even after impersonation */
  gid_t saved_gid;      /* Ditto */
  uid_t real_uid;       /* Remains intact on seteuid, replaced by setuid */
  gid_t real_gid;       /* Ditto */
  user_groups groups;   /* Primary and supp SIDs */

  HANDLE external_token;	 /* token from set_impersonation_token call */
  HANDLE internal_token;	 /* password-less token fetched in seteuid */
  HANDLE curr_primary_token;	 /* Just a copy of external or internal token */
  HANDLE curr_imp_token;	 /* impersonation token derived from primary
				    token */
  布尔类型 ext_token_is_restricted;  /* external_token is restricted token */
  布尔类型 curr_token_is_restricted; /* curr_primary_token is restricted token */
  布尔类型 setuid_to_restricted;     /* switch to restricted token by setuid () */

  /* CGF 2002-06-27.  I removed the initializaton from this constructor
     since this class is always allocated statically.  That means that everything
     is zero anyway so there is no need to initialize it to zero.  Since the
     token initialization is always handled during process startup as well,
     I've removed the constructor entirely.  Please reinstate this if this
     situation ever changes.
  cygheap_user () : pname (NULL), plogsrv (NULL), pdomain (NULL),
		    homedrive (NULL), homepath (NULL),
		    token (INVALID_HANDLE_VALUE) {}
  */

  ~cygheap_user ();

  空 init ();
  空 set_name (常量 字符 *new_name);
  常量 字符 *name () 常量 { 返回 pname; }

  常量 字符 *env_logsrv (常量 字符 *, size_t);
  常量 字符 *env_homepath (常量 字符 *, size_t);
  常量 字符 *env_homedrive (常量 字符 *, size_t);
  常量 字符 *env_userprofile (常量 字符 *, size_t);
  常量 字符 *env_domain (常量 字符 *, size_t);
  常量 字符 *env_name (常量 字符 *, size_t);
  常量 字符 *env_systemroot (常量 字符 *, size_t);

  常量 字符 *logsrv ()
  {
    常量 字符 *p = env_logsrv ("LOGONSERVER=", 大小 ("LOGONSERVER=") - 1);
    返回 (p == almost_null) ? NULL : p;
  }
  常量 字符 *winname ()
  {
    常量 字符 *p = env_name ("USERNAME=", 大小 ("USERNAME=") - 1);
    返回 (p == almost_null) ? NULL : p;
  }
  常量 字符 *domain ()
  {
    常量 字符 *p = env_domain ("USERDOMAIN=", 大小 ("USERDOMAIN=") - 1);
    返回 (p == almost_null) ? NULL : p;
  }
  空 set_sid (PSID new_sid) { effec_cygsid = new_sid;}
  空 set_saved_sid () { saved_cygsid = effec_cygsid; }
  cygpsid &sid () { 返回 effec_cygsid; }
  cygpsid &saved_sid () { 返回 saved_cygsid; }
  常量 字符 *ontherange (homebodies what, 结构体 passwd * = NULL);
#define NO_IMPERSONATION NULL
  布尔类型 issetuid () 常量 { 返回 curr_imp_token != NO_IMPERSONATION; }
  HANDLE primary_token () { 返回 curr_primary_token; }
  HANDLE imp_token () { 返回 curr_imp_token; }
  空 deimpersonate ()
  {
    RevertToSelf ();
  }
  布尔类型 reimpersonate ()
  {
    如果 (issetuid ())
      返回 ImpersonateLoggedOnUser (primary_token ());
    返回 真;
  }
  布尔类型 has_impersonation_tokens ()
    { 返回 external_token != NO_IMPERSONATION
	     || internal_token != NO_IMPERSONATION
	     || curr_primary_token != NO_IMPERSONATION; }
  空 close_impersonation_tokens ()
  {
    如果 (curr_imp_token != NO_IMPERSONATION)
      CloseHandle (curr_imp_token);
    如果 (external_token != NO_IMPERSONATION)
      CloseHandle (external_token);
    如果 (internal_token != NO_IMPERSONATION)
      CloseHandle (internal_token);
  }
  PWCHAR get_windows_id (PWCHAR buf)
  {
    返回 effec_cygsid.string (buf);
  }
  字符 *get_windows_id (字符 *buf)
  {
    返回 effec_cygsid.string (buf);
  }

  常量 字符 *test_uid (字符 *&, 常量 字符 *, size_t);
};

/* cwd cache stuff.  */

/* This class is used to store the CWD.  The CWD storage in the
   RTL_USER_PROCESS_PARAMETERS block is only an afterthought now.  The actual
   CWD storage is a FAST_CWD structure which is allocated on the process heap.
   The new method only requires minimal locking and it's much more multi-thread
   friendly.  Presumably it minimizes contention when accessing the CWD.
   The class fcwd_access_t is supposed to encapsulate the gory implementation
   details depending on OS version from the calling functions.
   The layout of all structures has been tested on 32 and 64 bit. */
类 fcwd_access_t {
  LONG           ReferenceCount;	/* Only release when this is 0. */
  HANDLE         DirectoryHandle;
  ULONG          OldDismountCount;	/* Reflects the system DismountCount
					   at the time the CWD has been set. */
  UNICODE_STRING Path;			/* Path's Buffer member always refers
					   to the following Buffer array. */
  LONG           FSCharacteristics;	/* Taken from FileFsDeviceInformation */
  /* fcwd_access_t is dynamically allocated with a size of
     sizeof(fcwd_access_t) + cwd.Length.  Preallocating 2 chars
     here allows to append a trailing backslash and NUL. */
  WCHAR          Buffer[2] __attribute ((aligned (8)));

公开:
  空 CopyPath (UNICODE_STRING &target);
  空 Free (PVOID heap);
  空 FillIn (HANDLE dir, PUNICODE_STRING name, ULONG old_dismount_count);
  静态 空 SetDirHandleFromBufferPointer (PWCHAR buf_p, HANDLE dir);
};

类 cwdstuff
{
私有:
  字符 *posix;
  HANDLE dir;
  DWORD drive_length;
  整数 error;		/* This contains an errno number which corresponds
			   to the problem with this path when trying to start
			   a native Win32 application.  See cwdstuff::set for
			   how it gets set.  See child_info_spawn::worker for how
			   it's evaluated. */

  友元 类 fcwd_access_t;
  /* fast_cwd_ptr is a pointer to the global RtlpCurDirRef pointer in
     ntdll.dll pointing to the FAST_CWD structure which constitutes the CWD.
     Unfortunately RtlpCurDirRef is not exported from ntdll.dll. */
  fcwd_access_t **fast_cwd_ptr;
  空 override_win32_cwd (布尔类型 init, ULONG old_dismount_count);

公开:
  UNICODE_STRING win32;
  静态 SRWLOCK NO_COPY cwd_lock;

  静态 空 acquire_read () { AcquireSRWLockShared (&cwd_lock); }
  静态 空 release_read () { ReleaseSRWLockShared (&cwd_lock); }
  静态 空 acquire_write () { AcquireSRWLockExclusive (&cwd_lock); }
  静态 空 release_write () { ReleaseSRWLockExclusive (&cwd_lock); }
  常量 字符 *get_posix () 常量 { 返回 posix; };
  空 reset_posix (宽字符 *w_cwd);
  字符 *get (字符 *buf, 整数 need_posix = 1, 整数 with_chroot = 0,
	     无符号 ulen = NT_MAX_PATH);
  PWCHAR get (PWCHAR buf, 无符号 buflen = NT_MAX_PATH)
  {
    acquire_read ();
    buf[0] = L'\0';
    wcsncat (buf, win32.Buffer, buflen - 1);
    release_read ();
    返回 buf;
  }
  HANDLE get_handle () { 返回 dir; }
  DWORD get_drive (字符 * dst)
  {
    acquire_read ();
    DWORD ret = sys_wcstombs (dst, NT_MAX_PATH, win32.Buffer, drive_length);
    release_read ();
    返回 ret;
  }
  整数 get_error () 常量 { 返回 error; }
  常量 字符 *get_error_desc () 常量;
  空 init ();
  整数 set (path_conv *, 常量 字符 *);
};

#ifdef DEBUGGING
结构体 cygheap_debug
{
  handle_list starth;
  handle_list freeh[500];
};
#endif

结构体 cygheap_locale
{
  mbtowc_p mbtowc;
};

结构体 user_heap_info
{
  空 *base;
  空 *ptr;
  空 *top;
  空 *max;
  SIZE_T chunk;
  空 *sbrk (ptrdiff_t);
  空 init ();
};

/* This info is maintained for /proc/<PID>/maps ONLY! */
结构体 shared_region_info
{
  空 *cygwin_shared_addr;
  空 *user_shared_addr;
  空 *myself_shared_addr;
  空 *console_shared_addr;
};

类 cygheap_domain_info
{
  PWCHAR pdom_name;
  PWCHAR pdom_dns_name;
  cygsid pdom_sid;

  PWCHAR adom_name;
  cygsid adom_sid;

  PDS_DOMAIN_TRUSTSW tdom;
  ULONG tdom_count;

  PWCHAR rfc2307_domain_buf;

公开:
  布尔类型 init ();

  内联 PCWSTR primary_flat_name () 常量 { 返回 pdom_name; }
  内联 PCWSTR primary_dns_name () 常量 { 返回 pdom_dns_name; }
  内联 cygsid &primary_sid () { 返回 pdom_sid; }

  内联 布尔类型 member_machine () 常量 { 返回 pdom_sid != NO_SID; }

  内联 PCWSTR account_flat_name () 常量 { 返回 adom_name; }
  内联 cygsid &account_sid () { 返回 adom_sid; }

  内联 PDS_DOMAIN_TRUSTSW trusted_domain (ULONG idx) 常量
    { 返回 (idx < tdom_count) ? tdom + idx : NULL; }
  PDS_DOMAIN_TRUSTSW add_domain (PCWSTR, PSID);

  内联 PWCHAR get_rfc2307_domain () 常量
    { 返回 rfc2307_domain_buf ?: NULL; }
};

#define NSS_SEPARATOR_STRING	L"+"
#define NSS_SEPARATOR_CHAR	(NSS_SEPARATOR_STRING[0])

类 cygheap_pwdgrp
{
公开:
  枚举 nss_scheme_method {
    NSS_SCHEME_FALLBACK = 0,
    NSS_SCHEME_WINDOWS,
    NSS_SCHEME_CYGWIN,
    NSS_SCHEME_UNIX,
    NSS_SCHEME_DESC,
    NSS_SCHEME_PATH,
    NSS_SCHEME_FREEATTR,
    NSS_SCHEME_ENV
  };
  结构体 nss_scheme_t {
    nss_scheme_method	method;
    PWCHAR		attrib;
  };
私有:
  布尔类型		nss_inited;
  uint32_t	pwd_src;
  uint32_t	grp_src;
  布尔类型		caching;

#define NSS_SCHEME_MAX	4
  nss_scheme_t	home_scheme[NSS_SCHEME_MAX];
  nss_scheme_t	shell_scheme[NSS_SCHEME_MAX];
  nss_scheme_t	gecos_scheme[NSS_SCHEME_MAX];

  uint32_t	enums;
  PWCHAR	enum_tdoms;

  空 nss_init_line (常量 字符 *line);
  空 _nss_init ();

公开:
  结构体 {
    pwdgrp cygserver;
    pwdgrp file;
    pwdgrp win;
  } pwd_cache;
  结构体 {
    pwdgrp cygserver;
    pwdgrp file;
    pwdgrp win;
  } grp_cache;

  空 init ();

  /* Implemented in ldap.cc */
  PWCHAR *ldap_user_attr;
  空 init_ldap_user_attr ();

  内联 空 nss_init () { 如果 (!nss_inited) _nss_init (); }
  内联 布尔类型 nss_pwd_files () 常量 { 返回 !!(pwd_src & NSS_SRC_FILES); }
  内联 布尔类型 nss_pwd_db () 常量 { 返回 !!(pwd_src & NSS_SRC_DB); }
  内联 整数  nss_pwd_src () 常量 { 返回 pwd_src; } /* CW_GETNSS_PWD_SRC */
  内联 布尔类型 nss_grp_files () 常量 { 返回 !!(grp_src & NSS_SRC_FILES); }
  内联 布尔类型 nss_grp_db () 常量 { 返回 !!(grp_src & NSS_SRC_DB); }
  内联 整数  nss_grp_src () 常量 { 返回 grp_src; } /* CW_GETNSS_GRP_SRC */
  内联 布尔类型 nss_cygserver_caching () 常量 { 返回 caching; }
  内联 空 nss_disable_cygserver_caching () { caching = 假; }

  字符 *get_home (cyg_ldap *pldap, cygpsid &sid, PCWSTR dom, PCWSTR dnsdomain,
		  PCWSTR name, 布尔类型 fq);
  字符 *get_home (结构体 _USER_INFO_3 *ui, cygpsid &sid, PCWSTR dom,
		  PCWSTR name, 布尔类型 fq);

  字符 *get_shell (cyg_ldap *pldap, cygpsid &sid, PCWSTR dom, PCWSTR dnsdomain,
		   PCWSTR name, 布尔类型 fq);
  字符 *get_shell (结构体 _USER_INFO_3 *ui, cygpsid &sid, PCWSTR dom,
		   PCWSTR name, 布尔类型 fq);

  字符 *get_gecos (cyg_ldap *pldap, cygpsid &sid, PCWSTR dom, PCWSTR dnsdomain,
		   PCWSTR name, 布尔类型 fq);
  字符 *get_gecos (结构体 _USER_INFO_3 *ui, cygpsid &sid, PCWSTR dom,
		   PCWSTR name, 布尔类型 fq);

  内联 整数 nss_db_enums () 常量 { 返回 enums; }
  内联 PCWSTR nss_db_enum_tdoms () 常量 { 返回 enum_tdoms; }
};

类 cygheap_ugid_cache
{
  结构体 idmap {
    uint32_t nfs_id;
    uint32_t cyg_id;
  };
  类 idmaps {
    uint32_t _cnt;
    uint32_t _max;
    idmap *_map;
  公开:
    uint32_t get (uint32_t id) 常量
    {
      循环 (uint32_t i = 0; i < _cnt; ++i)
	如果 (_map[i].nfs_id == id)
	  返回 _map[i].cyg_id;
      返回 (uint32_t) -1;
    }
    uint32_t reverse_get (uint32_t id) 常量
    {
      循环 (uint32_t i = 0; i < _cnt; ++i)
	如果 (_map[i].cyg_id == id)
	  返回 _map[i].nfs_id;
      返回 (uint32_t) -1;
    }
    空 add (uint32_t nfs_id, uint32_t cyg_id)
    {
      如果 (_cnt >= _max)
	_map = (idmap *) crealloc (_map, (_max += 10) * 大小 (*_map));
      _map[_cnt].nfs_id = nfs_id;
      _map[_cnt].cyg_id = cyg_id;
      ++_cnt;
    }
  };
  idmaps uids;
  idmaps gids;

公开:
  uid_t get_uid (uid_t uid) 常量 { 返回 uids.get (uid); }
  gid_t get_gid (gid_t gid) 常量 { 返回 gids.get (gid); }
  uid_t reverse_get_uid (uid_t uid) 常量 { 返回 uids.reverse_get (uid); }
  gid_t reverse_get_gid (gid_t gid) 常量 { 返回 gids.reverse_get (gid); }
  空 add_uid (uid_t nfs_uid, uid_t cyg_uid) { uids.add (nfs_uid, cyg_uid); }
  空 add_gid (gid_t nfs_gid, gid_t cyg_gid) { gids.add (nfs_gid, cyg_gid); }
};

结构体 hook_chain
{
  空 **loc;
  常量 空 *func;
  结构体 hook_chain *next;
};

结构体 mini_cygheap
{
  cygheap_locale locale;
};

#define NBUCKETS 32

结构体 threadlist_t
{
  结构体 _cygtls *thread;
  HANDLE mutex;			/* Used to avoid accessing tls area of
				   deleted thread.  See comment in
				   cygheap::remove_tls for a description. */
};

结构体 init_cygheap: 公开 mini_cygheap
{
私有:
  静态 SRWLOCK cygheap_protect;
公开:
  _cmalloc_entry *chain;
  字符 *buckets[NBUCKETS];
  UNICODE_STRING installation_root;
  WCHAR installation_root_buf[PATH_MAX];
  UNICODE_STRING installation_dir;
  WCHAR installation_dir_buf[PATH_MAX];
  UNICODE_STRING installation_key;
  WCHAR installation_key_buf[18];
  cygheap_root root;
  cygheap_domain_info dom;
  cygheap_pwdgrp pg;
  cygheap_ugid_cache ugid_cache;
  cygheap_user user;
  user_heap_info user_heap;
  shared_region_info shared_regions;
  mode_t umask;
  LONG rlim_as_id;
  无符号 长整型 rlim_core;
  HANDLE console_h;
  cwdstuff cwd;
  dtable fdtab;
#ifdef DEBUGGING
  cygheap_debug debug;
#endif
  结构体 sigaction *sigs;

  fhandler_termios *ctty;	/* Current tty */
  threadlist_t *threadlist;
  uint32_t sthreads;
  pid_t pid;			/* my pid */
  结构体 {			/* Equivalent to using LIST_HEAD. */
    结构体 inode_t *lh_first;
  } inode_list;			/* Global inode pointer for adv. locking. */
  hook_chain hooks;
  空 close_ctty ();
  空 init_installation_root ();
  空 init_tls_list ();;
  空 add_tls (_cygtls *);
  HANDLE remove_tls (_cygtls *);
  threadlist_t *find_tls (_cygtls *);
  threadlist_t *find_tls (整数, 布尔类型&);
  sigset_t compute_sigblkmask ();
  空 unlock_tls (threadlist_t *t) { 如果 (t) ReleaseMutex (t->mutex); }
  内联 空 lock () { AcquireSRWLockExclusive (&cygheap_protect); }
  内联 空 unlock () { ReleaseSRWLockExclusive (&cygheap_protect); }
};


#define _CYGHEAPSIZE_SLOP (128 * 1024)
#define CYGHEAPSIZE (sizeof (init_cygheap) + (20000 * sizeof (fhandler_union)) + _CYGHEAPSIZE_SLOP)
#define CYGHEAPSIZE_MIN (sizeof (init_cygheap) + (10000 * sizeof (fhandler_union)))

外部 init_cygheap *cygheap;
外部 空 *cygheap_max;

类 cygheap_fdmanip
{
 保护:
  整数 fd;
  布尔类型 locked;
 公开:
  cygheap_fdmanip (): fd (-1), locked (假) {}
  虚函数 ~cygheap_fdmanip ()
  {
    如果 (locked)
      cygheap->fdtab.unlock ();
  }
  虚函数 空 release () { cygheap->fdtab.release (fd); }
  运算符 整数 &() {返回 fd;}
  运算符 fhandler_base* () {返回 cygheap->fdtab[fd];}
  运算符 fhandler_socket* () 常量 {返回 重新解释转换<fhandler_socket *> (cygheap->fdtab[fd]);}
  运算符 fhandler_pipe* () 常量 {返回 重新解释转换<fhandler_pipe *> (cygheap->fdtab[fd]);}
  空 运算符 = (fhandler_base *fh) {cygheap->fdtab.set_fhandler (fd, fh);}
  fhandler_base *运算符 -> () 常量 {返回 cygheap->fdtab[fd];}
  布尔类型 isopen () 常量
  {
    如果 (cygheap->fdtab[fd])
      返回 真;
    set_errno (EBADF);
    返回 假;
  }
};

类 cygheap_fdnew : 公开 cygheap_fdmanip
{
 公开:
  cygheap_fdnew (整数 seed_fd = -1, 布尔类型 lockit = 真)
  {
    如果 (lockit)
      cygheap->fdtab.lock ();
    如果 (seed_fd < 0)
      fd = cygheap->fdtab.find_unused_handle ();
    否则
      fd = cygheap->fdtab.find_unused_handle (seed_fd + 1);
    如果 (fd >= 0)
      locked = lockit;
    否则
      {
	/* errno set by find_unused_handle */
	如果 (lockit)
	  cygheap->fdtab.unlock ();
	locked = 假;
      }
  }
  ~cygheap_fdnew ()
  {
    如果 (cygheap->fdtab[fd])
      cygheap->fdtab[fd]->inc_refcnt ();
  }
  空 运算符 = (fhandler_base *fh) {cygheap->fdtab.set_fhandler (fd, fh);}
};

类 cygheap_fdget : 公开 cygheap_fdmanip
{
  fhandler_base *fh;
公开:
  cygheap_fdget (整数 fd, 布尔类型 lockit = 假, 布尔类型 do_set_errno = 真)
  {
    如果 (lockit)
      cygheap->fdtab.lock ();
    如果 (fd >= 0 && fd < (整数) cygheap->fdtab.size && cygheap->fdtab[fd] != NULL)
      {
	这个->fd = fd;
	locked = lockit;
	fh = cygheap->fdtab[fd];
	fh->inc_refcnt ();
      }
    否则
      {
	这个->fd = -1;
	如果 (do_set_errno)
	  set_errno (EBADF);
	如果 (lockit)
	  cygheap->fdtab.unlock ();
	locked = 假;
	fh = NULL;
      }
  }
  ~cygheap_fdget ()
  {
    如果 (fh && fh->dec_refcnt () <= 0)
      {
	debug_only_printf ("deleting fh %p", fh);
	删除 fh;
      }
  }
  空 release () { cygheap->fdtab.release (fd); }
};

类 cygheap_fdenum : 公开 cygheap_fdmanip
{
 公开:
  cygheap_fdenum (布尔类型 lockit = 假)
  {
    locked = lockit;
    如果 (lockit)
      cygheap->fdtab.lock ();
    fd = -1;
  }
  整数 next ()
  {
    当 (++fd < (整数) cygheap->fdtab.size)
      如果 (cygheap->fdtab[fd] != NULL)
	返回 fd;
    返回 -1;
  }
  空 rewind ()
  {
    fd = -1;
  }
};

空 cygheap_fixup_in_child (布尔类型);
空 cygheap_init ();
空 setup_cygheap ();
