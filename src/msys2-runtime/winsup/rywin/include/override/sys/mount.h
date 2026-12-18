/* sys/mount.h -- musl 后端下使用 winsup 的挂载标志与 mount/umount 声明。

   musl 也有 <sys/mount.h>，但它只提供 Linux 系 MS_* 常量，没有 Cygwin 的
   MOUNT_* 枚举；winsup 内部（path.h、mount.cc 等）依赖后者。 */

#ifndef __RYWIN_OVERRIDE_SYS_MOUNT_H__
#define __RYWIN_OVERRIDE_SYS_MOUNT_H__

#include "../../sys/mount.h"

#endif /* __RYWIN_OVERRIDE_SYS_MOUNT_H__ */
