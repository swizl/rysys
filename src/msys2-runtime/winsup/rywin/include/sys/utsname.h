/* sys/utsname.h

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef _SYS_UTSNAME_H
#define _SYS_UTSNAME_H

#ifdef __cplusplus
外部 "C" {
#endif

#define _UTSNAME_LENGTH 65

结构体 utsname
{
  字符 sysname[_UTSNAME_LENGTH + 1];
  字符 nodename[_UTSNAME_LENGTH];
  字符 release[_UTSNAME_LENGTH];
  字符 version[_UTSNAME_LENGTH];
  字符 machine[_UTSNAME_LENGTH];
#if __GNU_VISIBLE
  字符 domainname[_UTSNAME_LENGTH];
#else
  字符 __domainname[_UTSNAME_LENGTH];
#endif
};

整数 uname (结构体 utsname *);

#ifdef __cplusplus
}
#endif

#endif
