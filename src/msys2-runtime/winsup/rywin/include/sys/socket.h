/* sys/socket.h

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef _SYS_SOCKET_H
#define _SYS_SOCKET_H

#include <features.h>
#include <rywin/socket.h>

#ifdef __cplusplus
外部 "C"
{
#endif

#ifndef __INSIDE_CYGWIN_NET__
  整数 accept (整数, 结构体 sockaddr *__peer, socklen_t *);
  整数 accept4 (整数, 结构体 sockaddr *__peer, socklen_t *, 整数 flags);
  整数 bind (整数, 常量 结构体 sockaddr *__my_addr, socklen_t __addrlen);
  整数 connect (整数, 常量 结构体 sockaddr *, socklen_t);
  整数 getpeername (整数, 结构体 sockaddr *__peer, socklen_t *);
  整数 getsockname (整数, 结构体 sockaddr *__addr, socklen_t *);
  整数 listen (整数, 整数 __n);
  ssize_t recv (整数, 空 *__buff, size_t __len, 整数 __flags);
  ssize_t recvfrom (整数, 空 *__buff, size_t __len, 整数 __flags,
		    结构体 sockaddr *__from, socklen_t *__fromlen);
  ssize_t recvmsg(整数 s, 结构体 msghdr *msg, 整数 flags);
  ssize_t send (整数, 常量 空 *__buff, size_t __len, 整数 __flags);
  ssize_t sendmsg(整数 s, 常量 结构体 msghdr *msg, 整数 flags);
  ssize_t sendto (整数, 常量 空 *, size_t __len, 整数 __flags,
		  常量 结构体 sockaddr *__to, socklen_t __tolen);
  整数 setsockopt (整数 __s, 整数 __level, 整数 __optname, 常量 空 *optval,
		  socklen_t __optlen);
  整数 getsockopt (整数 __s, 整数 __level, 整数 __optname, 空 *__optval,
		  socklen_t *__optlen);
  整数 shutdown (整数, 整数);
  整数 socket (整数 __family, 整数 __type, 整数 __protocol);
  整数 sockatmark (整数 __fd);
  整数 socketpair (整数 __domain, 整数 __type, 整数 __protocol, 整数 __fds[2]);

  结构体 servent *getservbyname (常量 字符 *__name, 常量 字符 *__proto);
#endif

#ifdef __cplusplus
};
#endif

#if __SSP_FORTIFY_LEVEL > 0
#include <ssp/socket.h>
#endif

#endif /* _SYS_SOCKET_H */
