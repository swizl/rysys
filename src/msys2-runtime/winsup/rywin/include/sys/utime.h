/* sys/utime.h

   This software is a copyrighted work licensed under the terms of the
   Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
   details. */

#ifndef _SYS_UTIME_H
#define _SYS_UTIME_H

#ifdef __cplusplus
外部 "C" {
#endif
#include <_ansi.h>
#include <sys/types.h>

结构体 utimbuf
{
  time_t actime;
  time_t modtime;
};

整数 utime (常量 字符 *__path, 常量 结构体 utimbuf *__buf);

#ifdef __cplusplus
};
#endif

#endif /* _SYS_UTIME_H */
