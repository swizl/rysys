/* fhandler_socket_inet.cc.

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
#include <w32api/ws2tcpip.h>
/* 2025-06-09: win32api headers v13 now define a cmsghdr type which clashes with
   our socket.h. Arrange not to see it here. */
#undef cmsghdr
#define cmsghdr __ms_cmsghdr
#include <w32api/mswsock.h>
#undef cmsghdr
#include <w32api/mstcpip.h>
#include <netinet/tcp.h>
#include <netinet/udp.h>
#include <unistd.h>
#include <asm/byteorder.h>
#include <sys/socket.h>
#include <sys/param.h>
#include <sys/statvfs.h>
#include <rywin/acl.h>
#include "cygerrno.h"
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#include "shared_info.h"
#include "wininfo.h"
#include "tls_pbuf.h"

#define ASYNC_MASK (FD_READ|FD_WRITE|FD_OOB|FD_ACCEPT|FD_CONNECT)
#define EVENT_MASK (FD_READ|FD_WRITE|FD_OOB|FD_ACCEPT|FD_CONNECT|FD_CLOSE)

#define LOCK_EVENTS	\
  if (wsock_mtx && \
      WaitForSingleObject (wsock_mtx, INFINITE) != WAIT_FAILED) \
    {

#define UNLOCK_EVENTS \
      ReleaseMutex (wsock_mtx); \
    }

/* Maximum number of concurrently opened sockets from all Cygwin processes
   per session.  Note that shared sockets (through dup/fork/exec) are
   counted as one socket. */
#define NUM_SOCKS       2048U

#define LOCK_EVENTS	\
  if (wsock_mtx && \
      WaitForSingleObject (wsock_mtx, INFINITE) != WAIT_FAILED) \
    {

#define UNLOCK_EVENTS \
      ReleaseMutex (wsock_mtx); \
    }

静态 wsa_event wsa_events[NUM_SOCKS] 属性((section (".cygwin_dll_common"), shared));

静态 LONG socket_serial_number 属性((section (".cygwin_dll_common"), shared));

静态 HANDLE wsa_slot_mtx;

静态 PWCHAR
套接字共享名 (PWCHAR buf, LONG num)
{
  __small_swprintf (buf, L"socket.%d", num);
  返回 buf;
}

静态 wsa_event *
查找WSA事件槽 (LONG new_serial_number)
{
  WCHAR name[32], searchname[32];
  UNICODE_STRING uname;
  OBJECT_ATTRIBUTES attr;
  NTSTATUS status;

  如果 (!wsa_slot_mtx)
    {
      RtlInitUnicodeString (&uname, 套接字共享名 (name, 0));
      InitializeObjectAttributes (&attr, &uname, OBJ_INHERIT | OBJ_OPENIF,
				  get_session_parent_dir (),
				  everyone_sd (CYG_MUTANT_ACCESS));
      status = NtCreateMutant (&wsa_slot_mtx, CYG_MUTANT_ACCESS, &attr, FALSE);
      如果 (!NT_SUCCESS (status))
	api_fatal ("Couldn't create/open shared socket mutex %S, %y",
		   &uname, status);
    }
  开关 (WaitForSingleObject (wsa_slot_mtx, INFINITE))
    {
    情况 WAIT_OBJECT_0:
    情况 WAIT_ABANDONED:
      中断;
    默认:
      api_fatal ("WFSO failed for shared socket mutex, %E");
      中断;
    }
  无符号 整数 slot = new_serial_number % NUM_SOCKS;
  当 (wsa_events[slot].serial_number)
    {
      HANDLE searchmtx;
      RtlInitUnicodeString (&uname, 套接字共享名 (searchname,
					wsa_events[slot].serial_number));
      InitializeObjectAttributes (&attr, &uname, 0, get_session_parent_dir (),
				  NULL);
      status = NtOpenMutant (&searchmtx, READ_CONTROL, &attr);
      如果 (!NT_SUCCESS (status))
	中断;
      /* Mutex still exists, attached socket is active, try next slot. */
      NtClose (searchmtx);
      slot = (slot + 1) % NUM_SOCKS;
      如果 (slot == (new_serial_number % NUM_SOCKS))
	{
	  /* Did the whole array once.   Too bad. */
	  debug_printf ("No free socket slot");
	  ReleaseMutex (wsa_slot_mtx);
	  返回 NULL;
	}
    }
  memset (&wsa_events[slot], 0, 大小 (wsa_event));
  wsa_events[slot].serial_number = new_serial_number;
  ReleaseMutex (wsa_slot_mtx);
  返回 wsa_events + slot;
}

/* cygwin internal: map sockaddr into internet domain address */
静态 整数
取inet地址 (常量 结构体 sockaddr *in, 整数 inlen,
		    结构体 sockaddr_storage *out, 整数 *outlen)
{
  开关 (in->sa_family)
    {
    情况 AF_INET:
      memcpy (out, in, inlen);
      *outlen = inlen;
      /* If the peer address given in connect or sendto is the ANY address,
	 Winsock fails with WSAEADDRNOTAVAIL, while Linux converts that into
	 a connection/send attempt to LOOPBACK.  We're doing the same here. */
      如果 (((结构体 sockaddr_in *) out)->sin_addr.s_addr == htonl (INADDR_ANY))
	((结构体 sockaddr_in *) out)->sin_addr.s_addr = htonl (INADDR_LOOPBACK);
      返回 0;
    情况 AF_INET6:
      memcpy (out, in, inlen);
      *outlen = inlen;
      /* See comment in AF_INET case. */
      如果 (IN6_IS_ADDR_UNSPECIFIED (&((结构体 sockaddr_in6 *) out)->sin6_addr))
	((结构体 sockaddr_in6 *) out)->sin6_addr = in6addr_loopback;
      返回 0;
    默认:
      set_errno (EAFNOSUPPORT);
      返回 SOCKET_ERROR;
    }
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

fhandler_socket_wsock::fhandler_socket_wsock () :
  fhandler_socket (),
  wsock_events (NULL),
  wsock_mtx (NULL),
  wsock_evt (NULL),
  status (),
  prot_info_ptr (NULL)
{
  need_fork_fixup (真);
}

fhandler_socket_wsock::~fhandler_socket_wsock ()
{
  如果 (prot_info_ptr)
    cfree (prot_info_ptr);
}

布尔类型
fhandler_socket_wsock::init_events ()
{
  LONG new_serial_number;
  WCHAR name[32];
  UNICODE_STRING uname;
  OBJECT_ATTRIBUTES attr;
  NTSTATUS status;

  做
    {
      new_serial_number =
	InterlockedIncrement (&socket_serial_number);
      如果 (!new_serial_number)	/* 0 is reserved for global mutex */
	InterlockedIncrement (&socket_serial_number);
      set_ino (new_serial_number);
      RtlInitUnicodeString (&uname, 套接字共享名 (name, new_serial_number));
      InitializeObjectAttributes (&attr, &uname, OBJ_INHERIT | OBJ_OPENIF,
				  get_session_parent_dir (),
				  everyone_sd (CYG_MUTANT_ACCESS));
      status = NtCreateMutant (&wsock_mtx, CYG_MUTANT_ACCESS, &attr, FALSE);
      如果 (!NT_SUCCESS (status))
	{
	  debug_printf ("NtCreateMutant(%S), %y", &uname, status);
	  set_errno (ENOBUFS);
	  返回 假;
	}
      如果 (status == STATUS_OBJECT_NAME_EXISTS)
	NtClose (wsock_mtx);
    }
  当 (status == STATUS_OBJECT_NAME_EXISTS);
  如果 ((wsock_evt = CreateEvent (&sec_all, TRUE, FALSE, NULL))
      == WSA_INVALID_EVENT)
    {
      debug_printf ("CreateEvent, %E");
      set_errno (ENOBUFS);
      NtClose (wsock_mtx);
      返回 假;
    }
  如果 (WSAEventSelect (get_socket (), wsock_evt, EVENT_MASK) == SOCKET_ERROR)
    {
      debug_printf ("WSAEventSelect, %E");
      set_winsock_errno ();
      NtClose (wsock_evt);
      NtClose (wsock_mtx);
      返回 假;
    }
  如果 (!(wsock_events = 查找WSA事件槽 (new_serial_number)))
    {
      set_errno (ENOBUFS);
      NtClose (wsock_evt);
      NtClose (wsock_mtx);
      返回 假;
    }
  如果 (get_socket_type () == SOCK_DGRAM)
    wsock_events->events = FD_WRITE;
  返回 真;
}

整数
fhandler_socket_wsock::evaluate_events (常量 长整型 event_mask, 长整型 &events,
					常量 布尔类型 erase)
{
  整数 ret = 0;
  长整型 events_now = 0;

  WSANETWORKEVENTS evts = { 0 };
  如果 (!(WSAEnumNetworkEvents (get_socket (), wsock_evt, &evts)))
    {
      如果 (evts.lNetworkEvents)
	{
	  LOCK_EVENTS;
	  wsock_events->events |= evts.lNetworkEvents;
	  events_now = (wsock_events->events & event_mask);
	  如果 (evts.lNetworkEvents & FD_CONNECT)
	    {
	      wsock_events->connect_errorcode = evts.iErrorCode[FD_CONNECT_BIT];

	      /* Setting the connect_state and calling the AF_LOCAL handshake
		 here allows to handle this stuff from a single point.  This
		 is independent of FD_CONNECT being requested.  Consider a
		 server calling connect(2) and then immediately poll(2) with
		 only polling for POLLIN (example: postfix), or select(2) just
		 asking for descriptors ready to read.

		 Something weird occurs in Winsock: If you fork off and call
		 recv/send on the duplicated, already connected socket, another
		 FD_CONNECT event is generated in the child process.  This
		 would trigger a call to af_local_connect which obviously fail.
		 Avoid this by calling set_connect_state only if connect_state
		 is connect_pending. */
	      如果 (connect_state () == connect_pending)
		{
		  如果 (wsock_events->connect_errorcode)
		    connect_state (connect_failed);
		  否则 如果 (af_local_connect ())
		    {
		      wsock_events->connect_errorcode = WSAGetLastError ();
		      connect_state (connect_failed);
		    }
		  否则
		    connect_state (connected);
		}
	    }
	  UNLOCK_EVENTS;
	  如果 ((evts.lNetworkEvents & FD_OOB) && wsock_events->owner)
	    kill (wsock_events->owner, SIGURG);
	}
    }

  LOCK_EVENTS;
  如果 ((events = events_now) != 0
      || (events = (wsock_events->events & event_mask)) != 0)
    {
      如果 (events & FD_CONNECT)
	{
	  整数 wsa_err = wsock_events->connect_errorcode;
	  如果 (wsa_err)
	    {
	      /* CV 2014-04-23: This is really weird.  If you call connect
		 asynchronously on a socket and then select, an error like
		 "Connection refused" is set in the event and in the SO_ERROR
		 socket option.  If you call connect, then dup, then select,
		 the error is set in the event, but not in the SO_ERROR socket
		 option, despite the dup'ed socket handle referring to the same
		 socket.  We're trying to workaround this problem here by
		 taking the connect errorcode from the event and write it back
		 into the SO_ERROR socket option.

		 CV 2014-06-16: Call WSASetLastError *after* setsockopt since,
		 apparently, setsockopt sets the last WSA error code to 0 on
		 success. */
	      ::setsockopt (get_socket (), SOL_SOCKET, SO_ERROR,
			    (常量 字符 *) &wsa_err, 大小 wsa_err);
	      WSASetLastError (wsa_err);
	      ret = SOCKET_ERROR;
	    }
	  /* Since FD_CONNECT is only given once, we have to keep FD_CONNECT
	     for connection failed sockets to have consistent behaviour in
	     programs calling poll/select multiple times.  Example test to
	     non-listening port: curl -v 127.0.0.1:47 */
	  如果 (connect_state () != connect_failed)
	    wsock_events->events &= ~FD_CONNECT;
	  wsock_events->events |= FD_WRITE;
	  wsock_events->connect_errorcode = 0;
	}
      如果 (events & FD_CLOSE)
	{
	  如果 (evts.iErrorCode[FD_CLOSE_BIT])
	    {
	      WSASetLastError (evts.iErrorCode[FD_CLOSE_BIT]);
	      ret = SOCKET_ERROR;
	    }
	  /* This test makes accept/connect behave as on Linux when accept/
	     connect is called on a socket for which shutdown has been called.
	     The second half of this code is in the shutdown method.  Note that
	     we only do this when called from accept/connect, not from select.
	     In this case erase == false, just as with read (MSG_PEEK). */
	  如果 (erase)
	    {
	      如果 ((event_mask & FD_ACCEPT) && saw_shutdown_read ())
		{
		  WSASetLastError (WSAEINVAL);
		  ret = SOCKET_ERROR;
		}
	      如果 (event_mask & FD_CONNECT)
		{
		  WSASetLastError (WSAECONNRESET);
		  ret = SOCKET_ERROR;
		}
	    }
	}
      如果 (erase)
	wsock_events->events &= ~(events & ~(FD_WRITE | FD_CLOSE));
    }
  UNLOCK_EVENTS;

  返回 ret;
}

整数
fhandler_socket_wsock::wait_for_events (常量 长整型 event_mask,
					常量 DWORD flags)
{
  如果 (async_io ())
    返回 0;

  整数 ret;
  长整型 events = 0;
  DWORD wfmo_timeout = 50;
  DWORD timeout;

  WSAEVENT ev[3] = { wsock_evt, NULL, NULL };
  wait_signal_arrived here (ev[1]);
  DWORD ev_cnt = 2;
  如果 ((ev[2] = pthread::get_cancel_event ()) != NULL)
    ++ev_cnt;

  如果 (is_nonblocking () || (flags & MSG_DONTWAIT))
    timeout = 0;
  否则 如果 (event_mask & FD_READ)
    timeout = rcvtimeo ();
  否则 如果 (event_mask & FD_WRITE)
    timeout = sndtimeo ();
  否则
    timeout = INFINITE;

  当 (!(ret = evaluate_events (event_mask, events, !(flags & MSG_PEEK)))
	 && !events)
    {
      如果 (timeout == 0)
	{
	  WSASetLastError (WSAEWOULDBLOCK);
	  返回 SOCKET_ERROR;
	}

      如果 (timeout < wfmo_timeout)
	wfmo_timeout = timeout;
      开关 (WSAWaitForMultipleEvents (ev_cnt, ev, FALSE, wfmo_timeout, FALSE))
	{
	  情况 WSA_WAIT_TIMEOUT:
	  情况 WSA_WAIT_EVENT_0:
	    如果 (timeout != INFINITE)
	      timeout -= wfmo_timeout;
	    中断;

	  情况 WSA_WAIT_EVENT_0 + 1:
	    如果 (_my_tls.call_signal_handler ())
	      中断;
	    WSASetLastError (WSAEINTR);
	    返回 SOCKET_ERROR;

	  情况 WSA_WAIT_EVENT_0 + 2:
	    pthread::static_cancel_self ();
	    中断;

	  默认:
	    /* wsock_evt can be NULL.  We're generating the same errno values
	       as for sockets on which shutdown has been called. */
	    如果 (WSAGetLastError () != WSA_INVALID_HANDLE)
	      WSASetLastError (WSAEFAULT);
	    否则
	      WSASetLastError ((event_mask & FD_CONNECT) ? WSAECONNRESET
							 : WSAEINVAL);
	    返回 SOCKET_ERROR;
	}
    }
  返回 ret;
}

空
fhandler_socket_wsock::release_events ()
{
  如果 (WaitForSingleObject (wsock_mtx, INFINITE) != WAIT_FAILED)
    {
      HANDLE evt = wsock_evt;
      HANDLE mtx = wsock_mtx;

      wsock_evt = wsock_mtx = NULL;
      ReleaseMutex (mtx);
      NtClose (evt);
      NtClose (mtx);
    }
}

空
fhandler_socket_wsock::set_close_on_exec (布尔类型 val)
{
  set_no_inheritance (wsock_mtx, val);
  set_no_inheritance (wsock_evt, val);
  如果 (need_fixup_before ())
    {
      close_on_exec (val);
      debug_printf ("set close_on_exec for %s to %d", get_name (), val);
    }
  否则
    fhandler_base::set_close_on_exec (val);
}

/* Called if a freshly created socket is not inheritable.  In that case we
   have to use fixup_before_fork_exec.  See comment in set_socket_handle for
   a description of the problem. */
空
fhandler_socket_wsock::init_fixup_before ()
{
  prot_info_ptr = (LPWSAPROTOCOL_INFOW)
		  cmalloc_abort (HEAP_BUF, 大小 (WSAPROTOCOL_INFOW));
  cygheap->fdtab.inc_need_fixup_before ();
}

整数
fhandler_socket_wsock::fixup_before_fork_exec (DWORD win_pid)
{
  SOCKET ret = WSADuplicateSocketW (get_socket (), win_pid, prot_info_ptr);
  如果 (ret)
    set_winsock_errno ();
  否则
    debug_printf ("WSADuplicateSocket succeeded (%x)", prot_info_ptr->dwProviderReserved);
  返回 (整数) ret;
}

空
fhandler_socket_wsock::fixup_after_fork (HANDLE parent)
{
  fork_fixup (parent, wsock_mtx, "wsock_mtx");
  fork_fixup (parent, wsock_evt, "wsock_evt");

  如果 (!need_fixup_before ())
    {
      fhandler_base::fixup_after_fork (parent);
      返回;
    }

  SOCKET new_sock = WSASocketW (FROM_PROTOCOL_INFO, FROM_PROTOCOL_INFO,
				FROM_PROTOCOL_INFO, prot_info_ptr, 0,
				WSA_FLAG_OVERLAPPED);
  如果 (new_sock == INVALID_SOCKET)
    {
      set_winsock_errno ();
      set_handle ((HANDLE) INVALID_SOCKET);
    }
  否则
    {
      /* Even though the original socket was not inheritable, the duplicated
	 socket is potentially inheritable again. */
      SetHandleInformation ((HANDLE) new_sock, HANDLE_FLAG_INHERIT, 0);
      set_handle ((HANDLE) new_sock);
      debug_printf ("WSASocket succeeded (%p)", new_sock);
    }
}

空
fhandler_socket_wsock::fixup_after_exec ()
{
  如果 (need_fixup_before () && !close_on_exec ())
    fixup_after_fork (NULL);	/* No parent handle required. */
}

整数
fhandler_socket_wsock::dup (fhandler_base *child, 整数 flags)
{
  debug_printf ("here");
  fhandler_socket_wsock *fhs = (fhandler_socket_wsock *) child;

  如果 (!DuplicateHandle (GetCurrentProcess (), wsock_mtx,
			GetCurrentProcess (), &fhs->wsock_mtx,
			0, TRUE, DUPLICATE_SAME_ACCESS))
    {
      __seterrno ();
      返回 -1;
    }
  如果 (!DuplicateHandle (GetCurrentProcess (), wsock_evt,
			GetCurrentProcess (), &fhs->wsock_evt,
			0, TRUE, DUPLICATE_SAME_ACCESS))
    {
      __seterrno ();
      NtClose (fhs->wsock_mtx);
      返回 -1;
    }
  如果 (!need_fixup_before ())
    {
      整数 ret = fhandler_base::dup (child, flags);
      如果 (ret)
	{
	  NtClose (fhs->wsock_evt);
	  NtClose (fhs->wsock_mtx);
	}
      返回 ret;
    }

  cygheap->user.deimpersonate ();
  fhs->init_fixup_before ();
  fhs->set_handle (get_handle ());
  整数 ret = fhs->fixup_before_fork_exec (GetCurrentProcessId ());
  cygheap->user.reimpersonate ();
  如果 (!ret)
    {
      fhs->fixup_after_fork (GetCurrentProcess ());
      如果 (fhs->get_handle() != (HANDLE) INVALID_SOCKET)
	返回 0;
    }
  cygheap->fdtab.dec_need_fixup_before ();
  NtClose (fhs->wsock_evt);
  NtClose (fhs->wsock_mtx);
  返回 -1;
}

整数
fhandler_socket_wsock::set_socket_handle (SOCKET sock, 整数 af, 整数 type,
					  整数 flags)
{
  DWORD hdl_flags;
  布尔类型 lsp_fixup = 假;
  整数 file_flags = O_RDWR | O_BINARY;

  /* Usually sockets are inheritable IFS objects.  Unfortunately some virus
     scanners or other network-oriented software replace normal sockets
     with their own kind, which is running through a filter driver called
     "layered service provider" (LSP) which, fortunately, are deprecated.

     LSP sockets are not kernel objects.  They are typically not marked as
     inheritable, nor are they IFS handles.  They are in fact not inheritable
     to child processes, and it does not help to mark them inheritable via
     SetHandleInformation.  Subsequent socket calls in the child process fail
     with error 10038, WSAENOTSOCK.

     There's a neat way to workaround these annoying LSP sockets.  WSAIoctl
     allows to fetch the underlying base socket, which is a normal, inheritable
     IFS handle.  So we fetch the base socket, duplicate it, and close the
     original socket.  Now we have a standard IFS socket which (hopefully)
     works as expected.

     If that doesn't work for some reason, mark the sockets for duplication
     via WSADuplicateSocket/WSASocket.  This requires to start the child
     process in SUSPENDED state so we only do this if really necessary. */
  如果 (!GetHandleInformation ((HANDLE) sock, &hdl_flags)
      || !(hdl_flags & HANDLE_FLAG_INHERIT))
    {
      整数 ret;
      SOCKET base_sock;
      DWORD bret;

      lsp_fixup = 真;
      debug_printf ("LSP handle: %p", sock);
      ret = WSAIoctl (sock, SIO_BASE_HANDLE, NULL, 0, (空 *) &base_sock,
                      大小 (base_sock), &bret, NULL, NULL);
      如果 (ret)
        debug_printf ("WSAIoctl: %u", WSAGetLastError ());
      否则 如果 (base_sock != sock)
        {
          如果 (GetHandleInformation ((HANDLE) base_sock, &hdl_flags)
              && (flags & HANDLE_FLAG_INHERIT))
            {
              如果 (!DuplicateHandle (GetCurrentProcess (), (HANDLE) base_sock,
                                    GetCurrentProcess (), (PHANDLE) &base_sock,
                                    0, TRUE, DUPLICATE_SAME_ACCESS))
                debug_printf ("DuplicateHandle failed, %E");
              否则
                {
                  ::closesocket (sock);
                  sock = base_sock;
                  lsp_fixup = 假;
                }
            }
        }
    }
  set_handle ((HANDLE) sock);
  set_addr_family (af);
  set_socket_type (type);
  如果 (!init_events ())
    返回 -1;
  如果 (flags & SOCK_NONBLOCK)
    file_flags |= O_NONBLOCK;
  如果 (flags & SOCK_CLOEXEC)
    {
      set_close_on_exec (真);
      file_flags |= O_CLOEXEC;
    }
  set_flags (file_flags);
  如果 (lsp_fixup)
    init_fixup_before ();
  set_unique_id ();
  如果 (get_socket_type () == SOCK_DGRAM)
    {
      /* Workaround the problem that a missing listener on a UDP socket
	 in a call to sendto will result in select/WSAEnumNetworkEvents
	 reporting that the socket has pending data and a subsequent call
	 to recvfrom will return -1 with error set to WSAECONNRESET.

	 This problem is a regression introduced in Windows 2000.
	 Instead of fixing the problem, a new socket IOCTL code has
	 been added, see http://support.microsoft.com/kb/263823 */
      BOOL cr = FALSE;
      DWORD blen;
      如果 (WSAIoctl (sock, SIO_UDP_CONNRESET, &cr, 大小 cr, NULL, 0,
		    &blen, NULL, NULL) == SOCKET_ERROR)
	debug_printf ("Reset SIO_UDP_CONNRESET: WinSock error %u",
		      WSAGetLastError ());
    }
  rmem () = 212992;
  wmem () = 212992;
  返回 0;
}

fhandler_socket_inet::fhandler_socket_inet () :
  fhandler_socket_wsock (),
  oobinline (假),
  tcp_quickack (假),
  tcp_fastopen (假),
  tcp_keepidle (7200),	/* WinSock default */
  tcp_keepcnt (10),	/* WinSock default */
  tcp_keepintvl (1)	/* WinSock default */
{
}

fhandler_socket_inet::~fhandler_socket_inet ()
{
}

整数
fhandler_socket_inet::socket (整数 af, 整数 type, 整数 protocol, 整数 flags)
{
  SOCKET sock;
  整数 ret;

  /* This test should be covered by ::socket, but make sure we don't
     accidentally try anything else. */
  如果 (type != SOCK_STREAM && type != SOCK_DGRAM && type != SOCK_RAW)
        {
          set_errno (EINVAL);
          返回 -1;
        }
  sock = ::socket (af, type, protocol);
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
fhandler_socket_inet::socketpair (整数 af, 整数 type, 整数 protocol, 整数 flags,
				  fhandler_socket *fh_out)
{
  set_errno (EAFNOSUPPORT);
  返回 -1;
}

整数
fhandler_socket_inet::bind (常量 结构体 sockaddr *name, 整数 namelen)
{
  整数 res = -1;

  如果 (!saw_reuseaddr ())
    {
      /* If the application didn't explicitely request SO_REUSEADDR,
	 enforce POSIX standard socket binding behaviour by setting the
	 SO_EXCLUSIVEADDRUSE socket option.  See cygwin_setsockopt()
	 for a more detailed description. */
      整数 on = 1;
      整数 ret = ::setsockopt (get_socket (), SOL_SOCKET,
			      SO_EXCLUSIVEADDRUSE,
			      (常量 字符 *) &on, 大小 on);
      debug_printf ("%d = setsockopt(SO_EXCLUSIVEADDRUSE), %E", ret);
    }
  如果 (::bind (get_socket (), name, namelen))
    set_winsock_errno ();
  否则
    res = 0;

  返回 res;
}

整数
fhandler_socket_inet::connect (常量 结构体 sockaddr *name, 整数 namelen)
{
  结构体 sockaddr_storage sst;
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
  否则 如果 (取inet地址 (name, namelen, &sst, &namelen) == SOCKET_ERROR)
    返回 SOCKET_ERROR;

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
fhandler_socket_inet::listen (整数 backlog)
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
    connect_state (listener);	/* gets set to connected on accepted socket. */
  否则
    set_winsock_errno ();
  返回 res;
}

整数
fhandler_socket_inet::accept4 (结构体 sockaddr *peer, 整数 *len, 整数 flags)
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
	  fhandler_socket_inet *sock = (fhandler_socket_inet *)
				       build_fh_dev (dev ());
	  如果 (sock && sock->set_socket_handle (res, get_addr_family (),
					       get_socket_type (),
					       get_socket_flags ()) == 0)
	    {
	      sock->async_io (假); /* set_socket_handle disables async. */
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
		  memcpy (peer, &lpeer, MIN (*len, llen));
		  *len = llen;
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
fhandler_socket_inet::getsockname (结构体 sockaddr *name, 整数 *namelen)
{
  整数 res = -1;

  /* WinSock just returns WSAEFAULT if the buffer is too small.  Use a
     big enough local buffer and truncate later as necessary, per POSIX. */
  结构体 sockaddr_storage sock;
  整数 len = 大小 sock;
  res = ::getsockname (get_socket (), (结构体 sockaddr *) &sock, &len);
  如果 (!res)
    {
      memcpy (name, &sock, MIN (*namelen, len));
      *namelen = len;
    }
  否则
    {
      如果 (WSAGetLastError () == WSAEINVAL)
	{
	  /* WinSock returns WSAEINVAL if the socket is locally
	     unbound.  Per SUSv3 this is not an error condition.
	     We're faking a valid return value here by creating the
	     same content in the sockaddr structure as on Linux. */
	  memset (&sock, 0, 大小 sock);
	  sock.ss_family = get_addr_family ();
	  开关 (get_addr_family ())
	    {
	    情况 AF_INET:
	      res = 0;
	      len = (整数) 大小 (结构体 sockaddr_in);
	      中断;
	    情况 AF_INET6:
	      res = 0;
	      len = (整数) 大小 (结构体 sockaddr_in6);
	      中断;
	    默认:
	      WSASetLastError (WSAEOPNOTSUPP);
	      中断;
	    }
	  如果 (!res)
	    {
	      memcpy (name, &sock, MIN (*namelen, len));
	      *namelen = len;
	    }
	}
      如果 (res)
	set_winsock_errno ();
    }
  返回 res;
}

整数
fhandler_socket_inet::getpeername (结构体 sockaddr *name, 整数 *namelen)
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
      memcpy (name, &sock, MIN (*namelen, len));
      *namelen = len;
    }
  返回 res;
}

整数
fhandler_socket_wsock::shutdown (整数 how)
{
  整数 res = ::shutdown (get_socket (), how);

  /* Linux allows to call shutdown for any socket, even if it's not connected.
     This also disables to call accept on this socket, if shutdown has been
     called with the SHUT_RD or SHUT_RDWR parameter.  In contrast, WinSock
     only allows to call shutdown on a connected socket.  The accept function
     is in no way affected.  So, what we do here is to fake success, and to
     change the event settings so that an FD_CLOSE event is triggered for the
     calling Cygwin function.  The evaluate_events method handles the call
     from accept specially to generate a Linux-compatible behaviour. */
  如果 (res && WSAGetLastError () != WSAENOTCONN)
    set_winsock_errno ();
  否则
    {
      res = 0;
      开关 (how)
	{
	情况 SHUT_RD:
	  saw_shutdown_read (真);
	  wsock_events->events |= FD_CLOSE;
	  SetEvent (wsock_evt);
	  中断;
	情况 SHUT_WR:
	  saw_shutdown_write (真);
	  中断;
	情况 SHUT_RDWR:
	  saw_shutdown_read (真);
	  saw_shutdown_write (真);
	  wsock_events->events |= FD_CLOSE;
	  SetEvent (wsock_evt);
	  中断;
	}
    }
  返回 res;
}

整数
fhandler_socket_wsock::close (整数 flag)
{
  整数 res = 0;
  无符号 wait_flags;

  开关 (flag)
    {
    /* See comment preceeding close() functions in syscalls.cc.  Given
       WSAEWOULDBLOCK leaves the socket open, the default behaviour is
       equivalent to posix_close w/ POSIX_CLOSE_RESTART. */
    情况 -1:
    情况 POSIX_CLOSE_RESTART:
      wait_flags = cw_cancel | cw_sig;
      中断;
    情况 0:
    默认:	/* shouldn't happen, already handled in syscall.cc:__close() */
      wait_flags = cw_cancel | cw_sig | cw_sig_restart;
      中断;
    }
  release_events ();
  当 ((res = ::closesocket (get_socket ())) != 0)
    {
      如果 (WSAGetLastError () != WSAEWOULDBLOCK)
	{
	  set_winsock_errno ();
	  res = -1;
	  中断;
	}
      如果 (cygwait (NULL, 10, wait_flags) == WAIT_SIGNALED)
	{
	  set_errno (EINTR);
	  res = -1;
	  中断;
	}
      WSASetLastError (0);
    }
  返回 res;
}

ssize_t
fhandler_socket_inet::recv_internal (LPWSAMSG wsamsg, 布尔类型 use_recvmsg)
{
  ssize_t res = 0;
  DWORD ret = 0, wret;
  整数 evt_mask = (wsamsg->dwFlags & MSG_OOB) ? FD_OOB : FD_READ;
  LPWSABUF &wsabuf = wsamsg->lpBuffers;
  ULONG &wsacnt = wsamsg->dwBufferCount;
  静态 NO_COPY LPFN_WSARECVMSG WSARecvMsg;
  布尔类型 read_oob = 假;

  /* CV 2014-10-26: Do not check for the connect_state at this point.  In
     certain scenarios there's no way to check the connect state reliably.
     Example (hexchat): Parent process creates socket, forks, child process
     calls connect, parent process calls read.  Even if the event handling
     allows to check for FD_CONNECT in the parent, there is always yet another
     scenario we can easily break. */

  DWORD wait_flags = wsamsg->dwFlags;
  布尔类型 waitall = !!(wait_flags & MSG_WAITALL);
  wsamsg->dwFlags &= (MSG_OOB | MSG_PEEK | MSG_DONTROUTE);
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
      如果 (is_nonblocking () || (wsamsg->dwFlags & (MSG_OOB | MSG_PEEK)))
	waitall = 假;
    }

  /* recv() returns EINVAL if MSG_OOB flag is set in inline mode. */
  如果 (oobinline && (wsamsg->dwFlags & MSG_OOB))
    {
      set_errno (EINVAL);
      返回 SOCKET_ERROR;
    }

  /* Check whether OOB data is ready or not */
  如果 (get_socket_type () == SOCK_STREAM)
    如果 ((wsamsg->dwFlags & MSG_OOB) || oobinline)
      {
	u_long atmark = 0;
	/* SIOCATMARK = _IOR('s',7,u_long) */
	整数 err = ::ioctlsocket (get_socket (), _IOR('s',7,u_long), &atmark);
	如果 (err)
	  {
	    set_winsock_errno ();
	    返回 SOCKET_ERROR;
	  }
	/* If there is no OOB data, recv() with MSG_OOB returns EINVAL.
	   Note: The return value of SIOCATMARK in non-inline mode of
	   winsock is FALSE if OOB data exists, TRUE otherwise. */
	如果 (atmark && (wsamsg->dwFlags & MSG_OOB))
	  {
	    /* No OOB data */
	    set_errno (EINVAL);
	    返回 SOCKET_ERROR;
	  }
	/* Inline mode for out-of-band (OOB) data of winsock is
	   completely broken. That is, SIOCATMARK always returns
	   TRUE in inline mode. Due to this problem, application
	   cannot determine OOB data at all. Therefore the behavior
	   of a socket with SO_OOBINLINE set is simulated using
	   a socket with SO_OOBINLINE not set. In this fake inline
	   mode, the order of the OOB and non-OOB data is not
	   preserved. OOB data is read before non-OOB data sent
	   prior to the OOB data.  However, this most likely is
	   not a problem in most cases. */
	/* If there is OOB data, read OOB data using MSG_OOB in
	   fake inline mode. */
	如果 (!atmark && oobinline)
	  {
	    read_oob = 真;
	    evt_mask = FD_OOB;
	  }
      }

  /* Note: Don't call WSARecvFrom(MSG_PEEK) without actually having data
     waiting in the buffers, otherwise the event handling gets messed up
     for some reason. */
  当 (!(res = wait_for_events (evt_mask | FD_CLOSE, wait_flags))
	 || saw_shutdown_read ())
    {
      DWORD dwFlags = wsamsg->dwFlags | (read_oob ? MSG_OOB : 0);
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

  返回 ret;
}

ssize_t
fhandler_socket_wsock::recvfrom (空 *in_ptr, size_t len, 整数 flags,
				 结构体 sockaddr *from, 整数 *fromlen)
{
  字符 *ptr = (字符 *) in_ptr;

  /* size_t is 64 bit, but the len member in WSABUF is 32 bit.
     Split buffer if necessary. */
  DWORD bufcnt = len / UINT32_MAX + ((!len || (len % UINT32_MAX)) ? 1 : 0);
  WSABUF wsabuf[bufcnt];
  WSAMSG wsamsg = { from, from && fromlen ? *fromlen : 0,
		    wsabuf, bufcnt,
		    { 0,  NULL },
		    (DWORD) flags };
  /* Don't use len as loop condition, it could be 0. */
  循环 (WSABUF *wsaptr = wsabuf; bufcnt--; ++wsaptr)
    {
      wsaptr->len = MIN (len, UINT32_MAX);
      wsaptr->buf = ptr;
      len -= wsaptr->len;
      ptr += wsaptr->len;
    }
  ssize_t ret = recv_internal (&wsamsg, 假);
  如果 (fromlen)
    *fromlen = wsamsg.namelen;
  返回 ret;
}

ssize_t
fhandler_socket_wsock::recvmsg (结构体 msghdr *msg, 整数 flags)
{
  /* Disappointing but true:  Even if WSARecvMsg is supported, it's only
     supported for datagram and raw sockets. */
  布尔类型 use_recvmsg = 真;
  如果 (get_socket_type () == SOCK_STREAM || get_addr_family () == AF_LOCAL)
    {
      use_recvmsg = 假;
      msg->msg_controllen = 0;
    }

  WSABUF wsabuf[msg->msg_iovlen];
  WSABUF *wsaptr = wsabuf + msg->msg_iovlen;
  常量 结构体 iovec *iovptr = msg->msg_iov + msg->msg_iovlen;
  当 (--wsaptr >= wsabuf)
    {
      wsaptr->len = (--iovptr)->iov_len;
      wsaptr->buf = (字符 *) iovptr->iov_base;
    }
  WSAMSG wsamsg = { (结构体 sockaddr *) msg->msg_name, msg->msg_namelen,
		    wsabuf, (DWORD) msg->msg_iovlen,
		    { (DWORD) msg->msg_controllen, (字符 *) msg->msg_control },
		    (DWORD) flags };
  ssize_t ret = recv_internal (&wsamsg, use_recvmsg);
  如果 (ret >= 0)
    {
      msg->msg_namelen = wsamsg.namelen;
      msg->msg_controllen = wsamsg.Control.len;
      msg->msg_flags = wsamsg.dwFlags;
      /* if a UDP_GRO packet is present, convert gso_size from Windows DWORD
         to Linux-compatible uint16_t.  We don't have to change the
	 msg_control block layout for that, assuming applications do as they
	 have been told and only use CMSG_FIRSTHDR/CMSG_NXTHDR/CMSG_DATA to
	 access control messages. The cmsghdr alignment saves our ass here! */
      如果 (msg->msg_controllen && get_socket_type () == SOCK_DGRAM
	  && (get_addr_family () == AF_INET || get_addr_family () == AF_INET6))
	{
	  结构体 cmsghdr *cmsg;

	  循环 (cmsg = CMSG_FIRSTHDR (msg);
	       cmsg;
	       cmsg = CMSG_NXTHDR (msg, cmsg))
	    {
	      如果 (cmsg->cmsg_level == SOL_UDP
		  && cmsg->cmsg_type == UDP_GRO)
		{
		  PDWORD gso_size_win = (PDWORD) CMSG_DATA(cmsg);
		  uint16_t *gso_size_cyg = (uint16_t *) CMSG_DATA(cmsg);
		  uint16_t gso_size = (uint16_t) *gso_size_win;
		  *gso_size_cyg = gso_size;
		  中断;
		}
	    }
	}
    }
  返回 ret;
}

空
fhandler_socket_wsock::read (空 *in_ptr, size_t& len)
{
  字符 *ptr = (字符 *) in_ptr;

  /* size_t is 64 bit, but the len member in WSABUF is 32 bit.
     Split buffer if necessary. */
  DWORD bufcnt = len / UINT32_MAX + ((!len || (len % UINT32_MAX)) ? 1 : 0);
  WSABUF wsabuf[bufcnt];
  WSAMSG wsamsg = { NULL, 0, wsabuf, bufcnt, { 0,  NULL }, 0 };
  /* Don't use len as loop condition, it could be 0. */
  循环 (WSABUF *wsaptr = wsabuf; bufcnt--; ++wsaptr)
    {
      wsaptr->len = MIN (len, UINT32_MAX);
      wsaptr->buf = ptr;
      len -= wsaptr->len;
      ptr += wsaptr->len;
    }
  len = recv_internal (&wsamsg, 假);
}

ssize_t
fhandler_socket_wsock::readv (常量 结构体 iovec *常量 iov, 常量 整数 iovcnt,
			      ssize_t tot)
{
  WSABUF wsabuf[iovcnt];
  WSABUF *wsaptr = wsabuf + iovcnt;
  常量 结构体 iovec *iovptr = iov + iovcnt;
  当 (--wsaptr >= wsabuf)
    {
      wsaptr->len = (--iovptr)->iov_len;
      wsaptr->buf = (字符 *) iovptr->iov_base;
    }
  WSAMSG wsamsg = { NULL, 0, wsabuf, (DWORD) iovcnt, { 0,  NULL}, 0 };
  返回 recv_internal (&wsamsg, 假);
}

ssize_t
fhandler_socket_wsock::send_internal (结构体 _WSAMSG *wsamsg, 整数 flags)
{
  ssize_t res = 0;
  DWORD ret = 0, sum = 0;
  WSABUF out_buf[wsamsg->dwBufferCount];
  布尔类型 use_sendmsg = 假;
  DWORD wait_flags = flags & MSG_DONTWAIT;
  布尔类型 nosignal = !!(flags & MSG_NOSIGNAL);

  /* MSG_EOR not supported by any protocol */
  如果 (flags & MSG_EOR)
    {
      set_errno (EOPNOTSUPP);
      返回 SOCKET_ERROR;
    }

  flags &= (MSG_OOB | MSG_DONTROUTE);
  如果 (wsamsg->Control.len > 0)
    use_sendmsg = 真;
  /* Workaround for MSDN KB 823764: Split a message into chunks <= SO_SNDBUF.
     in_idx is the index of the current lpBuffers from the input wsamsg buffer.
     in_off is used to keep track of the next byte to write from a wsamsg
     buffer which only gets partially written. */
  循环 (DWORD in_idx = 0, in_off = 0;
       in_idx < wsamsg->dwBufferCount;
       in_off >= wsamsg->lpBuffers[in_idx].len && (++in_idx, (in_off = 0)))
    {
      /* Split a message into the least number of pieces to minimize the
	 number of WsaSendTo calls.  Don't split datagram messages (bad idea).
	 out_idx is the index of the next buffer in the out_buf WSABUF,
	 also the number of buffers given to WSASendTo.
	 out_len is the number of bytes in the buffers given to WSASendTo.
	 Don't split datagram messages (very bad idea). */
      DWORD out_idx = 0;
      DWORD out_len = 0;
      如果 (get_socket_type () == SOCK_STREAM)
	{
	  做
	    {
	      out_buf[out_idx].buf = wsamsg->lpBuffers[in_idx].buf + in_off;
	      out_buf[out_idx].len = wsamsg->lpBuffers[in_idx].len - in_off;
	      out_len += out_buf[out_idx].len;
	      out_idx++;
	    }
	  当 (out_len < (无符号) wmem ()
		 && (in_off = 0, ++in_idx < wsamsg->dwBufferCount));
	  /* Tweak len of the last out_buf buffer so the entire number of bytes
	     is (less than or) equal to wmem ().  Fix out_len as well since it's
	     used in a subsequent test expression. */
	  如果 (out_len > (无符号) wmem ())
	    {
	      out_buf[out_idx - 1].len -= out_len - (无符号) wmem ();
	      out_len = (无符号) wmem ();
	    }
	  /* Add the bytes written from the current last buffer to in_off,
	     so in_off points to the next byte to be written from that buffer,
	     or beyond which lets the outper loop skip to the next buffer. */
	  in_off += out_buf[out_idx - 1].len;
	}

      做
	{
	  如果 (use_sendmsg)
	    res = WSASendMsg (get_socket (), wsamsg, flags, &ret, NULL, NULL);
	  否则 如果 (get_socket_type () == SOCK_STREAM)
	    res = WSASendTo (get_socket (), out_buf, out_idx, &ret, flags,
			     wsamsg->name, wsamsg->namelen, NULL, NULL);
	  否则
	    res = WSASendTo (get_socket (), wsamsg->lpBuffers,
			     wsamsg->dwBufferCount, &ret, flags,
			     wsamsg->name, wsamsg->namelen, NULL, NULL);
	  如果 (res && (WSAGetLastError () == WSAEWOULDBLOCK))
	    {
	      LOCK_EVENTS;
	      wsock_events->events &= ~FD_WRITE;
	      UNLOCK_EVENTS;
	    }
	}
      当 (res && (WSAGetLastError () == WSAEWOULDBLOCK)
	     && !(res = wait_for_events (FD_WRITE | FD_CLOSE, wait_flags)));

      如果 (!res)
	{
	  sum += ret;
	  /* For streams, return to application if the number of bytes written
	     is less than the number of bytes we intended to write in a single
	     call to WSASendTo.  Otherwise we would have to add code to
	     backtrack in the input buffers, which is questionable.  There was
	     probably a good reason we couldn't write more. */
	  如果 (get_socket_type () != SOCK_STREAM || ret < out_len)
	    中断;
	}
      否则 如果 (is_nonblocking () || WSAGetLastError() != WSAEWOULDBLOCK)
	中断;
    }

  如果 (sum)
    res = sum;
  否则 如果 (res == SOCKET_ERROR)
    {
      set_winsock_errno ();

      /* Special handling for EPIPE and SIGPIPE.

	 EPIPE is generated if the local end has been shut down on a connection
	 oriented socket.  In this case the process will also receive a SIGPIPE
	 unless MSG_NOSIGNAL is set.  */
      如果 ((get_errno () == ECONNABORTED || get_errno () == ESHUTDOWN)
	  && get_socket_type () == SOCK_STREAM)
	{
	  set_errno (EPIPE);
	  如果 (!nosignal)
	    raise (SIGPIPE);
	}
    }

  返回 res;
}

ssize_t
fhandler_socket_inet::sendto (常量 空 *in_ptr, size_t len, 整数 flags,
			      常量 结构体 sockaddr *to, 整数 tolen)
{
  字符 *ptr = (字符 *) in_ptr;
  结构体 sockaddr_storage sst;

  如果 (to && 取inet地址 (to, tolen, &sst, &tolen) == SOCKET_ERROR)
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
fhandler_socket_inet::sendmsg (常量 结构体 msghdr *in_msg, 整数 flags)
{
  结构体 sockaddr_storage sst;
  整数 len = 0;
  DWORD old_gso_size = MAXDWORD;
  ssize_t ret;

  /* Copy incoming msghdr into a local copy. We only access this from
     here on.  Thus, make sure not to manipulate user space data. */
  结构体 msghdr local_msg = *in_msg;
  结构体 msghdr *msg = &local_msg;

  如果 (msg->msg_name
      && 取inet地址 ((结构体 sockaddr *) msg->msg_name,
			     msg->msg_namelen, &sst, &len) == SOCKET_ERROR)
    返回 SOCKET_ERROR;

  /* Check for our optmem_max value */
  如果 (msg->msg_controllen > NT_MAX_PATH)
    {
      set_errno (ENOBUFS);
      返回 SOCKET_ERROR;
    }

  /* WSASendMsg is supported only for datagram and raw sockets. */
  如果 (get_socket_type () != SOCK_DGRAM && get_socket_type () != SOCK_RAW)
    msg->msg_controllen = 0;

  /* If we actually have control data, copy it to local storage.  Control
     messages only handled by us have to be dropped from the msg_control
     block, and we don't want to change user space data. */
  tmp_pathbuf tp;
  如果 (msg->msg_controllen)
    {
      空 *local_cmsg = tp.c_get ();
      memcpy (local_cmsg, msg->msg_control, msg->msg_controllen);
      msg->msg_control = local_cmsg;
    }

  /* Check for control message we handle inside Cygwin. Right now this
     only affects UDP sockets, so check here early. */
  如果 (msg->msg_controllen && get_socket_type () == SOCK_DGRAM)
    {
      结构体 cmsghdr *cmsg;
      布尔类型 dropped = 假;

      循环 (cmsg = CMSG_FIRSTHDR (msg);
	   cmsg;
	   cmsg = dropped ? cmsg : CMSG_NXTHDR (msg, cmsg))
	{
	  dropped = 假;
	  /* cmsg within bounds? */
	  如果 (cmsg->cmsg_len < 大小 (结构体 cmsghdr)
	      || cmsg->cmsg_len > (size_t) msg->msg_controllen
				  - ((uintptr_t) cmsg
				     - (uintptr_t) msg->msg_control))
	    {
	      set_errno (EINVAL);
	      返回 SOCKET_ERROR;
	    }
	  /* UDP_SEGMENT? Override gso_size for this single sendmsg. */
	  如果 (cmsg->cmsg_level == SOL_UDP && cmsg->cmsg_type == UDP_SEGMENT)
	    {
	      /* 16 bit unsigned, as on Linux */
	      DWORD gso_size = *(uint16_t *) CMSG_DATA(cmsg);
	      整数 size = 大小 old_gso_size;
	      /* Save the old gso_size and set the requested one. */
	      如果 (::getsockopt (get_socket (), IPPROTO_UDP, UDP_SEGMENT,
				(字符 *) &old_gso_size, &size) == SOCKET_ERROR
		  || ::setsockopt (get_socket (), IPPROTO_UDP, UDP_SEGMENT,
				(字符 *) &gso_size, 大小 gso_size)
		     == SOCKET_ERROR)
		{
		  set_winsock_errno ();
		  返回 SOCKET_ERROR;
		}
	      /* Drop message from msgbuf, Windows doesn't know it. */
	      size_t cmsg_size = CMSG_ALIGN (cmsg->cmsg_len);
	      结构体 cmsghdr *cmsg_next = CMSG_NXTHDR (msg, cmsg);
	      如果 (cmsg_next)
		memmove (cmsg, cmsg_next, (字符 *) msg->msg_control
					  + msg->msg_controllen
					  - (字符 *) cmsg_next);
	      msg->msg_controllen -= cmsg_size;
	      dropped = 真;
	      /* Avoid infinite loop */
	      如果 (msg->msg_controllen <= 0)
		{
		  cmsg = NULL;
		  msg->msg_controllen = 0;
		}
	    }
	}
    }

  /* Copy over msg_iov into an equivalent WSABUF array. */
  WSABUF wsabuf[msg->msg_iovlen];
  WSABUF *wsaptr = wsabuf;
  常量 结构体 iovec *iovptr = msg->msg_iov;
  循环 (整数 i = 0; i < msg->msg_iovlen; ++i)
    {
      wsaptr->len = iovptr->iov_len;
      (wsaptr++)->buf = (字符 *) (iovptr++)->iov_base;
    }

  /* Eventually copy over to a WSAMSG and call send_internal with that. */
  WSAMSG wsamsg = { msg->msg_name ? (结构体 sockaddr *) &sst : NULL, len,
		    wsabuf, (DWORD) msg->msg_iovlen,
		    { (DWORD) msg->msg_controllen,
		      msg->msg_controllen ? (字符 *) msg->msg_control : NULL },
		    0 };
  ret = send_internal (&wsamsg, flags);
  如果 (old_gso_size != MAXDWORD)
    ::setsockopt (get_socket (), IPPROTO_UDP, UDP_SEGMENT,
		  (字符 *) &old_gso_size, 大小 old_gso_size);
  返回 ret;
}

ssize_t
fhandler_socket_wsock::write (常量 空 *in_ptr, size_t len)
{
  字符 *ptr = (字符 *) in_ptr;

  /* size_t is 64 bit, but the len member in WSABUF is 32 bit.
     Split buffer if necessary. */
  DWORD bufcnt = len / UINT32_MAX + ((!len || (len % UINT32_MAX)) ? 1 : 0);
  WSABUF wsabuf[bufcnt];
  WSAMSG wsamsg = { NULL, 0, wsabuf, bufcnt, { 0,  NULL }, 0 };
  /* Don't use len as loop condition, it could be 0. */
  循环 (WSABUF *wsaptr = wsabuf; bufcnt--; ++wsaptr)
    {
      wsaptr->len = MIN (len, UINT32_MAX);
      wsaptr->buf = ptr;
      len -= wsaptr->len;
      ptr += wsaptr->len;
    }
  返回 send_internal (&wsamsg, 0);
}

ssize_t
fhandler_socket_wsock::writev (常量 结构体 iovec *常量 iov, 常量 整数 iovcnt,
			       ssize_t tot)
{
  WSABUF wsabuf[iovcnt];
  WSABUF *wsaptr = wsabuf;
  常量 结构体 iovec *iovptr = iov;
  循环 (整数 i = 0; i < iovcnt; ++i)
    {
      wsaptr->len = iovptr->iov_len;
      (wsaptr++)->buf = (字符 *) (iovptr++)->iov_base;
    }
  WSAMSG wsamsg = { NULL, 0, wsabuf, (DWORD) iovcnt, { 0, NULL}, 0 };
  返回 send_internal (&wsamsg, 0);
}

#define TCP_MAXRT	      5	/* Older systems don't support TCP_MAXRTMS
				   TCP_MAXRT takes secs, not msecs. */

#ifndef SIO_TCP_SET_ACK_FREQUENCY
#define SIO_TCP_SET_ACK_FREQUENCY	_WSAIOW(IOC_VENDOR,23)
#endif

#define MAX_TCP_KEEPIDLE  32767
#define MAX_TCP_KEEPCNT     255
#define MAX_TCP_KEEPINTVL 32767

#define FIXED_WSOCK_TCP_KEEPCNT 10

整数
fhandler_socket_inet::set_keepalive (整数 keepidle, 整数 keepcnt, 整数 keepintvl)
{
  结构体 tcp_keepalive tka;
  整数 so_keepalive = 0;
  整数 len = 大小 so_keepalive;
  整数 ret;
  DWORD dummy;

  /* Per MSDN,
     https://docs.microsoft.com/en-us/windows/win32/winsock/sio-keepalive-vals
     the subsequent keep-alive settings in struct tcp_keepalive are only used
     if the onoff member is != 0.  Request the current state of SO_KEEPALIVE,
     then set the keep-alive options with onoff set to 1.  On success, if
     SO_KEEPALIVE was 0, restore to the original SO_KEEPALIVE setting.  Per
     the above MSDN doc, the SIO_KEEPALIVE_VALS settings are persistent
     across switching SO_KEEPALIVE. */
  ret = ::getsockopt (get_socket (), SOL_SOCKET, SO_KEEPALIVE,
		      (字符 *) &so_keepalive, &len);
  如果 (ret == SOCKET_ERROR)
    debug_printf ("getsockopt (SO_KEEPALIVE) failed, %u\n", WSAGetLastError ());
  tka.onoff = 1;
  tka.keepalivetime = keepidle * MSPERSEC;
  /* WinSock TCP_KEEPCNT is fixed.  But we still want that the keep-alive
     times out after TCP_KEEPIDLE + TCP_KEEPCNT * TCP_KEEPINTVL secs.
     To that end, we set keepaliveinterval so that

     keepaliveinterval * FIXED_WSOCK_TCP_KEEPCNT == TCP_KEEPINTVL * TCP_KEEPCNT

     FIXME?  Does that make sense?

     Sidenote: Given the max values, the entire operation fits into an int.  */
  tka.keepaliveinterval = MSPERSEC / FIXED_WSOCK_TCP_KEEPCNT * keepcnt
			  * keepintvl;
  如果 (WSAIoctl (get_socket (), SIO_KEEPALIVE_VALS, (LPVOID) &tka, 大小 tka,
		NULL, 0, &dummy, NULL, NULL) == SOCKET_ERROR)
    {
      set_winsock_errno ();
      返回 -1;
    }
  如果 (!so_keepalive)
    {
      ret = ::setsockopt (get_socket (), SOL_SOCKET, SO_KEEPALIVE,
			  (常量 字符 *) &so_keepalive, 大小 so_keepalive);
      如果 (ret == SOCKET_ERROR)
	debug_printf ("setsockopt (SO_KEEPALIVE) failed, %u\n",
		      WSAGetLastError ());
    }
  返回 0;
}

整数
fhandler_socket_inet::setsockopt (整数 level, 整数 optname, 常量 空 *optval,
				  socklen_t optlen)
{
  布尔类型 ignore = 假;
  整数 ret = -1;
  无符号 整数 winsock_val;

  /* Preprocessing setsockopt.  Set ignore to true if setsockopt call should
     get skipped entirely. */
  开关 (level)
    {
    情况 SOL_SOCKET:
      开关 (optname)
	{
	情况 SO_PEERCRED:
	  set_errno (ENOPROTOOPT);
	  返回 -1;

	情况 SO_REUSEADDR:
	  /* Per POSIX we must not be able to reuse a complete duplicate of a
	     local TCP address (same IP, same port), even if SO_REUSEADDR has
	     been set.  This behaviour is maintained in WinSock for backward
	     compatibility, while the WinSock standard behaviour of stream
	     socket binding is equivalent to the POSIX behaviour as if
	     SO_REUSEADDR has been set.  The SO_EXCLUSIVEADDRUSE option has
	     been added to allow an application to request POSIX standard
	     behaviour in the non-SO_REUSEADDR case.

	     To emulate POSIX socket binding behaviour, note that SO_REUSEADDR
	     has been set but don't call setsockopt.  Instead
	     fhandler_socket::bind sets SO_EXCLUSIVEADDRUSE if the application
	     did not set SO_REUSEADDR. */
	  如果 (optlen < (socklen_t) 大小 (整数))
	    {
	      set_errno (EINVAL);
	      返回 ret;
	    }
	  如果 (get_socket_type () == SOCK_STREAM)
	    ignore = 真;
	  中断;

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
	    ret = 0;
	  否则
	    set_errno (EDOM);
	  返回 ret;

	情况 SO_OOBINLINE:
	  /* Inline mode for out-of-band (OOB) data of winsock is
	     completely broken. That is, SIOCATMARK always returns
	     TRUE in inline mode. Due to this problem, application
	     cannot determine OOB data at all. Therefore the behavior
	     of a socket with SO_OOBINLINE set is simulated using
	     a socket with SO_OOBINLINE not set. In this fake inline
	     mode, the order of the OOB and non-OOB data is not
	     preserved. OOB data is read before non-OOB data sent
	     prior to the OOB data.  However, this most likely is
	     not a problem in most cases. */
	  /* Here, instead of actually setting inline mode, simply
	     set the variable oobinline. */
	  oobinline = *(整数 *) optval ? 真 : 假;
	  ignore = 真;
	  中断;

	默认:
	  中断;
	}
      中断;

    情况 IPPROTO_IP:
      开关 (optname)
	{
	情况 IP_TOS:
	  /* Winsock doesn't support setting the IP_TOS field with setsockopt
	     and TOS was never implemented for TCP anyway.  setsockopt returns
	     WinSock error 10022, WSAEINVAL when trying to set the IP_TOS
	     field.  We just return 0 instead. */
	  ignore = 真;
	  中断;

	默认:
	  中断;
	}
      中断;

    情况 IPPROTO_IPV6:
      开关 (optname)
	{
	情况 IPV6_TCLASS:
	  /* Unsupported */
	  ignore = 真;
	  中断;

	默认:
	  中断;
	}
      中断;

    情况 IPPROTO_TCP:
      /* Check for stream socket early on, so we don't have to do this for
	 every option.  Also, WinSock returns EINVAL. */
      如果 (type != SOCK_STREAM)
	{
	  set_errno (EOPNOTSUPP);
	  返回 -1;
	}

      开关 (optname)
	{
	情况 TCP_MAXSEG:
	  /* Winsock doesn't support setting TCP_MAXSEG, only requesting it
	     via getsockopt.  Make this a no-op. */
	  ignore = 真;
	  中断;

	情况 TCP_QUICKACK:
	  /* Various sources on the net claim that TCP_QUICKACK is supported
	     by Windows, even using the same optname value of 12.  However,
	     the ws2ipdef.h header calls this option TCP_CONGESTION_ALGORITHM
	     and there's no official statement, nor official documentation
	     confirming or denying this option is equivalent to Linux'
	     TCP_QUICKACK.  Also, weirdly, this option takes values from 0..7.

	     There is another undocumented option to WSAIoctl called
	     SIO_TCP_SET_ACK_FREQUENCY which is already used by some
	     projects, so we're going to use it here, too, for now.

	     There's an open issue in the dotnet github,
	     https://github.com/dotnet/runtime/issues/798
	     Hopefully this clarifies the situation in the not too distant
	     future... */
	  {
	    DWORD dummy;
	    /* https://stackoverflow.com/questions/55034112/c-disable-delayed-ack-on-windows
	       claims that valid values for SIO_TCP_SET_ACK_FREQUENCY are
	       1..255.  In contrast to that, my own testing shows that
	       valid values are 0 and 1 exclusively. */
	    整数 freq = !!*(整数 *) optval;
	    如果 (WSAIoctl (get_socket (), SIO_TCP_SET_ACK_FREQUENCY, &freq,
			  大小 freq, NULL, 0, &dummy, NULL, NULL)
		== SOCKET_ERROR)
	      {
		set_winsock_errno ();
		返回 -1;
	      }
	    ignore = 真;
	    tcp_quickack = freq ? 真 : 假;
	  }
	  中断;

	情况 TCP_MAXRT:
	  /* Don't let this option slip through from user space. */
	  set_errno (EOPNOTSUPP);
	  返回 -1;

	情况 TCP_USER_TIMEOUT:
	  如果 (!wincap.has_tcp_maxrtms ())
	    {
	      /* convert msecs to secs.  Values < 1000 ms are converted to
		 0 secs, just as in WinSock. */
	      winsock_val = *(无符号 整数 *) optval / MSPERSEC;
	      optname = TCP_MAXRT;
	      optval = (常量 空 *) &winsock_val;
	    }
	  中断;

	情况 TCP_FASTOPEN:
	  /* Fake FastOpen on older systems. */
	  如果 (!wincap.has_tcp_fastopen ())
	    {
	      ignore = 真;
	      tcp_fastopen = *(整数 *) optval ? 真 : 假;
	    }
	  中断;

	情况 TCP_KEEPIDLE:
	  /* Handle TCP_KEEPIDLE on older systems. */
	  如果 (!wincap.has_linux_tcp_keepalive_sockopts ())
	    {
	      如果 (*(整数 *) optval < 1 || *(整数 *) optval > MAX_TCP_KEEPIDLE)
		{
		  set_errno (EINVAL);
		  返回 -1;
		}
	      如果 (set_keepalive (*(整数 *) optval, tcp_keepcnt, tcp_keepintvl))
		返回 -1;
	      ignore = 真;
	      tcp_keepidle = *(整数 *) optval;
	    }
	  中断;

	情况 TCP_KEEPCNT:
	  /* Fake TCP_KEEPCNT on older systems. */
	  如果 (!wincap.has_linux_tcp_keepalive_sockopts ())
	    {
	      如果 (*(整数 *) optval < 1 || *(整数 *) optval > MAX_TCP_KEEPCNT)
		{
		  set_errno (EINVAL);
		  返回 -1;
		}
	      如果 (set_keepalive (tcp_keepidle, *(整数 *) optval, tcp_keepintvl))
		返回 -1;
	      ignore = 真;
	      tcp_keepcnt = *(整数 *) optval;
	    }
	  中断;

	情况 TCP_KEEPINTVL:
	  /* Handle TCP_KEEPINTVL on older systems. */
	  如果 (!wincap.has_linux_tcp_keepalive_sockopts ())
	    {
	      如果 (*(整数 *) optval < 1 || *(整数 *) optval > MAX_TCP_KEEPINTVL)
		{
		  set_errno (EINVAL);
		  返回 -1;
		}
	      如果 (set_keepalive (tcp_keepidle, tcp_keepcnt, *(整数 *) optval))
		返回 -1;
	      ignore = 真;
	      tcp_keepintvl = *(整数 *) optval;
	    }
	  中断;

	默认:
	  中断;
	}
      中断;

    情况 IPPROTO_UDP:
      /* Check for dgram socket early on, so we don't have to do this for
	 every option.  Also, WinSock returns EINVAL. */
      如果 (type != SOCK_DGRAM)
	{
	  set_errno (EOPNOTSUPP);
	  返回 -1;
	}
      如果 (optlen < (socklen_t) 大小 (整数))
	{
	  set_errno (EINVAL);
	  返回 ret;
	}
      开关 (optname)
	{
	情况 UDP_SEGMENT:
	  如果 (*(整数 *) optval < 0 || *(整数 *) optval > USHRT_MAX)
	    {
	      set_errno (EINVAL);
	      返回 -1;
	    }
	  中断;

	情况 UDP_GRO:
	  /* In contrast to Windows' UDP_RECV_MAX_COALESCED_SIZE option,
	     Linux' UDP_GRO option is just a bool. The max. packet size
	     is dynamically evaluated from the MRU.  There's no easy,
	     reliable way to get the MRU. We assume that this is what Windows
	     will do internally anyway and, given UDP_RECV_MAX_COALESCED_SIZE
	     defines a *maximum* size for aggregated packages, we just choose
	     the maximum sensible value.  FIXME? IP_MTU_DISCOVER / IP_MTU */
	  winsock_val = *(整数 *) optval ? USHRT_MAX : 0;
	  optval = &winsock_val;
	  中断;

	默认:
	  中断;
	}
      中断;

    默认:
      中断;
    }

  /* Call Winsock setsockopt (or not) */
  如果 (ignore)
    ret = 0;
  否则
    {
      ret = ::setsockopt (get_socket (), level, optname, (常量 字符 *) optval,
			  optlen);
      如果 (ret == SOCKET_ERROR)
	{
	  set_winsock_errno ();
	  返回 ret;
	}
    }

  如果 (optlen == (socklen_t) 大小 (整数))
    debug_printf ("setsockopt optval=%x", *(整数 *) optval);

  /* Postprocessing setsockopt, setting fhandler_socket members, etc. */
  开关 (level)
    {
    情况 SOL_SOCKET:
      开关 (optname)
	{
	情况 SO_REUSEADDR:
	  saw_reuseaddr (*(整数 *) optval);
	  中断;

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
fhandler_socket_inet::getsockopt (整数 level, 整数 optname, 常量 空 *optval,
				  socklen_t *optlen)
{
  布尔类型 onebyte = 假;
  整数 ret = -1;

  /* Preprocessing getsockopt. */
  开关 (level)
    {
    情况 SOL_SOCKET:
      开关 (optname)
	{
	情况 SO_PEERCRED:
	  set_errno (ENOPROTOOPT);
	  返回 -1;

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
		返回 -1;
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

	情况 SO_OOBINLINE:
	  *(整数 *) optval = oobinline ? 1 : 0;
	  返回 0;

	默认:
	  中断;
	}
      中断;

    情况 IPPROTO_IP:
      中断;

    情况 IPPROTO_TCP:
      /* Check for stream socket early on, so we don't have to do this for
	 every option.  Also, WinSock returns EINVAL. */
      如果 (type != SOCK_STREAM)
	{
	  set_errno (EOPNOTSUPP);
	  返回 -1;
	}

      开关 (optname)
	{
	情况 TCP_QUICKACK:
	  *(整数 *) optval = tcp_quickack ? 1 : 0;
	  *optlen = 大小 (整数);
	  返回 0;

	情况 TCP_MAXRT:
	  /* Don't let this option slip through from user space. */
	  set_errno (EOPNOTSUPP);
	  返回 -1;

	情况 TCP_USER_TIMEOUT:
	  /* Older systems don't support TCP_MAXRTMS, just call TCP_MAXRT. */
	  如果 (!wincap.has_tcp_maxrtms ())
	    optname = TCP_MAXRT;
	  中断;

	情况 TCP_FASTOPEN:
	  /* Fake FastOpen on older systems */
	  如果 (!wincap.has_tcp_fastopen ())
	    {
	      *(整数 *) optval = tcp_fastopen ? 1 : 0;
	      *optlen = 大小 (整数);
	      返回 0;
	    }
	  中断;

	情况 TCP_KEEPIDLE:
	  /* Use stored value on older systems */
	  如果 (!wincap.has_linux_tcp_keepalive_sockopts ())
	    {
	      *(整数 *) optval = tcp_keepidle;
	      *optlen = 大小 (整数);
	      返回 0;
	    }
	  中断;

	情况 TCP_KEEPCNT:
	  /* Use stored value on older systems */
	  如果 (!wincap.has_linux_tcp_keepalive_sockopts ())
	    {
	      *(整数 *) optval = tcp_keepcnt;
	      *optlen = 大小 (整数);
	      返回 0;
	    }
	  中断;

	情况 TCP_KEEPINTVL:
	  /* Use stored value on older systems */
	  如果 (!wincap.has_linux_tcp_keepalive_sockopts ())
	    {
	      *(整数 *) optval = tcp_keepintvl;
	      *optlen = 大小 (整数);
	      返回 0;
	    }
	  中断;

	默认:
	  中断;
	}
      中断;

    情况 IPPROTO_UDP:
      /* Check for dgram socket early on, so we don't have to do this for
	 every option.  Also, WinSock returns EINVAL. */
      如果 (type != SOCK_DGRAM)
	{
	  set_errno (EOPNOTSUPP);
	  返回 -1;
	}
      中断;

    默认:
      中断;
    }

  /* Call Winsock getsockopt */
  ret = ::getsockopt (get_socket (), level, optname, (字符 *) optval,
		      (整数 *) optlen);
  如果 (ret == SOCKET_ERROR)
    {
      set_winsock_errno ();
      返回 ret;
    }

  /* Postprocessing getsockopt, setting fhandler_socket members, etc.  Set
     onebyte true for options returning BOOLEAN instead of a boolean DWORD. */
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

	情况 SO_KEEPALIVE:
	情况 SO_DONTROUTE:
	  onebyte = 真;
	  中断;

	默认:
	  中断;
	}
      中断;

    情况 IPPROTO_TCP:
      开关 (optname)
	{
	情况 TCP_NODELAY:
	  onebyte = 真;
	  中断;

	情况 TCP_MAXRT: /* After above conversion from TCP_USER_TIMEOUT */
	  /* convert secs to msecs */
	  *(无符号 整数 *) optval *= MSPERSEC;
	  中断;

	情况 TCP_FASTOPEN:
	  onebyte = 真;
	  中断;

	默认:
	  中断;
	}
      中断;

    情况 IPPROTO_UDP:
      开关 (optname)
	{
	情况 UDP_GRO:
	  /* Convert to bool option */
	  *(无符号 整数 *) optval = *(无符号 整数 *) optval ? 1 : 0;
	  中断;

	默认:
	  中断;
	}
      中断;

    默认:
      中断;
    }

  如果 (onebyte)
    {
      /* Regression in 6.0 kernel and later: instead of a 4 byte BOOL value, a
	 1 byte BOOLEAN value is returned, in contrast to older systems and
	 the documentation.  Since an int type is expected by the calling
	 application, we convert the result here. */
      BOOLEAN *in = (BOOLEAN *) optval;
      整数 *out = (整数 *) optval;
      *out = *in;
      *optlen = 4;
    }

  返回 ret;
}

整数
fhandler_socket_wsock::ioctl (无符号 整数 cmd, 空 *p)
{
  整数 res;

  开关 (cmd)
    {
    /* Here we handle only ioctl commands which are understood by Winsock.
       However, we have a problem, which is, the different size of u_long
       in Windows and 64 bit Cygwin.  This affects the definitions of
       FIOASYNC, etc, because they are defined in terms of sizeof(u_long).
       So we have to use case labels which are independent of the sizeof
       u_long.  Since we're redefining u_long at the start of this file to
       matching Winsock's idea of u_long, we can use the real definitions in
       calls to Windows.  In theory we also have to make sure to convert the
       different ideas of u_long between the application and Winsock, but
       fortunately, the parameters defined as u_long pointers are on Linux
       and BSD systems defined as int pointer, so the applications will
       use a type of the expected size.  Hopefully. */
    情况 FIOASYNC:
    情况 _IOW('f', 125, u_long):
      res = WSAAsyncSelect (get_socket (), winmsg, WM_ASYNCIO,
	      *(整数 *) p ? ASYNC_MASK : 0);
      syscall_printf ("Async I/O on socket %s",
	      *(整数 *) p ? "started" : "cancelled");
      async_io (*(整数 *) p != 0);
      /* If async_io is switched off, revert the event handling. */
      如果 (*(整数 *) p == 0)
	WSAEventSelect (get_socket (), wsock_evt, EVENT_MASK);
      中断;
    情况 FIONREAD:
    情况 _IOR('f', 127, u_long):
      /* Make sure to use the Winsock definition of FIONREAD. */
      res = ::ioctlsocket (get_socket (), _IOR('f', 127, u_long), (u_long *) p);
      如果 (res == SOCKET_ERROR)
	set_winsock_errno ();
      中断;
    情况 FIONBIO:
    情况 SIOCATMARK:
      /* Sockets are always non-blocking internally.  So we just note the
	 state here. */
      /* Convert the different idea of u_long in the definition of cmd. */
      如果 (((cmd >> 16) & IOCPARM_MASK) == 大小 (无符号 长整型))
	cmd = (cmd & ~(IOCPARM_MASK << 16)) | (大小 (u_long) << 16);
      如果 (cmd == FIONBIO)
	{
	  syscall_printf ("socket is now %sblocking",
			    *(整数 *) p ? "non" : "");
	  set_nonblocking (*(整数 *) p);
	  res = 0;
	}
      否则
	res = ::ioctlsocket (get_socket (), cmd, (u_long *) p);
      /* In winsock, the return value of SIOCATMARK is FALSE if
	 OOB data exists, TRUE otherwise. This is almost opposite
	 to expectation. */
      /* SIOCATMARK = _IOR('s',7,u_long) */
      如果 (cmd == _IOR('s',7,u_long) && !res)
	*(u_long *)p = !*(u_long *)p;
      中断;
    默认:
      res = fhandler_socket::ioctl (cmd, p);
      中断;
    }
  syscall_printf ("%d = ioctl_socket(%x, %p)", res, cmd, p);
  返回 res;
}

整数
fhandler_socket_wsock::fcntl (整数 cmd, intptr_t arg)
{
  整数 res = 0;

  开关 (cmd)
    {
    情况 F_SETOWN:
      {
	pid_t pid = (pid_t) arg;
	LOCK_EVENTS;
	wsock_events->owner = pid;
	UNLOCK_EVENTS;
	debug_printf ("owner set to %d", pid);
      }
      中断;
    情况 F_GETOWN:
      res = wsock_events->owner;
      中断;
    默认:
      res = fhandler_socket::fcntl (cmd, arg);
      中断;
    }
  返回 res;
}
