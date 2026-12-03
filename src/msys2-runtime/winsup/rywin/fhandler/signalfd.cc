/* fhandler_signalfd.cc: fhandler for signalfd

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include "path.h"
#include "fhandler.h"
#include "pinfo.h"
#include "dtable.h"
#include "cygheap.h"
#include "sigproc.h"
#include <rywin/signal.h>
#include <sys/signalfd.h>

fhandler_signalfd::fhandler_signalfd () :
  fhandler_base (),
  sigset (0)
{
}

字符 *
fhandler_signalfd::get_proc_fd_name (字符 *buf)
{
  返回 strcpy (buf, "anon_inode:[signalfd]");
}

整数
fhandler_signalfd::signalfd (常量 sigset_t *mask, 整数 flags)
{
  __try
    {
      sigset = *mask & ~(SIGKILL | SIGSTOP);
    }
  __except (EINVAL)
    {
      返回 -1;
    }
  __endtry
  如果 (flags & SFD_NONBLOCK)
    set_nonblocking (真);
  如果 (flags & SFD_CLOEXEC)
    set_close_on_exec (真);
  如果 (get_unique_id () == 0)
    {
      nohandle (真);
      set_unique_id ();
      set_ino (get_unique_id ());
      set_flags (O_RDWR | O_BINARY);
    }
  返回 0;
}

整数
fhandler_signalfd::fstat (结构体 stat *buf)
{
  整数 ret = fhandler_base::fstat (buf);
  如果 (!ret)
    {
      buf->st_mode = S_IRUSR | S_IWUSR;
      buf->st_dev = FH_SIGNALFD;
      buf->st_ino = get_unique_id ();
    }
  返回 ret;
}

静态 内联 空
复制信号信息到信号文件描述符 (结构体 signalfd_siginfo *sfd,
			  常量 siginfo_t * 常量 si)
{
  sfd->ssi_signo = si->si_signo;
  sfd->ssi_errno = si->si_errno;
  sfd->ssi_code = si->si_code;
  sfd->ssi_pid = si->si_pid;
  sfd->ssi_uid = si->si_uid;
  sfd->ssi_fd = -1;
  sfd->ssi_tid = si->si_tid;
  sfd->ssi_band = 0;
  sfd->ssi_overrun = si->si_overrun;
  sfd->ssi_trapno = 0;
  sfd->ssi_status = si->si_status;
  sfd->ssi_int = si->si_value.sival_int;
  sfd->ssi_ptr = (uint64_t) si->si_value.sival_ptr;
  sfd->ssi_utime = si->si_utime;
  sfd->ssi_stime = si->si_stime;
  sfd->ssi_addr = (uint64_t) si->si_addr;
}

空
fhandler_signalfd::read (空 *ptr, size_t& len)
{
  常量 LARGE_INTEGER poll = { QuadPart : 0 };
  siginfo_t si;
  整数 ret, old_errno;
  size_t curlen = 0;
  signalfd_siginfo *sfd_ptr = (signalfd_siginfo *) ptr;

  如果 (len < 大小 (结构体 signalfd_siginfo))
    {
      set_errno (EINVAL);
      len = (size_t) -1;
      返回;
    }
  old_errno = get_errno ();
  做
    {
      /* Even when read is blocking, only one pending signal is actually
	 required to return.  Subsequently use sigtimedwait to just poll
	 if some more signal is available. */
      ret = sigwait_common (&sigset, &si, (is_nonblocking () || curlen)
					  ? (PLARGE_INTEGER) &poll : NULL);
      如果 (ret == -1)
	{
	  /* If we already read a signal so the buffer isn't empty, just
	     return success. */
	  如果 (curlen > 0)
	    中断;
	  len = -1;
	  返回;
	}
      __try
	{
	  复制信号信息到信号文件描述符 (sfd_ptr, &si);
	}
      __except (EFAULT)
	{
	  len = (size_t) -1;
	  返回;
	}
      __endtry
      sfd_ptr++;
      curlen += 大小 (*sfd_ptr);
    }
  当 ((len - curlen >= 大小 (结构体 signalfd_siginfo)));
  set_errno (old_errno);
  len = curlen;
  返回;
}

ssize_t
fhandler_signalfd::write (常量 空 *, size_t)
{
  set_errno (EINVAL);
  返回 -1;
}

/* Called from select */
整数
fhandler_signalfd::poll ()
{
  sigset_t outset = sig_send (myself, __SIGPENDING, &_my_tls);
  如果 (outset == SIG_BAD_MASK)
    返回 -1;
  如果 ((outset & sigset) != 0)
    返回 0;
  返回 -1;
}
