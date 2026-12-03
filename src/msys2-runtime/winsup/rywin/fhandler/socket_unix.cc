/* fhandler_socket_unix.cc.

   See fhandler.h for a description of the fhandler classes.

   This file is part of Cygwin.

   This software is a copyrighted work licensed under the terms of the
   Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
   details. */

#include "winsup.h"

GUID __cygwin_socket_guid = {
  .Data1 = 0xefc1714d,
  .Data2 = 0x7b19,
  .Data3 = 0x4407,
  .Data4 = { 0xba, 0xb3, 0xc5, 0xb1, 0xf9, 0x2c, 0xb8, 0x8c }
};

#ifdef __WITH_AF_UNIX

#include <w32api/winioctl.h>
#include <asm/byteorder.h>
#include <unistd.h>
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
#include "shared_info.h"
#include "ntdll.h"
#include "miscfuncs.h"
#include "tls_pbuf.h"

/*
   Abstract socket:

     An abstract socket is represented by a symlink in the native
     NT namespace, within the Cygwin subdir in BasedNamedObjects.
     So it's globally available but only exists as long as at least on
     descriptor on the socket is open, as desired.

     The name of the symlink is: "af-unix-<sun_path>"

     <sun_path> is the transposed sun_path string, including the leading
     NUL.  The transposition is simplified in that it uses every byte
     in the valid sun_path name as is, no extra multibyte conversion.
     The content of the symlink is the basename of the underlying pipe.

  Named socket:

    A named socket is represented by a reparse point with a Cygwin-specific
    tag and GUID.  The GenericReparseBuffer content is the basename of the
    underlying pipe.

  Pipe:

    The pipe is named \\.\pipe\cygwin-<installation_key>-unix-[sd]-<uniq_id>

    - <installation_key> is the 8 byte hex Cygwin installation key
    - [sd] is s for SOCK_STREAM, d for SOCK_DGRAM
    - <uniq_id> is an 8 byte hex unique number

   Note: We use MAX_PATH below for convenience where sufficient.  It's
   big enough to hold sun_paths as well as pipe names as well as packet
   headers etc., so we don't have to use tmp_pathbuf as often.

   Every packet sent to a peer is a combination of the socket name of the
   local socket, the ancillary data, and the actual user data.  The data
   is always sent in this order.  The header contains length information
   for the entire packet, as well as for all three data blocks.  The
   combined maximum size of a packet is 64K, including the header.

   A connecting, bound STREAM socket sends it's local sun_path once after
   a successful connect.  An already connected socket also sends its local
   sun_path after a successful bind (border case, but still...).  These
   packages don't contain any other data (cmsg_len == 0, data_len == 0).

   A bound DGRAM socket sends its sun_path with each sendmsg/sendto.
*/
类 af_unix_pkt_hdr_t
{
 公开:
  uint16_t	pckt_len;	/* size of packet including header	*/
  布尔类型		admin_pkg : 1;	/* admin packets are marked as such	*/
  shut_state	shut_info : 2;	/* _SHUT_RECV /_SHUT_SEND.		*/
  uint8_t	name_len;	/* size of name, a sockaddr_un		*/
  uint16_t	cmsg_len;	/* size of ancillary data block		*/
  uint16_t	data_len;	/* size of user data			*/

  af_unix_pkt_hdr_t (布尔类型 a, shut_state s, uint8_t n, uint16_t c, uint16_t d)
    { init (a, s, n, c, d); }
  空 init (布尔类型 a, shut_state s, uint8_t n, uint16_t c, uint16_t d)
    {
      admin_pkg = a;
      shut_info = s;
      name_len = n;
      cmsg_len = c;
      data_len = d;
      pckt_len = 大小 (*这个) + name_len + cmsg_len + data_len;
    }
};

#define AF_UNIX_PKT_OFFSETOF_NAME(phdr)	\
	(sizeof (af_unix_pkt_hdr_t))
#define AF_UNIX_PKT_OFFSETOF_CMSG(phdr)	\
	(sizeof (af_unix_pkt_hdr_t) + (phdr)->name_len)
#define AF_UNIX_PKT_OFFSETOF_DATA(phdr)	\
	({ \
	   af_unix_pkt_hdr_t *_p = phdr; \
	   sizeof (af_unix_pkt_hdr_t) + (_p)->name_len + (_p)->cmsg_len; \
	})
#define AF_UNIX_PKT_NAME(phdr) \
	({ \
	   af_unix_pkt_hdr_t *_p = phdr; \
	   (struct sockaddr_un *)(((PBYTE)(_p)) \
				  + AF_UNIX_PKT_OFFSETOF_NAME (_p)); \
	})
#define AF_UNIX_PKT_CMSG(phdr) \
	({ \
	   af_unix_pkt_hdr_t *_p = phdr; \
	   (struct cmsghdr *)(((PBYTE)(_p)) + AF_UNIX_PKT_OFFSETOF_CMSG (_p)); \
	})
#define AF_UNIX_PKT_DATA(phdr) \
	({ \
	   af_unix_pkt_hdr_t _p = phdr; \
	   (void *)(((PBYTE)(_p)) + AF_UNIX_PKT_OFFSETOF_DATA (_p)); \
	})

/* Some error conditions on pipes have multiple status codes, unfortunately. */
#define STATUS_PIPE_NO_INSTANCE_AVAILABLE(status)	\
		({ NTSTATUS _s = (status); \
		   _s == STATUS_INSTANCE_NOT_AVAILABLE \
		   || _s == STATUS_PIPE_NOT_AVAILABLE \
		   || _s == STATUS_PIPE_BUSY; })

#define STATUS_PIPE_IS_CLOSING(status)	\
		({ NTSTATUS _s = (status); \
		   _s == STATUS_PIPE_CLOSING \
		   || _s == STATUS_PIPE_EMPTY; })

#define STATUS_PIPE_INVALID(status) \
		({ NTSTATUS _s = (status); \
		   _s == STATUS_INVALID_INFO_CLASS \
		   || _s == STATUS_INVALID_PIPE_STATE \
		   || _s == STATUS_INVALID_READ_MODE; })

#define STATUS_PIPE_MORE_DATA(status) \
		({ NTSTATUS _s = (status); \
		   _s == STATUS_BUFFER_OVERFLOW \
		   || _s == STATUS_MORE_PROCESSING_REQUIRED; })

/* Default timeout value of connect: 20 secs, as on Linux. */
#define AF_UNIX_CONNECT_TIMEOUT (-20 * NS100PERSEC)

空
sun_name_t::set (常量 结构体 sockaddr_un *name, socklen_t namelen)
{
  如果 (namelen < 0)
    namelen = 0;
  un_len = namelen < (__socklen_t) 大小 un ? namelen : 大小 un;
  un.sun_family = AF_UNIX;
  如果 (name && un_len)
    memcpy (&un, name, un_len);
  _nul[un_len] = '\0';
}

静态 HANDLE
创建事件 ()
{
  NTSTATUS status;
  OBJECT_ATTRIBUTES attr;
  HANDLE evt = NULL;

  InitializeObjectAttributes (&attr, NULL, 0, NULL, NULL);
  status = NtCreateEvent (&evt, EVENT_ALL_ACCESS, &attr,
			  NotificationEvent, FALSE);
  如果 (!NT_SUCCESS (status))
    __seterrno_from_nt_status (status);
  返回 evt;
}

/* Called from socket, socketpair, accept4 */
整数
fhandler_socket_unix::create_shmem ()
{
  HANDLE sect;
  OBJECT_ATTRIBUTES attr;
  NTSTATUS status;
  LARGE_INTEGER size = { .QuadPart = 大小 (af_unix_shmem_t) };
  SIZE_T viewsize = 大小 (af_unix_shmem_t);
  PVOID addr = NULL;

  InitializeObjectAttributes (&attr, NULL, OBJ_INHERIT, NULL, NULL);
  status = NtCreateSection (&sect, STANDARD_RIGHTS_REQUIRED | SECTION_QUERY
				   | SECTION_MAP_READ | SECTION_MAP_WRITE,
			    &attr, &size, PAGE_READWRITE, SEC_COMMIT, NULL);
  如果 (!NT_SUCCESS (status))
    {
      __seterrno_from_nt_status (status);
      返回 -1;
    }
  status = NtMapViewOfSection (sect, NtCurrentProcess (), &addr, 0, viewsize,
			       NULL, &viewsize, ViewShare, 0, PAGE_READWRITE);
  如果 (!NT_SUCCESS (status))
    {
      NtClose (sect);
      __seterrno_from_nt_status (status);
      返回 -1;
    }
  shmem_handle = sect;
  shmem = (af_unix_shmem_t *) addr;
  返回 0;
}

/* Called from dup, fixup_after_fork.  Expects shmem_handle to be
   valid. */
整数
fhandler_socket_unix::reopen_shmem ()
{
  NTSTATUS status;
  SIZE_T viewsize = PAGESIZE;
  PVOID addr = NULL;

  status = NtMapViewOfSection (shmem_handle, NtCurrentProcess (), &addr, 0,
			       PAGESIZE, NULL, &viewsize, ViewShare, 0,
			       PAGE_READWRITE);
  如果 (!NT_SUCCESS (status))
    {
      __seterrno_from_nt_status (status);
      返回 -1;
    }
  shmem = (af_unix_shmem_t *) addr;
  返回 0;
}

/* Character length of pipe name, excluding trailing NUL. */
#define CYGWIN_PIPE_SOCKET_NAME_LEN     47

/* Character position encoding the socket type in a pipe name. */
#define CYGWIN_PIPE_SOCKET_TYPE_POS	29

空
fhandler_socket_unix::gen_pipe_name ()
{
  WCHAR pipe_name_buf[CYGWIN_PIPE_SOCKET_NAME_LEN + 1];
  UNICODE_STRING pipe_name;

  __small_swprintf (pipe_name_buf, L"cygwin-%S-unix-%C-%016_X",
		    &cygheap->installation_key,
		    get_type_char (),
		    get_unique_id ());
  RtlInitUnicodeString (&pipe_name, pipe_name_buf);
  pc.set_nt_native_path (&pipe_name);
}

HANDLE
fhandler_socket_unix::create_abstract_link (常量 sun_name_t *sun,
					    PUNICODE_STRING pipe_name)
{
  WCHAR name[MAX_PATH];
  OBJECT_ATTRIBUTES attr;
  NTSTATUS status;
  UNICODE_STRING uname;
  HANDLE fh = NULL;

  PWCHAR p = wcpcpy (name, L"af-unix-");
  /* NUL bytes have no special meaning in an abstract socket name, so
     we assume iso-8859-1 for simplicity and transpose the string.
     transform_chars_af_unix is doing just that. */
  p = transform_chars_af_unix (p, sun->un.sun_path, sun->un_len);
  *p = L'\0';
  RtlInitUnicodeString (&uname, name);
  InitializeObjectAttributes (&attr, &uname, OBJ_CASE_INSENSITIVE,
			      get_shared_parent_dir (), NULL);
  /* Fill symlink with name of pipe */
  status = NtCreateSymbolicLinkObject (&fh, SYMBOLIC_LINK_ALL_ACCESS,
				       &attr, pipe_name);
  如果 (!NT_SUCCESS (status))
    {
      如果 (status == STATUS_OBJECT_NAME_EXISTS
	  || status == STATUS_OBJECT_NAME_COLLISION)
	set_errno (EADDRINUSE);
      否则
	__seterrno_from_nt_status (status);
    }
  返回 fh;
}

结构体 rep_pipe_name_t
{
  USHORT Length;
  WCHAR  PipeName[1];
};

HANDLE
fhandler_socket_unix::create_reparse_point (常量 sun_name_t *sun,
					    PUNICODE_STRING pipe_name)
{
  ULONG access;
  HANDLE old_trans = NULL, trans = NULL;
  OBJECT_ATTRIBUTES attr;
  IO_STATUS_BLOCK io;
  NTSTATUS status;
  HANDLE fh = NULL;
  PREPARSE_GUID_DATA_BUFFER rp;
  rep_pipe_name_t *rep_pipe_name;

  常量 DWORD data_len = offsetof (rep_pipe_name_t, PipeName)
			 + pipe_name->Length + 大小 (WCHAR);

  path_conv pc (sun->un.sun_path, PC_SYM_FOLLOW);
  如果 (pc.error)
    {
      set_errno (pc.error);
      返回 NULL;
    }
  如果 (pc.exists ())
    {
      set_errno (EADDRINUSE);
      返回 NULL;
    }
 /* We will overwrite the DACL after the call to NtCreateFile.  This
    requires READ_CONTROL and WRITE_DAC access, otherwise get_file_sd
    and set_file_sd both have to open the file again.
    FIXME: On remote NTFS shares open sometimes fails because even the
    creator of the file doesn't have the right to change the DACL.
    I don't know what setting that is or how to recognize such a share,
    so for now we don't request WRITE_DAC on remote drives. */
  access = DELETE | FILE_GENERIC_WRITE;
  如果 (!pc.isremote ())
    access |= READ_CONTROL | WRITE_DAC | WRITE_OWNER;
  如果 ((pc.fs_flags () & FILE_SUPPORTS_TRANSACTIONS))
    start_transaction (old_trans, trans);

retry_after_transaction_error:
  status = NtCreateFile (&fh, DELETE | FILE_GENERIC_WRITE,
			 pc.get_object_attr (attr, sec_none_nih), &io,
			 NULL, FILE_ATTRIBUTE_NORMAL, 0, FILE_CREATE,
			 FILE_SYNCHRONOUS_IO_NONALERT
			 | FILE_NON_DIRECTORY_FILE
			 | FILE_OPEN_FOR_BACKUP_INTENT
			 | FILE_OPEN_REPARSE_POINT,
			 NULL, 0);
  如果 (NT_TRANSACTIONAL_ERROR (status) && trans)
    {
      stop_transaction (status, old_trans, trans);
      跳转 retry_after_transaction_error;
    }

  如果 (!NT_SUCCESS (status))
    {
      如果 (io.Information == FILE_EXISTS)
	set_errno (EADDRINUSE);
      否则
	__seterrno_from_nt_status (status);
      跳转 out;
    }
  rp = (PREPARSE_GUID_DATA_BUFFER)
       alloca (REPARSE_GUID_DATA_BUFFER_HEADER_SIZE + data_len);
  rp->ReparseTag = IO_REPARSE_TAG_CYGUNIX;
  rp->ReparseDataLength = data_len;
  rp->Reserved = 0;
  memcpy (&rp->ReparseGuid, CYGWIN_SOCKET_GUID, 大小 (GUID));
  rep_pipe_name = (rep_pipe_name_t *) rp->GenericReparseBuffer.DataBuffer;
  rep_pipe_name->Length = pipe_name->Length;
  memcpy (rep_pipe_name->PipeName, pipe_name->Buffer, pipe_name->Length);
  rep_pipe_name->PipeName[pipe_name->Length / 大小 (WCHAR)] = L'\0';
  status = NtFsControlFile (fh, NULL, NULL, NULL, &io,
			    FSCTL_SET_REPARSE_POINT, rp,
			    REPARSE_GUID_DATA_BUFFER_HEADER_SIZE
			    + rp->ReparseDataLength, NULL, 0);
  如果 (NT_SUCCESS (status))
    {
      mode_t perms = (S_IRWXU | S_IRWXG | S_IRWXO) & ~cygheap->umask;
      set_created_file_access (fh, pc, perms);
      NtClose (fh);
      /* We don't have to keep the file open, but the caller needs to
         get a value != NULL to know the file creation went fine. */
      fh = INVALID_HANDLE_VALUE;
    }
  否则 如果 (!trans)
    {
      FILE_DISPOSITION_INFORMATION fdi = { TRUE };

      __seterrno_from_nt_status (status);
      status = NtSetInformationFile (fh, &io, &fdi, 大小 fdi,
				     FileDispositionInformation);
      如果 (!NT_SUCCESS (status))
	debug_printf ("Setting delete dispostion failed, status = %y",
		      status);
      NtClose (fh);
      fh = NULL;
    }

out:
  如果 (trans)
    stop_transaction (status, old_trans, trans);
  返回 fh;
}

HANDLE
fhandler_socket_unix::create_file (常量 sun_name_t *sun)
{
  如果 (sun->un_len <= (socklen_t) 大小 (sa_family_t)
      || (sun->un_len == 3 && sun->un.sun_path[0] == '\0'))
    {
      set_errno (EINVAL);
      返回 NULL;
    }
  如果 (sun->un.sun_path[0] == '\0')
    返回 create_abstract_link (sun, pc.get_nt_native_path ());
  返回 create_reparse_point (sun, pc.get_nt_native_path ());
}

整数
fhandler_socket_unix::open_abstract_link (sun_name_t *sun,
					  PUNICODE_STRING pipe_name)
{
  WCHAR name[MAX_PATH];
  OBJECT_ATTRIBUTES attr;
  NTSTATUS status;
  UNICODE_STRING uname;
  HANDLE fh;

  PWCHAR p = wcpcpy (name, L"af-unix-");
  p = transform_chars_af_unix (p, sun->un.sun_path, sun->un_len);
  *p = L'\0';
  RtlInitUnicodeString (&uname, name);
  InitializeObjectAttributes (&attr, &uname, OBJ_CASE_INSENSITIVE,
			      get_shared_parent_dir (), NULL);
  status = NtOpenSymbolicLinkObject (&fh, SYMBOLIC_LINK_QUERY, &attr);
  如果 (!NT_SUCCESS (status))
    {
      __seterrno_from_nt_status (status);
      返回 -1;
    }
  如果 (pipe_name)
    status = NtQuerySymbolicLinkObject (fh, pipe_name, NULL);
  NtClose (fh);
  如果 (pipe_name)
    {
      如果 (!NT_SUCCESS (status))
	{
	  __seterrno_from_nt_status (status);
	  返回 -1;
	}
      /* Enforce NUL-terminated pipe name. */
      pipe_name->Buffer[pipe_name->Length / 大小 (WCHAR)] = L'\0';
    }
  返回 0;
}

整数
fhandler_socket_unix::open_reparse_point (sun_name_t *sun,
					  PUNICODE_STRING pipe_name)
{
  NTSTATUS status;
  HANDLE fh;
  OBJECT_ATTRIBUTES attr;
  IO_STATUS_BLOCK io;
  PREPARSE_GUID_DATA_BUFFER rp;
  tmp_pathbuf tp;

  path_conv pc (sun->un.sun_path, PC_SYM_FOLLOW);
  如果 (pc.error)
    {
      set_errno (pc.error);
      返回 -1;
    }
  如果 (!pc.exists ())
    {
      set_errno (ENOENT);
      返回 -1;
    }
  pc.get_object_attr (attr, sec_none_nih);
  做
    {
      status = NtOpenFile (&fh, FILE_GENERIC_READ, &attr, &io,
			   FILE_SHARE_VALID_FLAGS,
			   FILE_SYNCHRONOUS_IO_NONALERT
			   | FILE_NON_DIRECTORY_FILE
			   | FILE_OPEN_FOR_BACKUP_INTENT
			   | FILE_OPEN_REPARSE_POINT);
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
              返回 -1;
            }
          yield ();
        }
      否则 如果 (!NT_SUCCESS (status))
        {
          __seterrno_from_nt_status (status);
          返回 -1;
        }
    }
  当 (status == STATUS_SHARING_VIOLATION);
  rp = (PREPARSE_GUID_DATA_BUFFER) tp.c_get ();
  status = NtFsControlFile (fh, NULL, NULL, NULL, &io, FSCTL_GET_REPARSE_POINT,
			    NULL, 0, rp, MAXIMUM_REPARSE_DATA_BUFFER_SIZE);
  NtClose (fh);
  如果 (rp->ReparseTag == IO_REPARSE_TAG_CYGUNIX
      && memcmp (CYGWIN_SOCKET_GUID, &rp->ReparseGuid, 大小 (GUID)) == 0)
    {
      如果 (pipe_name)
	{
	  rep_pipe_name_t *rep_pipe_name = (rep_pipe_name_t *)
					   rp->GenericReparseBuffer.DataBuffer;
	  pipe_name->Length = rep_pipe_name->Length;
	  /* pipe name in reparse point is NUL-terminated */
	  memcpy (pipe_name->Buffer, rep_pipe_name->PipeName,
		  rep_pipe_name->Length + 大小 (WCHAR));
	}
      返回 0;
    }
  返回 -1;
}

整数
fhandler_socket_unix::open_file (sun_name_t *sun, 整数 &type,
				 PUNICODE_STRING pipe_name)
{
  整数 ret = -1;

  如果 (sun->un_len <= (socklen_t) 大小 (sa_family_t)
      || (sun->un_len == 3 && sun->un.sun_path[0] == '\0'))
    set_errno (EINVAL);
  否则 如果 (sun->un.sun_path[0] == '\0')
    ret = open_abstract_link (sun, pipe_name);
  否则
    ret = open_reparse_point (sun, pipe_name);
  如果 (!ret)
    开关 (pipe_name->Buffer[CYGWIN_PIPE_SOCKET_TYPE_POS])
      {
      情况 'd':
	type = SOCK_DGRAM;
	中断;
      情况 's':
	type = SOCK_STREAM;
	中断;
      默认:
	set_errno (EINVAL);
	ret = -1;
	中断;
      }
  返回 ret;
}

HANDLE
fhandler_socket_unix::autobind (sun_name_t* sun)
{
  uint32_t id;
  HANDLE fh;

  做
    {
      /* Use only 5 hex digits (up to 2^20 sockets) for Linux compat */
      set_unique_id ();
      id = get_unique_id () & 0xfffff;
      sun->un.sun_path[0] = '\0';
      sun->un_len = 大小 (sa_family_t)
		    + 1 /* leading NUL */
		    + __small_sprintf (sun->un.sun_path + 1, "%5X", id);
    }
  当 ((fh = create_abstract_link (sun, pc.get_nt_native_path ())) == NULL);
  返回 fh;
}

宽字符
fhandler_socket_unix::get_type_char ()
{
  开关 (get_socket_type ())
    {
    情况 SOCK_STREAM:
      返回 's';
    情况 SOCK_DGRAM:
      返回 'd';
    默认:
      返回 '?';
    }
}

/* This also sets the pipe to message mode unconditionally. */
空
fhandler_socket_unix::set_pipe_non_blocking (布尔类型 nonblocking)
{
  如果 (get_handle ())
    {
      NTSTATUS status;
      IO_STATUS_BLOCK io;
      FILE_PIPE_INFORMATION fpi;

      fpi.ReadMode = FILE_PIPE_MESSAGE_MODE;
      fpi.CompletionMode = nonblocking ? FILE_PIPE_COMPLETE_OPERATION
				       : FILE_PIPE_QUEUE_OPERATION;
      status = NtSetInformationFile (get_handle (), &io, &fpi, 大小 fpi,
				     FilePipeInformation);
      如果 (!NT_SUCCESS (status))
	debug_printf ("NtSetInformationFile(FilePipeInformation): %y", status);
    }
}

/* Apart from being called from bind(), from_bind indicates that the caller
   already locked state_lock, so send_sock_info doesn't lock, only unlocks
   state_lock. */
整数
fhandler_socket_unix::send_sock_info (布尔类型 from_bind)
{
  sun_name_t *sun;
  size_t plen;
  size_t clen = 0;
  af_unix_pkt_hdr_t *packet;
  NTSTATUS status;
  IO_STATUS_BLOCK io;

  如果 (!from_bind)
    {
      state_lock ();
      /* When called from connect, initialize credentials.  accept4 already
	 did it (copied from listening socket). */
      如果 (sock_cred ()->pid == 0)
	set_cred ();
    }
  sun = sun_path ();
  plen = 大小 *packet + sun->un_len;
  /* When called from connect/accept4, send SCM_CREDENTIALS, too. */
  如果 (!from_bind)
    {
      clen = CMSG_SPACE (大小 (结构体 ucred));
      plen += clen;
    }
  packet = (af_unix_pkt_hdr_t *) alloca (plen);
  packet->init (真, _SHUT_NONE, sun->un_len, clen, 0);
  如果 (sun)
    memcpy (AF_UNIX_PKT_NAME (packet), &sun->un, sun->un_len);
  如果 (!from_bind)
    {
      结构体 cmsghdr *cmsg = AF_UNIX_PKT_CMSG (packet);
      cmsg->cmsg_level = SOL_SOCKET;
      cmsg->cmsg_type = SCM_CREDENTIALS;
      cmsg->cmsg_len = CMSG_LEN (大小 (结构体 ucred));
      memcpy (CMSG_DATA(cmsg), sock_cred (), 大小 (结构体 ucred));
    }

  state_unlock ();

  /* The theory: Fire and forget. */
  io_lock ();
  set_pipe_non_blocking (真);
  status = NtWriteFile (get_handle (), NULL, NULL, NULL, &io, packet,
			packet->pckt_len, NULL, NULL);
  set_pipe_non_blocking (is_nonblocking ());
  io_unlock ();
  如果 (!NT_SUCCESS (status))
    {
      debug_printf ("Couldn't send my name: NtWriteFile: %y", status);
      返回 -1;
    }
  返回 0;
}

/* Checks if the next packet in the pipe is an administrative packet.
   If so, it reads it from the pipe, handles it.  Returns an error code. */
整数
fhandler_socket_unix::grab_admin_pkg ()
{
  HANDLE evt;
  NTSTATUS status;
  IO_STATUS_BLOCK io;
  /* MAX_PATH is more than sufficient for admin packets. */
  PFILE_PIPE_PEEK_BUFFER pbuf = (PFILE_PIPE_PEEK_BUFFER) alloca (MAX_PATH);
  如果 (!(evt = 创建事件 ()))
    返回 0;
  io_lock ();
  ULONG ret_len = peek_pipe (pbuf, MAX_PATH, evt);
  如果 (pbuf->NumberOfMessages == 0 || ret_len < 大小 (af_unix_pkt_hdr_t))
    {
      io_unlock ();
      NtClose (evt);
      返回 0;
    }
  af_unix_pkt_hdr_t *packet = (af_unix_pkt_hdr_t *) pbuf->Data;
  如果 (!packet->admin_pkg)
    io_unlock ();
  否则
    {
      packet = (af_unix_pkt_hdr_t *) pbuf;
      status = NtReadFile (get_handle (), evt, NULL, NULL, &io, packet,
			   MAX_PATH, NULL, NULL);
      如果 (status == STATUS_PENDING)
	{
	  /* Very short-lived */
	  status = NtWaitForSingleObject (evt, FALSE, NULL);
	  如果 (NT_SUCCESS (status))
	    status = io.Status;
	}
      io_unlock ();
      如果 (NT_SUCCESS (status))
	{
	  state_lock ();
	  如果 (packet->shut_info)
	    {
	      /* Peer's shutdown sends the SHUT flags as used by the peer.
		 They have to be reversed for our side. */
	      整数 shut_info = saw_shutdown ();
	      如果 (packet->shut_info & _SHUT_RECV)
		shut_info |= _SHUT_SEND;
	      如果 (packet->shut_info & _SHUT_SEND)
		shut_info |= _SHUT_RECV;
	      saw_shutdown (shut_info);
	      /* FIXME: anything else here? */
	    }
	  如果 (packet->name_len > 0)
	    peer_sun_path (AF_UNIX_PKT_NAME (packet), packet->name_len);
	  如果 (packet->cmsg_len > 0)
	    {
	      结构体 cmsghdr *cmsg = (结构体 cmsghdr *)
				     alloca (packet->cmsg_len);
	      memcpy (cmsg, AF_UNIX_PKT_CMSG (packet), packet->cmsg_len);
	      如果 (cmsg->cmsg_level == SOL_SOCKET
		  && cmsg->cmsg_type == SCM_CREDENTIALS)
		peer_cred ((结构体 ucred *) CMSG_DATA(cmsg));
	    }
	  state_unlock ();
	}
    }
  NtClose (evt);
  返回 0;
}

/* Returns an error code.  Locking is not required when called from accept4,
   user space doesn't know about this socket yet. */
整数
fhandler_socket_unix::recv_peer_info ()
{
  HANDLE evt;
  NTSTATUS status;
  IO_STATUS_BLOCK io;
  af_unix_pkt_hdr_t *packet;
  结构体 sockaddr_un *un;
  ULONG len;
  整数 ret = 0;

  如果 (!(evt = 创建事件 ()))
    返回 ENOBUFS;
  len = 大小 *packet + 大小 *un + CMSG_SPACE (大小 (结构体 ucred));
  packet = (af_unix_pkt_hdr_t *) alloca (len);
  set_pipe_non_blocking (假);
  status = NtReadFile (get_handle (), evt, NULL, NULL, &io, packet, len,
		       NULL, NULL);
  如果 (status == STATUS_PENDING)
    {
      DWORD ret;
      LARGE_INTEGER timeout;

      timeout.QuadPart = AF_UNIX_CONNECT_TIMEOUT;
      ret = cygwait (evt, &timeout, cw_sig_eintr);
      开关 (ret)
	{
	情况 WAIT_OBJECT_0:
	  status = io.Status;
	  中断;
	情况 WAIT_TIMEOUT:
	  ret = ECONNABORTED;
	  中断;
	情况 WAIT_SIGNALED:
	  ret = EINTR;
	  中断;
	默认:
	  ret = EPROTO;
	  中断;
	}
    }
  set_pipe_non_blocking (is_nonblocking ());
  NtClose (evt);
  如果 (!NT_SUCCESS (status) && ret == 0)
    ret = geterrno_from_nt_status (status);
  如果 (ret == 0)
    {
      如果 (packet->name_len > 0)
	peer_sun_path (AF_UNIX_PKT_NAME (packet), packet->name_len);
      如果 (packet->cmsg_len > 0)
	{
	  结构体 cmsghdr *cmsg = (结构体 cmsghdr *) alloca (packet->cmsg_len);
	  memcpy (cmsg, AF_UNIX_PKT_CMSG (packet), packet->cmsg_len);
	  如果 (cmsg->cmsg_level == SOL_SOCKET
	      && cmsg->cmsg_type == SCM_CREDENTIALS)
	    peer_cred ((结构体 ucred *) CMSG_DATA(cmsg));
	}
    }
  返回 ret;
}

HANDLE
fhandler_socket_unix::create_pipe (布尔类型 single_instance)
{
  NTSTATUS status;
  HANDLE npfsh;
  HANDLE ph;
  ACCESS_MASK access;
  OBJECT_ATTRIBUTES attr;
  IO_STATUS_BLOCK io;
  ULONG sharing;
  ULONG nonblocking;
  ULONG max_instances;
  LARGE_INTEGER timeout;

  status = npfs_handle (npfsh);
  如果 (!NT_SUCCESS (status))
    {
      __seterrno_from_nt_status (status);
      返回 NULL;
    }
  access = GENERIC_READ | FILE_READ_ATTRIBUTES
	   | GENERIC_WRITE |  FILE_WRITE_ATTRIBUTES
	   | SYNCHRONIZE;
  sharing = FILE_SHARE_READ | FILE_SHARE_WRITE;
  InitializeObjectAttributes (&attr, pc.get_nt_native_path (),
			      OBJ_INHERIT | OBJ_CASE_INSENSITIVE,
			      npfsh, NULL);
  nonblocking = is_nonblocking () ? FILE_PIPE_COMPLETE_OPERATION
				  : FILE_PIPE_QUEUE_OPERATION;
  max_instances = single_instance ? 1 : -1;
  timeout.QuadPart = -500000;
  status = NtCreateNamedPipeFile (&ph, access, &attr, &io, sharing,
				  FILE_CREATE, 0,
				  FILE_PIPE_MESSAGE_TYPE,
				  FILE_PIPE_MESSAGE_MODE,
				  nonblocking, max_instances,
				  rmem (), wmem (), &timeout);
  如果 (!NT_SUCCESS (status))
    __seterrno_from_nt_status (status);
  返回 ph;
}

HANDLE
fhandler_socket_unix::create_pipe_instance ()
{
  NTSTATUS status;
  HANDLE npfsh;
  HANDLE ph;
  ACCESS_MASK access;
  OBJECT_ATTRIBUTES attr;
  IO_STATUS_BLOCK io;
  ULONG sharing;
  ULONG nonblocking;
  ULONG max_instances;
  LARGE_INTEGER timeout;

  status = npfs_handle (npfsh);
  如果 (!NT_SUCCESS (status))
    {
      __seterrno_from_nt_status (status);
      返回 NULL;
    }
  access = GENERIC_READ | FILE_READ_ATTRIBUTES
	   | GENERIC_WRITE |  FILE_WRITE_ATTRIBUTES
	   | SYNCHRONIZE;
  sharing = FILE_SHARE_READ | FILE_SHARE_WRITE;
  /* NPFS doesn't understand reopening by handle, unfortunately. */
  InitializeObjectAttributes (&attr, pc.get_nt_native_path (), OBJ_INHERIT,
			      npfsh, NULL);
  nonblocking = is_nonblocking () ? FILE_PIPE_COMPLETE_OPERATION
				  : FILE_PIPE_QUEUE_OPERATION;
  max_instances = (get_socket_type () == SOCK_DGRAM) ? 1 : -1;
  timeout.QuadPart = -500000;
  status = NtCreateNamedPipeFile (&ph, access, &attr, &io, sharing,
				  FILE_OPEN, 0,
				  FILE_PIPE_MESSAGE_TYPE,
				  FILE_PIPE_MESSAGE_MODE,
				  nonblocking, max_instances,
				  rmem (), wmem (), &timeout);
  如果 (!NT_SUCCESS (status))
    __seterrno_from_nt_status (status);
  返回 ph;
}

NTSTATUS
fhandler_socket_unix::open_pipe (PUNICODE_STRING pipe_name, 布尔类型 xchg_sock_info)
{
  NTSTATUS status;
  HANDLE npfsh;
  ACCESS_MASK access;
  OBJECT_ATTRIBUTES attr;
  IO_STATUS_BLOCK io;
  ULONG sharing;
  HANDLE ph = NULL;

  status = npfs_handle (npfsh);
  如果 (!NT_SUCCESS (status))
    返回 status;
  access = GENERIC_READ | GENERIC_WRITE | SYNCHRONIZE;
  InitializeObjectAttributes (&attr, pipe_name, OBJ_INHERIT, npfsh, NULL);
  sharing = FILE_SHARE_READ | FILE_SHARE_WRITE;
  status = NtOpenFile (&ph, access, &attr, &io, sharing, 0);
  如果 (NT_SUCCESS (status))
    {
      set_handle (ph);
      如果 (xchg_sock_info)
	{
	  /* FIXME: Should we check for errors? */
	  send_sock_info (假);
	  recv_peer_info ();
	}
    }
  返回 status;
}

结构体 conn_wait_info_t
{
  fhandler_socket_unix *fh;
  UNICODE_STRING pipe_name;
  WCHAR pipe_name_buf[CYGWIN_PIPE_SOCKET_NAME_LEN + 1];
};

/* Just hop to the wait_pipe_thread method. */
DWORD
connect_wait_func (LPVOID param)
{
  conn_wait_info_t *wait_info = (conn_wait_info_t *) param;
  返回 wait_info->fh->wait_pipe_thread (&wait_info->pipe_name);
}

/* Start a waiter thread to wait for a pipe instance to become available.
   in blocking mode, wait for the thread to finish.  In nonblocking mode
   just return with errno set to EINPROGRESS. */
整数
fhandler_socket_unix::wait_pipe (PUNICODE_STRING pipe_name)
{
  conn_wait_info_t *wait_info;
  DWORD waitret, err;
  整数 ret = -1;
  HANDLE thr, evt;
  PVOID param;

  如果 (!(cwt_termination_evt = 创建事件 ()))
    返回 -1;
  wait_info = (conn_wait_info_t *) cmalloc (HEAP_3_FHANDLER, 大小 *wait_info);
  如果 (!wait_info)
    返回 -1;
  wait_info->fh = 这个;
  RtlInitEmptyUnicodeString (&wait_info->pipe_name, wait_info->pipe_name_buf,
			     大小 wait_info->pipe_name_buf);
  RtlCopyUnicodeString (&wait_info->pipe_name, pipe_name);

  cwt_param = (PVOID) wait_info;
  connect_wait_thr = CreateThread (NULL, PREFERRED_IO_BLKSIZE,
				   connect_wait_func, cwt_param, 0, NULL);
  如果 (!connect_wait_thr)
    {
      cfree (wait_info);
      __seterrno ();
      跳转 out;
    }
  如果 (is_nonblocking ())
    {
      set_errno (EINPROGRESS);
      跳转 out;
    }

  waitret = cygwait (connect_wait_thr, cw_infinite, cw_cancel | cw_sig_eintr);
  如果 (waitret == WAIT_OBJECT_0)
    GetExitCodeThread (connect_wait_thr, &err);
  否则
    {
      SetEvent (cwt_termination_evt);
      NtWaitForSingleObject (connect_wait_thr, FALSE, NULL);
      GetExitCodeThread (connect_wait_thr, &err);
      waitret = WAIT_SIGNALED;
    }
  thr = InterlockedExchangePointer (&connect_wait_thr, NULL);
  如果 (thr)
    NtClose (thr);
  param = InterlockedExchangePointer (&cwt_param, NULL);
  如果 (param)
    cfree (param);
  开关 (waitret)
    {
    情况 WAIT_CANCELED:
      pthread::static_cancel_self ();
      /*NOTREACHED*/
    情况 WAIT_SIGNALED:
      set_errno (EINTR);
      中断;
    默认:
      so_error (err);
      如果 (err)
	set_errno (err);
      否则
	ret = 0;
      中断;
    }
out:
  evt = InterlockedExchangePointer (&cwt_termination_evt, NULL);
  如果 (evt)
    NtClose (evt);
  返回 ret;
}

整数
fhandler_socket_unix::connect_pipe (PUNICODE_STRING pipe_name)
{
  NTSTATUS status;

  /* Try connecting first.  If it doesn't work, wait for the pipe
     to become available. */
  status = open_pipe (pipe_name, get_socket_type () != SOCK_DGRAM);
  如果 (STATUS_PIPE_NO_INSTANCE_AVAILABLE (status))
    返回 wait_pipe (pipe_name);
  如果 (!NT_SUCCESS (status))
    {
      __seterrno_from_nt_status (status);
      so_error (get_errno ());
      返回 -1;
    }
  so_error (0);
  返回 0;
}

整数
fhandler_socket_unix::listen_pipe ()
{
  NTSTATUS status;
  IO_STATUS_BLOCK io;
  HANDLE evt = NULL;
  DWORD waitret = WAIT_OBJECT_0;
  整数 ret = -1;

  io.Status = STATUS_PENDING;
  如果 (!is_nonblocking () && !(evt = 创建事件 ()))
    返回 -1;
  status = NtFsControlFile (get_handle (), evt, NULL, NULL, &io,
			    FSCTL_PIPE_LISTEN, NULL, 0, NULL, 0);
  如果 (status == STATUS_PENDING)
    {
      waitret = cygwait (evt ?: get_handle (), cw_infinite,
			 cw_cancel | cw_sig_eintr);
      如果 (waitret == WAIT_OBJECT_0)
	status = io.Status;
    }
  如果 (evt)
    NtClose (evt);
  如果 (waitret == WAIT_CANCELED)
    pthread::static_cancel_self ();
  否则 如果 (waitret == WAIT_SIGNALED)
    set_errno (EINTR);
  否则 如果 (status == STATUS_PIPE_LISTENING)
    set_errno (EAGAIN);
  否则 如果 (status == STATUS_SUCCESS || status == STATUS_PIPE_CONNECTED)
    ret = 0;
  否则
    __seterrno_from_nt_status (status);
  返回 ret;
}

ULONG
fhandler_socket_unix::peek_pipe (PFILE_PIPE_PEEK_BUFFER pbuf, ULONG psize,
				 HANDLE evt)
{
  NTSTATUS status;
  IO_STATUS_BLOCK io;

  status = NtFsControlFile (get_handle (), evt, NULL, NULL, &io,
			    FSCTL_PIPE_PEEK, NULL, 0, pbuf, psize);
  如果 (status == STATUS_PENDING)
    {
      /* Very short-lived */
      status = NtWaitForSingleObject (evt ?: get_handle (), FALSE, NULL);
      如果 (NT_SUCCESS (status))
	status = io.Status;
    }
  返回 NT_SUCCESS (status) ? (io.Information
				- offsetof (FILE_PIPE_PEEK_BUFFER, Data))
			     : 0;
}

整数
fhandler_socket_unix::disconnect_pipe (HANDLE ph)
{
  NTSTATUS status;
  IO_STATUS_BLOCK io;

  status = NtFsControlFile (ph, NULL, NULL, NULL, &io, FSCTL_PIPE_DISCONNECT,
			    NULL, 0, NULL, 0);
  /* Short-lived.  Don't use cygwait.  We don't want to be interrupted. */
  如果 (status == STATUS_PENDING
      && NtWaitForSingleObject (ph, FALSE, NULL) == WAIT_OBJECT_0)
    status = io.Status;
  如果 (!NT_SUCCESS (status))
    {
      __seterrno_from_nt_status (status);
      返回 -1;
    }
  返回 0;
}

空
fhandler_socket_unix::init_cred ()
{
  结构体 ucred *scred = shmem->sock_cred ();
  结构体 ucred *pcred = shmem->peer_cred ();
  scred->pid = pcred->pid = (pid_t) 0;
  scred->uid = pcred->uid = (uid_t) -1;
  scred->gid = pcred->gid = (gid_t) -1;
}

空
fhandler_socket_unix::set_cred ()
{
  结构体 ucred *scred = shmem->sock_cred ();
  scred->pid = myself->pid;
  scred->uid = myself->uid;
  scred->gid = myself->gid;
}

空
fhandler_socket_unix::fixup_helper ()
{
  如果 (shmem_handle)
    reopen_shmem ();
  connect_wait_thr = NULL;
  cwt_termination_evt = NULL;
  cwt_param = NULL;
}

/* ========================== public methods ========================= */

空
fhandler_socket_unix::fixup_after_fork (HANDLE parent)
{
  fhandler_socket::fixup_after_fork (parent);
  如果 (backing_file_handle && backing_file_handle != INVALID_HANDLE_VALUE)
    fork_fixup (parent, backing_file_handle, "backing_file_handle");
  如果 (shmem_handle)
    fork_fixup (parent, shmem_handle, "shmem_handle");
  fixup_helper ();
}

空
fhandler_socket_unix::fixup_after_exec ()
{
  如果 (!close_on_exec ())
    fixup_helper ();
}

空
fhandler_socket_unix::set_close_on_exec (布尔类型 val)
{
  fhandler_base::set_close_on_exec (val);
  如果 (backing_file_handle && backing_file_handle != INVALID_HANDLE_VALUE)
    set_no_inheritance (backing_file_handle, val);
  如果 (shmem_handle)
    set_no_inheritance (shmem_handle, val);
}

fhandler_socket_unix::fhandler_socket_unix ()
{
}

fhandler_socket_unix::~fhandler_socket_unix ()
{
}

整数
fhandler_socket_unix::dup (fhandler_base *child, 整数 flags)
{
  如果 (get_flags () & O_PATH)
    /* We're viewing the socket as a disk file, but fhandler_base::dup
       suffices here. */
    返回 fhandler_base::dup (child, flags);

  如果 (fhandler_socket::dup (child, flags))
    {
      __seterrno ();
      返回 -1;
    }
  fhandler_socket_unix *fhs = (fhandler_socket_unix *) child;
  如果 (backing_file_handle && backing_file_handle != INVALID_HANDLE_VALUE
      && !DuplicateHandle (GetCurrentProcess (), backing_file_handle,
			    GetCurrentProcess (), &fhs->backing_file_handle,
			    0, TRUE, DUPLICATE_SAME_ACCESS))
    {
      __seterrno ();
      fhs->close ();
      返回 -1;
    }
  如果 (!DuplicateHandle (GetCurrentProcess (), shmem_handle,
			GetCurrentProcess (), &fhs->shmem_handle,
			0, TRUE, DUPLICATE_SAME_ACCESS))
    {
      __seterrno ();
      fhs->close ();
      返回 -1;
    }
  如果 (fhs->reopen_shmem () < 0)
    {
      __seterrno ();
      fhs->close ();
      返回 -1;
    }
  fhs->sun_path (sun_path ());
  fhs->peer_sun_path (peer_sun_path ());
  fhs->connect_wait_thr = NULL;
  fhs->cwt_termination_evt = NULL;
  fhs->cwt_param = NULL;
  返回 0;
}

/* Waiter thread method.  Here we wait for a pipe instance to become
   available and connect to it, if so.  This function is running
   asynchronously if called on a non-blocking pipe.  The important
   things to do:

   - Set the peer pipe handle if successful
   - Send own sun_path to peer if successful
   - Set connect_state
   - Set so_error for later call to select
*/
DWORD
fhandler_socket_unix::wait_pipe_thread (PUNICODE_STRING pipe_name)
{
  HANDLE npfsh;
  HANDLE evt;
  LONG error = 0;
  NTSTATUS status;
  IO_STATUS_BLOCK io;
  ULONG pwbuf_size;
  PFILE_PIPE_WAIT_FOR_BUFFER pwbuf;
  LONGLONG stamp;

  status = npfs_handle (npfsh);
  如果 (!NT_SUCCESS (status))
    {
      error = geterrno_from_nt_status (status);
      跳转 out;
    }
  如果 (!(evt = 创建事件 ()))
    跳转 out;
  pwbuf_size = offsetof (FILE_PIPE_WAIT_FOR_BUFFER, Name) + pipe_name->Length;
  pwbuf = (PFILE_PIPE_WAIT_FOR_BUFFER) alloca (pwbuf_size);
  pwbuf->Timeout.QuadPart = AF_UNIX_CONNECT_TIMEOUT;
  pwbuf->NameLength = pipe_name->Length;
  pwbuf->TimeoutSpecified = TRUE;
  memcpy (pwbuf->Name, pipe_name->Buffer, pipe_name->Length);
  stamp = get_clock (CLOCK_MONOTONIC)->n100secs ();
  做
    {
      status = NtFsControlFile (npfsh, evt, NULL, NULL, &io, FSCTL_PIPE_WAIT,
				pwbuf, pwbuf_size, NULL, 0);
      如果 (status == STATUS_PENDING)
	{
	  HANDLE w[2] = { evt, cwt_termination_evt };
	  开关 (WaitForMultipleObjects (2, w, FALSE, INFINITE))
	    {
	    情况 WAIT_OBJECT_0:
	      status = io.Status;
	      中断;
	    情况 WAIT_OBJECT_0 + 1:
	    默认:
	      status = STATUS_THREAD_IS_TERMINATING;
	      中断;
	    }
	}
      开关 (status)
	{
	  情况 STATUS_SUCCESS:
	    {
	      status = open_pipe (pipe_name, get_socket_type () != SOCK_DGRAM);
	      如果 (STATUS_PIPE_NO_INSTANCE_AVAILABLE (status))
		{
		  /* Another concurrent connect grabbed the pipe instance
		     under our nose.  Fix the timeout value and go waiting
		     again, unless the timeout has passed. */
		  pwbuf->Timeout.QuadPart -=
		    stamp - get_clock (CLOCK_MONOTONIC)->n100secs ();
		  如果 (pwbuf->Timeout.QuadPart >= 0)
		    {
		      status = STATUS_IO_TIMEOUT;
		      error = ETIMEDOUT;
		    }
		}
	      否则 如果 (!NT_SUCCESS (status))
		error = geterrno_from_nt_status (status);
	    }
	    中断;
	  情况 STATUS_OBJECT_NAME_NOT_FOUND:
	    error = EADDRNOTAVAIL;
	    中断;
	  情况 STATUS_IO_TIMEOUT:
	    error = ETIMEDOUT;
	    中断;
	  情况 STATUS_INSUFFICIENT_RESOURCES:
	    error = ENOBUFS;
	    中断;
	  情况 STATUS_THREAD_IS_TERMINATING:
	    error = EINTR;
	    中断;
	  情况 STATUS_INVALID_DEVICE_REQUEST:
	  默认:
	    error = EIO;
	    中断;
	}
    }
  当 (STATUS_PIPE_NO_INSTANCE_AVAILABLE (status));
out:
  PVOID param = InterlockedExchangePointer (&cwt_param, NULL);
  如果 (param)
    cfree (param);
  conn_lock ();
  state_lock ();
  so_error (error);
  connect_state (error ? connect_failed : connected);
  state_unlock ();
  conn_unlock ();
  返回 error;
}

整数
fhandler_socket_unix::socket (整数 af, 整数 type, 整数 protocol, 整数 flags)
{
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
  如果 (create_shmem () < 0)
    返回 -1;
  rmem (262144);
  wmem (262144);
  set_addr_family (AF_UNIX);
  set_socket_type (type);
  set_flags (O_RDWR | O_BINARY);
  如果 (flags & SOCK_NONBLOCK)
    set_nonblocking (真);
  如果 (flags & SOCK_CLOEXEC)
    set_close_on_exec (真);
  init_cred ();
  set_handle (NULL);
  set_unique_id ();
  set_ino (get_unique_id ());
  返回 0;
}

整数
fhandler_socket_unix::socketpair (整数 af, 整数 type, 整数 protocol, 整数 flags,
				  fhandler_socket *fh_out)
{
  HANDLE pipe;
  sun_name_t sun;
  fhandler_socket_unix *fh = (fhandler_socket_unix *) fh_out;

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

  如果 (create_shmem () < 0)
    返回 -1;
  如果 (fh->create_shmem () < 0)
    跳转 fh_shmem_failed;
  /* socket() on both sockets */
  rmem (262144);
  fh->rmem (262144);
  wmem (262144);
  fh->wmem (262144);
  set_addr_family (AF_UNIX);
  fh->set_addr_family (AF_UNIX);
  set_socket_type (type);
  fh->set_socket_type (type);
  set_cred ();
  fh->set_cred ();
  set_unique_id ();
  set_ino (get_unique_id ());
  /* bind/listen 1st socket */
  gen_pipe_name ();
  pipe = create_pipe (真);
  如果 (!pipe)
    跳转 create_pipe_failed;
  set_handle (pipe);
  sun_path (&sun);
  fh->peer_sun_path (&sun);
  connect_state (listener);
  /* connect 2nd socket, even for DGRAM.  There's no difference as far
     as socketpairs are concerned. */
  如果 (fh->open_pipe (pc.get_nt_native_path (), 假) < 0)
    跳转 fh_open_pipe_failed;
  fh->connect_state (connected);
  如果 (flags & SOCK_NONBLOCK)
    {
      set_nonblocking (真);
      fh->set_nonblocking (真);
    }
  如果 (flags & SOCK_CLOEXEC)
    {
      set_close_on_exec (真);
      fh->set_close_on_exec (真);
    }
  返回 0;

fh_open_pipe_failed:
  NtClose (pipe);
create_pipe_failed:
  NtUnmapViewOfSection (NtCurrentProcess (), fh->shmem);
  NtClose (fh->shmem_handle);
fh_shmem_failed:
  NtUnmapViewOfSection (NtCurrentProcess (), shmem);
  NtClose (shmem_handle);
  返回 -1;
}

/* Bind creates the backing file, generates the pipe name and sets
   bind_state.  On DGRAM sockets it also creates the pipe.  On STREAM
   sockets either listen or connect will do that. */
整数
fhandler_socket_unix::bind (常量 结构体 sockaddr *name, 整数 namelen)
{
  sun_name_t sun (name, namelen);
  布尔类型 unnamed = (sun.un_len == 大小 sun.un.sun_family);
  HANDLE pipe = NULL;

  如果 (sun.un.sun_family != AF_UNIX)
    {
      set_errno (EINVAL);
      返回 -1;
    }
  bind_lock ();
  如果 (binding_state () == bind_pending)
    {
      set_errno (EALREADY);
      bind_unlock ();
      返回 -1;
    }
  如果 (binding_state () == bound)
    {
      set_errno (EINVAL);
      bind_unlock ();
      返回 -1;
    }
  binding_state (bind_pending);
  bind_unlock ();
  gen_pipe_name ();
  如果 (get_socket_type () == SOCK_DGRAM)
    {
      pipe = create_pipe (真);
      如果 (!pipe)
	{
	  binding_state (unbound);
	  返回 -1;
	}
      set_handle (pipe);
    }
  backing_file_handle = unnamed ? autobind (&sun) : create_file (&sun);
  如果 (!backing_file_handle)
    {
      set_handle (NULL);
      如果 (pipe)
	NtClose (pipe);
      binding_state (unbound);
      返回 -1;
    }
  state_lock ();
  sun_path (&sun);
  /* If we're already connected, send socket info to peer.  In this case
     send_sock_info calls state_unlock */
  如果 (connect_state () == connected)
    send_sock_info (真);
  否则
    state_unlock ();
  binding_state (bound);
  返回 0;
}

/* Create pipe on non-DGRAM sockets and set conn_state to listener. */
整数
fhandler_socket_unix::listen (整数 backlog)
{
  如果 (get_socket_type () == SOCK_DGRAM)
    {
      set_errno (EOPNOTSUPP);
      返回 -1;
    }
  bind_lock ();
  当 (binding_state () == bind_pending)
    yield ();
  如果 (binding_state () == unbound)
    {
      set_errno (EDESTADDRREQ);
      bind_unlock ();
      返回 -1;
    }
  bind_unlock ();
  conn_lock ();
  如果 (connect_state () != unconnected && connect_state () != connect_failed)
    {
      set_errno (connect_state () == listener ? EADDRINUSE : EINVAL);
      conn_unlock ();
      返回 -1;
    }
  HANDLE pipe = create_pipe (假);
  如果 (!pipe)
    {
      connect_state (unconnected);
      返回 -1;
    }
  set_handle (pipe);
  state_lock ();
  set_cred ();
  state_unlock ();
  connect_state (listener);
  conn_unlock ();
  返回 0;
}

整数
fhandler_socket_unix::accept4 (结构体 sockaddr *peer, 整数 *len, 整数 flags)
{
  如果 (get_socket_type () != SOCK_STREAM)
    {
      set_errno (EOPNOTSUPP);
      返回 -1;
    }
  如果 (connect_state () != listener
      || (peer && (!len || *len < (整数) 大小 (sa_family_t))))
    {
      set_errno (EINVAL);
      返回 -1;
    }
  如果 (listen_pipe () == 0)
    {
      /* Our handle is now connected with a client.  This handle is used
         for the accepted socket.  Our handle has to be replaced with a
	 new instance handle for the next accept. */
      io_lock ();
      HANDLE accepted = get_handle ();
      HANDLE new_inst = create_pipe_instance ();
      整数 error = ENOBUFS;
      如果 (!new_inst)
	io_unlock ();
      否则
	{
	  /* Set new io handle. */
	  set_handle (new_inst);
	  io_unlock ();
	  /* Prepare new file descriptor. */
	  cygheap_fdnew fd;

	  如果 (fd >= 0)
	    {
	      fhandler_socket_unix *sock = (fhandler_socket_unix *)
					   build_fh_dev (dev ());
	      如果 (sock)
		{
		  如果 (sock->create_shmem () < 0)
		    跳转 create_shmem_failed;

		  sock->set_addr_family (AF_UNIX);
		  sock->set_socket_type (get_socket_type ());
		  如果 (flags & SOCK_NONBLOCK)
		    sock->set_nonblocking (真);
		  如果 (flags & SOCK_CLOEXEC)
		    sock->set_close_on_exec (真);
		  sock->set_unique_id ();
		  sock->set_ino (sock->get_unique_id ());
		  sock->pc.set_nt_native_path (pc.get_nt_native_path ());
		  sock->connect_state (connected);
		  sock->binding_state (binding_state ());
		  sock->set_handle (accepted);

		  sock->sun_path (sun_path ());
		  sock->sock_cred (sock_cred ());
		  /* Send this socket info to connecting socket. */
		  sock->send_sock_info (假);
		  /* Fetch the packet sent by send_sock_info called by
		     connecting peer. */
		  error = sock->recv_peer_info ();
		  如果 (error == 0)
		    {
		      __try
			{
			  如果 (peer)
			    {
			      sun_name_t *sun = sock->peer_sun_path ();
			      如果 (sun)
				{
				  memcpy (peer, &sun->un,
					  MIN (*len, sun->un_len));
				  *len = sun->un_len;
				}
			      否则 如果 (len)
				*len = 0;
			    }
			  fd = sock;
			  如果 (fd <= 2)
			    set_std_handle (fd);
			  返回 fd;
			}
		      __except (NO_ERROR)
			{
			  error = EFAULT;
			}
		      __endtry
		    }
create_shmem_failed:
		  删除 sock;
		}
	    }
	}
      /* Ouch!  We can't handle the client if we couldn't
	 create a new instance to accept more connections.*/
      disconnect_pipe (accepted);
      set_errno (error);
    }
  返回 -1;
}

整数
fhandler_socket_unix::connect (常量 结构体 sockaddr *name, 整数 namelen)
{
  sun_name_t sun (name, namelen);
  整数 peer_type;
  WCHAR pipe_name_buf[CYGWIN_PIPE_SOCKET_NAME_LEN + 1];
  UNICODE_STRING pipe_name;

  /* Test and set connection state. */
  conn_lock ();
  如果 (connect_state () == connect_pending)
    {
      set_errno (EALREADY);
      conn_unlock ();
      返回 -1;
    }
  如果 (connect_state () == listener)
    {
      set_errno (EADDRINUSE);
      conn_unlock ();
      返回 -1;
    }
  如果 (connect_state () == connected && get_socket_type () != SOCK_DGRAM)
    {
      set_errno (EISCONN);
      conn_unlock ();
      返回 -1;
    }
  如果 (name->sa_family == AF_UNSPEC && get_socket_type () == SOCK_DGRAM)
    {
      connect_state (unconnected);
      peer_sun_path (NULL);
      conn_unlock ();
      返回 0;
    }
  connect_state (connect_pending);
  conn_unlock ();
  /* Check validity of name */
  如果 (sun.un_len <= (整数) 大小 (sa_family_t))
    {
      set_errno (EINVAL);
      connect_state (unconnected);
      返回 -1;
    }
  如果 (sun.un.sun_family != AF_UNIX)
    {
      set_errno (EAFNOSUPPORT);
      connect_state (unconnected);
      返回 -1;
    }
  如果 (sun.un_len == 3 && sun.un.sun_path[0] == '\0')
    {
      set_errno (EINVAL);
      connect_state (unconnected);
      返回 -1;
    }
  /* Check if peer address exists. */
  RtlInitEmptyUnicodeString (&pipe_name, pipe_name_buf, 大小 pipe_name_buf);
  如果 (open_file (&sun, peer_type, &pipe_name) < 0)
    {
      connect_state (unconnected);
      返回 -1;
    }
  如果 (peer_type != get_socket_type ())
    {
      set_errno (EINVAL);
      connect_state (unconnected);
      返回 -1;
    }
  peer_sun_path (&sun);
  如果 (get_socket_type () != SOCK_DGRAM)
    {
      如果 (connect_pipe (&pipe_name) < 0)
	{
	  如果 (get_errno () != EINPROGRESS)
	    {
	      peer_sun_path (NULL);
	      connect_state (connect_failed);
	    }
	  返回 -1;
	}
    }
  connect_state (connected);
  返回 0;
}

整数
fhandler_socket_unix::getsockname (结构体 sockaddr *name, 整数 *namelen)
{
  sun_name_t *sun = sun_path ();

  memcpy (name, sun, MIN (*namelen, sun->un_len));
  *namelen = sun->un_len;
  返回 0;
}

整数
fhandler_socket_unix::getpeername (结构体 sockaddr *name, 整数 *namelen)
{
  sun_name_t *sun = peer_sun_path ();
  memcpy (name, sun, MIN (*namelen, sun->un_len));
  *namelen = sun->un_len;
  返回 0;
}

整数
fhandler_socket_unix::shutdown (整数 how)
{
  NTSTATUS status = STATUS_SUCCESS;
  IO_STATUS_BLOCK io;

  如果 (how < SHUT_RD || how > SHUT_RDWR)
    {
      set_errno (EINVAL);
      返回 -1;
    }
  /* Convert SHUT_RD/SHUT_WR/SHUT_RDWR to _SHUT_RECV/_SHUT_SEND bits. */
  ++how;
  state_lock ();
  整数 old_shutdown_mask = saw_shutdown ();
  整数 new_shutdown_mask = old_shutdown_mask | how;
  如果 (new_shutdown_mask != old_shutdown_mask)
    saw_shutdown (new_shutdown_mask);
  state_unlock ();
  如果 (new_shutdown_mask != old_shutdown_mask)
    {
      /* Send shutdown info to peer.  Note that it's not necessarily fatal
	 if the info isn't sent here.  The info will be reproduced by any
	 followup package sent to the peer. */
      af_unix_pkt_hdr_t packet (真, (shut_state) new_shutdown_mask, 0, 0, 0);
      io_lock ();
      set_pipe_non_blocking (真);
      status = NtWriteFile (get_handle (), NULL, NULL, NULL, &io, &packet,
			    packet.pckt_len, NULL, NULL);
      set_pipe_non_blocking (is_nonblocking ());
      io_unlock ();
    }
  如果 (!NT_SUCCESS (status))
    {
      debug_printf ("Couldn't send shutdown info: NtWriteFile: %y", status);
      返回 -1;
    }
  返回 0;
}

整数
fhandler_socket_unix::open (整数 flags, mode_t mode)
{
  /* We don't support opening sockets unless O_PATH is specified. */
  如果 (flags & O_PATH)
    返回 open_fs (flags, mode);

  set_errno (EOPNOTSUPP);
  返回 0;
}

整数
fhandler_socket_unix::close (整数 flag)
{
  如果 (get_flags () & O_PATH)
    返回 fhandler_base::close ();

  HANDLE evt = InterlockedExchangePointer (&cwt_termination_evt, NULL);
  HANDLE thr = InterlockedExchangePointer (&connect_wait_thr, NULL);
  如果 (thr)
    {
      如果 (evt)
	SetEvent (evt);
      NtWaitForSingleObject (thr, FALSE, NULL);
      NtClose (thr);
    }
  如果 (evt)
    NtClose (evt);
  PVOID param = InterlockedExchangePointer (&cwt_param, NULL);
  如果 (param)
    cfree (param);
  HANDLE hdl = InterlockedExchangePointer (&get_handle (), NULL);
  如果 (hdl)
    NtClose (hdl);
  如果 (backing_file_handle && backing_file_handle != INVALID_HANDLE_VALUE)
    NtClose (backing_file_handle);
  HANDLE shm = InterlockedExchangePointer (&shmem_handle, NULL);
  如果 (shm)
    NtClose (shm);
  param = InterlockedExchangePointer ((PVOID *) &shmem, NULL);
  如果 (param)
    NtUnmapViewOfSection (NtCurrentProcess (), param);
  返回 0;
}

整数
fhandler_socket_unix::getpeereid (pid_t *pid, uid_t *euid, gid_t *egid)
{
  整数 ret = -1;

  如果 (get_socket_type () != SOCK_STREAM)
    {
      set_errno (EINVAL);
      返回 -1;
    }
  如果 (connect_state () != connected)
    set_errno (ENOTCONN);
  否则
    {
      __try
	{
	  state_lock ();
	  结构体 ucred *pcred = peer_cred ();
	  如果 (pid)
	    *pid = pcred->pid;
	  如果 (euid)
	    *euid = pcred->uid;
	  如果 (egid)
	    *egid = pcred->gid;
	  state_unlock ();
	  ret = 0;
	}
      __except (EFAULT) {}
      __endtry
    }
  返回 ret;
}

ssize_t
fhandler_socket_unix::recvmsg (结构体 msghdr *msg, 整数 flags)
{
  set_errno (EAFNOSUPPORT);
  返回 -1;
}

ssize_t
fhandler_socket_unix::recvfrom (空 *ptr, size_t len, 整数 flags,
				结构体 sockaddr *from, 整数 *fromlen)
{
  结构体 iovec iov;
  结构体 msghdr msg;
  ssize_t ret;

  iov.iov_base = ptr;
  iov.iov_len = len;
  msg.msg_name = from;
  msg.msg_namelen = from && fromlen ? *fromlen : 0;
  msg.msg_iov = &iov;
  msg.msg_iovlen = 1;
  msg.msg_control = NULL;
  msg.msg_controllen = 0;
  msg.msg_flags = 0;
  ret = recvmsg (&msg, flags);
  如果 (ret >= 0 && from && fromlen)
    *fromlen = msg.msg_namelen;
  返回 ret;
}

空
fhandler_socket_unix::read (空 *ptr, size_t& len)
{
  set_errno (EAFNOSUPPORT);
  len = 0;
  结构体 iovec iov;
  结构体 msghdr msg;

  iov.iov_base = ptr;
  iov.iov_len = len;
  msg.msg_name = NULL;
  msg.msg_namelen = 0;
  msg.msg_iov = &iov;
  msg.msg_iovlen = 1;
  msg.msg_control = NULL;
  msg.msg_controllen = 0;
  msg.msg_flags = 0;
  len = recvmsg (&msg, 0);
}

ssize_t
fhandler_socket_unix::readv (常量 结构体 iovec *常量 iov, 整数 iovcnt,
			     ssize_t tot)
{
  结构体 msghdr msg;

  msg.msg_name = NULL;
  msg.msg_namelen = 0;
  msg.msg_iov = (结构体 iovec *) iov;
  msg.msg_iovlen = iovcnt;
  msg.msg_control = NULL;
  msg.msg_controllen = 0;
  msg.msg_flags = 0;
  返回 recvmsg (&msg, 0);
}

ssize_t
fhandler_socket_unix::sendmsg (常量 结构体 msghdr *msg, 整数 flags)
{
  set_errno (EAFNOSUPPORT);
  返回 -1;
}

ssize_t
fhandler_socket_unix::sendto (常量 空 *in_ptr, size_t len, 整数 flags,
			       常量 结构体 sockaddr *to, 整数 tolen)
{
  结构体 iovec iov;
  结构体 msghdr msg;

  iov.iov_base = (空 *) in_ptr;
  iov.iov_len = len;
  msg.msg_name = (空 *) to;
  msg.msg_namelen = to ? tolen : 0;
  msg.msg_iov = &iov;
  msg.msg_iovlen = 1;
  msg.msg_control = NULL;
  msg.msg_controllen = 0;
  msg.msg_flags = 0;
  返回 sendmsg (&msg, flags);
}

ssize_t
fhandler_socket_unix::write (常量 空 *ptr, size_t len)
{
  结构体 iovec iov;
  结构体 msghdr msg;

  iov.iov_base = (空 *) ptr;
  iov.iov_len = len;
  msg.msg_name = NULL;
  msg.msg_namelen = 0;
  msg.msg_iov = &iov;
  msg.msg_iovlen = 1;
  msg.msg_control = NULL;
  msg.msg_controllen = 0;
  msg.msg_flags = 0;
  返回 sendmsg (&msg, 0);
}

ssize_t
fhandler_socket_unix::writev (常量 结构体 iovec *常量 iov, 整数 iovcnt,
			      ssize_t tot)
{
  结构体 msghdr msg;

  msg.msg_name = NULL;
  msg.msg_namelen = 0;
  msg.msg_iov = (结构体 iovec *) iov;
  msg.msg_iovlen = iovcnt;
  msg.msg_control = NULL;
  msg.msg_controllen = 0;
  msg.msg_flags = 0;
  返回 sendmsg (&msg, 0);
}

整数
fhandler_socket_unix::setsockopt (整数 level, 整数 optname, 常量 空 *optval,
				   socklen_t optlen)
{
  /* Preprocessing setsockopt. */
  开关 (level)
    {
    情况 SOL_SOCKET:
      开关 (optname)
	{
	情况 SO_PASSCRED:
	  如果 (optlen < (socklen_t) 大小 (整数))
	    {
	      set_errno (EINVAL);
	      返回 -1;
	    }

	  布尔类型 val;
	  val = !!*(整数 *) optval;
	  /* Using bind_lock here to make sure the autobind below is
	     covered.  This is the only place to set so_passcred anyway. */
	  bind_lock ();
	  如果 (val && binding_state () == unbound)
	    {
	      sun_name_t sun;

	      binding_state (bind_pending);
	      backing_file_handle = autobind (&sun);
	      如果 (!backing_file_handle)
		{
		  binding_state (unbound);
		  bind_unlock ();
		  返回 -1;
		}
	      sun_path (&sun);
	      binding_state (bound);
	    }
	  so_passcred (val);
	  bind_unlock ();
	  中断;

	情况 SO_REUSEADDR:
	  如果 (optlen < (socklen_t) 大小 (整数))
	    {
	      set_errno (EINVAL);
	      返回 -1;
	    }
	  reuseaddr (!!*(整数 *) optval);
	  中断;

	情况 SO_RCVBUF:
	  如果 (optlen < (socklen_t) 大小 (整数))
	    {
	      set_errno (EINVAL);
	      返回 -1;
	    }
	  rmem (*(整数 *) optval);
	  中断;

	情况 SO_SNDBUF:
	  如果 (optlen < (socklen_t) 大小 (整数))
	    {
	      set_errno (EINVAL);
	      返回 -1;
	    }
	  wmem (*(整数 *) optval);
	  中断;

	情况 SO_RCVTIMEO:
	情况 SO_SNDTIMEO:
	  如果 (optlen < (socklen_t) 大小 (结构体 timeval))
	    {
	      set_errno (EINVAL);
	      返回 -1;
	    }
	  如果 (!timeval_to_ms ((结构体 timeval *) optval,
			      (optname == SO_RCVTIMEO) ? rcvtimeo ()
						       : sndtimeo ()))
	  {
	    set_errno (EDOM);
	    返回 -1;
	  }
	  中断;

	默认:
	  /* AF_UNIX sockets simply ignore all other SOL_SOCKET options. */
	  中断;
	}
      中断;

    默认:
      set_errno (ENOPROTOOPT);
      返回 -1;
    }

  返回 0;
}

整数
fhandler_socket_unix::getsockopt (整数 level, 整数 optname, 常量 空 *optval,
				   socklen_t *optlen)
{
  /* Preprocessing getsockopt.*/
  开关 (level)
    {
    情况 SOL_SOCKET:
      开关 (optname)
	{
	情况 SO_ERROR:
	  {
	    如果 (*optlen < (socklen_t) 大小 (整数))
	      {
		set_errno (EINVAL);
		返回 -1;
	      }

	    整数 *e = (整数 *) optval;
	    LONG err;

	    err = so_error (0);
	    *e = err;
	    中断;
	  }

	情况 SO_PASSCRED:
	  {
	    如果 (*optlen < (socklen_t) 大小 (整数))
	      {
		set_errno (EINVAL);
		返回 -1;
	      }

	    整数 *e = (整数 *) optval;
	    *e = so_passcred ();
	    中断;
	  }

	情况 SO_PEERCRED:
	  {
	    结构体 ucred *cred = (结构体 ucred *) optval;

	    如果 (*optlen < (socklen_t) 大小 *cred)
	      {
		set_errno (EINVAL);
		返回 -1;
	      }
	    整数 ret = getpeereid (&cred->pid, &cred->uid, &cred->gid);
	    如果 (!ret)
	      *optlen = (socklen_t) 大小 *cred;
	    返回 ret;
	  }

	情况 SO_REUSEADDR:
	  {
	    无符号 整数 *reuse = (无符号 整数 *) optval;

	    如果 (*optlen < (socklen_t) 大小 *reuse)
	      {
		set_errno (EINVAL);
		返回 -1;
	      }
	    *reuse = reuseaddr ();
	    *optlen = (socklen_t) 大小 *reuse;
	    中断;
	  }

	情况 SO_RCVBUF:
	情况 SO_SNDBUF:
	  如果 (*optlen < (socklen_t) 大小 (整数))
	    {
	      set_errno (EINVAL);
	      返回 -1;
	    }
	  *(整数 *) optval = (optname == SO_RCVBUF) ? rmem () : wmem ();
	  中断;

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
	    中断;
	  }

	情况 SO_TYPE:
	  {
	    如果 (*optlen < (socklen_t) 大小 (整数))
	      {
		set_errno (EINVAL);
		返回 -1;
	      }
	    无符号 整数 *type = (无符号 整数 *) optval;
	    *type = get_socket_type ();
	    *optlen = (socklen_t) 大小 *type;
	    中断;
	  }

	/* AF_UNIX sockets simply ignore all other SOL_SOCKET options. */

	情况 SO_LINGER:
	  {
	    如果 (*optlen < (socklen_t) 大小 (结构体 linger))
	      {
		set_errno (EINVAL);
		返回 -1;
	      }
	    结构体 linger *linger = (结构体 linger *) optval;
	    memset (linger, 0, 大小 *linger);
	    *optlen = (socklen_t) 大小 *linger;
	    中断;
	  }

	默认:
	  {
	    如果 (*optlen < (socklen_t) 大小 (整数))
	      {
		set_errno (EINVAL);
		返回 -1;
	      }
	    无符号 整数 *val = (无符号 整数 *) optval;
	    *val = 0;
	    *optlen = (socklen_t) 大小 *val;
	    中断;
	  }
	}
      中断;

    默认:
      set_errno (ENOPROTOOPT);
      返回 -1;
    }

  返回 0;
}

整数
fhandler_socket_unix::ioctl (无符号 整数 cmd, 空 *p)
{
  整数 ret = -1;

  开关 (cmd)
    {
    情况 FIOASYNC:
    情况 _IOW('f', 125, 整数):
      中断;
    情况 FIONREAD:
    情况 _IOR('f', 127, 整数):
    情况 FIONBIO:
      {
	常量 布尔类型 was_nonblocking = is_nonblocking ();
	set_nonblocking (*(整数 *) p);
	常量 布尔类型 now_nonblocking = is_nonblocking ();
	如果 (was_nonblocking != now_nonblocking)
	  set_pipe_non_blocking (now_nonblocking);
	ret = 0;
	中断;
      }
    情况 SIOCATMARK:
      中断;
    默认:
      ret = fhandler_socket::ioctl (cmd, p);
      中断;
    }
  返回 ret;
}

整数
fhandler_socket_unix::fcntl (整数 cmd, intptr_t arg)
{
  如果 (get_flags () & O_PATH)
    /* We're viewing the socket as a disk file, but
       fhandler_base::fcntl suffices here. */
    返回 fhandler_base::fcntl (cmd, arg);

  整数 ret = -1;

  开关 (cmd)
    {
    情况 F_SETOWN:
      中断;
    情况 F_GETOWN:
      中断;
    情况 F_SETFL:
      {
	常量 布尔类型 was_nonblocking = is_nonblocking ();
	常量 整数 allowed_flags = O_APPEND | O_NONBLOCK;
	整数 new_flags = arg & allowed_flags;
	set_flags ((get_flags () & ~allowed_flags) | new_flags);
	常量 布尔类型 now_nonblocking = is_nonblocking ();
	如果 (was_nonblocking != now_nonblocking)
	  set_pipe_non_blocking (now_nonblocking);
	ret = 0;
	中断;
      }
    默认:
      ret = fhandler_socket::fcntl (cmd, arg);
      中断;
    }
  返回 ret;
}

整数
fhandler_socket_unix::fstat (结构体 stat *buf)
{
  如果 (!dev ().isfs ())
    /* fstat called on a socket. */
    返回 fhandler_socket::fstat (buf);

  /* stat/lstat on a socket file or fstat on a socket opened w/ O_PATH. */
  整数 ret = fhandler_base::fstat_fs (buf);
  如果 (!ret)
    {
      buf->st_mode = (buf->st_mode & ~S_IFMT) | S_IFSOCK;
      buf->st_size = 0;
    }
  返回 ret;
}

整数
fhandler_socket_unix::fstatvfs (结构体 statvfs *sfs)
{
  如果 (!dev ().isfs ())
    /* fstatvfs called on a socket. */
    返回 fhandler_socket::fstatvfs (sfs);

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
fhandler_socket_unix::fchmod (mode_t newmode)
{
  如果 (!dev ().isfs ())
    /* fchmod called on a socket. */
    返回 fhandler_socket::fchmod (newmode);

  /* chmod on a socket file.  [We won't get here if fchmod is called
     on a socket opened w/ O_PATH.] */
  fhandler_disk_file fh (pc);
  fh.get_device () = FH_FS;
  /* Kludge: Don't allow to remove read bit on socket files for
     user/group/other, if the accompanying write bit is set.  It would
     be nice to have exact permissions on a socket file, but it's
     necessary that somebody able to access the socket can always read
     the contents of the socket file to avoid spurious "permission
     denied" messages. */
  newmode |= (newmode & (S_IWUSR | S_IWGRP | S_IWOTH)) << 1;
  返回 fh.fchmod (S_IFSOCK | newmode);
}

整数
fhandler_socket_unix::fchown (uid_t uid, gid_t gid)
{
  如果 (!dev ().isfs ())
    /* fchown called on a socket. */
    返回 fhandler_socket::fchown (uid, gid);

  /* chown/lchown on a socket file.  [We won't get here if fchown is
     called on a socket opened w/ O_PATH.] */
  fhandler_disk_file fh (pc);
  返回 fh.fchown (uid, gid);
}

整数
fhandler_socket_unix::facl (整数 cmd, 整数 nentries, aclent_t *aclbufp)
{
  如果 (!dev ().isfs ())
    /* facl called on a socket. */
    返回 fhandler_socket::facl (cmd, nentries, aclbufp);

  /* facl on a socket file.  [We won't get here if facl is called on a
     socket opened w/ O_PATH.] */
  fhandler_disk_file fh (pc);
  返回 fh.facl (cmd, nentries, aclbufp);
}

整数
fhandler_socket_unix::link (常量 字符 *newpath)
{
  如果 (!dev ().isfs ())
    /* linkat w/ AT_EMPTY_PATH called on a socket not opened w/ O_PATH. */
    返回 fhandler_socket::link (newpath);
  /* link on a socket file or linkat w/ AT_EMPTY_PATH called on a
     socket opened w/ O_PATH. */
  fhandler_disk_file fh (pc);
  如果 (get_flags () & O_PATH)
    fh.set_handle (get_handle ());
  返回 fh.link (newpath);
}

#endif /* __WITH_AF_UNIX */
