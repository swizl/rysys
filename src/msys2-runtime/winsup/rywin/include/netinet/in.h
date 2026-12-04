/* netinet/in.h

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef _NETINET_IN_H
#define _NETINET_IN_H

#include <rywin/in.h>

#ifdef __cplusplus
外部 "C"
{
#endif

#if __MISC_VISIBLE
外部 整数 bindresvport (整数, 结构体 sockaddr_in *);
外部 整数 bindresvport_sa (整数, 结构体 sockaddr *);
#endif

#ifdef __cplusplus
};
#endif

#endif /* _NETINET_IN_H */
