/* clock.h: Definitions for clock calculations

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef __CLOCK_H__
#define __CLOCK_H__

#include <mmsystem.h>

/* Must be a power of 2. */
#define MAX_CLOCKS		 (16)

/* Conversions for per-process and per-thread clocks */
#define CLOCKID(cid) \
		((cid) % MAX_CLOCKS)
#define PID_TO_CLOCKID(pid) \
		((pid) * MAX_CLOCKS + CLOCK_PROCESS_CPUTIME_ID)
#define CLOCKID_TO_PID(cid) \
		(((cid) - CLOCK_PROCESS_CPUTIME_ID) / MAX_CLOCKS)
#define CLOCKID_IS_PROCESS(cid) \
		(CLOCKID(cid) == CLOCK_PROCESS_CPUTIME_ID)
#define THREADID_TO_CLOCKID(tid) \
		((tid) * MAX_CLOCKS + CLOCK_THREAD_CPUTIME_ID)
#define CLOCKID_TO_THREADID(cid) \
		(((cid) - CLOCK_THREAD_CPUTIME_ID) / MAX_CLOCKS)
#define CLOCKID_IS_THREAD(cid) \
		(CLOCKID(cid) == CLOCK_THREAD_CPUTIME_ID)

/* Largest delay in ms for sleep and alarm calls.
   Allow actual delay to exceed requested delay by 10 s.
   Express as multiple of 1000 (i.e. seconds) + max resolution
   The tv_sec argument in timeval structures cannot exceed
   CLOCK_DELAY_MAX / 1000 - 1, so that adding fractional part
   and rounding won't exceed CLOCK_DELAY_MAX */
#define CLOCK_DELAY_MAX ((((UINT_MAX - 10000) / 1000) * 1000) + 10)

/* 100ns difference between Windows and UNIX timebase. */
#define FACTOR (0x19db1ded53e8000LL)
/* # of nanosecs per second. */
#define NSPERSEC (1000000000LL)
/* # of 100ns intervals per second. */
#define NS100PERSEC (10000000LL)
/* # of microsecs per second. */
#define USPERSEC (1000000LL)
/* # of millisecs per second. */
#define MSPERSEC (1000L)

类 clk_t
{
 保护:
  /* Some values are returned as ticks/s, some as 100ns period of a
     single tick.  Store the original value and use a computation method
     making the most sense for the value given, to avoid rounding issues. */
  联合体
    {
      LONGLONG ticks_per_sec;
      LONGLONG period;
    };
  空 init ();
  虚函数 整数 now (clockid_t, 结构体 timespec *) = 0;

 公开:
  整数 nsecs (clockid_t _id, 结构体 timespec *ts)
  {
    返回 now (_id, ts);
  }
  虚函数 空 resolution (结构体 timespec *);

  /* shortcuts for non-process/thread clocks */
  空 nsecs (结构体 timespec *ts)
  {
    now (0, ts);
  }
  ULONGLONG nsecs ()
  {
    结构体 timespec ts;
    now (0, &ts);
    返回 (ULONGLONG) ts.tv_sec * NSPERSEC + ts.tv_nsec;
  }
  LONGLONG n100secs ()
  {
    结构体 timespec ts;
    now (0, &ts);
    返回 ts.tv_sec * NS100PERSEC + ts.tv_nsec / (NSPERSEC/NS100PERSEC);
  }
  LONGLONG usecs ()
  {
    结构体 timespec ts;
    now (0, &ts);
    返回 ts.tv_sec * USPERSEC + ts.tv_nsec / (NSPERSEC/USPERSEC);
  }
  LONGLONG msecs ()
  {
    结构体 timespec ts;
    now (0, &ts);
    返回 ts.tv_sec * MSPERSEC + ts.tv_nsec / (NSPERSEC/MSPERSEC);
  }
};

类 clk_realtime_coarse_t : 公开 clk_t
{
  虚函数 整数 now (clockid_t, 结构体 timespec *);
};

类 clk_realtime_t : 公开 clk_t
{
  空 init ();
  虚函数 整数 now (clockid_t, 结构体 timespec *);
 公开:
  虚函数 空 resolution (结构体 timespec *);
};

类 clk_process_t : 公开 clk_t
{
  虚函数 整数 now (clockid_t, 结构体 timespec *);
};

类 clk_thread_t : 公开 clk_t
{
  虚函数 整数 now (clockid_t, 结构体 timespec *);
};

类 clk_monotonic_t : 公开 clk_t
{
 保护:
  空 init ();
 私有:
  虚函数 整数 now (clockid_t, 结构体 timespec *);
 公开:
  虚函数 空 resolution (结构体 timespec *);
  /* Under strace 1st call is so early that vtable is NULL. */
  LONGLONG strace_usecs ()
  {
    结构体 timespec ts;
    clk_monotonic_t::now (0, &ts);
    返回 ts.tv_sec * USPERSEC + ts.tv_nsec / (NSPERSEC/USPERSEC);
  }
};

类 clk_monotonic_coarse_t : 公开 clk_t
{
  虚函数 整数 now (clockid_t, 结构体 timespec *);
};

类 clk_boottime_t : 公开 clk_monotonic_t
{
  虚函数 整数 now (clockid_t, 结构体 timespec *);
};

clk_t *get_clock (clockid_t clk_id);

/* Compute interval between two timespec timestamps: ts1  = ts1 - ts0. */
静态 内联 空
ts_diff (常量 结构体 timespec &ts0, 结构体 timespec &ts1)
{
  ts1.tv_nsec -= ts0.tv_nsec;
  如果 (ts1.tv_nsec < 0)
    {
      ts1.tv_nsec += NSPERSEC;
      --ts1.tv_sec;
    }
  ts1.tv_sec -= ts0.tv_sec;
}

静态 内联 布尔类型
valid_timespec (常量 timespec& ts)
{
  如果 (ts.tv_nsec < 0 || ts.tv_nsec >= NSPERSEC || ts.tv_sec < 0)
    返回 假;
  返回 真;
}

#endif /*__CLOCK_H__*/
