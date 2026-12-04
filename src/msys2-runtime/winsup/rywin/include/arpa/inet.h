/* arpa/inet.h

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef _ARPA_INET_H
#define _ARPA_INET_H

#include <netinet/in.h>

#ifdef __cplusplus
外部 "C"
{
#endif

#ifndef __INSIDE_CYGWIN_NET__
in_addr_t inet_addr (常量 字符 *);
整数 inet_aton (常量 字符 *, 结构体 in_addr *);
in_addr_t inet_lnaof (结构体 in_addr);
结构体 in_addr inet_makeaddr (无符号 长整型 , 无符号 长整型);
in_addr_t inet_netof (结构体 in_addr);
in_addr_t inet_network (常量 字符 *);
字符 *inet_ntoa (结构体 in_addr);
整数 inet_pton (整数, 常量 字符 *, 空 *);
常量 字符 *inet_ntop (整数, 常量 空 *, 字符 *, socklen_t);
#endif

#ifdef __cplusplus
};
#endif

#endif /* _ARPA_INET_H */
