/* sys/termios.h -- musl 后端下使用 winsup 的 termios ABI。

   winsup 的 <sys/termios.h> 定义 Cygwin 的 struct termios（含 c_ispeed/
   c_ospeed、NCCS=18、B128000 等扩展），termios.cc 依赖之；musl 的
   <termios.h>/<sys/termios.h> 布局不同。 */

#ifndef __RYWIN_OVERRIDE_SYS_TERMIOS_H__
#define __RYWIN_OVERRIDE_SYS_TERMIOS_H__

#include "../../sys/termios.h"

#endif /* __RYWIN_OVERRIDE_SYS_TERMIOS_H__ */
