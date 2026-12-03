/* net.cc: network-related routines.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

/* #define DEBUG_NEST_ON 1 */

#define  __INSIDE_CYGWIN_NET__
#define USE_SYS_TYPES_FD_SET
#define __WSA_ERR_MACROS_DEFINED
#include "winsup.h"
/* 2014-04-24: Current Mingw headers define sockaddr_in6 using u_long (8 byte)
   because a redefinition for LP64 systems is missing.  This leads to a wrong
   definition and size of sockaddr_in6 when building with winsock headers. */
#undef u_long
#define u_long __ms_u_long
#include <w32api/ws2tcpip.h>
/* 2025-06-09: win32api headers v13 now define a cmsghdr type which clashes with
   our socket.h. Arrange not to see it here. */
#undef cmsghdr
#define cmsghdr __ms_cmsghdr
#include <w32api/mswsock.h>
#undef cmsghdr
#include <w32api/iphlpapi.h>
#define gethostname cygwin_gethostname
#include <unistd.h>
#undef gethostname
#include <ifaddrs.h>
#include <netdb.h>
#include <asm/byteorder.h>
#include "shared_info.h"
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#include "tls_pbuf.h"

/* Unfortunately defined in Windows header files and arpa/nameser_compat.h. */
#undef NOERROR
#undef DELETE
#define _CYGWIN_IN_H
#include <resolv.h>

外部 "C"
{
  整数 h_errno;

  整数 sscanf (常量 字符 *, 常量 字符 *, ...);
  整数 cygwin_inet_pton(整数, 常量 字符 *, 空 *);
  常量 字符 *cygwin_inet_ntop (整数, 常量 空 *, 字符 *, socklen_t);
  整数 dn_length1(常量 无符号 字符 *, 常量 无符号 字符 *,
		 常量 无符号 字符 *);
}				/* End of "C" section */

常量 结构体 in6_addr in6addr_any = IN6ADDR_ANY_INIT;
常量 结构体 in6_addr in6addr_loopback = IN6ADDR_LOOPBACK_INIT;

静态 fhandler_socket *
get (常量 整数 fd)
{
  cygheap_fdget cfd (fd);

  如果 (cfd < 0)
    返回 NULL;

  fhandler_socket *常量 fh = cfd->is_socket ();

  如果 (!fh || (fh->get_flags () & O_PATH))
    {
      set_errno (ENOTSOCK);
      返回 NULL;
    }

  返回 fh;
}

/* exported as inet_ntoa: BSD 4.3 */
外部 "C" 字符 *
cygwin_inet_ntoa (结构体 in_addr in)
{
  字符 buf[20];
  常量 字符 *res = cygwin_inet_ntop (AF_INET, &in, buf, 大小 buf);

  如果 (_my_tls.locals.ntoa_buf)
    {
      free (_my_tls.locals.ntoa_buf);
      _my_tls.locals.ntoa_buf = NULL;
    }
  如果 (res)
    _my_tls.locals.ntoa_buf = strdup (res);
  返回 _my_tls.locals.ntoa_buf;
}

/* inet_netof is in the standard BSD sockets library.  It is useless
   for modern networks, since it assumes network values which are no
   longer meaningful, but some existing code calls it.  */

外部 "C" 无符号 长整型
inet_netof (结构体 in_addr in)
{
  无符号 长整型 i, res;

  i = ntohl (in.s_addr);
  如果 (IN_CLASSA (i))
    res = (i & IN_CLASSA_NET) >> IN_CLASSA_NSHIFT;
  否则 如果 (IN_CLASSB (i))
    res = (i & IN_CLASSB_NET) >> IN_CLASSB_NSHIFT;
  否则
    res = (i & IN_CLASSC_NET) >> IN_CLASSC_NSHIFT;

  返回 res;
}

/* inet_makeaddr is in the standard BSD sockets library.  It is
   useless for modern networks, since it assumes network values which
   are no longer meaningful, but some existing code calls it.  */

外部 "C" 结构体 in_addr
inet_makeaddr (整数 net, 整数 lna)
{
  无符号 长整型 i;
  结构体 in_addr in;

  如果 (net < IN_CLASSA_MAX)
    i = (net << IN_CLASSA_NSHIFT) | (lna & IN_CLASSA_HOST);
  否则 如果 (net < IN_CLASSB_MAX)
    i = (net << IN_CLASSB_NSHIFT) | (lna & IN_CLASSB_HOST);
  否则 如果 (net < 0x1000000)
    i = (net << IN_CLASSC_NSHIFT) | (lna & IN_CLASSC_HOST);
  否则
    i = net | lna;

  in.s_addr = htonl (i);


  返回 in;
}

静态 常量 整数 wsock_errmap[] =
{
  0,			/* WSABASEERR (10000) */
  0,			/* 10001 */
  0,			/* 10002 */
  0,			/* 10003 */
  EINTR,		/* WSAEINTR */
  0,			/* 10005 */
  0,			/* 10006 */
  0,			/* 10007 */
  0,			/* 10008 */
  EBADF,		/* WSAEBADF */
  0,			/* 10010 */
  0,			/* 10011 */
  0,			/* 10012 */
  EACCES,		/* WSAEACCES */
  EFAULT,		/* WSAEFAULT */
  0,			/* 10015 */
  0,			/* 10016 */
  0,			/* 10017 */
  0,			/* 10018 */
  0,			/* 10019 */
  0,			/* 10020 */
  0,			/* 10021 */
  EINVAL,		/* WSAEINVAL */
  0,			/* 10023 */
  EMFILE,		/* WSAEMFILE */
  0,			/* 10025 */
  0,			/* 10026 */
  0,			/* 10027 */
  0,			/* 10028 */
  0,			/* 10029 */
  0,			/* 10030 */
  0,			/* 10031 */
  0,			/* 10032 */
  0,			/* 10033 */
  0,			/* 10034 */
  EWOULDBLOCK,		/* WSAEWOULDBLOCK */
  EINPROGRESS,		/* WSAEINPROGRESS */
  EALREADY,		/* WSAEALREADY */
  ENOTSOCK,		/* WSAENOTSOCK */
  EDESTADDRREQ,		/* WSAEDESTADDRREQ */
  EMSGSIZE,		/* WSAEMSGSIZE */
  EPROTOTYPE,		/* WSAEPROTOTYPE */
  ENOPROTOOPT,		/* WSAENOPROTOOPT */
  EPROTONOSUPPORT,	/* WSAEPROTONOSUPPORT */
  ESOCKTNOSUPPORT,	/* WSAESOCKTNOSUPPORT */
  EOPNOTSUPP,		/* WSAEOPNOTSUPP */
  EPFNOSUPPORT,		/* WSAEPFNOSUPPORT */
  EAFNOSUPPORT,		/* WSAEAFNOSUPPORT */
  EADDRINUSE,		/* WSAEADDRINUSE */
  EADDRNOTAVAIL,	/* WSAEADDRNOTAVAIL */
  ENETDOWN,		/* WSAENETDOWN */
  ENETUNREACH,		/* WSAENETUNREACH */
  ENETRESET,		/* WSAENETRESET */
  ECONNABORTED,		/* WSAECONNABORTED */
  ECONNRESET,		/* WSAECONNRESET */
  ENOBUFS,		/* WSAENOBUFS */
  EISCONN,		/* WSAEISCONN */
  ENOTCONN,		/* WSAENOTCONN */
  ESHUTDOWN,		/* WSAESHUTDOWN */
  ETOOMANYREFS,		/* WSAETOOMANYREFS */
  ETIMEDOUT,		/* WSAETIMEDOUT */
  ECONNREFUSED,		/* WSAECONNREFUSED */
  ELOOP,		/* WSAELOOP */
  ENAMETOOLONG,		/* WSAENAMETOOLONG */
  EHOSTDOWN,		/* WSAEHOSTDOWN */
  EHOSTUNREACH,		/* WSAEHOSTUNREACH */
  ENOTEMPTY,		/* WSAENOTEMPTY */
  EPROCLIM,		/* WSAEPROCLIM */
  EUSERS,		/* WSAEUSERS */
  EDQUOT,		/* WSAEDQUOT */
  ESTALE,		/* WSAESTALE */
  EREMOTE,		/* WSAEREMOTE */
};

整数
find_winsock_errno (DWORD why)
{
  如果 (!why)
    返回 0;
  如果 (why < WSABASEERR)
    geterrno_from_win_error (why, EACCES);

  why -= WSABASEERR;
  如果 (why < 大小 wsock_errmap / 大小 wsock_errmap[0])
    返回 wsock_errmap[why];

  返回 EACCES;
}

空
__set_winsock_errno (常量 字符 *fn, 整数 ln)
{
  DWORD werr = WSAGetLastError ();
  整数 err = find_winsock_errno (werr);

  set_errno (err);
  syscall_printf ("%s:%d - winsock error %u -> errno %d", fn, ln, werr, err);
}

静态 常量 结构体 host_errmap_t
{
  DWORD w;		 /* windows version of error */
  常量 字符 *s;	 /* error text returned by herror and hstrerror */
  整数 e;		 /* errno version of error */
} host_errmap[] = {
  {WSAHOST_NOT_FOUND, "Unknown host", HOST_NOT_FOUND},
  {WSATRY_AGAIN, "Host name lookup failure", TRY_AGAIN},
  {WSANO_RECOVERY, "Unknown server error", NO_RECOVERY},
  {WSANO_DATA, "No address associated with name", NO_DATA},
  {0, NULL, 0}
};

静态 空
set_host_errno ()
{
  整数 i;

  DWORD why = WSAGetLastError ();

  循环 (i = 0; host_errmap[i].w != 0; ++i)
    如果 (why == host_errmap[i].w)
      中断;

  如果 (host_errmap[i].w != 0)
    h_errno = host_errmap[i].e;
  否则
    h_errno = NETDB_INTERNAL;
}

内联 整数
DWORD_round (整数 n)
{
  返回 大小 (DWORD) * (((n + 大小 (DWORD) - 1)) / 大小 (DWORD));
}

内联 整数
strlen_round (常量 字符 *s)
{
  如果 (!s)
    返回 0;
  返回 DWORD_round (strlen (s) + 1);
}

#pragma pack(push,2)
结构体 pservent
{
  字符 *s_name;
  字符 **s_aliases;
  短整型 s_port;
  字符 *s_proto;
};
#pragma pack(pop)

静态 常量 字符 *entnames[] = {"host", "proto", "serv"};

静态 unionent *
realloc_ent (unionent *&dst, 整数 sz)
{
  /* Allocate the storage needed.  Allocate a rounded size to attempt to force
     reuse of this buffer so that a poorly-written caller will not be using
     a freed buffer. */
  无符号 rsz = 256 * ((sz + 255) / 256);
  unionent * ptr;
  如果 ((ptr = (unionent *) realloc (dst, rsz)))
    dst = ptr;
  返回 ptr;
}

静态 内联 hostent *
realloc_ent (整数 sz, hostent *)
{
  返回 (hostent *) realloc_ent (_my_tls.locals.hostent_buf, sz);
}

/* Generic "dup a {host,proto,serv}ent structure" function.
   This is complicated because we need to be able to free the
   structure at any point and we can't rely on the pointer contents
   being untouched by callers.  So, we allocate a chunk of memory
   large enough to hold the structure and all of the stuff it points
   to then we copy the source into this new block of memory.
   The 'unionent' struct is a union of all of the currently used
   *ent structure.  */

/* For some baffling reason, somebody at Microsoft decided that it would be
   a good idea to exchange the s_port and s_proto members in the servent
   structure. */
结构体 win64_servent
{
  字符  *s_name;
  字符 **s_aliases;
  字符  *s_proto;
  短整型  s_port;
};
#define WIN_SERVENT(x)	((win64_servent *)(x))

#ifdef DEBUGGING
静态 空 *
#else
静态 内联 空 *
#endif
dup_ent (unionent *&dst, unionent *src, unionent::struct_type type)
{
  如果 (dst)
    debug_printf ("old %sent structure \"%s\" %p\n", entnames[type],
		  dst->name, dst);

  如果 (!src)
    {
      set_winsock_errno ();
      返回 NULL;
    }

  debug_printf ("duping %sent \"%s\", %p", entnames[type], src->name, src);

  /* Find the size of the raw structure minus any character strings, etc. */
  整数 sz, struct_sz;
  开关 (type)
    {
    情况 unionent::t_protoent:
      struct_sz = 大小 (protoent);
      中断;
    情况 unionent::t_servent:
      struct_sz = 大小 (servent);
      中断;
    情况 unionent::t_hostent:
      struct_sz = 大小 (hostent);
      中断;
    默认:
      api_fatal ("called with invalid value %d", type);
      中断;
    }

  /* Every *ent begins with a name.  Calculate its length. */
  整数 namelen = strlen_round (src->name);
  sz = struct_sz + namelen;

  字符 **av;
  /* The next field in every *ent is an argv list of "something".
     Calculate the number of components and how much space the
     character strings will take.  */
  整数 list_len = 0;
  循环 (av = src->list; av && *av; av++)
    {
      list_len++;
      sz += 大小 (字符 **) + strlen_round (*av);
    }

  /* NULL terminate if there actually was a list */
  如果 (av)
    {
      sz += 大小 (字符 **);
      list_len++;
    }

  /* Do servent/hostent specific processing */
  整数 protolen = 0;
  整数 addr_list_len = 0;
  如果 (type == unionent::t_servent)
    {
      如果 (WIN_SERVENT (src)->s_proto)
	sz += (protolen = strlen_round (WIN_SERVENT (src)->s_proto));
    }
  否则 如果 (type == unionent::t_hostent)
    {
      /* Calculate the length and storage used for h_addr_list */
      循环 (av = src->h_addr_list; av && *av; av++)
	{
	  addr_list_len++;
	  sz += 大小 (字符 **) + DWORD_round (src->h_len);
	}
      如果 (av)
	{
	  sz += 大小 (字符 **);
	  addr_list_len++;
	}
    }

  /* Allocate the storage needed.  */
  如果 (realloc_ent (dst, sz))
    {
      memset (dst, 0, sz);
      /* This field is common to all *ent structures but named differently
	 in each, of course.  Also, take 64 bit Windows servent weirdness
	 into account. */
      如果 (type == unionent::t_servent)
	dst->port_proto_addrtype = WIN_SERVENT (src)->s_port;
      否则
	dst->port_proto_addrtype = src->port_proto_addrtype;

      字符 *dp = ((字符 *) dst) + struct_sz;
      如果 (namelen)
	{
	  /* Copy the name field to dst, using space just beyond the end of
	     the dst structure. */
	  strcpy (dst->name = dp, src->name);
	  dp += namelen;
	}

      /* Copy the 'list' type to dst, using space beyond end of structure
	 + storage for name. */
      如果 (src->list)
	{
	  字符 **dav = dst->list = (字符 **) dp;
	  dp += 大小 (字符 **) * list_len;
	  循环 (av = src->list; av && *av; av++)
	    {
	      整数 len = strlen (*av) + 1;
	      memcpy (*dav++ = dp, *av, len);
	      dp += DWORD_round (len);
	    }
	}

      /* Do servent/protoent/hostent specific processing. */
      如果 (type == unionent::t_protoent)
	debug_printf ("protoent %s %p %y", dst->name, dst->list, dst->port_proto_addrtype);
      否则 如果 (type == unionent::t_servent)
	{
	  如果 (WIN_SERVENT (src)->s_proto)
	    {
	      strcpy (dst->s_proto = dp, WIN_SERVENT (src)->s_proto);
	      dp += protolen;
	    }
	}
      否则 如果 (type == unionent::t_hostent)
	{
	  /* Transfer h_len and duplicate contents of h_addr_list, using
	     memory after 'list' allocation. */
	  dst->h_len = src->h_len;
	  字符 **dav = dst->h_addr_list = (字符 **) dp;
	  dp += 大小 (字符 **) * addr_list_len;
	  循环 (av = src->h_addr_list; av && *av; av++)
	    {
	      memcpy (*dav++ = dp, *av, src->h_len);
	      dp += DWORD_round (src->h_len);
	    }
	}
    }
  debug_printf ("duped %sent \"%s\", %p", entnames[type], dst ? dst->name : "<null!>", dst);
  返回 dst;
}

静态 内联 hostent *
dup_ent (hostent *src)
{
  返回 (hostent *) dup_ent (_my_tls.locals.hostent_buf, (unionent *) src, unionent::t_hostent);
}

静态 内联 protoent *
dup_ent (protoent *src)
{
  返回 (protoent *) dup_ent (_my_tls.locals.protoent_buf, (unionent *) src, unionent::t_protoent);
}

静态 内联 servent *
dup_ent (servent *src)
{
  返回 (servent *) dup_ent (_my_tls.locals.servent_buf, (unionent *) src, unionent::t_servent);
}

/* exported as getprotobyname: POSIX.1-2001, POSIX.1-2008, 4.3BSD */
外部 "C" 结构体 protoent *
cygwin_getprotobyname (常量 字符 *p)
{
  __try
    {
      返回 dup_ent (getprotobyname (p));
    }
  __except (EFAULT) {}
  __endtry
  返回 NULL;
}

/* exported as getprotobynumber: POSIX.1-2001, POSIX.1-2008, 4.3BSD */
外部 "C" 结构体 protoent *
cygwin_getprotobynumber (整数 number)
{
  返回 dup_ent (getprotobynumber (number));
}

/* exported as socket: POSIX.1-2001, POSIX.1-2008, 4.4BSD */
外部 "C" 整数
cygwin_socket (整数 af, 整数 type, 整数 protocol)
{
  整数 res = -1;
  常量 device *dev;
  fhandler_socket *fh;

  整数 flags = type & _SOCK_FLAG_MASK;
  type &= ~_SOCK_FLAG_MASK;

  debug_printf ("socket (%d, %d (flags %y), %d)", af, type, flags, protocol);

  开关 (af)
    {
    情况 AF_LOCAL:
#ifndef __WITH_AF_UNIX
      dev = af_local_dev;
#else
    情况 AF_UNIX:
      dev = (af == AF_LOCAL) ? af_local_dev : af_unix_dev;
#endif /* __WITH_AF_UNIX */
      中断;
    情况 AF_INET:
    情况 AF_INET6:
      dev = af_inet_dev;
      中断;
    默认:
      set_errno (EAFNOSUPPORT);
      跳转 done;
    }

  如果 ((flags & ~(SOCK_NONBLOCK | SOCK_CLOEXEC)) != 0)
    {
      set_errno (EINVAL);
      跳转 done;
    }

    {
      cygheap_fdnew fd;

      如果 (fd < 0)
	跳转 done;
      fh = (fhandler_socket *) build_fh_dev (*dev);
      如果 (fh && fh->socket (af, type, protocol, flags) == 0)
	{
	  fd = fh;
	  如果 (fd <= 2)
	    set_std_handle (fd);
	  res = fd;
	}
      否则
	删除 fh;
    }

done:
  syscall_printf ("%R = socket(%d, %d (flags %y), %d)",
		  res, af, type, flags, protocol);
  返回 res;
}

/* exported as sendto: 4.4BSD, SVr4, POSIX.1-2001 */
外部 "C" ssize_t
cygwin_sendto (整数 fd, 常量 空 *buf, size_t len, 整数 flags,
	       常量 结构体 sockaddr *to, socklen_t tolen)
{
  ssize_t res = -1;

  pthread_testcancel ();

  __try
    {
      fhandler_socket *fh = get (fd);
      如果 (fh)
	res = fh->sendto (buf, len, flags, to, tolen);
    }
  __except (EFAULT) {}
  __endtry
  syscall_printf ("%lR = sendto(%d, %p, %ld, %y, %p, %d)",
		  res, fd, buf, len, flags, to, tolen);
  返回 res;
}

/* exported as recvfrom: 4.4BSD, SVr4, POSIX.1-2001 */
外部 "C" ssize_t
cygwin_recvfrom (整数 fd, 空 *buf, size_t len, 整数 flags,
		 结构体 sockaddr *from, socklen_t *fromlen)
{
  ssize_t res = -1;

  pthread_testcancel ();

  __try
    {
      fhandler_socket *fh = get (fd);
      如果 (fh)
	/* Originally we shortcircuited here if res == 0.
	   Allow 0 bytes buffer.  This is valid in POSIX and handled in
	   fhandler_socket::recv_internal.  If we shortcircuit, we fail
	   to deliver valid error conditions and peer address. */
	res = fh->recvfrom (buf, len, flags, from, fromlen);
    }
  __except (EFAULT) {}
  __endtry
  syscall_printf ("%lR = recvfrom(%d, %p, %ld, %y, %p, %p)",
		  res, fd, buf, len, flags, from, fromlen);
  返回 res;
}

/* exported as setsockopt: POSIX.1-2001,  POSIX.1-2008,  SVr4,  4.4BSD */
外部 "C" 整数
cygwin_setsockopt (整数 fd, 整数 level, 整数 optname, 常量 空 *optval,
		   socklen_t optlen)
{
  整数 ret = -1;

  __try
    {
      fhandler_socket *fh = get (fd);
      如果 (fh)
	ret = fh->setsockopt (level, optname, optval, optlen);
    }
  __except (EFAULT) {}
  __endtry
  syscall_printf ("%R = setsockopt(%d, %d, %y, %p, %d)",
                  ret, fd, level, optname, optval, optlen);
  返回 ret;
}

/* exported as getsockopt: POSIX.1-2001,  POSIX.1-2008,  SVr4,  4.4BSD */
外部 "C" 整数
cygwin_getsockopt (整数 fd, 整数 level, 整数 optname, 空 *optval,
		   socklen_t *optlen)
{
  整数 ret = -1;

  __try
    {
      fhandler_socket *fh = get (fd);
      如果 (fh)
	ret = fh->getsockopt (level, optname, optval, optlen);
    }
  __except (EFAULT) {}
  __endtry
  syscall_printf ("%R = getsockopt(%d, %d, %y, %p, %p)",
                  ret, fd, level, optname, optval, optlen);
  返回 ret;
}

/* POSIX.1-2001 */
外部 "C" 整数
sockatmark (整数 fd)
{
  整数 ret;
  cygheap_fdget cfd (fd);

  如果 (cfd < 0)
    返回 -1;

  fhandler_socket *常量 fh = cfd->is_socket ();
  如果 (!fh)
    set_errno (ENOTSOCK);
  否则 如果 (fh->get_flags () & O_PATH)
    set_errno (EBADF);
  否则 如果 (fh->ioctl (SIOCATMARK, &ret) != -1)
    返回 ret;
  返回 -1;
}

/* BSD */
外部 "C" 整数
getpeereid (整数 fd, uid_t *euid, gid_t *egid)
{
  fhandler_socket *fh = get (fd);
  如果 (fh)
    返回 fh->getpeereid (NULL, euid, egid);
  返回 -1;
}

/* exported as connect: POSIX.1-2001, POSIX.1-2008, SVr4, 4.4BSD */
外部 "C" 整数
cygwin_connect (整数 fd, 常量 结构体 sockaddr *name, socklen_t namelen)
{
  整数 res = -1;

  pthread_testcancel ();

  __try
    {
      fhandler_socket *fh = get (fd);
      如果 (fh)
	res = fh->connect (name, namelen);
    }
  __except (EFAULT) {}
  __endtry
  syscall_printf ("%R = connect(%d, %p, %d)", res, fd, name, namelen);
  返回 res;
}

/* exported as getservbyname: POSIX.1-2001, POSIX.1-2008, 4.3BSD */
外部 "C" 结构体 servent *
cygwin_getservbyname (常量 字符 *name, 常量 字符 *proto)
{
  servent *res = NULL;

  __try
    {
      res = dup_ent (getservbyname (name, proto));
    }
  __except (EFAULT) {}
  __endtry
  syscall_printf ("%p = getservbyname (%s, %s)", res, name, proto);
  返回 res;
}

/* exported as getservbyport: POSIX.1-2001, POSIX.1-2008, 4.3BSD */
外部 "C" 结构体 servent *
cygwin_getservbyport (整数 port, 常量 字符 *proto)
{
  servent *res = NULL;

  __try
    {
      res = dup_ent (getservbyport (port, proto));
    }
  __except (EFAULT) {}
  __endtry
  syscall_printf ("%p = getservbyport (%d, %s)", res, port, proto);
  返回 res;
}

外部 "C" 整数
cygwin_gethostname (字符 *name, size_t len)
{
  __try
    {
      PFIXED_INFO info = NULL;
      ULONG size = 0;

      如果 (GetNetworkParams(info, &size) == ERROR_BUFFER_OVERFLOW
	  && (info = (PFIXED_INFO) alloca(size))
	  && GetNetworkParams(info, &size) == ERROR_SUCCESS)
	{
	  strncpy(name, info->HostName, len);
	  debug_printf ("gethostname %s", name);
	  返回 0;
	}
      __seterrno ();
    }
  __except (EFAULT)
  __endtry
  返回 -1;
}

外部 "C" 整数
sethostname (常量 字符 *name, size_t len)
{
  WCHAR wname[MAX_COMPUTERNAME_LENGTH + 1];

  sys_mbstowcs (wname, MAX_COMPUTERNAME_LENGTH + 1, name, len);
  如果 (!SetComputerNameExW (ComputerNamePhysicalDnsHostname, wname))
    {
      __seterrno ();
      返回 -1;
    }
  返回 0;
}

/* getdomainname: 4.4BSD */
外部 "C" 整数
getdomainname (字符 *domain, size_t len)
{
  __try
    {
      PFIXED_INFO info = NULL;
      ULONG size = 0;

      如果 (GetNetworkParams(info, &size) == ERROR_BUFFER_OVERFLOW
	  && (info = (PFIXED_INFO) alloca(size))
	  && GetNetworkParams(info, &size) == ERROR_SUCCESS)
	{
	  strncpy(domain, info->DomainName, len);
	  debug_printf ("getdomainname %s", domain);
	  返回 0;
	}
      __seterrno ();
    }
  __except (EFAULT)
  __endtry
  返回 -1;
}

/* exported as gethostbyname: POSIX.1-2001 */
外部 "C" 结构体 hostent *
cygwin_gethostbyname (常量 字符 *name)
{
  无符号 字符 tmp_addr[4];
  结构体 hostent tmp, *h;
  字符 *tmp_aliases[1] = {0};
  字符 *tmp_addr_list[2] = {0,0};
  无符号 整数 a, b, c, d;
  字符 dummy;
  hostent *res = NULL;

  __try
    {
      如果 (sscanf (name, "%u.%u.%u.%u%c", &a, &b, &c, &d, &dummy) != 4
	  || a >= 256 || b >= 256 || c >= 256 || d >= 256)
	h = gethostbyname (name);
      否则
	{
	  /* In case you don't have DNS, at least x.x.x.x still works */
	  memset (&tmp, 0, 大小 (tmp));
	  tmp_addr[0] = a;
	  tmp_addr[1] = b;
	  tmp_addr[2] = c;
	  tmp_addr[3] = d;
	  tmp_addr_list[0] = (字符 *) tmp_addr;
	  tmp.h_name = name;
	  tmp.h_aliases = tmp_aliases;
	  tmp.h_addrtype = 2;
	  tmp.h_length = 4;
	  tmp.h_addr_list = tmp_addr_list;
	  h = &tmp;
	}

      res = dup_ent (h);
      如果 (res)
	debug_printf ("h_name %s", res->h_name);
      否则
	{
	  debug_printf ("dup_ent returned NULL for name %s, h %p", name, h);
	  set_host_errno ();
	}
    }
  __except (EFAULT)
    {
      res = NULL;
    }
  __endtry
  返回 res;
}

/* exported as gethostbyaddr: POSIX.1-2001 */
外部 "C" 结构体 hostent *
cygwin_gethostbyaddr (常量 空 *addr, socklen_t len, 整数 type)
{
  hostent *res = NULL;

  __try
    {
      res = dup_ent (gethostbyaddr ((常量 字符 *) addr, len, type));
      如果 (res)
	debug_printf ("h_name %s", res->h_name);
      否则
	set_host_errno ();
    }
  __except (EFAULT)
    {
      res = NULL;
    }
  __endtry
  返回 res;
}

静态 空
memcpy4to6 (字符 *dst, 常量 u_int8_t *src)
{
  常量 无符号 整数 h[] = {0, 0, htonl (0xFFFF)};
  memcpy (dst, h, 12);
  memcpy (dst + 12, src, NS_INADDRSZ);
}

/* gethostby_specials: RFC 6761
   Handles numerical addresses and special names for gethostbyname2 */
静态 hostent *
gethostby_specials (常量 字符 *name, 常量 整数 af,
		    常量 整数 addrsize_in, 常量 整数 addrsize_out)
{
  整数 namelen = strlen (name);
  /* Ignore a final '.' */
  如果 ((namelen == 0) || ((namelen -= (name[namelen - 1] == '.')) == 0))
    {
      set_errno (EINVAL);
      h_errno = NETDB_INTERNAL;
      返回 NULL;
    }

  整数 res;
  u_int8_t address[NS_IN6ADDRSZ];
  /* Test for numerical addresses */
  res = cygwin_inet_pton(af, name, address);
  /* Test for special domain names */
  如果 (res != 1)
    {
      {
	字符 常量 match[] = "invalid";
	整数 常量 matchlen = 大小(match) - 1;
	整数 start = namelen - matchlen;
	如果 ((start >= 0) && ((start == 0) || (name[start-1] == '.'))
	    && (strncasecmp (&name[start], match , matchlen) == 0))
	  {
	    h_errno = HOST_NOT_FOUND;
	    返回 NULL;
	  }
      }
      {
	字符 常量 match[] = "localhost";
	整数 常量 matchlen = 大小(match) - 1;
	整数 start = namelen - matchlen;
	如果 ((start >= 0) && ((start == 0) || (name[start-1] == '.'))
	    && (strncasecmp (&name[start], match , matchlen) == 0))
	  {
	    res = 1;
	    如果 (af == AF_INET)
	      {
		address[0] = 127;
		address[1] = address[2] = 0;
		address[3] = 1;
	      }
	    否则
	      {
		memset (address, 0, NS_IN6ADDRSZ);
		address[NS_IN6ADDRSZ-1] = 1;
	      }
	  }
      }
    }
  如果 (res != 1)
    返回 NULL;

  整数 常量 alias_count = 0, address_count = 1;
  字符 * string_ptr;
  整数 sz = DWORD_round (大小(hostent))
    + 大小 (字符 *) * (alias_count + address_count + 2)
    + namelen + 1
    + address_count * addrsize_out;
  hostent *ret = realloc_ent (sz,  (hostent *) NULL);
  如果 (!ret)
    {
      /* errno is already set */
      h_errno = NETDB_INTERNAL;
      返回 NULL;
    }

  ret->h_addrtype = af;
  ret->h_length = addrsize_out;
  ret->h_aliases = (字符 **) (((字符 *) ret) + DWORD_round (大小(hostent)));
  ret->h_addr_list = ret->h_aliases + alias_count + 1;
  string_ptr = (字符 *) (ret->h_addr_list + address_count + 1);
  ret->h_name = string_ptr;

  memcpy (string_ptr, name, namelen);
  string_ptr[namelen] = 0;
  string_ptr += namelen + 1;

  ret->h_addr_list[0] = string_ptr;
  如果 (addrsize_in != addrsize_out)
    {
      memcpy4to6 (string_ptr, address);
      ret->h_addrtype = AF_INET6;
    }
  否则
    memcpy (string_ptr, address, addrsize_out);

  ret->h_aliases[alias_count] = NULL;
  ret->h_addr_list[address_count] = NULL;

  返回 ret;
}

静态 hostent *
gethostby_helper (常量 字符 *name, 常量 整数 af, 常量 整数 type,
		  常量 整数 addrsize_in, 常量 整数 addrsize_out)
{
  /* Get the data from the name server */
  常量 整数 maxcount = 3;
  整数 old_errno, ancount = 0, anlen = 1024, msgsize = 0;
  无符号 字符 *ptr, *msg = NULL;
  整数 sz;
  hostent *ret;
  字符 *string_ptr;

  当 ((anlen > msgsize) && (ancount++ < maxcount))
    {
      msgsize = anlen;
      ptr = (无符号 字符 *) realloc (msg, msgsize);
      如果 (ptr == NULL )
	{
	  old_errno = errno;
	  free (msg);
	  set_errno (old_errno);
	  h_errno = NETDB_INTERNAL;
	  返回 NULL;
	}
      msg = ptr;
      anlen = res_search (name, ns_c_in, type, msg, msgsize);
    }

  如果 (ancount >= maxcount)
    {
      free (msg);
      h_errno = NO_RECOVERY;
      返回 NULL;
    }
  如果 (anlen < 0) /* errno and h_errno are set */
    {
      old_errno = errno;
      free (msg);
      set_errno (old_errno);
      返回 NULL;
    }
  无符号 字符 *eomsg = msg + anlen - 1;

  /* We scan the answer records to determine the required memory size.
     They can be corrupted and we don't fully trust that the message
     follows the standard exactly. glibc applies some checks that
     we emulate.
     The answers are copied in the hostent structure in a second scan.
     To simplify the second scan we store information as follows:
     - "class" is replaced by the compressed name size
     - the first 16 bits of the "ttl" store the expanded name size + 1
     - the last 16 bits of the "ttl" store the offset to the next valid record.
     Note that "type" is rewritten in host byte order. */

  类 record {
  公开:
    无符号 type: 16;		// type
    无符号 complen: 16;       // class or compressed length
    无符号 namelen1: 16;      // expanded length (with final 0)
    无符号 next_o: 16;        // offset to next valid
    无符号 size: 16;          // data size
    无符号 字符 data[];       // data
    record * next () { 返回 (record *) (((字符 *) 这个) + next_o); }
    空 set_next ( record * nxt) { next_o = ((字符 *) nxt) - ((字符 *) 这个); }
    无符号 字符 *name () { 返回 (无符号 字符 *)
				    (((字符 *) 这个) - complen); }
  };

  record * anptr = NULL, * prevptr = NULL, * curptr;
  整数 i, alias_count = 0, string_size = 0, address_count = 0;
  整数 namelen1 = 0, address_len = 0, antype, anclass, ansize;
  无符号 complen;

  /* Get the count of answers */
  ancount = ntohs (((HEADER *) msg)->ancount);

  /* Skip the question, it was verified by res_send */
  ptr = msg + 大小 (HEADER);
  如果 ((complen = dn_skipname (ptr, eomsg)) < 0)
    跳转 corrupted;
  /* Point to the beginning of the answer section */
  ptr += complen + NS_QFIXEDSZ;

  /* Scan the answer records to determine the sizes */
  循环 (i = 0; i < ancount; i++, ptr = curptr->data + ansize)
    {
      如果 ((complen = dn_skipname (ptr, eomsg)) < 0)
	跳转 corrupted;

      curptr = (record *) (ptr + complen);
      antype = ntohs (curptr->type);
      anclass = ntohs (curptr->complen);
      ansize = ntohs (curptr->size);
      /* Class must be internet */
      如果 (anclass != ns_c_in)
	继续;

      curptr->complen = complen;
      如果 ((namelen1 = dn_length1 (msg, eomsg, curptr-> name())) <= 0)
	跳转 corrupted;

      如果 (antype == ns_t_cname)
	{
	  alias_count++;
	  string_size += namelen1;
	}
      否则 如果 (antype == type)
	{
	  ansize = ntohs (curptr->size);
	  如果 (ansize != addrsize_in)
	    继续;
	  如果 (address_count == 0)
	    {
	      address_len = namelen1;
	      string_size += namelen1;
	    }
	  否则 如果 (address_len != namelen1)
	    继续;
	  address_count++;
	}
      /* Update the records */
      curptr->type = antype; /* Host byte order */
      curptr->namelen1 = namelen1;
      如果 (! anptr)
	anptr = prevptr = curptr;
      否则
	{
	  prevptr->set_next (curptr);
	  prevptr = curptr;
	}
    }

  /* If there is no address, quit */
  如果 (address_count == 0)
    {
      free (msg);
      h_errno = NO_DATA;
      返回 NULL;
    }

  /* Determine the total size */
  sz = DWORD_round (大小(hostent))
       + 大小 (字符 *) * (alias_count + address_count + 2)
       + string_size
       + address_count * addrsize_out;

  ret = realloc_ent (sz,  (hostent *) NULL);
  如果 (! ret)
    {
      old_errno = errno;
      free (msg);
      set_errno (old_errno);
      h_errno = NETDB_INTERNAL;
      返回 NULL;
    }

  ret->h_addrtype = af;
  ret->h_length = addrsize_out;
  ret->h_aliases = (字符 **) (((字符 *) ret) + DWORD_round (大小(hostent)));
  ret->h_addr_list = ret->h_aliases + alias_count + 1;
  string_ptr = (字符 *) (ret->h_addr_list + address_count + 1);

  /* Rescan the answers */
  alias_count = address_count = 0;
  prevptr->set_next (prevptr + 1);

  循环 (curptr = anptr; curptr <= prevptr; curptr = curptr->next ())
    {
      antype = curptr->type;
      如果 (antype == ns_t_cname)
	{
	  dn_expand (msg, eomsg, curptr->name (), string_ptr, curptr->namelen1);
	  ret->h_aliases[alias_count++] = string_ptr;
	  string_ptr += curptr->namelen1;
	}
      否则
	{
	  如果 (address_count == 0)
	    {
	      dn_expand (msg, eomsg, curptr->name (), string_ptr,
			 curptr->namelen1);
	      ret->h_name = string_ptr;
	      string_ptr += curptr->namelen1;
	    }
	  ret->h_addr_list[address_count++] = string_ptr;
	  如果 (addrsize_in != addrsize_out)
	    {
	      memcpy4to6 (string_ptr, curptr->data);
	      ret->h_addrtype =  AF_INET6;
	    }
	  否则
	    memcpy (string_ptr, curptr->data, addrsize_in);
	  string_ptr += addrsize_out;
	}
    }

  free (msg);

  ret->h_aliases[alias_count] = NULL;
  ret->h_addr_list[address_count] = NULL;

  返回 ret;

corrupted:
  free (msg);
  /* Hopefully message corruption errors are temporary.
     Should it be NO_RECOVERY ? */
  h_errno = TRY_AGAIN;
  返回 NULL;
}

/* gethostbyname2: GNU extension */
外部 "C" 结构体 hostent *
gethostbyname2 (常量 字符 *name, 整数 af)
{
  hostent *res = NULL;

  __try
    {
      如果 (!(_res.options & RES_INIT))
	res_init();

      布尔类型 v4to6 = _res.options & RES_USE_INET6;
      整数 type, addrsize_in, addrsize_out;

      开关 (af)
	{
	情况 AF_INET:
	  addrsize_in = NS_INADDRSZ;
	  addrsize_out = (v4to6) ? NS_IN6ADDRSZ : NS_INADDRSZ;
	  type = ns_t_a;
	  中断;
	情况 AF_INET6:
	  addrsize_in = addrsize_out = NS_IN6ADDRSZ;
	  type = ns_t_aaaa;
	  中断;
	默认:
	  set_errno (EAFNOSUPPORT);
	  h_errno = NETDB_INTERNAL;
	  __leave;
	}

      h_errno = NETDB_SUCCESS;
      res = gethostby_specials (name, af, addrsize_in, addrsize_out);
      如果 ((res == NULL) && (h_errno == NETDB_SUCCESS))
	  res = gethostby_helper (name, af, type, addrsize_in, addrsize_out);
    }
  __except (EFAULT) {}
  __endtry
  返回 res;
}

/* exported as accept: POSIX.1-2001,  POSIX.1-2008,  SVr4,  4.4BSD */
外部 "C" 整数
cygwin_accept (整数 fd, 结构体 sockaddr *peer, socklen_t *len)
{
  整数 res = -1;

  pthread_testcancel ();

  __try
    {
      fhandler_socket *fh = get (fd);
      如果 (fh)
	res = fh->accept4 (peer, len,
			   fh->is_nonblocking () ? SOCK_NONBLOCK : 0);
    }
  __except (EFAULT) {}
  __endtry
  syscall_printf ("%R = accept(%d, %p, %p)", res, fd, peer, len);
  返回 res;
}

/* accept4: GNU extension */
外部 "C" 整数
accept4 (整数 fd, 结构体 sockaddr *peer, socklen_t *len, 整数 flags)
{
  整数 res = -1;

  pthread_testcancel ();

  __try
    {
      fhandler_socket *fh = get (fd);
      如果 (!fh)
	__leave;
      如果 ((flags & ~(SOCK_NONBLOCK | SOCK_CLOEXEC)) != 0)
	  set_errno (EINVAL);
      否则
	res = fh->accept4 (peer, len, flags);
    }
  __except (EFAULT) {}
  __endtry
  syscall_printf ("%R = accept4(%d, %p, %p, %y)", res, fd, peer, len, flags);
  返回 res;
}

/* exported as bind: POSIX.1-2001, POSIX.1-2008, SVr4,  4.4BSD */
外部 "C" 整数
cygwin_bind (整数 fd, 常量 结构体 sockaddr *my_addr, socklen_t addrlen)
{
  整数 res = -1;

  __try
    {
      fhandler_socket *fh = get (fd);
      如果 (fh)
	res = fh->bind (my_addr, addrlen);
    }
  __except (EFAULT) {}
  __endtry
  syscall_printf ("%R = bind(%d, %p, %d)", res, fd, my_addr, addrlen);
  返回 res;
}

/* exported as getsockname: POSIX.1-2001, POSIX.1-2008, SVr4,  4.4BSD */
外部 "C" 整数
cygwin_getsockname (整数 fd, 结构体 sockaddr *addr, socklen_t *namelen)
{
  整数 res = -1;

  __try
    {
      fhandler_socket *fh = get (fd);
      如果 (fh)
	res = fh->getsockname (addr, namelen);
    }
  __except (EFAULT) {}
  __endtry
  syscall_printf ("%R =getsockname (%d, %p, %p)", res, fd, addr, namelen);
  返回 res;
}

/* exported as listen: POSIX.1-2001, POSIX.1-2008, SVr4,  4.4BSD */
外部 "C" 整数
cygwin_listen (整数 fd, 整数 backlog)
{
  整数 res = -1;

  __try
    {
      fhandler_socket *fh = get (fd);
      如果 (fh)
	res = fh->listen (backlog);
    }
  __except (EFAULT) {}
  __endtry
  syscall_printf ("%R = listen(%d, %d)", res, fd, backlog);
  返回 res;
}

/* exported as shutdown: POSIX.1-2001, POSIX.1-2008, SVr4,  4.4BSD */
外部 "C" 整数
cygwin_shutdown (整数 fd, 整数 how)
{
  整数 res = -1;

  fhandler_socket *fh = get (fd);
  如果 (fh)
    res = fh->shutdown (how);
  syscall_printf ("%R = shutdown(%d, %d)", res, fd, how);
  返回 res;
}

/* exported as hstrerror: BSD 4.3  */
外部 "C" 常量 字符 *
cygwin_hstrerror (整数 err)
{
  整数 i;

  循环 (i = 0; host_errmap[i].e != 0; ++i)
    如果 (err == host_errmap[i].e)
      中断;

  返回 host_errmap[i].s;
}

/* exported as herror: BSD 4.3  */
外部 "C" 空
cygwin_herror (常量 字符 *s)
{
  __try
    {
      如果 (cygheap->fdtab.not_open (2))
	返回;

      如果 (s)
	{
	  write (2, s, strlen (s));
	  write (2, ": ", 2);
	}

      常量 字符 *h_errstr = cygwin_hstrerror (h_errno);

      如果 (!h_errstr)
	开关 (h_errno)
	  {
	    情况 NETDB_INTERNAL:
	      h_errstr = "Resolver internal error";
	      中断;
	    情况 NETDB_SUCCESS:
	      h_errstr = "Resolver error 0 (no error)";
	      中断;
	    默认:
	      h_errstr = "Unknown resolver error";
	      中断;
	  }
      write (2, h_errstr, strlen (h_errstr));
      write (2, "\n", 1);
    }
  __except (NO_ERROR) {}
  __endtry
}

/* exported as getpeername: POSIX.1-2001, POSIX.1-2008, SVr4,  4.4BSD */
外部 "C" 整数
cygwin_getpeername (整数 fd, 结构体 sockaddr *name, socklen_t *len)
{
  整数 res = -1;
  fhandler_socket *fh = NULL;

  __try
    {
      fh = get (fd);
      如果 (fh)
	res = fh->getpeername (name, len);
    }
  __except (EFAULT) {}
  __endtry
  syscall_printf ("%R = getpeername(%d)", res, fd);
  返回 res;
}

/* exported as recv: POSIX.1-2001, POSIX.1-2008, SVr4,  4.4BSD */
外部 "C" ssize_t
cygwin_recv (整数 fd, 空 *buf, size_t len, 整数 flags)
{
  ssize_t res = -1;

  pthread_testcancel ();

  __try
    {
      fhandler_socket *fh = get (fd);
      如果 (fh)
	/* Originally we shortcircuited here if res == 0.
	   Allow 0 bytes buffer.  This is valid in POSIX and handled in
	   fhandler_socket::recv_internal.  If we shortcircuit, we fail
	   to deliver valid error conditions. */
	res = fh->recvfrom (buf, len, flags, NULL, NULL);
    }
  __except (EFAULT) {}
  __endtry
  syscall_printf ("%lR = recv(%d, %p, %ld, %y)", res, fd, buf, len, flags);
  返回 res;
}

/* exported as send: POSIX.1-2001, POSIX.1-2008, SVr4,  4.4BSD */
外部 "C" ssize_t
cygwin_send (整数 fd, 常量 空 *buf, size_t len, 整数 flags)
{
  ssize_t res = -1;

  pthread_testcancel ();

  __try
    {
      fhandler_socket *fh = get (fd);
      如果 (fh)
	res = fh->sendto (buf, len, flags, NULL, 0);
    }
  __except (EFAULT)
  __endtry
  syscall_printf ("%lR = send(%d, %p, %ld, %y)", res, fd, buf, len, flags);
  返回 res;
}

/* Fill out an ifconf struct. */

布尔类型
get_adapters_addresses (PIP_ADAPTER_ADDRESSES *pa_ret, ULONG family)
{
  DWORD ret, size = 0;
  PIP_ADAPTER_ADDRESSES pa0 = NULL;

  如果 (!pa_ret)
    返回 GetAdaptersAddresses (family, GAA_FLAG_INCLUDE_PREFIX
					 | GAA_FLAG_INCLUDE_ALL_INTERFACES,
				 NULL, NULL, &size);
  做
    {
      ret = GetAdaptersAddresses (family, GAA_FLAG_INCLUDE_PREFIX
					  | GAA_FLAG_INCLUDE_ALL_INTERFACES,
				  NULL, pa0, &size);
      如果 (ret == ERROR_BUFFER_OVERFLOW
	  && !(pa0 = (PIP_ADAPTER_ADDRESSES) realloc (pa0, size)))
	中断;
    }
  当 (ret == ERROR_BUFFER_OVERFLOW);
  如果 (pa0)
    {
      如果 (ret != ERROR_SUCCESS)
	{
	  free (pa0);
	  *pa_ret = NULL;
	}
      否则
	*pa_ret = pa0;
    }
  返回 ret == ERROR_SUCCESS || (!pa_ret && ret == ERROR_BUFFER_OVERFLOW);
}

静态 in_addr_t
get_routedst (DWORD if_index)
{
  PMIB_IPFORWARDTABLE pift;
  ULONG size = 0;
  如果 (GetIpForwardTable (NULL, &size, FALSE) == ERROR_INSUFFICIENT_BUFFER
      && (pift = (PMIB_IPFORWARDTABLE) alloca (size))
      && GetIpForwardTable (pift, &size, FALSE) == NO_ERROR)
    循环 (DWORD i = 0; i < pift->dwNumEntries; ++i)
      {
	如果 (pift->table[i].dwForwardIfIndex == if_index
	    && pift->table[i].dwForwardMask == INADDR_BROADCAST)
	  返回 pift->table[i].dwForwardDest;
      }
  返回 INADDR_ANY;
}

结构体 ifall {
  结构体 ifaddrs          ifa_ifa;
  字符                    ifa_name[IFNAMSIZ];
  结构体 sockaddr_storage ifa_addr;
  结构体 sockaddr_storage ifa_brddstaddr;
  结构体 sockaddr_storage ifa_netmask;
  结构体 ifaddrs_hwdata   ifa_hwdata;
};

静态 无符号 整数
get_flags (PIP_ADAPTER_ADDRESSES pap)
{
  无符号 整数 flags = IFF_UP;
  如果 (pap->IfType == IF_TYPE_SOFTWARE_LOOPBACK)
    flags |= IFF_LOOPBACK;
  否则 如果 (pap->IfType == IF_TYPE_PPP
	   || pap->IfType == IF_TYPE_SLIP)
    flags |= IFF_POINTOPOINT | IFF_NOARP;
  如果 (!(pap->Flags & IP_ADAPTER_NO_MULTICAST))
    flags |= IFF_MULTICAST;
  如果 (pap->OperStatus == IfOperStatusUp
      || pap->OperStatus == IfOperStatusUnknown)
    flags |= IFF_RUNNING;
  如果 (pap->OperStatus != IfOperStatusLowerLayerDown)
    flags |= IFF_LOWER_UP;
  如果 (pap->OperStatus == IfOperStatusDormant)
    flags |= IFF_DORMANT;
  返回 flags;
}

静态 ULONG
get_ipv4fromreg_ipcnt (常量 字符 *name)
{
  WCHAR regkey[256], *c;

  c = wcpcpy (regkey, L"Tcpip\\Parameters\\Interfaces\\");
  sys_mbstowcs (c, 220, name);
  如果 (!NT_SUCCESS (RtlCheckRegistryKey (RTL_REGISTRY_SERVICES, regkey)))
    返回 0;

  ULONG ifs = 1;
  DWORD dhcp = 0;
  UNICODE_STRING uipa = { 0, 0, NULL };
  RTL_QUERY_REGISTRY_TABLE tab[3] = {
    { NULL, RTL_QUERY_REGISTRY_DIRECT | RTL_QUERY_REGISTRY_NOSTRING,
      L"EnableDHCP", &dhcp, REG_NONE, NULL, 0 },
    { NULL, RTL_QUERY_REGISTRY_DIRECT | RTL_QUERY_REGISTRY_NOEXPAND,
      L"IPAddress", &uipa, REG_NONE, NULL, 0 },
    { NULL, 0, NULL, NULL, 0, NULL, 0 }
  };

  /* If DHCP is used, we have only one address. */
  如果 (NT_SUCCESS (RtlQueryRegistryValues (RTL_REGISTRY_SERVICES, regkey, tab,
					  NULL, NULL))
      && uipa.Buffer)
    {
      如果 (dhcp == 0)
      循环 (ifs = 0, c = uipa.Buffer; *c; c += wcslen (c) + 1)
	ifs++;
      RtlFreeUnicodeString (&uipa);
    }
  返回 ifs;
}

静态 空
get_ipv4fromreg (结构体 ifall *ifp, 常量 字符 *name, DWORD idx)
{
  WCHAR regkey[256], *c;
  布尔类型 got_addr = 假, got_mask = 假;

  c = wcpcpy (regkey, L"Tcpip\\Parameters\\Interfaces\\");
  sys_mbstowcs (c, 220, name);
  如果 (!NT_SUCCESS (RtlCheckRegistryKey (RTL_REGISTRY_SERVICES, regkey)))
    返回;

  ULONG ifs;
  DWORD dhcp = 0;
  UNICODE_STRING udipa = { 0, 0, NULL };
  UNICODE_STRING udsub = { 0, 0, NULL };
  UNICODE_STRING uipa = { 0, 0, NULL };
  UNICODE_STRING usub = { 0, 0, NULL };
  RTL_QUERY_REGISTRY_TABLE tab[6] = {
    { NULL, RTL_QUERY_REGISTRY_DIRECT | RTL_QUERY_REGISTRY_NOSTRING,
      L"EnableDHCP", &dhcp, REG_NONE, NULL, 0 },
    { NULL, RTL_QUERY_REGISTRY_DIRECT | RTL_QUERY_REGISTRY_NOEXPAND,
      L"DhcpIPAddress", &udipa, REG_NONE, NULL, 0 },
    { NULL, RTL_QUERY_REGISTRY_DIRECT | RTL_QUERY_REGISTRY_NOEXPAND,
      L"DhcpSubnetMask", &udsub, REG_NONE, NULL, 0 },
    { NULL, RTL_QUERY_REGISTRY_DIRECT | RTL_QUERY_REGISTRY_NOEXPAND,
      L"IPAddress", &uipa, REG_NONE, NULL, 0 },
    { NULL, RTL_QUERY_REGISTRY_DIRECT | RTL_QUERY_REGISTRY_NOEXPAND,
      L"SubnetMask", &usub, REG_NONE, NULL, 0 },
    { NULL, 0, NULL, NULL, 0, NULL, 0 }
  };

  如果 (NT_SUCCESS (RtlQueryRegistryValues (RTL_REGISTRY_SERVICES, regkey, tab,
					  NULL, NULL)))
    {
#     define addr ((struct sockaddr_in *) &ifp->ifa_addr)
#     define mask ((struct sockaddr_in *) &ifp->ifa_netmask)
#     define brdc ((struct sockaddr_in *) &ifp->ifa_brddstaddr)
#     define inet_uton(u, a) \
	{ \
	  char t[64]; \
	  sys_wcstombs (t, 64, (u)); \
	  cygwin_inet_pton (AF_INET, t, (a)); \
	}
      /* If DHCP is used, we have only one address. */
      如果 (dhcp)
	{
	  如果 (udipa.Buffer)
	    {
	      inet_uton (udipa.Buffer, &addr->sin_addr);
	      got_addr = 真;
	    }
	  如果 (udsub.Buffer)
	    {
	      inet_uton (udsub.Buffer, &mask->sin_addr);
	      got_mask = 真;
	    }
	}
      否则
	{
	  如果 (uipa.Buffer)
	    {
	      循环 (ifs = 0, c = uipa.Buffer; *c && ifs < idx;
		   c += wcslen (c) + 1)
		ifs++;
	      如果 (*c)
		{
		  inet_uton (c, &addr->sin_addr);
		  got_addr = 真;
		}
	    }
	  如果 (usub.Buffer)
	    {
	      循环 (ifs = 0, c = usub.Buffer; *c && ifs < idx;
		   c += wcslen (c) + 1)
		ifs++;
	      如果 (*c)
		{
		  inet_uton (c, &mask->sin_addr);
		  got_mask = 真;
		}
	    }
	}
      如果 (got_addr)
	ifp->ifa_ifa.ifa_addr = (结构体 sockaddr *) addr;
      如果 (got_mask)
	ifp->ifa_ifa.ifa_netmask = (结构体 sockaddr *) mask;
      如果 (ifp->ifa_ifa.ifa_flags & IFF_BROADCAST)
	brdc->sin_addr.s_addr = (addr->sin_addr.s_addr
				 & mask->sin_addr.s_addr)
				| ~mask->sin_addr.s_addr;
#undef addr
#undef mask
#undef brdc
#undef inet_uton
      如果 (udipa.Buffer)
	RtlFreeUnicodeString (&udipa);
      如果 (udsub.Buffer)
	RtlFreeUnicodeString (&udsub);
      如果 (uipa.Buffer)
	RtlFreeUnicodeString (&uipa);
      如果 (usub.Buffer)
	RtlFreeUnicodeString (&usub);
    }
}

静态 空
get_friendlyname (结构体 ifall *ifp, PIP_ADAPTER_ADDRESSES pap)
{
  结构体 ifreq_frndlyname *iff = (结构体 ifreq_frndlyname *)
				 &ifp->ifa_hwdata.ifa_frndlyname;
  iff->ifrf_len = sys_wcstombs (iff->ifrf_friendlyname,
				IFRF_FRIENDLYNAMESIZ,
				pap->FriendlyName) + 1;
}

静态 空
get_hwaddr (结构体 ifall *ifp, PIP_ADAPTER_ADDRESSES pap)
{
  循环 (UINT i = 0; i < IFHWADDRLEN; ++i)
    如果 (i >= pap->PhysicalAddressLength)
      ifp->ifa_hwdata.ifa_hwaddr.sa_data[i] = '\0';
    否则
      ifp->ifa_hwdata.ifa_hwaddr.sa_data[i] = pap->PhysicalAddress[i];
}

/*
 * Get network interfaces.  Use IP Helper function GetAdaptersAddresses.
 */
静态 结构体 ifall *
get_ifs (ULONG family)
{
  PIP_ADAPTER_ADDRESSES pa0 = NULL, pap;
  PIP_ADAPTER_UNICAST_ADDRESS pua;
  整数 cnt = 0;
  结构体 ifall *ifret = NULL, *ifp;
  结构体 sockaddr_in *if_sin;
  结构体 sockaddr_in6 *if_sin6;

  如果 (!get_adapters_addresses (&pa0, family))
    跳转 done;

  循环 (pap = pa0; pap; pap = pap->Next)
    如果 (!pap->FirstUnicastAddress)
      {
	/* FirstUnicastAddress is NULL for interfaces which are disconnected.
	   Fetch number of configured IPv4 addresses from registry and
	   store in an unused member of the adapter addresses structure. */
	pap->Ipv6IfIndex = get_ipv4fromreg_ipcnt (pap->AdapterName);
	cnt += pap->Ipv6IfIndex;
      }
    否则 循环 (pua = pap->FirstUnicastAddress; pua; pua = pua->Next)
      ++cnt;

  如果 (!(ifret = (结构体 ifall *) calloc (cnt, 大小 (结构体 ifall))))
    跳转 done;
  ifp = ifret;

  循环 (pap = pa0; pap; pap = pap->Next)
    {
      DWORD idx = 0;
      如果 (!pap->FirstUnicastAddress)
	循环 (idx = 0; idx < pap->Ipv6IfIndex; ++idx)
	  {
	    /* Next in chain */
	    ifp->ifa_ifa.ifa_next = (结构体 ifaddrs *) &ifp[1].ifa_ifa;
	    /* Interface name */

	    如果 (idx)
	      __small_sprintf (ifp->ifa_name, "%s:%u", pap->AdapterName, idx);
	    否则
	      strcpy (ifp->ifa_name, pap->AdapterName);
	    ifp->ifa_ifa.ifa_name = ifp->ifa_name;
	    /* Flags */
	    ifp->ifa_ifa.ifa_flags = get_flags (pap);
	    如果 (pap->IfType != IF_TYPE_PPP
		&& pap->IfType != IF_TYPE_SOFTWARE_LOOPBACK)
	      ifp->ifa_ifa.ifa_flags |= IFF_BROADCAST;
	    /* Address */
	    ifp->ifa_addr.ss_family = AF_INET;
	    ifp->ifa_ifa.ifa_addr = NULL;
	    /* Broadcast/Destination address */
	    ifp->ifa_brddstaddr.ss_family = AF_INET;
	    ifp->ifa_ifa.ifa_dstaddr = NULL;
	    /* Netmask */
	    ifp->ifa_netmask.ss_family = AF_INET;
	    ifp->ifa_ifa.ifa_netmask = NULL;
	    /* Try to fetch real IPv4 address information from registry. */
	    get_ipv4fromreg (ifp, pap->AdapterName, idx);
	    /* Hardware address */
	    get_hwaddr (ifp, pap);
	    /* Metric */
	    ifp->ifa_hwdata.ifa_metric = 1;
	    /* MTU */
	    ifp->ifa_hwdata.ifa_mtu = pap->Mtu;
	    /* Interface index */
	    ifp->ifa_hwdata.ifa_ifindex = pap->IfIndex;
	    /* Friendly name */
	    get_friendlyname (ifp, pap);
	    /* Let ifa_data member point to "ifaddrs_hwdata" data. */
	    ifp->ifa_ifa.ifa_data = &ifp->ifa_hwdata;
	    ++ifp;
	  }
      否则
	循环 (idx = 0, pua = pap->FirstUnicastAddress; pua; pua = pua->Next)
	  {
	    结构体 sockaddr *sa = (结构体 sockaddr *) pua->Address.lpSockaddr;
#         define sin	((struct sockaddr_in *) sa)
#         define sin6	((struct sockaddr_in6 *) sa)
	    size_t sa_size = (sa->sa_family == AF_INET6
			      ? 大小 *sin6 : 大小 *sin);
	    /* Next in chain */
	    ifp->ifa_ifa.ifa_next = (结构体 ifaddrs *) &ifp[1].ifa_ifa;
	    /* Interface name */
	    如果 (sa->sa_family == AF_INET && idx)
	      __small_sprintf (ifp->ifa_name, "%s:%u", pap->AdapterName, idx);
	    否则
	      strcpy (ifp->ifa_name, pap->AdapterName);
	    如果 (sa->sa_family == AF_INET)
	      ++idx;
	    ifp->ifa_ifa.ifa_name = ifp->ifa_name;
	    /* Flags */
	    ifp->ifa_ifa.ifa_flags = get_flags (pap);
	    如果 (sa->sa_family == AF_INET
		&& pap->IfType != IF_TYPE_SOFTWARE_LOOPBACK
		&& pap->IfType != IF_TYPE_PPP)
	      ifp->ifa_ifa.ifa_flags |= IFF_BROADCAST;
	    /* Address */
	    memcpy (&ifp->ifa_addr, sa, sa_size);
	    ifp->ifa_ifa.ifa_addr = (结构体 sockaddr *) &ifp->ifa_addr;
	    /* Netmask */
	    整数 prefix = pua->OnLinkPrefixLength;
	    开关 (sa->sa_family)
	      {
	      情况 AF_INET:
		if_sin = (结构体 sockaddr_in *) &ifp->ifa_netmask;
		if_sin->sin_addr.s_addr = htonl (UINT32_MAX << (32 - prefix));
		if_sin->sin_family = AF_INET;
		中断;
	      情况 AF_INET6:
		if_sin6 = (结构体 sockaddr_in6 *) &ifp->ifa_netmask;
		循环 (cnt = 0; cnt < 4 && prefix > 0; ++cnt, prefix -= 32)
		  {
		    if_sin6->sin6_addr.s6_addr32[cnt] = UINT32_MAX;
		    如果 (prefix < 32)
		      if_sin6->sin6_addr.s6_addr32[cnt] <<= 32 - prefix;
		  }
		if_sin6->sin6_family = AF_INET6;
		中断;
	      }
	    ifp->ifa_ifa.ifa_netmask = (结构体 sockaddr *) &ifp->ifa_netmask;
	    如果 (pap->IfType == IF_TYPE_PPP)
	      {
		/* Destination address */
		如果 (sa->sa_family == AF_INET)
		  {
		    if_sin = (结构体 sockaddr_in *) &ifp->ifa_brddstaddr;
		    if_sin->sin_addr.s_addr = get_routedst (pap->IfIndex);
		    if_sin->sin_family = AF_INET;
		  }
		否则
		  /* FIXME: No official way to get the dstaddr for ipv6? */
		  memcpy (&ifp->ifa_addr, sa, sa_size);
		ifp->ifa_ifa.ifa_dstaddr = (结构体 sockaddr *)
					   &ifp->ifa_brddstaddr;
	      }
	    否则
	      {
		/* Broadcast address  */
		如果 (sa->sa_family == AF_INET)
		  {
		    if_sin = (结构体 sockaddr_in *) &ifp->ifa_brddstaddr;
		    uint32_t mask =
		    ((结构体 sockaddr_in *) &ifp->ifa_netmask)->sin_addr.s_addr;
		    if_sin->sin_addr.s_addr = (sin->sin_addr.s_addr & mask)
					      | ~mask;
		    if_sin->sin_family = AF_INET;
		    ifp->ifa_ifa.ifa_broadaddr = (结构体 sockaddr *)
						 &ifp->ifa_brddstaddr;
		  }
		否则 /* No IPv6 broadcast */
		  ifp->ifa_ifa.ifa_broadaddr = NULL;
	      }
	    /* Hardware address */
	    get_hwaddr (ifp, pap);
	    /* Metric */
	    ifp->ifa_hwdata.ifa_metric = (sa->sa_family == AF_INET
					 ? pap->Ipv4Metric : pap->Ipv6Metric);
	    /* MTU */
	    ifp->ifa_hwdata.ifa_mtu = pap->Mtu;
	    /* Interface index */
	    ifp->ifa_hwdata.ifa_ifindex = pap->IfIndex;
	    /* Friendly name */
	    get_friendlyname (ifp, pap);
	    /* Let ifa_data member point to "ifaddrs_hwdata" data. */
	    ifp->ifa_ifa.ifa_data = &ifp->ifa_hwdata;
	    ++ifp;
#         undef sin
#         undef sin6
	  }
    }
  /* Since every entry is set to the next entry, the last entry points to an
     invalid next entry now.  Fix it retroactively. */
  如果 (ifp > ifret)
    ifp[-1].ifa_ifa.ifa_next = NULL;

done:
  如果 (pa0)
    free (pa0);
  返回 ifret;
}

外部 "C" 整数
getifaddrs (结构体 ifaddrs **ifap)
{
  如果 (!ifap)
    {
      set_errno (EINVAL);
      返回 -1;
    }
  结构体 ifall *ifp;
  ifp = get_ifs (AF_UNSPEC);
  *ifap = &ifp->ifa_ifa;
  返回 ifp ? 0 : -1;
}

外部 "C" 空
freeifaddrs (结构体 ifaddrs *ifp)
{
  如果 (ifp)
    free (ifp);
}

整数
get_ifconf (结构体 ifconf *ifc, 无符号 整数 what)
{
  __try
    {
      /* Ensure we have space for at least one struct ifreqs, fail if not. */
      如果 (ifc->ifc_len < (整数) 大小 (结构体 ifreq))
	{
	  set_errno (EINVAL);
	  __leave;
	}

      结构体 ifall *ifret, *ifp;
      ifret = get_ifs (AF_INET);
      如果 (!ifret)
	__leave;

      结构体 sockaddr_in *sin;
      结构体 ifreq *ifr = ifc->ifc_req;
      整数 cnt = 0;
      循环 (ifp = ifret; ifp; ifp = (结构体 ifall *) ifp->ifa_ifa.ifa_next)
	{
	  ++cnt;
	  strcpy (ifr->ifr_name, ifp->ifa_name);
	  开关 (what)
	    {
	    情况 SIOCGIFFLAGS:
	      ifr->ifr_flags = ifp->ifa_ifa.ifa_flags;
	      中断;
	    情况 SIOCGIFCONF:
	    情况 SIOCGIFADDR:
	      sin = (结构体 sockaddr_in *) &ifr->ifr_addr;
	      memcpy (sin, &ifp->ifa_addr, 大小 *sin);
	      中断;
	    情况 SIOCGIFNETMASK:
	      sin = (结构体 sockaddr_in *) &ifr->ifr_netmask;
	      memcpy (sin, &ifp->ifa_netmask, 大小 *sin);
	      中断;
	    情况 SIOCGIFDSTADDR:
	      sin = (结构体 sockaddr_in *) &ifr->ifr_dstaddr;
	      如果 (ifp->ifa_ifa.ifa_flags & IFF_POINTOPOINT)
		memcpy (sin, &ifp->ifa_brddstaddr, 大小 *sin);
	      否则 /* Return addr as on Linux. */
		memcpy (sin, &ifp->ifa_addr, 大小 *sin);
	      中断;
	    情况 SIOCGIFBRDADDR:
	      sin = (结构体 sockaddr_in *) &ifr->ifr_broadaddr;
	      如果 (!(ifp->ifa_ifa.ifa_flags & IFF_POINTOPOINT))
		memcpy (sin, &ifp->ifa_brddstaddr, 大小 *sin);
	      否则
		{
		  sin->sin_addr.s_addr = INADDR_ANY;
		  sin->sin_family = AF_INET;
		  sin->sin_port = 0;
		}
	      中断;
	    情况 SIOCGIFHWADDR:
	      memcpy (&ifr->ifr_hwaddr, &ifp->ifa_hwdata.ifa_hwaddr,
		      大小 ifr->ifr_hwaddr);
	      中断;
	    情况 SIOCGIFMETRIC:
	      ifr->ifr_metric = ifp->ifa_hwdata.ifa_metric;
	      中断;
	    情况 SIOCGIFMTU:
	      ifr->ifr_mtu = ifp->ifa_hwdata.ifa_mtu;
	      中断;
	    情况 SIOCGIFINDEX:
	      ifr->ifr_ifindex = ifp->ifa_hwdata.ifa_ifindex;
	      中断;
	    情况 SIOCGIFFRNDLYNAM:
	      memcpy (ifr->ifr_frndlyname, &ifp->ifa_hwdata.ifa_frndlyname,
		      大小 (结构体 ifreq_frndlyname));
	    }
	  如果 ((caddr_t) ++ifr >
	      ifc->ifc_buf + ifc->ifc_len - 大小 (结构体 ifreq))
	    中断;
	}
      /* Set the correct length */
      ifc->ifc_len = cnt * 大小 (结构体 ifreq);
      free (ifret);
      返回 0;
    }
  __except (EFAULT) {}
  __endtry
  返回 -1;
}

外部 "C" 无符号
cygwin_if_nametoindex (常量 字符 *name)
{
  PIP_ADAPTER_ADDRESSES pa0 = NULL, pap;
  如果 (get_adapters_addresses (&pa0, AF_UNSPEC))
    循环 (pap = pa0; pap; pap = pap->Next)
      如果 (strcmp (name, pap->AdapterName) == 0)
	{
	  无符号 idx = pap->IfIndex;
	  free (pa0);
	  返回 idx;
	}
  如果 (pa0)
    free (pa0);
  返回 0;
}

外部 "C" 字符 *
cygwin_if_indextoname (无符号 ifindex, 字符 *ifname)
{
  如果 (ifindex == 0 || ifname == NULL)
    {
      set_errno (ENXIO);
      返回 NULL;
    }
  PIP_ADAPTER_ADDRESSES pa0 = NULL, pap;
  如果 (get_adapters_addresses (&pa0, AF_UNSPEC))
    循环 (pap = pa0; pap; pap = pap->Next)
      如果 (ifindex == pap->IfIndex)
	{
	  strcpy (ifname, pap->AdapterName);
	  free (pa0);
	  返回 ifname;
	}
  如果 (pa0)
    free (pa0);
  set_errno (ENXIO);
  返回 NULL;
}

外部 "C" 结构体 if_nameindex *
if_nameindex (空)
{
  PIP_ADAPTER_ADDRESSES pa0 = NULL, pap;
  结构体 if_nameindex *iflist = NULL;
  字符 (*ifnamelist)[IF_NAMESIZE];

  __try
    {
      如果 (get_adapters_addresses (&pa0, AF_UNSPEC))
	{
	  整数 cnt = 0;
	  循环 (pap = pa0; pap; pap = pap->Next)
	    ++cnt;
	  iflist = (结构体 if_nameindex *)
		   malloc ((cnt + 1) * 大小 (结构体 if_nameindex)
			   + cnt * IF_NAMESIZE);
	  如果 (!iflist)
	    set_errno (ENOBUFS);
	  否则
	    {
	      ifnamelist = (字符 (*)[IF_NAMESIZE]) (iflist + cnt + 1);
	      循环 (pap = pa0, cnt = 0; pap; pap = pap->Next)
		{
		  循环 (整数 i = 0; i < cnt; ++i)
		    如果 (iflist[i].if_index
			== (pap->Ipv6IfIndex ?: pap->IfIndex))
		      跳转 outer_loop;
		  iflist[cnt].if_index = pap->Ipv6IfIndex ?: pap->IfIndex;
		  strcpy (iflist[cnt].if_name = ifnamelist[cnt],
			  pap->AdapterName);
		  /* See comment in if_indextoname. */
		  如果 (pap->IfIndex == 1 && pap->Ipv6IfIndex == 0)
		    循环 (PIP_ADAPTER_ADDRESSES pap2 = pa0;
			 pap2;
			 pap2 = pap2->Next)
		      如果 (pap2->Ipv6IfIndex == 1)
			{
			  strcpy (ifnamelist[cnt], pap2->AdapterName);
			  中断;
			}
		  ++cnt;
		outer_loop:
		  ;
		}
	      iflist[cnt].if_index = 0;
	      iflist[cnt].if_name = NULL;
	    }
	  free (pa0);
	}
      否则
	set_errno (ENXIO);
    }
  __except (EFAULT) {}
  __endtry
  返回 iflist;
}

外部 "C" 空
if_freenameindex (结构体 if_nameindex *ptr)
{
  free (ptr);
}

#define PORT_LOW	(IPPORT_EFSSERVER + 1)
#define PORT_HIGH	(IPPORT_RESERVED - 1)
#define NUM_PORTS	(PORT_HIGH - PORT_LOW + 1)

/* port is in host byte order */
静态 in_port_t
next_free_port (sa_family_t family, in_port_t in_port)
{
  DWORD ret;
  ULONG size = 0;
  字符 *tab = NULL;
  PMIB_TCPTABLE tab4 = NULL;
  PMIB_TCP6TABLE tab6 = NULL;

  /* Start testing with incoming port number. */
  in_port_t tst_port = in_port;
  in_port_t res_port = 0;
  in_port_t tab_port;

  做
    {
      如果 (family == AF_INET)
	ret = GetTcpTable ((PMIB_TCPTABLE) tab, &size, TRUE);
      否则
	ret = GetTcp6Table ((PMIB_TCP6TABLE) tab, &size, TRUE);

      如果 (ret == ERROR_INSUFFICIENT_BUFFER)
	tab = (字符 *) realloc (tab, size);
    }
  当 (ret == ERROR_INSUFFICIENT_BUFFER);

  tab4 = (PMIB_TCPTABLE) tab;
  tab6 = (PMIB_TCP6TABLE) tab;

  /* dwNumEntries has offset 0 in both structs. */
  循环 (整数 idx = tab4->dwNumEntries - 1; idx >= 0; --idx)
    {
      如果 (family == AF_INET)
	tab_port = ntohs (tab4->table[idx].dwLocalPort);
      否则
	tab_port = ntohs (tab6->table[idx].dwLocalPort);
      /* Skip table entries with too high port number. */
      如果 (tab_port > tst_port)
	继续;
      /* Is the current port number free? */
      如果 (tab_port < tst_port)
	{
	  res_port = tst_port;
	  中断;
	}
      /* Decrement port and handle underflow of the reserved area. */
      如果 (--tst_port < PORT_LOW)
	{
	  tst_port = PORT_HIGH;
	  idx = tab4->dwNumEntries;
	}
      /* Check if we're round to the incoming port. */
      如果 (tst_port == in_port)
	中断;
    }
  free (tab);
  返回 res_port;
}

外部 "C" 整数
cygwin_bindresvport_sa (整数 fd, 结构体 sockaddr *sa)
{
  结构体 sockaddr_storage sst;
  结构体 sockaddr_in *sin = NULL;
  结构体 sockaddr_in6 *sin6 = NULL;
  socklen_t salen;
  整数 ret = -1;
  LONG port, next_port;

  __try
    {
      fhandler_socket *fh = get (fd);
      如果 (!fh)
	__leave;

      如果 (!sa)
	{
	  sa = (结构体 sockaddr *) &sst;
	  memset (&sst, 0, 大小 sst);
	  sa->sa_family = fh->get_addr_family ();
	}
      否则 如果 (sa->sa_family != fh->get_addr_family ())
	{
	  set_errno (EPFNOSUPPORT);
	  __leave;
	}

      开关 (sa->sa_family)
	{
	情况 AF_INET:
	  salen = 大小 (结构体 sockaddr_in);
	  sin = (结构体 sockaddr_in *) sa;
	  中断;
	情况 AF_INET6:
	  salen = 大小 (结构体 sockaddr_in6);
	  sin6 = (结构体 sockaddr_in6 *) sa;
	  中断;
	默认:
	  set_errno (EPFNOSUPPORT);
	  __leave;
	}

      /* Originally we tried to use the incoming port number first here,
	 but that may lead to EADDRINUSE scenarios when calling bindresvport
	 on the client side.  So we ignore any port value that the caller
	 supplies, just like glibc. */

      /* Note that repeating this loop NUM_PORTS times is arbitrary.  The
         job is mainly done by next_free_port() but it doesn't cover bound
	 sockets.  And calling and checking GetTcpTable and subsequently
	 calling bind is inevitably racy.  We have to continue if bind fails
	 with EADDRINUSE. */
      循环 (整数 i = 0; i < NUM_PORTS; i++)
	{
	  当 ((port = InterlockedExchange (
			    &cygwin_shared->last_used_bindresvport, -1)) == -1)
	    yield ();
	  next_port = port;
	  如果 (next_port == 0 || --next_port < PORT_LOW)
	    next_port = PORT_HIGH;
	  /* Returns 0 if no reserved port is free. */
	  next_port = next_free_port (sa->sa_family, next_port);
	  如果 (next_port)
	    port = next_port;
	  InterlockedExchange (&cygwin_shared->last_used_bindresvport, port);
	  如果 (next_port == 0)
	    {
	      set_errno (EADDRINUSE);
	      中断;
	    }
	  如果 (sa->sa_family == AF_INET6)
	    sin6->sin6_port = htons (port);
	  否则
	    sin->sin_port = htons (port);
	  如果 (!(ret = fh->bind (sa, salen)))
	    中断;
	  如果 (get_errno () != EADDRINUSE && get_errno () != EINVAL)
	    中断;
	}

    }
  __except (EFAULT) {}
  __endtry
  返回 ret;
}

外部 "C" 整数
cygwin_bindresvport (整数 fd, 结构体 sockaddr_in *sin)
{
  如果 (sin && sin->sin_family != AF_INET)
    {
      set_errno (EAFNOSUPPORT);
      返回 -1;
    }
  返回 cygwin_bindresvport_sa (fd, (结构体 sockaddr *) sin);
}

/* socketpair: POSIX.1-2001, POSIX.1-2008, 4.4BSD. */
外部 "C" 整数
socketpair (整数 af, 整数 type, 整数 protocol, 整数 sv[2])
{
  整数 res = -1;
  常量 device *dev;
  fhandler_socket *fh_in, *fh_out;

  整数 flags = type & _SOCK_FLAG_MASK;
  type &= ~_SOCK_FLAG_MASK;

  debug_printf ("socket (%d, %d (flags %y), %d)", af, type, flags, protocol);

  开关 (af)
    {
    情况 AF_LOCAL:
#ifndef __WITH_AF_UNIX
      dev = af_local_dev;
#else
    情况 AF_UNIX:
      dev = (af == AF_LOCAL) ? af_local_dev : af_unix_dev;
#endif /* __WITH_AF_UNIX */
      中断;
    默认:
      set_errno (EAFNOSUPPORT);
      跳转 done;
    }

  如果 ((flags & ~(SOCK_NONBLOCK | SOCK_CLOEXEC)) != 0)
    {
      set_errno (EINVAL);
      跳转 done;
    }

    {
      cygheap_fdnew fd_in;
      如果 (fd_in < 0)
	跳转 done;

      cygheap_fdnew fd_out (fd_in, 假);
      如果 (fd_out < 0)
	跳转 done;

      fh_in = 重新解释转换<fhandler_socket *> (build_fh_dev (*dev));
      fh_out = 重新解释转换<fhandler_socket *> (build_fh_dev (*dev));
      如果 (fh_in && fh_out
	  && fh_in->socketpair (af, type, protocol, flags, fh_out) == 0)
	{
	  fd_in = fh_in;
	  fd_out = fh_out;
	  如果 (fd_in <= 2)
	    set_std_handle (fd_in);
	  如果 (fd_out <= 2)
	    set_std_handle (fd_out);
	  __try
	    {
	      sv[0] = fd_in;
	      sv[1] = fd_out;
	      res = 0;
	    }
	  __except (EFAULT) {}
	  __endtry
	}
      否则
	{
	  删除 fh_in;
	  删除 fh_out;
	}
    }

done:
  syscall_printf ("%R = socketpair(...)", res);
  返回 res;
}

/* sethostent: POSIX.1-2001 */
外部 "C" 空
sethostent (整数)
{
}

/* endhostent: POSIX.1-2001 */
外部 "C" 空
endhostent (空)
{
}

/* exported as recvmsg: POSIX.1-2001, POSIX.1-2008, 4.4BSD */
外部 "C" ssize_t
cygwin_recvmsg (整数 fd, 结构体 msghdr *msg, 整数 flags)
{
  ssize_t res = -1;

  pthread_testcancel ();

  __try
    {
      fhandler_socket *fh = get (fd);
      如果 (fh)
	{
	  res = check_iovec_for_read (msg->msg_iov, msg->msg_iovlen);
	  /* Originally we shortcircuited here if res == 0.
	     Allow 0 bytes buffer.  This is valid in POSIX and handled in
	     fhandler_socket::recv_internal.  If we shortcircuit, we fail
	     to deliver valid error conditions and peer address. */
	  如果 (res >= 0)
	    res = fh->recvmsg (msg, flags);
	}
    }
  __except (EFAULT)
    {
      res = -1;
    }
  __endtry
  syscall_printf ("%lR = recvmsg(%d, %p, %y)", res, fd, msg, flags);
  返回 res;
}

/* exported as sendmsg: POSIX.1-2001, POSIX.1-2008, 4.4BSD */
外部 "C" ssize_t
cygwin_sendmsg (整数 fd, 常量 结构体 msghdr *msg, 整数 flags)
{
  ssize_t res = -1;

  pthread_testcancel ();

  __try
    {
      fhandler_socket *fh = get (fd);
      如果 (fh)
	{
	  res = check_iovec_for_write (msg->msg_iov, msg->msg_iovlen);
	  如果 (res >= 0)
	    res = fh->sendmsg (msg, flags);
	}
    }
  __except (EFAULT)
    {
      res = -1;
    }
  __endtry
  syscall_printf ("%lR = sendmsg(%d, %p, %y)", res, fd, msg, flags);
  返回 res;
}

/* This is from the BIND 4.9.4 release, modified to compile by itself */

/* Copyright (c) 1996 by Internet Software Consortium.
 *
 * Permission to use, copy, modify, and distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND INTERNET SOFTWARE CONSORTIUM DISCLAIMS
 * ALL WARRANTIES WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES
 * OF MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL INTERNET SOFTWARE
 * CONSORTIUM BE LIABLE FOR ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL
 * DAMAGES OR ANY DAMAGES WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR
 * PROFITS, WHETHER IN AN ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS
 * ACTION, ARISING OUT OF OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS
 * SOFTWARE.
 */

/* int
 * inet_pton4(src, dst)
 *	like inet_aton() but without all the hexadecimal and shorthand.
 * return:
 *	1 if `src' is a valid dotted quad, else 0.
 * notice:
 *	does not touch `dst' unless it's returning 1.
 * author:
 *	Paul Vixie, 1996.
 */
静态 整数
inet_pton4 (常量 字符 *src, u_int8_t *dst)
{
  静态 常量 字符 digits[] = "0123456789";
  整数 saw_digit, octets, ch;
  u_int8_t tmp[INADDRSZ], *tp;

  saw_digit = 0;
  octets = 0;
  *(tp = tmp) = 0;
  当 ((ch = *src++) != '\0')
    {
      常量 字符 *pch;

      如果 ((pch = strchr(digits, ch)) != NULL)
	{
	  u_int32_t ret = *tp * 10 + (pch - digits);

	  如果 (ret > 255)
	    返回 (0);
	  *tp = ret;
	  如果 (! saw_digit)
	    {
	      如果 (++octets > 4)
		返回 (0);
	      saw_digit = 1;
	    }
	}
      否则 如果 (ch == '.' && saw_digit)
	{
	  如果 (octets == 4)
	    返回 (0);
	  *++tp = 0;
	  saw_digit = 0;
	}
      否则
	返回 (0);
    }
  如果 (octets < 4)
    返回 (0);

  memcpy(dst, tmp, INADDRSZ);
  返回 (1);
}

/* int
 * inet_pton6(src, dst)
 *	convert presentation level address to network order binary form.
 * return:
 *	1 if `src' is a valid [RFC1884 2.2] address, else 0.
 * notice:
 *	(1) does not touch `dst' unless it's returning 1.
 *	(2) :: in a full address is silently ignored.
 * credit:
 *	inspired by Mark Andrews.
 * author:
 *	Paul Vixie, 1996.
 */
静态 整数
inet_pton6 (常量 字符 *src, u_int8_t *dst)
{
  静态 常量 字符 xdigits_l[] = "0123456789abcdef",
		    xdigits_u[] = "0123456789ABCDEF";
  u_int8_t tmp[IN6ADDRSZ], *tp, *endp, *colonp;
  常量 字符 *xdigits, *curtok;
  整数 ch, saw_xdigit;
  u_int32_t val;

  memset((tp = tmp), 0, IN6ADDRSZ);
  endp = tp + IN6ADDRSZ;
  colonp = NULL;
  /* Leading :: requires some special handling. */
  如果 (*src == ':')
    如果 (*++src != ':')
      返回 (0);
  curtok = src;
  saw_xdigit = 0;
  val = 0;
  当 ((ch = *src++) != '\0')
    {
      常量 字符 *pch;

      如果 ((pch = strchr((xdigits = xdigits_l), ch)) == NULL)
	pch = strchr((xdigits = xdigits_u), ch);
      如果 (pch != NULL)
	{
	  val <<= 4;
	  val |= (pch - xdigits);
	  如果 (val > 0xffff)
	    返回 (0);
	  saw_xdigit = 1;
	  继续;
	}
      如果 (ch == ':')
	{
	  curtok = src;
	  如果 (!saw_xdigit)
	    {
	      如果 (colonp)
		返回 (0);
	      colonp = tp;
	      继续;
	    }
	  如果 (tp + INT16SZ > endp)
	    返回 (0);
	  *tp++ = (u_int8_t) (val >> 8) & 0xff;
	  *tp++ = (u_int8_t) val & 0xff;
	  saw_xdigit = 0;
	  val = 0;
	  继续;
	}
      如果 (ch == '.' && ((tp + INADDRSZ) <= endp) && inet_pton4(curtok, tp) > 0)
	{
	  tp += INADDRSZ;
	  saw_xdigit = 0;
	  中断;	/* '\0' was seen by inet_pton4(). */
	}
      返回 (0);
    }
  如果 (saw_xdigit)
    {
      如果 (tp + INT16SZ > endp)
	返回 (0);
      *tp++ = (u_int8_t) (val >> 8) & 0xff;
      *tp++ = (u_int8_t) val & 0xff;
    }
  如果 (colonp != NULL)
    {
      /*
       * Since some memmove()'s erroneously fail to handle
       * overlapping regions, we'll do the shift by hand.
       */
      常量 整数 n = tp - colonp;
      整数 i;

      循环 (i = 1; i <= n; i++)
	{
	  endp[- i] = colonp[n - i];
	  colonp[n - i] = 0;
	}
      tp = endp;
    }
  如果 (tp != endp)
    返回 (0);

  memcpy(dst, tmp, IN6ADDRSZ);
  返回 (1);
}

/* int
 * inet_pton(af, src, dst)
 *	convert from presentation format (which usually means ASCII printable)
 *	to network format (which is usually some kind of binary format).
 * return:
 *	1 if the address was valid for the specified address family
 *	0 if the address wasn't valid (`dst' is untouched in this case)
 *	-1 if some other error occurred (`dst' is untouched in this case, too)
 * author:
 *	Paul Vixie, 1996.
 */
外部 "C" 整数
cygwin_inet_pton (整数 af, 常量 字符 *src, 空 *dst)
{
  开关 (af)
    {
    情况 AF_INET:
      返回 (inet_pton4(src, (u_int8_t *) dst));
    情况 AF_INET6:
      返回 (inet_pton6(src, (u_int8_t *) dst));
    默认:
      errno = EAFNOSUPPORT;
      返回 (-1);
    }
  /* NOTREACHED */
}

/* const char *
 * inet_ntop4(src, dst, size)
 *	format an IPv4 address, more or less like inet_ntoa()
 * return:
 *	`dst' (as a const)
 * notes:
 *	(1) uses no statics
 *	(2) takes a u_int8_t* not an in_addr as input
 * author:
 *	Paul Vixie, 1996.
 */
静态 常量 字符 *
inet_ntop4 (常量 u_int8_t *src, 字符 *dst, size_t size)
{
  静态 常量 字符 fmt[] = "%u.%u.%u.%u";
  字符 tmp[大小 "255.255.255.255"];

  __small_sprintf(tmp, fmt, src[0], src[1], src[2], src[3]);
  如果 (strlen(tmp) > size)
    {
      errno = ENOSPC;
      返回 (NULL);
    }
  strcpy(dst, tmp);
  返回 (dst);
}

/* const char *
 * inet_ntop6(src, dst, size)
 *	convert IPv6 binary address into presentation (printable) format
 * author:
 *	Paul Vixie, 1996.
 */
静态 常量 字符 *
inet_ntop6 (常量 u_int8_t *src, 字符 *dst, size_t size)
{
  /*
   * Note that int32_t and int16_t need only be "at least" large enough
   * to contain a value of the specified size.  On some systems, like
   * Crays, there is no such thing as an integer variable with 16 bits.
   * Keep this in mind if you think this function should have been coded
   * to use pointer overlays.  All the world's not a VAX.
   */
  字符 tmp[大小 "ffff:ffff:ffff:ffff:ffff:ffff:255.255.255.255"], *tp;
  结构体 { 整数 base, len; } best, cur;
  u_int32_t words[IN6ADDRSZ / INT16SZ];
  整数 i;

  /*
   * Preprocess:
   *	Copy the input (bytewise) array into a wordwise array.
   *	Find the longest run of 0x00's in src[] for :: shorthanding.
   */
  memset(words, 0, 大小 words);
  循环 (i = 0; i < IN6ADDRSZ; i++)
    words[i / 2] |= (src[i] << ((1 - (i % 2)) << 3));
  best.base = -1;
  cur.base = -1;
  best.len = 0;
  cur.len = 0;
  循环 (i = 0; i < (IN6ADDRSZ / INT16SZ); i++)
    {
      如果 (words[i] == 0)
	{
	  如果 (cur.base == -1)
	    cur.base = i, cur.len = 1;
	  否则
	    cur.len++;
	}
      否则
	{
	  如果 (cur.base != -1)
	    {
	      如果 (best.base == -1 || cur.len > best.len)
		best = cur;
	      cur.base = -1;
	    }
	}
    }
  如果 (cur.base != -1)
    {
      如果 (best.base == -1 || cur.len > best.len)
	best = cur;
    }
  如果 (best.base != -1 && best.len < 2)
    best.base = -1;

  /*
   * Format the result.
   */
  tp = tmp;
  循环 (i = 0; i < (IN6ADDRSZ / INT16SZ); i++)
    {
      /* Are we inside the best run of 0x00's? */
      如果 (best.base != -1 && i >= best.base && i < (best.base + best.len))
	{
	  如果 (i == best.base)
	    *tp++ = ':';
	  继续;
	}
      /* Are we following an initial run of 0x00s or any real hex? */
      如果 (i != 0)
	*tp++ = ':';
      /* Is this address an encapsulated IPv4? */
      如果 (i == 6 && best.base == 0 &&
	  (best.len == 6 || (best.len == 5 && words[5] == 0xffff)))
	{
	  如果 (!inet_ntop4(src+12, tp, 大小 tmp - (tp - tmp)))
	    返回 (NULL);
	  tp += strlen(tp);
	  中断;
	}
      __small_sprintf(tp, "%x", words[i]);
      当 (*tp)
	{
	  如果 (isupper (*tp))
	    *tp = _tolower (*tp);
	  ++tp;
	}
    }
  /* Was it a trailing run of 0x00's? */
  如果 (best.base != -1 && (best.base + best.len) == (IN6ADDRSZ / INT16SZ))
    *tp++ = ':';
  *tp++ = '\0';

  /*
   * Check for overflow, copy, and we're done.
   */
  如果 ((size_t) (tp - tmp) > size)
    {
      errno = ENOSPC;
      返回 (NULL);
    }
  strcpy(dst, tmp);
  返回 (dst);
}

/* char *
 * inet_ntop(af, src, dst, size)
 *	convert a network format address to presentation format.
 * return:
 *	pointer to presentation format address (`dst'), or NULL (see errno).
 * author:
 *	Paul Vixie, 1996.
 */
外部 "C" 常量 字符 *
cygwin_inet_ntop (整数 af, 常量 空 *src, 字符 *dst, socklen_t size)
{
  开关 (af)
    {
    情况 AF_INET:
      返回 (inet_ntop4((常量 u_int8_t *) src, dst, size));
    情况 AF_INET6:
      返回 (inet_ntop6((常量 u_int8_t *) src, dst, size));
    默认:
      errno = EAFNOSUPPORT;
      返回 (NULL);
    }
  /* NOTREACHED */
}

/* Exported as freeaddrinfo: POSIX.1-2001, POSIX.1-2008, RFC 2553 */
外部 "C" 空
cygwin_freeaddrinfo (结构体 addrinfo *addr)
{
  结构体 addrinfo *ai, *ainext;

  循环 (ai = addr; ai != NULL; ai = ainext)
    {
      如果 (ai->ai_addr != NULL)
	free (ai->ai_addr);	/* socket address structure */

      如果 (ai->ai_canonname != NULL)
	free (ai->ai_canonname);

      ainext = ai->ai_next;	/* can't fetch ai_next after free() */
      free (ai);		/* the addrinfo{} itself */
    }
}

静态 结构体 addrinfo *
ga_dup (结构体 addrinfoW *ai, 布尔类型 v4mapped, 整数 idn_flags, 整数 &err)
{
  结构体 addrinfo *nai;

  如果 ((nai = (结构体 addrinfo *) calloc (1, 大小 (结构体 addrinfo))) == NULL)
    {
      err = EAI_MEMORY;
      返回 NULL;
    }

  nai->ai_family = v4mapped ? AF_INET6 : ai->ai_family;
  nai->ai_socktype = ai->ai_socktype;
  nai->ai_protocol = ai->ai_protocol;
  如果 (ai->ai_canonname)
    {
      tmp_pathbuf tp;
      宽字符 *canonname = ai->ai_canonname;

      如果 (idn_flags & AI_CANONIDN)
	{
	  /* Map flags to equivalent IDN_* flags. */
	  宽字符 *canonbuf = tp.w_get ();
	  如果 (IdnToUnicode (idn_flags >> 16, canonname, -1,
			    canonbuf, NT_MAX_PATH))
	    canonname = canonbuf;
	  否则 如果 (GetLastError () != ERROR_PROC_NOT_FOUND)
	    {
	      free (nai);
	      err = EAI_IDN_ENCODE;
	      返回 NULL;
	    }
	}
      size_t len = wcstombs (NULL, canonname, 0);
      如果 (len == (size_t) -1)
	{
	  free (nai);
	  err = EAI_IDN_ENCODE;
	  返回 NULL;
	}
      nai->ai_canonname = (字符 *) malloc (len + 1);
      如果 (!nai->ai_canonname)
	{
	  free (nai);
	  err = EAI_MEMORY;
	  返回 NULL;
	}
      wcstombs (nai->ai_canonname, canonname, len + 1);
    }

  nai->ai_addrlen = v4mapped ? 大小 (结构体 sockaddr_in6) : ai->ai_addrlen;
  如果 ((nai->ai_addr = (结构体 sockaddr *) malloc (v4mapped
						  ? 大小 (结构体 sockaddr_in6)
						  : ai->ai_addrlen)) == NULL)
    {
      如果 (nai->ai_canonname)
	free (nai->ai_canonname);
      free (nai);
      err = EAI_MEMORY;
      返回 NULL;
    }
  如果 (v4mapped)
    {
      结构体 sockaddr_in6 *in = (结构体 sockaddr_in6 *) nai->ai_addr;
      in->sin6_family = AF_INET6;
      in->sin6_port = ((结构体 sockaddr_in *) ai->ai_addr)->sin_port;
      in->sin6_flowinfo = 0;
      in->sin6_addr.s6_addr32[0] = 0;
      in->sin6_addr.s6_addr32[1] = 0;
      in->sin6_addr.s6_addr32[2] = htonl (0xffff);
      in->sin6_addr.s6_addr32[3] = ((结构体 sockaddr_in *) ai->ai_addr)->sin_addr.s_addr;
      in->sin6_scope_id = 0;
    }
  否则
    memcpy (nai->ai_addr, ai->ai_addr, ai->ai_addrlen);

  返回 nai;
}

静态 结构体 addrinfo *
ga_duplist (结构体 addrinfoW *ai, 布尔类型 v4mapped, 整数 idn_flags, 整数 &err)
{
  结构体 addrinfo *tmp, *nai = NULL, *nai0 = NULL;

  循环 (; ai; ai = ai->ai_next)
    {
      /* Workaround for a Windows weirdness.  If a service is supported as
	 TCP and UDP service, GetAddrInfo does not return two entries, one
	 for TCP, one for UDP, as on Linux.  Rather, it just returns a single
	 entry with ai_socktype and ai_protocol set to 0, kind of like a
	 placeholder.  If the service only exists as TCP or UDP service, then
	 ai->ai_socktype is set, but ai_protocol isn't.  Fix up the fields,
	 and in case ai_socktype and ai_protocol are 0 duplicate the entry
	 with valid values for ai_socktype and ai_protocol. */
      开关 (ai->ai_socktype)
	{
	情况 SOCK_STREAM:
	  如果 (ai->ai_protocol == 0)
	    ai->ai_protocol = IPPROTO_TCP;
	  中断;
	情况 SOCK_DGRAM:
	  如果 (ai->ai_protocol == 0)
	    ai->ai_protocol = IPPROTO_UDP;
	  中断;
	情况 0:
	  开关 (ai->ai_protocol)
	    {
	    情况 IPPROTO_TCP:
	      ai->ai_socktype = SOCK_STREAM;
	      中断;
	    情况 IPPROTO_UDP:
	      ai->ai_socktype = SOCK_DGRAM;
	      中断;
	    情况 0:
	      ai->ai_socktype = SOCK_STREAM;
	      ai->ai_protocol = IPPROTO_TCP;
	      如果 (!(tmp = ga_dup (ai, v4mapped, idn_flags, err)))
		跳转 bad;
	      如果 (!nai0)
		nai0 = tmp;
	      如果 (nai)
		nai->ai_next = tmp;
	      nai = tmp;
	      ai->ai_socktype = SOCK_DGRAM;
	      ai->ai_protocol = IPPROTO_UDP;
	      中断;
	    默认:
	      中断;
	    }
	  中断;
	默认:
	  中断;
	}
      如果 (!(tmp = ga_dup (ai, v4mapped, idn_flags, err)))
	跳转 bad;
      如果 (!nai0)
	nai0 = tmp;
      如果 (nai)
	nai->ai_next = tmp;
      nai = tmp;
    }
  返回 nai0;

bad:
  cygwin_freeaddrinfo (nai0);
  返回 NULL;
}

/* Cygwin specific wrappers around the gai functions. */
静态 常量 结构体 gai_errmap_t
{
  整数 w32_errval;
  常量 字符 *errtxt;
} gai_errmap[] =
{
  {0,			  "Success"},
  /* EAI_ADDRFAMILY */
  {0,			  "Address family for hostname not supported"},
  /* EAI_AGAIN */
  {WSATRY_AGAIN,	  "Temporary failure in name resolution"},
  /* EAI_BADFLAGS */
  {WSAEINVAL,		  "Bad value for ai_flags"},
  /* EAI_FAIL */
  {WSANO_RECOVERY,	  "Non-recoverable failure in name resolution"},
  /* EAI_FAMILY */
  {WSAEAFNOSUPPORT,	  "ai_family not supported"},
  /* EAI_MEMORY */
  {WSA_NOT_ENOUGH_MEMORY, "Memory allocation failure"},
  /* EAI_NODATA */
  {WSANO_DATA,		  "No address associated with hostname"},
  /* EAI_NONAME */
  {WSAHOST_NOT_FOUND,	  "Name or service not known"},
  /* EAI_SERVICE */
  {WSATYPE_NOT_FOUND,	  "Servname not supported for ai_socktype"},
  /* EAI_SOCKTYPE */
  {WSAESOCKTNOSUPPORT,	  "ai_socktype not supported"},
  /* EAI_SYSTEM */
  {0,			  "System error"},
  /* EAI_BADHINTS */
  {0,                     "Invalid value for hints"},
  /* EAI_PROTOCOL */
  {0,			  "Resolved protocol is unknown"},
  /* EAI_OVERFLOW */
  {WSAEFAULT,		  "An argument buffer overflowed"},
  /* EAI_IDN_ENCODE */
  {0,			  "Parameter string not correctly encoded"}
};

/* Exported as gai_strerror: POSIX.1-2001, POSIX.1-2008 */
外部 "C" 常量 字符 *
cygwin_gai_strerror (整数 err)
{
  如果 (err >= 0 && err < (整数) (大小 gai_errmap / 大小 *gai_errmap))
    返回 gai_errmap[err].errtxt;
  返回 "Unknown error";
}

静态 整数
w32_to_gai_err (整数 w32_err)
{
  如果 (w32_err >= WSABASEERR)
    循环 (无符号 i = 0; i < 大小 gai_errmap / 大小 *gai_errmap; ++i)
      如果 (gai_errmap[i].w32_errval == w32_err)
	返回 i;
  返回 w32_err;
}

/* Exported as getaddrinfo: POSIX.1-2001, POSIX.1-2008, RFC 2553 */
外部 "C" 整数
cygwin_getaddrinfo (常量 字符 *hostname, 常量 字符 *servname,
		    常量 结构体 addrinfo *hints, 结构体 addrinfo **res)
{
  整数 ret = 0;

  /* Windows' getaddrinfo implementations lets all possible values
     in ai_flags slip through and just ignores unknown values.  So we
     check manually here. */
#define AI_IDN_MASK (AI_IDN | \
		     AI_CANONIDN | \
		     AI_IDN_ALLOW_UNASSIGNED | \
		     AI_IDN_USE_STD3_ASCII_RULES)
#ifndef AI_DISABLE_IDN_ENCODING
#define AI_DISABLE_IDN_ENCODING 0x80000
#endif
  __try
    {
      如果 (hints && (hints->ai_flags
		    & ~(AI_PASSIVE | AI_CANONNAME | AI_NUMERICHOST | AI_ALL
			| AI_NUMERICSERV | AI_ADDRCONFIG | AI_V4MAPPED
			| AI_IDN_MASK)))
	返回 EAI_BADFLAGS;
      /* AI_NUMERICSERV is not supported "by Microsoft providers".  We just
	 check the servname parameter by ourselves here. */
      如果 (hints && (hints->ai_flags & AI_NUMERICSERV))
	{
	  字符 *p;
	  如果 (servname && *servname && (strtoul (servname, &p, 10), *p))
	    返回 EAI_NONAME;
	}

      整数 idn_flags = hints ? (hints->ai_flags & AI_IDN_MASK) : 0;
      常量 字符 *src;
      mbstate_t ps;
      tmp_pathbuf tp;
      宽字符 *whost = NULL, *wserv = NULL;
      结构体 addrinfoW whints, *wres;

      如果 (hostname)
	{
	  memset (&ps, 0, 大小 ps);
	  src = hostname;
	  whost = tp.w_get ();
	  如果 (mbsrtowcs (whost, &src, NT_MAX_PATH, &ps) == (size_t) -1)
	    返回 EAI_IDN_ENCODE;
	  如果 (src)
	    返回 EAI_MEMORY;
	  如果 (idn_flags & AI_IDN)
	    {
	      /* Map flags to equivalent IDN_* flags. */
	      宽字符 *ascbuf = tp.w_get ();
	      如果 (IdnToAscii (idn_flags >> 16, whost, -1, ascbuf, NT_MAX_PATH))
		whost = ascbuf;
	      否则 如果 (GetLastError () != ERROR_PROC_NOT_FOUND)
		返回 EAI_IDN_ENCODE;
	    }
	}
      如果 (servname)
	{
	  memset (&ps, 0, 大小 ps);
	  src = servname;
	  wserv = tp.w_get ();
	  如果 (mbsrtowcs (wserv, &src, NT_MAX_PATH, &ps) == (size_t) -1)
	    返回 EAI_IDN_ENCODE;
	  如果 (src)
	    返回 EAI_MEMORY;
	}

      如果 (!hints)
	{
	  /* Default settings per glibc man page. */
	  memset (&whints, 0, 大小 whints);
	  whints.ai_family = PF_UNSPEC;
	  whints.ai_flags = AI_V4MAPPED | AI_ADDRCONFIG;
	}
      否则
	{
	  /* sizeof addrinfo == sizeof addrinfoW */
	  memcpy (&whints, hints, 大小 whints);
	  whints.ai_flags &= ~AI_IDN_MASK;
	  /* ai_addrlen is socklen_t (4 bytes) in POSIX but size_t (8 bytes) in
	     Winsock.  Sert upper 4 bytes explicitely to 0 to avoid EAI_FAIL. */
	  whints.ai_addrlen &= UINT32_MAX;
	  /* On Windows, the default behaviour is as if AI_ADDRCONFIG is set,
	     apparently for performance reasons.  To get the POSIX default
	     behaviour, the AI_ALL flag has to be set. */
	  如果 (whints.ai_family == PF_UNSPEC
	      && !(whints.ai_flags & AI_ADDRCONFIG))
	    whints.ai_flags |= AI_ALL;
	}
      /* Disable automatic IDN conversion on W8 and later. */
      whints.ai_flags |= AI_DISABLE_IDN_ENCODING;
      ret = GetAddrInfoW (whost, wserv, &whints, &wres);
      /* Try to workaround an apparent shortcoming in Winsock's getaddrinfo
	 implementation.  See this link for details:
	 https://communities.vmware.com/message/2577858#2577858 */
      如果 (ret == WSANO_RECOVERY && (whints.ai_flags & AI_ALL))
	{
	  whints.ai_flags &= ~AI_ALL;
	  ret = GetAddrInfoW (whost, wserv, &whints, &wres);
	}
      ret = w32_to_gai_err (ret);
      /* Always copy over to self-allocated memory. */
      如果 (!ret)
	{
	  *res = ga_duplist (wres, 假, idn_flags, ret);
	  FreeAddrInfoW (wres);
	  如果 (!*res)
	    __leave;
	}
    }
  __except (EFAULT)
    {
      ret = EAI_SYSTEM;
    }
  __endtry
  返回 ret;
}

/* Exported as getnameinfo: POSIX.1-2001, POSIX.1-2008, RFC 2553 */
外部 "C" 整数
cygwin_getnameinfo (常量 结构体 sockaddr *sa, socklen_t salen,
		    字符 *host, size_t hostlen, 字符 *serv,
		    size_t servlen, 整数 flags)
{
  整数 ret = 0;

  __try
    {
      /* We call GetNameInfoW with local buffers and convert to locale
	 charset to allow RFC 3490 IDNs like glibc 2.3.4 and later. */
#define NI_IDN_MASK (NI_IDN | \
		     NI_IDN_ALLOW_UNASSIGNED | \
		     NI_IDN_USE_STD3_ASCII_RULES)
      整数 idn_flags = flags & NI_IDN_MASK;
      flags &= ~NI_IDN_MASK;
      tmp_pathbuf tp;
      宽字符 *whost = NULL, *wserv = NULL;
      DWORD whlen = 0, wslen = 0;

      如果 (host && hostlen)
	{
	  whost = tp.w_get ();
	  whlen = NT_MAX_PATH;
	}
      如果 (serv && servlen)
	{
	  wserv = tp.w_get ();
	  wslen = NT_MAX_PATH;
	}

      ret = w32_to_gai_err (GetNameInfoW (sa, salen, whost, whlen,
					  wserv, wslen, flags));
      如果 (!ret)
	{
	  常量 宽字符 *src;

	  如果 (whost)
	    {
	      如果 (idn_flags & NI_IDN)
		{
		  /* Map flags to equivalent IDN_* flags. */
		  宽字符 *idnbuf = tp.w_get ();
		  如果 (IdnToUnicode (idn_flags >> 16, whost, -1,
				    idnbuf, NT_MAX_PATH))
		    whost = idnbuf;
		  否则 如果 (GetLastError () != ERROR_PROC_NOT_FOUND)
		    返回 EAI_IDN_ENCODE;
		}
	      src = whost;
	      如果 (wcsrtombs (host, &src, hostlen, NULL) == (size_t) -1)
		返回 EAI_IDN_ENCODE;
	      如果 (src)
		返回 EAI_OVERFLOW;
	    }
	  如果 (wserv)
	    {
	      src = wserv;
	      如果 (wcsrtombs (serv, &src, servlen, NULL) == (size_t) -1)
		返回 EAI_IDN_ENCODE;
	      如果 (src)
		返回 EAI_OVERFLOW;
	    }
	}
      否则 如果 (ret == EAI_SYSTEM)
	set_winsock_errno ();
    }
  __except (EFAULT)
    {
      ret = EAI_SYSTEM;
    }
  __endtry
  返回 ret;
}

/* These functions are stick to the end of this file so that the
   optimization in asm/byteorder.h can be used even here in net.cc. */

#undef htonl
#undef ntohl
#undef htons
#undef ntohs

/* htonl: POSIX.1-2001, POSIX.1-2008 */
外部 "C" uint32_t
htonl (uint32_t x)
{
  返回 __htonl (x);
}

/* ntohl: POSIX.1-2001, POSIX.1-2008 */
外部 "C" uint32_t
ntohl (uint32_t x)
{
  返回 __ntohl (x);
}

/* htons: POSIX.1-2001, POSIX.1-2008 */
外部 "C" uint16_t
htons (uint16_t x)
{
  返回 __htons (x);
}

/* ntohs: POSIX.1-2001, POSIX.1-2008 */
外部 "C" uint16_t
ntohs (uint16_t x)
{
  返回 __ntohs (x);
}
