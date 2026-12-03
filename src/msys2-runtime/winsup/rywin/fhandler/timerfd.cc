/* fhandler_timerfd.cc: fhandler for timerfd, public timerfd API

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
#include "timerfd.h"
#include <sys/timerfd.h>
#include <rywin/signal.h>

fhandler_timerfd::fhandler_timerfd () :
  fhandler_base ()
{
}

字符 *
fhandler_timerfd::get_proc_fd_name (字符 *buf)
{
  返回 strcpy (buf, "anon_inode:[timerfd]");
}

/* The timers connected to a descriptor are stored on the cygheap
   together with their fhandler. */

整数
fhandler_timerfd::timerfd (clockid_t clock_id, 整数 flags)
{
  timerfd_tracker *tfd = (timerfd_tracker *)
			 ccalloc (HEAP_FHANDLER, 1, 大小 (timerfd_tracker));
  如果 (!tfd)
    {
      set_errno (ENOMEM);
      返回 -1;
    }
  新建 (tfd) timerfd_tracker ();
  整数 ret = tfd->create (clock_id);
  如果 (ret < 0)
    {
      cfree (tfd);
      set_errno (-ret);
      返回 -1;
    }
  如果 (flags & TFD_NONBLOCK)
    set_nonblocking (真);
  如果 (flags & TFD_CLOEXEC)
    set_close_on_exec (真);
  nohandle (真);
  set_unique_id ();
  set_ino (get_unique_id ());
  set_flags (O_RDWR | O_BINARY);
  timerid = (timer_t) tfd;
  返回 0;
}

整数
fhandler_timerfd::settime (整数 flags, 常量 结构体 itimerspec *new_value,
			   结构体 itimerspec *old_value)
{
  整数 ret = -1;

  __try
    {
      timerfd_tracker *tfd = (timerfd_tracker *) timerid;
      ret = tfd->settime (flags, new_value, old_value);
      如果 (ret < 0)
	{
	  set_errno (-ret);
	  ret = -1;
	}
    }
  __except (EFAULT) {}
  __endtry
  返回 ret;
}

整数
fhandler_timerfd::gettime (结构体 itimerspec *ovalue)
{
  整数 ret = -1;

  __try
    {
      timerfd_tracker *tfd = (timerfd_tracker *) timerid;
      ret = tfd->gettime (ovalue);
      如果 (ret < 0)
	{
	  set_errno (-ret);
	  ret = -1;
	}
    }
  __except (EFAULT) {}
  __endtry
  返回 ret;
}

整数
fhandler_timerfd::fstat (结构体 stat *buf)
{
  整数 ret = fhandler_base::fstat (buf);
  如果 (!ret)
    {
      buf->st_mode = S_IRUSR | S_IWUSR;
      buf->st_dev = FH_TIMERFD;
      buf->st_ino = get_unique_id ();
    }
  返回 ret;
}

空
fhandler_timerfd::read (空 *ptr, size_t& len)
{
  如果 (len < 大小 (LONG64))
    {
      set_errno (EINVAL);
      len = (size_t) -1;
      返回;
    }

  __try
    {
      timerfd_tracker *tfd = (timerfd_tracker *) timerid;
      LONG64 ret = tfd->wait (is_nonblocking ());
      如果 (ret < 0)
	{
	  set_errno (-ret);
	  __leave;
	}
      *(PLONG64) ptr = ret;
      len = 大小 (LONG64);
      返回;
    }
  __except (EFAULT) {}
  __endtry
  len = (size_t) -1;
  返回;
}

ssize_t
fhandler_timerfd::write (常量 空 *, size_t)
{
  set_errno (EINVAL);
  返回 -1;
}

HANDLE
fhandler_timerfd::get_timerfd_handle ()
{
  __try
    {
      timerfd_tracker *tfd = (timerfd_tracker *) timerid;
      返回 tfd->get_timerfd_handle ();
    }
  __except (EFAULT) {}
  __endtry
  返回 NULL;
}

整数
fhandler_timerfd::dup (fhandler_base *child, 整数 flags)
{
  整数 ret = fhandler_base::dup (child, flags);

  如果 (!ret)
    {
      fhandler_timerfd *fhc = (fhandler_timerfd *) child;
      __try
	{
	  timerfd_tracker *tfd = (timerfd_tracker *) fhc->timerid;
	  tfd->dup ();
	  ret = 0;
	}
      __except (EFAULT) {}
      __endtry
    }
  返回 ret;
}

整数
fhandler_timerfd::ioctl (无符号 整数 cmd, 空 *p)
{
  整数 ret = -1;
  uint64_t exp_cnt;

  开关 (cmd)
    {
    情况 TFD_IOC_SET_TICKS:
      __try
	{
	  timerfd_tracker *tfd = (timerfd_tracker *) timerid;

	  exp_cnt = *(uint64_t *) p;
	  ret = tfd->ioctl_set_ticks (exp_cnt);
	  如果 (ret < 0)
	    set_errno (-ret);
	}
      __except (EFAULT) {}
      __endtry
      中断;
    默认:
      ret = fhandler_base::ioctl (cmd, p);
      中断;
    }
  syscall_printf ("%d = ioctl_timerfd(%x, %p)", ret, cmd, p);
  返回 ret;
}

空
fhandler_timerfd::fixup_after_fork (HANDLE)
{
  __try
    {
      timerfd_tracker *tfd = (timerfd_tracker *) timerid;
      tfd->fixup_after_fork ();
    }
  __except (EFAULT) {}
  __endtry
}

空
fhandler_timerfd::fixup_after_exec ()
{
  __try
    {
      timerfd_tracker *tfd = (timerfd_tracker *) timerid;
      tfd->init_fixup_after_fork_exec ();
      如果 (close_on_exec ())
	timerfd_tracker::dtor (tfd);
      否则
	tfd->fixup_after_exec ();
    }
  __except (EFAULT) {}
  __endtry
}

整数
fhandler_timerfd::close (整数 flag)
{
  整数 ret = -1;

  __try
    {
      timerfd_tracker *tfd = (timerfd_tracker *) timerid;
      timerfd_tracker::dtor (tfd);
      ret = 0;
    }
  __except (EFAULT) {}
  __endtry
  返回 ret;
}

外部 "C" 整数
timerfd_create (clockid_t clock_id, 整数 flags)
{
  整数 ret = -1;
  fhandler_timerfd *fh;

  debug_printf ("timerfd_create (%lu, %y)", clock_id, flags);

  如果 (clock_id != CLOCK_REALTIME
      && clock_id != CLOCK_MONOTONIC
      && clock_id != CLOCK_BOOTTIME)
    {
      set_errno (EINVAL);
      跳转 done;
    }
  如果 ((flags & ~(TFD_NONBLOCK | TFD_CLOEXEC)) != 0)
    {
      set_errno (EINVAL);
      跳转 done;
    }

    {
      /* Create new timerfd descriptor. */
      cygheap_fdnew fd;

      如果 (fd < 0)
        跳转 done;
      fh = (fhandler_timerfd *) build_fh_dev (*timerfd_dev);
      如果 (fh && fh->timerfd (clock_id, flags) == 0)
        {
          fd = fh;
          如果 (fd <= 2)
            set_std_handle (fd);
          ret = fd;
        }
      否则
        删除 fh;
    }

done:
  syscall_printf ("%R = timerfd_create (%lu, %y)", ret, clock_id, flags);
  返回 ret;
}

外部 "C" 整数
timerfd_settime (整数 fd_in, 整数 flags, 常量 结构体 itimerspec *value,
		 结构体 itimerspec *ovalue)
{
  如果 ((flags & ~(TFD_TIMER_ABSTIME | TFD_TIMER_CANCEL_ON_SET)) != 0)
    {
      set_errno (EINVAL);
      返回 -1;
    }

  cygheap_fdget fd (fd_in);
  如果 (fd < 0)
    返回 -1;
  fhandler_timerfd *fh = fd->is_timerfd ();
  如果 (!fh)
    {
      set_errno (EINVAL);
      返回 -1;
    }
  返回 fh->settime (flags, value, ovalue);
}

外部 "C" 整数
timerfd_gettime (整数 fd_in, 结构体 itimerspec *ovalue)
{
  cygheap_fdget fd (fd_in);
  如果 (fd < 0)
    返回 -1;
  fhandler_timerfd *fh = fd->is_timerfd ();
  如果 (!fh)
    {
      set_errno (EINVAL);
      返回 -1;
    }
  返回 fh->gettime (ovalue);
}
