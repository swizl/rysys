/* timerfd.cc: timerfd helper classes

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
#include "cygerrno.h"
#include <sys/timerfd.h>
#include "timerfd.h"

#define TFD_CANCEL_FLAGS (TFD_TIMER_ABSTIME | TFD_TIMER_CANCEL_ON_SET)

/* Unfortunately MsgWaitForMultipleObjectsEx does not receive WM_TIMECHANGED
   messages without a window defined in this process.  Create a hidden window
   for that purpose. */

空
timerfd_tracker::create_timechange_window ()
{
  WNDCLASSW wclass = { 0 };
  WCHAR cname[NAME_MAX];

  __small_swprintf (cname, L"Cygwin.timerfd.%p", 这个);
  wclass.lpfnWndProc = DefWindowProcW;
  wclass.hInstance = user_data->hmodule;
  wclass.lpszClassName = cname;
  /* This sleep is required on Windows 10 64 bit only, and only when running
     under strace.  One of the child processes inheriting the timerfd
     descriptor will get a STATUS_FLOAT_INEXACT_RESULT exception inside of
     msvcrt.dll.  While this is completely crazy in itself, it's apparently
     some timing problem.  It occurs in 4 out of 5 runs under strace only.
     The sleep is required before calling RegisterClassW.  Moving it before
     CreateWindowExW does not work.  What the heck? */
  如果 (being_debugged ())
    Sleep (1L);
  atom = RegisterClassW (&wclass);
  如果 (!atom)
    debug_printf ("RegisterClass %E");
  否则
    {
      window = CreateWindowExW (0, cname, cname, WS_POPUP, 0, 0, 0, 0,
				NULL, NULL, user_data->hmodule, NULL);
      如果 (!window)
	debug_printf ("CreateWindowEx %E");
    }
}

空
timerfd_tracker::delete_timechange_window ()
{
  如果 (window)
    DestroyWindow (window);
  如果 (atom)
    UnregisterClassW ((LPWSTR) (uintptr_t) atom, user_data->hmodule);
}

空
timerfd_tracker::handle_timechange_window ()
{
  MSG msg;

  当 (PeekMessageW (&msg, NULL, 0, 0, PM_REMOVE | PM_QS_POSTMESSAGE)
	 && msg.message != WM_QUIT)
    {
      DispatchMessageW (&msg);
      如果 (msg.message == WM_TIMECHANGE
	  && get_clockid () == CLOCK_REALTIME
	  && (get_flags () & TFD_CANCEL_FLAGS) == TFD_CANCEL_FLAGS
	  && enter_critical_section ())
	{
	  /* make sure to handle each WM_TIMECHANGE only once! */
	  如果 (msg.time != tc_time ())
	    {
	      set_expiration_count (-1LL);
	      disarm_timer ();
	      timer_expired ();
	      set_tc_time (msg.time);
	    }
	  leave_critical_section ();
	}
    }
}

/* Like enter_critical_section, but returns -1 on a cancel event. */
整数
timerfd_tracker::enter_critical_section_cancelable ()
{
  HANDLE w[2] = { cancel_evt, _access_mtx };
  DWORD waitret = WaitForMultipleObjects (2, w, FALSE, INFINITE);

  开关 (waitret)
    {
    情况 WAIT_OBJECT_0:
      返回 -1;
    情况 WAIT_OBJECT_0 + 1:
    情况 WAIT_ABANDONED_0 + 1:
      返回 1;
    默认:
      返回 0;
    }
}

DWORD
timerfd_tracker::thread_func ()
{
  /* Outer loop: Is the timer armed?  If not, wait for it. */
  HANDLE armed[2] = { arm_evt (),
		      cancel_evt };

  create_timechange_window ();
  当 (1)
    {
      开关 (MsgWaitForMultipleObjectsEx (2, armed, INFINITE, QS_POSTMESSAGE,
					   MWMO_INPUTAVAILABLE))
	{
	情况 WAIT_OBJECT_0:
	  中断;
	情况 WAIT_OBJECT_0 + 1:
	  跳转 canceled;
	情况 WAIT_OBJECT_0 + 2:
	  handle_timechange_window ();
	  继续;
	默认:
	  继续;
	}

      /* Inner loop: Timer expired?  If not, wait for it. */
      HANDLE expired[3] = { timer (),
			    disarm_evt (),
			    cancel_evt };

      当 (1)
	{
	  开关 (MsgWaitForMultipleObjectsEx (3, expired, INFINITE,
					       QS_POSTMESSAGE,
					       MWMO_INPUTAVAILABLE))
	    {
	    情况 WAIT_OBJECT_0:
	      中断;
	    情况 WAIT_OBJECT_0 + 1:
	      跳转 disarmed;
	    情况 WAIT_OBJECT_0 + 2:
	      跳转 canceled;
	    情况 WAIT_OBJECT_0 + 3:
	      handle_timechange_window ();
	      继续;
	    默认:
	      继续;
	    }

	  整数 ec = enter_critical_section_cancelable ();
	  如果 (ec < 0)
	    跳转 canceled;
	  否则 如果 (!ec)
	    继续;
	  /* Make sure we haven't been abandoned and/or disarmed
	     in the meantime */
	  如果 (expiration_count () == -1LL
	      || IsEventSignalled (disarm_evt ()))
	    {
	      leave_critical_section ();
	      跳转 disarmed;
	    }
	  /* One-shot timer? */
	  如果 (!get_interval ())
	    {
	      /* Set expiration count, disarm timer */
	      increment_expiration_count (1);
	      disarm_timer ();
	    }
	  否则
	    {
	      /* Compute expiration count. */
	      LONG64 now = get_clock_now ();
	      LONG64 ts = get_exp_ts ();
	      LONG64 exp_cnt;

	      /* Make concessions for unexact realtime clock */
	      如果 (ts > now)
		ts = now - 1;
	      exp_cnt = (now - ts + get_interval () - 1) / get_interval ();
	      increment_expiration_count (exp_cnt);
	      ts += get_interval () * exp_cnt;
	      /* Set exp_ts to current timestamp.  Make sure exp_ts ends up
		 bigger than "now" and fix expiration count as required */
	      当 (ts <= (now = get_clock_now ()))
		{
		  exp_cnt = (now - ts + get_interval () - 1) / get_interval ();
		  increment_expiration_count (exp_cnt);
		  ts += get_interval () * exp_cnt;
		}
	      set_exp_ts (ts);
	      /* NtSetTimer allows periods of up to 24 days only.  If the time
		 is longer, we set the timer up as one-shot timer for each
		 interval.  Restart timer here with new due time. */
	      如果 (get_interval () > INT_MAX * (NS100PERSEC / MSPERSEC))
		{
		  BOOLEAN Resume = (get_clockid () == CLOCK_REALTIME_ALARM
				    || get_clockid () == CLOCK_BOOTTIME_ALARM);
		  LARGE_INTEGER DueTime = { QuadPart: -get_interval () };

		  NtSetTimer (timer (), &DueTime, NULL, NULL, Resume, 0, NULL);
		}
	    }
	  /* Arm the expiry object */
	  timer_expired ();
	  leave_critical_section ();
	}
disarmed:
      ;
    }

canceled:
  delete_timechange_window ();
  /* automatically return the cygthread to the cygthread pool */
  _my_tls._ctinfo->auto_release ();
  返回 0;
}

静态 DWORD
timerfd_thread (VOID *arg)
{
  timerfd_tracker *tt = ((timerfd_tracker *) arg);
  返回 tt->thread_func ();
}

整数
timerfd_tracker::create (clockid_t clock_id)
{
  整数 ret;
  NTSTATUS status;
  OBJECT_ATTRIBUTES attr;

  常量 ACCESS_MASK access = STANDARD_RIGHTS_REQUIRED
			     | SECTION_MAP_READ | SECTION_MAP_WRITE;
  SIZE_T vsize = wincap.page_size ();
  LARGE_INTEGER sectionsize = { QuadPart: (LONGLONG) wincap.page_size () };

  /* Valid clock? */
  如果 (!get_clock (clock_id))
    {
      ret = -EINVAL;
      跳转 err;
    }

  /* Create shared objects */
  InitializeObjectAttributes (&attr, NULL, OBJ_INHERIT, NULL, NULL);
  /* Create shared section */
  status = NtCreateSection (&tfd_shared_hdl, access, &attr, &sectionsize,
			    PAGE_READWRITE, SEC_COMMIT, NULL);
  如果 (!NT_SUCCESS (status))
    {
      ret = -geterrno_from_nt_status (status);
      跳转 err;
    }
  /* Create access mutex */
  status = NtCreateMutant (&_access_mtx, MUTEX_ALL_ACCESS, &attr, FALSE);
  如果 (!NT_SUCCESS (status))
    {
      ret = -geterrno_from_nt_status (status);
      跳转 err_close_tfd_shared_hdl;
    }
  /* Create "timer is armed" event, set to "Unsignaled" at creation time */
  status = NtCreateEvent (&_arm_evt, EVENT_ALL_ACCESS, &attr,
			  NotificationEvent, FALSE);
  如果 (!NT_SUCCESS (status))
    {
      ret = -geterrno_from_nt_status (status);
      跳转 err_close_access_mtx;
    }
  /* Create "timer is disarmed" event, set to "Signaled" at creation time */
  status = NtCreateEvent (&_disarm_evt, EVENT_ALL_ACCESS, &attr,
			  NotificationEvent, TRUE);
  如果 (!NT_SUCCESS (status))
    {
      ret = -geterrno_from_nt_status (status);
      跳转 err_close_arm_evt;
    }
  /* Create timer */
  status = NtCreateTimer (&_timer, TIMER_ALL_ACCESS, &attr,
			  SynchronizationTimer);
  如果 (!NT_SUCCESS (status))
    {
      ret = -geterrno_from_nt_status (status);
      跳转 err_close_disarm_evt;
    }
  /* Create "timer expired" semaphore */
  status = NtCreateEvent (&_expired_evt, EVENT_ALL_ACCESS, &attr,
			  NotificationEvent, FALSE);
  如果 (!NT_SUCCESS (status))
    {
      ret = -geterrno_from_nt_status (status);
      跳转 err_close_timer;
    }
  /* Create process-local cancel event for this processes timer thread
     (has to be recreated after fork/exec)*/
  InitializeObjectAttributes (&attr, NULL, 0, NULL, NULL);
  status = NtCreateEvent (&cancel_evt, EVENT_ALL_ACCESS, &attr,
			  NotificationEvent, FALSE);
  如果 (!NT_SUCCESS (status))
    {
      ret = -geterrno_from_nt_status (status);
      跳转 err_close_expired_evt;
    }
  /* Create sync event for this processes timer thread */
  status = NtCreateEvent (&sync_thr, EVENT_ALL_ACCESS, &attr,
			  NotificationEvent, FALSE);
  如果 (!NT_SUCCESS (status))
    {
      ret = -geterrno_from_nt_status (status);
      跳转 err_close_cancel_evt;
    }
  /* Create section mapping (has to be recreated after fork/exec) */
  tfd_shared = NULL;
  status = NtMapViewOfSection (tfd_shared_hdl, NtCurrentProcess (),
			       (空 **) &tfd_shared, 0, vsize, NULL,
			       &vsize, ViewShare, 0, PAGE_READWRITE);
  如果 (!NT_SUCCESS (status))
    {
      ret = -geterrno_from_nt_status (status);
      跳转 err_close_sync_thr;
    }
  /* Initialize clock id */
  set_clockid (clock_id);
  /* Set our winpid for fixup_after_fork_exec */
  winpid = GetCurrentProcessId ();
  /* Start timerfd thread */
  新建 cygthread (timerfd_thread, 这个, "timerfd", sync_thr);
  返回 0;

err_close_sync_thr:
  NtClose (sync_thr);
err_close_cancel_evt:
  NtClose (cancel_evt);
err_close_expired_evt:
  NtClose (_expired_evt);
err_close_timer:
  NtClose (_timer);
err_close_disarm_evt:
  NtClose (_disarm_evt);
err_close_arm_evt:
  NtClose (_arm_evt);
err_close_access_mtx:
  NtClose (_access_mtx);
err_close_tfd_shared_hdl:
  NtClose (tfd_shared_hdl);
err:
  返回 ret;
}

/* Return true if this was the last instance of a timerfd, process-wide,
   false otherwise.  Basically this is a destructor, but one which may
   notify the caller NOT to deleted the object. */
布尔类型
timerfd_tracker::dtor ()
{
  如果 (!enter_critical_section ())
    返回 假;
  如果 (decrement_instances () > 0)
    {
      leave_critical_section ();
      返回 假;
    }
  如果 (cancel_evt)
    SetEvent (cancel_evt);
  如果 (sync_thr)
    {
      WaitForSingleObject (sync_thr, INFINITE);
      NtClose (sync_thr);
    }
  leave_critical_section ();
  如果 (tfd_shared)
    NtUnmapViewOfSection (NtCurrentProcess (), tfd_shared);
  如果 (cancel_evt)
    NtClose (cancel_evt);
  NtClose (tfd_shared_hdl);
  NtClose (_expired_evt);
  NtClose (_timer);
  NtClose (_disarm_evt);
  NtClose (_arm_evt);
  NtClose (_access_mtx);
  返回 真;
}

空
timerfd_tracker::dtor (timerfd_tracker *tfd)
{
  如果 (tfd->dtor ())
    cfree (tfd);
}

整数
timerfd_tracker::ioctl_set_ticks (uint64_t new_exp_cnt)
{
  LONG64 exp_cnt = (LONG64) new_exp_cnt;
  如果 (exp_cnt == 0 || exp_cnt == -1LL)
    返回 -EINVAL;
  如果 (!enter_critical_section ())
    返回 -EBADF;
  set_expiration_count (exp_cnt);
  timer_expired ();
  leave_critical_section ();
  返回 0;
}

空
timerfd_tracker::init_fixup_after_fork_exec ()
{
  /* Run this only if this is the first call, or all previous calls
     came from close_on_exec descriptors */
  如果 (winpid == GetCurrentProcessId ())
    返回;
  tfd_shared = NULL;
  cancel_evt = NULL;
  sync_thr = NULL;
}

空
timerfd_tracker::fixup_after_fork_exec (布尔类型 execing)
{
  NTSTATUS status;
  OBJECT_ATTRIBUTES attr;
  SIZE_T vsize = wincap.page_size ();

  /* Run this only once per process */
  如果 (winpid == GetCurrentProcessId ())
    返回;
  /* Recreate shared section mapping */
  tfd_shared = NULL;
  status = NtMapViewOfSection (tfd_shared_hdl, NtCurrentProcess (),
			       (PVOID *) &tfd_shared, 0, vsize, NULL,
			       &vsize, ViewShare, 0, PAGE_READWRITE);
  如果 (!NT_SUCCESS (status))
    api_fatal ("Can't recreate shared timerfd section during %s, status %y!",
	       execing ? "execve" : "fork", status);
  /* Create cancel event for this processes timer thread */
  InitializeObjectAttributes (&attr, NULL, 0, NULL, NULL);
  status = NtCreateEvent (&cancel_evt, EVENT_ALL_ACCESS, &attr,
			  NotificationEvent, FALSE);
  如果 (!NT_SUCCESS (status))
    api_fatal ("Can't recreate timerfd cancel event during %s, status %y!",
	       execing ? "execve" : "fork", status);
  /* Create sync event for this processes timer thread */
  InitializeObjectAttributes (&attr, NULL, 0, NULL, NULL);
  status = NtCreateEvent (&sync_thr, EVENT_ALL_ACCESS, &attr,
			  NotificationEvent, FALSE);
  如果 (!NT_SUCCESS (status))
    api_fatal ("Can't recreate timerfd sync event during %s, status %y!",
	       execing ? "execve" : "fork", status);
  /* Set winpid so we don't run this twice */
  winpid = GetCurrentProcessId ();
  新建 cygthread (timerfd_thread, 这个, "timerfd", sync_thr);
}

LONG64
timerfd_tracker::wait (布尔类型 nonblocking)
{
  HANDLE w4[2] = { get_timerfd_handle (), NULL };
  LONG64 ret;

  wait_signal_arrived here (w4[1]);
repeat:
  开关 (WaitForMultipleObjects (2, w4, FALSE, nonblocking ? 0 : INFINITE))
    {
    情况 WAIT_OBJECT_0:		/* timer event */
      如果 (!enter_critical_section ())
	ret = -EIO;
      否则
	{
	  ret = read_and_reset_expiration_count ();
	  leave_critical_section ();
	  开关 (ret)
	    {
	    情况 -1:	/* TFD_TIMER_CANCEL_ON_SET */
	      ret = -ECANCELED;
	      中断;
	    情况 0:	/* Another read was quicker. */
	      如果 (!nonblocking)
		跳转 repeat;
	      ret = -EAGAIN;
	      中断;
	    默认:	/* Return (positive) expiration count. */
	      如果 (ret < 0)
		ret = INT64_MAX;
	      中断;
	    }
	}
      中断;
    情况 WAIT_OBJECT_0 + 1:	/* signal */
      如果 (_my_tls.call_signal_handler ())
        跳转 repeat;
      ret = -EINTR;
      中断;
    情况 WAIT_TIMEOUT:
      ret = -EAGAIN;
      中断;
    默认:
      ret = -geterrno_from_win_error ();
      中断;
    }
  返回 ret;
}

整数
timerfd_tracker::gettime (结构体 itimerspec *curr_value)
{
  整数 ret = 0;

  __try
    {
      如果 (!enter_critical_section ())
	{
	  ret = -EBADF;
	  __leave;
	}
    }
  __except (NO_ERROR)
    {
      返回 -EFAULT;
    }
  __endtry

  __try
    {
      如果 (IsEventSignalled (disarm_evt ()))
	*curr_value = time_spec ();
      否则
	{
	  LONG64 next_relative_exp = get_exp_ts () - get_clock_now ();
	  curr_value->it_value.tv_sec = next_relative_exp / NS100PERSEC;
	  next_relative_exp -= curr_value->it_value.tv_sec * NS100PERSEC;
	  curr_value->it_value.tv_nsec = next_relative_exp
					 * (NSPERSEC / NS100PERSEC);
	  curr_value->it_interval = time_spec ().it_interval;
	}
      ret = 0;
    }
  __except (NO_ERROR)
    {
      ret = -EFAULT;
    }
  __endtry
  leave_critical_section ();
  返回 ret;
}

整数
timerfd_tracker::arm_timer (整数 flags, 常量 结构体 itimerspec *new_value)
{
  LONG64 interval;
  LONG64 ts;
  NTSTATUS status;
  LARGE_INTEGER DueTime;
  BOOLEAN Resume;
  LONG Period;

  ResetEvent (disarm_evt ());

  /* Convert incoming itimerspec into 100ns interval and timestamp */
  interval = new_value->it_interval.tv_sec * NS100PERSEC
	     + (new_value->it_interval.tv_nsec + (NSPERSEC / NS100PERSEC) - 1)
	       / (NSPERSEC / NS100PERSEC);
  ts = new_value->it_value.tv_sec * NS100PERSEC
	    + (new_value->it_value.tv_nsec + (NSPERSEC / NS100PERSEC) - 1)
	      / (NSPERSEC / NS100PERSEC);
  set_flags (flags);
  如果 (flags & TFD_TIMER_ABSTIME)
    {
      如果 (get_clockid () == CLOCK_REALTIME)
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
  time_spec () = *new_value;
  set_exp_ts (ts);
  set_interval (interval);
  read_and_reset_expiration_count ();
  /* Note: Advanced Power Settings -> Sleep -> Allow Wake Timers
	   since W10 1709 */
  Resume = (get_clockid () == CLOCK_REALTIME_ALARM
	    || get_clockid () == CLOCK_BOOTTIME_ALARM);
  如果 (interval > INT_MAX * (NS100PERSEC / MSPERSEC))
    Period = 0;
  否则
    Period = (interval + (NS100PERSEC / MSPERSEC) - 1)
	     / (NS100PERSEC / MSPERSEC);
  status = NtSetTimer (timer (), &DueTime, NULL, NULL, Resume, Period, NULL);
  如果 (!NT_SUCCESS (status))
    {
      disarm_timer ();
      返回 -geterrno_from_nt_status (status);
    }

  SetEvent (arm_evt ());
  返回 0;
}

整数
timerfd_tracker::settime (整数 flags, 常量 结构体 itimerspec *new_value,
			  结构体 itimerspec *old_value)
{
  整数 ret = 0;

  __try
    {
      如果 (!valid_timespec (new_value->it_value)
          || !valid_timespec (new_value->it_interval))
	{
	  ret = -EINVAL;
	  __leave;
	}
      如果 (!enter_critical_section ())
	{
	  ret = -EBADF;
	  __leave;
	}
      如果 (old_value && (ret = gettime (old_value)) < 0)
	__leave;
      如果 (new_value->it_value.tv_sec == 0 && new_value->it_value.tv_nsec == 0)
	ret = disarm_timer ();
      否则
	ret = arm_timer (flags, new_value);
      leave_critical_section ();
      ret = 0;
    }
  __except (NO_ERROR)
    {
      ret = -EFAULT;
    }
  __endtry
  返回 ret;
}
