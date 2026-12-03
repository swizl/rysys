/* fhandler_procnet.cc: fhandler for /proc/net virtual filesystem

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#define  __INSIDE_CYGWIN_NET__
#define USE_SYS_TYPES_FD_SET
#include "winsup.h"
/* 2014-04-24: Current Mingw headers define sockaddr_in6 using u_long (8 byte)
   because a redefinition for LP64 systems is missing.  This leads to a wrong
   definition and size of sockaddr_in6 when building with winsock headers. */
#undef u_long
#define u_long __ms_u_long
#include <w32api/ws2tcpip.h>
#include <w32api/iphlpapi.h>
#include <asm/byteorder.h>
#include <stdio.h>
#include "cygerrno.h"
#include "path.h"
#include "fhandler.h"
#include "fhandler_virtual.h"
#include "dtable.h"

布尔类型 get_adapters_addresses (PIP_ADAPTER_ADDRESSES *pa0, ULONG family);

静态 off_t 格式化procnet接口inet6 (空 *, 字符 *&);

静态 常量 virt_tab_t procnet_tab[] =
{
  { _VN ("."),	      FH_PROCNET, virt_directory, NULL },
  { _VN (".."),       FH_PROCNET, virt_directory, NULL },
  { _VN ("if_inet6"), FH_PROCNET, virt_file,      格式化procnet接口inet6 },
  { NULL, 0,	      FH_NADA,	  virt_none,      NULL }
};

静态 常量 整数 PROCNET_LINK_COUNT =
  (大小 (procnet_tab) / 大小 (virt_tab_t)) - 1;

virtual_ftype_t
fhandler_procnet::exists ()
{
  常量 字符 *path = get_name ();
  debug_printf ("exists (%s)", path);
  path += proc_len + 1;
  当 (*path != 0 && !isdirsep (*path))
    path++;
  如果 (*path == 0)
    {
      fileid () = 0;
      返回 virt_rootdir;
    }

  virt_tab_t *entry = virt_tab_search (path + 1, 假, procnet_tab,
				       PROCNET_LINK_COUNT);
  如果 (entry)
    {
      如果 (entry->type == virt_file && !get_adapters_addresses (NULL, AF_INET6))
	返回 virt_none;
      fileid () = entry - procnet_tab;
      返回 entry->type;
    }
  fileid () = -1;
  返回 virt_none;
}

fhandler_procnet::fhandler_procnet ():
  fhandler_proc ()
{
}

整数
fhandler_procnet::fstat (结构体 stat *buf)
{
  fhandler_base::fstat (buf);
  buf->st_mode &= ~_IFMT & NO_W;
  整数 file_type = exists ();
  开关 (file_type)
    {
    情况 virt_none:
      set_errno (ENOENT);
      返回 -1;
    情况 virt_directory:
    情况 virt_rootdir:
      buf->st_mode |= S_IFDIR | S_IXUSR | S_IXGRP | S_IXOTH;
      buf->st_nlink = 2;
      返回 0;
    情况 virt_file:
    默认:
      buf->st_mode |= S_IFREG | S_IRUSR | S_IRGRP | S_IROTH;
      返回 0;
    }
}

整数
fhandler_procnet::readdir (DIR *dir, dirent *de)
{
  整数 res = ENMFILE;
  如果 (dir->__d_position >= PROCNET_LINK_COUNT)
    跳转 out;
  如果 (procnet_tab[dir->__d_position].type == virt_file
      && !get_adapters_addresses (NULL, AF_INET6))
    跳转 out;
  strcpy (de->d_name, procnet_tab[dir->__d_position].name);
  de->d_type = virt_ftype_to_dtype (procnet_tab[dir->__d_position].type);
  dir->__d_position++;
  dir->__flags |= dirent_saw_dot | dirent_saw_dot_dot;
  res = 0;
out:
  syscall_printf ("%d = readdir(%p, %p) (%s)", res, dir, de, de->d_name);
  返回 res;
}

整数
fhandler_procnet::open (整数 flags, mode_t mode)
{
  整数 res = fhandler_virtual::open (flags, mode);
  如果 (!res)
    跳转 out;

  nohandle (真);

  常量 字符 *path;
  path = get_name () + proc_len + 1;
  当 (*path != 0 && !isdirsep (*path))
    path++;

  如果 (*path == 0)
    {
      如果 ((flags & (O_CREAT | O_EXCL)) == (O_CREAT | O_EXCL))
	{
	  set_errno (EEXIST);
	  res = 0;
	  跳转 out;
	}
      否则 如果 (flags & O_WRONLY)
	{
	  set_errno (EISDIR);
	  res = 0;
	  跳转 out;
	}
      否则
	{
	  diropen = 真;
	  跳转 success;
	}
    }

  virt_tab_t *entry;
  entry = virt_tab_search (path + 1, 真, procnet_tab, PROCNET_LINK_COUNT);
  如果 (!entry)
    {
      set_errno ((flags & O_CREAT) ? EROFS : ENOENT);
      res = 0;
      跳转 out;
    }
  如果 (flags & O_WRONLY)
    {
      set_errno (EROFS);
      res = 0;
      跳转 out;
    }

  fileid () = entry - procnet_tab;
  如果 (!fill_filebuf ())
	{
	  res = 0;
	  跳转 out;
	}

  如果 (flags & O_APPEND)
    position = filesize;
  否则
    position = 0;

success:
  res = 1;
  set_flags ((flags & ~O_TEXT) | O_BINARY);
  set_open_status ();
out:
  syscall_printf ("%d = fhandler_proc::open(%y, 0%o)", res, flags, mode);
  返回 res;
}

布尔类型
fhandler_procnet::fill_filebuf ()
{
  如果 (procnet_tab[fileid ()].format_func)
    {
      filesize = procnet_tab[fileid ()].format_func (NULL, filebuf);
      返回 真;
    }
  返回 假;
}

/* Return the same scope values as Linux. */
静态 无符号 整数
取作用域 (结构体 in6_addr *addr)
{
  如果 (IN6_IS_ADDR_LOOPBACK (addr))
    返回 0x10;
  如果 (IN6_IS_ADDR_LINKLOCAL (addr))
    返回 0x20;
  如果 (IN6_IS_ADDR_SITELOCAL (addr))
    返回 0x40;
  如果 (IN6_IS_ADDR_V4COMPAT (addr))
    返回 0x80;
  返回 0x0;
}

/* Convert DAD state into Linux compatible values. */
静态 无符号 整数 dad_to_flags[] =
{
  0x02,		/* Invalid -> NODAD */
  0x40,		/* Tentative -> TENTATIVE */
  0xc0,		/* Duplicate -> PERMANENT | TENTATIVE */
  0x20,		/* Deprecated -> DEPRECATED */
  0x80		/* Preferred -> PERMANENT */
};

静态 off_t
格式化procnet接口inet6 (空 *, 字符 *&filebuf)
{
  PIP_ADAPTER_ADDRESSES pa0 = NULL, pap;
  PIP_ADAPTER_UNICAST_ADDRESS pua;
  ULONG alloclen;
  off_t filesize = 0;

  如果 (!get_adapters_addresses (&pa0, AF_INET6))
    跳转 out;
  alloclen = 0;
  循环 (pap = pa0; pap; pap = pap->Next)
    循环 (pua = pap->FirstUnicastAddress; pua; pua = pua->Next)
      alloclen += 100;
  如果 (!alloclen)
    跳转 out;
  filebuf = (字符 *) crealloc (filebuf, alloclen);
  如果 (!filebuf)
    跳转 out;
  循环 (pap = pa0; pap; pap = pap->Next)
    循环 (pua = pap->FirstUnicastAddress; pua; pua = pua->Next)
      {
	结构体 sockaddr_in6 *sin6 = (结构体 sockaddr_in6 *)
				    pua->Address.lpSockaddr;
	循环 (整数 i = 0; i < 8; ++i)
	  /* __small_sprintf generates upper-case hex. */
	  filesize += sprintf (filebuf + filesize, "%04x",
			       ntohs (sin6->sin6_addr.s6_addr16[i]));
	filebuf[filesize++] = ' ';
	filesize += sprintf (filebuf + filesize,
			     "%02lx %02x %02x %02x %s\n",
			     (长整型) pap->Ipv6IfIndex,
			     pua->OnLinkPrefixLength,
			     取作用域 (&((结构体 sockaddr_in6 *)
					pua->Address.lpSockaddr)->sin6_addr),
			     dad_to_flags [pua->DadState],
			     pap->AdapterName);
      }

out:
  如果 (pa0)
    free (pa0);
  返回 filesize;
}
