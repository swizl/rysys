/* fhandler_netdrive.cc: fhandler for // and //MACHINE handling

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include "cygerrno.h"
#include "security.h"
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#include "cygthread.h"
#include "tls_pbuf.h"

#define USE_SYS_TYPES_FD_SET
#include <shobjidl.h>
#include <shlobj.h>
#include <lm.h>
#include <ws2tcpip.h>

#include <stdlib.h>
#include <dirent.h>
#include <wctype.h>

/* SMBv1 is deprectated and not even installed by default anymore on
   Windows 10 and 11 machines or their servers.

   As a result, neither WNetOpenEnumW() nor NetServerEnum() work as
   expected anymore.

   So this fhandler class now uses Network Discovery to enumerate
   the "//" directory, which, unfortunately, requires to use the
   shell API. */

/* There's something REALLY fishy going on in Windows.  If the NFS
   enumeration via WNet functions is called *before* the share enumeration
   via Shell function, the Shell functions will enumerate the NFS shares
   instead of the SMB shares.  Un-be-lie-va-ble!
   FWIW, we reverted the SMB share enumeration using WNet. */

#ifndef WNNC_NET_9P
#define WNNC_NET_9P 0x00480000
#endif
#define TERMSRV_DIR "tsclient"
#define PLAN9_DIR   "wsl$"

/* Define the required GUIDs here to avoid linking with libuuid.a */
常量 GUID FOLDERID_NetworkFolder = {
  0xd20beec4, 0x5ca8, 0x4905,
  { 0xae, 0x3b, 0xbf, 0x25, 0x1e, 0xa0, 0x9b, 0x53 }
};

常量 GUID BHID_StorageEnum = {
  0x4621a4e3, 0xf0d6, 0x4773,
  { 0x8a, 0x9c, 0x46, 0xe7, 0x7b, 0x17, 0x48, 0x40 }
};

常量 GUID BHID_EnumItems = {
  0x94f60519, 0x2850, 0x4924,
  { 0xaa, 0x5a, 0xd1, 0x5e, 0x84, 0x86, 0x80, 0x39 }
};

类 dir_cache
{
  size_t max_entries;
  size_t num_entries;
  宽字符 **entry;
公开:
  dir_cache () : max_entries (0), num_entries (0), entry (NULL) {}
  ~dir_cache ()
  {
    当 (num_entries > 0)
      free (entry[--num_entries]);
    free (entry);
  }
  size_t count () 常量 { 返回 num_entries; }
  空 add (常量 宽字符 *str, 布尔类型 downcase = 假)
  {
    如果 (num_entries >= max_entries)
      {
	宽字符 **newentry;

	newentry = (宽字符 **) realloc (entry, (max_entries + 10)
						* 大小 (宽字符 *));
	如果 (!newentry)
	  返回;
	entry = newentry;
	max_entries += 10;
      }
    entry[num_entries] = wcsdup (str);
    如果 (entry[num_entries])
      {
	如果 (downcase)
	  循环 (宽字符 *p = entry[num_entries]; (*p = towlower (*p)); ++p)
	    ;
	++num_entries;
      }
  }
  内联 宽字符 *运算符 [](size_t idx) 常量
  {
    如果 (idx < num_entries)
      返回 entry[idx];
    返回 NULL;
  }
};

#define DIR_cache	(*reinterpret_cast<dir_cache *> (dir->__handle))

#define RETRY_SMB	INT_MAX

结构体 netdriveinf
{
  DIR *dir;
  整数 err;
  DWORD provider;
  HANDLE sem;
};

静态 内联 整数
结果码转错误码 (HRESULT wres)
{
  如果 (SUCCEEDED (wres))
    返回 0;
  如果 (((ULONG) wres & 0xffff0000)
      == (ULONG) MAKE_HRESULT(SEVERITY_ERROR, FACILITY_WIN32, 0))
    返回 geterrno_from_win_error ((ULONG) wres & 0xffff);
  返回 EACCES;
}

/* Workaround incompatible definitions. */
#define u_long		__ms_u_long
#define WS_FIONBIO	_IOW('f', 126, u_long)
#define WS_POLLOUT	0x10

静态 布尔类型
服务器运行NFS (常量 宽字符 *servername)
{
  /* Hack alarm: Only test TCP port 2049 */
  结构体 addrinfoW hints = { 0 };
  结构体 addrinfoW *ai = NULL, *aip;
  布尔类型 ret = 假;
  INT wres;

  hints.ai_family = AF_UNSPEC;
  hints.ai_socktype = SOCK_STREAM;
  /* The services contains "nfs" only as UDP service... sigh. */
  wres = GetAddrInfoW (servername, L"2049", &hints, &ai);
  如果 (wres)
    返回 假;
  循环 (aip = ai; !ret && aip; aip = aip->ai_next)
    {
      SOCKET sock = ::socket (aip->ai_family, aip->ai_socktype,
			      aip->ai_flags);
      如果 (sock != INVALID_SOCKET)
	{
	  __ms_u_long nonblocking = 1;
	  ::ioctlsocket (sock, WS_FIONBIO, &nonblocking);
	  wres = ::connect (sock, aip->ai_addr, aip->ai_addrlen);
	  如果 (wres == 0)
	    ret = 真;
	  否则 如果 (WSAGetLastError () == WSAEWOULDBLOCK)
	    {
	      WSAPOLLFD fds = { .fd = sock,
				.events = WS_POLLOUT };
	      wres = WSAPoll (&fds, 1, 1500L);
	      如果 (wres > 0 && fds.revents == WS_POLLOUT)
		ret = 真;
	    }
	  ::closesocket (sock);
	}
    }
  FreeAddrInfoW (ai);
  返回 ret;
}


/* Use only to enumerate the Network top level. */
静态 DWORD
网络驱动器WSD线程 (空 *arg)
{
  netdriveinf *ndi = (netdriveinf *) arg;
  DIR *dir = ndi->dir;
  IEnumShellItems *netitem_enum;
  IShellItem *netparent;
  HRESULT wres;

  ReleaseSemaphore (ndi->sem, 1, NULL);

  wres = CoInitialize (NULL);
  如果 (FAILED (wres))
    {
      ndi->err = 结果码转错误码 (wres);
      跳转 out;
    }

  wres = SHGetKnownFolderItem (FOLDERID_NetworkFolder, KF_FLAG_DEFAULT,
			       NULL, IID_PPV_ARGS (&netparent));
  如果 (FAILED (wres))
    {
      ndi->err = 结果码转错误码 (wres);
      跳转 out;
    }

  wres = netparent->BindToHandler (NULL, BHID_StorageEnum,
				   IID_PPV_ARGS (&netitem_enum));
  如果 (FAILED (wres))
    {
      ndi->err = 结果码转错误码 (wres);
      netparent->Release ();
      跳转 out;
    }

  netitem_enum->Reset ();
  /* Don't look at me!

     Network discovery is very unreliable and the list of machines
     returned is just fly-by-night, if the enumerator doesn't have
     enough time.  The fact that you see *most* (but not necessarily
     *all*) machines on the network in Windows Explorer is a result of
     the enumeration running in a loop.  You can observe this when
     rebooting a remote machine and it disappears and reappears in the
     Explorer Network list.

     However, this is no option for the command line. We need to be able
     to enumerate in a single go, since we can't just linger during
     readdir() and reset the enumeration multiple times until we have a
     supposedly full list.

     This makes the following Sleep necessary.  Sleeping ~3secs after
     Reset fills the enumeration with high probability with almost all
     available machines. */
  Sleep (3000L);

  做
    {
      IShellItem *netitem = NULL;
      LPWSTR item_name = NULL;

      wres = netitem_enum->Next (1, &netitem, NULL);
      如果 (wres == S_OK)
	{
	  如果 (netitem->GetDisplayName (SIGDN_PARENTRELATIVEPARSING,
					    &item_name) == S_OK)
	    {
	      /* Skip "\\" on server names and downcase */
	      DIR_cache.add (item_name + 2, 真);
	      CoTaskMemFree (item_name);
	    }
	  netitem->Release ();
	}
    }
  当 (wres == S_OK);

  netitem_enum->Release ();
  netparent->Release ();

  ndi->err = 0;

out:
  CoUninitialize ();
  ReleaseSemaphore (ndi->sem, 1, NULL);
  返回 0;
}

#define NO_PROVIDER_FOUND 1

静态 DWORD
WNet查找服务器 (宽字符 *srv_name, LPNETRESOURCEW nro, 布尔类型 start)
{
  DWORD wres, cnt, size;
  DWORD provider = NO_PROVIDER_FOUND;
  HANDLE dom;

  wres = WNetOpenEnumW (RESOURCE_GLOBALNET, RESOURCETYPE_DISK,
			RESOURCEUSAGE_CONTAINER, start ? NULL : nro, &dom);
  如果 (wres != NO_ERROR)
    返回 NO_PROVIDER_FOUND;
  当 ((wres = WNetEnumResourceW (dom, (cnt = 1, &cnt), nro,
				    (size = NT_MAX_PATH, &size))) == NO_ERROR)
    {
      NETINFOSTRUCT netinfo = { 0 };
      netinfo.cbStructure = 大小 netinfo;
      wres = WNetGetNetworkInformationW (nro->lpProvider, &netinfo);
      如果 (wres != NO_ERROR)
	继续;
      /* Do not even try to enumerate SMB servers!  It takes 10 seconds just to
         return with error 1208 ERROR_EXTENDED_ERROR, with extended error info
	 "The list of servers for this workgroup is not currently available". */
      如果 ((nro->dwDisplayType == RESOURCEDISPLAYTYPE_NETWORK
	   || nro->dwDisplayType == RESOURCEDISPLAYTYPE_DOMAIN)
	  && ((DWORD) netinfo.wNetType << 16) != WNNC_NET_SMB)
	provider = WNet查找服务器 (srv_name, nro, 假);
      否则 如果 (nro->dwDisplayType == RESOURCEDISPLAYTYPE_SERVER
	       && !wcscasecmp (srv_name, nro->lpRemoteName))
	provider = ((DWORD) netinfo.wNetType << 16);
      如果 (provider != NO_PROVIDER_FOUND)
	中断;
    }
  WNetCloseEnum (dom);
  返回 provider;
}

静态 DWORD
网络驱动器WNet线程 (空 *arg)
{
  netdriveinf *ndi = (netdriveinf *) arg;
  DIR *dir = ndi->dir;
  DWORD wres;

  DWORD connected_only = 假;
  size_t srv_len = 0;

  size_t entry_cache_size = DIR_cache.count ();
  WCHAR provider[256], *dummy = NULL;
  宽字符 srv_name[CYG_MAX_PATH];
  宽字符 *nfs_namebuf = NULL;
  NETRESOURCEW nri = { 0 };
  LPNETRESOURCEW nro;
  NETINFOSTRUCT netinfo;
  DWORD net_type = 0;
  HANDLE dom = NULL;
  DWORD cnt, size;
  tmp_pathbuf tp;

  ReleaseSemaphore (ndi->sem, 1, NULL);

  sys_mbstowcs (srv_name, CYG_MAX_PATH, dir->__d_dirname);
  srv_name[0] = L'\\';
  srv_name[1] = L'\\';
  nri.lpRemoteName = srv_name;
  nri.dwType = RESOURCETYPE_DISK;
  nro = (LPNETRESOURCEW) tp.c_get ();

  如果 (ndi->provider)
    {
      wres = WNetGetProviderNameW (ndi->provider, provider,
				   (size = 256, &size));
      如果 (wres != NO_ERROR)
	{
	  ndi->err = geterrno_from_win_error (wres);
	  跳转 out;
	}
      nri.lpProvider = provider;

    }
  wres = WNetGetResourceInformationW (&nri, nro,
				      (size = NT_MAX_PATH, &size), &dummy);
  如果 (wres != NO_ERROR)
    {
      /* WNetGetResourceInformationW fails for instance for WebDAV server
         names, even if we have connected resources on the server.  We don't
	 want a "No such file or directory" in this case, so try to find the
	 server by WNet enumerating from the top. */
      ndi->provider = WNet查找服务器 (srv_name, nro, 真);
      如果 (ndi->provider == NO_PROVIDER_FOUND)
	{
	  ndi->err = geterrno_from_win_error (wres);
	  跳转 out;
	}
    }

  如果 (ndi->provider)
    net_type = ndi->provider;
  否则
    {
      netinfo.cbStructure = 大小 netinfo;
      wres = WNetGetNetworkInformationW (nro->lpProvider, &netinfo);
      如果 (wres == NO_ERROR)
	net_type = ((DWORD) netinfo.wNetType << 16);
    }

  /* More heuristics... */
  开关 (net_type)
    {
    情况 0:
    情况 NO_PROVIDER_FOUND:
      /* Nothing to enumerate. */
      跳转 out;
    情况 WNNC_NET_MS_NFS:
      /* If ndi->provider is 0 and the machine name contains dots, we already
	 handled NFS.  However, if the machine supports both, NFS and SMB,
	 sometimes WNetGetNetworkInformationW returns the NFS provider,
	 sometimes the SMB provider.  So if we get the NFS provider again
	 here, enforce the SMB provider. */
      如果 (ndi->provider == 0)
	{
	  ndi->err = RETRY_SMB;
	  跳转 out;
	}
      /* Check on port 2049 if the server is replying.  Otherwise the
         timeout on WNetOpenEnumW is excessive! */
      如果 (!服务器运行NFS (srv_name + 2))
	{
	  ndi->err = ENOENT;
	  跳转 out;
	}
      /* We need a temporary buffer for the multibyte to widechar conversion
	 only required for NFS shares. */
      如果 (!nfs_namebuf)
	nfs_namebuf = tp.w_get ();
      中断;
    情况 WNNC_NET_DAV:
      /* WebDAV enumeration isn't supported, by the provider, but we can
         find the connected shares of the server by enumerating all connected
	 disk resources. */
      connected_only = 真;
      srv_len = wcslen (srv_name);
      中断;
    情况 WNNC_NET_RDR2SAMPLE:
      /* Lots of OSS drivers uses this provider.  No idea yet, what
         to do with them. */
      fallthrough;
    默认:
      中断;
    }

  如果 (connected_only)
    wres = WNetOpenEnumW (RESOURCE_CONNECTED, RESOURCETYPE_DISK, 0, NULL, &dom);
  否则
    wres = WNetOpenEnumW (RESOURCE_GLOBALNET, RESOURCETYPE_DISK,
			  RESOURCEUSAGE_ALL, nro, &dom);
  如果 (wres != NO_ERROR)
    {
      ndi->err = geterrno_from_win_error (wres);
      跳转 out;
    }

  当 ((wres = WNetEnumResourceW (dom, (cnt = 1, &cnt), nro,
				    (size = NT_MAX_PATH, &size))) == NO_ERROR)
    {
      size_t cache_idx;

      /* Skip unrelated entries in connection list. */
      如果 (connected_only)
	{
	  如果 (wcsncasecmp (srv_name, nro->lpRemoteName, srv_len)
	      || wcslen (nro->lpRemoteName) <= srv_len
	      || nro->lpRemoteName[srv_len] != L'\\')
	    继续;
	}

      /* Skip server name and trailing backslash */
      宽字符 *name = nro->lpRemoteName + 2;
      name = wcschr (name, L'\\');
      如果 (!name)
	继续;
      ++name;

      如果 (net_type == WNNC_NET_MS_NFS)
	{
	  /* With MS NFS, the bytes of the share name on the remote side
	     are simply dropped into a WCHAR buffer without conversion to
	     Unicode.  So convert from "multibyte embedded in widechar" to
	     real multibyte and then convert back to widechar here.

	     Quirky: This conversion is already performed for files on an
	     MS NFS filesystem when calling NtQueryDirectoryFile, but it's
	     not performed on the strings returned by WNetEnumResourceW. */
	  字符 mbname[wcslen (name) + 1];
	  字符 *mb = mbname;
	  当 ((*mb++ = *name++))
	    ;

	  name = nfs_namebuf;
	  MultiByteToWideChar (CP_ACP, 0, mbname, -1, name, NT_MAX_PATH);
	}
      /* Some providers have deep links so convert embedded '\\' to '/' here */
      循环 (宽字符 *bs = name; (bs = wcschr (bs, L'\\')); *bs++ = L'/')
	;
      /* If we already collected shares, drop duplicates. */
      循环 (cache_idx = 0; cache_idx < entry_cache_size; ++ cache_idx)
	如果 (!wcscmp (name, DIR_cache[cache_idx]))	// wcscasecmp?
	  中断;
      如果 (cache_idx >= entry_cache_size)
	DIR_cache.add (name);
    }
out:
  如果 (dom)
    WNetCloseEnum (dom);
  ReleaseSemaphore (ndi->sem, 1, NULL);
  返回 0;
}

静态 DWORD
创建线程并等待 (DIR *dir)
{
  netdriveinf ndi = { dir, 0, 0, NULL };
  WCHAR provider[256];
  cygthread *thr;
  DWORD size;

  /* For the Network root, fetch WSD info. */
  如果 (strlen (dir->__d_dirname) == 2)
    {
      ndi.provider = WNNC_NET_SMB;
      ndi.sem = CreateSemaphore (&sec_none_nih, 0, 2, NULL);
      thr = 新建 cygthread (网络驱动器WSD线程, &ndi, "netdrive_wsd");
      如果 (thr->detach (ndi.sem))
	ndi.err = EINTR;
      CloseHandle (ndi.sem);
      /* Add wsl$ if Plan 9 is installed */
      如果 (WNetGetProviderNameW (WNNC_NET_9P, provider, (size = 256, &size))
	  == NO_ERROR)
	DIR_cache.add (__CONCAT(L,PLAN9_DIR));
      跳转 out;
    }

  /* For shares, use WNet functions. */

  /* Try NFS first, if the name contains a dot (i. e., supposedly is a FQDN
     as used in NFS server enumeration) but no at-sign. */
  如果 (strchr (dir->__d_dirname, '.') && !strchr (dir->__d_dirname + 2, '@')
      && WNetGetProviderNameW (WNNC_NET_MS_NFS, provider, (size = 256, &size))
	 == NO_ERROR)
    {
      ndi.provider = WNNC_NET_MS_NFS;
      ndi.sem = CreateSemaphore (&sec_none_nih, 0, 2, NULL);
      thr = 新建 cygthread (网络驱动器WNet线程, &ndi, "netdrive_nfs");
      如果 (thr->detach (ndi.sem))
	ndi.err = EINTR;
      CloseHandle (ndi.sem);

      如果 (ndi.err == EINTR)
	跳转 out;

    }

  ndi.sem = CreateSemaphore (&sec_none_nih, 0, 2, NULL);
  ndi.provider = 0;
  thr = 新建 cygthread (网络驱动器WNet线程, &ndi, "netdrive_wnet");
  如果 (thr->detach (ndi.sem))
    ndi.err = EINTR;
  CloseHandle (ndi.sem);

  如果 (ndi.err == RETRY_SMB)
    {
      ndi.sem = CreateSemaphore (&sec_none_nih, 0, 2, NULL);
      ndi.provider = WNNC_NET_SMB;
      thr = 新建 cygthread (网络驱动器WNet线程, &ndi, "netdrive_smb");
      如果 (thr->detach (ndi.sem))
	ndi.err = EINTR;
      CloseHandle (ndi.sem);
    }

out:
  返回 DIR_cache.count() > 0 ? 0 : ndi.err;
}

virtual_ftype_t
fhandler_netdrive::exists ()
{
  如果 (strlen (get_name ()) == 2)
    返回 virt_rootdir;

  宽字符 name[CYG_MAX_PATH], *dav_at;
  结构体 addrinfoW *ai;
  INT ret;
  DWORD protocol = 0;

  /* Handle "tsclient" (Microsoft Terminal Services) and
     "wsl$" (Plan 9 Network Provider) explicitely.
     Both obviously don't resolve with GetAddrInfoW. */
  如果 (!strcmp (get_name () + 2, TERMSRV_DIR))
    protocol = WNNC_NET_TERMSRV;
  否则 如果 (!strcmp (get_name () + 2, PLAN9_DIR))
    protocol = WNNC_NET_9P;
  如果 (protocol)
    {
      WCHAR provider[256];
      DWORD size = 256;

      如果 (WNetGetProviderNameW (protocol, provider, &size) == NO_ERROR)
	返回 virt_directory;
      返回 virt_none;
    }
  /* Hopefully we are allowed to assume an IP network with existing name
     resolution these days.  Therefore, just try to resolve the name
     into IP addresses.  This may take up to about 3 secs if the name
     doesn't exist, or about 8 secs if DNS is unavailable. */
  sys_mbstowcs (name, CYG_MAX_PATH, get_name ());
  /* Webdav URLs contain a @ after the hostname, followed by stuff.
     Drop @ for GetAddrInfoW to succeed. */
  如果 ((dav_at = wcschr (name, L'@')) != NULL)
    *dav_at = L'\0';

  ret = GetAddrInfoW (name + 2, NULL, NULL, &ai);
  如果 (ret)
    {
      debug_printf ("GetAddrInfoW(%W) returned %d", name + 2, ret);
      返回 virt_none;
    }

  FreeAddrInfoW (ai);
  返回 virt_directory;
}

fhandler_netdrive::fhandler_netdrive ():
  fhandler_virtual ()
{
}

整数
fhandler_netdrive::fstat (结构体 stat *buf)
{
  常量 字符 *path = get_name ();
  debug_printf ("fstat (%s)", path);

  fhandler_base::fstat (buf);

  buf->st_mode = S_IFDIR | STD_RBITS | STD_XBITS;
  buf->st_ino = get_ino ();

  返回 0;
}

DIR *
fhandler_netdrive::opendir (整数 fd)
{
  DIR *dir;
  整数 ret;

  dir = fhandler_virtual::opendir (fd);
  dir->__handle = (字符 *) 新建 dir_cache ();
  如果 (dir && (ret = 创建线程并等待 (dir)))
    {
      free (dir->__d_dirname);
      free (dir->__d_dirent);
      free (dir);
      dir = NULL;
      set_errno (ret);
      syscall_printf ("%p = opendir (%s)", dir, get_name ());
    }
  返回 dir;
}

整数
fhandler_netdrive::readdir (DIR *dir, dirent *de)
{
  整数 ret;

  如果 (!DIR_cache[dir->__d_position])
    {
      ret = ENMFILE;
      跳转 out;
    }

  sys_wcstombs (de->d_name, 大小 de->d_name, DIR_cache[dir->__d_position]);
  如果 (strlen (dir->__d_dirname) == 2)
    de->d_ino = hash_path_name (get_ino (), de->d_name);
  否则
    {
      字符 full[2 * CYG_MAX_PATH];
      字符 *s;

      s = stpcpy (full, dir->__d_dirname);
      *s++ = '/';
      stpcpy (s, de->d_name);
      de->d_ino = readdir_get_ino (full, 假);
    }
  dir->__d_position++;
  de->d_type = DT_DIR;
  ret = 0;

out:
  syscall_printf ("%d = readdir(%p, %p)", ret, dir, de);
  返回 ret;
}

空
fhandler_netdrive::seekdir (DIR *dir, 长整型 pos)
{
  ::rewinddir (dir);
  如果 (pos < 0)
    返回;
  当 (dir->__d_position < pos)
    如果 (readdir (dir, dir->__d_dirent))
      中断;
}

空
fhandler_netdrive::rewinddir (DIR *dir)
{
  dir->__d_position = 0;
}

整数
fhandler_netdrive::closedir (DIR *dir)
{
  如果 (dir->__handle != INVALID_HANDLE_VALUE)
    删除 &DIR_cache;
  返回 fhandler_virtual::closedir (dir);
}

整数
fhandler_netdrive::open (整数 flags, mode_t mode)
{
  如果 ((flags & (O_CREAT | O_EXCL)) == (O_CREAT | O_EXCL))
    {
      set_errno (EEXIST);
      返回 0;
    }
  如果 (flags & O_WRONLY)
    {
      set_errno (EISDIR);
      返回 0;
    }
  /* Open a fake handle to \\Device\\Null */
  返回 open_null (flags);
}

整数
fhandler_netdrive::close (整数 flag)
{
  /* Skip fhandler_virtual::close, which is a no-op. */
  返回 fhandler_base::close ();
}
