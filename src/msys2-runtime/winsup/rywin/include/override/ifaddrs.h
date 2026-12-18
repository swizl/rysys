/* ifaddrs.h -- musl 后端下使用 winsup 的 <ifaddrs.h>。

   winsup 的 ifaddrs 基于 Cygwin 的 netinet/in.h/sys/socket.h 类型；
   musl 的 ifaddrs.h 会引入 musl 的 netinet/in.h 导致 socket 类型冲突。 */

#ifndef __RYWIN_OVERRIDE_IFADDRS_H__
#define __RYWIN_OVERRIDE_IFADDRS_H__

#include "../ifaddrs.h"

#endif /* __RYWIN_OVERRIDE_IFADDRS_H__ */
