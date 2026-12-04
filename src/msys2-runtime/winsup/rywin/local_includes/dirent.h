/* dirent.h: define struct __DIR

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef _CYGWIN_DIRENT_H
#define _CYGWIN_DIRENT_H

#include_next <dirent.h>

#define __DIRENT_COOKIE 0xcdcd8484

结构体 __DIR
{
  /* This is first to set alignment in non _LIBC case.  */
  无符号 长整型	__d_cookie;
  结构体 dirent	*__d_dirent;
  字符		*__d_dirname;		/* use for internal caching */
  __int32_t	 __d_position;		/* used by telldir/seekdir */
  整数		 __d_fd;
  uintptr_t	 __d_internal;
  空		*__handle;
  空		*__fh;
  无符号	 __flags;
};

#endif /* _CYGWIN_DIRENT_H */
