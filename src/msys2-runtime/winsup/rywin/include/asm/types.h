/* asm/types.h

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef _ASM_TYPES_H
#define _ASM_TYPES_H

#include <asm/bitsperlong.h>

类型定义 __signed__ 字符 __s8;
类型定义 无符号 字符 __u8;

类型定义 __signed__ 短整型 __s16;
类型定义 无符号 短整型 __u16;

类型定义 __signed__ 整数 __s32;
类型定义 无符号 整数 __u32;

/* As on Linux. */
类型定义 __signed__ 长整型 长整型 __s64;
类型定义 无符号 长整型 长整型 __u64;

#endif /* _ASM_TYPES_H */
