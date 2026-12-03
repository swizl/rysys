/* path.h

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef _PATH_H_
#define _PATH_H_

结构体 mnt_t
{
  字符 *native;
  字符 *posix;
  无符号 flags;
};

字符 *转换路径 (常量 字符 *s, ...);
字符 *相对转换路径 (常量 字符 *cwd, 常量 字符 *s, ...);
布尔类型 是可执行文件 (HANDLE);
布尔类型 是符号链接 (HANDLE);
布尔类型 readlink (HANDLE, 字符 *, size_t);
整数 取字 (HANDLE, 整数);
整数 取双字 (HANDLE, 整数);
布尔类型 解析fstab行 (mnt_t *m, 字符 *line, 布尔类型 user);

外部 mnt_t mount_table[255];
外部 整数 max_mount_entry;

#ifndef SYMLINK_MAX
#define SYMLINK_MAX 4095  /* PATH_MAX - 1 */
#endif

DWORD testsuite_getcwd (DWORD nBufferLength, LPSTR lpBuffer);
空 testsuite_read_mounts (空);

#endif
