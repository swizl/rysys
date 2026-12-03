/* fhandler_pipe.cc: pipes for Cygwin.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include <stdlib.h>
#include <sys/socket.h>
#include "cygerrno.h"
#include "security.h"
#include "path.h"
#include "fhandler.h"
#include "select.h"
#include "dtable.h"
#include "cygheap.h"
#include "pinfo.h"
#include "shared_info.h"
#include "tls_pbuf.h"
#include "sigproc.h"
#include <assert.h>

/* This is only to be used for writing.  When reading,
STATUS_PIPE_EMPTY simply means there's no data to be read. */
#define STATUS_PIPE_IS_CLOSED(status)	\
		({ NTSTATUS _s = (status); \
		   _s == STATUS_PIPE_CLOSING \
		   || _s == STATUS_PIPE_BROKEN \
		   || _s == STATUS_PIPE_EMPTY; })

fhandler_pipe_fifo::fhandler_pipe_fifo ()
  : fhandler_base (),
    status (),
    pipe_buf_size (DEFAULT_PIPEBUFSIZE),
    pipe_mtx (NULL)
{
}


fhandler_pipe::fhandler_pipe ()
  : fhandler_pipe_fifo (), popen_pid (0)
{
  need_fork_fixup (真);
}

/* The following function is intended for fhandler_pipe objects
   created by the second version of fhandler_pipe::create below.  See
   the comment preceding the latter.

   In addition to setting the blocking mode of the pipe handle, it
   also sets the pipe's read mode to byte_stream unconditionally. */
NTSTATUS
fhandler_pipe::set_pipe_non_blocking (布尔类型 nonblocking)
{
  NTSTATUS status;
  IO_STATUS_BLOCK io;
  FILE_PIPE_INFORMATION fpi;

  fpi.ReadMode = FILE_PIPE_BYTE_STREAM_MODE;
  fpi.CompletionMode = nonblocking ? FILE_PIPE_COMPLETE_OPERATION
    : FILE_PIPE_QUEUE_OPERATION;
  status = NtSetInformationFile (get_handle (), &io, &fpi, 大小 fpi,
				 FilePipeInformation);
  如果 (!NT_SUCCESS (status))
    debug_printf ("NtSetInformationFile(FilePipeInformation): %y", status);
  返回 status;
}

整数
fhandler_pipe::init (HANDLE f, DWORD a, mode_t mode, int64_t uniq_id)
{
  /* FIXME: Have to clean this up someday
     FIXME: Do we have to check for both !get_win32_name() and
     !*get_win32_name()? */
  如果 ((!get_win32_name () || !*get_win32_name ()) && get_name ())
    {
      字符 *d;
      常量 字符 *s;
      字符 *hold_normalized_name = (字符 *) alloca (strlen (get_name ()) + 1);
      循环 (s = get_name (), d = hold_normalized_name; *s; s++, d++)
	如果 (*s == '/')
	  *d = '\\';
	否则
	  *d = *s;
      *d = '\0';
      set_name (hold_normalized_name);
    }

  布尔类型 opened_properly = a & FILE_CREATE_PIPE_INSTANCE;
  a &= ~FILE_CREATE_PIPE_INSTANCE;
  fhandler_base::init (f, a, mode);
  close_on_exec (mode & O_CLOEXEC);
  set_ino (uniq_id);
  set_unique_id (uniq_id | !!(mode & GENERIC_WRITE));
  如果 (opened_properly)
    /* Set pipe always blocking and simulate non-blocking mode in
       raw_read()/raw_write() to allow signal handling even with
       FILE_SYNCHRONOUS_IO_NONALERT. */
    set_pipe_non_blocking (假);

  返回 1;
}

外部 "C" 整数 sscanf (常量 字符 *, 常量 字符 *, ...);

整数
fhandler_pipe::open (整数 flags, mode_t mode)
{
  HANDLE proc, nio_hdl = NULL;
  int64_t uniq_id;
  fhandler_pipe *fh = NULL, *fhr = NULL, *fhw = NULL;
  size_t size;
  整数 pid, rwflags = (flags & O_ACCMODE);
  布尔类型 inh;
  布尔类型 got_one = 假;

  如果 (sscanf (get_name (), "/proc/%d/fd/pipe:[%llu]",
	      &pid, (长整型 长整型 *) &uniq_id) < 2)
    {
      set_errno (ENOENT);
      返回 0;
    }
  如果 (pid == myself->pid)
    {
      cygheap_fdenum cfd (真);
      当 (cfd.next () >= 0)
	{
	  /* Windows doesn't allow to copy a pipe HANDLE with another access
	     mode.  So we check for read and write side of pipe and try to
	     find the one matching the requested access mode. */
	  如果 (cfd->get_unique_id () == uniq_id)
	    got_one = 真;
	  否则 如果 (cfd->get_unique_id () == uniq_id + 1)
	    got_one = 真;
	  否则
	    继续;
	  如果 ((rwflags == O_RDONLY && !(cfd->get_access () & GENERIC_READ))
	      || (rwflags == O_WRONLY && !(cfd->get_access () & GENERIC_WRITE)))
	    继续;
	  copy_from (cfd);
	  set_handle (NULL);
	  pc.close_conv_handle ();
	  如果 (!cfd->dup (这个, flags))
	    返回 1;
	  返回 0;
	}
      /* Found the pipe but access mode didn't match? EACCES.
	 Otherwise ENOENT */
      set_errno (got_one ? EACCES : ENOENT);
      返回 0;
    }

  pinfo p (pid);
  如果 (!p)
    {
      set_errno (ESRCH);
      返回 0;
    }
  如果 (!(proc = OpenProcess (PROCESS_DUP_HANDLE, 假, p->dwProcessId)))
    {
      __seterrno ();
      返回 0;
    }
  fhr = p->pipe_fhandler (uniq_id, size);
  如果 (fhr && rwflags == O_RDONLY)
    fh = fhr;
  否则
    {
      fhw = p->pipe_fhandler (uniq_id + 1, size);
      如果 (fhw && rwflags == O_WRONLY)
	fh = fhw;
    }
  如果 (!fh)
    {
      /* Too bad, but Windows only allows the same access mode when dup'ing
	 the pipe. */
      set_errno (fhr || fhw ? EACCES : ENOENT);
      跳转 out;
    }
  inh = !(flags & O_CLOEXEC);
  如果 (!DuplicateHandle (proc, fh->get_handle (), GetCurrentProcess (),
			&nio_hdl, 0, inh, DUPLICATE_SAME_ACCESS))
    {
      __seterrno ();
      跳转 out;
    }
  init (nio_hdl, fh->get_access (), mode & O_TEXT ?: O_BINARY,
	fh->get_plain_ino ());
  cfree (fh);
  CloseHandle (proc);
  返回 1;
out:
  如果 (nio_hdl)
    CloseHandle (nio_hdl);
  如果 (fh)
    free (fh);
  如果 (proc)
    CloseHandle (proc);
  返回 0;
}

外部 "C" 整数 swscanf (常量 宽字符 *, 常量 宽字符 *, ...);

静态 字符 *
取互斥名 (HANDLE h, 常量 字符 *io, 字符 *name)
{
  ULONG len;
  NTSTATUS status;
  tmp_pathbuf tp;
  OBJECT_NAME_INFORMATION *ntfn = (OBJECT_NAME_INFORMATION *) tp.w_get ();
  DWORD pid;
  LONG uniq_id;

  status = NtQueryObject (h, ObjectNameInformation, ntfn, 65536, &len);
  如果 (!NT_SUCCESS (status) || !ntfn->Name.Buffer)
    返回 NULL;
  ntfn->Name.Buffer[ntfn->Name.Length / 大小 (WCHAR)] = L'\0';
  WCHAR *p = wcschr (ntfn->Name.Buffer, L'-');
  如果 (p == NULL)
    返回 NULL;
  如果 (2 != swscanf (p, L"-%u-pipe-nt-0x%x", &pid, &uniq_id))
    返回 NULL;
  __small_sprintf (name, "cygpipe.%s.mutex.%u-%p",
		   io, pid, (intptr_t) uniq_id);
  返回 name;
}

布尔类型
fhandler_pipe::open_setup (整数 flags)
{
  如果 (!fhandler_base::open_setup (flags))
    返回 假;
  如果 (!pipe_mtx)
    {
      SECURITY_ATTRIBUTES *sa = sec_none_cloexec (flags);
      字符 name[MAX_PATH];
      常量 字符 *io = get_device () == FH_PIPER ? "input" : "output";
      字符 *mtx_name = 取互斥名 (get_handle (), io, name);
      pipe_mtx = CreateMutex (sa, FALSE, mtx_name);
      如果 (!pipe_mtx)
	{
	  debug_printf ("CreateMutex pipe_mtx failed: %E");
	  返回 假;
	}
    }
  返回 真;
}

off_t
fhandler_pipe::lseek (off_t offset, 整数 whence)
{
  debug_printf ("(%D, %d)", offset, whence);
  set_errno (ESPIPE);
  返回 -1;
}

整数
fhandler_pipe::fadvise (off_t offset, off_t length, 整数 advice)
{
  返回 ESPIPE;
}

整数
fhandler_pipe::fallocate (整数 mode, off_t offset, off_t length)
{
  返回 (mode & __FALLOC_FL_TRUNCATE) ? EINVAL : ESPIPE;
}

字符 *
fhandler_pipe::get_proc_fd_name (字符 *buf)
{
  __small_sprintf (buf, "pipe:[%U]", get_plain_ino ());
  返回 buf;
}

空
fhandler_pipe::release_select_sem (常量 字符 *from)
{
  LONG n_release = get_obj_handle_count (select_sem)
      - get_obj_handle_count (get_handle ());
  debug_printf("%s(%s) release %d", from,
	       get_dev () == FH_PIPER ? "PIPER" : "PIPEW", n_release);
  如果 (n_release)
    ReleaseSemaphore (select_sem, n_release, NULL);
}

空
fhandler_pipe::raw_read (空 *ptr, size_t& len)
{
  size_t nbytes = 0;
  NTSTATUS status = STATUS_SUCCESS;
  IO_STATUS_BLOCK io;
  ULONGLONG t0 = GetTickCount64 (); /* Init timer */
  常量 ULONGLONG t0_threshold = 20;

  如果 (!len)
    返回;

  DWORD timeout = is_nonblocking () ? 0 : INFINITE;
  DWORD waitret = cygwait (pipe_mtx, timeout);
  开关 (waitret)
    {
    情况 WAIT_OBJECT_0:
      中断;
    情况 WAIT_TIMEOUT:
      set_errno (EAGAIN);
      len = (size_t) -1;
      返回;
    情况 WAIT_SIGNALED:
      set_errno (EINTR);
      len = (size_t) -1;
      返回;
    情况 WAIT_CANCELED:
      pthread::static_cancel_self ();
      /* NOTREACHED */
    默认:
      /* Should not reach here. */
      __seterrno ();
      len = (size_t) -1;
      返回;
    }
  当 (nbytes < len)
    {
      ULONG_PTR nbytes_now = 0;
      ULONG len1 = (ULONG) (len - nbytes);
      DWORD select_sem_timeout = 0;

      FILE_PIPE_LOCAL_INFORMATION fpli;
      status = NtQueryInformationFile (get_handle (), &io,
				       &fpli, 大小 (fpli),
				       FilePipeLocalInformation);
      如果 (NT_SUCCESS (status))
	{
	  如果 (fpli.ReadDataAvailable == 0)
	    {
	      如果 (fpli.NamedPipeState == FILE_PIPE_CLOSING_STATE)
		/* EOF */
		中断;
	      如果 (nbytes != 0)
		中断;
	      如果 (is_nonblocking ())
		{
		  set_errno (EAGAIN);
		  nbytes = (size_t) -1;
		  中断;
		}
	      /* If the pipe is a non-cygwin pipe, select_sem trick
		 does not work. As a result, the following cygwait()
		 will return only after timeout occurs. This causes
		 performance degradation. However, setting timeout
		 to zero causes high CPU load. So, set timeout to
		 non-zero only when select_sem is valid or pipe is
		 not ready to read for more than t0_threshold.
		 This prevents both the performance degradation and
		 the high CPU load. */
	      如果 (select_sem || GetTickCount64 () - t0 > t0_threshold)
		select_sem_timeout = 1;
	      waitret = cygwait (select_sem, select_sem_timeout);
	      如果 (waitret == WAIT_CANCELED)
		pthread::static_cancel_self ();
	      否则 如果 (waitret == WAIT_SIGNALED)
		{
		  set_errno (EINTR);
		  nbytes = (size_t) -1;
		  中断;
		}
	      继续;
	    }
	}
      否则 如果 (nbytes != 0)
	中断;
      否则 如果 (status == STATUS_END_OF_FILE || status == STATUS_PIPE_BROKEN)
	/* EOF */
	中断;
      否则 如果 (!NT_SUCCESS (status) && is_nonblocking ())
	{
	  status = set_pipe_non_blocking (真);
	  如果 (status == STATUS_END_OF_FILE || status == STATUS_PIPE_BROKEN)
	    /* EOF */
	    中断;
	  如果 (!NT_SUCCESS (status))
	    {
	      /* Cannot continue. What should we do? */
	      set_errno (EIO);
	      nbytes = (size_t) -1;
	      中断;
	    }
	  real_non_blocking_mode = 真;
	}
      status = NtReadFile (get_handle (), NULL, NULL, NULL, &io, ptr,
			   len1, NULL, NULL);
      如果 (real_non_blocking_mode)
	{
	  set_pipe_non_blocking (假);
	  real_non_blocking_mode = 假;
	}
      如果 (isclosed ())  /* A signal handler might have closed the fd. */
	{
	  set_errno (EBADF);
	  nbytes = (size_t) -1;
	}
      否则 如果 (NT_SUCCESS (status) || status == STATUS_BUFFER_OVERFLOW)
	{
	  nbytes_now = io.Information;
	  ptr = ((字符 *) ptr) + nbytes_now;
	  nbytes += nbytes_now;
	  如果 (select_sem && nbytes_now > 0)
	    release_select_sem ("raw_read");
	}
      否则
	{
	  /* Some errors are not really errors.  Detect such cases here.  */
	  开关 (status)
	    {
	    情况 STATUS_END_OF_FILE:
	    情况 STATUS_PIPE_BROKEN:
	      /* This is really EOF.  */
	      中断;
	    情况 STATUS_PIPE_LISTENING:
	    情况 STATUS_PIPE_EMPTY:
	      /* Only for real_non_blocking_mode */
	      如果 (nbytes != 0)
		中断;
	      set_errno (EAGAIN);
	      nbytes = (size_t) -1;
	      中断;
	    默认:
	      __seterrno_from_nt_status (status);
	      nbytes = (size_t) -1;
	      中断;
	    }
	}

      如果 ((nbytes_now == 0 && !NT_SUCCESS (status))
	  || status == STATUS_BUFFER_OVERFLOW)
	中断;
    }
  ReleaseMutex (pipe_mtx);
  len = nbytes;
}

ssize_t
fhandler_pipe_fifo::raw_write (常量 空 *ptr, size_t len)
{
  size_t nbytes = 0;
  ULONG chunk;
  NTSTATUS status = STATUS_SUCCESS;
  IO_STATUS_BLOCK io;
  HANDLE evt;
  布尔类型 short_write_once = 假;

  如果 (!len)
    返回 0;

  ssize_t avail = pipe_buf_size;

  /* Workaround for native ninja. Native ninja creates pipe with size == 0,
     and starts cygwin process with that pipe. */
  如果 (avail == 0)
    avail = PIPE_BUF;

  如果 (pipe_mtx) /* pipe_mtx is NULL in the fifo case */
    {
      DWORD timeout = is_nonblocking () ? 0 : INFINITE;
      DWORD waitret = cygwait (pipe_mtx, timeout);
      开关 (waitret)
	{
	情况 WAIT_OBJECT_0:
	  中断;
	情况 WAIT_TIMEOUT:
	  set_errno (EAGAIN);
	  返回 -1;
	情况 WAIT_SIGNALED:
	  set_errno (EINTR);
	  返回 -1;
	情况 WAIT_CANCELED:
	  pthread::static_cancel_self ();
	  /* NOTREACHED */
	默认:
	  /* Should not reach here. */
	  __seterrno ();
	  返回 -1;
	}
    }
  如果 (get_device () == FH_PIPEW && is_nonblocking ())
    {
      fhandler_pipe *fh = (fhandler_pipe *) 这个;
      FILE_PIPE_LOCAL_INFORMATION fpli;
      status = NtQueryInformationFile (get_handle (), &io, &fpli, 大小 fpli,
				       FilePipeLocalInformation);
      如果 (NT_SUCCESS (status))
	{
	  如果 (fpli.WriteQuotaAvailable == fpli.InboundQuota)
	    avail = fpli.WriteQuotaAvailable;
	  否则 /* WriteQuotaAvailable != InboundQuota */
	    { /* Refer to the comment in select.cc: pipe_data_available(). */
	      /* NtSetInformationFile() in set_pipe_non_blocking(true) seems
		 to fail with STATUS_PIPE_BUSY if the pipe is not empty.
		 In this case, WriteQuotaAvailable indicates real pipe space.
		 Otherwise, the pipe is empty. */
	      status = fh->set_pipe_non_blocking (真);
	      如果 (NT_SUCCESS (status))
		/* Pipe should be empty because reader is waiting for data. */
		/* Restore the pipe mode to blocking. */
		fh->set_pipe_non_blocking (假);
	      否则 如果 (status == STATUS_PIPE_BUSY)
		{
		  如果 (fpli.WriteQuotaAvailable == 0)
		    {
		      /* Full */
		      set_errno (EAGAIN);
		      跳转 err;
		    }
		  avail = fpli.WriteQuotaAvailable;
		  status = STATUS_SUCCESS;
		}
	    }
	}
      否则
	{
	  /* The pipe space is unknown. */
	  status = fh->set_pipe_non_blocking (真);
	  如果 (NT_SUCCESS (status))
	    real_non_blocking_mode = 真;
	  否则 如果 (status == STATUS_PIPE_BUSY)
	    {
	      /* The pipe is not empty and may be full.
		 It is not safe to write now. */
	      set_errno (EAGAIN);
	      跳转 err;
	    }
	}
      如果 (STATUS_PIPE_IS_CLOSED (status))
	{
	  set_errno (EPIPE);
	  raise (SIGPIPE);
	  跳转 err;
	}
      否则 如果 (!NT_SUCCESS (status))
	{
	  /* Cannot continue. What should we do? */
	  set_errno (EIO);
	  跳转 err;
	}
    }

  如果 (len <= (size_t) avail)
    chunk = len;
  否则
    chunk = avail;

  如果 (!(evt = CreateEvent (NULL, 假, 假, NULL)))
    {
      __seterrno ();
      跳转 err;
    }

  /* Write in chunks, accumulating a total.  If there's an error, just
     return the accumulated total unless the first write fails, in
     which case return -1. */
  当 (nbytes < len)
    {
      ULONG_PTR nbytes_now = 0;
      size_t left = len - nbytes;
      ULONG len1;
      DWORD waitret = WAIT_OBJECT_0;

      如果 (left > chunk && !is_nonblocking ())
	len1 = chunk;
      否则
	len1 = (ULONG) left;

      /* NtWriteFile returns success with # of bytes written == 0 if writing
         on a non-blocking pipe fails because the pipe buffer doesn't have
	 sufficient space.

	 POSIX requires
	 - A write request for {PIPE_BUF} or fewer bytes shall have the
	   following effect: if there is sufficient space available in the
	   pipe, write() shall transfer all the data and return the number
	   of bytes requested. Otherwise, write() shall transfer no data and
	   return -1 with errno set to [EAGAIN].

	 - A write request for more than {PIPE_BUF} bytes shall cause one
	   of the following:

	  - When at least one byte can be written, transfer what it can and
	    return the number of bytes written. When all data previously
	    written to the pipe is read, it shall transfer at least {PIPE_BUF}
	    bytes.

	  - When no data can be written, transfer no data, and return -1 with
	    errno set to [EAGAIN]. */
      当 (len1 > 0)
	{
	  如果 (is_nonblocking() && !real_non_blocking_mode && len1 > avail)
	    /* Avoid being blocked in NtWriteFile() */
	    io.Information = 0;
	  否则
	    status = NtWriteFile (get_handle (), evt, NULL, NULL, &io,
				  (PVOID) ptr, len1, NULL, NULL);
	  布尔类型 signalled = 假;
	  布尔类型 saw_select_sem = 假;
	  如果 (status == STATUS_PENDING)
	    {
	      做
		{
		  waitret = cygwait (evt, (DWORD) 0);
		  如果 (signalled && !saw_select_sem
		      && WAIT_OBJECT_0 == cygwait (pipe_mtx, (DWORD) 0))
		    中断;
		  /* Break out if no SA_RESTART. But not now. After waiting
		     for completion of NtWriteFile() for a while. */
		  如果 (waitret == WAIT_SIGNALED)
		    {
		      signalled = 真;
		      saw_select_sem = 假;
		    }
		  /* Break out on completion */
		  如果 (waitret == WAIT_OBJECT_0)
		    中断;
		  /* If we got a timeout in the blocking case, and we already
		     did a short write, we got a signal in the previous loop. */
		  如果 (waitret == WAIT_TIMEOUT && short_write_once)
		    {
		      waitret = WAIT_SIGNALED;
		      中断;
		    }
		  如果 (WAIT_OBJECT_0 == cygwait (select_sem, 10, cw_cancel))
		    saw_select_sem = 真;
		}
	      当 (waitret == WAIT_TIMEOUT || waitret == WAIT_SIGNALED);
	      /* If io.Status is STATUS_CANCELLED after CancelIo, IO has
		 actually been cancelled and io.Information contains the
		 number of bytes processed so far.
		 Otherwise IO has been finished regulary and io.Status
		 contains valid success or error information. */
	      CancelIo (get_handle ());
	      ReleaseMutex (pipe_mtx);
	      如果 (signalled)
		waitret = WAIT_SIGNALED;

	      如果 (waitret == WAIT_CANCELED)
		status = STATUS_THREAD_CANCELED;
	      否则 如果 (waitret == WAIT_SIGNALED)
		status = STATUS_THREAD_SIGNALED;
	      否则 如果 (waitret == WAIT_TIMEOUT && io.Status == STATUS_CANCELLED)
		status = STATUS_SUCCESS;
	      否则
		status = io.Status;
	    }
	  如果 (!NT_SUCCESS (status))
	    中断;
	  如果 (io.Information > 0 || len <= PIPE_BUF || short_write_once)
	    中断;
	  /* Independent of being blocking or non-blocking, if we're here,
	     the pipe has less space than requested.  If the pipe has at
	     least PIPE_BUF bytes available, try to write all matching
	     PIPE_BUF sized blocks.  If it's less than PIPE_BUF,  try
	     the next less power of 2 bytes.  This is not really the Linux
	     strategy because Linux is filling the pages of a pipe buffer
	     in a very implementation-defined way we can't emulate, but it
	     resembles it closely enough to get useful results. */
	  avail = pipe_data_available (-1, 这个, get_handle (), PDA_WRITE);
	  如果 (avail == PDA_UNKNOWN && real_non_blocking_mode)
	    avail = len1;
	  否则 如果 (avail == 0 || !PDA_NOERROR (avail))
	    /* error or pipe closed */
	    中断;
	  如果 (avail > len1)	/* somebody read from the pipe */
	    avail = len1;
	  否则 如果 (avail >= PIPE_BUF)
	    len1 = avail & ~(PIPE_BUF - 1);
	  否则
	    len1 = 1 << (63 - __builtin_clzl (avail));
	  short_write_once = 真;
	}
      如果 (isclosed ())  /* A signal handler might have closed the fd. */
	{
	  如果 (waitret == WAIT_OBJECT_0)
	    set_errno (EBADF);
	  否则
	    __seterrno ();
	}
      否则 如果 (NT_SUCCESS (status)
	       || status == STATUS_THREAD_CANCELED
	       || status == STATUS_THREAD_SIGNALED)
	{
	  nbytes_now = io.Information;
	  ptr = ((字符 *) ptr) + nbytes_now;
	  nbytes += nbytes_now;
	  如果 (select_sem && nbytes_now > 0)
	    release_select_sem ("raw_write");
	  /* 0 bytes returned?  EAGAIN.  See above. */
	  如果 (NT_SUCCESS (status) && nbytes == 0)
	    set_errno (EAGAIN);
	}
      否则 如果 (STATUS_PIPE_IS_CLOSED (status))
	{
	  set_errno (EPIPE);
	  raise (SIGPIPE);
	}
      否则
	__seterrno_from_nt_status (status);

      如果 (nbytes_now == 0 || short_write_once
	  || status == STATUS_THREAD_SIGNALED)
	中断;
    }

  如果 (real_non_blocking_mode)
    {
      ((fhandler_pipe *) 这个)->set_pipe_non_blocking (假);
      real_non_blocking_mode = 假;
    }

  CloseHandle (evt);
  如果 (pipe_mtx) /* pipe_mtx is NULL in the fifo case */
    ReleaseMutex (pipe_mtx);
  如果 (status == STATUS_THREAD_SIGNALED && nbytes == 0)
    set_errno (EINTR);
  否则 如果 (status == STATUS_THREAD_CANCELED)
    pthread::static_cancel_self ();
  返回 nbytes ?: -1;

err:
  如果 (pipe_mtx)
    ReleaseMutex (pipe_mtx);
  返回 -1;
}

空
fhandler_pipe::set_close_on_exec (布尔类型 val)
{
  fhandler_base::set_close_on_exec (val);
  如果 (pipe_mtx)
    set_no_inheritance (pipe_mtx, val);
  如果 (select_sem)
    set_no_inheritance (select_sem, val);
}

空
fhandler_pipe::fixup_after_fork (HANDLE parent)
{
  如果 (pipe_mtx)
    fork_fixup (parent, pipe_mtx, "pipe_mtx");
  如果 (select_sem)
    fork_fixup (parent, select_sem, "select_sem");
  fhandler_base::fixup_after_fork (parent);
}

整数
fhandler_pipe::dup (fhandler_base *child, 整数 flags)
{
  fhandler_pipe *ftp = (fhandler_pipe *) child;
  ftp->set_popen_pid (0);

  整数 res = 0;
  如果 (fhandler_base::dup (child, flags))
    res = -1;
  否则 如果 (pipe_mtx &&
	   !DuplicateHandle (GetCurrentProcess (), pipe_mtx,
			     GetCurrentProcess (), &ftp->pipe_mtx,
			     0, !(flags & O_CLOEXEC), DUPLICATE_SAME_ACCESS))
    {
      __seterrno ();
      ftp->close ();
      res = -1;
    }
  否则 如果 (select_sem &&
	   !DuplicateHandle (GetCurrentProcess (), select_sem,
			     GetCurrentProcess (), &ftp->select_sem,
			     0, !(flags & O_CLOEXEC), DUPLICATE_SAME_ACCESS))
    {
      __seterrno ();
      ftp->close ();
      res = -1;
    }

  debug_printf ("res %d", res);
  返回 res;
}

整数
fhandler_pipe::close (整数 flag)
{
  isclosed (真);
  如果 (select_sem)
    {
      release_select_sem ("close");
      CloseHandle (select_sem);
    }
  如果 (pipe_mtx)
    CloseHandle (pipe_mtx);
  整数 ret = fhandler_base::close ();
  返回 ret;
}

#ifdef __日月系统__
#define PIPE_INTRO "\\\\.\\pipe\\msys-"
#else
#define PIPE_INTRO "\\\\.\\pipe\\cygwin-"
#endif

/* Create a pipe, and return handles to the read and write ends,
   just like CreatePipe, but ensure that the write end permits
   FILE_READ_ATTRIBUTES access, on later versions of win32 where
   this is supported.  This access is needed by NtQueryInformationFile,
   which is used to implement select and nonblocking writes.
   Note that the return value is either 0 or GetLastError,
   unlike CreatePipe, which returns a bool for success or failure.  */
DWORD
fhandler_pipe::create (LPSECURITY_ATTRIBUTES sa_ptr, PHANDLE r, PHANDLE w,
		       DWORD psize, 常量 字符 *name, DWORD open_mode,
		       int64_t *unique_id)
{
  /* Default to error. */
  如果 (r)
    *r = NULL;
  如果 (w)
    *w = NULL;

  /* Ensure that there is enough pipe buffer space for atomic writes.  */
  如果 (!psize)
    psize = DEFAULT_PIPEBUFSIZE;

  字符 pipename[MAX_PATH];
  size_t len = __small_sprintf (pipename, PIPE_INTRO "%S-",
				      &cygheap->installation_key);
  DWORD pipe_mode = PIPE_READMODE_BYTE | PIPE_REJECT_REMOTE_CLIENTS;
  如果 (!name)
    pipe_mode |= pipe_byte ? PIPE_TYPE_BYTE : PIPE_TYPE_MESSAGE;
  否则
    pipe_mode |= PIPE_TYPE_MESSAGE;

  如果 (!name || (open_mode & PIPE_ADD_PID))
    {
      len += __small_sprintf (pipename + len, "%u-", GetCurrentProcessId ());
      open_mode &= ~PIPE_ADD_PID;
    }

  如果 (name)
    len += __small_sprintf (pipename + len, "%s", name);

  open_mode |= PIPE_ACCESS_INBOUND | FILE_FLAG_FIRST_PIPE_INSTANCE;

  /* Retry CreateNamedPipe as long as the pipe name is in use.
     Retrying will probably never be necessary, but we want
     to be as robust as possible.  */
  DWORD err = 0;
  当 (r && !*r)
    {
      静态 易变 ULONG pipe_unique_id;
      如果 (!name)
	{
	  LONG id = InterlockedIncrement ((LONG *) &pipe_unique_id);
	  __small_sprintf (pipename + len, "pipe-%p", id);
	  如果 (unique_id)
	    *unique_id = ((int64_t) id << 32 | GetCurrentProcessId ());
	}

      debug_printf ("name %s, size %u, mode %s", pipename, psize,
		    (pipe_mode & PIPE_TYPE_MESSAGE)
		    ? "PIPE_TYPE_MESSAGE" : "PIPE_TYPE_BYTE");

      /* Use CreateNamedPipe instead of CreatePipe, because the latter
	 returns a write handle that does not permit FILE_READ_ATTRIBUTES
	 access, on versions of win32 earlier than WinXP SP2.
	 CreatePipe also stupidly creates a full duplex pipe, which is
	 a waste, since only a single direction is actually used.
	 It's important to only allow a single instance, to ensure that
	 the pipe was not created earlier by some other process, even if
	 the pid has been reused.

	 Note that the write side of the pipe is opened as PIPE_TYPE_MESSAGE.
	 This *seems* to more closely mimic Linux pipe behavior and is
	 definitely required for pty handling since fhandler_pty_master
	 writes to the pipe in chunks, terminated by newline when CANON mode
	 is specified.  */
      *r = CreateNamedPipe (pipename, open_mode, pipe_mode, 1, psize,
			   psize, NMPWAIT_USE_DEFAULT_WAIT, sa_ptr);

      如果 (*r != INVALID_HANDLE_VALUE)
	{
	  debug_printf ("pipe read handle %p", *r);
	  err = 0;
	  中断;
	}

      err = GetLastError ();
      开关 (err)
	{
	情况 ERROR_PIPE_BUSY:
	  /* The pipe is already open with compatible parameters.
	     Pick a new name and retry.  */
	  debug_printf ("pipe busy", !name ? ", retrying" : "");
	  如果 (!name)
	    *r = NULL;
	  中断;
	情况 ERROR_ACCESS_DENIED:
	  /* The pipe is already open with incompatible parameters.
	     Pick a new name and retry.  */
	  debug_printf ("pipe access denied%s", !name ? ", retrying" : "");
	  如果 (!name)
	    *r = NULL;
	  中断;
	默认:
	  {
	    err = GetLastError ();
	    debug_printf ("failed, %E");
	  }
	}
    }

  如果 (err)
    {
      *r = NULL;
      返回 err;
    }

  如果 (!w)
    debug_printf ("pipe write handle NULL");
  否则
    {
      debug_printf ("CreateFile: name %s", pipename);

      /* Open the named pipe for writing.
	 Be sure to permit FILE_READ_ATTRIBUTES access.  */
      DWORD access = GENERIC_WRITE | FILE_READ_ATTRIBUTES;
      如果 ((open_mode & PIPE_ACCESS_DUPLEX) == PIPE_ACCESS_DUPLEX)
	access |= GENERIC_READ | FILE_WRITE_ATTRIBUTES;
      *w = CreateFile (pipename, access, 0, sa_ptr, OPEN_EXISTING,
		      open_mode & FILE_FLAG_OVERLAPPED, 0);

      如果 (!*w || *w == INVALID_HANDLE_VALUE)
	{
	  /* Failure. */
	  DWORD err = GetLastError ();
	  debug_printf ("CreateFile failed, r %p, %E", r);
	  如果 (r)
	    CloseHandle (*r);
	  *w = NULL;
	  返回 err;
	}

      debug_printf ("pipe write handle %p", *w);
    }

  /* Success. */
  返回 0;
}

内联 静态 布尔类型
is_running_as_service (空)
{
  返回 check_token_membership (well_known_service_sid)
    || cygheap->user.saved_sid () == well_known_system_sid;
}

/* The next version of fhandler_pipe::create used to call the previous
   version.  But the read handle created by the latter doesn't have
   FILE_WRITE_ATTRIBUTES access unless the pipe is created with
   PIPE_ACCESS_DUPLEX, and it doesn't seem possible to add that access
   right.  This causes set_pipe_non_blocking to fail.

   To fix this we will define a helper function 'nt_create' that is
   similar to the above fhandler_pipe::create but uses
   NtCreateNamedPipeFile instead of CreateNamedPipe; this gives more
   flexibility in setting the access rights.  We will use this helper
   function in the version of fhandler_pipe::create below, which
   suffices for all of our uses of set_pipe_non_blocking.  For
   simplicity, nt_create will omit the 'open_mode' and 'name'
   parameters, which aren't needed for our purposes.  */

静态 NTSTATUS NT创建 (LPSECURITY_ATTRIBUTES, HANDLE &, HANDLE &, DWORD,
			   int64_t *);

整数
fhandler_pipe::create (fhandler_pipe *fhs[2], 无符号 psize, 整数 mode)
{
  HANDLE r, w;
  SECURITY_ATTRIBUTES *sa = sec_none_cloexec (mode);
  整数 res = -1;
  int64_t unique_id = 0; /* Compiler complains if not initialized... */

  NTSTATUS status = NT创建 (sa, r, w, psize, &unique_id);
  如果 (!NT_SUCCESS (status))
    {
      __seterrno_from_nt_status (status);
      跳转 out;
    }
  如果 ((fhs[0] = (fhandler_pipe *) build_fh_dev (*piper_dev)) == NULL)
    跳转 err_close_rw_handle;
  如果 ((fhs[1] = (fhandler_pipe *) build_fh_dev (*pipew_dev)) == NULL)
    跳转 err_delete_fhs0;
  mode |= mode & O_TEXT ?: O_BINARY;
  fhs[0]->init (r, FILE_CREATE_PIPE_INSTANCE | GENERIC_READ, mode, unique_id);
  fhs[1]->init (w, FILE_CREATE_PIPE_INSTANCE | GENERIC_WRITE, mode, unique_id);

  字符 name[MAX_PATH], *mtx_name;
  mtx_name = 取互斥名 (fhs[0]->get_handle (), "input", name);
  fhs[0]->pipe_mtx = CreateMutex (sa, FALSE, mtx_name);
  如果 (!fhs[0]->pipe_mtx)
    跳转 err_delete_fhs1;
  mtx_name = 取互斥名 (fhs[1]->get_handle (), "output", name);
  fhs[1]->pipe_mtx = CreateMutex (sa, FALSE, mtx_name);
  如果 (!fhs[1]->pipe_mtx)
    跳转 err_close_pipe_mtx0;

  fhs[0]->select_sem = CreateSemaphore (sa, 0, INT32_MAX, NULL);
  如果 (!fhs[0]->select_sem)
    跳转 err_close_pipe_mtx1;
  如果 (!DuplicateHandle (GetCurrentProcess (), fhs[0]->select_sem,
			GetCurrentProcess (), &fhs[1]->select_sem,
			0, sa->bInheritHandle, DUPLICATE_SAME_ACCESS))
    跳转 err_close_select_sem0;

  res = 0;
  跳转 out;

err_close_select_sem0:
  CloseHandle (fhs[0]->select_sem);
err_close_pipe_mtx1:
  CloseHandle (fhs[1]->pipe_mtx);
err_close_pipe_mtx0:
  CloseHandle (fhs[0]->pipe_mtx);
err_delete_fhs1:
  删除 fhs[1];
err_delete_fhs0:
  删除 fhs[0];
err_close_rw_handle:
  NtClose (r);
  NtClose (w);
out:
  debug_printf ("%R = pipe([%p, %p], %d, %y)",
		res, fhs[0], fhs[1], psize, mode);
  返回 res;
}

静态 NTSTATUS
NT创建 (LPSECURITY_ATTRIBUTES sa_ptr, HANDLE &r, HANDLE &w, DWORD psize,
	   int64_t *unique_id)
{
  NTSTATUS status;
  HANDLE npfsh;
  ACCESS_MASK access;
  OBJECT_ATTRIBUTES attr;
  IO_STATUS_BLOCK io;
  LARGE_INTEGER timeout;

  /* Default to error. */
  r = NULL;
  w = NULL;

  status = fhandler_base::npfs_handle (npfsh);
  如果 (!NT_SUCCESS (status))
    返回 status;

  /* Ensure that there is enough pipe buffer space for atomic writes.  */
  如果 (!psize)
    psize = DEFAULT_PIPEBUFSIZE;

  UNICODE_STRING pipename;
  WCHAR pipename_buf[MAX_PATH];
  size_t len = __small_swprintf (pipename_buf, L"%S-%u-",
				 &cygheap->installation_key,
				 GetCurrentProcessId ());

  access = GENERIC_READ | FILE_WRITE_ATTRIBUTES | SYNCHRONIZE;

  ULONG pipe_type = pipe_byte ? FILE_PIPE_BYTE_STREAM_TYPE
			      : FILE_PIPE_MESSAGE_TYPE;

  /* Retry NtCreateNamedPipeFile as long as the pipe name is in use.
     Retrying will probably never be necessary, but we want
     to be as robust as possible.  */
  NTSTATUS err = STATUS_SUCCESS;
  当 (!r)
    {
      静态 易变 ULONG pipe_unique_id;
      LONG id = InterlockedIncrement ((LONG *) &pipe_unique_id);
      __small_swprintf (pipename_buf + len, L"pipe-nt-%p", id);
      如果 (unique_id)
	*unique_id = ((int64_t) id << 32 | GetCurrentProcessId ());

      debug_printf ("name %W, size %u, mode %s", pipename_buf, psize,
		    (pipe_type & FILE_PIPE_MESSAGE_TYPE)
		    ? "PIPE_TYPE_MESSAGE" : "PIPE_TYPE_BYTE");

      RtlInitUnicodeString (&pipename, pipename_buf);

      InitializeObjectAttributes (&attr, &pipename,
				  sa_ptr->bInheritHandle ? OBJ_INHERIT : 0,
				  npfsh, sa_ptr->lpSecurityDescriptor);

      timeout.QuadPart = -500000;
      /* Set FILE_SYNCHRONOUS_IO_NONALERT flag so that native
	 C# programs work with cygwin pipe. */
      status = NtCreateNamedPipeFile (&r, access, &attr, &io,
				      FILE_SHARE_READ | FILE_SHARE_WRITE,
				      FILE_CREATE,
				      FILE_SYNCHRONOUS_IO_NONALERT, pipe_type,
				      FILE_PIPE_BYTE_STREAM_MODE,
				      0, 1, psize, psize, &timeout);

      如果 (NT_SUCCESS (status))
	{
	  debug_printf ("pipe read handle %p", r);
	  err = STATUS_SUCCESS;
	  中断;
	}

      开关 (status)
	{
	情况 STATUS_PIPE_BUSY:
	情况 STATUS_INSTANCE_NOT_AVAILABLE:
	情况 STATUS_PIPE_NOT_AVAILABLE:
	  /* The pipe is already open with compatible parameters.
	     Pick a new name and retry.  */
	  debug_printf ("pipe busy, retrying");
	  r = NULL;
	  中断;
	情况 STATUS_ACCESS_DENIED:
	  /* The pipe is already open with incompatible parameters.
	     Pick a new name and retry.  */
	  debug_printf ("pipe access denied, retrying");
	  r = NULL;
	  中断;
	默认:
	  {
	    err = status;
	    debug_printf ("NtCreateNamedPipeFile failed: %y", err);
	    r = NULL;
	  }
	}
    }

  如果 (err)
    {
      r = NULL;
      返回 err;
    }

  debug_printf ("NtOpenFile: name %S", &pipename);

  access = GENERIC_WRITE | FILE_READ_ATTRIBUTES | SYNCHRONIZE;
  status = NtOpenFile (&w, access, &attr, &io, 0, 0);
  如果 (!NT_SUCCESS (status))
    {
      debug_printf ("NtOpenFile failed, r %p: %y", r, status);
      如果 (r)
	NtClose (r);
      w = NULL;
      返回 status;
    }

  返回 STATUS_SUCCESS;
}

/* Called by dtable::init_std_file_from_handle for stdio handles
   inherited from non-Cygwin processes. */
空
fhandler_pipe::set_pipe_buf_size ()
{
  NTSTATUS status;
  IO_STATUS_BLOCK io;
  FILE_PIPE_LOCAL_INFORMATION fpli;

  status = NtQueryInformationFile (get_handle (), &io, &fpli, 大小 fpli,
				   FilePipeLocalInformation);
  如果 (NT_SUCCESS (status))
    pipe_buf_size = fpli.InboundQuota;
}

整数
fhandler_pipe::ioctl (无符号 整数 cmd, 空 *p)
{
  整数 n;

  开关 (cmd)
    {
    情况 FIONREAD:
      如果 (get_device () == FH_PIPEW)
	{
	  set_errno (EINVAL);
	  返回 -1;
	}
      如果 (!PeekNamedPipe (get_handle (), NULL, 0, NULL, (DWORD *) &n, NULL))
	{
	  __seterrno ();
	  返回 -1;
	}
      中断;
    默认:
      返回 fhandler_base::ioctl (cmd, p);
      中断;
    }
  *(整数 *) p = n;
  返回 0;
}

整数
fhandler_pipe::fstat (结构体 stat *buf)
{
  整数 ret = fhandler_base::fstat (buf);
  如果 (!ret)
    {
      buf->st_dev = FH_PIPE;
      如果 (!(buf->st_ino = get_plain_ino ()))
	sscanf (get_name (), "/proc/%*d/fd/pipe:[%llu]",
			     (长整型 长整型 *) &buf->st_ino);
    }
  返回 ret;
}

整数
fhandler_pipe::fstatvfs (结构体 statvfs *sfs)
{
  set_errno (EBADF);
  返回 -1;
}
