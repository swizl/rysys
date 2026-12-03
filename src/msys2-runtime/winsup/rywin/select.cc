/* select.cc

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

/* The following line means that the BSD socket definitions for
   fd_set, FD_ISSET etc. are used in this file.  */

#define  __INSIDE_CYGWIN_NET__

#include "winsup.h"
#include <stdlib.h>
#include <sys/param.h>
#include "ntdll.h"

#define USE_SYS_TYPES_FD_SET
#include <winsock2.h>
#include <netdb.h>
#include "cygerrno.h"
#include "security.h"
#include "path.h"
#include "fhandler.h"
#include "select.h"
#include "dtable.h"
#include "cygheap.h"
#include "pinfo.h"
#include "sigproc.h"
#include "cygtls.h"

/*
 * All these defines below should be in sys/types.h
 * but because of the includes above, they may not have
 * been included. We create special UNIX_xxxx versions here.
 */

#ifndef NBBY
#define NBBY 8    /* number of bits in a byte */
#endif /* NBBY */

/*
 * Select uses bit masks of file descriptors in longs.
 * These macros manipulate such bit fields (the filesystem macros use chars).
 * FD_SETSIZE may be defined by the user, but the default here
 * should be >= NOFILE (param.h).
 */

#define UNIX_NFDBITS (sizeof (fd_mask) * NBBY)       /* bits per mask */
#ifndef unix_howmany
#define unix_howmany(x,y) (((x)+((y)-1))/(y))
#endif

#define unix_fd_set fd_set

#define NULL_fd_set ((fd_set *) NULL)
#define sizeof_fd_set(n) \
  ((size_t) (NULL_fd_set->fds_bits + unix_howmany ((n), UNIX_NFDBITS)))
#define UNIX_FD_SET(n, p) \
  ((p)->fds_bits[(n)/UNIX_NFDBITS] |= (1L << ((n) % UNIX_NFDBITS)))
#define UNIX_FD_CLR(n, p) \
  ((p)->fds_bits[(n)/UNIX_NFDBITS] &= ~(1L << ((n) % UNIX_NFDBITS)))
#define UNIX_FD_ISSET(n, p) \
  ((p)->fds_bits[(n)/UNIX_NFDBITS] & (1L << ((n) % UNIX_NFDBITS)))
#define UNIX_FD_ZERO(p, n) \
  memset ((caddr_t) (p), 0, sizeof_fd_set ((n)))

#define allocfd_set(n) ({\
  size_t __sfds = sizeof_fd_set (n) + 8; \
  void *__res = alloca (__sfds); \
  memset (__res, 0, __sfds); \
  (fd_set *) __res; \
})

#define set_handle_or_return_if_not_open(h, s) \
  h = (s)->fh->get_handle (); \
  if (cygheap->fdtab.not_open ((s)->fd)) \
    { \
      (s)->thread_errno =  EBADF; \
      return -1; \
    }

静态 整数 select (整数, fd_set *, fd_set *, fd_set *, LONGLONG);

/* The main select code.  */
外部 "C" 整数
pselect (整数 maxfds, fd_set *readfds, fd_set *writefds, fd_set *exceptfds,
	常量 结构体 timespec *to, 常量 sigset_t *set)
{
  sigset_t oldset = _my_tls.sigmask;

  __try
    {
      如果 (set)
	set_signal_mask (_my_tls.sigmask, *set);

      select_printf ("pselect (%d, %p, %p, %p, %p, %p)", maxfds, readfds, writefds, exceptfds, to, set);

      pthread_testcancel ();
      整数 res;
      如果 (maxfds < 0)
	{
	  set_errno (EINVAL);
	  res = -1;
	}
      否则
	{
	  /* Convert to microseconds or -1 if to == NULL */
	  LONGLONG us = to ? to->tv_sec * USPERSEC
			     + (to->tv_nsec + (NSPERSEC/USPERSEC) - 1)
			       / (NSPERSEC/USPERSEC)
			   : -1LL;

	  如果 (to)
	    select_printf ("to->tv_sec %ld, to->tv_nsec %ld, us %D", to->tv_sec, to->tv_nsec, us);
	  否则
	    select_printf ("to NULL, us %D", us);

	  res = select (maxfds, readfds ?: allocfd_set (maxfds),
			writefds ?: allocfd_set (maxfds),
			exceptfds ?: allocfd_set (maxfds), us);
	}
      syscall_printf ("%R = select (%d, %p, %p, %p, %p)", res, maxfds, readfds,
		      writefds, exceptfds, to);

      如果 (set)
	set_signal_mask (_my_tls.sigmask, oldset);
      返回 res;
    }
  __except (EFAULT) {}
  __endtry
  返回 -1;
}

/* select () is just a wrapper on pselect (). */
外部 "C" 整数
cygwin_select (整数 maxfds, fd_set *readfds, fd_set *writefds, fd_set *exceptfds,
	       结构体 timeval *to)
{
  结构体 timespec ts;
  如果 (to)
    {
      ts.tv_sec = to->tv_sec;
      ts.tv_nsec = to->tv_usec * 1000;
    }
  返回 pselect (maxfds, readfds, writefds, exceptfds,
		  to ? &ts : NULL, NULL);
}

/* This function is arbitrarily split out from cygwin_select to avoid odd
   gcc issues with the use of allocfd_set and improper constructor handling
   for the sel variable.  */
静态 整数
select (整数 maxfds, fd_set *readfds, fd_set *writefds, fd_set *exceptfds,
	LONGLONG us)
{
  select_stuff::wait_states wait_state = select_stuff::select_set_zero;
  整数 ret = 0;

  /* Record the current time for later use. */
  LONGLONG start_time = get_clock (CLOCK_REALTIME)->usecs ();

  select_stuff sel;
  sel.return_on_signal = 0;

  /* Allocate fd_set structures to store incoming fd sets. */
  fd_set *readfds_in = allocfd_set (maxfds);
  fd_set *writefds_in = allocfd_set (maxfds);
  fd_set *exceptfds_in = allocfd_set (maxfds);
  memcpy (readfds_in, readfds, sizeof_fd_set (maxfds));
  memcpy (writefds_in, writefds, sizeof_fd_set (maxfds));
  memcpy (exceptfds_in, exceptfds, sizeof_fd_set (maxfds));

  做
    {
      /* Build the select record per fd linked list and set state as
	 needed. */
      循环 (整数 i = 0; i < maxfds; i++)
	如果 (!sel.test_and_set (i, readfds_in, writefds_in, exceptfds_in))
	  {
	    select_printf ("aborting due to test_and_set error");
	    返回 -1;	/* Invalid fd, maybe? */
	  }
      select_printf ("sel.always_ready %d", sel.always_ready);

      如果 (sel.always_ready || us == 0)
	/* Catch any active fds via sel.poll () below */
	wait_state = select_stuff::select_ok;
      否则
	/* wait for an fd to become active or time out */
	wait_state = sel.wait (readfds, writefds, exceptfds, us);

      select_printf ("sel.wait returns %d", wait_state);

      如果 (wait_state == select_stuff::select_ok)
	{
	  UNIX_FD_ZERO (readfds, maxfds);
	  UNIX_FD_ZERO (writefds, maxfds);
	  UNIX_FD_ZERO (exceptfds, maxfds);
	  /* Set bit mask from sel records.  This also sets ret to the
	     right value >= 0, matching the number of bits set in the
	     fds records.  if ret is 0, continue to loop. */
	  ret = sel.poll (readfds, writefds, exceptfds);
	  如果 (ret < 0)
	    wait_state = select_stuff::select_signalled;
	  否则 如果 (!ret)
	    wait_state = select_stuff::select_set_zero;
	}
      /* Always clean up everything here.  If we're looping then build it
	 all up again.  */
      sel.cleanup ();
      sel.destroy ();
      /* Check and recalculate timeout. */
      如果 (us != -1LL && wait_state == select_stuff::select_set_zero)
	{
	  select_printf ("recalculating us");
	  LONGLONG now = get_clock (CLOCK_REALTIME)->usecs ();
	  如果 (now >= (start_time + us))
	    {
	      select_printf ("timed out after verification");
	      /* Set descriptor bits to zero per POSIX. */
	      UNIX_FD_ZERO (readfds, maxfds);
	      UNIX_FD_ZERO (writefds, maxfds);
	      UNIX_FD_ZERO (exceptfds, maxfds);
	      wait_state = select_stuff::select_ok;
	      ret = 0;
	    }
	  否则
	    {
	      us -= (now - start_time);
	      start_time = now;
	      select_printf ("us now %D", us);
	    }
	}
    }
  当 (wait_state == select_stuff::select_set_zero);

  如果 (wait_state < select_stuff::select_ok)
    ret = -1;
  返回 ret;
}

/* Call cleanup functions for all inspected fds.  Gets rid of any
   executing threads. */
空
select_stuff::cleanup ()
{
  select_record *s = &start;

  select_printf ("calling cleanup routines");
  当 ((s = s->next))
    如果 (s->cleanup)
      {
	s->cleanup (s, 这个);
	s->cleanup = NULL;
      }
}

/* Destroy all storage associated with select stuff. */
内联 空
select_stuff::destroy ()
{
  select_record *s;
  select_record *snext = start.next;

  select_printf ("deleting select records");
  当 ((s = snext))
    {
      snext = s->next;
      删除 s;
    }
  start.next = NULL;
}

select_stuff::~select_stuff ()
{
  cleanup ();
  destroy ();
}

#ifdef DEBUGGING
空
select_record::dump_select_record ()
{
  select_printf ("fd %d, h %p, fh %p, thread_errno %d, windows_handle %p",
		 fd, h, fh, thread_errno, windows_handle);
  select_printf ("read_ready %d, write_ready %d, except_ready %d",
		 read_ready, write_ready, except_ready);
  select_printf ("read_selected %d, write_selected %d, except_selected %d, except_on_write %d",
		 read_selected, write_selected, except_selected, except_on_write);

  select_printf ("startup %p, peek %p, verify %p cleanup %p, next %p",
		 startup, peek, verify, cleanup, next);
}
#endif /*DEBUGGING*/

/* Add a record to the select chain */
布尔类型
select_stuff::test_and_set (整数 i, fd_set *readfds, fd_set *writefds,
			    fd_set *exceptfds)
{
  如果 (!UNIX_FD_ISSET (i, readfds) && !UNIX_FD_ISSET (i, writefds)
      && ! UNIX_FD_ISSET (i, exceptfds))
    返回 真;

  select_record *s = 新建 select_record;
  如果 (!s)
    返回 假;

  s->next = start.next;
  start.next = s;

  如果 (UNIX_FD_ISSET (i, readfds) && !cygheap->fdtab.select_read (i, 这个))
    跳转 err;
  如果 (UNIX_FD_ISSET (i, writefds) && !cygheap->fdtab.select_write (i, 这个))
    跳转 err;
  如果 (UNIX_FD_ISSET (i, exceptfds) && !cygheap->fdtab.select_except (i, 这个))
    跳转 err; /* error */

  如果 (s->read_ready || s->write_ready || s->except_ready)
    always_ready = 真;

  如果 (s->windows_handle)
    windows_used = 真;

#ifdef DEBUGGING
  s->dump_select_record ();
#endif
  返回 真;

err:
  start.next = s->next;
  删除 s;
  返回 假;
}

/* The heart of select.  Waits for an fd to do something interesting. */
select_stuff::wait_states
select_stuff::wait (fd_set *readfds, fd_set *writefds, fd_set *exceptfds,
		    LONGLONG us)
{
  HANDLE w4[MAXIMUM_WAIT_OBJECTS];
  select_record *s = &start;
  DWORD m = 0, timer_idx = 0, cancel_idx = 0;

  /* Always wait for signals. */
  wait_signal_arrived here (w4[m++]);

  /* Set a timeout, or not, for WMFO. */
  DWORD wmfo_timeout = us ? INFINITE : 0;

  /* Optionally wait for pthread cancellation. */
  如果 ((w4[m] = pthread::get_cancel_event ()) != NULL)
    cancel_idx = m++;

  /* Loop through the select chain, starting up anything appropriate and
     counting the number of active fds. */
  DWORD startfds = m;
  当 ((s = s->next))
    {
      /* Make sure to leave space for the timer, if we have a finite timeout. */
      如果 (m >= MAXIMUM_WAIT_OBJECTS - (us > 0LL ? 1 : 0))
	{
	  set_sig_errno (EINVAL);
	  返回 select_error;
	}
      如果 (!s->startup (s, 这个))
	{
	  s->set_select_errno ();
	  返回 select_error;
	}
      如果 (s->h != NULL)
	{
	  循环 (DWORD i = startfds; i < m; i++)
	    如果 (w4[i] == s->h)
	      跳转 next_while;
	  w4[m++] = s->h;
	}
next_while:;
    }

  /* Optionally create and set a waitable timer if a finite timeout has
     been requested.  Recycle cw_timer in the cygtls area so we only have
     to create the timer once per thread.  Since WFMO checks the handles
     in order, we append the timer as last object, otherwise it's preferred
     over actual events on the descriptors. */
  HANDLE local_timer = NULL;
  HANDLE &wait_timer =
    _my_tls.locals.cw_timer_inuse ? local_timer : _my_tls.locals.cw_timer;
  如果 (us > 0LL)
    {
      NTSTATUS status;
      如果 (!_my_tls.locals.cw_timer_inuse)
	_my_tls.locals.cw_timer_inuse = 真;
      如果 (!wait_timer)
	{
	  status = NtCreateTimer (&wait_timer, TIMER_ALL_ACCESS, NULL,
				  NotificationTimer);
	  如果 (!NT_SUCCESS (status))
	    {
	      select_printf ("%y = NtCreateTimer ()\n", status);
	      返回 select_error;
	    }
	}
      LARGE_INTEGER ms_clock_ticks = { .QuadPart = -us * 10 };
      status = NtSetTimer (wait_timer, &ms_clock_ticks, NULL, NULL, FALSE,
			   0, NULL);
      如果 (!NT_SUCCESS (status))
	{
	  select_printf ("%y = NtSetTimer (%D)\n",
			 status, ms_clock_ticks.QuadPart);
	  返回 select_error;
	}
      w4[m] = wait_timer;
      timer_idx = m++;
    }

  debug_printf ("m %d, us %U, wmfo_timeout %d", m, us, wmfo_timeout);

  DWORD wait_ret;
  如果 (!windows_used)
    wait_ret = WaitForMultipleObjects (m, w4, FALSE, wmfo_timeout);
  否则
    /* Using MWMO_INPUTAVAILABLE is the officially supported solution for
       the problem that the call to PeekMessage disarms the queue state
       so that a subsequent MWFMO hangs, even if there are still messages
       in the queue. */
    wait_ret = MsgWaitForMultipleObjectsEx (m, w4, wmfo_timeout,
					    QS_ALLINPUT | QS_ALLPOSTMESSAGE,
					    MWMO_INPUTAVAILABLE);
  select_printf ("wait_ret %d, m = %d.  verifying", wait_ret, m);

  如果 (timer_idx)
    {
      BOOLEAN current_state;
      NtCancelTimer (wait_timer, &current_state);
      如果 (local_timer)
	NtClose (local_timer);
      否则
	_my_tls.locals.cw_timer_inuse = 假;
    }

  wait_states res;
  开关 (wait_ret)
    {
    情况 WAIT_OBJECT_0:
      select_printf ("signal received");
      /* Need to get rid of everything when a signal occurs since we can't
	 be assured that a signal handler won't jump out of select entirely. */
      cleanup ();
      destroy ();
      /* select() is always interrupted by a signal so set EINTR,
	 unconditionally, ignoring any SA_RESTART detection by
	 call_signal_handler().  */
      _my_tls.call_signal_handler ();
      set_sig_errno (EINTR);
      res = select_signalled;	/* Cause loop exit in cygwin_select */
      中断;
    情况 WAIT_FAILED:
      system_printf ("WaitForMultipleObjects failed, %E");
      s = &start;
      s->set_select_errno ();
      res = select_error;
      中断;
    情况 WAIT_TIMEOUT:
was_timeout:
      select_printf ("timed out");
      res = select_set_zero;
      中断;
    情况 WAIT_OBJECT_0 + 1:
      /* Cancel event? */
      如果 (wait_ret == cancel_idx)
	{
	  cleanup ();
	  destroy ();
	  pthread::static_cancel_self ();
	  /*NOTREACHED*/
	}
      fallthrough;
    默认:
      /* Timer event? */
      如果 (wait_ret == timer_idx)
	跳转 was_timeout;

      s = &start;
      res = select_set_zero;
      /* Some types of objects (e.g., consoles) wake up on "inappropriate"
	 events like mouse movements.  The verify function will detect these
	 situations.  If it returns false, then this wakeup was a false alarm
	 and we should go back to waiting. */
      整数 ret = 0;
      当 ((s = s->next))
	如果 (s->saw_error ())
	  {
	    set_errno (s->saw_error ());
	    res = select_error;		/* Somebody detected an error */
	    跳转 out;
	  }
	否则 如果 ((((wait_ret >= m && s->windows_handle)
	           || s->h == w4[wait_ret]))
		 && (ret = s->verify (s, readfds, writefds, exceptfds)) > 0)
	  res = select_ok;
	否则 如果 (ret < 0)
	  {
	    res = select_signalled;
	    跳转 out;
	  }

      select_printf ("res after verify %d", res);
      中断;
    }
out:
  select_printf ("returning %d", res);
  返回 res;
}

静态 整数
set_bits (select_record *me, fd_set *readfds, fd_set *writefds,
	  fd_set *exceptfds)
{
  整数 ready = 0;
  fhandler_socket_wsock *sock;
  select_printf ("me %p, testing fd %d (%s)", me, me->fd, me->fh->get_name ());
  如果 (me->read_selected && me->read_ready)
    {
      UNIX_FD_SET (me->fd, readfds);
      ready++;
    }
  如果 (me->write_selected && me->write_ready)
    {
      UNIX_FD_SET (me->fd, writefds);
      如果 (me->except_on_write && (sock = me->fh->is_wsock_socket ()))
	{
	  /* Set readfds entry in case of a failed connect. */
	  如果 (!me->read_ready && me->read_selected
	      && sock->connect_state () == connect_failed)
	    {
	      UNIX_FD_SET (me->fd, readfds);
	      ready++;
	    }
	}
      ready++;
    }
  如果 (me->except_selected && me->except_ready)
    {
      UNIX_FD_SET (me->fd, exceptfds);
      ready++;
    }
  select_printf ("ready %d", ready);
  返回 ready;
}

/* Poll every fd in the select chain.  Set appropriate fd in mask. */
整数
select_stuff::poll (fd_set *readfds, fd_set *writefds, fd_set *exceptfds)
{
  整数 n = 0;
  select_record *s = &start;
  当 ((s = s->next))
    {
      整数 ret = s->peek ? s->peek (s, 真) : 1;
      如果 (ret < 0)
	{
	  set_errno (s->thread_errno);
	  返回 -1;
	}
      n += (ret > 0) ?  set_bits (s, readfds, writefds, exceptfds) : 0;
    }
  返回 n;
}

静态 整数
verify_true (select_record *, fd_set *, fd_set *, fd_set *)
{
  返回 1;
}

静态 整数
verify_ok (select_record *me, fd_set *readfds, fd_set *writefds,
	   fd_set *exceptfds)
{
  返回 set_bits (me, readfds, writefds, exceptfds);
}

静态 整数
no_startup (select_record *, select_stuff *)
{
  返回 1;
}

静态 整数
no_verify (select_record *, fd_set *, fd_set *, fd_set *)
{
  返回 0;
}

ssize_t
pipe_data_available (整数 fd, fhandler_base *fh, HANDLE h, 整数 mode)
{
  如果 (fh->get_device () == FH_PIPER)
    {
      DWORD nbytes_in_pipe;
      如果 (mode == PDA_READ
	  && PeekNamedPipe (h, NULL, 0, NULL, &nbytes_in_pipe, NULL))
	返回 nbytes_in_pipe;
      返回 PDA_ERROR;
    }

  IO_STATUS_BLOCK iosb = {{0}, 0};
  FILE_PIPE_LOCAL_INFORMATION fpli = {0};
  NTSTATUS status;

  status = NtQueryInformationFile (h, &iosb, &fpli, 大小 (fpli),
				   FilePipeLocalInformation);
  如果 (!NT_SUCCESS (status))
    {
      /* If NtQueryInformationFile fails, optimistically assume the
	 pipe is writable.  This could happen if we somehow
	 inherit a pipe that doesn't permit FILE_READ_ATTRIBUTES
	 access on the write end.  */
      select_printf ("fd %d, %s, NtQueryInformationFile failed, status %y",
		     fd, fh->get_name (), status);
      返回 (mode == PDA_WRITE) ? PDA_UNKNOWN : PDA_ERROR;
    }
  如果 (mode == PDA_WRITE)
    {
      /* If there is anything available in the pipe buffer then signal
	 that.  This means that a pipe could still block since you could
	 be trying to write more to the pipe than is available in the
	 buffer but that is the hazard of select().

	 Note that WriteQuotaAvailable is unreliable.

	 Usually WriteQuotaAvailable on the write side reflects the space
	 available in the inbound buffer on the read side.  However, if a
	 pipe read is currently pending, WriteQuotaAvailable on the write side
	 is decremented by the number of bytes the read side is requesting.
	 So it's possible (even likely) that WriteQuotaAvailable is less than
	 actual space available in the pipe, even if the inbound buffer is
	 empty. This can lead to a deadlock situation: The reader is waiting
	 for data, but select on the writer side assumes that no space is
	 available in the read side inbound buffer.

	 Consequentially, there are two possibilities when WriteQuotaAvailable
	 is less than pipe size. One is that the buffer is really not empty.
	 The other is that the reader is currently trying to read the pipe
	 and it is pending.
	 In the latter case, the fact that the reader cannot read the data
	 immediately means that the pipe is empty. In the former case,
	 NtSetInformationFile() in set_pipe_non_blocking(!orig_mode) will
	 fail with STATUS_PIPE_BUSY, while it succeeds in the latter case.
	 Therefore, we can distinguish these cases by calling set_pipe_non_
	 blocking(true). If it returns success, the pipe is empty, so we
	 return the pipe buffer size. Otherwise, we return the value of
	 WriteQuotaAvailable as is. */
      如果 (fh->get_device () == FH_PIPEW
	  && fpli.WriteQuotaAvailable < fpli.InboundQuota)
	{
	  布尔类型 orig_mode = ((fhandler_pipe *) fh)->real_non_blocking_mode;
	  NTSTATUS status =
	    ((fhandler_pipe *) fh)->set_pipe_non_blocking (!orig_mode);
	  如果 (status == STATUS_PIPE_BUSY)
	    返回 fpli.WriteQuotaAvailable; /* Not empty */
	  否则 如果 (!NT_SUCCESS (status))
	    /* We cannot know actual write pipe space. */
	    返回 PDA_UNKNOWN;
	  /* Restore pipe mode to original blocking mode */
	  ((fhandler_pipe *) fh)->set_pipe_non_blocking (orig_mode);
	  /* Empty */
	  fpli.WriteQuotaAvailable = fpli.InboundQuota;
	}
      如果 (fpli.WriteQuotaAvailable > 0)
	{
	  paranoid_printf ("fd %d, %s, write: size %u, avail %u", fd,
			   fh->get_name (), fpli.InboundQuota,
			   fpli.WriteQuotaAvailable);
	  返回 fpli.WriteQuotaAvailable;
	}
      返回 PIPE_BUF; /* Workaround for native ninja. Native ninja creates
			  pipe with size == 0, and starts cygwin process
			  with that pipe. */
    }
  否则 如果 (fpli.ReadDataAvailable)
    {
      paranoid_printf ("fd %d, %s, read avail %u", fd, fh->get_name (),
		       fpli.ReadDataAvailable);
      返回 fpli.ReadDataAvailable;
    }
  如果 (fpli.NamedPipeState & FILE_PIPE_CLOSING_STATE)
    返回 PDA_ERROR;
  返回 0;
}

SRWLOCK ptym_peek_lock = SRWLOCK_INIT;

静态 整数
peek_pipe (select_record *s, 布尔类型 from_select)
{
  HANDLE h;
  set_handle_or_return_if_not_open (h, s);

  整数 gotone = 0;
  fhandler_base *fh = (fhandler_base *) s->fh;

  DWORD dev = fh->get_device ();
  如果 (s->read_selected && dev != FH_PIPEW)
    {
      如果 (s->read_ready)
	{
	  select_printf ("%s, already ready for read", fh->get_name ());
	  gotone = 1;
	  跳转 out;
	}

      开关 (fh->get_major ())
	{
	情况 DEV_PTYM_MAJOR:
	  {
	    fhandler_pty_master *fhm = (fhandler_pty_master *) fh;
	    fhm->flush_to_slave ();
	  }
	  中断;
	默认:
	  如果 (fh->get_readahead_valid ())
	    {
	      select_printf ("readahead");
	      gotone = s->read_ready = 真;
	      跳转 out;
	    }
	}

      如果 (fh->bg_check (SIGTTIN, 真) <= bg_eof)
	{
	  gotone = s->read_ready = 真;
	  跳转 out;
	}
      如果 (fh->get_major () == DEV_PTYM_MAJOR)
	AcquireSRWLockExclusive (&ptym_peek_lock);
      ssize_t n = pipe_data_available (s->fd, fh, h, PDA_READ);
      /* On PTY masters, check if input from the echo pipe is available. */
      如果 (n == 0 && fh->get_echo_handle ())
	n = pipe_data_available (s->fd, fh, fh->get_echo_handle (), PDA_READ);
      如果 (fh->get_major () == DEV_PTYM_MAJOR)
	{
	  fhandler_pty_master *fhm = (fhandler_pty_master *) fh;
	  当 (n > 0 && (fhm->tc ()->ti.c_lflag & FLUSHO))
	    n = fhm->process_slave_output (NULL, n, 0); /* Discard pipe data */
	  ReleaseSRWLockExclusive (&ptym_peek_lock);
	}

      如果 (n == PDA_ERROR)
	{
	  select_printf ("read: %s, n %d", fh->get_name (), n);
	  如果 (s->except_selected)
	    gotone += s->except_ready = 真;
	  如果 (s->read_selected)
	    gotone += s->read_ready = 真;
	}
      否则 如果 (n > 0)
	{
	  select_printf ("read: %s, ready for read: avail %d", fh->get_name (), n);
	  gotone += s->read_ready = 真;
	}
      如果 (!gotone && s->fh->hit_eof ())
	{
	  select_printf ("read: %s, saw EOF", fh->get_name ());
	  如果 (s->except_selected)
	    gotone += s->except_ready = 真;
	  如果 (s->read_selected)
	    gotone += s->read_ready = 真;
	}
    }

out:
  h = fh->get_output_handle ();
  如果 (s->write_selected && dev != FH_PIPER)
    {
      如果 (dev == FH_PIPEW && ((fhandler_pipe *) fh)->reader_closed ())
	{
	  gotone += s->write_ready = 真;
	  如果 (s->except_selected)
	    gotone += s->except_ready = 真;
	  返回 gotone;
	}
      ssize_t n = pipe_data_available (s->fd, fh, h, PDA_WRITE);
      select_printf ("write: %s, n %d", fh->get_name (), n);
      gotone += s->write_ready = (n > 0 || n == PDA_UNKNOWN);
      如果 (n == PDA_ERROR && s->except_selected)
	gotone += s->except_ready = 真;
    }
  返回 gotone;
}

静态 整数 start_thread_pipe (select_record *me, select_stuff *stuff);

静态 DWORD
thread_pipe (空 *arg)
{
  select_pipe_info *pi = (select_pipe_info *) arg;
  DWORD sleep_time = 0;
  布尔类型 looping = 真;

  当 (looping)
    {
      循环 (select_record *s = pi->start; (s = s->next); )
	如果 (s->startup == start_thread_pipe)
	  {
	    如果 (peek_pipe (s, 真))
	      looping = 假;
	    如果 (pi->stop_thread)
	      {
		select_printf ("stopping");
		looping = 假;
		中断;
	      }
	  }
      如果 (!looping)
	中断;
      cygwait (pi->bye, sleep_time >> 3);
      如果 (sleep_time < 80)
	++sleep_time;
      如果 (pi->stop_thread)
	中断;
    }
  返回 0;
}

静态 整数
start_thread_pipe (select_record *me, select_stuff *stuff)
{
  select_pipe_info *pi = stuff->device_specific_pipe;
  如果 (pi->start)
    me->h = *((select_pipe_info *) stuff->device_specific_pipe)->thread;
  否则
    {
      pi->start = &stuff->start;
      pi->stop_thread = 假;
      pi->bye = me->fh->get_select_sem ();
      如果 (pi->bye)
	DuplicateHandle (GetCurrentProcess (), pi->bye,
			 GetCurrentProcess (), &pi->bye,
			 0, 0, DUPLICATE_SAME_ACCESS);
      否则
	pi->bye = CreateSemaphore (&sec_none_nih, 0, INT32_MAX, NULL);
      pi->thread = 新建 cygthread (thread_pipe, pi, "pipesel");
      me->h = *pi->thread;
      如果 (!me->h)
	返回 0;
    }
  返回 1;
}

静态 空
pipe_cleanup (select_record *, select_stuff *stuff)
{
  select_pipe_info *pi = (select_pipe_info *) stuff->device_specific_pipe;
  如果 (!pi)
    返回;
  如果 (pi->thread)
    {
      pi->stop_thread = 真;
      ReleaseSemaphore (pi->bye, get_obj_handle_count (pi->bye), NULL);
      pi->thread->detach ();
      CloseHandle (pi->bye);
    }
  删除 pi;
  stuff->device_specific_pipe = NULL;
}

select_record *
fhandler_pipe::select_read (select_stuff *ss)
{
  如果 (!ss->device_specific_pipe
      && (ss->device_specific_pipe = 新建 select_pipe_info) == NULL)
    返回 NULL;

  select_record *s = ss->start.next;
  s->startup = start_thread_pipe;
  s->peek = peek_pipe;
  s->verify = verify_ok;
  s->cleanup = pipe_cleanup;
  s->read_selected = 真;
  s->read_ready = 假;
  返回 s;
}

select_record *
fhandler_pipe::select_write (select_stuff *ss)
{
  如果 (!ss->device_specific_pipe
      && (ss->device_specific_pipe = 新建 select_pipe_info) == NULL)
    返回 NULL;
  select_record *s = ss->start.next;
  s->startup = start_thread_pipe;
  s->peek = peek_pipe;
  s->verify = verify_ok;
  s->cleanup = pipe_cleanup;
  s->write_selected = 真;
  s->write_ready = 假;
  返回 s;
}

select_record *
fhandler_pipe::select_except (select_stuff *ss)
{
  如果 (!ss->device_specific_pipe
      && (ss->device_specific_pipe = 新建 select_pipe_info) == NULL)
    返回 NULL;
  select_record *s = ss->start.next;
  s->startup = start_thread_pipe;
  s->peek = peek_pipe;
  s->verify = verify_ok;
  s->cleanup = pipe_cleanup;
  s->except_selected = 真;
  s->except_ready = 假;
  返回 s;
}

静态 整数
peek_fifo (select_record *s, 布尔类型 from_select)
{
  如果 (cygheap->fdtab.not_open (s->fd))
    {
      s->thread_errno = EBADF;
      返回 -1;
    }

  整数 gotone = 0;
  fhandler_fifo *fh = (fhandler_fifo *) s->fh;

  如果 (s->read_selected)
    {
      如果 (s->read_ready)
	{
	  select_printf ("%s, already ready for read", fh->get_name ());
	  gotone = 1;
	  跳转 out;
	}

      如果 (fh->get_readahead_valid ())
	{
	  select_printf ("readahead");
	  gotone = s->read_ready = 真;
	  跳转 out;
	}

      fh->reading_lock ();
      如果 (fh->take_ownership (1) < 0)
	{
	  fh->reading_unlock ();
	  跳转 out;
	}
      fh->fifo_client_lock ();
      整数 nconnected = 0;
      循环 (整数 i = 0; i < fh->get_nhandlers (); i++)
	{
	  fifo_client_handler &fc = fh->get_fc_handler (i);
	  fifo_client_connect_state prev_state = fc.query_and_set_state ();
	  如果 (fc.get_state () >= fc_connected)
	    {
	      nconnected++;
	      如果 (prev_state == fc_listening)
		/* The connection was not recorded by the fifo_reader_thread. */
		fh->record_connection (fc, 假);
	      如果 (fc.get_state () == fc_input_avail)
		{
		  select_printf ("read: %s, ready for read", fh->get_name ());
		  fh->fifo_client_unlock ();
		  fh->reading_unlock ();
		  gotone += s->read_ready = 真;
		  跳转 out;
		}
	    }
	}
      fh->fifo_client_unlock ();
      /* According to POSIX and the Linux man page, we're supposed to
	 report read ready if the FIFO is at EOF, i.e., if the pipe is
	 empty and there are no writers.  But there seems to be an
	 undocumented exception, observed on Linux and other platforms
	 (https://cygwin.com/pipermail/cygwin/2022-September/252223.html):
	 If no writer has ever been opened, then we do not report read
	 ready.  This can happen if a reader is opened with O_NONBLOCK
	 before any writers have opened.  To be consistent with other
	 platforms, we use a special EOF test that returns false if
	 there's never been a writer opened. */
      如果 (!nconnected && fh->select_hit_eof ())
	{
	  select_printf ("read: %s, saw EOF", fh->get_name ());
	  gotone += s->read_ready = 真;
	  如果 (s->except_selected)
	    gotone += s->except_ready = 真;
	}
      fh->reading_unlock ();
    }
out:
  如果 (s->write_selected)
    {
      ssize_t n = pipe_data_available (s->fd, fh, fh->get_handle (), PDA_WRITE);
      select_printf ("write: %s, n %d", fh->get_name (), n);
      gotone += s->write_ready = (n > 0);
      如果 (n == PDA_ERROR && s->except_selected)
	gotone += s->except_ready = 真;
    }
  返回 gotone;
}

静态 整数 start_thread_fifo (select_record *me, select_stuff *stuff);

静态 DWORD
thread_fifo (空 *arg)
{
  select_fifo_info *pi = (select_fifo_info *) arg;
  DWORD sleep_time = 0;
  布尔类型 looping = 真;

  当 (looping)
    {
      循环 (select_record *s = pi->start; (s = s->next); )
	如果 (s->startup == start_thread_fifo)
	  {
	    如果 (peek_fifo (s, 真))
	      looping = 假;
	    如果 (pi->stop_thread)
	      {
		select_printf ("stopping");
		looping = 假;
		中断;
	      }
	  }
      如果 (!looping)
	中断;
      cygwait (pi->bye, sleep_time >> 3);
      如果 (sleep_time < 80)
	++sleep_time;
      如果 (pi->stop_thread)
	中断;
    }
  返回 0;
}

静态 整数
start_thread_fifo (select_record *me, select_stuff *stuff)
{
  select_fifo_info *pi = stuff->device_specific_fifo;
  如果 (pi->start)
    me->h = *((select_fifo_info *) stuff->device_specific_fifo)->thread;
  否则
    {
      pi->start = &stuff->start;
      pi->stop_thread = 假;
      pi->bye = me->fh->get_select_sem ();
      如果 (pi->bye)
	DuplicateHandle (GetCurrentProcess (), pi->bye,
			 GetCurrentProcess (), &pi->bye,
			 0, 0, DUPLICATE_SAME_ACCESS);
      否则
	pi->bye = CreateSemaphore (&sec_none_nih, 0, INT32_MAX, NULL);
      pi->thread = 新建 cygthread (thread_fifo, pi, "fifosel");
      me->h = *pi->thread;
      如果 (!me->h)
	返回 0;
    }
  返回 1;
}

静态 空
fifo_cleanup (select_record *, select_stuff *stuff)
{
  select_fifo_info *pi = (select_fifo_info *) stuff->device_specific_fifo;
  如果 (!pi)
    返回;
  如果 (pi->thread)
    {
      pi->stop_thread = 真;
      ReleaseSemaphore (pi->bye, get_obj_handle_count (pi->bye), NULL);
      pi->thread->detach ();
      CloseHandle (pi->bye);
    }
  删除 pi;
  stuff->device_specific_fifo = NULL;
}

select_record *
fhandler_fifo::select_read (select_stuff *ss)
{
  如果 (!ss->device_specific_fifo
      && (ss->device_specific_fifo = 新建 select_fifo_info) == NULL)
    返回 NULL;
  select_record *s = ss->start.next;
  s->startup = start_thread_fifo;
  s->peek = peek_fifo;
  s->verify = verify_ok;
  s->cleanup = fifo_cleanup;
  s->read_selected = 真;
  s->read_ready = 假;
  返回 s;
}

select_record *
fhandler_fifo::select_write (select_stuff *ss)
{
  如果 (!ss->device_specific_fifo
      && (ss->device_specific_fifo = 新建 select_fifo_info) == NULL)
    返回 NULL;
  select_record *s = ss->start.next;
  s->startup = start_thread_fifo;
  s->peek = peek_fifo;
  s->verify = verify_ok;
  s->cleanup = fifo_cleanup;
  s->write_selected = 真;
  s->write_ready = 假;
  返回 s;
}

select_record *
fhandler_fifo::select_except (select_stuff *ss)
{
  如果 (!ss->device_specific_fifo
      && (ss->device_specific_fifo = 新建 select_fifo_info) == NULL)
    返回 NULL;
  select_record *s = ss->start.next;
  s->startup = start_thread_fifo;
  s->peek = peek_fifo;
  s->verify = verify_ok;
  s->cleanup = fifo_cleanup;
  s->except_selected = 真;
  s->except_ready = 假;
  返回 s;
}

静态 整数
peek_console (select_record *me, 布尔类型)
{
  fhandler_console *fh = (fhandler_console *) me->fh;

  如果 (!me->read_selected)
    返回 me->write_ready;

  如果 (fh->get_cons_readahead_valid ())
    返回 me->read_ready = 真;

  如果 (fh->input_ready ())
    返回 me->read_ready = 真;

  如果 (me->read_ready)
    {
      select_printf ("already ready");
      返回 1;
    }

  HANDLE h;
  set_handle_or_return_if_not_open (h, me);

  当 (!fh->input_ready () && !fh->get_cons_readahead_valid ())
    {
      如果 (fh->bg_check (SIGTTIN, 真) <= bg_eof)
	返回 me->read_ready = 真;
      否则
	{
	  fh->acquire_input_mutex (mutex_timeout);
	  如果 (WaitForSingleObject (h, 0) != WAIT_OBJECT_0)
	    {
	      fh->release_input_mutex ();
	      中断;
	    }
	}
      fhandler_console::input_states ret = fh->process_input_message (0);
      如果 (ret == fhandler_console::input_error)
	me->thread_errno = get_errno ();
      fh->release_input_mutex ();
      fh->fix_input_mode_if_necessary (); /* for win32_input_mode */

      开关 (ret)
	{
	情况 fhandler_console::input_processing:
	情况 fhandler_console::input_ok:
	  中断;
	情况 fhandler_console::input_winch:
	  如果 (global_sigs[SIGWINCH].sa_handler != SIG_IGN
	      && global_sigs[SIGWINCH].sa_handler != SIG_DFL)
	    {
	      set_sig_errno (EINTR);
	      返回 -1;
	    }
	  中断;
	情况 fhandler_console::input_signalled:
	  set_sig_errno (EINTR);
	  返回 -1;
	情况 fhandler_console::input_error:
	  /* thread_errno is already set */
	  返回 -1;
	情况 fhandler_console::input_empty:
	  跳转 out;
	}
    }
out:
  如果 (fh->input_ready () || fh->get_cons_readahead_valid ())
    返回 me->read_ready = 真;

  返回 me->write_ready;
}

静态 整数
verify_console (select_record *me, fd_set *rfds, fd_set *wfds,
	      fd_set *efds)
{
  返回 peek_console (me, 真);
}

静态 整数 console_startup (select_record *me, select_stuff *stuff);

静态 DWORD
thread_console (空 *arg)
{
  select_console_info *ci = (select_console_info *) arg;
  DWORD sleep_time = 0;
  布尔类型 looping = 真;

  当 (looping)
    {
      循环 (select_record *s = ci->start; (s = s->next); )
	如果 (s->startup == console_startup)
	  {
	    如果 (peek_console (s, 真))
	      looping = 假;
	    如果 (ci->stop_thread)
	      {
		select_printf ("stopping");
		looping = 假;
		中断;
	      }
	  }
      如果 (!looping)
	中断;
      cygwait (ci->bye, sleep_time >> 3);
      如果 (sleep_time < 80)
	++sleep_time;
      如果 (ci->stop_thread)
	中断;
    }
  返回 0;
}

静态 整数
console_startup (select_record *me, select_stuff *stuff)
{
  select_console_info *ci = stuff->device_specific_console;
  如果 (ci->start)
    me->h = *(stuff->device_specific_console)->thread;
  否则
    {
      ci->start = &stuff->start;
      ci->stop_thread = 假;
      ci->bye = CreateEvent (&sec_none_nih, TRUE, FALSE, NULL);
      ci->thread = 新建 cygthread (thread_console, ci, "conssel");
      me->h = *ci->thread;
      如果 (!me->h)
	返回 0;
    }
  返回 1;
}

静态 空
console_cleanup (select_record *me, select_stuff *stuff)
{
  select_console_info *ci = stuff->device_specific_console;
  如果 (!ci)
    返回;
  如果 (ci->thread)
    {
      ci->stop_thread = 真;
      SetEvent (ci->bye);
      ci->thread->detach ();
      CloseHandle (ci->bye);
    }
  删除 ci;
  stuff->device_specific_console = NULL;
}

select_record *
fhandler_console::select_read (select_stuff *ss)
{
  如果 (!ss->device_specific_console
      && (ss->device_specific_console = 新建 select_console_info) == NULL)
    返回 NULL;

  select_record *s = ss->start.next;
  如果 (!s->startup)
    {
      s->startup = console_startup;
      s->verify = verify_console;
      set_cursor_maybe ();
    }

  s->peek = peek_console;
  s->read_selected = 真;
  s->read_ready = input_ready () || get_cons_readahead_valid ();
  s->cleanup = console_cleanup;
  返回 s;
}

select_record *
fhandler_console::select_write (select_stuff *ss)
{
  select_record *s = ss->start.next;
  如果 (!s->startup)
    {
      s->startup = no_startup;
      s->verify = no_verify;
      set_cursor_maybe ();
    }

  s->peek = peek_console;
  s->write_selected = 真;
  s->write_ready = 真;
  返回 s;
}

select_record *
fhandler_console::select_except (select_stuff *ss)
{
  select_record *s = ss->start.next;
  如果 (!s->startup)
    {
      s->startup = no_startup;
      s->verify = no_verify;
      set_cursor_maybe ();
    }

  s->peek = peek_console;
  s->except_selected = 真;
  s->except_ready = 假;
  返回 s;
}

select_record *
fhandler_pty_common::select_read (select_stuff *ss)
{
  如果 (!ss->device_specific_pipe
      && (ss->device_specific_pipe = 新建 select_pipe_info) == NULL)
    返回 NULL;

  select_record *s = ss->start.next;
  s->startup = start_thread_pipe;
  s->peek = peek_pipe;
  s->verify = verify_ok;
  s->cleanup = pipe_cleanup;
  s->read_selected = 真;
  s->read_ready = 假;
  返回 s;
}

select_record *
fhandler_pty_common::select_write (select_stuff *ss)
{
  如果 (!ss->device_specific_pipe
      && (ss->device_specific_pipe = 新建 select_pipe_info) == NULL)
    返回 NULL;
  select_record *s = ss->start.next;
  s->startup = start_thread_pipe;
  s->peek = peek_pipe;
  s->verify = verify_ok;
  s->cleanup = pipe_cleanup;
  s->write_selected = 真;
  s->write_ready = 假;
  返回 s;
}

select_record *
fhandler_pty_common::select_except (select_stuff *ss)
{
  如果 (!ss->device_specific_pipe
      && (ss->device_specific_pipe = 新建 select_pipe_info) == NULL)
    返回 NULL;
  select_record *s = ss->start.next;
  s->startup = start_thread_pipe;
  s->peek = peek_pipe;
  s->verify = verify_ok;
  s->cleanup = pipe_cleanup;
  s->except_selected = 真;
  s->except_ready = 假;
  返回 s;
}

静态 整数
verify_tty_slave (select_record *me, fd_set *readfds, fd_set *writefds,
	   fd_set *exceptfds)
{
  fhandler_pty_slave *ptys = (fhandler_pty_slave *) me->fh;
  如果 (me->read_selected && IsEventSignalled (ptys->input_available_event))
    me->read_ready = 真;
  返回 set_bits (me, readfds, writefds, exceptfds);
}

静态 整数
peek_pty_slave (select_record *s, 布尔类型 from_select)
{
  整数 gotone = 0;
  fhandler_base *fh = (fhandler_base *) s->fh;
  fhandler_pty_slave *ptys = (fhandler_pty_slave *) fh;

  如果 (s->read_selected)
    {
      如果 (s->read_ready)
	{
	  select_printf ("%s, already ready for read", fh->get_name ());
	  gotone = 1;
	  跳转 out;
	}

      如果 (fh->bg_check (SIGTTIN, 真) <= bg_eof)
	{
	  gotone = s->read_ready = 真;
	  跳转 out;
	}

      如果 (IsEventSignalled (ptys->input_available_event))
	{
	  gotone = s->read_ready = 真;
	  跳转 out;
	}

      如果 (!gotone && s->fh->hit_eof ())
	{
	  select_printf ("read: %s, saw EOF", fh->get_name ());
	  如果 (s->except_selected)
	    gotone += s->except_ready = 真;
	  如果 (s->read_selected)
	    gotone += s->read_ready = 真;
	}
    }

out:
  HANDLE h = ptys->get_output_handle ();
  如果 (s->write_selected)
    {
      ssize_t n = pipe_data_available (s->fd, fh, h, PDA_WRITE);
      select_printf ("write: %s, n %d", fh->get_name (), n);
      gotone += s->write_ready = (n > 0);
      如果 (n == PDA_ERROR && s->except_selected)
	gotone += s->except_ready = 真;
    }
  返回 gotone;
}

静态 整数 pty_slave_startup (select_record *me, select_stuff *stuff);

静态 DWORD
thread_pty_slave (空 *arg)
{
  select_pipe_info *pi = (select_pipe_info *) arg;
  DWORD sleep_time = 0;
  布尔类型 looping = 真;

  当 (looping)
    {
      循环 (select_record *s = pi->start; (s = s->next); )
	如果 (s->startup == pty_slave_startup)
	  {
	    如果 (peek_pty_slave (s, 真))
	      looping = 假;
	    如果 (pi->stop_thread)
	      {
		select_printf ("stopping");
		looping = 假;
		中断;
	      }
	  }
      如果 (!looping)
	中断;
      cygwait (pi->bye, sleep_time >> 3);
      如果 (sleep_time < 80)
	++sleep_time;
      如果 (pi->stop_thread)
	中断;
    }
  返回 0;
}

静态 整数
pty_slave_startup (select_record *me, select_stuff *stuff)
{
  fhandler_base *fh = (fhandler_base *) me->fh;
  fhandler_pty_slave *ptys = (fhandler_pty_slave *) fh;
  如果 (me->read_selected)
    ptys->mask_switch_to_nat_pipe (真, 真);

  select_pipe_info *pi = stuff->device_specific_ptys;
  如果 (pi->start)
    me->h = *((select_pipe_info *) stuff->device_specific_ptys)->thread;
  否则
    {
      pi->start = &stuff->start;
      pi->stop_thread = 假;
      pi->bye = CreateEvent (&sec_none_nih, TRUE, FALSE, NULL);
      pi->thread = 新建 cygthread (thread_pty_slave, pi, "ptyssel");
      me->h = *pi->thread;
      如果 (!me->h)
	返回 0;
    }
  返回 1;
}

静态 空
pty_slave_cleanup (select_record *me, select_stuff *stuff)
{
  fhandler_base *fh = (fhandler_base *) me->fh;
  fhandler_pty_slave *ptys = (fhandler_pty_slave *) fh;
  select_pipe_info *pi = (select_pipe_info *) stuff->device_specific_ptys;
  如果 (!pi)
    返回;
  如果 (me->read_selected && pi->start)
    ptys->mask_switch_to_nat_pipe (假, 假);
  如果 (pi->thread)
    {
      pi->stop_thread = 真;
      SetEvent (pi->bye);
      pi->thread->detach ();
      CloseHandle (pi->bye);
    }
  删除 pi;
  stuff->device_specific_ptys = NULL;
}

select_record *
fhandler_pty_slave::select_read (select_stuff *ss)
{
  如果 (!ss->device_specific_ptys
      && (ss->device_specific_ptys = 新建 select_pipe_info) == NULL)
    返回 NULL;
  select_record *s = ss->start.next;
  s->startup = pty_slave_startup;
  s->peek = peek_pty_slave;
  s->verify = verify_tty_slave;
  s->read_selected = 真;
  s->read_ready = 假;
  s->cleanup = pty_slave_cleanup;
  返回 s;
}

select_record *
fhandler_pty_slave::select_write (select_stuff *ss)
{
  如果 (!ss->device_specific_ptys
      && (ss->device_specific_ptys = 新建 select_pipe_info) == NULL)
    返回 NULL;
  select_record *s = ss->start.next;
  s->startup = pty_slave_startup;
  s->peek = peek_pty_slave;
  s->verify = verify_tty_slave;
  s->write_selected = 真;
  s->write_ready = 假;
  s->cleanup = pty_slave_cleanup;
  返回 s;
}

select_record *
fhandler_pty_slave::select_except (select_stuff *ss)
{
  如果 (!ss->device_specific_ptys
      && (ss->device_specific_ptys = 新建 select_pipe_info) == NULL)
    返回 NULL;
  select_record *s = ss->start.next;
  s->startup = pty_slave_startup;
  s->peek = peek_pty_slave;
  s->verify = verify_tty_slave;
  s->except_selected = 真;
  s->except_ready = 假;
  s->cleanup = pty_slave_cleanup;
  返回 s;
}

select_record *
fhandler_dev_null::select_read (select_stuff *ss)
{
  select_record *s = ss->start.next;
  如果 (!s->startup)
    {
      s->startup = no_startup;
      s->verify = no_verify;
    }
  s->h = get_handle ();
  s->read_selected = 真;
  s->read_ready = 真;
  返回 s;
}

select_record *
fhandler_dev_null::select_write (select_stuff *ss)
{
  select_record *s = ss->start.next;
  如果 (!s->startup)
    {
      s->startup = no_startup;
      s->verify = no_verify;
    }
  s->h = get_handle ();
  s->write_selected = 真;
  s->write_ready = 真;
  返回 s;
}

select_record *
fhandler_dev_null::select_except (select_stuff *ss)
{
  select_record *s = ss->start.next;
  如果 (!s->startup)
    {
      s->startup = no_startup;
      s->verify = no_verify;
    }
  s->h = get_handle ();
  s->except_selected = 真;
  s->except_ready = 假;
  返回 s;
}

静态 整数
peek_serial (select_record *s, 布尔类型)
{
  HANDLE h;
  COMSTAT st;
  DWORD io_err;

  fhandler_serial *fh = (fhandler_serial *) s->fh;

  set_handle_or_return_if_not_open (h, s);

  如果 ((s->read_selected && s->read_ready)
      || (s->write_selected && s->write_ready))
    {
      select_printf ("already ready");
      返回 真;
    }

  如果 (fh->get_readahead_valid ())
    返回 s->read_ready = 真;

  如果 (!ClearCommError (h, &io_err, &st))
    {
      select_printf ("ClearCommError %E");
      跳转 err;
    }
  如果 (st.cbInQue)
    返回 s->read_ready = 真;

  返回 0;

err:
  如果 (GetLastError () == ERROR_OPERATION_ABORTED)
    {
      select_printf ("operation aborted");
      返回 假;
    }

  s->set_select_errno ();
  返回 -1;
}

静态 空
serial_read_cleanup (select_record *s, select_stuff *stuff)
{
  如果 (s->h)
    {
      HANDLE h = ((fhandler_serial *) s->fh)->get_handle ();
      DWORD undefined;

      如果 (h)
	{
	  CancelIo (h);
	  GetOverlappedResult (h, &s->fh_data_serial->ov, &undefined, TRUE);
	}
      CloseHandle (s->fh_data_serial->ov.hEvent);
      删除 s->fh_data_serial;
    }
}

静态 整数
verify_serial (select_record *me, fd_set *rfds, fd_set *wfds, fd_set *efds)
{
  返回 peek_serial (me, 真);
}

select_record *
fhandler_serial::select_read (select_stuff *ss)
{
  COMSTAT st;
  DWORD io_err;

  select_record *s = ss->start.next;

  s->startup = no_startup;
  s->verify = verify_serial;
  s->cleanup = serial_read_cleanup;
  s->peek = peek_serial;
  s->read_selected = 真;
  s->read_ready = 假;

  s->fh_data_serial = 新建 (fh_select_data_serial);
  s->fh_data_serial->ov.hEvent = CreateEvent (&sec_none_nih, TRUE, FALSE, NULL);

  /* This is apparently necessary for the com0com driver.
     See: http://cygwin.com/ml/cygwin/2009-01/msg00667.html */
  SetCommMask (get_handle (), 0);
  SetCommMask (get_handle (), EV_RXCHAR);
  如果 (ClearCommError (get_handle (), &io_err, &st) && st.cbInQue)
    s->read_ready = 真;
  否则 如果 (WaitCommEvent (get_handle (), &s->fh_data_serial->event,
			  &s->fh_data_serial->ov))
    s->read_ready = 真;
  否则 如果 (GetLastError () == ERROR_IO_PENDING)
    s->h = s->fh_data_serial->ov.hEvent;
  否则
    select_printf ("WaitCommEvent %E");

  /* No overlapped operation?  Destroy the helper struct */
  如果 (!s->h)
    {
      CloseHandle (s->fh_data_serial->ov.hEvent);
      删除 s->fh_data_serial;
    }
  返回 s;
}

select_record *
fhandler_serial::select_write (select_stuff *ss)
{
  select_record *s = ss->start.next;

  s->startup = no_startup;
  s->verify = verify_serial;
  s->peek = peek_serial;
  s->write_selected = 真;
  s->write_ready = 真;
  返回 s;
}

select_record *
fhandler_serial::select_except (select_stuff *ss)
{
  select_record *s = ss->start.next;

  s->startup = no_startup;
  s->verify = verify_serial;
  s->peek = peek_serial;
  s->except_selected = 假;	// Can't do this
  s->except_ready = 假;
  返回 s;
}

select_record *
fhandler_base::select_read (select_stuff *ss)
{
  select_record *s = ss->start.next;
  如果 (!s->startup)
    {
      s->startup = no_startup;
      s->verify = verify_ok;
    }
  s->h = get_handle ();
  s->read_selected = 真;
  s->read_ready = 真;
  返回 s;
}

select_record *
fhandler_base::select_write (select_stuff *ss)
{
  select_record *s = ss->start.next;
  如果 (!s->startup)
    {
      s->startup = no_startup;
      s->verify = verify_ok;
    }
  s->h = get_output_handle ();
  s->write_selected = 真;
  s->write_ready = 真;
  返回 s;
}

select_record *
fhandler_base::select_except (select_stuff *ss)
{
  select_record *s = ss->start.next;
  如果 (!s->startup)
    {
      s->startup = no_startup;
      s->verify = verify_ok;
    }
  s->h = NULL;
  s->except_selected = 真;
  s->except_ready = 假;
  返回 s;
}

静态 整数
peek_socket (select_record *me, 布尔类型)
{
  fhandler_socket_wsock *fh = (fhandler_socket_wsock *) me->fh;
  长整型 events;
  /* Don't play with the settings again, unless having taken a deep look into
     Richard W. Stevens Network Programming book and how these flags are
     defined in Winsock.  Thank you. */
  长整型 evt_mask = (me->read_selected ? (FD_READ | FD_ACCEPT | FD_CLOSE) : 0)
		| (me->write_selected ? (FD_WRITE | FD_CONNECT | FD_CLOSE) : 0)
		| (me->except_selected ? FD_OOB : 0);
  整数 ret = fh->evaluate_events (evt_mask, events, 假);
  如果 (me->read_selected)
    me->read_ready |= ret || !!(events & (FD_READ | FD_ACCEPT | FD_CLOSE));
  如果 (me->write_selected)
    /* Don't check for FD_CLOSE here.  Only an error case (ret == -1)
       will set ready for writing. */
    me->write_ready |= ret || !!(events & (FD_WRITE | FD_CONNECT));
  如果 (me->except_selected)
    me->except_ready |= !!(events & FD_OOB);

  select_printf ("read_ready: %d, write_ready: %d, except_ready: %d",
		 me->read_ready, me->write_ready, me->except_ready);
  返回 me->read_ready || me->write_ready || me->except_ready;
}

静态 整数 start_thread_socket (select_record *, select_stuff *);

静态 DWORD
thread_socket (空 *arg)
{
  select_socket_info *si = (select_socket_info *) arg;
  DWORD timeout = (si->num_w4 <= MAXIMUM_WAIT_OBJECTS)
		  ? INFINITE
		  : (64 / (roundup2 (si->num_w4, MAXIMUM_WAIT_OBJECTS)
			   / MAXIMUM_WAIT_OBJECTS));
  布尔类型 event = 假;

  select_printf ("stuff_start %p, timeout %u", si->start, timeout);
  当 (!event)
    {
      循环 (select_record *s = si->start; (s = s->next); )
	如果 (s->startup == start_thread_socket)
	  如果 (peek_socket (s, 假))
	    event = 真;
      如果 (!event)
	循环 (整数 i = 0; i < si->num_w4; i += MAXIMUM_WAIT_OBJECTS)
	  开关 (WaitForMultipleObjects (MIN (si->num_w4 - i,
					       MAXIMUM_WAIT_OBJECTS),
					  si->w4 + i, FALSE, timeout))
	    {
	    情况 WAIT_FAILED:
	      跳转 out;
	    情况 WAIT_TIMEOUT:
	      继续;
	    情况 WAIT_OBJECT_0:
	      如果 (!i)	/* Socket event set. */
		跳转 out;
	      fallthrough;
	    默认:
	      中断;
	    }
    }
out:
  select_printf ("leaving thread_socket");
  返回 0;
}

静态 内联 布尔类型 init_tls_select_info () 属性 ((always_inline));
静态 内联 布尔类型
init_tls_select_info ()
{
  如果 (!_my_tls.locals.select.sockevt)
    {
      _my_tls.locals.select.sockevt = CreateEvent (&sec_none_nih, TRUE, FALSE,
						   NULL);
      如果 (!_my_tls.locals.select.sockevt)
	返回 假;
    }
  如果 (!_my_tls.locals.select.ser_num)
    {
      _my_tls.locals.select.ser_num
	      = (LONG *) malloc (MAXIMUM_WAIT_OBJECTS * 大小 (LONG));
      如果 (!_my_tls.locals.select.ser_num)
	返回 假;
      _my_tls.locals.select.w4
	      = (HANDLE *) malloc (MAXIMUM_WAIT_OBJECTS * 大小 (HANDLE));
      如果 (!_my_tls.locals.select.w4)
	{
	  free (_my_tls.locals.select.ser_num);
	  _my_tls.locals.select.ser_num = NULL;
	  返回 假;
	}
      _my_tls.locals.select.max_w4 = MAXIMUM_WAIT_OBJECTS;
    }
  返回 真;
}

静态 整数
start_thread_socket (select_record *me, select_stuff *stuff)
{
  select_socket_info *si;

  如果 ((si = (select_socket_info *) stuff->device_specific_socket))
    {
      me->h = *si->thread;
      返回 1;
    }

  si = 新建 select_socket_info;

  如果 (!init_tls_select_info ())
    {
      删除 si;
      返回 0;
    }

  si->ser_num = _my_tls.locals.select.ser_num;
  si->w4 = _my_tls.locals.select.w4;

  si->w4[0] = _my_tls.locals.select.sockevt;
  si->num_w4 = 1;

  select_record *s = &stuff->start;
  当 ((s = s->next))
    如果 (s->startup == start_thread_socket)
      {
	/* No event/socket should show up multiple times.  Every socket
	   is uniquely identified by its serial number in the global
	   wsock_events record. */
	常量 LONG ser_num = ((fhandler_socket_wsock *) s->fh)->serial_number ();
	循环 (整数 i = 1; i < si->num_w4; ++i)
	  如果 (si->ser_num[i] == ser_num)
	    跳转 continue_outer_loop;
	如果 (si->num_w4 >= _my_tls.locals.select.max_w4)
	  {
	    LONG *nser = (LONG *) realloc (si->ser_num,
					   (_my_tls.locals.select.max_w4
					    + MAXIMUM_WAIT_OBJECTS)
					   * 大小 (LONG));
	    如果 (!nser)
	      {
		删除 si;
		返回 0;
	      }
	    _my_tls.locals.select.ser_num = si->ser_num = nser;
	    HANDLE *nw4 = (HANDLE *) realloc (si->w4,
					   (_my_tls.locals.select.max_w4
					    + MAXIMUM_WAIT_OBJECTS)
					   * 大小 (HANDLE));
	    如果 (!nw4)
	      {
		删除 si;
		返回 0;
	      }
	    _my_tls.locals.select.w4 = si->w4 = nw4;
	    _my_tls.locals.select.max_w4 += MAXIMUM_WAIT_OBJECTS;
	  }
	si->ser_num[si->num_w4] = ser_num;
	si->w4[si->num_w4++] = ((fhandler_socket_wsock *) s->fh)->wsock_event ();
      continue_outer_loop:
	;
      }
  stuff->device_specific_socket = si;
  si->start = &stuff->start;
  select_printf ("stuff_start %p", &stuff->start);
  si->thread = 新建 cygthread (thread_socket, si, "socksel");
  me->h = *si->thread;
  返回 1;
}

空
socket_cleanup (select_record *, select_stuff *stuff)
{
  select_socket_info *si = (select_socket_info *) stuff->device_specific_socket;
  select_printf ("si %p si->thread %p", si, si ? si->thread : NULL);
  如果 (!si)
    返回;
  如果 (si->thread)
    {
      SetEvent (si->w4[0]);
      /* Wait for thread to go away */
      si->thread->detach ();
      ResetEvent (si->w4[0]);
    }
  删除 si;
  stuff->device_specific_socket = NULL;
  select_printf ("returning");
}

select_record *
fhandler_socket_wsock::select_read (select_stuff *ss)
{
  select_record *s = ss->start.next;
  如果 (!s->startup)
    {
      s->startup = start_thread_socket;
      s->verify = verify_true;
      s->cleanup = socket_cleanup;
    }
  s->peek = peek_socket;
  s->read_ready = saw_shutdown_read ();
  s->read_selected = 真;
  返回 s;
}

select_record *
fhandler_socket_wsock::select_write (select_stuff *ss)
{
  select_record *s = ss->start.next;
  如果 (!s->startup)
    {
      s->startup = start_thread_socket;
      s->verify = verify_true;
      s->cleanup = socket_cleanup;
    }
  s->peek = peek_socket;
  s->write_ready = saw_shutdown_write () || connect_state () == unconnected;
  s->write_selected = 真;
  如果 (connect_state () != unconnected)
    s->except_on_write = 真;
  返回 s;
}

select_record *
fhandler_socket_wsock::select_except (select_stuff *ss)
{
  select_record *s = ss->start.next;
  如果 (!s->startup)
    {
      s->startup = start_thread_socket;
      s->verify = verify_true;
      s->cleanup = socket_cleanup;
    }
  s->peek = peek_socket;
  s->except_selected = 真;
  返回 s;
}

#ifdef __WITH_AF_UNIX

select_record *
fhandler_socket_unix::select_read (select_stuff *ss)
{
  select_record *s = ss->start.next;
  如果 (!s->startup)
    {
      s->startup = no_startup;
      s->verify = verify_ok;
    }
  s->h = get_handle ();
  s->read_selected = 真;
  s->read_ready = 真;
  返回 s;
}

select_record *
fhandler_socket_unix::select_write (select_stuff *ss)
{
  select_record *s = ss->start.next;
  如果 (!s->startup)
    {
      s->startup = no_startup;
      s->verify = verify_ok;
    }
  s->h = get_handle ();
  s->write_selected = 真;
  s->write_ready = 真;
  返回 s;
}

select_record *
fhandler_socket_unix::select_except (select_stuff *ss)
{
  select_record *s = ss->start.next;
  如果 (!s->startup)
    {
      s->startup = no_startup;
      s->verify = verify_ok;
    }
  s->h = NULL;
  s->except_selected = 真;
  s->except_ready = 假;
  返回 s;
}

#endif /* __WITH_AF_UNIX */

静态 整数
peek_windows (select_record *me, 布尔类型)
{
  MSG m;
  HANDLE h;
  set_handle_or_return_if_not_open (h, me);
  /* We need the hWnd value, not the io_handle. */
  h = ((fhandler_windows *) me->fh)->get_hwnd ();

  如果 (me->read_selected && me->read_ready)
    返回 1;

  如果 (PeekMessageW (&m, (HWND) h, 0, 0, PM_NOREMOVE))
    {
      me->read_ready = 真;
      select_printf ("window %d(%p) ready", me->fd, h);
      返回 1;
    }

  select_printf ("window %d(%p) not ready", me->fd, h);
  返回 me->write_ready;
}

静态 整数
verify_windows (select_record *me, fd_set *rfds, fd_set *wfds,
		fd_set *efds)
{
  返回 peek_windows (me, 真);
}

select_record *
fhandler_windows::select_read (select_stuff *ss)
{
  select_record *s = ss->start.next;
  如果 (!s->startup)
    {
      s->startup = no_startup;
    }
  s->verify = verify_windows;
  s->peek = peek_windows;
  s->read_selected = 真;
  s->read_ready = 假;
  s->windows_handle = 真;
  返回 s;
}

select_record *
fhandler_windows::select_write (select_stuff *ss)
{
  select_record *s = ss->start.next;
  如果 (!s->startup)
    {
      s->startup = no_startup;
      s->verify = verify_ok;
    }
  s->peek = peek_windows;
  s->write_selected = 真;
  s->write_ready = 真;
  s->windows_handle = 真;
  返回 s;
}

select_record *
fhandler_windows::select_except (select_stuff *ss)
{
  select_record *s = ss->start.next;
  如果 (!s->startup)
    {
      s->startup = no_startup;
      s->verify = verify_ok;
    }
  s->peek = peek_windows;
  s->except_selected = 真;
  s->except_ready = 假;
  s->windows_handle = 真;
  返回 s;
}

静态 整数
peek_signalfd (select_record *me, 布尔类型)
{
  如果 (((fhandler_signalfd *) me->fh)->poll () == 0)
    {
      select_printf ("signalfd %d ready", me->fd);
      me->read_ready = 真;
      返回 1;
    }
  select_printf ("signalfd %d not ready", me->fd);
  返回 0;
}

静态 整数
verify_signalfd (select_record *me, fd_set *rfds, fd_set *wfds, fd_set *efds)
{
  返回 peek_signalfd (me, 真);
}

外部 HANDLE my_pendingsigs_evt;

select_record *
fhandler_signalfd::select_read (select_stuff *stuff)
{
  select_record *s = stuff->start.next;
  如果 (!s->startup)
    {
      s->startup = no_startup;
      s->verify = verify_signalfd;
    }
  s->peek = peek_signalfd;
  s->h = my_pendingsigs_evt;	/* wait_sig sets this if signal are pending */
  s->read_selected = 真;
  s->read_ready = 假;
  返回 s;
}

select_record *
fhandler_signalfd::select_write (select_stuff *stuff)
{
  select_record *s = stuff->start.next;
  如果 (!s->startup)
    {
      s->startup = no_startup;
      s->verify = no_verify;
    }
  s->peek = NULL;
  s->write_selected = 假;
  s->write_ready = 假;
  返回 s;
}

select_record *
fhandler_signalfd::select_except (select_stuff *stuff)
{
  select_record *s = stuff->start.next;
  如果 (!s->startup)
    {
      s->startup = no_startup;
      s->verify = no_verify;
    }
  s->peek = NULL;
  s->except_selected = 假;
  s->except_ready = 假;
  返回 s;
}

静态 整数
peek_timerfd (select_record *me, 布尔类型)
{
  如果 (WaitForSingleObject (me->h, 0) == WAIT_OBJECT_0)
    {
      select_printf ("timerfd %d ready", me->fd);
      me->read_ready = 真;
      返回 1;
    }
  select_printf ("timerfd %d not ready", me->fd);
  返回 0;
}

静态 整数
verify_timerfd (select_record *me, fd_set *rfds, fd_set *wfds,
		fd_set *efds)
{
  返回 peek_timerfd (me, 真);
}

select_record *
fhandler_timerfd::select_read (select_stuff *stuff)
{
  select_record *s = stuff->start.next;
  如果 (!s->startup)
    {
      s->startup = no_startup;
      s->verify = verify_timerfd;
    }
  s->h = get_timerfd_handle ();
  s->peek = peek_timerfd;
  s->read_selected = 真;
  s->read_ready = 假;
  返回 s;
}

select_record *
fhandler_timerfd::select_write (select_stuff *stuff)
{
  select_record *s = stuff->start.next;
  如果 (!s->startup)
    {
      s->startup = no_startup;
      s->verify = no_verify;
    }
  s->peek = NULL;
  s->write_selected = 假;
  s->write_ready = 假;
  返回 s;
}

select_record *
fhandler_timerfd::select_except (select_stuff *stuff)
{
  select_record *s = stuff->start.next;
  如果 (!s->startup)
    {
      s->startup = no_startup;
      s->verify = no_verify;
    }
  s->peek = NULL;
  s->except_selected = 假;
  s->except_ready = 假;
  返回 s;
}

静态 整数
peek_dsp (select_record *s, 布尔类型 from_select)
{
  整数 gotone = 0;
  fhandler_dev_dsp *fh = (fhandler_dev_dsp *)(fhandler_base *) s->fh;

  如果 (s->read_selected)
      如果 (s->read_ready || fh->read_ready ())
	gotone += s->read_ready = 真;
  如果 (s->write_selected)
      如果 (s->write_ready || fh->write_ready ())
	gotone += s->write_ready = 真;
  如果 (s->except_selected)
      如果 (s->except_ready || fh->is_closed ())
	gotone += s->except_ready = 真;
  返回 gotone;
}

静态 整数 start_thread_dsp (select_record *me, select_stuff *stuff);

静态 DWORD
thread_dsp (空 *arg)
{
  select_dsp_info *di = (select_dsp_info *) arg;
  DWORD sleep_time = 0;
  布尔类型 looping = 真;

  当 (looping)
    {
      循环 (select_record *s = di->start; (s = s->next); )
	如果 (s->startup == start_thread_dsp)
	  {
	    如果 (peek_dsp (s, 真))
	      looping = 假;
	    如果 (di->stop_thread)
	      {
		select_printf ("stopping");
		looping = 假;
		中断;
	      }
	  }
      如果 (!looping)
	中断;
      cygwait (di->bye, sleep_time >> 3);
      如果 (sleep_time < 80)
	++sleep_time;
      如果 (di->stop_thread)
	中断;
    }
  返回 0;
}

静态 整数
start_thread_dsp (select_record *me, select_stuff *stuff)
{
  select_dsp_info *di = stuff->device_specific_dsp;
  如果 (di->start)
    me->h = *((select_dsp_info *) stuff->device_specific_dsp)->thread;
  否则
    {
      di->bye = me->fh->get_select_sem ();
      如果 (di->bye)
	DuplicateHandle (GetCurrentProcess (), di->bye,
			 GetCurrentProcess (), &di->bye,
			 0, 0, DUPLICATE_SAME_ACCESS);
      否则
	di->bye = CreateSemaphore (&sec_none_nih, 0, INT32_MAX, NULL);
      di->start = &stuff->start;
      di->stop_thread = 假;
      di->thread = 新建 cygthread (thread_dsp, di, "dspsel");
      me->h = *di->thread;
      如果 (!me->h)
	返回 0;
    }
  返回 1;
}

静态 空
dsp_cleanup (select_record *, select_stuff *stuff)
{
  select_dsp_info *di = (select_dsp_info *) stuff->device_specific_dsp;
  如果 (!di)
    返回;
  如果 (di->thread)
    {
      di->stop_thread = 真;
      ReleaseSemaphore (di->bye, get_obj_handle_count (di->bye), NULL);
      di->thread->detach ();
      CloseHandle (di->bye);
    }
  删除 di;
  stuff->device_specific_dsp = NULL;
}

select_record *
fhandler_dev_dsp::select_read (select_stuff *stuff)
{
  如果 (!stuff->device_specific_dsp
      && (stuff->device_specific_dsp = 新建 select_dsp_info) == NULL)
    返回 NULL;
  select_record *s = stuff->start.next;
  s->startup = start_thread_dsp;
  s->peek = peek_dsp;
  s->verify = verify_ok;
  s->cleanup = dsp_cleanup;
  s->read_selected = 真;
  s->read_ready = 假;
  返回 s;
}

select_record *
fhandler_dev_dsp::select_write (select_stuff *stuff)
{
  如果 (!stuff->device_specific_dsp
      && (stuff->device_specific_dsp = 新建 select_dsp_info) == NULL)
    返回 NULL;
  select_record *s = stuff->start.next;
  s->startup = start_thread_dsp;
  s->peek = peek_dsp;
  s->verify = verify_ok;
  s->cleanup = dsp_cleanup;
  s->write_selected = 真;
  s->write_ready = 假;
  返回 s;
}

select_record *
fhandler_dev_dsp::select_except (select_stuff *stuff)
{
  如果 (!stuff->device_specific_dsp
      && (stuff->device_specific_dsp = 新建 select_dsp_info) == NULL)
    返回 NULL;
  select_record *s = stuff->start.next;
  s->startup = start_thread_dsp;
  s->peek = peek_dsp;
  s->verify = verify_ok;
  s->cleanup = dsp_cleanup;
  s->except_selected = 真;
  s->except_ready = 假;
  返回 s;
}
