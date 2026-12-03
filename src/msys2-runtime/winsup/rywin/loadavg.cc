/* loadavg.cc: load average support.

  This file is part of Cygwin.

  This software is a copyrighted work licensed under the terms of the
  Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
  details. */

/*
  Emulate load average

  There's a fair amount of approximation done here, so don't try to use this to
  actually measure anything, but it should be good enough for programs to
  throttle their activity based on load.

  A global load average estimate is maintained in shared memory.  Access to that
  is guarded by a mutex.  This estimate is only updated at most every 5 seconds.
  The updates are done by any/all callers of the getloadavg() syscall.

  We attempt to count running and runnable tasks (i.e., threads), but unlike
  Linux we don't count tasks in uninterruptible sleep (blocked on I/O).  There
  doesn't seem to be a kernel counter for the latter on Windows.

  In the following text and code, "PDH" refers to Performance Data Helper, a
  Windows component that arranges access to kernel counters.

  The number of running tasks is estimated as
    (the NumberOfProcessors counter) * (the % Processor Time counter).
  The number of runnable tasks is taken to be the ProcessorQueueLength counter.

  Note that PDH will only return data for '% Processor Time' afer the second
  call to PdhCollectQueryData(), as it's computed over an interval, so the first
  attempt to estimate load will fail and 0.0 will be returned.  (This nuisance
  is now worked-around near the end of load_init() below.)

  We also assume that '% Processor Time' averaged over the interval since the
  last time getloadavg() was called is a good approximation of the instantaneous
  '% Processor Time'.
*/

#include "winsup.h"
#include "shared_info.h"
#include "loadavg.h"

#include <math.h>
#include <time.h>
#include <sys/strace.h>
#include <pdh.h>

静态 PDH_HQUERY query;
静态 PDH_HCOUNTER counter1;
静态 PDH_HCOUNTER counter2;
静态 HANDLE mutex;

静态 布尔类型 load_init (空)
{
  静态 NO_COPY 布尔类型 tried = 假;
  静态 NO_COPY 布尔类型 initialized = 假;

  如果 (!tried) {
    tried = 真;

    PDH_STATUS status;

    status = PdhOpenQueryW (NULL, 0, &query);
    如果 (status != STATUS_SUCCESS)
      {
	debug_printf ("PdhOpenQueryW, status %y", status);
	返回 假;
      }
    status = PdhAddEnglishCounterW (query,
				    L"\\Processor(_Total)\\% Processor Time",
				    0, &counter1);
    如果 (status != STATUS_SUCCESS)
      {
	debug_printf ("PdhAddEnglishCounterW(time), status %y", status);

	/* Windows 10 Pro 21H1, and maybe others, use an alternative name */
        status = PdhAddEnglishCounterW (query,
                        L"\\Processor Information(_Total)\\% Processor Time",
                        0, &counter1);
        如果 (status != STATUS_SUCCESS)
          {
            debug_printf ("PdhAddEnglishCounterW(alt time), status %y", status);
            返回 假;
          }
      }

    /* Windows 10 Pro 21H1, and maybe others, are missing this counter */
    status = PdhAddEnglishCounterW (query,
				    L"\\System\\Processor Queue Length",
				    0, &counter2);

    如果 (status != STATUS_SUCCESS)
      {
	debug_printf ("PdhAddEnglishCounterW(queue length), status %y", status);
	; /* Ignore missing counter, just use zero in later calculations */
      }

    mutex = CreateMutex(&sec_all_nih, FALSE, "cyg.loadavg.mutex");
    如果 (!mutex) {
      debug_printf("opening loadavg mutexfailed\n");
      返回 假;
    }

    initialized = 真;

    /* Do the first data collection (which always fails) here, rather than in
       get_load(). We wait at least one tick afterward so the collection done
       in get_load() is guaranteed to have data to work with. */
    (空) PdhCollectQueryData (query); /* ignore errors */
    Sleep (15/*ms*/); /* wait for at least one kernel tick to have occurred */
  }

  返回 initialized;
}

/* estimate the current load */
静态 布尔类型 get_load (双精度 *load)
{
  *load = 0.0;

  PDH_STATUS ret = PdhCollectQueryData (query);
  如果 (ret != ERROR_SUCCESS)
    返回 假;

  /* Estimate number of running tasks as
     (NumberOfProcessors) * (% Processor Time) */
  PDH_FMT_COUNTERVALUE fmtvalue1;
  ret = PdhGetFormattedCounterValue (counter1, PDH_FMT_DOUBLE, NULL, &fmtvalue1);
  如果 (ret != ERROR_SUCCESS)
    返回 假;

  双精度 running = fmtvalue1.doubleValue * wincap.cpu_count () / 100;

  /* Estimate the number of runnable tasks as ProcessorQueueLength */
  PDH_FMT_COUNTERVALUE fmtvalue2 = { 0 };
  ret = PdhGetFormattedCounterValue (counter2, PDH_FMT_LONG, NULL, &fmtvalue2);
  /* Ignore any error accessing this counter, just treat as if zero was read */

  LONG rql = fmtvalue2.longValue;

  *load = rql + running;
  返回 真;
}

/*
  loadavginfo shared-memory object
*/

空 loadavginfo::initialize ()
{
  循环 (整数 i = 0; i < 3; i++)
    loadavg[i] = 0.0;

  last_time = 0;
}

空 loadavginfo::calc_load (整数 index, 整数 delta_time, 整数 decay_time, 双精度 n)
{
  双精度 df = 1.0 / exp ((双精度)delta_time/decay_time);
  loadavg[index] = (loadavg[index] * df) + (n * (1.0 - df));
}

空 loadavginfo::update_loadavg ()
{
  双精度 active_tasks;

  如果 (!get_load (&active_tasks))
    返回;

  /* Don't recalculate the load average if less than 5 seconds has elapsed since
     the last time it was calculated */
  time_t curr_time = time (NULL);
  整数 delta_time = curr_time - last_time;
  如果 (delta_time < 5) {
    返回;
  }

  如果 (last_time == 0) {
    /* Initialize the load average to the current load */
    循环 (整数 i = 0; i < 3; i++) {
      loadavg[i] = active_tasks;
    }
  } 否则 {
    /* Compute the exponentially weighted moving average over ... */
    calc_load (0, delta_time, 60,  active_tasks); /* ... 1 min */
    calc_load (1, delta_time, 300, active_tasks); /* ... 5 min */
    calc_load (2, delta_time, 900, active_tasks); /* ... 15 min */
  }

  last_time = curr_time;
}

整数 loadavginfo::fetch (双精度 _loadavg[], 整数 nelem)
{
  如果 (!load_init ())
    返回 0;

  WaitForSingleObject(mutex, INFINITE);

  update_loadavg ();

  memcpy (_loadavg, loadavg, nelem * 大小(双精度));

  ReleaseMutex(mutex);

  返回 nelem;
}

/* getloadavg: BSD */
外部 "C" 整数
getloadavg (双精度 loadavg[], 整数 nelem)
{
  /* The maximum number of samples is 3 */
  如果 (nelem > 3)
    nelem = 3;

  /* Return the samples and number of samples retrieved */
  返回 cygwin_shared->loadavg.fetch(loadavg, nelem);
}
