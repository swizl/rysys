/* timerfd.h: Define timerfd classes

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef __TIMERFD_H__
#define __TIMERFD_H__

#include "clock.h"
#include "ntdll.h"

类 timerfd_shared
{
  clockid_t _clockid;		/* clockid */
  结构体 itimerspec _time_spec;	/* original incoming itimerspec */
  LONG64 _exp_ts;		/* start timestamp or next expire timestamp
				   in 100ns */
  LONG64 _interval;		/* timer interval in 100ns */
  LONG64 _expiration_count;	/* expiry counter */
  整数 _flags;			/* settime flags */
  DWORD _tc_time;		/* timestamp of the last WM_TIMECHANGE msg */

  /* read access methods */
  LONG64 get_clock_now () 常量 { 返回 get_clock (_clockid)->n100secs (); }
  结构体 itimerspec &time_spec () { 返回 _time_spec; }
  整数 get_flags () 常量 { 返回 _flags; }
  空 set_flags (整数 nflags) { _flags = nflags; }

  /* write access methods */
  空 set_clockid (clockid_t clock_id) { _clockid = clock_id; }
  空 increment_expiration_count (LONG64 add)
    { InterlockedAdd64 (&_expiration_count, add); }
  空 set_expiration_count (LONG64 newval)
    { InterlockedExchange64 (&_expiration_count, newval); }
  LONG64 reset_expiration_count ()
    { 返回 InterlockedExchange64 (&_expiration_count, 0); }
  整数 arm_timer (整数, 常量 结构体 itimerspec *);
  整数 disarm_timer ()
    {
      memset (&_time_spec, 0, 大小 _time_spec);
      _exp_ts = 0;
      _interval = 0;
      /* _flags = 0;  DON'T DO THAT.  Required for TFD_TIMER_CANCEL_ON_SET */
      返回 0;
    }
  空 set_exp_ts (LONG64 ts) { _exp_ts = ts; }

  友元 类 timerfd_tracker;
};

类 timerfd_tracker		/* cygheap! */
{
  /* Shared handles */
  HANDLE tfd_shared_hdl;	/* handle to shared mem */
  HANDLE _access_mtx;		/* controls access to shared data */
  HANDLE _arm_evt;		/* settimer sets event when timer is armed,
				   unsets event when timer gets disarmed. */
  HANDLE _disarm_evt;		/* settimer sets event when timer is armed,
				   unsets event when timer gets disarmed. */
  HANDLE _timer;		/* SynchronizationTimer */
  HANDLE _expired_evt;		/* Signal if timer expired, Unsignal on read. */
  /* Process-local handles */
  HANDLE cancel_evt;		/* Signal thread to exit. */
  HANDLE sync_thr;		/* cygthread sync object. */
  /* pointer to shared timerfd, misc */
  timerfd_shared *tfd_shared;	/* pointer to shared mem, needs
				   NtMapViewOfSection in each new process. */
  LONG instance_count;		/* each open fd increments this.
				   If 0 -> cancel thread.  */
  DWORD winpid;			/* This is used @ fork/exec time to know if
				   this tracker already has been fixed up. */
  HWND window;			/* window handle */
  ATOM atom;			/* window class */

  空 create_timechange_window ();
  空 delete_timechange_window ();
  空 handle_timechange_window ();

  布尔类型 dtor ();

  布尔类型 enter_critical_section ()
    {
      返回 (WaitForSingleObject (_access_mtx, INFINITE) & ~WAIT_ABANDONED_0)
	      == WAIT_OBJECT_0;
    }
  /* A version that honors a cancel event, for use in thread_func. */
  整数 enter_critical_section_cancelable ();
  空 leave_critical_section ()
    {
      ReleaseMutex (_access_mtx);
    }

  HANDLE arm_evt () 常量 { 返回 _arm_evt; }
  HANDLE disarm_evt () 常量 { 返回 _disarm_evt; }
  HANDLE timer () 常量 { 返回 _timer; }
  HANDLE expired_evt () 常量 { 返回 _expired_evt; }
  空 timer_expired () { SetEvent (_expired_evt); }
  整数 arm_timer (整数 flags, 常量 结构体 itimerspec *new_value);
  整数 disarm_timer ()
    {
      ResetEvent (_arm_evt);
      tfd_shared->disarm_timer ();
      NtCancelTimer (timer (), NULL);
      SetEvent (_disarm_evt);
      返回 0;
    }
  空 timer_expired () 常量 { timer_expired (); }

  LONG64 expiration_count () 常量 { 返回 tfd_shared->_expiration_count; }
  空 increment_expiration_count (LONG64 add) 常量
    { tfd_shared->increment_expiration_count (add); }
  空 set_expiration_count (LONG64 exp_cnt) 常量
    { tfd_shared->set_expiration_count ((LONG64) exp_cnt); }
  LONG64 read_and_reset_expiration_count ()
    {
      LONG64 ret = tfd_shared->reset_expiration_count ();
      如果 (ret)
	ResetEvent (_expired_evt);
      返回 ret;
    }

  结构体 timespec it_value () 常量
    { 返回 tfd_shared->time_spec ().it_value; }
  结构体 timespec it_interval () 常量
    { 返回 tfd_shared->time_spec ().it_interval; }

  空 set_clockid (clockid_t clock_id) { tfd_shared->set_clockid (clock_id); }
  clock_t get_clockid () 常量 { 返回 tfd_shared->_clockid; }
  LONG64 get_clock_now () 常量 { 返回 tfd_shared->get_clock_now (); }
  结构体 itimerspec &time_spec () { 返回 tfd_shared->time_spec (); }
  LONG64 get_exp_ts () 常量 { 返回 tfd_shared->_exp_ts; }
  LONG64 get_interval () 常量 { 返回 tfd_shared->_interval; }
  空 set_interval (LONG64 intv) { tfd_shared->_interval = intv; }
  整数 get_flags () 常量 { 返回 tfd_shared->get_flags (); }
  空 set_flags (整数 nflags) { tfd_shared->set_flags (nflags); }
  DWORD tc_time () 常量 { 返回 tfd_shared->_tc_time; }
  空 set_tc_time (DWORD new_time) { tfd_shared->_tc_time = new_time; }

  空 set_exp_ts (LONG64 ts) 常量 { tfd_shared->set_exp_ts (ts); }
  LONG decrement_instances () { 返回 InterlockedDecrement (&instance_count); }

 公开:
  空 *运算符 新建 (size_t, 空 *p) 属性 ((nothrow)) {返回 p;}
  timerfd_tracker ()
  : tfd_shared_hdl (NULL), _access_mtx (NULL), _arm_evt (NULL),
    _disarm_evt (NULL), cancel_evt (NULL), sync_thr (NULL), tfd_shared (NULL),
    instance_count (1), winpid (0), window (NULL), atom (0) {}

  空 init_fixup_after_fork_exec ();
  空 fixup_after_fork_exec (布尔类型);
  空 fixup_after_fork ()
    {
      init_fixup_after_fork_exec ();
      fixup_after_fork_exec (假);
    }
  空 fixup_after_exec () { fixup_after_fork_exec (真); }

  空 dup () { InterlockedIncrement (&instance_count); }
  HANDLE get_timerfd_handle () 常量 { 返回 expired_evt (); }
  LONG64 wait (布尔类型);
  整数 ioctl_set_ticks (uint64_t);

  整数 create (clockid_t);
  整数 gettime (结构体 itimerspec *);
  整数 settime (整数, 常量 结构体 itimerspec *, 结构体 itimerspec *);

  静态 空 dtor (timerfd_tracker *);
  DWORD thread_func ();
};

#endif /* __TIMERFD_H__ */
