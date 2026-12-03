/* fhandler_mqueue.cc: fhandler for POSIX message queue

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include "shared_info.h"
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "clock.h"
#include <stdio.h>
#include <mqueue.h>
#include <sys/param.h>

#define MSGSIZE(i)      roundup((i), sizeof(long))

#define FILESIZE	80

结构体 mq_attr defattr = { 0, 10, 8192, 0 };	/* Linux defaults. */

fhandler_mqueue::fhandler_mqueue () :
  fhandler_disk_file ()
{
  filebuf = (字符 *) ccalloc_abort (HEAP_BUF, 1, FILESIZE);
}

fhandler_mqueue::~fhandler_mqueue ()
{
  cfree (filebuf);
}

布尔类型
fhandler_mqueue::valid_path ()
{
  常量 字符 *posix_basename = get_name () + MQ_LEN;
  size_t len = strlen (posix_basename);
  如果 (len > 0 && len <= NAME_MAX && !strpbrk (posix_basename, "/\\"))
    返回 真;
  返回 假;
}

整数
fhandler_mqueue::open (整数 flags, mode_t mode)
{
  如果 (!valid_path ())
    {
      set_errno (EINVAL);
      返回 0;
    }
  /* FIXME: reopen by handle semantics missing yet */
  flags &= ~(O_NOCTTY | O_PATH | O_BINARY | O_TEXT);
  返回 mq_open (flags, mode, NULL);
}

整数
fhandler_mqueue::mq_open (整数 oflags, mode_t mode, 结构体 mq_attr *attr)
{
  NTSTATUS status;
  IO_STATUS_BLOCK io;
  PUNICODE_STRING mqstream;
  OBJECT_ATTRIBUTES oa;
  结构体 mq_info *mqinfo = NULL;
  布尔类型 created = 假;

  如果 ((oflags & ~(O_ACCMODE | O_CLOEXEC | O_CREAT | O_EXCL | O_NONBLOCK))
      || (oflags & O_ACCMODE) == O_ACCMODE)
    {
      set_errno (EINVAL);
      返回 0;
    }

  /* attach a stream suffix to the NT filename, thus creating a stream. */
  mqstream = pc.get_nt_native_path (&ro_u_mq_suffix);
  pc.get_object_attr (oa, sec_none_nih);

again:
  如果 (oflags & O_CREAT)
    {
      /* Create and disallow sharing */
      status = NtCreateFile (&get_handle (),
			     GENERIC_READ | GENERIC_WRITE | DELETE
			     | SYNCHRONIZE, &oa, &io, NULL,
			     FILE_ATTRIBUTE_NORMAL, FILE_SHARE_DELETE,
			     FILE_CREATE,
			     FILE_OPEN_FOR_BACKUP_INTENT
			     | FILE_SYNCHRONOUS_IO_NONALERT,
			     NULL, 0);
      如果 (!NT_SUCCESS (status))
	{
	  如果 (status == STATUS_OBJECT_NAME_COLLISION && (oflags & O_EXCL) == 0)
	    跳转 exists;
	  __seterrno_from_nt_status (status);
	  返回 0;
	}
      如果 (pc.has_acls ())
	set_created_file_access (get_handle (), pc, mode);
      created = 真;
      跳转 out;
    }
exists:
  /* Open the file, and loop while detecting a sharing violation. */
  当 (真)
    {
      status = NtOpenFile (&get_handle (),
			   GENERIC_READ | GENERIC_WRITE | SYNCHRONIZE,
			   &oa, &io, FILE_SHARE_VALID_FLAGS,
			   FILE_OPEN_FOR_BACKUP_INTENT
			   | FILE_SYNCHRONOUS_IO_NONALERT);
      如果 (NT_SUCCESS (status))
	中断;
      如果 (status == STATUS_OBJECT_NAME_NOT_FOUND && (oflags & O_CREAT))
	跳转 again;
      如果 (status != STATUS_SHARING_VIOLATION)
	{
	  __seterrno_from_nt_status (status);
	  返回 0;
	}
      Sleep (100L);
    }
out:
  /* We need the filename without STREAM_SUFFIX later on */
  mqstream->Length -= ro_u_mq_suffix.Length;
  mqstream->Buffer[mqstream->Length / 大小 (WCHAR)] = L'\0';

  如果 (created)
    {
      如果 (attr == NULL)
	attr = &defattr;
      /* Check minimum and maximum values.  The max values are pretty much
	 arbitrary, taken from the linux mq_overview man page, up to Linux
	 3.4.  These max values make sure that the internal mq_fattr
	 structure can use 32 bit types. */
      如果 (attr->mq_maxmsg <= 0 || attr->mq_maxmsg > 32768
	       || attr->mq_msgsize <= 0 || attr->mq_msgsize > 1048576)
	set_errno (EINVAL);
      否则
	mqinfo = mqinfo_create (attr, mode, oflags & O_NONBLOCK);
    }
  否则
    mqinfo = mqinfo_open (oflags & O_NONBLOCK);
  mq_open_finish (mqinfo != NULL, created);
  /* Set fhandler open flags */
  如果 (mqinfo)
    {
      set_access (GENERIC_READ | SYNCHRONIZE);
      close_on_exec (真);
      set_flags (oflags | O_CLOEXEC, O_BINARY);
      set_open_status ();
    }
  返回 mqinfo ? 1 : 0;
}

结构体 mq_info *
fhandler_mqueue::_mqinfo (SIZE_T filesize, mode_t mode, 整数 flags,
			  布尔类型 just_open)
{
  WCHAR buf[NAME_MAX + 大小 ("mqueue/XXX")];
  UNICODE_STRING uname;
  OBJECT_ATTRIBUTES oa;
  NTSTATUS status;
  LARGE_INTEGER fsiz = { QuadPart: (LONGLONG) filesize };
  PVOID mptr = NULL;

  /* Set sectsize prior to using filesize in NtMapViewOfSection.  It will
     get pagesize aligned, which breaks the next NtMapViewOfSection in fork. */
  mqinfo ()->mqi_sectsize = filesize;
  mqinfo ()->mqi_mode = mode;
  set_nonblocking (flags & O_NONBLOCK);

  __small_swprintf (buf, L"mqueue/mtx%s", get_name ());
  RtlInitUnicodeString (&uname, buf);
  InitializeObjectAttributes (&oa, &uname, OBJ_OPENIF | OBJ_CASE_INSENSITIVE,
                              get_shared_parent_dir (),
                              everyone_sd (CYG_MUTANT_ACCESS));
  status = NtCreateMutant (&mqinfo ()->mqi_lock, CYG_MUTANT_ACCESS, &oa,
			   FALSE);
  如果 (!NT_SUCCESS (status))
    跳转 err;

  wcsncpy (buf + 7, L"snd", 3);
  /* same length, no RtlInitUnicodeString required */
  InitializeObjectAttributes (&oa, &uname, OBJ_OPENIF | OBJ_CASE_INSENSITIVE,
                              get_shared_parent_dir (),
                              everyone_sd (CYG_EVENT_ACCESS));
  status = NtCreateEvent (&mqinfo ()->mqi_waitsend, CYG_EVENT_ACCESS, &oa,
			  NotificationEvent, FALSE);
  如果 (!NT_SUCCESS (status))
    跳转 err;
  wcsncpy (buf + 7, L"rcv", 3);
  /* same length, same attributes, no more init required */
  status = NtCreateEvent (&mqinfo ()->mqi_waitrecv, CYG_EVENT_ACCESS, &oa,
			  NotificationEvent, FALSE);
  如果 (!NT_SUCCESS (status))
    跳转 err;

  InitializeObjectAttributes (&oa, NULL, 0, NULL, NULL);
  status = NtCreateSection (&mqinfo ()->mqi_sect, SECTION_ALL_ACCESS, &oa,
			    &fsiz, PAGE_READWRITE, SEC_COMMIT, get_handle ());
  如果 (!NT_SUCCESS (status))
    跳转 err;

  status = NtMapViewOfSection (mqinfo ()->mqi_sect, NtCurrentProcess (),
			       &mptr, 0, filesize, NULL, &filesize,
			       ViewShare, MEM_TOP_DOWN, PAGE_READWRITE);
  如果 (!NT_SUCCESS (status))
    跳转 err;

  mqinfo ()->mqi_hdr = (结构体 mq_hdr *) mptr;

  /* Special problem on Cygwin.  /dev/mqueue is just a simple dir,
     so there's a chance normal files are created in there. */
  如果 (just_open && mqinfo ()->mqi_hdr->mqh_magic != MQI_MAGIC)
    {
      status = STATUS_ACCESS_DENIED;
      跳转 err;
    }

  mqinfo ()->mqi_magic = MQI_MAGIC;
  返回 mqinfo ();

err:
  如果 (mqinfo ()->mqi_sect)
    NtClose (mqinfo ()->mqi_sect);
  如果 (mqinfo ()->mqi_waitrecv)
    NtClose (mqinfo ()->mqi_waitrecv);
  如果 (mqinfo ()->mqi_waitsend)
    NtClose (mqinfo ()->mqi_waitsend);
  如果 (mqinfo ()->mqi_lock)
    NtClose (mqinfo ()->mqi_lock);
  __seterrno_from_nt_status (status);
  返回 NULL;
}

结构体 mq_info *
fhandler_mqueue::mqinfo_open (整数 flags)
{
  FILE_STANDARD_INFORMATION fsi;
  IO_STATUS_BLOCK io;
  NTSTATUS status;
  mode_t mode;

  fsi.EndOfFile.QuadPart = 0;
  status = NtQueryInformationFile (get_handle (), &io, &fsi, 大小 fsi,
				   FileStandardInformation);
  如果 (!NT_SUCCESS (status))
    {
      __seterrno_from_nt_status (status);
      返回 NULL;
    }
  如果 (get_file_attribute (get_handle (), pc, mode, NULL, NULL))
    mode = STD_RBITS | STD_WBITS;

  返回 _mqinfo (fsi.EndOfFile.QuadPart, mode, flags, 真);
}

结构体 mq_info *
fhandler_mqueue::mqinfo_create (结构体 mq_attr *attr, mode_t mode, 整数 flags)
{
  长整型 msgsize;
  off_t filesize = 0;
  FILE_END_OF_FILE_INFORMATION feofi;
  IO_STATUS_BLOCK io;
  NTSTATUS status;
  结构体 mq_info *mqinfo = NULL;

  msgsize = MSGSIZE (attr->mq_msgsize);
  filesize = 大小 (结构体 mq_hdr)
	     + (attr->mq_maxmsg * (大小 (结构体 msg_hdr) + msgsize));
  feofi.EndOfFile.QuadPart = filesize;
  status = NtSetInformationFile (get_handle (), &io, &feofi, 大小 feofi,
				 FileEndOfFileInformation);
  如果 (!NT_SUCCESS (status))
    {
      __seterrno_from_nt_status (status);
      返回 NULL;
    }

  mqinfo = _mqinfo (filesize, mode, flags, 假);

  如果 (mqinfo)
    {
      /* Initialize header at beginning of file */
      /* Create free list with all messages on it */
      int8_t *mptr;
      结构体 mq_hdr *mqhdr;
      结构体 msg_hdr *msghdr;

      mptr = (int8_t *) mqinfo->mqi_hdr;
      mqhdr = mqinfo->mqi_hdr;
      mqhdr->mqh_attr.mq_flags = 0;
      mqhdr->mqh_attr.mq_maxmsg = attr->mq_maxmsg;
      mqhdr->mqh_attr.mq_msgsize = attr->mq_msgsize;
      mqhdr->mqh_attr.mq_curmsgs = 0;
      mqhdr->mqh_nwait = 0;
      mqhdr->mqh_pid = 0;
      mqhdr->mqh_head = 0;
      mqhdr->mqh_magic = MQI_MAGIC;
      长整型 index = 大小 (结构体 mq_hdr);
      mqhdr->mqh_free = index;
      循环 (整数 i = 0; i < attr->mq_maxmsg - 1; i++)
	{
	  msghdr = (结构体 msg_hdr *) &mptr[index];
	  index += 大小 (结构体 msg_hdr) + msgsize;
	  msghdr->msg_next = index;
	}
      msghdr = (结构体 msg_hdr *) &mptr[index];
      msghdr->msg_next = 0;         /* end of free list */
    }

  返回 mqinfo;
}

空
fhandler_mqueue::mq_open_finish (布尔类型 success, 布尔类型 created)
{
  NTSTATUS status;
  HANDLE def_stream;
  OBJECT_ATTRIBUTES oa;
  IO_STATUS_BLOCK io;

  如果 (get_handle ())
    {
      /* If we have an open queue stream handle, close it and set it to NULL */
      HANDLE queue_stream = get_handle ();
      set_handle (NULL);
      如果 (success)
	{
	  /* In case of success, open the default stream for reading.  This
	     can be used to implement various IO functions without exposing
	     the actual message queue. */
	  pc.get_object_attr (oa, sec_none_nih);
	  status = NtOpenFile (&def_stream, GENERIC_READ | SYNCHRONIZE,
			       &oa, &io, FILE_SHARE_VALID_FLAGS,
			       FILE_OPEN_FOR_BACKUP_INTENT
			       | FILE_SYNCHRONOUS_IO_NONALERT);
	  如果 (NT_SUCCESS (status))
	    set_handle (def_stream);
	  否则 /* Note that we don't treat this as an error! */
	    {
	      debug_printf ("Opening default stream failed: status %y", status);
	      nohandle (真);
	    }
	}
      否则 如果 (created)
	{
	  /* In case of error at creation time, delete the file */
	  FILE_DISPOSITION_INFORMATION disp = { TRUE };

	  NtSetInformationFile (queue_stream, &io, &disp, 大小 disp,
				FileDispositionInformation);
	  /* We also have to set the delete disposition on the default stream,
	     otherwise only the queue stream will get deleted */
	  pc.get_object_attr (oa, sec_none_nih);
	  status = NtOpenFile (&def_stream, DELETE, &oa, &io,
			       FILE_SHARE_VALID_FLAGS,
			       FILE_OPEN_FOR_BACKUP_INTENT);
	  如果 (NT_SUCCESS (status))
	    {
	      NtSetInformationFile (def_stream, &io, &disp, 大小 disp,
				    FileDispositionInformation);
	      NtClose (def_stream);
	    }
	}
      NtClose (queue_stream);
    }
}

字符 *
fhandler_mqueue::get_proc_fd_name (字符 *buf)
{
  返回 strcpy (buf, strrchr (get_name (), '/'));
}

整数
fhandler_mqueue::fcntl (整数 cmd, intptr_t arg)
{
  整数 res;

  开关 (cmd)
    {
    情况 F_GETFD:
      res = close_on_exec () ? FD_CLOEXEC : 0;
      中断;
    情况 F_GETFL:
      res = get_flags ();
      debug_printf ("GETFL: %y", res);
      中断;
    默认:
      set_errno (EINVAL);
      res = -1;
      中断;
    }
  返回 res;
}

/* Do what fhandler_virtual does for read/lseek */
布尔类型
fhandler_mqueue::fill_filebuf ()
{
  无符号 长整型 qsize = 0;
  整数 notify = 0;
  整数 signo = 0;
  整数 notify_pid = 0;

  如果 (mutex_lock (mqinfo ()->mqi_lock, 真) == 0)
    {
      结构体 mq_hdr *mqhdr = mqinfo ()->mqi_hdr;
      int8_t *mptr = (int8_t *) mqhdr;
      结构体 msg_hdr *msghdr;
      循环 (长整型 index = mqhdr->mqh_head; index; index = msghdr->msg_next)
	{
	  msghdr = (结构体 msg_hdr *) &mptr[index];
	  qsize += msghdr->msg_len;
	}
      如果 (mqhdr->mqh_pid)
	{
	  notify = mqhdr->mqh_event.sigev_notify;
	  如果 (notify == SIGEV_SIGNAL)
	    signo = mqhdr->mqh_event.sigev_signo;
	  notify_pid = mqhdr->mqh_pid;
	}
      mutex_unlock (mqinfo ()->mqi_lock);
    }
  /* QSIZE:      bytes of all current msgs
     NOTIFY:     sigev_notify if there's a notifier
     SIGNO:      signal number if NOTIFY && sigev_notify == SIGEV_SIGNAL
     NOTIFY_PID: if NOTIFY pid */
  snprintf (filebuf, FILESIZE,
	    "QSIZE:%-10lu NOTIFY:%-5d SIGNO:%-5d NOTIFY_PID:%-6d\n",
	    qsize, notify, signo, notify_pid);
  filesize = strlen (filebuf);
  返回 真;
}

空
fhandler_mqueue::read (空 *in_ptr, size_t& len)
{
  如果 (len == 0)
    返回;
  如果 (!filebuf[0] && !fill_filebuf ())
    {
      len = (size_t) -1;
      返回;
    }
  如果 ((ssize_t) len > filesize - position)
    len = (size_t) (filesize - position);
  如果 ((ssize_t) len < 0)
    len = 0;
  否则
    memcpy (in_ptr, filebuf + position, len);
  position += len;
}

off_t
fhandler_mqueue::lseek (off_t offset, 整数 whence)
{
  如果 (!fill_filebuf ())
    返回 (off_t) -1;
  开关 (whence)
    {
    情况 SEEK_SET:
      position = offset;
      中断;
    情况 SEEK_CUR:
      position += offset;
      中断;
    情况 SEEK_END:
      position = filesize + offset;
      中断;
    默认:
      set_errno (EINVAL);
      返回 (off_t) -1;
    }
  返回 position;
}


整数
fhandler_mqueue::fstat (结构体 stat *buf)
{
  整数 ret = fhandler_disk_file::fstat (buf);
  如果 (!ret)
    {
      buf->st_size = FILESIZE;
      buf->st_dev = FH_MQUEUE;
    }
  返回 ret;
}

整数
fhandler_mqueue::_dup (HANDLE parent, fhandler_mqueue *fhc)
{
  __try
    {
      PVOID mptr = NULL;
      SIZE_T filesize = mqinfo ()->mqi_sectsize;
      NTSTATUS status;

      如果 (!DuplicateHandle (parent, mqinfo ()->mqi_sect,
			    GetCurrentProcess (), &fhc->mqinfo ()->mqi_sect,
			    0, FALSE, DUPLICATE_SAME_ACCESS))
	__leave;
      status = NtMapViewOfSection (mqinfo ()->mqi_sect, NtCurrentProcess (),
				   &mptr, 0, filesize, NULL, &filesize,
				   ViewShare, MEM_TOP_DOWN, PAGE_READWRITE);
      如果 (!NT_SUCCESS (status))
	api_fatal ("Mapping message queue failed in fork, status 0x%x\n",
		   status);

      fhc->mqinfo ()->mqi_hdr = (结构体 mq_hdr *) mptr;
      如果 (!DuplicateHandle (parent, mqinfo ()->mqi_waitsend,
			    GetCurrentProcess (), &fhc->mqinfo ()->mqi_waitsend,
			    0, FALSE, DUPLICATE_SAME_ACCESS))
	__leave;
      如果 (!DuplicateHandle (parent, mqinfo ()->mqi_waitrecv,
			    GetCurrentProcess (), &fhc->mqinfo ()->mqi_waitrecv,
			    0, FALSE, DUPLICATE_SAME_ACCESS))
	__leave;
      如果 (!DuplicateHandle (parent, mqinfo ()->mqi_lock,
			    GetCurrentProcess (), &fhc->mqinfo ()->mqi_lock,
			    0, FALSE, DUPLICATE_SAME_ACCESS))
	__leave;
      返回 0;
    }
  __except (EFAULT) {}
  __endtry
  返回 -1;
}

整数
fhandler_mqueue::dup (fhandler_base *child, 整数 flags)
{
  fhandler_mqueue *fhc = (fhandler_mqueue *) child;

  整数 ret = fhandler_disk_file::dup (child, flags);
  如果 (!ret)
    {
      memcpy (fhc->filebuf, filebuf, FILESIZE);
      ret = _dup (GetCurrentProcess (), fhc);
    }
  返回 ret;
}

空
fhandler_mqueue::fixup_after_fork (HANDLE parent)
{
  如果 (_dup (parent, 这个))
    api_fatal ("Creating IPC object failed in fork, %E");
}

整数
fhandler_mqueue::ioctl (无符号 整数 cmd, 空 *buf)
{
  返回 fhandler_base::ioctl (cmd, buf);
}

整数
fhandler_mqueue::close (整数 flag)
{
  __try
    {
      mqinfo ()->mqi_magic = 0;          /* just in case */
      NtUnmapViewOfSection (NtCurrentProcess (), mqinfo ()->mqi_hdr);
      NtClose (mqinfo ()->mqi_sect);
      NtClose (mqinfo ()->mqi_waitsend);
      NtClose (mqinfo ()->mqi_waitrecv);
      NtClose (mqinfo ()->mqi_lock);
    }
  __except (0) {}
  __endtry
  返回 0;
}

整数
fhandler_mqueue::mutex_lock (HANDLE mtx, 布尔类型 eintr)
{
  开关 (cygwait (mtx, cw_infinite, cw_cancel | cw_cancel_self
				     | (eintr ? cw_sig_eintr : cw_sig_restart)))
    {
    情况 WAIT_OBJECT_0:
    情况 WAIT_ABANDONED_0:
      返回 0;
    情况 WAIT_SIGNALED:
      set_errno (EINTR);
      返回 1;
    默认:
      中断;
    }
  返回 geterrno_from_win_error ();
}

整数
fhandler_mqueue::mutex_unlock (HANDLE mtx)
{
  返回 ReleaseMutex (mtx) ? 0 : geterrno_from_win_error ();
}

整数
fhandler_mqueue::cond_timedwait (HANDLE evt, HANDLE mtx,
				 常量 结构体 timespec *abstime)
{
  HANDLE w4[4] = { evt, };
  DWORD cnt = 2;
  DWORD timer_idx = 0;
  整数 ret = 0;

  wait_signal_arrived here (w4[1]);
  如果 ((w4[cnt] = pthread::get_cancel_event ()) != NULL)
    ++cnt;
  如果 (abstime)
    {
      如果 (!valid_timespec (*abstime))
	返回 EINVAL;

      /* If a timeout is set, we create a waitable timer to wait for.
	 This is the easiest way to handle the absolute timeout value, given
	 that NtSetTimer also takes absolute times and given the double
	 dependency on evt *and* mtx, which requires to call WFMO twice. */
      NTSTATUS status;
      LARGE_INTEGER duetime;

      timer_idx = cnt++;
      status = NtCreateTimer (&w4[timer_idx], TIMER_ALL_ACCESS, NULL,
			      NotificationTimer);
      如果 (!NT_SUCCESS (status))
	返回 geterrno_from_nt_status (status);
      timespec_to_filetime (abstime, &duetime);
      status = NtSetTimer (w4[timer_idx], &duetime, NULL, NULL, FALSE, 0, NULL);
      如果 (!NT_SUCCESS (status))
	{
	  NtClose (w4[timer_idx]);
	  返回 geterrno_from_nt_status (status);
	}
    }
  ResetEvent (evt);
  如果 ((ret = mutex_unlock (mtx)) != 0)
    返回 ret;
  /* Everything's set up, so now wait for the event to be signalled. */
restart1:
  开关 (WaitForMultipleObjects (cnt, w4, FALSE, INFINITE))
    {
    情况 WAIT_OBJECT_0:
      中断;
    情况 WAIT_OBJECT_0 + 1:
      如果 (_my_tls.call_signal_handler ())
	跳转 restart1;
      ret = EINTR;
      中断;
    情况 WAIT_OBJECT_0 + 2:
      如果 (timer_idx != 2)
	pthread::static_cancel_self ();
      fallthrough;
    情况 WAIT_OBJECT_0 + 3:
      ret = ETIMEDOUT;
      中断;
    默认:
      ret = geterrno_from_win_error ();
      中断;
    }
  如果 (ret == 0)
    {
      /* At this point we need to lock the mutex.  The wait is practically
	 the same as before, just that we now wait on the mutex instead of the
	 event. */
    restart2:
      w4[0] = mtx;
      开关 (WaitForMultipleObjects (cnt, w4, FALSE, INFINITE))
	{
	情况 WAIT_OBJECT_0:
	情况 WAIT_ABANDONED_0:
	  中断;
	情况 WAIT_OBJECT_0 + 1:
	  如果 (_my_tls.call_signal_handler ())
	    跳转 restart2;
	  ret = EINTR;
	  中断;
	情况 WAIT_OBJECT_0 + 2:
	  如果 (timer_idx != 2)
	    pthread_testcancel ();
	  fallthrough;
	情况 WAIT_OBJECT_0 + 3:
	  ret = ETIMEDOUT;
	  中断;
	默认:
	  ret = geterrno_from_win_error ();
	  中断;
	}
    }
  如果 (timer_idx)
    {
      如果 (ret != ETIMEDOUT)
	NtCancelTimer (w4[timer_idx], NULL);
      NtClose (w4[timer_idx]);
    }
  返回 ret;
}

空
fhandler_mqueue::cond_signal (HANDLE evt)
{
  SetEvent (evt);
}

整数
fhandler_mqueue::mq_getattr (结构体 mq_attr *mqstat)
{
  整数 n;
  结构体 mq_hdr *mqhdr;
  结构体 mq_fattr *attr;

  __try
    {
      mqhdr = mqinfo ()->mqi_hdr;
      attr = &mqhdr->mqh_attr;
      如果 ((n = mutex_lock (mqinfo ()->mqi_lock, 假)) != 0)
	{
	  errno = n;
	  __leave;
	}
      mqstat->mq_flags = is_nonblocking () ? O_NONBLOCK : 0;   /* per-open */
      mqstat->mq_maxmsg = attr->mq_maxmsg;    /* remaining three per-queue */
      mqstat->mq_msgsize = attr->mq_msgsize;
      mqstat->mq_curmsgs = attr->mq_curmsgs;

      mutex_unlock (mqinfo ()->mqi_lock);
      返回 0;
    }
  __except (EBADF) {}
  __endtry
  返回 -1;
}

整数
fhandler_mqueue::mq_setattr (常量 结构体 mq_attr *mqstat,
			     结构体 mq_attr *omqstat)
{
  整数 n;
  结构体 mq_hdr *mqhdr;
  结构体 mq_fattr *attr;

  __try
    {
      mqhdr = mqinfo ()->mqi_hdr;
      attr = &mqhdr->mqh_attr;
      如果 ((n = mutex_lock (mqinfo ()->mqi_lock, 假)) != 0)
	{
	  errno = n;
	  __leave;
	}

      如果 (omqstat != NULL)
	{
	  omqstat->mq_flags = is_nonblocking () ? O_NONBLOCK : 0;
	  omqstat->mq_maxmsg = attr->mq_maxmsg;
	  omqstat->mq_msgsize = attr->mq_msgsize;
	  omqstat->mq_curmsgs = attr->mq_curmsgs; /* and current status */
	}

      set_nonblocking (mqstat->mq_flags & O_NONBLOCK);

      mutex_unlock (mqinfo ()->mqi_lock);
      返回 0;
    }
  __except (EBADF) {}
  __endtry
  返回 -1;
}

整数
fhandler_mqueue::mq_notify (常量 结构体 sigevent *notification)
{
  整数 n;
  pid_t pid;
  结构体 mq_hdr *mqhdr;

  __try
    {
      mqhdr = mqinfo ()->mqi_hdr;
      如果 ((n = mutex_lock (mqinfo ()->mqi_lock, 假)) != 0)
	{
	  errno = n;
	  __leave;
	}

      pid = myself->pid;
      如果 (!notification)
	{
	  如果 (mqhdr->mqh_pid == pid)
	      mqhdr->mqh_pid = 0;     /* unregister calling process */
	}
      否则
	{
	  如果 (mqhdr->mqh_pid != 0)
	    {
	      如果 (kill (mqhdr->mqh_pid, 0) != -1 || errno != ESRCH)
		{
		  set_errno (EBUSY);
		  mutex_unlock (mqinfo ()->mqi_lock);
		  __leave;
		}
	    }
	  mqhdr->mqh_pid = pid;
	  mqhdr->mqh_event = *notification;
	}
      mutex_unlock (mqinfo ()->mqi_lock);
      返回 0;
    }
  __except (EBADF) {}
  __endtry
  返回 -1;
}

整数
fhandler_mqueue::mq_timedsend (常量 字符 *ptr, size_t len, 无符号 整数 prio,
			       常量 结构体 timespec *abstime)
{
  整数 n;
  长整型 index, freeindex;
  int8_t *mptr;
  结构体 sigevent *sigev;
  结构体 mq_hdr *mqhdr;
  结构体 mq_fattr *attr;
  结构体 msg_hdr *msghdr, *nmsghdr, *pmsghdr;
  布尔类型 mutex_locked = 假;
  整数 ret = -1;

  pthread_testcancel ();

  __try
    {
      如果 (prio >= MQ_PRIO_MAX)
	{
	  set_errno (EINVAL);
	  __leave;
	}

      mqhdr = mqinfo ()->mqi_hdr;     /* struct pointer */
      mptr = (int8_t *) mqhdr;        /* byte pointer */
      attr = &mqhdr->mqh_attr;
      如果 ((n = mutex_lock (mqinfo ()->mqi_lock, 真)) != 0)
	{
	  errno = n;
	  __leave;
	}
      mutex_locked = 真;
      如果 (len > (size_t) attr->mq_msgsize)
	{
	  set_errno (EMSGSIZE);
	  __leave;
	}
      如果 (attr->mq_curmsgs == 0)
	{
	  如果 (mqhdr->mqh_pid != 0 && mqhdr->mqh_nwait == 0)
	    {
	      sigev = &mqhdr->mqh_event;
	      如果 (sigev->sigev_notify == SIGEV_SIGNAL)
		sigqueue (mqhdr->mqh_pid, sigev->sigev_signo,
			  sigev->sigev_value);
	      mqhdr->mqh_pid = 0;             /* unregister */
	    }
	}
      否则 如果 (attr->mq_curmsgs >= attr->mq_maxmsg)
	{
	  /* Queue is full */
	  如果 (is_nonblocking ())
	    {
	      set_errno (EAGAIN);
	      __leave;
	    }
	  /* Wait for room for one message on the queue */
	  当 (attr->mq_curmsgs >= attr->mq_maxmsg)
	    {
	      整数 ret = cond_timedwait (mqinfo ()->mqi_waitsend,
					mqinfo ()->mqi_lock, abstime);
	      如果 (ret != 0)
		{
		  set_errno (ret);
		  __leave;
		}
	    }
	}

      /* nmsghdr will point to new message */
      如果 ((freeindex = mqhdr->mqh_free) == 0)
	api_fatal ("mq_send: curmsgs = %ld; free = 0", attr->mq_curmsgs);

      nmsghdr = (结构体 msg_hdr *) &mptr[freeindex];
      nmsghdr->msg_prio = prio;
      nmsghdr->msg_len = len;
      memcpy (nmsghdr + 1, ptr, len);         /* copy message from caller */
      mqhdr->mqh_free = nmsghdr->msg_next;    /* new freelist head */

      /* Find right place for message in linked list */
      index = mqhdr->mqh_head;
      pmsghdr = (结构体 msg_hdr *) &(mqhdr->mqh_head);
      当 (index)
	{
	  msghdr = (结构体 msg_hdr *) &mptr[index];
	  如果 (prio > msghdr->msg_prio)
	    {
	      nmsghdr->msg_next = index;
	      pmsghdr->msg_next = freeindex;
	      中断;
	    }
	  index = msghdr->msg_next;
	  pmsghdr = msghdr;
	}
      如果 (index == 0)
	{
	  /* Queue was empty or new goes at end of list */
	  pmsghdr->msg_next = freeindex;
	  nmsghdr->msg_next = 0;
	}
      /* Wake up anyone blocked in mq_receive waiting for a message */
      如果 (attr->mq_curmsgs == 0)
	cond_signal (mqinfo ()->mqi_waitrecv);
      attr->mq_curmsgs++;

      ret = 0;
    }
  __except (EBADF) {}
  __endtry
  如果 (mutex_locked)
    mutex_unlock (mqinfo ()->mqi_lock);
  返回 ret;
}

ssize_t
fhandler_mqueue::mq_timedrecv (字符 *ptr, size_t maxlen, 无符号 整数 *priop,
			       常量 结构体 timespec *abstime)
{
  整数 n;
  长整型 index;
  int8_t *mptr;
  ssize_t len = -1;
  结构体 mq_hdr *mqhdr;
  结构体 mq_fattr *attr;
  结构体 msg_hdr *msghdr;
  布尔类型 mutex_locked = 假;

  pthread_testcancel ();

  __try
    {
      mqhdr = mqinfo ()->mqi_hdr;     /* struct pointer */
      mptr = (int8_t *) mqhdr;        /* byte pointer */
      attr = &mqhdr->mqh_attr;
      如果 ((n = mutex_lock (mqinfo ()->mqi_lock, 真)) != 0)
	{
	  errno = n;
	  __leave;
	}
      mutex_locked = 真;
      如果 (maxlen < (size_t) attr->mq_msgsize)
	{
	  set_errno (EMSGSIZE);
	  __leave;
	}
      如果 (attr->mq_curmsgs == 0)	/* queue is empty */
	{
	  如果 (is_nonblocking ())
	    {
	      set_errno (EAGAIN);
	      __leave;
	    }
	  /* Wait for a message to be placed onto queue */
	  mqhdr->mqh_nwait++;
	  当 (attr->mq_curmsgs == 0)
	    {
	      整数 ret = cond_timedwait (mqinfo ()->mqi_waitrecv,
					mqinfo ()->mqi_lock, abstime);
	      如果 (ret != 0)
		{
		  set_errno (ret);
		  __leave;
		}
	    }
	  mqhdr->mqh_nwait--;
	}

      如果 ((index = mqhdr->mqh_head) == 0)
	api_fatal ("mq_receive: curmsgs = %ld; head = 0", attr->mq_curmsgs);

      msghdr = (结构体 msg_hdr *) &mptr[index];
      mqhdr->mqh_head = msghdr->msg_next;     /* new head of list */
      len = msghdr->msg_len;
      memcpy(ptr, msghdr + 1, len);           /* copy the message itself */
      如果 (priop != NULL)
	*priop = msghdr->msg_prio;

      /* Just-read message goes to front of free list */
      msghdr->msg_next = mqhdr->mqh_free;
      mqhdr->mqh_free = index;

      /* Wake up anyone blocked in mq_send waiting for room */
      如果 (attr->mq_curmsgs == attr->mq_maxmsg)
	cond_signal (mqinfo ()->mqi_waitsend);
      attr->mq_curmsgs--;
    }
  __except (EBADF) {}
  __endtry
  如果 (mutex_locked)
    mutex_unlock (mqinfo ()->mqi_lock);
  返回 len;
}
