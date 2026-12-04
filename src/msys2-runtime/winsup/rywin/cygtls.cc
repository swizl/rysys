/* cygtls.cc

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#define USE_SYS_TYPES_FD_SET
#include "cygtls.h"
#include <syslog.h>
#include <stdlib.h>
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "create_posix_thread.h"
#include "cygheap.h"
#include "sigproc.h"
#include "exception.h"

/* Two calls to get the stack right... */
空
_cygtls::call (DWORD (*func) (空 *, 空 *), 空 *arg)
{
  字符 buf[__CYGTLS_PADSIZE__];
  /* Initialize this thread's ability to respond to things like
     SIGSEGV or SIGFPE. */
  exception protect;
  _my_tls.call2 (func, arg, buf);
}

空
_cygtls::call2 (DWORD (*func) (空 *, 空 *), 空 *arg, 空 *buf)
{
  /* If func is pthread_wrapper, the final stack hasn't been set up yet.
     This only happens in pthread_wrapper itself.  Thus it doesn't make
     sense to call init_thread or perform BLODA detection.  pthread_wrapper
     eventually calls init_thread by itself. */
  如果 ((空 *) func != (空 *) pthread_wrapper)
    init_thread (buf, func);

  DWORD res = func (arg, buf);
  remove (INFINITE);
  /* Don't call ExitThread on the main thread since we may have been
     dynamically loaded.  */
  如果 ((空 *) func != (空 *) dll_crt0_1
      && (空 *) func != (空 *) dll_dllcrt0_1)
    ExitThread (res);
}

空
_cygtls::init_thread (空 *x, DWORD (*func) (空 *, 空 *))
{
  如果 (x)
    {
      memset (这个, 0, 大小 (*这个));
      _REENT_INIT_PTR (&local_clib);
      stackptr = stack;
      altstack.ss_flags = SS_DISABLE;
      如果 (_REENT_CLEANUP(_GLOBAL_REENT))
	local_clib.__cleanup = _cygtls::cleanup_early;
    }

  thread_id = GetCurrentThreadId ();
  initialized = CYGTLS_INITIALIZED;
  errno_addr = &(local_clib._errno);
  locals.cw_timer = NULL;
  locals.cw_timer_inuse = 假;
  locals.pathbufs.clear ();

  如果 ((空 *) func == (空 *) cygthread::stub
      || (空 *) func == (空 *) cygthread::simplestub)
    返回;

  cygheap->add_tls (这个);
}

空
_cygtls::fixup_after_fork ()
{
  如果 (current_sig)
    {
      pop ();
      current_sig = 0;
    }
  stacklock = 0;
  signal_arrived = NULL;
  locals.select.sockevt = NULL;
  locals.cw_timer = NULL;
  locals.cw_timer_inuse = 假;
  locals.pathbufs.clear ();
  wq.thread_ev = NULL;
}

#define free_local(x) \
  如果 (locals.x) \
    { \
      free (locals.x); \
      locals.x = NULL; \
    }

空
_cygtls::remove (DWORD wait)
{
  initialized = 0;
  如果 (exit_state >= ES_FINAL)
    返回;

  debug_printf ("wait %u", wait);

  HANDLE mutex = cygheap->remove_tls (这个);
  remove_wq (wait);

  /* FIXME: Need some sort of atthreadexit function to allow things like
     select to control this themselves. */

  remove_pending_sigs ();
  如果 (signal_arrived)
    {
      HANDLE h = signal_arrived;
      signal_arrived = NULL;
      CloseHandle (h);
    }

  如果 (locals.drivemappings)
    {
      删除 locals.drivemappings;
      locals.drivemappings = NULL;
    }

  /* Close handle and free memory used by select. */
  如果 (locals.select.sockevt)
    {
      CloseHandle (locals.select.sockevt);
      locals.select.sockevt = NULL;
      free_local (select.ser_num);
      free_local (select.w4);
    }
  /* Free memory used by network functions. */
  free_local (ntoa_buf);
  free_local (protoent_buf);
  free_local (servent_buf);
  free_local (hostent_buf);
  /* Free temporary TLS path buffers. */
  locals.pathbufs.destroy ();
  /* Close timer handle. */
  如果 (locals.cw_timer)
    NtClose (locals.cw_timer);
  如果 (mutex)
    {
      ReleaseMutex (mutex);
      CloseHandle (mutex);
    }
}

空
_cygtls::cleanup_early (结构体 _reent *)
{
  /* Do nothing */
}

空 san::leave ()
{
  /* Restore tls_pathbuf counters in case of error. */
  _my_tls.locals.pathbufs._counters = _cnt;
  _my_tls.andreas = _clemente;
}
