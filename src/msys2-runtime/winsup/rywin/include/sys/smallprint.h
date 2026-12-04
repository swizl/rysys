/* sys/smallprint.h

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef _SYS_SMALLPRINT_H
#define _SYS_SMALLPRINT_H

#include <stdarg.h>

#ifdef __cplusplus
外部 "C" {
#endif

整数 __small_sprintf (字符 *__dst, 常量 字符 *__fmt, ...);
整数 __small_vsprintf (字符 *__dst, 常量 字符 *__fmt, va_list __ap);

#ifdef __cplusplus
};
#endif

#endif /* _SYS_SMALLPRINT_H */
