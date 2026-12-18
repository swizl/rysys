/* netinet/in.h -- musl 后端下使用 winsup 的 IPv4/IPv6 类型。

   winsup 的 <netinet/in.h> 经 <rywin/in.h> 提供 Cygwin 的 in_addr/sockaddr_in
   等类型，与 w32api 的 winsock 头协同；musl 的同名类型会冲突。 */

#ifndef __RYWIN_OVERRIDE_NETINET_IN_H__
#define __RYWIN_OVERRIDE_NETINET_IN_H__

#include "../../netinet/in.h"

#endif /* __RYWIN_OVERRIDE_NETINET_IN_H__ */
