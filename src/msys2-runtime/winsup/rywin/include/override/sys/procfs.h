/* musl 后端：<sys/procfs.h> 必须用 winsup 的（rywin/core_dump.h）。

   musl 自带的 sys/procfs.h 只提供 Linux 的 elf_prstatus 等，utils/dumper
   依赖 Cygwin 的 win32_pstatus 布局。 */
#include "../../sys/procfs.h"
