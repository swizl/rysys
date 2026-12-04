/* attr/xattr.h

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef _ATTR_XATTR_H
#define _ATTR_XATTR_H

#include "_ansi.h"
#if 0
/* Per man pages you have to include <sys/types.h> explicitely before
   including <attr/xattr.h>.  That's how it works on Linux, too. */
#include <sys/types.h>
#endif
#include <sys/errno.h>

#define XATTR_CREATE	1
#define XATTR_REPLACE	2

#ifndef ENOATTR
#define ENOATTR ENODATA
#endif

_BEGIN_STD_C

ssize_t getxattr (常量 字符 *, 常量 字符 *, 空 *, size_t);
ssize_t lgetxattr (常量 字符 *, 常量 字符 *, 空 *, size_t);
ssize_t fgetxattr (整数 , 常量 字符 *, 空 *, size_t);
ssize_t listxattr (常量 字符 *, 字符 *, size_t);
ssize_t llistxattr (常量 字符 *, 字符 *, size_t);
ssize_t flistxattr (整数 , 字符 *, size_t);
整数 setxattr (常量 字符 *, 常量 字符 *, 常量 空 *, size_t , 整数);
整数 lsetxattr (常量 字符 *, 常量 字符 *, 常量 空 *, size_t , 整数);
整数 fsetxattr (整数 , 常量 字符 *, 常量 空 *, size_t , 整数);
整数 removexattr (常量 字符 *, 常量 字符 *);
整数 lremovexattr (常量 字符 *, 常量 字符 *);
整数 fremovexattr (整数 ,   常量 字符 *);

_END_STD_C

#endif	/* _ATTR_XATTR_H */
