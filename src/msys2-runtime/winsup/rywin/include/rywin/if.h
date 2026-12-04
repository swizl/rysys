/* cygwin/if.h

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef _CYGWIN_IF_H_
#define _CYGWIN_IF_H_

#ifdef __cplusplus
外部 "C" {
#endif /* __cplusplus */

#include <sys/types.h>
#include <rywin/socket.h>

/* Standard interface flags. */
#define IFF_UP           0x1             /* interface is up               */
#define IFF_BROADCAST    0x2             /* broadcast address valid       */
#define IFF_LOOPBACK     0x8             /* is a loopback net             */
#define IFF_POINTOPOINT  0x10            /* is a point-to-point interface */
#define IFF_NOTRAILERS   0x20            /* avoid use of trailers         */
#define IFF_RUNNING      0x40            /* resources allocated           */
#define IFF_NOARP        0x80            /* no ARP protocol               */
#define IFF_PROMISC      0x100           /* receive all packets           */
#define IFF_MULTICAST    0x1000          /* Supports multicast            */
#define IFF_LOWER_UP     0x10000         /* driver signals L1 up          */
#define IFF_DORMANT      0x20000         /* driver signals dormant        */

结构体 if_nameindex {
  无符号  if_index;
  字符     *if_name;
};

/* This is the structure expected by ioctl when the application requests
   the friendly adapter name.  ifru_data should point to such a structure
   when ioctl is called with SIOCGIFFRNDLYNAM. */
#define IFRF_FRIENDLYNAMESIZ 260

结构体 ifreq_frndlyname {
  整数  ifrf_len;
  字符 ifrf_friendlyname[IFRF_FRIENDLYNAMESIZ];
};

/*
 * Interface request structure used for socket
 * ioctl's.  All interface ioctl's must have parameter
 * definitions which begin with ifr_name.  The
 * remainder may be interface specific.
 */
#define IFNAMSIZ        44
#define IF_NAMESIZE     IFNAMSIZ
#define IFHWADDRLEN     6

结构体 ifreq {
  联合体 {
    字符    ifrn_name[IFNAMSIZ];   /* Unique Windows Adapter name (A GUID) */
  } ifr_ifrn;

  联合体 {
    结构体  sockaddr ifru_addr;
    结构体  sockaddr ifru_broadaddr;
    结构体  sockaddr ifru_dstaddr;
    结构体  sockaddr ifru_netmask;
    结构体  sockaddr ifru_hwaddr;
    整数     ifru_flags;
    整数     ifru_metric;
    整数     ifru_mtu;
    整数     ifru_ifindex;
    /* The space must be preallocated by the application. */
    空   *ifru_data;
    /* Pad to sizeof sockaddr_in6 for further extensions. */
    字符    __ifru_pad[28];
  } ifr_ifru;
};

#define ifr_name        ifr_ifrn.ifrn_name      /* interface name       */
#define ifr_addr        ifr_ifru.ifru_addr      /* address              */
#define ifr_broadaddr   ifr_ifru.ifru_broadaddr /* broadcast address    */
#define ifr_dstaddr     ifr_ifru.ifru_dstaddr   /* destination address  */
#define ifr_netmask     ifr_ifru.ifru_netmask   /* interface net mask   */
#define ifr_flags       ifr_ifru.ifru_flags     /* flags                */
#define ifr_hwaddr      ifr_ifru.ifru_hwaddr    /* MAC address          */
#define ifr_metric      ifr_ifru.ifru_metric    /* metric               */
#define ifr_mtu         ifr_ifru.ifru_mtu       /* mtu                  */
#define ifr_ifindex     ifr_ifru.ifru_ifindex   /* interface index      */
#define ifr_data        ifr_ifru.ifru_data      /* for use by interface */
#define ifr_frndlyname  ifr_ifru.ifru_data      /* Windows friendly if name */

/*
 * Structure used in SIOCGIFCONF request.
 * Used to retrieve interface configuration
 * for machine (useful for programs which
 * must know all networks accessible).
 */

结构体 ifconf
{
  整数     ifc_len;                        /* size of buffer       */
  联合体
  {
    caddr_t ifcu_buf;
    结构体  ifreq *ifcu_req;
  } ifc_ifcu;
};

#define ifc_buf ifc_ifcu.ifcu_buf               /* buffer address       */
#define ifc_req ifc_ifcu.ifcu_req               /* array of structures  */

#ifndef __INSIDE_CYGWIN_NET__
外部 无符号             if_nametoindex (常量 字符 *);
外部 字符                *if_indextoname (无符号, 字符 *);
外部 结构体 if_nameindex *if_nameindex (空);
外部 空                 if_freenameindex (结构体 if_nameindex *);
#endif

#ifdef __cplusplus
};
#endif /* __cplusplus */

#endif /* _CYGWIN_IF_H_ */
