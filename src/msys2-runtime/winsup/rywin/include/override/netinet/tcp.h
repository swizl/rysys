/* override/netinet/tcp.h -- 完整采用 winsup 的 <netinet/tcp.h>。

   musl 的 TCP_KEEPIDLE/TCP_KEEPINTVL/TCP_KEEPCNT 取值（4/5/6）与 Cygwin
   的（0x03/0x11/0x10）不同，socket_inet.cc 的 switch 会重复 case。 */

#include "../../netinet/tcp.h"
