/* wait.cc: Posix wait routines.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include <sys/wait.h>
#include "sigproc.h"
#include "thread.h"
#include "cygtls.h"
#include "cygwait.h"

/* This is called _wait and not wait because the real wait is defined
   in libc/syscalls/syswait.c.  It calls us.  */

外部 "C" pid_t
wait (整数 *status)
{
  返回 wait4 (-1, status, 0, NULL);
}

外部 "C" pid_t
waitpid (pid_t intpid, 整数 *status, 整数 options)
{
  返回 wait4 (intpid, status, options, NULL);
}

外部 "C" pid_t
wait3 (整数 *status, 整数 options, 结构体 rusage *r)
{
  返回 wait4 (-1, status, options, r);
}

/* Wait for any child to complete.
 * Note: this is not thread safe.  Use of wait in multiple threads will
 * not work correctly.
 */

外部 "C" pid_t
wait4 (整数 intpid, 整数 *status, 整数 options, 结构体 rusage *r)
{
  整数 res;
  HANDLE waitfor;
  waitq *w = &_my_tls.wq;

  pthread_testcancel ();

  当 (1)
    {
      sig_dispatch_pending ();
      如果 (options & ~(WNOHANG | WUNTRACED | WCONTINUED))
	{
	  set_errno (EINVAL);
	  res = -1;
	  中断;
	}

      如果 (r)
	memset (r, 0, 大小 (*r));

      w->pid = intpid;
      w->options = options;
      w->rusage = r;
      sigproc_printf ("calling proc_subproc, pid %d, options %d",
		      w->pid, w->options);
      如果 (!proc_subproc (PROC_WAIT, (uintptr_t) w))
	{
	  set_errno (ENOSYS);
	  paranoid_printf ("proc_subproc returned 0");
	  res = -1;
	  中断;
	}

      如果 ((waitfor = w->ev) == NULL)
	跳转 nochildren;

      res = cygwait (waitfor, cw_infinite, cw_cancel | cw_cancel_self);

      sigproc_printf ("%d = cygwait (...)", res);

      如果 (w->ev == NULL)
	{
	nochildren:
	  /* found no children */
	  set_errno (ECHILD);
	  res = -1;
	  中断;
	}

      如果 (w->status == -1)
	{
	  如果 (_my_tls.call_signal_handler ())
	    继续;
	  set_sig_errno (EINTR);
	  res = -1;
	}
      否则 如果 (res != WAIT_OBJECT_0)
	{
	  set_errno (EINVAL);
	  res = -1;
	}
      否则 如果 ((res = w->pid) != 0 && status)
	*status = w->status;
      中断;
    }

  syscall_printf ("%R = wait4(%d, %y, %d, %p)", res, intpid, w->status, options, r);
  w->status = -1;
  返回 res;
}
