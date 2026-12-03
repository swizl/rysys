#include "winsup.h"
#include <realtimeapiset.h>
#include "pinfo.h"
#include "clock.h"
#include "miscfuncs.h"

静态 内联 LONGLONG
system_qpc_tickspersec ()
{
  LARGE_INTEGER qpf;

  /* ticks per sec */
  QueryPerformanceFrequency (&qpf);
  返回 qpf.QuadPart;
}

静态 内联 LONGLONG
system_tickcount_period ()
{
  ULONG coarsest = 0, finest, actual;

  如果 (!coarsest)
    {
      /* The actual resolution of the OS timer is a system-wide setting which
	 can be changed any time, by any process.  The only fixed value we
	 can rely on is the coarsest value. */
      NtQueryTimerResolution (&coarsest, &finest, &actual);
    }
  返回 coarsest;
}

空 内联
clk_t::init ()
{
  InterlockedCompareExchange64 (&period, system_tickcount_period (), 0);
}

空 内联
clk_realtime_t::init ()
{
  InterlockedCompareExchange64 (&ticks_per_sec, system_qpc_tickspersec (), 0);
}

空 内联
clk_monotonic_t::init ()
{
  InterlockedCompareExchange64 (&ticks_per_sec, system_qpc_tickspersec (), 0);
}

整数
clk_realtime_coarse_t::now (clockid_t clockid, 结构体 timespec *ts)
{
  LARGE_INTEGER now;

  GetSystemTimeAsFileTime ((LPFILETIME) &now);
  /* Add conversion factor for UNIX vs. Windows base time */
  now.QuadPart -= FACTOR;
  ts->tv_sec = now.QuadPart / NS100PERSEC;
  ts->tv_nsec = (now.QuadPart % NS100PERSEC) * (NSPERSEC/NS100PERSEC);
  返回 0;
}

整数
clk_realtime_t::now (clockid_t clockid, 结构体 timespec *ts)
{
  LARGE_INTEGER now;

  GetSystemTimePreciseAsFileTime ((LPFILETIME) &now);
  /* Add conversion factor for UNIX vs. Windows base time */
  now.QuadPart -= FACTOR;
  ts->tv_sec = now.QuadPart / NS100PERSEC;
  ts->tv_nsec = (now.QuadPart % NS100PERSEC) * (NSPERSEC/NS100PERSEC);
  返回 0;
}

整数
clk_process_t::now (clockid_t clockid, 结构体 timespec *ts)
{
  pid_t pid = CLOCKID_TO_PID (clockid);
  HANDLE hProcess;
  KERNEL_USER_TIMES kut;
  int64_t x;

  如果 (pid == 0)
    pid = myself->pid;

  pinfo p (pid);
  如果 (!p || !p->exists ())
    {
      set_errno (EINVAL);
      返回 -1;
    }

  hProcess = OpenProcess (PROCESS_QUERY_LIMITED_INFORMATION, 0,
			  p->dwProcessId);
  NtQueryInformationProcess (hProcess, ProcessTimes,
			     &kut, 大小 kut, NULL);

  x = kut.KernelTime.QuadPart + kut.UserTime.QuadPart;
  ts->tv_sec = x / NS100PERSEC;
  ts->tv_nsec = (x % NS100PERSEC) * (NSPERSEC/NS100PERSEC);
  CloseHandle (hProcess);
  返回 0;
}

整数
clk_thread_t::now (clockid_t clockid, 结构体 timespec *ts)
{
  长整型 thr_id = CLOCKID_TO_THREADID (clockid);
  HANDLE hThread;
  KERNEL_USER_TIMES kut;
  int64_t x;

  如果 (thr_id == 0)
    thr_id = pthread::self ()->getsequence_np ();

  hThread = OpenThread (THREAD_QUERY_LIMITED_INFORMATION, 0, thr_id);
  如果 (!hThread)
    {
      set_errno (EINVAL);
      返回 -1;
    }

  NtQueryInformationThread (hThread, ThreadTimes,
			    &kut, 大小 kut, NULL);

  x = kut.KernelTime.QuadPart + kut.UserTime.QuadPart;
  ts->tv_sec = x / NS100PERSEC;
  ts->tv_nsec = (x % NS100PERSEC) * (NSPERSEC/NS100PERSEC);
  CloseHandle (hThread);
  返回 0;
}

整数
clk_monotonic_t::now (clockid_t clockid, 结构体 timespec *ts)
{
  如果 (wincap.has_precise_interrupt_time ())
    {
      /* Suspend time not taken into account, as on Linux */
      ULONGLONG now;

      QueryUnbiasedInterruptTimePrecise (&now);
      ts->tv_sec = now / NS100PERSEC;
      now %= NS100PERSEC;
      ts->tv_nsec = now * (NSPERSEC/NS100PERSEC);
    }
  否则
    {
      /* https://stackoverflow.com/questions/24330496.  Skip rounding since
         its almost always wrong when working with timestamps */
      UINT64 bias;
      LARGE_INTEGER now;
      结构体 timespec bts;

      init ();
      做
	{
	  bias = SharedUserData.InterruptTimeBias;
	  QueryPerformanceCounter(&now);
	}
      当 (bias != SharedUserData.InterruptTimeBias);
      /* Convert perf counter to timespec */
      ts->tv_sec = now.QuadPart / ticks_per_sec;
      now.QuadPart %= ticks_per_sec;
      ts->tv_nsec = (now.QuadPart * NSPERSEC) / ticks_per_sec;
      /* Convert bias to timespec */
      bts.tv_sec = bias / NS100PERSEC;
      bias %= NS100PERSEC;
      bts.tv_nsec = bias * (NSPERSEC/NS100PERSEC);
      /* Subtract bias from perf */
      ts_diff (bts, *ts);
    }
  返回 0;
}

整数
clk_monotonic_coarse_t::now (clockid_t clockid, 结构体 timespec *ts)
{
  /* Suspend time not taken into account, as on Linux */
  ULONGLONG now;

  QueryUnbiasedInterruptTime (&now);
  ts->tv_sec = now / NS100PERSEC;
  now %= NS100PERSEC;
  ts->tv_nsec = now * (NSPERSEC/NS100PERSEC);
  返回 0;
}

整数
clk_boottime_t::now (clockid_t clockid, 结构体 timespec *ts)
{
  /* Suspend time taken into account, as on Linux */
  如果 (wincap.has_precise_interrupt_time ())
    {
      ULONGLONG now;

      QueryInterruptTimePrecise (&now);
      ts->tv_sec = now / NS100PERSEC;
      now %= NS100PERSEC;
      ts->tv_nsec = now * (NSPERSEC/NS100PERSEC);
    }
  否则
    {
      LARGE_INTEGER now;

      init ();
      QueryPerformanceCounter (&now);
      ts->tv_sec = now.QuadPart / ticks_per_sec;
      now.QuadPart %= ticks_per_sec;
      ts->tv_nsec = (now.QuadPart * NSPERSEC) / ticks_per_sec;
    }
  返回 0;
}

空
clk_t::resolution (结构体 timespec *ts)
{
  init ();
  ts->tv_sec = 0;
  ts->tv_nsec = period * (NSPERSEC/NS100PERSEC);
}

空
clk_realtime_t::resolution (结构体 timespec *ts)
{
  init ();
  ts->tv_sec = 0;
  ts->tv_nsec = NSPERSEC / ticks_per_sec;
}

空
clk_monotonic_t::resolution (结构体 timespec *ts)
{
  init ();
  ts->tv_sec = 0;
  ts->tv_nsec = NSPERSEC / ticks_per_sec;
}

静态 clk_realtime_coarse_t clk_realtime_coarse;
静态 clk_realtime_t clk_realtime;
静态 clk_process_t clk_process;
静态 clk_thread_t clk_thread;
静态 clk_monotonic_t clk_monotonic;
静态 clk_monotonic_t clk_monotonic_raw;	/* same as clk_monotonic */
静态 clk_monotonic_coarse_t clk_monotonic_coarse;
静态 clk_boottime_t clk_boottime;
静态 clk_realtime_t clk_realtime_alarm;	/* same as clk_realtime */
静态 clk_boottime_t clk_boottime_alarm;	/* same as clk_boottime_t */

clk_t *cyg_clock[MAX_CLOCKS] =
{
  &clk_realtime_coarse,
  &clk_realtime,
  &clk_process,
  &clk_thread,
  &clk_monotonic,
  &clk_monotonic_raw,
  &clk_monotonic_coarse,
  &clk_boottime,
  &clk_realtime_alarm,
  &clk_boottime_alarm,
};

clk_t *
get_clock (clockid_t clk_id)
{
  外部 clk_t *cyg_clock[MAX_CLOCKS];
  clockid_t clockid = CLOCKID (clk_id);
  如果 (clk_id >= MAX_CLOCKS
      && clockid != CLOCK_PROCESS_CPUTIME_ID
      && clockid != CLOCK_THREAD_CPUTIME_ID)
    返回 NULL;
  返回 cyg_clock[clockid];
}
