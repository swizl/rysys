/* sys/vfs.h

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef _SYS_VFS_H_
#define _SYS_VFS_H_

结构体 statfs {
   长整型    f_type;     /* type of filesystem */
   长整型    f_bsize;    /* optimal transfer block size */
   长整型    f_blocks;   /* total data blocks in file system */
   长整型    f_bfree;    /* free blocks in fs */
   长整型    f_bavail;   /* free blocks avail to non-superuser */
   长整型    f_files;    /* total file nodes in file system */
   长整型    f_ffree;    /* free file nodes in fs */
   长整型    f_fsid;     /* file system id */
   长整型    f_namelen;  /* maximum length of filenames */
   长整型    f_spare[6]; /* spare for later */
};

#ifdef __cplusplus
外部 "C" {
#endif /* __cplusplus */

整数 statfs (常量 字符 *__path, 结构体 statfs *__buf);
整数 fstatfs (整数 __fd, 结构体 statfs *__buf);

#ifdef __cplusplus
};
#endif /* __cplusplus */

#endif /*_SYS_VFS_H_*/
