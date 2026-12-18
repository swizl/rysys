/* override/sys/features.h -- musl 后端下等价于 <features.h>。

   若不拦截，会落到目标系统根里的 newlib <sys/features.h>，
   把 newlib 版本宏带进 winsup 的 C 源。 */

#ifndef __RYWIN_OVERRIDE_SYS_FEATURES_H__
#define __RYWIN_OVERRIDE_SYS_FEATURES_H__

#include <features.h>

#endif
