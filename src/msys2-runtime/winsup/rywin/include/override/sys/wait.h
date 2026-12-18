/* sys/wait.h -- musl 后端下使用 winsup 的 wait 状态宏。

   musl 的 <sys/wait.h> 没有 Cygwin 的 __WCOREFLAG / WCOREDUMP 约定，
   winsup exceptions.cc 依赖后者。 */

#ifndef __RYWIN_OVERRIDE_SYS_WAIT_H__
#define __RYWIN_OVERRIDE_SYS_WAIT_H__

#include "../../sys/wait.h"

#endif /* __RYWIN_OVERRIDE_SYS_WAIT_H__ */
