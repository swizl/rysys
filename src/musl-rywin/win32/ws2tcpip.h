/* rysys musl 移植层：ws2tcpip.h 兼容头（getaddrinfo 等，走 ws2_32.dll）。 */
#ifndef RYWIN_WS2TCPIP_H
#define RYWIN_WS2TCPIP_H

#include "winsock2.h"

#define AI_PASSIVE     0x1
#define AI_CANONNAME   0x2
#define AI_NUMERICHOST 0x4
#define AI_ADDRCONFIG  0x400

#define NI_MAXHOST 1025
#define NI_NUMERICHOST 1
#define NI_NUMERICSERV 2

/* 注意：Windows 的 addrinfo 字段顺序是 ai_canonname 在 ai_addr 之前 */
struct addrinfo {
    int ai_flags;
    int ai_family;
    int ai_socktype;
    int ai_protocol;
    size_t ai_addrlen;
    char *ai_canonname;
    struct sockaddr *ai_addr;
    struct addrinfo *ai_next;
};

__declspec(dllimport) int WINAPI getaddrinfo(const char *, const char *,
                                            const struct addrinfo *, struct addrinfo **);
__declspec(dllimport) void WINAPI freeaddrinfo(struct addrinfo *);
__declspec(dllimport) const char *WINAPI gai_strerrorA(int);
#define gai_strerror gai_strerrorA

__declspec(dllimport) int WINAPI getnameinfo(const struct sockaddr *, int, char *, unsigned long,
                                             char *, unsigned long, int);

#endif /* RYWIN_WS2TCPIP_H */
