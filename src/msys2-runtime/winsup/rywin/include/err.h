/* err.h

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef _ERR_H
#define _ERR_H

#include <sys/cdefs.h>
#include <stdarg.h>

__BEGIN_DECLS

外部 空 warn (常量 字符 *fmt, ...);
外部 空 warnx (常量 字符 *fmt, ...);

外部 空 err (整数 eval, 常量 字符 *fmt, ...) 属性 ((不返回));
外部 空 errx (整数 eval, 常量 字符 *fmt, ...) 属性 ((不返回));

外部 空 vwarn (常量 字符 *fmt, va_list ap);
外部 空 vwarnx (常量 字符 *fmt, va_list ap);

外部 空 verr (整数 eval, 常量 字符 *fmt, va_list ap) 属性 ((不返回));
外部 空 verrx (整数 eval, 常量 字符 *fmt, va_list ap) 属性 ((不返回));

__END_DECLS

#endif /* _ERR_H */
