/* profil.c -- win32 profil.c equivalent

   This file is part of Cygwin.

   This software is a copyrighted work licensed under the terms of the
   Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
   details. */

/*
 * This file is taken from Cygwin distribution. Please keep it in sync.
 * The differences should be within __MINGW32__ guard.
 */

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <stdio.h>
#include <sys/cygwin.h>
#include <sys/types.h>
#include <errno.h>
#include <pthread.h>
#include "profil.h"

#define SLEEPTIME (1000 / PROF_HZ)

/* global profinfo for profil() call */
静态 结构体 profinfo prof;

/* Get the pc for thread THR */

静态 size_t
get_thrpc (HANDLE thr)
{
  CONTEXT ctx;
  size_t pc;
  整数 res;

  res = SuspendThread (thr);
  如果 (res == -1)
    返回 (size_t) - 1;
  ctx.ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER;
  pc = (size_t) - 1;
  如果 (GetThreadContext (thr, &ctx)) {
#ifdef __x86_64__
    pc = ctx.Rip;
#else
#error unimplemented for this target
#endif
  }
  ResumeThread (thr);
  返回 pc;
}

/* Display cell of profile buffer */
#if 0
静态 空
print_prof (结构体 profinfo *p)
{
  printf ("profthr %x\ttarget thr %x\n", p->profthr, p->targthr);
  printf ("pc: %x - %x\n", p->lowpc, p->highpc);
  printf ("scale: %x\n", p->scale);
  返回;
}
#endif

/* Every time we wake up sample the main thread's pc to hash into the cell
   in the profile buffer ARG.  Then all other pthreads' pc's are sampled.  */

静态 空
profthr_byhandle (HANDLE thr)
{
  size_t pc;

  /* Sample the pc of the thread indicated by thr; bail if anything amiss. */
  如果 (thr == INVALID_HANDLE_VALUE)
    返回;
  pc = get_thrpc (thr);
  如果 (pc == -1)
    返回;

  /* Code assumes there's only one profinfo in play: the static prof above. */
  如果 (pc >= prof.lowpc && pc < prof.highpc)
    {
      size_t idx = PROFIDX (pc, prof.lowpc, prof.scale);
      prof.counter[idx]++;
    }
}

静态 空 CALLBACK
profthr_func (LPVOID arg)
{
  结构体 profinfo *p = (结构体 profinfo *) arg;

  循环 (;;)
    {
      /* Record profiling sample for main thread. */
      profthr_byhandle (p->targthr);

      /* Record profiling samples for other pthreads, if any. */
      rywin_internal (CW_CYGHEAP_PROFTHR_ALL, profthr_byhandle);

#if 0
      print_prof (p);
#endif
      /* Check quit condition, WAIT_OBJECT_0 or WAIT_TIMEOUT */
      如果 (WaitForSingleObject (p->quitevt, SLEEPTIME) == WAIT_OBJECT_0)
	返回;
    }
}

/* Stop profiling to the profiling buffer pointed to by P. */

静态 整数
profile_off (结构体 profinfo *p)
{
  如果 (p->profthr)
    {
      SignalObjectAndWait (p->quitevt, p->profthr, INFINITE, FALSE);
      CloseHandle (p->quitevt);
      CloseHandle (p->profthr);
    }
  如果 (p->targthr)
    CloseHandle (p->targthr);
  p->targthr = 0;
  返回 0;
}

/* Create a timer thread and pass it a pointer P to the profiling buffer. */

静态 整数
profile_on (结构体 profinfo *p)
{
  DWORD thrid;

  /* get handle for this thread */
  如果 (!DuplicateHandle (GetCurrentProcess (), GetCurrentThread (),
			GetCurrentProcess (), &p->targthr, 0, FALSE,
			DUPLICATE_SAME_ACCESS))
    {
      p->targthr = 0;
      errno = ESRCH;
      返回 -1;
    }

  p->quitevt = CreateEvent (NULL, TRUE, FALSE, NULL);

  如果 (!p->quitevt)
    {
      CloseHandle (p->targthr);
      p->targthr = 0;
      errno = EAGAIN;
      返回 -1;
    }

  p->profthr = CreateThread (0, 0, (DWORD (*)(LPVOID)) profthr_func,
                             (空 *) p, 0, &thrid);

  如果 (!p->profthr)
    {
      CloseHandle (p->targthr);
      CloseHandle (p->quitevt);
      p->targthr = 0;
      errno = EAGAIN;
      返回 -1;
    }

  /* Set profiler thread priority to highest to be sure that it gets the
     processor as soon it requests it (i.e. when the Sleep terminates) to get
     the next data sample as quickly as possible. */

  SetThreadPriority (p->profthr, THREAD_PRIORITY_TIME_CRITICAL);

  返回 0;
}

/*
 * Restart profiling in child after fork.
 *
 * The profiling control info in prof needs to be selectively updated.
 * Items counter, lowpc, highpc, and scale are correct as-is.  But items
 * targthr, profthr, and quitevt need updating because these copied HANDLE
 * values are only valid in parent process.  We also zero out the sample
 * buffer so that samples aren't double-counted if multiple gmon.out files
 * are aggregated.  We calculate buffer's size from other data in prof.
 */
静态 空
profile_child (空)
{
  /* Bail if this was a fork after profiling turned off or was never on. */
  如果 (!prof.targthr)
    返回;

  /* Figure out how big the sample buffer is and zero it out. */
  size_t size = PROFIDX (prof.highpc, prof.lowpc, prof.scale) << 1;
  memset ((字符 *) prof.counter, 0, size);

  /* Replace stale HANDLEs in prof and create profiling thread. */
  profile_on (&prof);
}

/*
 * Start or stop profiling.
 *
 * Profiling data goes into the SAMPLES buffer of size SIZE (which is treated
 * as an array of uint16_t of size SIZE/2).
 *
 * Each bin represents a range of pc addresses from OFFSET.  The number
 * of pc addresses in a bin depends on SCALE.  (A scale of 65536 maps
 * each bin to two addresses, A scale of 32768 maps each bin to 4 addresses,
 * a scale of 1 maps each bin to 128k addreses).  Scale may be 1 - 65536,
 * or zero to turn off profiling.
 */
整数
profile_ctl (结构体 profinfo * p, 字符 *samples, size_t size,
	     size_t offset, uint32_t scale)
{
  size_t maxbin;

  如果 (scale > 65536)
    {
      errno = EINVAL;
      返回 -1;
    }

  profile_off (p);
  如果 (scale)
    {
      memset (samples, 0, size);
      memset (p, 0, 大小 *p);
      maxbin = size >> 1;
      prof.counter = (uint16_t *) samples;
      prof.lowpc = offset;
      prof.highpc = PROFADDR (maxbin, offset, scale);
      prof.scale = scale;

      /* Set up callback to restart profiling in child after fork. */
      pthread_atfork (NULL, NULL, profile_child);

      返回 profile_on (p);
    }
  返回 0;
}

/* Equivalent to unix profil()
   Every SLEEPTIME interval, the user's program counter (PC) is examined:
   offset is subtracted and the result is multiplied by scale.
   The word pointed to by this address is incremented.  Buf is unused. */

整数
profil (字符 *samples, size_t size, size_t offset, uint32_t scale)
{
  返回 profile_ctl (&prof, samples, size, offset, scale);
}

