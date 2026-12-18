/* sys/cdefs.h -- musl 后端的 cdefs 兼容头。

   非 musl 后端时 #include_next 转交 newlib 的 <sys/cdefs.h>（行为不变）；
   musl 后端没有 sys/cdefs.h，这里只提供 winsup 迁入代码用到的声明宏。 */

#ifndef __日月_musl运行库__

#include_next <sys/cdefs.h>

#else /* __日月_musl运行库__ */

#ifndef _SYS_CDEFS_H_
#define _SYS_CDEFS_H_

#ifdef __cplusplus
#define __BEGIN_DECLS extern "C" {
#define __END_DECLS }
#else
#define __BEGIN_DECLS
#define __END_DECLS
#endif

#ifndef __THROW
#define __THROW
#endif

#ifndef __attribute_pure__
#define __attribute_pure__ __attribute__ ((__pure__))
#endif

#ifndef _ATTRIBUTE
#define _ATTRIBUTE(attrs) __attribute__ ((attrs))
#endif

/* BSD 风格原型包装（winsup 的 glob.h 等使用）。 */
#ifndef __P
#define __P(args) args
#endif

/* FreeBSD 源码里的版本标记宏（glob.cc 等使用）。 */
#ifndef __FBSDID
#define __FBSDID(s) struct __hack
#endif

/* newlib <sys/cdefs.h> 的记号拼接/字符串化宏（netdrive.cc 的
   __CONCAT(L,PLAN9_DIR) 等使用）。 */
#ifndef __CONCAT
#define __CONCAT1(x,y)	x ## y
#define __CONCAT(x,y)	__CONCAT1(x,y)
#define __STRING(x)	#x
#define __XSTRING(x)	__STRING(x)
#endif

/* newlib 的 printf 格式参数标注（<nl_types.h> 等使用）。 */
#ifndef __format_arg
#define __format_arg(f)	__attribute__((__format_arg__(f)))
#endif

/* newlib <_ansi.h> 的内联说明符（sys/sysmacros.h 等使用）。 */
#ifndef _ELIDABLE_INLINE
#define _ELIDABLE_INLINE static __inline__
#endif

/* newlib 的未使用属性宏（syscalls.cc 等使用）。 */
#ifndef __unused
#define __unused __attribute__ ((__unused__))
#endif
#ifndef __used
#define __used __attribute__ ((__used__))
#endif

/* newlib 的紧凑枚举标记（mbtowc_r.c 的 enum __packed）。 */
#ifndef __packed
#define __packed __attribute__ ((__packed__))
#endif

/* newlib 风格的标准段宏与可见性宏（winsup 迁入代码使用）。 */
#ifdef __cplusplus
#define _BEGIN_STD_C extern "C" {
#define _END_STD_C }
#else
#define _BEGIN_STD_C
#define _END_STD_C
#endif

#ifndef __POSIX_VISIBLE
#define __POSIX_VISIBLE 202405
#endif
#ifndef __GNU_VISIBLE
#define __GNU_VISIBLE 1
#endif
#ifndef __BSD_VISIBLE
#define __BSD_VISIBLE 1
#endif

/* 迁入的 newlib locale 引擎内部使用 struct __locale_t；musl 的 locale_t
   公开类型是 struct __locale_struct *。统一标签，保证 ABI 类型一致。 */
#define __locale_t __locale_struct

#endif /* _SYS_CDEFS_H_ */

#endif /* __日月_musl运行库__ */
