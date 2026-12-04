/* mntent.h

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef _MNTENT_H
#define _MNTENT_H

#ifdef __cplusplus
外部 "C" {
#endif

结构体 mntent
{
  字符 *mnt_fsname;
  字符 *mnt_dir;
  字符 *mnt_type;
  字符 *mnt_opts;
  整数 mnt_freq;
  整数 mnt_passno;
};

#ifndef _NOMNTENT_FUNCS
#include <stdio.h>
FILE *setmntent (常量 字符 *__filep, 常量 字符 *__type);
结构体 mntent *getmntent (FILE *__filep);
结构体 mntent *getmntent_r (FILE *, 结构体 mntent *, 字符 *, 整数);
整数 endmntent (FILE *__filep);
#endif

#ifndef _NOMNTENT_MACROS

#include <paths.h>

/* The following two defines are deprecated.  Use the equivalent
   names from paths.h instead. */
#ifndef MNTTAB
#define MNTTAB _PATH_MNTTAB
#endif
/* This next file does exist, but the implementation of these
   functions does not actually use it.
   However, applications need the define to pass to setmntent().
*/
#ifndef MOUNTED
#define MOUNTED _PATH_MOUNTED
#endif

#endif /* !_NOMNTENT_MACROS */

#ifdef __cplusplus
};
#endif

#endif /* _MNTENT_H */
