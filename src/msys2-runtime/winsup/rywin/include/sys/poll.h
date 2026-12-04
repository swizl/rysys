/* sys/poll.h

   This file is part of Cygwin.

   This software is a copyrighted work licensed under the terms of the
   Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
   details. */

#ifndef _SYS_POLL_H
#define _SYS_POLL_H

#include <sys/cdefs.h>
#include <sys/types.h>
#include <signal.h>

__BEGIN_DECLS

#define POLLIN  1       /* Set if data to read. */
#define POLLPRI 2       /* Set if urgent data to read. */
#define POLLOUT 4       /* Set if writing data wouldn't block. */
#define POLLERR   8     /* An error occured. */
#define POLLHUP  16     /* Shutdown or close happened. */
#define POLLNVAL 32     /* Invalid file descriptor. */

#define NPOLLFILE 64    /* Number of canonical fd's in one call to poll(). */

/* The following values are defined by XPG4. */
#define POLLRDNORM POLLIN
#define POLLRDBAND POLLPRI
#define POLLWRNORM POLLOUT
#define POLLWRBAND POLLOUT

结构体 pollfd {
  整数 fd;
  短整型 events;
  短整型 revents;
};

类型定义 无符号 整数 nfds_t;

外部 整数 poll __P ((结构体 pollfd *fds, nfds_t nfds, 整数 timeout));
#if __GNU_VISIBLE
外部 整数 ppoll __P ((结构体 pollfd *fds, nfds_t nfds,
		       常量 结构体 timespec *timeout_ts,
		       常量 sigset_t *sigmask));
#endif

__END_DECLS

#if __SSP_FORTIFY_LEVEL > 0
#include <ssp/poll.h>
#endif

#endif /* _SYS_POLL_H */
