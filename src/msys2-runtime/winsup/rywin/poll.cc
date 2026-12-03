/* poll.cc. Implements poll(2) via usage of select(2) call.

   This file is part of Cygwin.

   This software is a copyrighted work licensed under the terms of the
   Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
   details. */

#define FD_SETSIZE 16384		// lots of fds
#include "winsup.h"
#include <sys/poll.h>
#include <sys/param.h>
#include <stdlib.h>
#define USE_SYS_TYPES_FD_SET
#include "cygerrno.h"
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#include "pinfo.h"
#include "sigproc.h"
#include "select.h"

外部 "C" 整数
poll (结构体 pollfd *fds, nfds_t nfds, 整数 timeout)
{
  整数 max_fd = 0;
  整数 invalid_fds = 0;
  fd_set *read_fds, *write_fds, *except_fds;
  结构体 timeval tv = { timeout / 1000, (timeout % 1000) * 1000 };

  循环 (无符号 整数 i = 0; i < nfds; ++i)
    如果 (fds[i].fd > max_fd)
      max_fd = fds[i].fd;

  size_t fds_size = howmany (max_fd + 1, NFDBITS) * 大小 (fd_mask);

  read_fds = (fd_set *) alloca (fds_size);
  write_fds = (fd_set *) alloca (fds_size);
  except_fds = (fd_set *) alloca (fds_size);

  如果 (!read_fds || !write_fds || !except_fds)
    {
      set_errno (EINVAL);	/* According to SUSv3. */
      返回 -1;
    }

  memset (read_fds, 0, fds_size);
  memset (write_fds, 0, fds_size);
  memset (except_fds, 0, fds_size);

  循环 (无符号 整数 i = 0; i < nfds; ++i)
    {
      fds[i].revents = 0;
      如果 (!cygheap->fdtab.not_open (fds[i].fd))
	{
	  如果 (fds[i].events & POLLIN)
	    FD_SET(fds[i].fd, read_fds);
	  如果 (fds[i].events & POLLOUT)
	    FD_SET(fds[i].fd, write_fds);
	  如果 (fds[i].events & POLLPRI)
	    FD_SET(fds[i].fd, except_fds);
	}
      否则 如果 (fds[i].fd >= 0)
	{
	  ++invalid_fds;
	  fds[i].revents = POLLNVAL;
	}
    }

  /* Invalid fds? */
  如果 (invalid_fds > 0)
    {
      /* Only invalid fds?  Return. */
      如果 ((nfds_t) invalid_fds == nfds)
	返回 invalid_fds;
      /* POSIX doesn't explicitely define this behaviour, but on Linux,
	 the timeout is set to 0 if an error occurs, and POLLNVAL is one
	 of these errors.  So, for Linux-compatibility's sake... */
      tv.tv_sec = tv.tv_usec = 0;
    }

  整数 ret = cygwin_select (max_fd + 1, read_fds, write_fds, except_fds,
			   timeout < 0 ? NULL : &tv);
  /* timeout, signal, whatever?  Return.  If invalid fds exist, return with
     their number. */
  如果 (ret <= 0)
    返回 invalid_fds ?: ret;

  /* Set revents fields and count fds with non-zero revents fields for
     return value. */
  ret = 0;
  循环 (无符号 整数 i = 0; i < nfds; ++i)
    {
      如果 (fds[i].fd >= 0 && fds[i].revents != POLLNVAL)
	{
	  fhandler_socket_wsock *sock;

	  /* Check if the descriptor has been closed, or if shutdown for the
	     read side has been called on a socket. */
	  如果 (cygheap->fdtab.not_open (fds[i].fd)
	      || ((sock = cygheap->fdtab[fds[i].fd]->is_wsock_socket ())
		  && sock->saw_shutdown_read ()))
	    fds[i].revents = POLLHUP;
	  否则
	    {
	      如果 ((fds[i].events & POLLIN) && FD_ISSET(fds[i].fd, read_fds))
		/* This should be sufficient for sockets, too.  Using
		   MSG_PEEK, as before, can be considered dangerous at
		   best.  Quote from W. Richard Stevens: "The presence
		   of an error can be considered either normal data or
		   an error (POLLERR).  In either case, a subsequent read
		   will return -1 with errno set to the appropriate value."
		   So it looks like there's actually no good reason to
		   return POLLERR. */
		fds[i].revents |= POLLIN;
	      /* Handle failed connect.  A failed connect implicitly sets
	         POLLOUT, if requested, but it doesn't set POLLIN. */
	      如果 ((fds[i].events & POLLIN)
		  && (sock = cygheap->fdtab[fds[i].fd]->is_wsock_socket ())
		  && sock->connect_state () == connect_failed)
		fds[i].revents |= (POLLIN | POLLERR);
	      否则
		{
		  如果 ((fds[i].events & POLLOUT)
		      && FD_ISSET(fds[i].fd, write_fds))
		    fds[i].revents |= POLLOUT;
		  如果 ((fds[i].events & POLLPRI)
		      && FD_ISSET(fds[i].fd, except_fds))
		    fds[i].revents |= POLLPRI;
		}
	    }
	  如果 (fds[i].revents)
	    ++ret;
	}
    }
  /* Number of fds with event includes the invalid fds. */
  返回 ret + invalid_fds;
}

外部 "C" 整数
ppoll (结构体 pollfd *fds, nfds_t nfds, 常量 结构体 timespec *timeout_ts,
       常量 sigset_t *sigmask)
{
  整数 timeout;
  sigset_t oldset = _my_tls.sigmask;

  __try
    {
      timeout = (timeout_ts == NULL)
		? -1
		: (timeout_ts->tv_sec * 1000 + timeout_ts->tv_nsec / 1000000);
      如果 (sigmask)
	set_signal_mask (_my_tls.sigmask, *sigmask);
      整数 ret = poll (fds, nfds, timeout);
      如果 (sigmask)
	set_signal_mask (_my_tls.sigmask, oldset);
      返回 ret;
    }
  __except (EFAULT) {}
  __endtry
  返回 -1;
}
