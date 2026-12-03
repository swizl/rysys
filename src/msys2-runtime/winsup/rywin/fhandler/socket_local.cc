/* fhandler_socket_local.cc.

   See fhandler.h for a description of the fhandler classes.

   This file is part of Cygwin.

   This software is a copyrighted work licensed under the terms of the
   Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
   details. */

#define  __INSIDE_CYGWIN_NET__
#define USE_SYS_TYPES_FD_SET

#include "winsup.h"
/* 2014-04-24: Current Mingw headers define sockaddr_in6 using u_long (8 byte)
   because a redefinition for LP64 systems is missing.  This leads to a wrong
   definition and size of sockaddr_in6 when building with winsock headers.
   This definition is also required to use the right u_long type in subsequent
   function calls. */
#undef u_long
#define u_long __ms_u_long
#include "ntsecapi.h"
#include <w32api/ws2tcpip.h>
/* 2025-06-09: win32api headers v13 now define a cmsghdr type which clashes with
   our socket.h. Arrange not to see it here. */
#undef cmsghdr
#define cmsghdr __ms_cmsghdr
#include <w32api/mswsock.h>
#undef cmsghdr
#include <unistd.h>
#include <asm/byteorder.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/param.h>
#include <sys/statvfs.h>
#include <rywin/acl.h>
#include "cygerrno.h"
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#include "wininfo.h"
#include "ntdll.h"

外部 "C" {
  整数 sscanf (常量 字符 *, 常量 字符 *, ...);
} /* End of "C" section */

#define ASYNC_MASK (FD_READ|FD_WRITE|FD_OOB|FD_ACCEPT|FD_CONNECT)
#define EVENT_MASK (FD_READ|FD_WRITE|FD_OOB|FD_ACCEPT|FD_CONNECT|FD_CLOSE)

#define LOCK_EVENTS	\
  if (wsock_mtx && \
      WaitForSingleObject (wsock_mtx, INFINITE) != WAIT_FAILED) \
    {

#define UNLOCK_EVENTS \
      ReleaseMutex (wsock_mtx); \
    }

静态 内联 mode_t
调整套接字文件模式 (mode_t mode)
{
  /* Kludge: Don't allow to remove read bit on socket files for
     user/group/other, if the accompanying write bit is set.  It would
     be nice to have exact permissions on a socket file, but it's
     necessary that somebody able to access the socket can always read
     the contents of the socket file to avoid spurious "permission
     denied" messages. */
  返回 mode | ((mode & (S_IWUSR | S_IWGRP | S_IWOTH)) << 1);
}

/* cygwin internal: map sockaddr into internet domain address */
整数
get_inet_addr_local (常量 结构体 sockaddr *in, 整数 inlen,
	       结构体 sockaddr_storage *out, 整数 *outlen,
	       整数 *type = NULL, 整数 *secret = NULL)
{
  整数 secret_buf [4];
  整数* secret_ptr = (secret ? : secret_buf);

  /* Check for abstract socket. These are generated for AF_LOCAL datagram
     sockets in recv_internal, to allow a datagram server to use sendto
     after recvfrom. */
  如果 (inlen >= (整数) 大小 (in->sa_family) + 7
      && in->sa_data[0] == '\0' && in->sa_data[1] == 'd'
      && in->sa_data[6] == '\0')
    {
      结构体 sockaddr_in addr;
      addr.sin_family = AF_INET;
      sscanf (in->sa_data + 2, "%04hx", &addr.sin_port);
      addr.sin_addr.s_addr = htonl (INADDR_LOOPBACK);
      *outlen = 大小 addr;
      memcpy (out, &addr, *outlen);
      如果 (type)
	*type = SOCK_DGRAM;
      返回 0;
    }

  path_conv pc (in->sa_data, PC_SYM_FOLLOW);
  如果 (pc.error)
    {
      set_errno (pc.error);
      返回 SOCKET_ERROR;
    }
  如果 (!pc.exists ())
    {
      set_errno (ENOENT);
      返回 SOCKET_ERROR;
    }
  /* Do NOT test for the file being a socket file here.  The socket file
     creation is not an atomic operation, so there is a chance that socket
     files which are just in the process of being created are recognized
     as non-socket files.  To work around this problem we now create the
     file with all sharing disabled.  If the below NtOpenFile fails
     with STATUS_SHARING_VIOLATION we know that the file already exists,
     but the creating process isn't finished yet.  So we yield and try
     again, until we can either open the file successfully, or some error
     other than STATUS_SHARING_VIOLATION occurs.
     Since we now don't know if the file is actually a socket file, we
     perform this check here explicitely. */
  NTSTATUS status;
  HANDLE fh;
  OBJECT_ATTRIBUTES attr;
  IO_STATUS_BLOCK io;

  pc.get_object_attr (attr, sec_none_nih);
  做
    {
      status = NtOpenFile (&fh, GENERIC_READ | SYNCHRONIZE, &attr, &io,
			   FILE_SHARE_VALID_FLAGS,
			   FILE_SYNCHRONOUS_IO_NONALERT
			   | FILE_OPEN_FOR_BACKUP_INTENT
			   | FILE_NON_DIRECTORY_FILE);
      如果 (status == STATUS_SHARING_VIOLATION)
	{
	  /* While we hope that the sharing violation is only temporary, we
	     also could easily get stuck here, waiting for a file in use by
	     some greedy Win32 application.  Therefore we should never wait
	     endlessly without checking for signals and thread cancel event. */
	  pthread_testcancel ();
	  如果 (cygwait (NULL, cw_nowait, cw_sig_eintr) == WAIT_SIGNALED
	      && !_my_tls.call_signal_handler ())
	    {
	      set_errno (EINTR);
	      返回 SOCKET_ERROR;
	    }
	  yield ();
	}
      否则 如果 (!NT_SUCCESS (status))
	{
	  __seterrno_from_nt_status (status);
	  返回 SOCKET_ERROR;
	}
    }
  当 (status == STATUS_SHARING_VIOLATION);
  /* Now test for the SYSTEM bit. */
  FILE_BASIC_INFORMATION fbi;
  status = NtQueryInformationFile (fh, &io, &fbi, 大小 fbi,
				   FileBasicInformation);
  如果 (!NT_SUCCESS (status))
    {
      __seterrno_from_nt_status (status);
      返回 SOCKET_ERROR;
    }
  如果 (!(fbi.FileAttributes & FILE_ATTRIBUTE_SYSTEM))
    {
      NtClose (fh);
      set_errno (EBADF);
      返回 SOCKET_ERROR;
    }
  /* Eventually check the content and fetch the required information. */
  字符 buf[128];
  memset (buf, 0, 大小 buf);
  status = NtReadFile (fh, NULL, NULL, NULL, &io, buf, 128, NULL, NULL);
  NtClose (fh);
  如果 (NT_SUCCESS (status))
    {
      结构体 sockaddr_in sin;
      字符 ctype;
      sin.sin_family = AF_INET;
      如果 (strncmp (buf, SOCKET_COOKIE, strlen (SOCKET_COOKIE)))
	{
	  set_errno (EBADF);
	  返回 SOCKET_ERROR;
	}
      sscanf (buf + strlen (SOCKET_COOKIE), "%hu %c %08x-%08x-%08x-%08x",
	      &sin.sin_port,
	      &ctype,
	      secret_ptr, secret_ptr + 1, secret_ptr + 2, secret_ptr + 3);
      sin.sin_port = htons (sin.sin_port);
      sin.sin_addr.s_addr = htonl (INADDR_LOOPBACK);
      memcpy (out, &sin, 大小 sin);
      *outlen = 大小 sin;
      如果 (type)
	*type = (ctype == 's' ? SOCK_STREAM :
		 ctype == 'd' ? SOCK_DGRAM
			      : 0);
      返回 0;
    }
  __seterrno_from_nt_status (status);
  返回 SOCKET_ERROR;
}

/* There's no DLL which exports the symbol WSARecvMsg.  One has to call
   WSAIoctl as below to fetch the function pointer.  Why on earth did the
   MS developers decide not to export a normal symbol for these extension
   functions? */
内联 整数
get_ext_funcptr (SOCKET sock, 空 *funcptr)
{
  DWORD bret;
  常量 GUID guid = WSAID_WSARECVMSG;
  返回 WSAIoctl (sock, SIO_GET_EXTENSION_FUNCTION_POINTER,
		   (空 *) &guid, 大小 (GUID), funcptr, 大小 (空 *),
		   &bret, NULL, NULL);
}

fhandler_socket_local::fhandler_socket_local () :
  fhandler_socket_wsock (),
  sun_path (NULL),
  peer_sun_path (NULL),
  status ()
{
}

fhandler_socket_local::~fhandler_socket_local ()
{
  如果 (sun_path)
    cfree (sun_path);
  如果 (peer_sun_path)
    cfree (peer_sun_path);
}

整数
fhandler_socket_local::socket (整数 af, 整数 type, 整数 protocol, 整数 flags)
{
  SOCKET sock;
  整数 ret;

  如果 (type != SOCK_STREAM && type != SOCK_DGRAM)
    {
      set_errno (EINVAL);
      返回 -1;
    }
  如果 (protocol != 0)
    {
      set_errno (EPROTONOSUPPORT);
      返回 -1;
    }
  sock = ::socket (AF_INET, type, protocol);
  如果 (sock == INVALID_SOCKET)
    {
      set_winsock_errno ();
      返回 -1;
    }
  ret = set_socket_handle (sock, af, type, flags);
  如果 (ret < 0)
    ::closesocket (sock);
  返回 ret;
}

整数
fhandler_socket_local::socketpair (整数 af, 整数 type, 整数 protocol, 整数 flags,
				   fhandler_socket *_fh_out)
{
  SOCKET insock = INVALID_SOCKET;
  SOCKET outsock = INVALID_SOCKET;
  SOCKET sock = INVALID_SOCKET;
  结构体 sockaddr_in sock_in, sock_out;
  整数 len;
  fhandler_socket_local *fh_out = 重新解释转换<fhandler_socket_local *>
				  (_fh_out);

  如果 (type != SOCK_STREAM && type != SOCK_DGRAM)
        {
          set_errno (EINVAL);
          返回 -1;
        }
  如果 (protocol != 0)
    {
      set_errno (EPROTONOSUPPORT);
      返回 -1;
    }
  /* create listening socket */
  sock = ::socket (AF_INET, type, 0);
  如果 (sock == INVALID_SOCKET)
    {
      set_winsock_errno ();
      跳转 err;
    }
  /* bind to unused port */
  sock_in.sin_family = AF_INET;
  sock_in.sin_port = 0;
  sock_in.sin_addr.s_addr = htonl (INADDR_LOOPBACK);
  如果 (::bind (sock, (结构体 sockaddr *) &sock_in, 大小 (sock_in)) < 0)
    {
      set_winsock_errno ();
      跳转 err;
    }
  /* fetch socket name */
  len = 大小 (sock_in);
  如果 (::getsockname (sock, (结构体 sockaddr *) &sock_in, &len) < 0)
    {
      set_winsock_errno ();
      跳转 err;
    }
  /* on stream sockets, create listener */
  如果 (type == SOCK_STREAM && ::listen (sock, 2) < 0)
    {
      set_winsock_errno ();
      跳转 err;
    }
  /* create connecting socket */
  outsock = ::socket (AF_INET, type, 0);
  如果 (outsock == INVALID_SOCKET)
    {
      set_winsock_errno ();
      跳转 err;
    }
  /* on datagram sockets, bind connecting socket */
  如果 (type == SOCK_DGRAM)
    {
      sock_out.sin_family = AF_INET;
      sock_out.sin_port = 0;
      sock_out.sin_addr.s_addr = htonl (INADDR_LOOPBACK);
      如果 (::bind (outsock, (结构体 sockaddr *) &sock_out,
		  大小 (sock_out)) < 0)
	{
	  set_winsock_errno ();
	  跳转 err;
	}
      /* ...and fetch name */
      len = 大小 (sock_out);
      如果 (::getsockname (outsock, (结构体 sockaddr *) &sock_out, &len) < 0)
	{
	  set_winsock_errno ();
	  跳转 err;
	}
    }
  sock_in.sin_addr.s_addr = htonl (INADDR_LOOPBACK);
  如果 (type == SOCK_DGRAM)
    sock_out.sin_addr.s_addr = htonl (INADDR_LOOPBACK);
  /* connect */
  如果 (::connect (outsock, (结构体 sockaddr *) &sock_in, 大小 (sock_in)) < 0)
    {
      set_winsock_errno ();
      跳转 err;
    }
  如果 (type == SOCK_STREAM)
    {
      /* on stream sockets, accept connection and close listener */
      len = 大小 (sock_in);
      insock = ::accept (sock, (结构体 sockaddr *) &sock_in, &len);
      如果 (insock == INVALID_SOCKET)
	{
	  set_winsock_errno ();
	  跳转 err;
	}
      ::closesocket (sock);
    }
  否则
    {
      /* on datagram sockets, connect vice versa */
      如果 (::connect (sock, (结构体 sockaddr *) &sock_out,
		   大小 (sock_out)) < 0)
	{
	  set_winsock_errno ();
	  跳转 err;
	}
      insock = sock;
    }
  sock = INVALID_SOCKET;

  /* postprocessing */
  connect_state (connected);
  fh_out->connect_state (connected);
  如果 (af == AF_LOCAL && type == SOCK_STREAM)
    {
      af_local_set_sockpair_cred ();
      fh_out->af_local_set_sockpair_cred ();
    }
  如果 (set_socket_handle (insock, af, type, flags) < 0
      || fh_out->set_socket_handle (outsock, af, type, flags) < 0)
    跳转 err;

  返回 0;

err:
  如果 (sock != INVALID_SOCKET)
    ::closesocket (sock);
  如果 (insock != INVALID_SOCKET)
    ::closesocket (insock);
  如果 (outsock != INVALID_SOCKET)
    ::closesocket (outsock);
  返回 -1;
}

空
fhandler_socket_local::af_local_set_sockpair_cred ()
{
  sec_pid = sec_peer_pid = getpid ();
  sec_uid = sec_peer_uid = geteuid ();
  sec_gid = sec_peer_gid = getegid ();
}

空
fhandler_socket_local::af_local_setblocking (布尔类型 &async, 布尔类型 &nonblocking)
{
  async = async_io ();
  nonblocking = is_nonblocking ();
  如果 (async)
    {
      WSAAsyncSelect (get_socket (), winmsg, 0, 0);
      WSAEventSelect (get_socket (), wsock_evt, EVENT_MASK);
    }
  set_nonblocking (假);
  async_io (假);
}

空
fhandler_socket_local::af_local_unsetblocking (布尔类型 async, 布尔类型 nonblocking)
{
  如果 (nonblocking)
    set_nonblocking (真);
  如果 (async)
    {
      WSAAsyncSelect (get_socket (), winmsg, WM_ASYNCIO, ASYNC_MASK);
      async_io (真);
    }
}

布尔类型
fhandler_socket_local::af_local_recv_secret ()
{
  整数 out[4] = { 0, 0, 0, 0 };
  整数 rest = 大小 out;
  字符 *ptr = (字符 *) out;
  当 (rest > 0)
    {
      整数 ret = recvfrom (ptr, rest, 0, NULL, NULL);
      如果 (ret <= 0)
	中断;
      rest -= ret;
      ptr += ret;
    }
  如果 (rest == 0)
    {
      debug_printf ("Received af_local secret: %08x-%08x-%08x-%08x",
		    out[0], out[1], out[2], out[3]);
      如果 (out[0] != connect_secret[0] || out[1] != connect_secret[1]
	  || out[2] != connect_secret[2] || out[3] != connect_secret[3])
	{
	  debug_printf ("Receiving af_local secret mismatch");
	  返回 假;
	}
    }
  否则
    debug_printf ("Receiving af_local secret failed");
  返回 rest == 0;
}

布尔类型
fhandler_socket_local::af_local_send_secret ()
{
  整数 rest = 大小 connect_secret;
  字符 *ptr = (字符 *) connect_secret;
  当 (rest > 0)
    {
      整数 ret = sendto (ptr, rest, 0, NULL, 0);
      如果 (ret <= 0)
	中断;
      rest -= ret;
      ptr += ret;
    }
  debug_printf ("Sending af_local secret %s", rest == 0 ? "succeeded"
							: "failed");
  返回 rest == 0;
}

布尔类型
fhandler_socket_local::af_local_recv_cred ()
{
  结构体 ucred out = { (pid_t) 0, (uid_t) -1, (gid_t) -1 };
  整数 rest = 大小 out;
  字符 *ptr = (字符 *) &out;
  当 (rest > 0)
    {
      整数 ret = recvfrom (ptr, rest, 0, NULL, NULL);
      如果 (ret <= 0)
	中断;
      rest -= ret;
      ptr += ret;
    }
  如果 (rest == 0)
    {
      debug_printf ("Received eid credentials: pid: %d, uid: %d, gid: %d",
		    out.pid, out.uid, out.gid);
      sec_peer_pid = out.pid;
      sec_peer_uid = out.uid;
      sec_peer_gid = out.gid;
    }
  否则
    debug_printf ("Receiving eid credentials failed");
  返回 rest == 0;
}

布尔类型
fhandler_socket_local::af_local_send_cred ()
{
  结构体 ucred in = { sec_pid, sec_uid, sec_gid };
  整数 rest = 大小 in;
  字符 *ptr = (字符 *) &in;
  当 (rest > 0)
    {
      整数 ret = sendto (ptr, rest, 0, NULL, 0);
      如果 (ret <= 0)
	中断;
      rest -= ret;
      ptr += ret;
    }
  如果 (rest == 0)
    debug_printf ("Sending eid credentials succeeded");
  否则
    debug_printf ("Sending eid credentials failed");
  返回 rest == 0;
}

整数
fhandler_socket_local::af_local_connect ()
{
  布尔类型 orig_async_io, orig_is_nonblocking;

  如果 (get_socket_type () != SOCK_STREAM)
    返回 0;

  debug_printf ("af_local_connect called, no_getpeereid=%d", no_getpeereid ());
  如果 (no_getpeereid ())
    返回 0;

  af_local_setblocking (orig_async_io, orig_is_nonblocking);
  如果 (!af_local_send_secret () || !af_local_recv_secret ()
      || !af_local_send_cred () || !af_local_recv_cred ())
    {
      debug_printf ("accept from unauthorized server");
      ::shutdown (get_socket (), SD_BOTH);
      WSASetLastError (WSAECONNREFUSED);
      返回 -1;
    }
  af_local_unsetblocking (orig_async_io, orig_is_nonblocking);
  返回 0;
}

整数
fhandler_socket_local::af_local_accept ()
{
  布尔类型 orig_async_io, orig_is_nonblocking;

  debug_printf ("af_local_accept called, no_getpeereid=%d", no_getpeereid ());
  如果 (no_getpeereid ())
    返回 0;

  af_local_setblocking (orig_async_io, orig_is_nonblocking);
  如果 (!af_local_recv_secret () || !af_local_send_secret ()
      || !af_local_recv_cred () || !af_local_send_cred ())
    {
      debug_printf ("connect from unauthorized client");
      ::shutdown (get_socket (), SD_BOTH);
      ::closesocket (get_socket ());
      WSASetLastError (WSAECONNABORTED);
      返回 -1;
    }
  af_local_unsetblocking (orig_async_io, orig_is_nonblocking);
  返回 0;
}

整数
fhandler_socket_local::af_local_set_no_getpeereid ()
{
  如果 (get_addr_family () != AF_LOCAL || get_socket_type () != SOCK_STREAM)
    {
      set_errno (EINVAL);
      返回 -1;
    }
  如果 (connect_state () != unconnected)
    {
      set_errno (EALREADY);
      返回 -1;
    }

  debug_printf ("no_getpeereid set");
  no_getpeereid (真);
  返回 0;
}

空
fhandler_socket_local::af_local_set_cred ()
{
  sec_pid = getpid ();
  sec_uid = geteuid ();
  sec_gid = getegid ();
  sec_peer_pid = (pid_t) 0;
  sec_peer_uid = (uid_t) -1;
  sec_peer_gid = (gid_t) -1;
}

空
fhandler_socket_local::af_local_copy (fhandler_socket_local *sock)
{
  sock->connect_secret[0] = connect_secret[0];
  sock->connect_secret[1] = connect_secret[1];
  sock->connect_secret[2] = connect_secret[2];
  sock->connect_secret[3] = connect_secret[3];
  sock->sec_pid = sec_pid;
  sock->sec_uid = sec_uid;
  sock->sec_gid = sec_gid;
  sock->sec_peer_pid = sec_peer_pid;
  sock->sec_peer_uid = sec_peer_uid;
  sock->sec_peer_gid = sec_peer_gid;
  sock->no_getpeereid (no_getpeereid ());
}

空
fhandler_socket_local::af_local_set_secret (字符 *buf)
{
  如果 (!RtlGenRandom (connect_secret, 大小 (connect_secret)))
    bzero ((字符*) connect_secret, 大小 (connect_secret));
  __small_sprintf (buf, "%08x-%08x-%08x-%08x",
		   connect_secret [0], connect_secret [1],
		   connect_secret [2], connect_secret [3]);
}

整数
fhandler_socket_local::dup (fhandler_base *child, 整数 flags)
{
  如果 (get_flags () & O_PATH)
    /* We're viewing the socket as a disk file, but fhandler_base::dup
       suffices here. */
    返回 fhandler_base::dup (child, flags);

  fhandler_socket_local *fhs = (fhandler_socket_local *) child;
  fhs->set_sun_path (get_sun_path ());
  fhs->set_peer_sun_path (get_peer_sun_path ());
  返回 fhandler_socket_wsock::dup (child, flags);
}

整数
fhandler_socket_local::open (整数 flags, mode_t mode)
{
  /* We don't support opening sockets unless O_PATH is specified. */
  如果 (flags & O_PATH)
    返回 open_fs (flags, mode);

  set_errno (EOPNOTSUPP);
  返回 0;
}

整数
fhandler_socket_local::close (整数 flag)
{
  如果 (get_flags () & O_PATH)
    返回 fhandler_base::close ();
  否则
    返回 fhandler_socket_wsock::close ();
}

整数
fhandler_socket_local::fcntl (整数 cmd, intptr_t arg)
{
  如果 (get_flags () & O_PATH)
    /* We're viewing the socket as a disk file, but
       fhandler_base::fcntl suffices here. */
    返回 fhandler_base::fcntl (cmd, arg);
  否则
    返回 fhandler_socket_wsock::fcntl (cmd, arg);
}

整数
fhandler_socket_local::fstat (结构体 stat *buf)
{
  如果 (!dev ().isfs ())
    /* fstat called on a socket. */
    返回 fhandler_socket_wsock::fstat (buf);

  /* stat/lstat on a socket file or fstat on a socket opened w/ O_PATH. */
  整数 res = fhandler_base::fstat_fs (buf);
  如果 (!res)
    {
      buf->st_mode = (buf->st_mode & ~S_IFMT) | S_IFSOCK;
      buf->st_size = 0;
    }
  返回 res;
}

整数
fhandler_socket_local::fstatvfs (结构体 statvfs *sfs)
{
  如果 (!dev ().isfs ())
    /* fstatvfs called on a socket. */
    返回 fhandler_socket_wsock::fstatvfs (sfs);

  /* statvfs on a socket file or fstatvfs on a socket opened w/ O_PATH. */
  如果 (get_flags () & O_PATH)
    /* We already have a handle. */
    {
      HANDLE h = get_handle ();
      如果 (h)
	返回 fstatvfs_by_handle (h, sfs);
    }
  fhandler_disk_file fh (pc);
  fh.get_device () = FH_FS;
  返回 fh.fstatvfs (sfs);
}

整数
fhandler_socket_local::fchmod (mode_t newmode)
{
  如果 (!dev ().isfs ())
    /* fchmod called on a socket. */
    返回 fhandler_socket_wsock::fchmod (newmode);

  /* chmod on a socket file.  [We won't get here if fchmod is called
     on a socket opened w/ O_PATH.] */
  fhandler_disk_file fh (pc);
  fh.get_device () = FH_FS;
  返回 fh.fchmod (S_IFSOCK | 调整套接字文件模式 (newmode));
}

整数
fhandler_socket_local::fchown (uid_t uid, gid_t gid)
{
  如果 (!dev ().isfs ())
    /* fchown called on a socket. */
    返回 fhandler_socket_wsock::fchown (uid, gid);

  /* chown/lchown on a socket file.  [We won't get here if fchown is
     called on a socket opened w/ O_PATH.] */
  fhandler_disk_file fh (pc);
  返回 fh.fchown (uid, gid);
}

整数
fhandler_socket_local::facl (整数 cmd, 整数 nentries, aclent_t *aclbufp)
{
  如果 (!dev ().isfs ())
    /* facl called on a socket. */
    返回 fhandler_socket_wsock::facl (cmd, nentries, aclbufp);

  /* facl on a socket file.  [We won't get here if facl is called on a
     socket opened w/ O_PATH.] */
  fhandler_disk_file fh (pc);
  返回 fh.facl (cmd, nentries, aclbufp);
}

整数
fhandler_socket_local::link (常量 字符 *newpath)
{
  如果 (!dev ().isfs ())
    /* linkat w/ AT_EMPTY_PATH called on a socket not opened w/ O_PATH. */
    返回 fhandler_socket_wsock::link (newpath);
  /* link on a socket file or linkat w/ AT_EMPTY_PATH called on a
     socket opened w/ O_PATH. */
  fhandler_disk_file fh (pc);
  如果 (get_flags () & O_PATH)
    fh.set_handle (get_handle ());
  返回 fh.link (newpath);
}

整数
fhandler_socket_local::bind (常量 结构体 sockaddr *name, 整数 namelen)
{
  整数 res = -1;

#define un_addr ((struct sockaddr_un *) name)
  结构体 sockaddr_in sin;
  整数 len = namelen - offsetof (结构体 sockaddr_un, sun_path);

  /* Check that name is within bounds.  Don't check if the string is
     NUL-terminated, because there are projects out there which set
     namelen to a value which doesn't cover the trailing NUL. */
  如果 (len <= 1 || (len = strnlen (un_addr->sun_path, len)) > UNIX_PATH_MAX)
    {
      set_errno (len <= 1 ? (len == 1 ? ENOENT : EINVAL) : ENAMETOOLONG);
      返回 -1;
    }
  /* Copy over the sun_path string into a buffer big enough to add a
     trailing NUL. */
  字符 sun_path[len + 1];
  strncpy (sun_path, un_addr->sun_path, len);
  sun_path[len] = '\0';

  /* This isn't entirely foolproof, but we check first if the file exists
     so we can return with EADDRINUSE before having bound the socket.
     This allows an application to call bind again on the same socket using
     another filename.  If we bind first, the application will not be able
     to call bind successfully ever again. */
  path_conv pc (sun_path, PC_SYM_FOLLOW);
  如果 (pc.error)
    {
      set_errno (pc.error);
      返回 -1;
    }
  如果 (pc.exists ())
    {
      set_errno (EADDRINUSE);
      返回 -1;
    }

  sin.sin_family = AF_INET;
  sin.sin_port = 0;
  sin.sin_addr.s_addr = htonl (INADDR_LOOPBACK);
  如果 (::bind (get_socket (), (sockaddr *) &sin, len = 大小 sin))
    {
      syscall_printf ("AF_LOCAL: bind failed");
      set_winsock_errno ();
      返回 -1;
    }
  如果 (::getsockname (get_socket (), (sockaddr *) &sin, &len))
    {
      syscall_printf ("AF_LOCAL: getsockname failed");
      set_winsock_errno ();
      返回 -1;
    }

  sin.sin_port = ntohs (sin.sin_port);
  debug_printf ("AF_LOCAL: socket bound to port %u", sin.sin_port);

  mode_t mode = S_IRUSR | S_IWUSR | S_IRGRP | S_IWGRP | S_IROTH | S_IWOTH;
  DWORD fattr = FILE_ATTRIBUTE_SYSTEM;
  如果 (!pc.has_acls ()
      && !(mode & ~cygheap->umask & (S_IWUSR | S_IWGRP | S_IWOTH)))
    fattr |= FILE_ATTRIBUTE_READONLY;
  SECURITY_ATTRIBUTES sa = sec_none_nih;
  NTSTATUS status;
  HANDLE fh;
  OBJECT_ATTRIBUTES attr;
  IO_STATUS_BLOCK io;
  ULONG access = DELETE | FILE_GENERIC_WRITE;

  /* If the filesystem supports ACLs, we will overwrite the DACL after the
     call to NtCreateFile.  This requires a handle with READ_CONTROL and
     WRITE_DAC access, otherwise get_file_sd and set_file_sd both have to
     open the file again.
     FIXME: On remote NTFS shares open sometimes fails because even the
     creator of the file doesn't have the right to change the DACL.
     I don't know what setting that is or how to recognize such a share,
     so for now we don't request WRITE_DAC on remote drives. */
  如果 (pc.has_acls () && !pc.isremote ())
    access |= READ_CONTROL | WRITE_DAC | WRITE_OWNER;

  status = NtCreateFile (&fh, access, pc.get_object_attr (attr, sa), &io,
			 NULL, fattr, 0, FILE_CREATE,
			 FILE_NON_DIRECTORY_FILE
			 | FILE_SYNCHRONOUS_IO_NONALERT
			 | FILE_OPEN_FOR_BACKUP_INTENT,
			 NULL, 0);
  如果 (!NT_SUCCESS (status))
    {
      如果 (io.Information == FILE_EXISTS)
	set_errno (EADDRINUSE);
      否则
	__seterrno_from_nt_status (status);
    }
  否则
    {
      如果 (pc.has_acls ())
	set_created_file_access (fh, pc, mode);
      字符 buf[大小 (SOCKET_COOKIE) + 80];
      __small_sprintf (buf, "%s%u %c ", SOCKET_COOKIE, sin.sin_port,
		       get_socket_type () == SOCK_STREAM ? 's'
		       : get_socket_type () == SOCK_DGRAM ? 'd' : '-');
      af_local_set_secret (strchr (buf, '\0'));
      DWORD blen = strlen (buf) + 1;
      status = NtWriteFile (fh, NULL, NULL, NULL, &io, buf, blen, NULL, 0);
      如果 (!NT_SUCCESS (status))
	{
	  __seterrno_from_nt_status (status);
	  FILE_DISPOSITION_INFORMATION fdi = { TRUE };
	  status = NtSetInformationFile (fh, &io, &fdi, 大小 fdi,
					 FileDispositionInformation);
	  如果 (!NT_SUCCESS (status))
	    debug_printf ("Setting delete dispostion failed, status = %y",
			  status);
	}
      否则
	{
	  set_sun_path (sun_path);
	  res = 0;
	}
      NtClose (fh);
    }
#undef un_addr

  返回 res;
}

整数
fhandler_socket_local::connect (常量 结构体 sockaddr *name, 整数 namelen)
{
  结构体 sockaddr_storage sst;
  整数 type = 0;
  布尔类型 reset = (name->sa_family == AF_UNSPEC
		&& get_socket_type () == SOCK_DGRAM);

  如果 (reset)
    {
      如果 (connect_state () == unconnected)
	返回 0;
      /* To reset a connected DGRAM socket, call Winsock's connect
	 function with the address member of the sockaddr structure
	 filled with zeroes. */
      memset (&sst, 0, 大小 sst);
      sst.ss_family = get_addr_family ();
    }
  否则 如果 (get_inet_addr_local (name, namelen, &sst, &namelen, &type,
				connect_secret) == SOCKET_ERROR)
    返回 SOCKET_ERROR;

  如果 (get_socket_type () != type && !reset)
    {
      WSASetLastError (WSAEPROTOTYPE);
      set_winsock_errno ();
      返回 SOCKET_ERROR;
    }

  如果 (reset)
    set_peer_sun_path (NULL);
  否则
    set_peer_sun_path (name->sa_data);

  /* Don't move af_local_set_cred into af_local_connect which may be called
     via select, possibly running under another identity.  Call early here,
     because af_local_connect is called in wait_for_events. */
  如果 (get_socket_type () == SOCK_STREAM)
    af_local_set_cred ();

  /* Initialize connect state to "connect_pending".  In the SOCK_STREAM
     case, the state is ultimately set to "connected" or "connect_failed" in
     wait_for_events when the FD_CONNECT event occurs.  Note that the
     underlying OS sockets are always non-blocking in this case and a
     successfully initiated non-blocking Winsock connect always returns
     WSAEWOULDBLOCK.  Thus it's safe to rely on event handling.  For DGRAM
     sockets, however, connect can return immediately.

     Check for either unconnected or connect_failed since in both cases it's
     allowed to retry connecting the socket.  It's also ok (albeit ugly) to
     call connect to check if a previous non-blocking connect finished.

     Set connect_state before calling connect, otherwise a race condition with
     an already running select or poll might occur. */
  如果 (connect_state () == unconnected || connect_state () == connect_failed)
    connect_state (connect_pending);

  整数 res = ::connect (get_socket (), (结构体 sockaddr *) &sst, namelen);
  如果 (!res)
    {
      如果 (reset)
	connect_state (unconnected);
      否则
	connect_state (connected);
    }
  否则 如果 (!is_nonblocking ()
      && res == SOCKET_ERROR
      && WSAGetLastError () == WSAEWOULDBLOCK)
    res = wait_for_events (FD_CONNECT | FD_CLOSE, 0);

  如果 (res)
    {
      DWORD err = WSAGetLastError ();

      /* Some applications use the ugly technique to check if a non-blocking
         connect succeeded by calling connect again, until it returns EISCONN.
	 This circumvents the event handling and connect_state is never set.
	 Thus we check for this situation here. */
      如果 (err == WSAEISCONN)
	connect_state (connected);
      /* Winsock returns WSAEWOULDBLOCK if the non-blocking socket cannot be
         conected immediately.  Convert to POSIX/Linux compliant EINPROGRESS. */
      否则 如果 (is_nonblocking () && err == WSAEWOULDBLOCK)
	WSASetLastError (WSAEINPROGRESS);
      /* Winsock returns WSAEINVAL if the socket is already a listener.
	 Convert to POSIX/Linux compliant EISCONN. */
      否则 如果 (err == WSAEINVAL && connect_state () == listener)
	WSASetLastError (WSAEISCONN);
      /* Any other error except WSAEALREADY means the connect failed. */
      否则 如果 (connect_state () == connect_pending && err != WSAEALREADY)
	connect_state (connect_failed);
      set_winsock_errno ();
    }

  返回 res;
}

整数
fhandler_socket_local::listen (整数 backlog)
{
  整数 res = ::listen (get_socket (), backlog);
  如果 (res && WSAGetLastError () == WSAEINVAL)
    {
      /* It's perfectly valid to call listen on an unbound INET socket.
	 In this case the socket is automatically bound to an unused
	 port number, listening on all interfaces.  On WinSock, listen
	 fails with WSAEINVAL when it's called on an unbound socket.
	 So we have to bind manually here to have POSIX semantics. */
      如果 (get_addr_family () == AF_INET)
	{
	  结构体 sockaddr_in sin;
	  sin.sin_family = AF_INET;
	  sin.sin_port = 0;
	  sin.sin_addr.s_addr = INADDR_ANY;
	  如果 (!::bind (get_socket (), (结构体 sockaddr *) &sin, 大小 sin))
	    res = ::listen (get_socket (), backlog);
	}
      否则 如果 (get_addr_family () == AF_INET6)
	{
	  结构体 sockaddr_in6 sin6;
	  memset (&sin6, 0, 大小 sin6);
	  sin6.sin6_family = AF_INET6;
	  如果 (!::bind (get_socket (), (结构体 sockaddr *) &sin6, 大小 sin6))
	    res = ::listen (get_socket (), backlog);
	}
    }
  如果 (!res)
    {
      如果 (get_addr_family () == AF_LOCAL && get_socket_type () == SOCK_STREAM)
	af_local_set_cred ();
      connect_state (listener);	/* gets set to connected on accepted socket. */
    }
  否则
    set_winsock_errno ();
  返回 res;
}

整数
fhandler_socket_local::accept4 (结构体 sockaddr *peer, 整数 *len, 整数 flags)
{
  整数 ret = -1;
  /* Allows NULL peer and len parameters. */
  结构体 sockaddr_storage lpeer;
  整数 llen = 大小 (结构体 sockaddr_storage);

  /* Windows event handling does not check for the validity of the desired
     flags so we have to do it here. */
  如果 (connect_state () != listener)
    {
      WSASetLastError (WSAEINVAL);
      set_winsock_errno ();
      返回 -1;
    }

  SOCKET res = INVALID_SOCKET;
  当 (!(res = wait_for_events (FD_ACCEPT | FD_CLOSE, 0))
	 && (res = ::accept (get_socket (), (结构体 sockaddr *) &lpeer, &llen))
	    == INVALID_SOCKET
	 && WSAGetLastError () == WSAEWOULDBLOCK)
    ;
  如果 (res == INVALID_SOCKET)
    set_winsock_errno ();
  否则
    {
      cygheap_fdnew fd;

      如果 (fd >= 0)
	{
	  fhandler_socket_local *sock = (fhandler_socket_local *)
					build_fh_dev (dev ());
	  如果 (sock && sock->set_socket_handle (res, get_addr_family (),
					       get_socket_type (),
					       get_socket_flags ()) == 0)
	    {
	      sock->async_io (假); /* set_socket_handle disables async. */
	      sock->set_sun_path (get_sun_path ());
	      sock->set_peer_sun_path (get_peer_sun_path ());
	      如果 (get_socket_type () == SOCK_STREAM)
		{
		  /* Don't forget to copy credentials from accepting
		     socket to accepted socket and start transaction
		     on accepted socket! */
		  af_local_copy (sock);
		  ret = sock->af_local_accept ();
		  如果 (ret == -1)
		    {
		      删除 sock;
		      set_winsock_errno ();
		      返回 -1;
		    }
		}
	      /* No locking necessary at this point. */
	      sock->wsock_events->events = wsock_events->events | FD_WRITE;
	      sock->wsock_events->owner = wsock_events->owner;
	      sock->connect_state (connected);
	      fd = sock;
	      如果 (fd <= 2)
		set_std_handle (fd);
	      ret = fd;
	      如果 (peer)
		{
		  /* FIXME: Right now we have no way to determine the
		     bound socket name of the peer's socket.  For now
		     we just fake an unbound socket on the other side. */
		  静态 结构体 sockaddr_un un = { AF_LOCAL, "" };
		  memcpy (peer, &un, MIN (*len, (整数) 大小 (un.sun_family)));
		  *len = (整数) 大小 (un.sun_family);
		}
	    }
	  否则
	    删除 sock;
	}
      如果 (ret == -1)
	::closesocket (res);
    }
  返回 ret;
}

整数
fhandler_socket_local::getsockname (结构体 sockaddr *name, 整数 *namelen)
{
  结构体 sockaddr_un sun;

  sun.sun_family = AF_LOCAL;
  sun.sun_path[0] = '\0';
  如果 (get_sun_path ())
    strncat (sun.sun_path, get_sun_path (), UNIX_PATH_MAX - 1);
  memcpy (name, &sun, MIN (*namelen, (整数) SUN_LEN (&sun) + 1));
  *namelen = (整数) SUN_LEN (&sun) + (get_sun_path () ? 1 : 0);
  返回 0;
}

整数
fhandler_socket_local::getpeername (结构体 sockaddr *name, 整数 *namelen)
{
  /* Always use a local big enough buffer and truncate later as necessary
     per POSIX.  WinSock unfortunately only returns WSAEFAULT if the buffer
     is too small. */
  结构体 sockaddr_storage sock;
  整数 len = 大小 sock;
  整数 res = ::getpeername (get_socket (), (结构体 sockaddr *) &sock, &len);
  如果 (res)
    set_winsock_errno ();
  否则
    {
      结构体 sockaddr_un sun;
      memset (&sun, 0, 大小 sun);
      sun.sun_family = AF_LOCAL;
      sun.sun_path[0] = '\0';
      如果 (get_peer_sun_path ())
	strncat (sun.sun_path, get_peer_sun_path (), UNIX_PATH_MAX - 1);
      memcpy (name, &sun, MIN (*namelen, (整数) SUN_LEN (&sun) + 1));
      *namelen = (整数) SUN_LEN (&sun) + (get_peer_sun_path () ? 1 : 0);
    }
  返回 res;
}

ssize_t
fhandler_socket_local::recv_internal (LPWSAMSG wsamsg, 布尔类型 use_recvmsg)
{
  ssize_t res = 0;
  DWORD ret = 0, wret;
  整数 evt_mask = FD_READ;
  LPWSABUF &wsabuf = wsamsg->lpBuffers;
  ULONG &wsacnt = wsamsg->dwBufferCount;
  静态 NO_COPY LPFN_WSARECVMSG WSARecvMsg;
  整数 orig_namelen = wsamsg->namelen;

  /* CV 2014-10-26: Do not check for the connect_state at this point.  In
     certain scenarios there's no way to check the connect state reliably.
     Example (hexchat): Parent process creates socket, forks, child process
     calls connect, parent process calls read.  Even if the event handling
     allows to check for FD_CONNECT in the parent, there is always yet another
     scenario we can easily break. */

  DWORD wait_flags = wsamsg->dwFlags;
  布尔类型 waitall = !!(wait_flags & MSG_WAITALL);

  /* Out-of-band data not supported by AF_LOCAL */
  如果 (wsamsg->dwFlags & MSG_OOB)
    {
      set_errno (EOPNOTSUPP);
      返回 SOCKET_ERROR;
    }

  wsamsg->dwFlags &= (MSG_PEEK | MSG_DONTROUTE);
  如果 (use_recvmsg)
    {
      如果 (!WSARecvMsg
	  && get_ext_funcptr (get_socket (), &WSARecvMsg) == SOCKET_ERROR)
	{
	  如果 (wsamsg->Control.len > 0)
	    {
	      set_winsock_errno ();
	      返回 SOCKET_ERROR;
	    }
	  use_recvmsg = 假;
	}
      否则 /* Only MSG_PEEK is supported by WSARecvMsg. */
	wsamsg->dwFlags &= MSG_PEEK;
    }
  如果 (waitall)
    {
      如果 (get_socket_type () != SOCK_STREAM)
	{
	  WSASetLastError (WSAEOPNOTSUPP);
	  set_winsock_errno ();
	  返回 SOCKET_ERROR;
	}
      如果 (is_nonblocking () || (wsamsg->dwFlags & MSG_PEEK))
	waitall = 假;
    }

  /* Note: Don't call WSARecvFrom(MSG_PEEK) without actually having data
     waiting in the buffers, otherwise the event handling gets messed up
     for some reason. */
  当 (!(res = wait_for_events (evt_mask | FD_CLOSE, wait_flags))
	 || saw_shutdown_read ())
    {
      DWORD dwFlags = wsamsg->dwFlags;
      如果 (use_recvmsg)
	res = WSARecvMsg (get_socket (), wsamsg, &wret, NULL, NULL);
      /* This is working around a really weird problem in WinSock.

	 Assume you create a socket, fork the process (thus duplicating
	 the socket), connect the socket in the child, then call recv
	 on the original socket handle in the parent process.
	 In this scenario, calls to WinSock's recvfrom and WSARecvFrom
	 in the parent will fail with WSAEINVAL, regardless whether both
	 address parameters, name and namelen, are NULL or point to valid
	 storage.  However, calls to recv and WSARecv succeed as expected.
	 Per MSDN, WSAEINVAL in the context of recv means  "The socket has not
	 been bound".  It is as if the recvfrom functions test if the socket
	 is bound locally, but in the parent process, WinSock doesn't know
	 about that and fails, while the same test is omitted in the recv
	 functions.

	 This also covers another weird case: WinSock returns WSAEFAULT if
	 namelen is a valid pointer while name is NULL.  Both parameters are
	 ignored for TCP sockets, so this only occurs when using UDP socket. */
      否则 如果 (!wsamsg->name || get_socket_type () == SOCK_STREAM)
	res = WSARecv (get_socket (), wsabuf, wsacnt, &wret, &dwFlags,
		       NULL, NULL);
      否则
	res = WSARecvFrom (get_socket (), wsabuf, wsacnt, &wret,
			   &dwFlags, wsamsg->name, &wsamsg->namelen,
			   NULL, NULL);
      如果 (!res)
	{
	  ret += wret;
	  如果 (!waitall)
	    中断;
	  当 (wret && wsacnt)
	    {
	      如果 (wsabuf->len > wret)
		{
		  wsabuf->len -= wret;
		  wsabuf->buf += wret;
		  wret = 0;
		}
	      否则
		{
		  wret -= wsabuf->len;
		  ++wsabuf;
		  --wsacnt;
		}
	    }
	  如果 (!wsacnt)
	    中断;
	}
      否则 如果 (WSAGetLastError () != WSAEWOULDBLOCK)
	中断;
    }

  如果 (res)
    {
      /* According to SUSv3, errno isn't set in that case and no error
	 condition is returned. */
      如果 (WSAGetLastError () == WSAEMSGSIZE)
	ret += wret;
      否则 如果 (!ret)
	{
	  /* ESHUTDOWN isn't defined for recv in SUSv3.  Simply EOF is returned
	     in this case. */
	  如果 (WSAGetLastError () == WSAESHUTDOWN)
	    ret = 0;
	  否则
	    {
	      set_winsock_errno ();
	      返回 SOCKET_ERROR;
	    }
	}
    }

  如果 (wsamsg->name != NULL && orig_namelen >= (整数) 大小 (sa_family_t))
    {
      /* WSARecvFrom copied the sockaddr_in block to wsamsg->name.  We have to
	 overwrite it with a sockaddr_un block.  For datagram sockets we
	 generate a sockaddr_un with a filename analogue to abstract socket
	 names under Linux.  See `man 7 unix' under Linux for a description. */
      sockaddr_un *un = (sockaddr_un *) wsamsg->name;
      un->sun_family = AF_LOCAL;
      整数 len = orig_namelen - offsetof (结构体 sockaddr_un, sun_path);
      如果 (len > 0)
	{
	  如果 (get_socket_type () == SOCK_DGRAM)
	    {
	      如果 (len >= 7)
		{
		  __small_sprintf (un->sun_path + 1, "d%04x",
			       ((结构体 sockaddr_in *) wsamsg->name)->sin_port);
		  wsamsg->namelen = offsetof (结构体 sockaddr_un, sun_path) + 7;
		}
	      否则
		wsamsg->namelen = offsetof (结构体 sockaddr_un, sun_path) + 1;
	      un->sun_path[0] = '\0';
	    }
	  否则 如果 (!get_peer_sun_path ())
	    wsamsg->namelen = 大小 (sa_family_t);
	  否则
	    {
	      memset (un->sun_path, 0, len);
	      strncpy (un->sun_path, get_peer_sun_path (), len);
	      如果 (un->sun_path[len - 1] == '\0')
		len = strlen (un->sun_path) + 1;
	      如果 (len > UNIX_PATH_MAX)
		len = UNIX_PATH_MAX;
	      wsamsg->namelen = offsetof (结构体 sockaddr_un, sun_path) + len;
	    }
	}
    }

  返回 ret;
}

ssize_t
fhandler_socket_local::sendto (常量 空 *in_ptr, size_t len, 整数 flags,
			       常量 结构体 sockaddr *to, 整数 tolen)
{
  字符 *ptr = (字符 *) in_ptr;
  结构体 sockaddr_storage sst;

  /* Out-of-band data not supported by AF_LOCAL */
  如果 (flags & MSG_OOB)
    {
      set_errno (EOPNOTSUPP);
      返回 SOCKET_ERROR;
    }

  如果 (to && get_inet_addr_local (to, tolen, &sst, &tolen) == SOCKET_ERROR)
    返回 SOCKET_ERROR;

  /* size_t is 64 bit, but the len member in WSABUF is 32 bit.
     Split buffer if necessary. */
  DWORD bufcnt = len / UINT32_MAX + ((!len || (len % UINT32_MAX)) ? 1 : 0);
  WSABUF wsabuf[bufcnt];
  WSAMSG wsamsg = { to ? (结构体 sockaddr *) &sst : NULL, tolen,
		    wsabuf, bufcnt,
		    { 0,  NULL },
		    0 };
  /* Don't use len as loop condition, it could be 0. */
  循环 (WSABUF *wsaptr = wsabuf; bufcnt--; ++wsaptr)
    {
      wsaptr->len = MIN (len, UINT32_MAX);
      wsaptr->buf = ptr;
      len -= wsaptr->len;
      ptr += wsaptr->len;
    }
  返回 send_internal (&wsamsg, flags);
}

ssize_t
fhandler_socket_local::sendmsg (常量 结构体 msghdr *msg, 整数 flags)
{
  /* TODO: Descriptor passing on AF_LOCAL sockets. */

  结构体 sockaddr_storage sst;
  整数 len = 0;

  /* Out-of-band data not supported by AF_LOCAL */
  如果 (flags & MSG_OOB)
    {
      set_errno (EOPNOTSUPP);
      返回 SOCKET_ERROR;
    }

  如果 (msg->msg_name
      && get_inet_addr_local ((结构体 sockaddr *) msg->msg_name,
			      msg->msg_namelen, &sst, &len) == SOCKET_ERROR)
    返回 SOCKET_ERROR;

  WSABUF wsabuf[msg->msg_iovlen];
  WSABUF *wsaptr = wsabuf;
  常量 结构体 iovec *iovptr = msg->msg_iov;
  循环 (整数 i = 0; i < msg->msg_iovlen; ++i)
    {
      wsaptr->len = iovptr->iov_len;
      (wsaptr++)->buf = (字符 *) (iovptr++)->iov_base;
    }
  /* Disappointing but true:  Even if WSASendMsg is supported, it's only
     supported for datagram and raw sockets. */
  DWORD controllen = (DWORD) (get_socket_type () == SOCK_STREAM
			      || get_addr_family () == AF_LOCAL
			      ? 0 : msg->msg_controllen);
  WSAMSG wsamsg = { msg->msg_name ? (结构体 sockaddr *) &sst : NULL, len,
		    wsabuf, (DWORD) msg->msg_iovlen,
		    { controllen, (字符 *) msg->msg_control },
		    0 };
  返回 send_internal (&wsamsg, flags);
}

空
fhandler_socket_local::set_sun_path (常量 字符 *path)
{
  sun_path = path ? cstrdup (path) : NULL;
}

空
fhandler_socket_local::set_peer_sun_path (常量 字符 *path)
{
  peer_sun_path = path ? cstrdup (path) : NULL;
}

整数
fhandler_socket_local::getpeereid (pid_t *pid, uid_t *euid, gid_t *egid)
{
  如果 (get_socket_type () != SOCK_STREAM)
    {
      set_errno (EINVAL);
      返回 -1;
    }
  如果 (no_getpeereid ())
    {
      set_errno (ENOTSUP);
      返回 -1;
    }
  如果 (connect_state () != connected)
    {
      set_errno (ENOTCONN);
      返回 -1;
    }

  __try
    {
      如果 (pid)
	*pid = sec_peer_pid;
      如果 (euid)
	*euid = sec_peer_uid;
      如果 (egid)
	*egid = sec_peer_gid;
      返回 0;
    }
  __except (EFAULT) {}
  __endtry
  返回 -1;
}

整数
fhandler_socket_local::setsockopt (整数 level, 整数 optname, 常量 空 *optval,
				   socklen_t optlen)
{
  整数 ret = -1;

  /* Preprocessing setsockopt. */
  开关 (level)
    {
    情况 SOL_SOCKET:
      开关 (optname)
	{
	情况 SO_PEERCRED:
	  /* Switch off the AF_LOCAL handshake and thus SO_PEERCRED handling
	     for AF_LOCAL/SOCK_STREAM sockets.  This allows to handle special
	     situations in which connect is called before a listening socket
	     accepts connections.
	     FIXME: In the long run we should find a more generic solution
	     which doesn't require a blocking handshake in accept/connect
	     to exchange SO_PEERCRED credentials. */
	  /* Temporary: Allow SO_PEERCRED to only be zeroed. Two ways to
	     accomplish this: pass NULL,0 for optval,optlen; or pass the
	     address,length of an '(int) 0' set up by the caller. */
	  如果 ((!optval && !optlen) ||
		(optlen == (socklen_t) 大小 (整数) && !*(整数 *) optval))
	    ret = af_local_set_no_getpeereid ();
	  否则
	    set_errno (EINVAL);
	  返回 ret;

	情况 SO_REUSEADDR:
	  saw_reuseaddr (*(整数 *) optval);
	  返回 0;

	情况 SO_RCVTIMEO:
	情况 SO_SNDTIMEO:
	  如果 (optlen < (socklen_t) 大小 (结构体 timeval))
	    {
	      set_errno (EINVAL);
	      返回 ret;
	    }
	  如果 (timeval_to_ms ((结构体 timeval *) optval,
			     (optname == SO_RCVTIMEO) ? rcvtimeo ()
						      : sndtimeo ()))
	    返回 0;
	  set_errno (EDOM);
	  返回 -1;

	情况 SO_DEBUG:
	情况 SO_RCVBUF:
	情况 SO_RCVLOWAT:
	情况 SO_SNDBUF:
	情况 SO_SNDLOWAT:
	  中断;

	默认:
	  /* AF_LOCAL sockets simply ignore all other SOL_SOCKET options. */
	  返回 0;
	}
      中断;

    默认:
      set_errno (ENOPROTOOPT);
      返回 -1;
    }

  /* Call Winsock setsockopt */
  ret = ::setsockopt (get_socket (), level, optname, (常量 字符 *) optval,
		      optlen);
  如果 (ret == SOCKET_ERROR)
    {
      set_winsock_errno ();
      返回 ret;
    }

  如果 (optlen == (socklen_t) 大小 (整数))
    debug_printf ("setsockopt optval=%x", *(整数 *) optval);

  /* Postprocessing setsockopt, setting fhandler_socket members, etc. */
  开关 (level)
    {
    情况 SOL_SOCKET:
      开关 (optname)
	{
	情况 SO_RCVBUF:
	  rmem (*(整数 *) optval);
	  中断;

	情况 SO_SNDBUF:
	  wmem (*(整数 *) optval);
	  中断;

	默认:
	  中断;
	}
      中断;

    默认:
      中断;
    }

  返回 ret;
}

整数
fhandler_socket_local::getsockopt (整数 level, 整数 optname, 常量 空 *optval,
				   socklen_t *optlen)
{
  整数 ret = -1;

  /* Preprocessing getsockopt.*/
  开关 (level)
    {
    情况 SOL_SOCKET:
      开关 (optname)
	{
	情况 SO_PEERCRED:
	  {
	    结构体 ucred *cred = (结构体 ucred *) optval;

	    如果 (*optlen < (socklen_t) 大小 *cred)
	      {
		set_errno (EINVAL);
		返回 ret;
	      }
	    ret = getpeereid (&cred->pid, &cred->uid, &cred->gid);
	    如果 (!ret)
	      *optlen = (socklen_t) 大小 *cred;
	    返回 ret;
	  }

	情况 SO_REUSEADDR:
	  {
	    无符号 整数 *reuseaddr = (无符号 整数 *) optval;

	    如果 (*optlen < (socklen_t) 大小 *reuseaddr)
	      {
		set_errno (EINVAL);
		返回 -1;
	      }
	    *reuseaddr = saw_reuseaddr();
	    *optlen = (socklen_t) 大小 *reuseaddr;
	    返回 0;
	  }

	情况 SO_RCVTIMEO:
	情况 SO_SNDTIMEO:
	  {
	    结构体 timeval *time_out = (结构体 timeval *) optval;

	    如果 (*optlen < (socklen_t) 大小 *time_out)
	      {
		set_errno (EINVAL);
		返回 ret;
	      }
	    DWORD ms = (optname == SO_RCVTIMEO) ? rcvtimeo () : sndtimeo ();
	    如果 (ms == 0 || ms == INFINITE)
	      {
		time_out->tv_sec = 0;
		time_out->tv_usec = 0;
	      }
	    否则
	      {
		time_out->tv_sec = ms / MSPERSEC;
		time_out->tv_usec = ((ms % MSPERSEC) * USPERSEC) / MSPERSEC;
	      }
	    *optlen = (socklen_t) 大小 *time_out;
	    返回 0;
	  }

	情况 SO_TYPE:
	  {
	    无符号 整数 *type = (无符号 整数 *) optval;
	    *type = get_socket_type ();
	    *optlen = (socklen_t) 大小 *type;
	    返回 0;
	  }

	情况 SO_ACCEPTCONN:
	情况 SO_DEBUG:
	情况 SO_ERROR:
	情况 SO_RCVBUF:
	情况 SO_RCVLOWAT:
	情况 SO_SNDBUF:
	情况 SO_SNDLOWAT:
	  中断;

	/* AF_LOCAL sockets simply ignore all other SOL_SOCKET options. */

	情况 SO_LINGER:
	  {
	    结构体 linger *linger = (结构体 linger *) optval;
	    memset (linger, 0, 大小 *linger);
	    *optlen = (socklen_t) 大小 *linger;
	    返回 0;
	  }

	默认:
	  {
	    无符号 整数 *val = (无符号 整数 *) optval;
	    *val = 0;
	    *optlen = (socklen_t) 大小 *val;
	    返回 0;
	  }
	}
      中断;

    默认:
      set_errno (ENOPROTOOPT);
      返回 -1;
    }

  /* Call Winsock getsockopt */
  ret = ::getsockopt (get_socket (), level, optname, (字符 *) optval,
		      (整数 *) optlen);
  如果 (ret == SOCKET_ERROR)
    {
      set_winsock_errno ();
      返回 ret;
    }

  /* Postprocessing getsockopt, setting fhandler_socket members, etc. */
  开关 (level)
    {
    情况 SOL_SOCKET:
      开关 (optname)
	{
	情况 SO_ERROR:
	  {
	    整数 *e = (整数 *) optval;
	    debug_printf ("WinSock SO_ERROR = %d", *e);
	    *e = find_winsock_errno (*e);
	  }
	  中断;

	默认:
	  中断;
	}
      中断;
    默认:
      中断;
    }

  返回 ret;
}
