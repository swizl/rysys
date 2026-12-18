/* sys/param.h -- musl 后端下使用 winsup 的 <sys/param.h>。

   musl 的 <sys/param.h> 没有 roundup/roundup2/powerof2 等 BSD 宏，
   而 winsup 的 fhandler.h、create_posix_thread.cc 等依赖它们。 */

#ifndef __RYWIN_OVERRIDE_SYS_PARAM_H__
#define __RYWIN_OVERRIDE_SYS_PARAM_H__

#include "../../sys/param.h"

#endif /* __RYWIN_OVERRIDE_SYS_PARAM_H__ */
