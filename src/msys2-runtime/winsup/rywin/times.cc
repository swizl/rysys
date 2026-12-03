/* times.cc

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#define __timezonefunc__
#include "winsup.h"
#include <sys/times.h>
#include <sys/timeb.h>
#include <sys/param.h>
#include <utime.h>
#include <stdlib.h>
#include <unistd.h>
#include "cygerrno.h"
#include "security.h"
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#include "pinfo.h"
#include "thread.h"
#include "cygtls.h"
#include "ntdll.h"

静态 内联 空 属性 ((always_inline))
get_system_time (PLARGE_INTEGER systime)
{
  GetSystemTimePreciseAsFileTime ((LPFILETIME) systime);
}

/* Cygwin internal */
静态 uint64_t
__to_clock_t (PLARGE_INTEGER src, 整数 flag)
{
  uint64_t total = src->QuadPart;
  /* Convert into clock ticks - the total is in 10ths of a usec.  */
  如果 (flag)
    total -= FACTOR;

  total /= NS100PERSEC / CLOCKS_PER_SEC;
  返回 total;
}

/* times: POSIX 4.5.2.1 */
外部 "C" clock_t
times (结构体 tms *buf)
{
  静态 SYSTEM_TIMEOFDAY_INFORMATION stodi;
  KERNEL_USER_TIMES kut;
  LARGE_INTEGER ticks;
  clock_t tc = (clock_t) -1;

  __try
    {
      /* Fetch boot time if we haven't already. */
      如果 (!stodi.BootTime.QuadPart)
	NtQuerySystemInformation (SystemTimeOfDayInformation,
				  &stodi, 大小 stodi, NULL);

      NtQueryInformationProcess (NtCurrentProcess (), ProcessTimes,
				 &kut, 大小 kut, NULL);
      get_system_time (&ticks);

      /* uptime */
      ticks.QuadPart -= stodi.BootTime.QuadPart;
      /* ticks is in in 100ns, convert to clock ticks. */
      tc = (clock_t) (ticks.QuadPart * CLOCKS_PER_SEC / NS100PERSEC);

      /* Linux allows a NULL buf and just returns tc in that case, so
	 mimic that */
      如果 (buf)
	{
	  buf->tms_stime = __to_clock_t (&kut.KernelTime, 0);
	  buf->tms_utime = __to_clock_t (&kut.UserTime, 0);
	  timeval_to_filetime (&myself->rusage_children.ru_stime, &kut.KernelTime);
	  buf->tms_cstime = __to_clock_t (&kut.KernelTime, 1);
	  timeval_to_filetime (&myself->rusage_children.ru_utime, &kut.UserTime);
	  buf->tms_cutime = __to_clock_t (&kut.UserTime, 1);
	}
    }
  __except (EFAULT)
    {
      tc = (clock_t) -1;
    }
  __endtry
  syscall_printf ("%D = times(%p)", tc, buf);
  返回 tc;
}

/* settimeofday: BSD */
外部 "C" 整数
settimeofday (常量 结构体 timeval *tv, 常量 结构体 timezone *tz)
{
  SYSTEMTIME st;
  结构体 tm *ptm;
  整数 res = -1;

  __try
    {
      如果 (tv->tv_usec < 0 || tv->tv_usec >= USPERSEC)
	{
	  set_errno (EINVAL);
	  返回 -1;
	}

      ptm = gmtime (&tv->tv_sec);
      st.wYear	   = ptm->tm_year + 1900;
      st.wMonth	   = ptm->tm_mon + 1;
      st.wDayOfWeek    = ptm->tm_wday;
      st.wDay	   = ptm->tm_mday;
      st.wHour	   = ptm->tm_hour;
      st.wMinute       = ptm->tm_min;
      st.wSecond       = ptm->tm_sec;
      st.wMilliseconds = tv->tv_usec / (USPERSEC / MSPERSEC);

      res = -!SetSystemTime (&st);
      如果 (res)
	set_errno (EPERM);
    }
  __except (EFAULT)
    {
      res = -1;
    }
  __endtry
  syscall_printf ("%R = settimeofday(%p, %p)", res, tv, tz);
  返回 res;
}

/* stime: SVr4 */
外部 "C" 整数
stime (常量 time_t *t)
{
  结构体 timeval tv = { *t, 0 };
  返回 settimeofday(&tv, NULL);
}

/* timezone: standards? */
外部 "C" 字符 *
timezone (空)
{
  字符 *b = _my_tls.locals.timezone_buf;

  tzset ();
  __small_sprintf (b,"GMT%+d:%02d", (整数) (-_timezone / 3600), (整数) (abs (_timezone / 60) % 60));
  返回 b;
}

/* Cygwin internal */
空
totimeval (结构体 timeval *dst, PLARGE_INTEGER src, 整数 sub, 整数 flag)
{
  int64_t x = __to_clock_t (src, flag);

  x *= (int64_t) USPERSEC / CLOCKS_PER_SEC; /* Turn x into usecs */
  x -= (int64_t) sub * USPERSEC;

  dst->tv_usec = x % USPERSEC; /* And split */
  dst->tv_sec = x / USPERSEC;
}

/* FIXME: Make thread safe */
外部 "C" 整数
gettimeofday (结构体 timeval *__restrict tv, 空 *__restrict tzvp)
{
  结构体 timezone *tz = (结构体 timezone *) tzvp;
  静态 布尔类型 tzflag;
  LONGLONG now = get_clock (CLOCK_REALTIME)->usecs ();

  如果 (tv)
    {
      tv->tv_sec = now / USPERSEC;
      tv->tv_usec = now % USPERSEC;
    }

  如果 (tz)
    {
      如果 (!tzflag)
	{
	  tzset ();
	  tzflag = 真;
	}
      tz->tz_minuteswest = _timezone / 60;
      tz->tz_dsttime = _daylight;
    }

  返回 0;
}

/* Cygwin internal */
空
timespec_to_filetime (常量 结构体 timespec *time_in, PLARGE_INTEGER out)
{
  如果 (time_in->tv_nsec == UTIME_OMIT)
    out->QuadPart = 0;
  否则
    out->QuadPart = time_in->tv_sec * NS100PERSEC
		    + time_in->tv_nsec / (NSPERSEC/NS100PERSEC) + FACTOR;
}

/* Cygwin internal */
空
timeval_to_filetime (常量 结构体 timeval *time_in, PLARGE_INTEGER out)
{
  out->QuadPart = time_in->tv_sec * NS100PERSEC
		  + time_in->tv_usec * (NS100PERSEC/USPERSEC) + FACTOR;
}

/* Cygwin internal */
布尔类型
timeval_to_ms (常量 结构体 timeval *time_in, DWORD &ms)
{
  如果 (time_in->tv_sec < 0 || time_in->tv_usec < 0
      || time_in->tv_usec >= USPERSEC)
    返回 假;
  如果 ((time_in->tv_sec == 0 && time_in->tv_usec == 0)
      || time_in->tv_sec >= (time_t) (INFINITE / MSPERSEC))
    ms = INFINITE;
  否则
    ms = time_in->tv_sec * MSPERSEC
	 + (time_in->tv_usec + (USPERSEC / MSPERSEC) - 1)
	   / (USPERSEC / MSPERSEC);
  返回 真;
}

/* Cygwin internal */
静态 timeval
time_t_to_timeval (time_t in)
{
  timeval res;
  res.tv_sec = in;
  res.tv_usec = 0;
  返回 res;
}

/* Cygwin internal */
静态 常量 结构体 timespec *
timeval_to_timespec (常量 结构体 timeval *tvp, 结构体 timespec *tmp)
{
  如果 (!tvp)
    返回 NULL;

  tmp[0].tv_sec = tvp[0].tv_sec;
  tmp[0].tv_nsec = tvp[0].tv_usec * (NSPERSEC/USPERSEC);
  如果 (tmp[0].tv_nsec < 0)
    tmp[0].tv_nsec = 0;
  否则 如果 (tmp[0].tv_nsec >= NSPERSEC)
    tmp[0].tv_nsec = NSPERSEC - 1;

  tmp[1].tv_sec = tvp[1].tv_sec;
  tmp[1].tv_nsec = tvp[1].tv_usec * (NSPERSEC/USPERSEC);
  如果 (tmp[1].tv_nsec < 0)
    tmp[1].tv_nsec = 0;
  否则 如果 (tmp[1].tv_nsec >= NSPERSEC)
    tmp[1].tv_nsec = NSPERSEC - 1;

  返回 tmp;
}

/* Cygwin internal */
/* Convert a Win32 time to "UNIX" format. */
time_t
to_time_t (PLARGE_INTEGER ptr)
{
  /* A file time is the number of 100ns since jan 1 1601
     stuffed into two long words.
     A time_t is the number of seconds since jan 1 1970.  */

  int64_t x = ptr->QuadPart;

  /* pass "no time" as epoch */
  如果 (x == 0)
    返回 0;

  x -= FACTOR;			/* number of 100ns between 1601 and 1970 */
  x /= NS100PERSEC;		/* number of 100ns in a second */
  返回 x;
}

/* Cygwin internal */
/* Convert a Win32 time to "UNIX" timestruc_t format. */
空
to_timestruc_t (PLARGE_INTEGER ptr, timestruc_t *out)
{
  /* A file time is the number of 100ns since jan 1 1601
     stuffed into two long words.
     A timestruc_t is the number of seconds and microseconds since jan 1 1970
     stuffed into a time_t and a long.  */
  int64_t x = ptr->QuadPart;

  /* pass "no time" as epoch */
  如果 (x == 0)
    {
      out->tv_sec = 0;
      out->tv_nsec = 0;
      返回;
    }

  x -= FACTOR;			/* number of 100ns between 1601 and 1970 */
  out->tv_sec = x / NS100PERSEC;
  out->tv_nsec = (x % NS100PERSEC) * (NSPERSEC/NS100PERSEC);
}

/* Cygwin internal */
/* Get the current time as a "UNIX" timestruc_t format. */
空
time_as_timestruc_t (timestruc_t * out)
{
  LARGE_INTEGER systime;

  get_system_time (&systime);
  to_timestruc_t (&systime, out);
}

/* time: POSIX 4.5.1.1, C 4.12.2.4 */
/* Return number of seconds since 00:00 UTC on jan 1, 1970 */
外部 "C" time_t
time (time_t * ptr)
{
  time_t res;
  LARGE_INTEGER systime;

  get_system_time (&systime);
  res = to_time_t (&systime);
  如果 (ptr)
    *ptr = res;

  syscall_printf ("%d = time(%p)", res, ptr);

  返回 res;
}

整数
utimens_worker (path_conv &win32, 常量 结构体 timespec *tvp)
{
  整数 res = -1;

  如果 (win32.error)
    set_errno (win32.error);
  否则
    {
      fhandler_base *fh = NULL;
      布尔类型 fromfd = 假;

      cygheap_fdenum cfd (真);
      当 (cfd.next () >= 0)
	如果 (cfd->get_access () & (FILE_WRITE_ATTRIBUTES | GENERIC_WRITE)
	    && RtlEqualUnicodeString (cfd->pc.get_nt_native_path (),
				      win32.get_nt_native_path (),
				      cfd->pc.objcaseinsensitive ()))
	  {
	    fh = cfd;
	    fromfd = 真;
	    中断;
	  }

      如果 (!fh)
	{
	  如果 (!(fh = build_fh_pc (win32)))
	    跳转 error;

	  如果 (fh->error ())
	    {
	      debug_printf ("got %d error from build_fh_pc", fh->error ());
	      set_errno (fh->error ());
	    }
	}

      res = fh->utimens (tvp);

      如果 (!fromfd)
	删除 fh;
    }

error:
  syscall_printf ("%R = utimes(%S, %p)", res, win32.get_nt_native_path (), tvp);
  返回 res;
}

/* utimes: POSIX/SUSv3 */
外部 "C" 整数
utimes (常量 字符 *path, 常量 结构体 timeval tvp[2])
{
  path_conv win32 (path, PC_POSIX | PC_SYM_FOLLOW, stat_suffixes);
  结构体 timespec tmp[2];
  返回 utimens_worker (win32, timeval_to_timespec (tvp, tmp));
}

/* BSD */
外部 "C" 整数
lutimes (常量 字符 *path, 常量 结构体 timeval tvp[2])
{
  path_conv win32 (path, PC_POSIX | PC_SYM_NOFOLLOW, stat_suffixes);
  结构体 timespec tmp[2];
  返回 utimens_worker (win32, timeval_to_timespec (tvp, tmp));
}

/* futimens: POSIX/SUSv4 */
外部 "C" 整数
futimens (整数 fd, 常量 结构体 timespec tvp[2])
{
  整数 res;

  cygheap_fdget cfd (fd);
  如果 (cfd < 0)
    res = -1;
  否则 如果 (cfd->get_access () & (FILE_WRITE_ATTRIBUTES | GENERIC_WRITE))
    res = cfd->utimens (tvp);
  否则
    res = utimens_worker (cfd->pc, tvp);
  syscall_printf ("%d = futimens(%d, %p)", res, fd, tvp);
  返回 res;
}

/* BSD */
外部 "C" 整数
futimes (整数 fd, 常量 结构体 timeval tvp[2])
{
  结构体 timespec tmp[2];
  返回 futimens (fd,  timeval_to_timespec (tvp, tmp));
}

/* utime: POSIX 5.6.6.1 */
外部 "C" 整数
utime (常量 字符 *path, 常量 结构体 utimbuf *buf)
{
  结构体 timeval tmp[2];

  如果 (buf == 0)
    返回 utimes (path, 0);

  debug_printf ("incoming utime act %lx", buf->actime);
  tmp[0] = time_t_to_timeval (buf->actime);
  tmp[1] = time_t_to_timeval (buf->modtime);

  返回 utimes (path, tmp);
}

/* ftime: standards? */
外部 "C" 整数
ftime (结构体 timeb *tp)
{
  结构体 timeval tv;
  结构体 timezone tz;

  如果 (gettimeofday (&tv, &tz) < 0)
    返回 -1;

  tp->time = tv.tv_sec;
  tp->millitm = tv.tv_usec / 1000;
  tp->timezone = tz.tz_minuteswest;
  tp->dstflag = tz.tz_dsttime;

  返回 0;
}

外部 "C" 整数
clock_gettime (clockid_t clk_id, 结构体 timespec *tp)
{
  clk_t *clock = get_clock (clk_id);

  如果 (!clock)
    {
      set_errno (EINVAL);
      返回 -1;
    }
  __try
    {
      返回 clock->nsecs (clk_id, tp);
    }
  __except (EFAULT) {}
  __endtry
  返回 -1;
}

外部 "C" 整数
clock_settime (clockid_t clk_id, 常量 结构体 timespec *tp)
{
  结构体 timeval tv;

  如果 (CLOCKID_IS_PROCESS (clk_id) || CLOCKID_IS_THREAD (clk_id))
    /* According to POSIX, the privileges to set a particular clock
     * are implementation-defined.  On Linux, CPU-time clocks are not
     * settable; do the same here.
     */
    {
      set_errno (EPERM);
      返回 -1;
    }

  如果 (clk_id != CLOCK_REALTIME_COARSE && clk_id != CLOCK_REALTIME)
    {
      set_errno (EINVAL);
      返回 -1;
    }

  __try
    {
      tv.tv_sec = tp->tv_sec;
      tv.tv_usec = tp->tv_nsec / 1000;
    }
  __except (EFAULT)
    {
      返回 -1;
    }
  __endtry

  返回 settimeofday (&tv, NULL);
}

外部 "C" 整数
clock_getres (clockid_t clk_id, 结构体 timespec *tp)
{
  clk_t *clock = get_clock (clk_id);

  如果 (!clock)
    {
      set_errno (EINVAL);
      返回 -1;
    }
  __try
    {
      clock->resolution (tp);
    }
  __except (EFAULT)
    {
      返回 -1;
    }
  __endtry
  返回 0;
}

外部 "C" 整数
clock_setres (clockid_t clk_id, 结构体 timespec *tp)
{
  /* Don't use this function.  It only exists in QNX.  Just return
     success on CLOCK_REALTIME for backward compat. */
  如果 (clk_id != CLOCK_REALTIME)
    {
      set_errno (EINVAL);
      返回 -1;
    }
  返回 0;
}

外部 "C" 整数
clock_getcpuclockid (pid_t pid, clockid_t *clk_id)
{
  如果 (pid != 0)
    {
      pinfo p (pid);
      如果 (!p || !p->exists ())
	返回 (ESRCH);
    }
  *clk_id = (clockid_t) PID_TO_CLOCKID (pid);
  返回 0;
}

外部 "C" 整数
timespec_get (结构体 timespec *ts, 整数 base)
{
  如果 (base != TIME_UTC)
    返回 0;
  clock_gettime (CLOCK_REALTIME, ts);
  返回 base;
}

EXPORT_ALIAS (gettimeofday, _gettimeofday)
EXPORT_ALIAS (times, _times)
