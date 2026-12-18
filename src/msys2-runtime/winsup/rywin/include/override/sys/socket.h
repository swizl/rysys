/* sys/socket.h -- musl 后端下使用 winsup 的 socket ABI。

   winsup 的 <sys/socket.h>（经 <rywin/socket.h>）是 Cygwin 的 socket 类型与
   原型，与 w32api 的 winsock 类型协同（net.cc 同时使用两者）。musl 的
   sys/socket.h 定义同名类型，与已包含的 winsock 头冲突。 */

#ifndef __RYWIN_OVERRIDE_SYS_SOCKET_H__
#define __RYWIN_OVERRIDE_SYS_SOCKET_H__

#include "../../sys/socket.h"

#endif /* __RYWIN_OVERRIDE_SYS_SOCKET_H__ */
