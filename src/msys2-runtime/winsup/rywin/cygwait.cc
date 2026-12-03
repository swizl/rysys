/* cygwait.h

   This file is part of Cygwin.

   This software is a copyrighted work licensed under the terms of the
   Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
   details.  */

#include "winsup.h"
#include "sigproc.h"
#include "cygwait.h"
#include "ntdll.h"

#define is_cw_cancel		(mask & cw_cancel)
#define is_cw_cancel_self	(mask & cw_cancel_self)
#define is_cw_sig		(mask & cw_sig)
#define is_cw_sig_eintr		(mask & cw_sig_eintr)
#define is_cw_sig_cont		(mask & cw_sig_cont)
#define is_cw_sig_restart	(mask & cw_sig_restart)

#define is_cw_sig_handle	(mask & (cw_sig | cw_sig_eintr \
					 | cw_sig_cont | cw_sig_restart))

LARGE_INTEGER cw_nowait_storage;

DWORD
cygwait (HANDLE object, PLARGE_INTEGER timeout, 无符号 mask)
{
  DWORD res;
  DWORD num = 0;
  HANDLE wait_objects[4];
  pthread_t thread = pthread::self ();

  /* Do not change the wait order.
     The object must have higher priority than the cancel event,
     because WaitForMultipleObjects will return the smallest index
     if both objects are signaled. */
  如果 (object)
    wait_objects[num++] = object;

  wait_signal_arrived thread_waiting (is_cw_sig_handle, wait_objects[num]);
  debug_only_printf ("object %p, thread waiting %d, signal_arrived %p",
		     object, (整数) thread_waiting, _my_tls.signal_arrived);
  DWORD sig_n;
  如果 (!thread_waiting)
    sig_n = WAIT_TIMEOUT + 1;
  否则
    sig_n = WAIT_OBJECT_0 + num++;

  DWORD cancel_n;
  如果 (!is_cw_cancel || !pthread::is_good_object (&thread) ||
      thread->cancelstate == PTHREAD_CANCEL_DISABLE)
    cancel_n = WAIT_TIMEOUT + 1;
  否则
    {
      cancel_n = WAIT_OBJECT_0 + num++;
      wait_objects[cancel_n] = thread->cancel_event;
    }

  DWORD timeout_n;
  HANDLE local_timer = NULL;
  HANDLE &wait_timer =
    _my_tls.locals.cw_timer_inuse ? local_timer : _my_tls.locals.cw_timer;
  如果 (!timeout)
    timeout_n = WAIT_TIMEOUT + 1;
  否则
    {
      如果 (!_my_tls.locals.cw_timer_inuse)
	_my_tls.locals.cw_timer_inuse = 真;
      timeout_n = WAIT_OBJECT_0 + num++;
      如果 (!wait_timer)
	NtCreateTimer (&wait_timer, TIMER_ALL_ACCESS, NULL, NotificationTimer);
      NtSetTimer (wait_timer, timeout, NULL, NULL, FALSE, 0, NULL);
      wait_objects[timeout_n] = wait_timer;
    }

  当 (1)
    {
      res = WaitForMultipleObjects (num, wait_objects, FALSE, INFINITE);
      debug_only_printf ("res %d", res);
      如果 (res == cancel_n)
	res = WAIT_CANCELED;
      否则 如果 (res == timeout_n)
	res = WAIT_TIMEOUT;
      否则 如果 (res != sig_n)
	/* all set */;
      否则
	{
	  整数 sig = _my_tls.current_sig;
	  如果 (is_cw_sig_cont && sig == SIGCONT)
	    _my_tls.current_sig = 0;
	  如果 (!sig)
	    继续;
	  如果 (is_cw_sig_eintr || (is_cw_sig_cont && sig == SIGCONT))
	    ;
	  否则 如果 (_my_tls.call_signal_handler () || is_cw_sig_restart)
	    继续;
	  res = WAIT_SIGNALED;	/* caller will deal with signals */
	}
      中断;
    }

  如果 (timeout)
    {
      TIMER_BASIC_INFORMATION tbi;

      NtQueryTimer (wait_timer, TimerBasicInformation, &tbi,
		    大小 tbi, NULL);
      /* if timer expired, TimeRemaining is negative and represents the
	  system uptime when signalled */
      如果 (timeout->QuadPart < 0LL) {
	timeout->QuadPart = tbi.SignalState || tbi.TimeRemaining.QuadPart < 0LL
                            ? 0LL : tbi.TimeRemaining.QuadPart;
      }
      NtCancelTimer (wait_timer, NULL);
      如果 (local_timer)
	NtClose(local_timer);
      否则
	_my_tls.locals.cw_timer_inuse = 假;
    }

  如果 (res == WAIT_CANCELED && is_cw_cancel_self)
    pthread::static_cancel_self ();

  返回 res;
}
