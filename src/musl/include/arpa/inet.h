#ifndef _ARPA_INET_H
#define	_ARPA_INET_H

#ifdef __cplusplus
extern "C" {
#endif

#include <features.h>
#include <netinet/in.h>

/* winsup 的 <asm/byteorder.h> 在声明原型后把 htonl/htons/ntohl/ntohs
   定义成函数式宏；此时再声明原型会被宏展开。 */
#ifndef htonl
uint32_t htonl(uint32_t);
uint16_t htons(uint16_t);
uint32_t ntohl(uint32_t);
uint16_t ntohs(uint16_t);
#endif

in_addr_t inet_addr (const char *);
in_addr_t inet_network (const char *);
char *inet_ntoa (struct in_addr);
int inet_pton (int, const char *__restrict, void *__restrict);
/* w32api <ws2tcpip.h> 把 InetNtopA 映射到 inet_ntop（Winsock ABI）；
   winsup 的 resolver 源码同时包含两者，冲突时让 Winsock 宏保留。 */
#ifndef InetNtopA
const char *inet_ntop (int, const void *__restrict, char *__restrict, socklen_t);
#endif

int inet_aton (const char *, struct in_addr *);
struct in_addr inet_makeaddr(in_addr_t, in_addr_t);
in_addr_t inet_lnaof(struct in_addr);
in_addr_t inet_netof(struct in_addr);

#ifdef __cplusplus
}
#endif

#endif
