/* sync.cc: Synchronization functions for cygwin.

   This file implements the methods for controlling the "muto" class
   which is intended to operate similarly to a mutex but attempts to
   avoid making expensive calls to the kernel.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include "miscfuncs.h"
#include "sync.h"
#include "thread.h"
#include "cygtls.h"

#undef WaitForSingleObject

muto NO_COPY lock_process::locker;

空
muto::grab ()
{
  tls = &_my_tls;
}

/* Constructor */
muto *
muto::init (常量 字符 *s)
{
  字符 *already_exists = (字符 *) InterlockedExchangePointer ((PVOID *) &name,
							      (PVOID) s);
  如果 (already_exists)
    当 (!bruteforce)
      yield ();
  否则
    {
      waiters = -1;
      /* Create event which is used in the fallback case when blocking is necessary */
      bruteforce = CreateEvent (&sec_none_nih, FALSE, FALSE, NULL);
      如果 (!bruteforce)
	  api_fatal ("couldn't allocate muto '%s', %E", s);
    }

  返回 这个;
}

#if 0 /* FIXME: Do we need this? mutos aren't destroyed until process exit */
/* Destructor (racy?) */
muto::~muto ()
{
  当 (visits)
    release ();

  HANDLE h = bruteforce;
  bruteforce = NULL;
  /* Just need to close the event handle */
  如果 (h)
    CloseHandle (h);
}
#endif

/* Acquire the lock.  Argument is the number of milliseconds to wait for
   the lock.  Multiple visits from the same thread are allowed and should
   be handled correctly.

   Note: The goal here is to minimize, as much as possible, calls to the
   OS.  Hence the use of InterlockedIncrement, etc., rather than (much) more
   expensive OS mutexes.  */
整数
muto::acquire (DWORD ms)
{
  空 *this_tls = &_my_tls;

  如果 (tls != this_tls)
    {
      /* Increment the waiters part of the class.  Need to do this first to
	 avoid potential races. */
      LONG was_waiting = ms ? InterlockedIncrement (&waiters) : 0;

      当 (was_waiting || InterlockedExchange (&sync, 1) != 0)
	开关 (WaitForSingleObject (bruteforce, ms))
	    {
	    情况 WAIT_OBJECT_0:
	      was_waiting = 0;
	      中断;
	    默认:
	      返回 0;	/* failed. */
	    }

      /* Have to do it this way to avoid a race */
      如果 (!ms)
	InterlockedIncrement (&waiters);

      tls = this_tls;	/* register this thread. */
    }

  返回 ++visits;	/* Increment visit count. */
}

布尔类型
muto::acquired ()
{
  返回 tls == &_my_tls;
}

/* Return the muto lock.  Needs to be called once per every acquire. */
整数
muto::release (_cygtls *this_tls)
{
  如果 (tls != this_tls || !visits)
    {
      SetLastError (ERROR_NOT_OWNER);	/* Didn't have the lock. */
      返回 0;	/* failed. */
    }

  /* FIXME: Need to check that other thread has not exited, too. */
  如果 (!--visits)
    {
      tls = 0;		/* We were the last unlocker. */
      InterlockedExchange (&sync, 0); /* Reset trigger. */
      /* This thread had incremented waiters but had never decremented it.
	 Decrement it now.  If it is >= 0 then there are possibly other
	 threads waiting for the lock, so trigger bruteforce.  */
      如果 (InterlockedDecrement (&waiters) >= 0)
	SetEvent (bruteforce); /* Wake up one of the waiting threads */
      否则 如果 (*name == '!')
	{
	  CloseHandle (bruteforce);	/* If *name == '!' and there are no
					   other waiters, then this is the
					   last time this muto will ever be
					   used, so close the handle. */
#ifdef DEBUGGING
	  bruteforce = NULL;
#endif
	}
    }

  返回 1;	/* success. */
}
