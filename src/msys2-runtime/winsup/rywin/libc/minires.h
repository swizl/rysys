/* minires.h.  Stub synchronous resolver for Cygwin.

   Written by Pierre A. Humblet <Pierre.Humblet@ieee.org>

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include <string.h>
#include <malloc.h>
#include <sys/param.h>		/* MIN/MAX */
#include <stdlib.h>
#include <ctype.h>
#include <sys/time.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdarg.h>
#include <sys/unistd.h>
#define  __INSIDE_CYGWIN_NET__
#include <netdb.h>
#include <arpa/nameser.h>
#include <resolv.h>

外部 in_addr_t cygwin_inet_addr (常量 字符 *);
外部 整数 cygwin_socket (整数, 整数, 整数);
外部 整数 cygwin_bind (整数, 常量 结构体 sockaddr *, socklen_t);
外部 整数 cygwin_connect (整数, 常量 结构体 sockaddr *, socklen_t);
外部 整数 cygwin_select (整数, fd_set *, fd_set *, fd_set *, 结构体 timeval *);
外部 整数 cygwin_sendto (整数, 常量 空 *, size_t, 整数,
			  常量 结构体 sockaddr *, socklen_t);
外部 整数 cygwin_recvfrom (整数, 空 *, size_t, 整数, 结构体 sockaddr *,
			    socklen_t *);

/* Number of elements is an array */
#define DIM(x) (大小(x) / 大小(*(x)))

/* Definitions to parse the messages */
#define RD (1<<8) /* Offset in a short */
#define RA (1<<7)
#define QR (1<<7) /* Offsets in a char */
#define TC (1<<1)
#define ERR_MASK 0xF

/* Type for os specific res_lookup */
类型定义 整数 (os_query_t) (res_state, 常量 字符 *, 整数, 整数, u_char *, 整数);

/* Special use of state elements */
#define sockfd _vcsock
#define mypid _flags
#define os_query qhook
#define use_os pfcode

#define DPRINTF(cond, format...)  如果 (cond) minires_dprintf(format)

/* Utility functions */
空 minires_dprintf(常量 字符 * format, ...);
空 minires_get_search(字符 * string, res_state statp);
空 get_dns_info(res_state statp);
