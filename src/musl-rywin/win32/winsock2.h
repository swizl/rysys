/* rysys musl 移植层：winsock2.h 兼容头（声明 ws2_32.dll 的接口）。
 * SOCKET 是原生 WinSock 句柄（UINT_PTR），与 musl 的 int fd 是两套空间；
 * 运行时网络函数返回的句柄只在本套 API 内流转。
 */
#ifndef RYWIN_WINSOCK2_H
#define RYWIN_WINSOCK2_H

#include <stdint.h>
#include "windows.h"

typedef uintptr_t SOCKET;
typedef uintptr_t SOCKADDR_STORAGE_PTR;

#define INVALID_SOCKET ((SOCKET)(uintptr_t)-1)
#define SOCKET_ERROR (-1)

#define AF_UNSPEC 0
#define AF_INET   2
#define AF_INET6  23
#define SOCK_STREAM 1
#define SOCK_DGRAM  2
#define IPPROTO_TCP 6
#define IPPROTO_UDP 17
#define INADDR_ANY ((unsigned int)0)
#define INADDR_NONE 0xFFFFFFFFu

#define SOL_SOCKET   0xFFFF
#define SO_REUSEADDR 0x0004
#define SO_ERROR     0x1007
#define SO_RCVTIMEO  0x1006
#define SO_SNDTIMEO  0x1005
#define TCP_NODELAY  0x0001

struct in_addr { unsigned int s_addr; };

struct sockaddr { unsigned short sa_family; char sa_data[14]; };

struct sockaddr_in {
    unsigned short sin_family;
    unsigned short sin_port;
    struct in_addr sin_addr;
    char sin_zero[8];
};

struct sockaddr_in6 {
    unsigned short sin6_family;
    unsigned short sin6_port;
    unsigned int sin6_flowinfo;
    unsigned char sin6_addr[16];
    unsigned int sin6_scope_id;
};

typedef struct {
    unsigned short wVersion;
    unsigned short wHighVersion;
    char szDescription[257];
    char szSystemStatus[129];
    unsigned short iMaxSockets;
    unsigned short iMaxUdpDg;
    char *lpVendorInfo;
} WSADATA;

__declspec(dllimport) int WINAPI WSAStartup(WORD, WSADATA *);
__declspec(dllimport) int WINAPI WSACleanup(void);
__declspec(dllimport) int WINAPI WSAGetLastError(void);

__declspec(dllimport) SOCKET WINAPI socket(int, int, int);
__declspec(dllimport) int WINAPI bind(SOCKET, const struct sockaddr *, int);
__declspec(dllimport) int WINAPI listen(SOCKET, int);
__declspec(dllimport) SOCKET WINAPI accept(SOCKET, struct sockaddr *, int *);
__declspec(dllimport) int WINAPI connect(SOCKET, const struct sockaddr *, int);
__declspec(dllimport) int WINAPI send(SOCKET, const char *, int, int);
__declspec(dllimport) int WINAPI recv(SOCKET, char *, int, int);
__declspec(dllimport) int WINAPI sendto(SOCKET, const char *, int, int, const struct sockaddr *, int);
__declspec(dllimport) int WINAPI recvfrom(SOCKET, char *, int, int, struct sockaddr *, int *);
__declspec(dllimport) int WINAPI closesocket(SOCKET);
__declspec(dllimport) int WINAPI shutdown(SOCKET, int);
__declspec(dllimport) int WINAPI setsockopt(SOCKET, int, int, const char *, int);
__declspec(dllimport) int WINAPI getsockopt(SOCKET, int, int, char *, int *);
__declspec(dllimport) int WINAPI ioctlsocket(SOCKET, long, unsigned long *);

__declspec(dllimport) int WINAPI getpeername(SOCKET, struct sockaddr *, int *);
__declspec(dllimport) int WINAPI getsockname(SOCKET, struct sockaddr *, int *);
__declspec(dllimport) char *WINAPI inet_ntoa(struct in_addr);
__declspec(dllimport) unsigned short WINAPI htons(unsigned short);
__declspec(dllimport) unsigned short WINAPI ntohs(unsigned short);
__declspec(dllimport) unsigned long WINAPI htonl(unsigned int);
__declspec(dllimport) unsigned int WINAPI ntohl(unsigned int);
__declspec(dllimport) int WINAPI inet_pton(int, const char *, void *);
__declspec(dllimport) const char *WINAPI inet_ntop(int, const void *, char *, size_t);

#endif /* RYWIN_WINSOCK2_H */
