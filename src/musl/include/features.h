#ifndef _FEATURES_H
#define _FEATURES_H

#if defined(_ALL_SOURCE) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE 1
#endif

#if defined(_DEFAULT_SOURCE) && !defined(_BSD_SOURCE)
#define _BSD_SOURCE 1
#endif

#if !defined(_POSIX_SOURCE) && !defined(_POSIX_C_SOURCE) \
 && !defined(_XOPEN_SOURCE) && !defined(_GNU_SOURCE) \
 && !defined(_BSD_SOURCE) && !defined(__STRICT_ANSI__)
#define _BSD_SOURCE 1
#define _XOPEN_SOURCE 700
#endif

#if __STDC_VERSION__ >= 199901L
#define __restrict restrict
#elif !defined(__GNUC__)
#define __restrict
#endif

#if __STDC_VERSION__ >= 199901L || defined(__cplusplus)
#define __inline inline
#elif !defined(__GNUC__)
#define __inline
#endif

#if __STDC_VERSION__ >= 201112L
#elif defined(__GNUC__)
#define _Noreturn __attribute__((__noreturn__))
#else
#define _Noreturn
#endif

#define __REDIR(x,y) __typeof__(x) x __asm__(#y)

/* newlib 风格可见性宏：winsup 的头（limits.h、sys/cdefs.h 消费方等）
   用它们控制扩展声明。musl 自身不使用这些宏。 */
#ifndef __POSIX_VISIBLE
#define __POSIX_VISIBLE 202405L
#endif
#ifndef __XSI_VISIBLE
#define __XSI_VISIBLE 700
#endif
#ifndef __ISO_C_VISIBLE
#if __STDC_VERSION__ >= 201112L
#define __ISO_C_VISIBLE 201112L
#elif __STDC_VERSION__ >= 199901L || defined(__cplusplus)
#define __ISO_C_VISIBLE 199901L
#else
#define __ISO_C_VISIBLE 1990L
#endif
#endif
#ifndef __BSD_VISIBLE
#if defined(_BSD_SOURCE) || defined(_GNU_SOURCE)
#define __BSD_VISIBLE 1
#else
#define __BSD_VISIBLE 0
#endif
#endif
#ifndef __GNU_VISIBLE
#if defined(_GNU_SOURCE)
#define __GNU_VISIBLE 1
#else
#define __GNU_VISIBLE 0
#endif
#endif

/* newlib 的混合可见性宏（netdb.h 的错误码等使用）。 */
#ifndef __MISC_VISIBLE
#define __MISC_VISIBLE (__BSD_VISIBLE || __GNU_VISIBLE)
#endif

/* newlib/glibc 风格的编译器版本判断（winsup 的 sys/cpuset.h 等使用）。 */
#ifndef __GNUC_PREREQ
#if defined(__GNUC__) && defined(__GNUC_MINOR__)
#define __GNUC_PREREQ(maj, min) \
	((__GNUC__ << 16) + __GNUC_MINOR__ >= ((maj) << 16) + (min))
#else
#define __GNUC_PREREQ(maj, min) 0
#endif
#endif

#endif
