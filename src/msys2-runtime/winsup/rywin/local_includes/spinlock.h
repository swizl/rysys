/* spinlock.h: Header file for cygwin time-sensitive synchronization primitive.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef _SPINLOCK_H
#define _SPINLOCK_H

#include "ntdll.h"

#define SPINLOCK_WAIT (15000LL * 10000LL)

类 spinlock
{
  LONG *locker;
  LONG val;
  LONG setto;
  空 done (LONG what)
  {
    如果 (locker)
      {
	InterlockedExchange (locker, what);
	locker = NULL;
      }
  }
  长整型 长整型 time ()
  {
    LARGE_INTEGER t;
    如果 (NtQuerySystemTime (&t) == STATUS_SUCCESS)
      返回 t.QuadPart;
    返回 0LL;
  }
公开:
  spinlock (LONG& locktest, LONG wanted_val = 1, LONGLONG timeout = SPINLOCK_WAIT):
    locker (&locktest), setto (wanted_val)
  {
    /* Quick test to see if we're already initialized */
    如果 ((val = locktest) == wanted_val)
      locker = NULL;
    /* Slightly less quick test to see if we are the first cygwin process */
    否则 如果 ((val = InterlockedExchange (locker, -1)) == 0)
      /* We're armed and dangerous */;
    否则 如果 (val == wanted_val)
      done (val);	/* This was initialized while we weren't looking */
    否则
      {
	长整型 长整型 then = time ();
	/* Loop waiting for some other process to set locktest to something
	   other than -1, indicating that initialization has finished.  Or,
	   wait a default of 15 seconds for that to happen and, if it doesn't
	   just grab the lock ourselves. */
	当 ((val = InterlockedExchange (locker, -1)) == -1
	       && (time () - then) < timeout)
	  yield ();
	/* Reset the lock back to wanted_value under the assumption that is
	   what caused the above loop to kick out.  */
	如果 (val == -1)
	  val = 0;	/* Timed out.  We'll initialize things ourselves. */
	否则
	  done (val);	/* Put back whatever was there before, assuming that
			   it is actually wanted_val. */
      }
  }
  ~spinlock () {done (setto);}
  运算符 ULONG () 常量 {返回 (ULONG) val;}
  /* FIXME: This should be handled in a more general fashion, probably by
     establishing a linked list of spinlocks which are freed on process exit. */
  空 multiple_cygwin_problem (常量 字符 *w, 无符号 m, 无符号 v)
  {
    done (val);
    ::multiple_cygwin_problem (w, m, v);
  }
};

#endif /*_SPINLOCK_H*/
