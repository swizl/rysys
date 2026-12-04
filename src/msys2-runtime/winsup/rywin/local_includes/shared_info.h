/* shared_info.h: shared info for cygwin

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "tty.h"
#include "security.h"
#include "mtinfo.h"
#include "limits.h"
#include "mount.h"
#include "loadavg.h"

#define CURR_USER_MAGIC 0xab1fcce8U

类 user_info
{
  空 initialize ();
公开:
  LONG version;
  DWORD cb;
  布尔类型 warned_msdos;
  布尔类型 warned_notty;
  布尔类型 warned_nonativesyms;
  mount_info mountinfo;
  友元 空 dll_crt0_1 (空 *);
  静态 空 create (布尔类型);
};

/******** Shared Info ********/
/* Data accessible to all tasks */


#define CURR_SHARED_MAGIC 0x205f4579U

#define USER_VERSION   1

/* NOTE: Do not make gratuitous changes to the names or organization of the
   below class.  The layout is checksummed to determine compatibility between
   different cygwin versions. */
类 shared_info
{
  LONG version;
  DWORD cb;
 公开:
  tty_list tty;
  HWND cons_hwnd[MAX_CONS_DEV];
  LONG last_used_bindresvport;
  DWORD obcaseinsensitive;
  mtinfo mt;
  loadavginfo loadavg;
  LONG pid_src;
  LONG forkable_hardlink_support;

  空 initialize ();
  空 init_obcaseinsensitive ();
  无符号 heap_chunk_size ();
  静态 空 create ();
};

外部 shared_info *cygwin_shared;
外部 user_info *user_shared;
#define mount_table (&(user_shared->mountinfo))
外部 HANDLE cygwin_user_h;

枚举 shared_locations
{
  SH_CYGWIN_SHARED,
  SH_USER_SHARED,
  SH_MYSELF,
  SH_SHARED_CONSOLE,
  SH_TOTAL_SIZE,
  SH_JUSTCREATE,
  SH_JUSTOPEN

};

空 memory_init ();
空 shared_destroy ();

#define shared_align_past(p) \
  ((char *) (system_info.dwAllocationGranularity * \
	     (((DWORD) ((p) + 1) + system_info.dwAllocationGranularity - 1) / \
	      system_info.dwAllocationGranularity)))

HANDLE get_shared_parent_dir ();
HANDLE get_session_parent_dir ();
字符 *shared_name (字符 *, 常量 字符 *, 整数);
WCHAR *shared_name (WCHAR *, 常量 WCHAR *, 整数);
空 *open_shared (常量 WCHAR *, 整数, HANDLE&, DWORD,
		   shared_locations, PSECURITY_ATTRIBUTES = &sec_all,
		   DWORD = FILE_MAP_READ | FILE_MAP_WRITE);
空 *open_shared (常量 WCHAR *, 整数, HANDLE&, DWORD,
		   shared_locations, 布尔类型 &, PSECURITY_ATTRIBUTES = &sec_all,
		   DWORD = FILE_MAP_READ | FILE_MAP_WRITE);
外部 空 user_shared_create (布尔类型 reinit);
