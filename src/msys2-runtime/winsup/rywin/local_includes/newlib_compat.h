/* newlib_compat.h -- musl 后端下 winsup 依赖的 newlib 配置宏与类型补齐。

   仅当定义 __日月_musl运行库__（构建清单 musl兼容层=开）时由 winsup.h 包含。
   newlib 构建不包含本头，行为保持不变。 */

#ifndef __RYWIN_NEWLIB_COMPAT_H__
#define __RYWIN_NEWLIB_COMPAT_H__

#ifdef __日月_musl运行库__

/* winsup.h 稍后才定义 _GNU_SOURCE；这里先定义，保证本头里包含的
   musl 头（sys/stat.h、sys/time.h）按 GNU 可见性展开。 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE 1
#endif

/* Cygwin 的 sigset_t 是单个掩码字（newlib 定义），winsup 内部大量按整数
   使用（类型转换、位运算、== 0）。musl 的 sigset_t 是结构体，这里覆盖它，
   并让 musl 的 bits/alltypes.h 跳过 sigset_t 定义。 */
#if !defined(__sigset_t_defined) && !defined(__DEFINED_sigset_t)
#define __sigset_t_defined
typedef unsigned long __sigset_t;
typedef __sigset_t sigset_t;
#endif
#ifndef __DEFINED_sigset_t
#define __DEFINED_sigset_t 1
#endif

/* Cygwin/newlib 的 timer_t 是 unsigned long（winsup 的 siginfo_t.si_tid
   与 signalfd 布局依赖它），musl 的 timer_t 是 void*。 */
#if !defined(__timer_t_defined) && !defined(__DEFINED_timer_t)
#define __timer_t_defined
typedef unsigned long __timer_t;
typedef __timer_t timer_t;
#define __DEFINED_timer_t 1
#endif

/* struct winsize 由 winsup 的 <sys/termios.h> 提供（Cygwin 布局），
   让 musl 的 bits/alltypes.h 跳过。 */
#define __DEFINED_struct_winsize 1

/* timezone() 是 Cygwin 函数，不与 musl time.h 的 timezone 变量共存。 */
#define __RYWIN_TIMES_OWNED__ 1

/* Cygwin ABI：setgroups 的第一个参数是 int（newlib <sys/unistd.h> 的声明），
   不让 musl grp.h 的 size_t 版本参与。 */
#define __RYWIN_SETGROUPS_OWNED__ 1

/* newlib <stdlib.h> 声明的 BSD 随机函数；winsup libc/arc4random_stir.c 实现。 */
#ifdef __cplusplus
extern "C" {
#endif
unsigned int arc4random (void);
void arc4random_buf (void *, __SIZE_TYPE__);
unsigned int arc4random_uniform (unsigned int);
#ifdef __cplusplus
/* newlib <wchar.h> 的 BSD 扩展；musl 头不声明，由 libc/musl_compat.c 实现。
   wchar_t 只在 C++ 里是内建类型，C 翻译单元不声明这两个函数。 */
__SIZE_TYPE__ wcslcat (wchar_t *, const wchar_t *, __SIZE_TYPE__);
__SIZE_TYPE__ wcslcpy (wchar_t *, const wchar_t *, __SIZE_TYPE__);
}
#endif

/* 原经 newlib <sys/config.h> -> <rywin/config.h> 引入：
   __CYGTLS_PADSIZE__、_SYMSTR、__EXPORT/__IMPORT、DEFAULT_LOCALE、_MB_* 等。 */
#include <rywin/config.h>

/* winsup <sys/mount.h> 经本头提供的 _BIT 宏；musl 的 <sys/mount.h> 不提供。 */
#include <rywin/bits.h>

#include <stddef.h>
#include <stdint.h>
#include <time.h>

/* 先取 musl 的 struct timeval，再按 newlib 的约定屏蔽 w32api <_timeval.h>。 */
#include <sys/time.h>
#define _TIMEVAL_DEFINED 1

/* ucontext_t / mcontext_t 由 winsup 的 <sys/ucontext.h> 提供（Cygwin 布局，
   内含 Windows CONTEXT），不让 musl 的 bits/signal.h 定义同名类型。 */
#define __RYWIN_UCONTEXT_OWNED__ 1

/* newlib <sys/errno.h> 的扩展错误码；musl 无此名字。 */
#ifndef ENMFILE
#define ENMFILE 89
#endif
#ifndef EPROCLIM
#define EPROCLIM 130
#endif
/* newlib <sys/errno.h> 的 EFTYPE；musl 无此名字（79 在 musl 是 EDESTADDRREQ）。 */
#ifndef EFTYPE
#define EFTYPE 79
#endif

/* winsup assert.cc 提供 __assert_func；musl 的 <assert.h> 不声明它。 */
#ifdef __cplusplus
extern "C"
#endif
void __assert_func (const char *, int, const char *, const char *);

/* newlib <pwd.h> 的常量；musl 不提供。 */
#ifndef _PASSWORD_LEN
#define _PASSWORD_LEN 128
#endif

/* newlib <sys/_stdint.h> 的 __ 前缀类型（sys/cygwin.h 等使用）。
   取值用内建宏，与 newlib machine/_default_types.h 保持一致
   （x86_64 LP64 下 __INT64_TYPE__ 是 long，不是 long long）。 */
#ifndef __日月___int32_t_defined
#define __日月___int32_t_defined
typedef __INT32_TYPE__ __int32_t;
typedef __INT64_TYPE__ __int64_t;
typedef __UINT16_TYPE__ __uint16_t;
typedef __UINT32_TYPE__ __uint32_t;
typedef __UINT64_TYPE__ __uint64_t;
#endif

/* newlib <sys/types.h> 的网络类型别名（musl 的 sys/types.h 不提供）。 */
#ifndef _IN_ADDR_T_DECLARED
typedef __uint32_t in_addr_t;
#define _IN_ADDR_T_DECLARED
#endif
#ifndef _IN_PORT_T_DECLARED
typedef __uint16_t in_port_t;
#define _IN_PORT_T_DECLARED
#endif

/* newlib 的 char8_t（strfuncs.cc 使用）。 */
#ifndef __char8_t_defined
typedef unsigned char char8_t;
#define __char8_t_defined
#endif

/* winsup 的 <machine/_types.h>（newlib <sys/_types.h> 的日月覆盖）里的
   __ 前缀标量类型；musl 头不含该文件，这里按同一定义补齐。 */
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

/* newlib 经 <sys/types.h> 尾部 <machine/types.h> 引入的类型。 */
#ifndef __timespec_t_defined
#define __timespec_t_defined
typedef struct timespec timespec_t;
#endif
#ifndef __timestruc_t_defined
#define __timestruc_t_defined
typedef struct timespec timestruc_t;
#endif
#ifndef __vm_offset_t_defined
#define __vm_offset_t_defined
typedef unsigned long vm_offset_t;
#endif
#ifndef __vm_size_t_defined
#define __vm_size_t_defined
typedef unsigned long vm_size_t;
#endif
#ifndef __vm_object_t_defined
#define __vm_object_t_defined
typedef void *vm_object_t;
#endif
#ifndef __addr_t_defined
#define __addr_t_defined
typedef char *addr_t;
#endif

/* newlib 的 <sys/types.h> 经 <cygwin/types.h> 顺带引入的常用头；
   musl 的 sys/types.h 不引入，winsup 源码（devices.cc 的 S_IF* 等）依赖。
   必须放在上面的 __ 前缀类型之后：override/sys/types.h 会经
   sys/_pthreadtypes.h -> sys/cpuset.h 用到 __pid_t/__size_t，
   而 sys/stat.h -> rywin/stat.h 用到 timestruc_t。 */
#include <sys/stat.h>

/* major/minor/makedev（dtable.cc 等使用；winsup 版本经 override 提供，
   其内联函数需要 _ELIDABLE_INLINE，故放在前面类型定义之后）。 */
#include <sys/cdefs.h>
#include <sys/sysmacros.h>

/* Cygwin 的 wait 状态宏（__WCOREFLAG 等，exceptions.cc 使用）。 */
#include <rywin/wait.h>

/* newlib 的并发锁类型（thread.cc 使用）。 */
#include <sys/lock.h>

/* newlib <sys/unistd.h> 的扩展常量。 */
#ifndef CLOSE_RANGE_CLOEXEC
#define CLOSE_RANGE_CLOEXEC (1 << 2)
#endif
/* newlib <sys/features.h> 的 termios 禁用字符值。 */
#ifndef _POSIX_VDISABLE
#define _POSIX_VDISABLE '\0'
#endif
#ifndef _PC_POSIX_PERMISSIONS
#define _PC_POSIX_PERMISSIONS	90
#define _PC_POSIX_SECURITY	91
#define _PC_CASE_INSENSITIVE	92
#endif

/* newlib 的扩展：setgroups 原型与宽字符辅助函数。
   若 musl 的 <unistd.h>（size_t 版）已先包含，则不再重复声明。 */
#ifndef _UNISTD_H
#ifdef __cplusplus
extern "C"
#endif
int setgroups (int, const gid_t *);
#endif

/* FreeBSD 的 reallocf（libc/fts.c 使用）；M5 需在 winsup 侧提供实现。 */
#ifdef __cplusplus
extern "C"
#endif
void *reallocf (void *, size_t);

size_t wcslcpy (wchar_t *, const wchar_t *, size_t);

/* 字节序转换（newlib <netinet/in.h> 提供；netdb.cc 直接调用）。
   若 winsup 的 <asm/byteorder.h>（函数式宏版）已先包含，则跳过原型。 */
#ifdef __cplusplus
extern "C" {
#endif
#ifndef htons
unsigned short htons (unsigned short);
#endif
#ifndef ntohs
unsigned short ntohs (unsigned short);
#endif
#ifndef htonl
unsigned int htonl (unsigned int);
#endif
#ifndef ntohl
unsigned int ntohl (unsigned int);
#endif
#ifdef __cplusplus
}
#endif

/* newlib <sys/unistd.h> 的扩展原型（resource.cc 调用 setdtablesize）。 */
#ifdef __cplusplus
extern "C"
#endif
int setdtablesize (int);

/* newlib <unistd.h> 的 revoke（libc/bsdlib.cc 使用；tty.cc 实现）。 */
#ifdef __cplusplus
extern "C"
#endif
int revoke (char *);

/* newlib <stdlib.h> 的 _l 变体（libc/strptime.cc 使用）。
   M5 需要在 winsup 侧提供实现（newlib libc.a 删掉后这些符号没有来处）。 */
#ifdef __cplusplus
extern "C" {
#endif

long strtol_l (const char *, char **, int, locale_t);
unsigned long strtoul_l (const char *, char **, int, locale_t);
long long strtoll_l (const char *, char **, int, locale_t);
unsigned long long strtoull_l (const char *, char **, int, locale_t);

#ifdef __cplusplus
}
#endif

/* newlib <sched.h> 的线程亲和性扩展（thread.cc 使用）。 */
#ifdef __cplusplus
extern "C" {
#endif

int sched_get_thread_affinity (void *, size_t, cpu_set_t *);
int sched_set_thread_affinity (void *, size_t, const cpu_set_t *);

/* newlib <time.h> 的时区全局量与 Cygwin 的 timezone() 函数（times.cc）。
   若 musl 的 <time.h> 已先包含（其 timezone 变量已声明），则跳过函数声明。 */
extern long _timezone;
extern int _daylight;
extern char *_tzname[2];
#ifndef _TIME_H
char *timezone (void);
#endif

/* Cygwin ABI 的时区数组符号是 _tzname（newlib <time.h> 里 #define tzname _tzname）。
   musl 后端下让所有 tzname 引用/定义统一落到 _tzname。 */
#ifndef _tzname
#define tzname _tzname
#endif

#ifdef __cplusplus
}
#endif

#endif /* __日月_musl运行库__ */

#endif /* __RYWIN_NEWLIB_COMPAT_H__ */
