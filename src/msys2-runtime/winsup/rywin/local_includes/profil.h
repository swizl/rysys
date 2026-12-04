/* profil.h: gprof profiling header file

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

/*
 * This file is taken from Cygwin distribution. Please keep it in sync.
 * The differences should be within __MINGW32__ guard.
 */

/* profiling frequency.  (No larger than 1000) */
#define PROF_HZ			100

/* convert an addr to an index */
#define PROFIDX(pc, base, scale)	\
  ({									\
    size_t i = (pc - base) / 2;				\
    如果 (大小 (无符号 长整型 长整型 整数) > 大小 (size_t))		\
      i = (无符号 长整型 长整型 整数) i * scale / 65536;			\
    否则								\
      i = i / 65536 * scale + i % 65536 * scale / 65536;		\
    i;									\
  })

/* convert an index into an address */
#define PROFADDR(idx, base, scale)		\
  ((base)					\
   + ((((无符号 长整型 长整型)(idx) << 16)	\
       / (无符号 长整型 长整型)(scale)) << 1))

/* convert a bin size into a scale */
#define PROFSCALE(range, bins)		(((bins) << 16) / ((range) >> 1))

类型定义 空 *_WINHANDLE;
#ifdef __MINGW32__
#include <_bsd_types.h>
#endif /* __MINGW32__*/

结构体 profinfo {
    _WINHANDLE targthr;			/* thread to profile */
    _WINHANDLE profthr;			/* profiling thread */
    _WINHANDLE quitevt;			/* quit event */
    uint16_t *counter;			/* profiling counters */
    size_t lowpc, highpc;		/* range to be profiled */
    uint32_t scale;			/* scale value of bins */
};

整数 profile_ctl(结构体 profinfo *, 字符 *, size_t, size_t, uint32_t);
整数 profil(字符 *, size_t, size_t, uint32_t);

