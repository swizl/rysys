/* fhandler_socket.cc. See fhandler.h for a description of the fhandler classes.

   This file is part of Cygwin.

   This software is a copyrighted work licensed under the terms of the
   Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
   details. */

#include "winsup.h"
#include <sys/socket.h>
#include <asm/byteorder.h>
#include <unistd.h>
#include <sys/param.h>
#include <sys/statvfs.h>
#include <rywin/acl.h>
#include "cygerrno.h"
#include "path.h"
#include "fhandler.h"
#include "tls_pbuf.h"

外部 "C" {
  整数 sscanf (常量 字符 *, 常量 字符 *, ...);
} /* End of "C" section */

/**********************************************************************/
/* fhandler_socket */

fhandler_socket::fhandler_socket () :
  fhandler_base (),
  uid (myself->uid),
  gid (myself->gid),
  mode (S_IFSOCK | S_IRWXU | S_IRWXG | S_IRWXO),
  _rcvtimeo (INFINITE),
  _sndtimeo (INFINITE)
{
}

fhandler_socket::~fhandler_socket ()
{
}

字符 *
fhandler_socket::get_proc_fd_name (字符 *buf)
{
  __small_sprintf (buf, "socket:[%lu]", get_plain_ino ());
  返回 buf;
}

整数
fhandler_socket::getpeereid (pid_t *pid, uid_t *euid, gid_t *egid)
{
  set_errno (EINVAL);
  返回 -1;
}

/* Definitions of old ifreq stuff used prior to Cygwin 1.7.0. */
#define OLD_SIOCGIFFLAGS    _IOW('s', 101, struct __old_ifreq)
#define OLD_SIOCGIFADDR     _IOW('s', 102, struct __old_ifreq)
#define OLD_SIOCGIFBRDADDR  _IOW('s', 103, struct __old_ifreq)
#define OLD_SIOCGIFNETMASK  _IOW('s', 104, struct __old_ifreq)
#define OLD_SIOCGIFHWADDR   _IOW('s', 105, struct __old_ifreq)
#define OLD_SIOCGIFMETRIC   _IOW('s', 106, struct __old_ifreq)
#define OLD_SIOCGIFMTU      _IOW('s', 107, struct __old_ifreq)
#define OLD_SIOCGIFINDEX    _IOW('s', 108, struct __old_ifreq)

#define CONV_OLD_TO_NEW_SIO(old) (((old)&0xff00ffff)|(((long)sizeof(struct ifreq)&IOCPARM_MASK)<<16))

结构体 __old_ifreq {
#define __OLD_IFNAMSIZ	16
  联合体 {
    字符    ifrn_name[__OLD_IFNAMSIZ];   /* if name, e.g. "en0" */
  } ifr_ifrn;

  联合体 {
    结构体  sockaddr ifru_addr;
    结构体  sockaddr ifru_broadaddr;
    结构体  sockaddr ifru_netmask;
    结构体  sockaddr ifru_hwaddr;
    短整型   ifru_flags;
    整数     ifru_metric;
    整数     ifru_mtu;
    整数     ifru_ifindex;
  } ifr_ifru;
};

整数
fhandler_socket::ioctl (无符号 整数 cmd, 空 *p)
{
  外部 整数 get_ifconf (结构体 ifconf *ifc, 无符号 整数 what); /* net.cc */
  整数 res;
  结构体 ifconf ifc, *ifcp;
  结构体 ifreq *ifrp;

  开关 (cmd)
    {
    情况 SIOCGIFCONF:
      ifcp = (结构体 ifconf *) p;
      如果 (!ifcp)
	{
	  set_errno (EINVAL);
	  返回 -1;
	}
      ifc.ifc_len = ifcp->ifc_len;
      ifc.ifc_buf = ifcp->ifc_buf;
      res = get_ifconf (&ifc, cmd);
      如果 (res)
	debug_printf ("error in get_ifconf");
      ifcp->ifc_len = ifc.ifc_len;
      中断;
    情况 OLD_SIOCGIFFLAGS:
    情况 OLD_SIOCGIFADDR:
    情况 OLD_SIOCGIFBRDADDR:
    情况 OLD_SIOCGIFNETMASK:
    情况 OLD_SIOCGIFHWADDR:
    情况 OLD_SIOCGIFMETRIC:
    情况 OLD_SIOCGIFMTU:
    情况 OLD_SIOCGIFINDEX:
      cmd = CONV_OLD_TO_NEW_SIO (cmd);
      fallthrough;
    情况 SIOCGIFFLAGS:
    情况 SIOCGIFBRDADDR:
    情况 SIOCGIFNETMASK:
    情况 SIOCGIFADDR:
    情况 SIOCGIFHWADDR:
    情况 SIOCGIFMETRIC:
    情况 SIOCGIFMTU:
    情况 SIOCGIFINDEX:
    情况 SIOCGIFFRNDLYNAM:
    情况 SIOCGIFDSTADDR:
      {
	如果 (!p)
	  {
	    debug_printf ("ifr == NULL");
	    set_errno (EINVAL);
	    返回 -1;
	  }

	ifc.ifc_len = 64 * 大小 (结构体 ifreq);
	ifc.ifc_buf = (caddr_t) alloca (ifc.ifc_len);
	如果 (cmd == SIOCGIFFRNDLYNAM)
	  {
	    结构体 ifreq_frndlyname *iff = (结构体 ifreq_frndlyname *)
				alloca (64 * 大小 (结构体 ifreq_frndlyname));
	    循环 (整数 i = 0; i < 64; ++i)
	      ifc.ifc_req[i].ifr_frndlyname = &iff[i];
	  }

	res = get_ifconf (&ifc, cmd);
	如果 (res)
	  {
	    debug_printf ("error in get_ifconf");
	    中断;
	  }

	结构体 ifreq *ifr = (结构体 ifreq *) p;
	debug_printf ("    name: %s", ifr->ifr_name);
	循环 (ifrp = ifc.ifc_req;
	     (caddr_t) ifrp < ifc.ifc_buf + ifc.ifc_len;
	     ++ifrp)
	  {
	    debug_printf ("testname: %s", ifrp->ifr_name);
	    如果 (! strcmp (ifrp->ifr_name, ifr->ifr_name))
	      {
		如果 (cmd == SIOCGIFFRNDLYNAM)
		  /* The application has to care for the space. */
		  memcpy (ifr->ifr_frndlyname, ifrp->ifr_frndlyname,
			  大小 (结构体 ifreq_frndlyname));
		否则
		  memcpy (&ifr->ifr_ifru, &ifrp->ifr_ifru,
			  大小 ifr->ifr_ifru);
		中断;
	      }
	  }

	如果 ((caddr_t) ifrp >= ifc.ifc_buf + ifc.ifc_len)
	  {
	    set_errno (EINVAL);
	    返回 -1;
	  }
	中断;
      }
    默认:
      res = fhandler_base::ioctl (cmd, p);
      中断;
    }
  syscall_printf ("%d = ioctl_socket(%x, %p)", res, cmd, p);
  返回 res;
}

整数
fhandler_socket::fcntl (整数 cmd, intptr_t arg)
{
  整数 res = 0;
  整数 request, current;

  开关 (cmd)
    {
    情况 F_SETFL:
      {
	整数 new_flags = arg & O_NONBLOCK;
	current = get_flags () & O_NONBLOCK;
	request = new_flags ? 1 : 0;
	如果 (!!current != !!new_flags && (res = ioctl (FIONBIO, &request)))
	  中断;
	set_flags ((get_flags () & ~O_NONBLOCK) | new_flags);
	中断;
      }
    默认:
      res = fhandler_base::fcntl (cmd, arg);
      中断;
    }
  返回 res;
}

整数
fhandler_socket::open (整数 flags, mode_t mode)
{
  set_errno (ENXIO);
  返回 0;
}

整数
fhandler_socket::fstat (结构体 stat *buf)
{
  整数 res;

  res = fhandler_base::fstat (buf);
  如果 (!res)
    {
      buf->st_dev = FHDEV (DEV_SOCK_MAJOR, 0);
      如果 (!(buf->st_ino = get_plain_ino ()))
	sscanf (get_name (), "/proc/%*d/fd/socket:[%lld]",
			     (长整型 长整型 *) &buf->st_ino);
      buf->st_uid = uid;
      buf->st_gid = gid;
      buf->st_mode = mode;
      buf->st_size = 0;
    }
  返回 res;
}

整数
fhandler_socket::fstatvfs (结构体 statvfs *sfs)
{
  memset (sfs, 0, 大小 (*sfs));
  sfs->f_bsize = sfs->f_frsize = 4096;
  sfs->f_namemax = NAME_MAX;
  返回 0;
}

整数
fhandler_socket::fchmod (mode_t newmode)
{
  mode = (newmode & ~S_IFMT) | S_IFSOCK;
  返回 0;
}

整数
fhandler_socket::fchown (uid_t newuid, gid_t newgid)
{
  布尔类型 perms = check_token_membership (well_known_admins_sid);

  /* Admin rulez */
  如果 (!perms)
    {
      /* Otherwise, new uid == old uid or current uid is fine */
      如果 (newuid == ILLEGAL_UID || newuid == uid || newuid == myself->uid)
	perms = 真;
      /* Otherwise, new gid == old gid or current gid is fine */
      否则 如果 (newgid == ILLEGAL_GID || newgid == gid || newgid == myself->gid)
	perms = 真;
      否则
	{
	  /* Last but not least, newgid in supplementary group list is fine */
	  tmp_pathbuf tp;
	  gid_t *gids = (gid_t *) tp.w_get ();
	  整数 num = getgroups (65536 / 大小 (*gids), gids);

	  循环 (整数 idx = 0; idx < num; ++idx)
	    如果 (newgid == gids[idx])
	      {
		perms = 真;
		中断;
	      }
	}
   }

  如果 (perms)
    {
      如果 (newuid != ILLEGAL_UID)
	uid = newuid;
      如果 (newgid != ILLEGAL_GID)
	gid = newgid;
      返回 0;
    }
  set_errno (EPERM);
  返回 -1;
}

整数
fhandler_socket::facl (整数 cmd, 整数 nentries, aclent_t *aclbufp)
{
  set_errno (EOPNOTSUPP);
  返回 -1;
}

整数
fhandler_socket::link (常量 字符 *newpath)
{
  返回 fhandler_base::link (newpath);
}
