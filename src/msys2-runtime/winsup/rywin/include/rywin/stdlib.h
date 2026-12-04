/* stdlib.h

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef _CYGWIN_STDLIB_H
#define _CYGWIN_STDLIB_H

#include <sys/cdefs.h>
#include <rywin/wait.h>

#ifdef __cplusplus
外部 "C"
{
#endif

常量 字符 *getprogname (空);
空	setprogname (常量 字符 *);

#if __GNU_VISIBLE
字符 *canonicalize_file_name (常量 字符 *);
#endif
#if __BSD_VISIBLE || __POSIX_VISIBLE >= 200112
整数 unsetenv (常量 字符 *);
#endif
#if __MISC_VISIBLE
整数 clearenv (空);
#endif
#if __XSI_VISIBLE
字符 *ptsname (整数);
整数 grantpt (整数);
整数 unlockpt (整数);
#endif
#if __GNU_VISIBLE
整数 ptsname_r(整数, 字符 *, size_t);
整数 getpt (空);
#endif

#if __XSI_VISIBLE >= 600
整数 posix_openpt (整数);
#endif

#ifdef _LIBC
#define unsetenv UNUSED_unsetenv
#define _unsetenv_r UNUSED__unsetenv_r
#endif

外部 空 *memalign (size_t, size_t);
#if __BSD_VISIBLE || (__XSI_VISIBLE >= 4 && __POSIX_VISIBLE < 200112)
外部 空 *valloc (size_t);
#endif

#undef _malloc_r
#define _malloc_r(r, s) malloc (s)
#undef _free_r
#define _free_r(r, p) free (p)
#undef _realloc_r
#define _realloc_r(r, p, s) realloc (p, s)
#undef _calloc_r
#define _calloc_r(r, s1, s2) calloc (s1, s2);
#undef _memalign_r
#define _memalign_r(r, s1, s2) memalign (s1, s2);
#undef _mallinfo_r
#define _mallinfo_r(r) mallinfo ()
#undef _malloc_stats_r
#define _malloc_stats_r(r) malloc_stats ()
#undef _mallopt_r
#define _mallopt_r(i1, i2) mallopt (i1, i2)
#undef _malloc_usable_size_r
#define _malloc_usable_size_r(r, p) malloc_usable_size (p)
#undef _valloc_r
#define _valloc_r(r, s) valloc (s)
#undef _pvalloc_r
#define _pvalloc_r(r, s) pvalloc (s)
#undef _malloc_trim_r
#define _malloc_trim_r(r, s) malloc_trim (s)
#undef _mstats_r
#define _mstats_r(r, p) mstats (p)

#if __BSD_VISIBLE
整数 getloadavg(双精度 loadavg[], 整数 nelem);
#endif

#ifdef __cplusplus
}
#endif
#endif /*_CYGWIN_STDLIB_H*/
