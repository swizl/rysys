/* timer.cc: posix timers

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include "thread.h"
#include "cygtls.h"
#include "sigproc.h"
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#include "posix_timer.h"
#include <sys/param.h>

#define OVR_DISARMED		-1LL

timer_tracker NO_COPY itimer_tracker (CLOCK_REALTIME, NULL);

布尔类型
timer_tracker::cancel ()
{
  DWORD res;

  如果 (!cancel_evt)
    返回 假;
  SetEvent (cancel_evt);
  如果 (sync_thr)
    {
      ReleaseSRWLockExclusive (&srwlock);
      res = WaitForSingleObject (sync_thr, INFINITE);
      AcquireSRWLockExclusive (&srwlock);
      如果 (res != WAIT_OBJECT_0)
	debug_printf ("WFSO returned unexpected value %u, %E", res);
    }
  返回 真;
}

timer_tracker::timer_tracker (clockid_t c, 常量 sigevent *e)
: magic (TT_MAGIC), clock_id (c), timer (NULL), cancel_evt (NULL),
  sync_thr (NULL), interval (0), exp_ts (0), overrun_count_curr (0),
  overrun_count (OVR_DISARMED)
{
  srwlock = SRWLOCK_INIT;
  如果 (e != NULL)
    evp = *e;
  否则
    {
      evp.sigev_notify = SIGEV_SIGNAL;
      evp.sigev_signo = SIGALRM;
      evp.sigev_value.sival_ptr = 这个;
    }
}

timer_tracker::~timer_tracker ()
{
  AcquireSRWLockExclusive (&srwlock);
  cancel ();
  NtClose (cancel_evt);
  NtClose (sync_thr);
  NtClose (timer);
  magic = 0;
  ReleaseSRWLockExclusive (&srwlock);
}

/* Returns 0 if arming successful, -1 if a signal is already queued.
   If so, it also increments overrun_count.  Only call under lock! */
布尔类型
timer_tracker::arm_overrun_event (LONG64 exp_cnt)
{
  布尔类型 ret = (overrun_count != OVR_DISARMED);

  overrun_count += exp_cnt;
  返回 ret;
}

LONG
timer_tracker::disarm_overrun_event ()
{
  LONG ret = 0;

  AcquireSRWLockExclusive (&srwlock);
  如果 (overrun_count != OVR_DISARMED)
    {
      LONG64 ov_cnt;

      ov_cnt = overrun_count;
      如果 (ov_cnt > DELAYTIMER_MAX || ov_cnt < 0)
	overrun_count_curr = DELAYTIMER_MAX;
      否则
	overrun_count_curr = ov_cnt;
      ret = overrun_count_curr;
      overrun_count = OVR_DISARMED;
    }
  ReleaseSRWLockExclusive (&srwlock);
  返回 ret;
}

静态 空 *
notify_thread_wrapper (空 *arg)
{
  timer_tracker *tt = (timer_tracker *) arg;
  sigevent_t *evt = tt->sigevt ();
  空 * (*notify_func) (空 *) = (空 * (*) (空 *))
				   evt->sigev_notify_function;

  tt->disarm_overrun_event ();
  返回 notify_func (evt->sigev_value.sival_ptr);
}

DWORD
timer_tracker::thread_func ()
{
  HANDLE w4[2] = { timer, cancel_evt };

  debug_printf ("%p timer armed", 这个);
  当 (1)
    {
      开关 (WaitForMultipleObjects (2, w4, FALSE, INFINITE))
	{
	情况 WAIT_OBJECT_0:
	  debug_printf ("%p timer expired", 这个);
	  中断;
	情况 WAIT_OBJECT_0 + 1:
	  debug_printf ("%p timer disarmed, %E", 这个);
	  跳转 out;
	默认:
	  debug_printf ("%p wait failed, %E", 这个);
	  继续;
	}
      AcquireSRWLockExclusive (&srwlock);
      /* Make sure we haven't been abandoned and/or disarmed in the meantime */
      如果 (exp_ts == 0 && interval == 0)
	{
	  ReleaseSRWLockExclusive (&srwlock);
	  跳转 out;
	}
      LONG64 exp_cnt = 0;
      如果 (interval)
	{
	  /* Compute expiration count. */
	  LONG64 now = get_clock_now ();
	  LONG64 ts = get_exp_ts ();

	  /* Make concessions for unexact realtime clock */
	  如果 (ts > now)
	    ts = now - 1;
	  exp_cnt = (now - ts + interval - 1) / interval;
	  ts += interval * exp_cnt;
	  set_exp_ts (ts);
	  /* NtSetTimer allows periods of up to 24 days only.  If the time
	     is longer, we set the timer up as one-shot timer for each
	     interval.  Restart timer here with new due time. */
	  如果 (interval > INT_MAX * (NS100PERSEC / MSPERSEC))
	    {
	      BOOLEAN Resume = (clock_id == CLOCK_REALTIME_ALARM
				|| clock_id == CLOCK_BOOTTIME_ALARM);
	      LARGE_INTEGER DueTime = { QuadPart: -interval };

	      NtSetTimer (timer, &DueTime, NULL, NULL, Resume, 0, NULL);
	    }
	}
      开关 (evp.sigev_notify)
	{
	情况 SIGEV_SIGNAL:
	  {
	    如果 (arm_overrun_event (exp_cnt))
	      {
		debug_printf ("%p timer signal already queued", 这个);
		中断;
	      }
	    siginfo_t si = {0};
	    si.si_signo = evp.sigev_signo;
	    si.si_code = SI_TIMER;
	    si.si_tid = (timer_t) 这个;
	    si.si_sigval.sival_ptr = evp.sigev_value.sival_ptr;
	    debug_printf ("%p sending signal %d", 这个, evp.sigev_signo);
	    sig_send (myself_nowait, si);
	    中断;
	  }
	情况 SIGEV_THREAD:
	  {
	    如果 (arm_overrun_event (exp_cnt))
	      {
		debug_printf ("%p timer thread already queued", 这个);
		中断;
	      }
	    pthread_t notify_thread;
	    debug_printf ("%p starting thread", 这个);
	    pthread_attr_t *attr;
	    pthread_attr_t default_attr;
	    如果 (evp.sigev_notify_attributes)
	      attr = evp.sigev_notify_attributes;
	    否则
	      {
		pthread_attr_init(attr = &default_attr);
		pthread_attr_setdetachstate (attr, PTHREAD_CREATE_DETACHED);
	      }
	    整数 rc = pthread_create (&notify_thread, attr,
				     notify_thread_wrapper, 这个);
	    如果 (rc)
	      {
		debug_printf ("thread creation failed, %E");
		返回 0;
	      }
	    中断;
	  }
	}
      /* one-shot timer? */
      如果 (!interval)
	{
	  memset (&time_spec, 0, 大小 time_spec);
	  exp_ts = 0;
	  overrun_count = OVR_DISARMED;
	  ReleaseSRWLockExclusive (&srwlock);
	  跳转 out;
	}
      ReleaseSRWLockExclusive (&srwlock);
      debug_printf ("looping");
    }

out:
  _my_tls._ctinfo->auto_release ();     /* automatically return the cygthread to the cygthread pool */
  返回 0;
}

静态 DWORD
timer_thread (VOID *x)
{
  timer_tracker *tt = ((timer_tracker *) x);
  返回 tt->thread_func ();
}

整数
timer_tracker::gettime (itimerspec *curr_value, 布尔类型 lock)
{
  如果 (lock)
    {
      AcquireSRWLockExclusive (&srwlock);
      如果 (!is_timer_tracker ())
	{
	  ReleaseSRWLockExclusive (&srwlock);
	  返回 -EINVAL;
	}
    }
  如果 (!time_spec.it_value.tv_sec && !time_spec.it_value.tv_nsec)
    memset (curr_value, 0, 大小 (*curr_value));
  否则
    {
      LONG64 next_relative_exp = get_exp_ts () - get_clock_now ();
      curr_value->it_value.tv_sec = next_relative_exp / NS100PERSEC;
      next_relative_exp -= curr_value->it_value.tv_sec * NS100PERSEC;
      curr_value->it_value.tv_nsec = next_relative_exp
				     * (NSPERSEC / NS100PERSEC);
      curr_value->it_interval = time_spec.it_interval;
    }
  如果 (lock)
    ReleaseSRWLockExclusive (&srwlock);
  返回 0;
}

整数
timer_tracker::settime (整数 flags, 常量 itimerspec *new_value,
			itimerspec *old_value)
{
  整数 ret = -1;

  __try
    {
      如果 (!new_value || !valid_timespec (new_value->it_value)
	  || !valid_timespec (new_value->it_interval))
	{
	  ret = -EINVAL;
	  __leave;
	}

      AcquireSRWLockExclusive (&srwlock);
      如果 (!is_timer_tracker ())
	{
	  ReleaseSRWLockExclusive (&srwlock);
	  ret = -EINVAL;
	  __leave;
	}

      如果 (old_value)
	gettime (old_value, 假);

      cancel ();
      如果 (!new_value->it_value.tv_sec && !new_value->it_value.tv_nsec)
	{
	  memset (&time_spec, 0, 大小 time_spec);
	  interval = 0;
	  exp_ts = 0;
	}
      否则
	{
	  LONG64 ts;
	  LARGE_INTEGER DueTime;
	  BOOLEAN Resume;
	  LONG Period;
	  NTSTATUS status;

	  如果 (!timer)
	    {
	      OBJECT_ATTRIBUTES attr;

	      InitializeObjectAttributes (&attr, NULL, 0, NULL, NULL);
	      status = NtCreateEvent (&cancel_evt, EVENT_ALL_ACCESS, &attr,
				      NotificationEvent, FALSE);
	      如果 (!NT_SUCCESS (status))
		{
		  ret = -geterrno_from_nt_status (status);
		  __leave;
		}
	      status = NtCreateEvent (&sync_thr, EVENT_ALL_ACCESS, &attr,
				      NotificationEvent, FALSE);
	      如果 (!NT_SUCCESS (status))
		{
		  NtClose (cancel_evt);
		  cancel_evt = NULL;
		  ret = -geterrno_from_nt_status (status);
		  __leave;
		}
	      status = NtCreateTimer (&timer, TIMER_ALL_ACCESS, &attr,
				      SynchronizationTimer);
	      如果 (!NT_SUCCESS (status))
		{
		  NtClose (cancel_evt);
		  NtClose (sync_thr);
		  cancel_evt = sync_thr = NULL;
		  ret = -geterrno_from_nt_status (status);
		  __leave;
		}
	    }
	  ResetEvent (cancel_evt);
	  ResetEvent (sync_thr);
	  NtCancelTimer (timer, NULL);
	  /* Convert incoming itimerspec into 100ns interval and timestamp */
	  interval = new_value->it_interval.tv_sec * NS100PERSEC
		      + (new_value->it_interval.tv_nsec
			 + (NSPERSEC / NS100PERSEC) - 1)
			/ (NSPERSEC / NS100PERSEC);
	  ts = new_value->it_value.tv_sec * NS100PERSEC
	       + (new_value->it_value.tv_nsec + (NSPERSEC / NS100PERSEC) - 1)
		 / (NSPERSEC / NS100PERSEC);
	  如果 (flags & TIMER_ABSTIME)
	    {
	      如果 (clock_id == CLOCK_REALTIME_COARSE
		  || clock_id == CLOCK_REALTIME
		  || clock_id == CLOCK_REALTIME_ALARM)
		DueTime.QuadPart = ts + FACTOR;
	      否则 /* non-REALTIME clocks require relative DueTime. */
		{
		  DueTime.QuadPart = get_clock_now () - ts;
		  /* If the timestamp was earlier than now, compute number
		     of expirations and offset DueTime to expire immediately. */
		  如果 (DueTime.QuadPart >= 0)
		    DueTime.QuadPart = -1LL;
		}
	    }
	  否则
	    {
	      /* Keep relative timestamps relative for the timer, but store the
		 expiry timestamp absolute for the timer thread. */
	      DueTime.QuadPart = -ts;
	      ts += get_clock_now ();
	    }
	  set_exp_ts (ts);
	  time_spec = *new_value;
	  overrun_count_curr = 0;
	  overrun_count = OVR_DISARMED;
	  /* Note: Advanced Power Settings -> Sleep -> Allow Wake Timers
		   since W10 1709 */
	  Resume = (clock_id == CLOCK_REALTIME_ALARM
		    || clock_id == CLOCK_BOOTTIME_ALARM);
	  如果 (interval > INT_MAX * (NS100PERSEC / MSPERSEC))
	    Period = 0;
	  否则
	    Period = (interval + (NS100PERSEC / MSPERSEC) - 1)
		     / (NS100PERSEC / MSPERSEC);
	  status = NtSetTimer (timer, &DueTime, NULL, NULL, Resume, Period,
			       NULL);
	  如果 (!NT_SUCCESS (status))
	    {
	      memset (&time_spec, 0, 大小 time_spec);
	      interval = 0;
	      exp_ts = 0;
	      ret = -geterrno_from_nt_status (status);
	      __leave;
	    }
	  新建 cygthread (timer_thread, 这个, "itimer", sync_thr);
	}
      ReleaseSRWLockExclusive (&srwlock);
      ret = 0;
    }
  __except (EFAULT) {}
  __endtry
  返回 ret;
}

/* The timers are stored on the system heap in order to avoid accidental
   leaking of timer ids into the child process. */
#define cnew(name, ...) \
  ({ \
    void *ptr = (void *) HeapAlloc (GetProcessHeap (), 0, sizeof (name)); \
    ptr ? new (ptr) name (__VA_ARGS__) : NULL; \
  })

外部 "C" 整数
timer_create (clockid_t clock_id, 结构体 sigevent *__restrict evp,
	      timer_t *__restrict timerid)
{
  整数 ret = -1;

  __try
    {
      如果 (CLOCKID_IS_PROCESS (clock_id) || CLOCKID_IS_THREAD (clock_id))
	{
	  set_errno (ENOTSUP);
	  __leave;
	}

      如果 (clock_id >= MAX_CLOCKS)
	{
	  set_errno (EINVAL);
	  __leave;
	}

      *timerid = (timer_t) cnew (timer_tracker, clock_id, evp);
      如果 (!*timerid)
	__seterrno ();
      否则
	ret = 0;
    }
  __except (EFAULT) {}
  __endtry
  返回 ret;
}

外部 "C" 整数
timer_gettime (timer_t timerid, 结构体 itimerspec *ovalue)
{
  整数 ret = -1;

  __try
    {
      timer_tracker *tt = (timer_tracker *) timerid;
      如果 (!tt->is_timer_tracker ())
	{
	  set_errno (EINVAL);
	  __leave;
	}

      ret = tt->gettime (ovalue, 真);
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

外部 "C" 整数
timer_settime (timer_t timerid, 整数 flags,
	       常量 结构体 itimerspec *__restrict value,
	       结构体 itimerspec *__restrict ovalue)
{
  整数 ret = -1;

  __try
    {
      timer_tracker *tt = (timer_tracker *) timerid;
      如果 (!tt->is_timer_tracker ())
	{
	  set_errno (EINVAL);
	  __leave;
	}
      ret = tt->settime (flags, value, ovalue);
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

外部 "C" 整数
timer_getoverrun (timer_t timerid)
{
  整数 ret = -1;

  __try
    {
      timer_tracker *tt = (timer_tracker *) timerid;
      如果 (!tt->is_timer_tracker ())
	{
	  set_errno (EINVAL);
	  __leave;
	}
      LONG64 ov_cnt = tt->getoverrun ();
      如果 (ov_cnt > DELAYTIMER_MAX || ov_cnt < 0)
	ret = DELAYTIMER_MAX;
      否则
	ret = ov_cnt;
    }
  __except (EFAULT) {}
  __endtry
  返回 ret;
}

外部 "C" 整数
timer_delete (timer_t timerid)
{
  整数 ret = -1;

  __try
    {
      timer_tracker *in_tt = (timer_tracker *) timerid;
      如果 (!in_tt->is_timer_tracker () || in_tt == &itimer_tracker)
	{
	  set_errno (EINVAL);
	  __leave;
	}
      删除 in_tt;
      ret = 0;
    }
  __except (EFAULT) {}
  __endtry
  返回 ret;
}

外部 "C" 整数
setitimer (整数 which, 常量 结构体 itimerval *__restrict value,
	   结构体 itimerval *__restrict ovalue)
{
  整数 ret;
  如果 (which != ITIMER_REAL)
    {
      set_errno (EINVAL);
      ret = -1;
    }
  否则
    {
      结构体 itimerspec spec_value, spec_ovalue;
      spec_value.it_interval.tv_sec = value->it_interval.tv_sec;
      spec_value.it_interval.tv_nsec = value->it_interval.tv_usec * 1000;
      spec_value.it_value.tv_sec = value->it_value.tv_sec;
      spec_value.it_value.tv_nsec = value->it_value.tv_usec * 1000;
      ret = timer_settime ((timer_t) &itimer_tracker, 0,
			   &spec_value, &spec_ovalue);
      如果 (ret)
	ret = -1;
      否则 如果 (ovalue)
	{
	  ovalue->it_interval.tv_sec = spec_ovalue.it_interval.tv_sec;
	  ovalue->it_interval.tv_usec = spec_ovalue.it_interval.tv_nsec / 1000;
	  ovalue->it_value.tv_sec = spec_ovalue.it_value.tv_sec;
	  ovalue->it_value.tv_usec = spec_ovalue.it_value.tv_nsec / 1000;
	}
    }
  syscall_printf ("%R = setitimer()", ret);
  返回 ret;
}


外部 "C" 整数
getitimer (整数 which, 结构体 itimerval *ovalue)
{
  整数 ret = -1;

  如果 (which != ITIMER_REAL)
    set_errno (EINVAL);
  否则
    {
      __try
	{
	  结构体 itimerspec spec_ovalue;
	  ret = timer_gettime ((timer_t) &itimer_tracker, &spec_ovalue);
	  如果 (!ret)
	    {
	      ovalue->it_interval.tv_sec = spec_ovalue.it_interval.tv_sec;
	      ovalue->it_interval.tv_usec = spec_ovalue.it_interval.tv_nsec / 1000;
	      ovalue->it_value.tv_sec = spec_ovalue.it_value.tv_sec;
	      ovalue->it_value.tv_usec = spec_ovalue.it_value.tv_nsec / 1000;
	    }
	}
      __except (EFAULT) {}
      __endtry
    }
  syscall_printf ("%R = getitimer()", ret);
  返回 ret;
}

/* FIXME: POSIX - alarm survives exec */
外部 "C" 无符号 整数
alarm (无符号 整数 seconds)
{
 结构体 itimerspec newt = {}, oldt;
 /* alarm cannot fail, but only needs not be
    correct for arguments < 64k. Truncate */
 如果 (seconds > (CLOCK_DELAY_MAX / 1000 - 1))
   seconds = (CLOCK_DELAY_MAX / 1000 - 1);
 newt.it_value.tv_sec = seconds;
 timer_settime ((timer_t) &itimer_tracker, 0, &newt, &oldt);
 整数 ret = oldt.it_value.tv_sec + (oldt.it_value.tv_nsec > 0);
 syscall_printf ("%d = alarm(%u)", ret, seconds);
 返回 ret;
}

外部 "C" useconds_t
ualarm (useconds_t value, useconds_t interval)
{
 结构体 itimerspec timer = {}, otimer;
 /* ualarm cannot fail.
    Interpret negative arguments as zero */
 如果 (value > 0)
   {
     timer.it_value.tv_sec = value / USPERSEC;
     timer.it_value.tv_nsec = (value % USPERSEC) * (NSPERSEC/USPERSEC);
   }
 如果 (interval > 0)
   {
     timer.it_interval.tv_sec = interval / USPERSEC;
     timer.it_interval.tv_nsec = (interval % USPERSEC) * (NSPERSEC/USPERSEC);
   }
 timer_settime ((timer_t) &itimer_tracker, 0, &timer, &otimer);
 useconds_t ret = otimer.it_value.tv_sec * USPERSEC
		  + (otimer.it_value.tv_nsec + (NSPERSEC/USPERSEC) - 1)
		    / (NSPERSEC/USPERSEC);
 syscall_printf ("%d = ualarm(%ld , %ld)", ret, value, interval);
 返回 ret;
}
