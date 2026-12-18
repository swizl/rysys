/* override/sys/_types.h -- newlib <sys/_types.h> 的 musl 等价物。

   winsup 的部分公共头（regex.h 等）经 <sys/_types.h> 取 __off_t/__size_t
   等类型；musl 没有此头，若不拦截会落到目标系统根里的 newlib 版，
   与 musl 的 sys/types.h 冲突。这里给出最小定义（与 override/sys/types.h
   共用同一组守卫，重复包含无副作用）。 */

#ifndef __RYWIN_OVERRIDE_SYS__TYPES_H__
#define __RYWIN_OVERRIDE_SYS__TYPES_H__

#include <sys/types.h>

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

#endif /* __RYWIN_OVERRIDE_SYS__TYPES_H__ */
