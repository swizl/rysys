/* sys/statvfs.h

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef _SYS_STATVFS_H_
#define _SYS_STATVFS_H_

#include <sys/types.h>

#define ST_RDONLY 0x80000	/* equals FILE_READ_ONLY_VOLUME */
#define ST_NOSUID 0		/* Looking for that bit should always fail. */

结构体 statvfs {
   无符号 长整型    f_bsize;    /* file system block size */
   无符号 长整型    f_frsize;   /* fragment size */
   fsblkcnt_t	    f_blocks;   /* size of fs in f_frsize units */
   fsblkcnt_t	    f_bfree;    /* free blocks in fs */
   fsblkcnt_t	    f_bavail;   /* free blocks avail to non-superuser */
   fsfilcnt_t	    f_files;    /* total file nodes in file system */
   fsfilcnt_t	    f_ffree;    /* free file nodes in fs */
   fsfilcnt_t	    f_favail;   /* avail file nodes in fs */
   无符号 长整型    f_fsid;     /* file system id */
   无符号 长整型    f_flag;	/* mount flags */
   无符号 长整型    f_namemax;  /* maximum length of filenames */
};

#ifdef __cplusplus
外部 "C" {
#endif /* __cplusplus */

整数 statvfs (常量 字符 *__path, 结构体 statvfs *__buf);
整数 fstatvfs (整数 __fd, 结构体 statvfs *__buf);

#ifdef __cplusplus
};
#endif /* __cplusplus */

#endif /*_SYS_STATVFS_H_*/
