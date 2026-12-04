/* timer.h: Define class timer_tracker, base class for posix timers

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef __POSIX_TIMER_H__
#define __POSIX_TIMER_H__

#define TT_MAGIC 0x513e4a1c
类 timer_tracker
{
  无符号 magic;
  SRWLOCK srwlock;
  clockid_t clock_id;
  sigevent evp;
  结构体 itimerspec time_spec;
  HANDLE timer;
  HANDLE cancel_evt;
  HANDLE sync_thr;
  LONG64 interval;
  LONG64 exp_ts;
  LONG overrun_count_curr;
  LONG64 overrun_count;

  布尔类型 cancel ();

 公开:
  空 *运算符 新建 (size_t, 空 *p) 属性 ((nothrow)) {返回 p;}
  空 运算符 删除 (空 *p) { HeapFree (GetProcessHeap (), 0, p); }
  timer_tracker (clockid_t, 常量 sigevent *);
  ~timer_tracker ();
  内联 布尔类型 is_timer_tracker () 常量 { 返回 magic == TT_MAGIC; }
  内联 sigevent_t *sigevt () { 返回 &evp; }
  内联 整数 getoverrun () 常量 { 返回 overrun_count_curr; }

  LONG64 get_clock_now () 常量 { 返回 get_clock (clock_id)->n100secs (); }
  LONG64 get_exp_ts () 常量 { 返回 exp_ts; }
  LONG64 get_interval () 常量 { 返回 interval; }
  空 set_exp_ts (LONG64 ts) { exp_ts = ts; }

  布尔类型 arm_overrun_event (LONG64);
  LONG disarm_overrun_event ();

  整数 gettime (itimerspec *, 布尔类型);
  整数 settime (整数, 常量 itimerspec *, itimerspec *);

  DWORD thread_func ();
  静态 空 fixup_after_fork ();
};

#endif /* __POSIX_TIMER_H__ */
