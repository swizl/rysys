/* override/unistd.h -- musl 的 <unistd.h> + Cygwin 的 POSIX_CLOSE_RESTART。

   musl 定义为 0，与 Cygwin/newlib 的 1 语义不同（syscalls.cc 的
   posix_close 分支依赖 1）。 */

#ifndef __RYWIN_OVERRIDE_UNISTD_H__
#define __RYWIN_OVERRIDE_UNISTD_H__

#include_next <unistd.h>

/* newlib <sys/unistd.h> 的 feature-test/sysconf/confstr 常量
   （sysconf.cc、getconf 等使用；值保持 newlib/Cygwin ABI）。 */
#include <sys/_unistd_legacy.h>

#undef POSIX_CLOSE_RESTART
#define POSIX_CLOSE_RESTART 1

/* newlib <sys/unistd.h> 的 sysconf 缓存参数（sysconf.cc 使用）。 */
#ifndef _SC_LEVEL1_ICACHE_SIZE
#define _SC_LEVEL1_ICACHE_SIZE          125
#define _SC_LEVEL1_ICACHE_ASSOC         126
#define _SC_LEVEL1_ICACHE_LINESIZE      127
#define _SC_LEVEL1_DCACHE_SIZE          128
#define _SC_LEVEL1_DCACHE_ASSOC         129
#define _SC_LEVEL1_DCACHE_LINESIZE      130
#define _SC_LEVEL2_CACHE_SIZE           131
#define _SC_LEVEL2_CACHE_ASSOC          132
#define _SC_LEVEL2_CACHE_LINESIZE       133
#define _SC_LEVEL3_CACHE_SIZE           134
#define _SC_LEVEL3_CACHE_ASSOC          135
#define _SC_LEVEL3_CACHE_LINESIZE       136
#define _SC_LEVEL4_CACHE_SIZE           137
#define _SC_LEVEL4_CACHE_ASSOC          138
#define _SC_LEVEL4_CACHE_LINESIZE       139
#endif

#endif /* __RYWIN_OVERRIDE_UNISTD_H__ */
