/* netdb.h -- musl 后端下使用 winsup 的 netdb ABI。

   winsup 的 <netdb.h> 是 linux netdb 与 winsock 类型的合并版，定义
   Cygwin 的 addrinfo/NETDB_* 与协议族辅助原型；musl 的 netdb.h 布局不同。 */

#ifndef __RYWIN_OVERRIDE_NETDB_H__
#define __RYWIN_OVERRIDE_NETDB_H__

#include "../netdb.h"

#endif /* __RYWIN_OVERRIDE_NETDB_H__ */
