/* limits.h -- musl 后端下使用 winsup 的 <limits.h>。

   musl 的 limits.h 没有 OPEN_MAX 等 Cygwin/newlib 扩展，winsup 的
   fcntl.cc、sys/param.h 等依赖它们。 */

#ifndef __RYWIN_OVERRIDE_LIMITS_H__
#define __RYWIN_OVERRIDE_LIMITS_H__

#include "../limits.h"

#endif /* __RYWIN_OVERRIDE_LIMITS_H__ */
