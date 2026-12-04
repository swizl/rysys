/* Cygwin's machine/_types.h */

#ifndef _MACHINE__TYPES_H
#define _MACHINE__TYPES_H

#include <machine/_default_types.h>

#define __machine_blkcnt_t_defined
类型定义 __int64_t __blkcnt_t;

#define __machine_blksize_t_defined
类型定义 __int32_t __blksize_t;

#define __machine_dev_t_defined
类型定义 __uint32_t __dev_t;

#define __machine_fsblkcnt_t_defined
类型定义 无符号 长整型 __fsblkcnt_t;

#define __machine_fsfilcnt_t_defined
类型定义 无符号 长整型 __fsfilcnt_t;

#define __machine_uid_t_defined
类型定义 __uint32_t __uid_t;

#define __machine_gid_t_defined
类型定义 __uint32_t __gid_t;

#define __machine_ino_t_defined
类型定义 __uint64_t __ino_t;

#define __machine_key_t_defined
类型定义 长整型 长整型 __key_t;

#define __machine_sa_family_t_defined
类型定义 __uint16_t __sa_family_t;

/* Not unsigned for backward compatibility.  */
#define __machine_socklen_t_defined
类型定义 整数 __socklen_t;

#endif /* _MACHINE__TYPES_H */
