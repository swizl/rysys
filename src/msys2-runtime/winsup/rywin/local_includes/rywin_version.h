/* rywin_version.h: shared info for rywin

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include <rywin/version.h>

外部 "C" {
/* This is for programs that want to access the shared data. */
类 shared_info *cygwin_getshared (空);

结构体 cygwin_version_info
{
  无符号 短整型 api_major;
  无符号 短整型 api_minor;
  无符号 短整型 dll_major;
  无符号 短整型 dll_minor;
  无符号 短整型 shared_data;
  无符号 短整型 mount_registry;
  常量 字符 *dll_build_date;
  字符 shared_id[大小 (CYGWIN_VERSION_DLL_IDENTIFIER) + 64];
};

外部 cygwin_version_info cygwin_version;
外部 常量 字符 *cygwin_version_strings;
}
