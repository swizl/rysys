/* override/sys/unistd.h -- musl 后端下等价于 <unistd.h>。

   musl 不提供 <sys/unistd.h>，若不拦截会落到目标系统根里的 newlib 版
   （C:/tools/msys64/usr/include/sys/unistd.h），其类型/属性宏与 musl 冲突。 */

#ifndef __RYWIN_OVERRIDE_SYS_UNISTD_H__
#define __RYWIN_OVERRIDE_SYS_UNISTD_H__

#include <unistd.h>

#endif
