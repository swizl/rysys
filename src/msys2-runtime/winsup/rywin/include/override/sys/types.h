/* sys/types.h -- musl 后端下使用 winsup 的 pthread 类型定义。

   musl 的 <sys/types.h> 把 pthread_t 定为 unsigned long；winsup 需要
   pthread_t 是 pthread*（C++ 下是类指针），因此这里：
   1) 定义 __RYWIN_PTHREAD_TYPES_OWNED__，让 musl 的 sys/types.h 跳过
      内建 pthread 类型；
   2) 转交 musl 的 sys/types.h（标准 POSIX 类型）；
   3) 包含 winsup 的 <sys/_pthreadtypes.h> 提供 pthread/sem 类型。 */

#ifndef __RYWIN_OVERRIDE_SYS_TYPES_H__
#define __RYWIN_OVERRIDE_SYS_TYPES_H__

#ifndef __RYWIN_PTHREAD_TYPES_OWNED__
#define __RYWIN_PTHREAD_TYPES_OWNED__ 1
#endif

#include_next <sys/types.h>

/* C 源码（libc/*.c、math/*.c 等）不经过 winsup.h/newlib_compat.h，
   而 winsup 的 sys/_pthreadtypes.h -> sys/cpuset.h、sys/dirent.h 等
   需要 newlib 的 __ 前缀标量类型。这里补一份（与 newlib 一致）。 */
#ifndef __日月___int32_t_defined
#define __日月___int32_t_defined
typedef __INT8_TYPE__ __int8_t;
typedef __UINT8_TYPE__ __uint8_t;
typedef __INT16_TYPE__ __int16_t;
typedef __UINT16_TYPE__ __uint16_t;
typedef __INT32_TYPE__ __int32_t;
typedef __UINT32_TYPE__ __uint32_t;
typedef __INT64_TYPE__ __int64_t;
typedef __UINT64_TYPE__ __uint64_t;
#endif

typedef __UINTPTR_TYPE__ uintptr_t;

#ifndef __日月___dev_t_defined
#define __日月___dev_t_defined
typedef int __pid_t;
typedef unsigned long __size_t;
typedef long __ssize_t;
typedef long __off_t;
typedef unsigned int __dev_t;
typedef unsigned int __uid_t;
typedef unsigned int __gid_t;
typedef __UINT64_TYPE__ __ino_t;
typedef unsigned int __mode_t;
typedef long long __key_t;
typedef unsigned short __sa_family_t;
typedef int __socklen_t;
typedef __INT64_TYPE__ __blkcnt_t;
typedef int __blksize_t;
typedef unsigned long __fsblkcnt_t;
typedef unsigned long __fsfilcnt_t;
#endif

/* newlib 的 nl_item（winsup <nl_types.h> 使用）。 */
#ifndef __日月___nl_item_defined
#define __日月___nl_item_defined
typedef int __nl_item;
#endif

#include "../../sys/_pthreadtypes.h"

#endif /* __RYWIN_OVERRIDE_SYS_TYPES_H__ */
