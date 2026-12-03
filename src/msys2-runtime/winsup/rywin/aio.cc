/* aio.cc: Posix asynchronous i/o functions.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#include "sigproc.h"
#include <aio.h>
#include <fcntl.h>
#include <semaphore.h>
#include <unistd.h>

#ifdef __cplusplus
外部 "C" {
#endif

/* 'aioinitialized' is a thread-safe status of AIO feature initialization:
 * 0 means uninitialized, >0 means initializing, <0 means initialized
 */
静态 NO_COPY 易变 LONG    aioinitialized = 0;

/* This implementation supports two flavors of asynchronous operation:
 * "inline" and "queued".  Inline AIOs are used when:
 *     (1) fd refers to a local non-locked disk file opened in binary mode,
 *     (2) no more than AIO_MAX inline AIOs will be in progress at same time.
 * In all other cases queued AIOs will be used.
 *
 * An inline AIO is performed by the calling app's thread as a pread|pwrite on
 * a shadow fd that permits Windows asynchronous i/o, with event notification
 * on completion.  Event arrival causes AIO context for the fd to be updated.
 *
 * A queued AIO is performed in a similar manner, but by an AIO worker thread
 * rather than the calling app's thread.  The queued flavor can also operate
 * on sockets, pipes, non-binary files, mandatory-locked files, and files
 * that don't support pread|pwrite.  Generally all these cases are handled as
 * synchronous read|write operations, but still don't delay the app because
 * they're taken care of by AIO worker threads.
 */

/* These variables support inline AIO operations */
静态 NO_COPY HANDLE            evt_handles[AIO_MAX];
静态 NO_COPY 结构体 aiocb     *evt_aiocbs[AIO_MAX];
静态 NO_COPY CRITICAL_SECTION  evt_locks[AIO_MAX]; /* per-slot locks */
静态 NO_COPY CRITICAL_SECTION  slotcrit; /* lock for slot variables in toto */

/* These variables support queued AIO operations */
静态 NO_COPY sem_t             worksem;   /* tells whether AIOs are queued */
静态 NO_COPY CRITICAL_SECTION  workcrit;        /* lock for AIO work queue */
TAILQ_HEAD(queue, aiocb) worklist = TAILQ_HEAD_INITIALIZER(worklist);

静态 整数
aiochkslot (结构体 aiocb *aio)
{
  EnterCriticalSection (&slotcrit);

  /* Sanity check.. make sure this AIO is not already busy */
  循环 (整数 slot = 0; slot < AIO_MAX; ++slot)
    如果 (evt_aiocbs[slot] == aio)
      {
        debug_printf ("aio %p is already busy in slot %d", aio, slot);
        LeaveCriticalSection (&slotcrit);
        返回 slot;
      }

  LeaveCriticalSection (&slotcrit);
  返回 -1;
}

静态 整数
aiogetslot (结构体 aiocb *aio)
{
  EnterCriticalSection (&slotcrit);

  /* Find free slot for this inline AIO; if none available AIO will be queued */
  循环 (整数 slot = 0; slot < AIO_MAX; ++slot)
    如果 (evt_aiocbs[slot] == NULL)
      {
        /* If aio is NULL this is just an availability check.. no change made */
        如果 (aio)
          evt_aiocbs[slot] = aio;
        LeaveCriticalSection (&slotcrit);
        返回 slot;
      }

  LeaveCriticalSection (&slotcrit);
  返回 -1;
}

静态 整数
aiorelslot (结构体 aiocb *aio)
{
  EnterCriticalSection (&slotcrit);

  /* Find slot associated with this inline AIO and free it */
  循环 (整数 slot = 0; slot < AIO_MAX; ++slot)
    如果 (evt_aiocbs[slot] == aio)
      {
        evt_aiocbs[slot] = NULL;
        LeaveCriticalSection (&slotcrit);
        返回 slot;
      }

  LeaveCriticalSection (&slotcrit);
  返回 -1;
}

静态 空
aionotify_on_pthread (结构体 sigevent *evp)
{
  pthread_attr_t *attr;
  pthread_attr_t  default_attr;
  整数             rc;
  pthread_t       vaquita; /* == "little porpoise", endangered, see below */

  如果 (evp->sigev_notify_attributes)
    attr = evp->sigev_notify_attributes;
  否则
    {
      pthread_attr_init (attr = &default_attr);
      pthread_attr_setdetachstate (attr, PTHREAD_CREATE_DETACHED);
    }

  /* A "vaquita" thread is a temporary pthread created to deliver a signal to
   * the application.  We don't wait around for the thread to return from the
   * app.  There's some symbolism here of sending a little creature off to tell
   * the app something important.  If all the vaquitas end up wiped out in the
   * wild, a distinct near-term possibility, at least this code remembers them.
   */
  rc = pthread_create (&vaquita, attr,
                       (空 * (*) (空 *)) evp->sigev_notify_function,
                       evp->sigev_value.sival_ptr);

  /* The following error is not expected. If seen often, develop a recovery. */
  如果 (rc)
    debug_printf ("aio vaquita thread creation failed, %E");

  /* Should we wait for the signal delivery thread to finish?  We can't: Who
   * knows what mischief the app coder may have in their handler?  Worst case
   * is they accidentally used non-signal-safe functions in their handler.  We
   * return hoping for the best and finish cleaning up our end of notification.
   */
  返回;
}

静态 空
aionotify (结构体 aiocb *aio)
{
  siginfo_t si = {0};
  si.si_code = SI_ASYNCIO;

  /* If signal notification wanted, send AIO-complete signal */
  开关 (aio->aio_sigevent.sigev_notify) {
  情况 SIGEV_NONE:
    中断;

  情况 SIGEV_SIGNAL:
    si.si_signo = aio->aio_sigevent.sigev_signo;
    si.si_value = aio->aio_sigevent.sigev_value;
    如果 (si.si_signo)
      sig_send (myself, si);
    中断;

  情况 SIGEV_THREAD:
    aionotify_on_pthread (&aio->aio_sigevent);
    中断;
  }

  /* If this op is on LIO list and is last op, send LIO-complete signal */
  如果 (aio->aio_liocb)
    {
      如果 (1 == InterlockedExchangeAdd (&aio->aio_liocb->lio_count, -1))
        {
          /* LIO's count has decremented to zero */
          开关 (aio->aio_liocb->lio_sigevent->sigev_notify) {
          情况 SIGEV_NONE:
            中断;

          情况 SIGEV_SIGNAL:
            si.si_signo = aio->aio_liocb->lio_sigevent->sigev_signo;
            si.si_value = aio->aio_liocb->lio_sigevent->sigev_value;
            如果 (si.si_signo)
              sig_send (myself, si);
            中断;

          情况 SIGEV_THREAD:
            aionotify_on_pthread (aio->aio_liocb->lio_sigevent);
            中断;
          }

          free (aio->aio_liocb);
          aio->aio_liocb = NULL;
        }
    }
}

静态 DWORD 属性 ((noreturn))
aiowaiter (空 *unused)
{ /* One instance, called on its own cygthread; runs until program exits */
  结构体 aiocb *aio;

  当 (1)
    {
      /* Wait forever for at least one event to be set */
      DWORD res = WaitForMultipleObjects(AIO_MAX, evt_handles, FALSE, INFINITE);
      开关 (res)
        {
          情况 WAIT_FAILED:
            api_fatal ("aiowaiter fatal error, %E");

          默认:
            如果 (res < WAIT_OBJECT_0 || res >= WAIT_OBJECT_0 + AIO_MAX)
              api_fatal ("aiowaiter unexpected WFMO result %d", res);
            整数 slot = res - WAIT_OBJECT_0;

            /* Guard against "saw completion before request finished" gotcha */
            EnterCriticalSection (&evt_locks[slot]);
            LeaveCriticalSection (&evt_locks[slot]);

            aio = evt_aiocbs[slot];
            debug_printf ("WFMO returns %d, aio %p", res, aio);

            如果 (aio->aio_errno == EBUSY)
              {
                /* Capture Windows status and convert to Cygwin status */
                NTSTATUS status = (NTSTATUS) aio->aio_wincb.status;
                如果 (NT_SUCCESS (status))
                  {
                    aio->aio_rbytes = (ssize_t) aio->aio_wincb.info;
                    aio->aio_errno = 0;
                  }
                否则
                  {
                    aio->aio_rbytes = -1;
                    aio->aio_errno = geterrno_from_nt_status (status);
                  }
              }
            否则
              {
                /* Async operation was simulated; AIO status already updated */
              }

            /* Send completion signal if user requested it */
            aionotify (aio);

            /* Free up the slot used for this inline AIO.  We do this
             * manually rather than calling aiorelslot() because we
             * already have the slot number handy.
             */
            EnterCriticalSection (&slotcrit);
            evt_aiocbs[slot] = NULL;
            LeaveCriticalSection (&slotcrit);
            debug_printf ("retired aio %p; slot %d released", aio, slot);

            /* Notify workers that a slot has opened up */
            sem_post (&worksem);
        }
    }
}

静态 ssize_t
asyncread (结构体 aiocb *aio)
{ /* Try to initiate an asynchronous read, either from app or worker thread */
  ssize_t       res = 0;

  cygheap_fdget cfd (aio->aio_fildes);
  如果 (cfd < 0)
    res = -1; /* errno has been set to EBADF */
  否则
    {
      整数 slot = aiogetslot (aio);
      debug_printf ("slot %d%s", slot, slot >= 0 ? " acquired" : "");
      如果 (slot >= 0)
        {
          EnterCriticalSection (&evt_locks[slot]);
          aio->aio_errno = EBUSY; /* Mark AIO as physically underway now */
          aio->aio_wincb.event = (空 *) evt_handles[slot];
          res = cfd->pread ((空 *) aio->aio_buf, aio->aio_nbytes,
                            aio->aio_offset, (空 *) aio);
          LeaveCriticalSection (&evt_locks[slot]);
        }
      否则
        {
          set_errno (ENOBUFS); /* Internal use only */
          res = -1;
        }
    }

  返回 res;
}

静态 ssize_t
asyncwrite (结构体 aiocb *aio)
{ /* Try to initiate an asynchronous write, either from app or worker thread */
  ssize_t       res = 0;

  cygheap_fdget cfd (aio->aio_fildes);
  如果 (cfd < 0)
    res = -1; /* errno has been set to EBADF */
  否则
    {
      整数 slot = aiogetslot (aio);
      debug_printf ("slot %d%s", slot, slot >= 0 ? " acquired" : "");
      如果 (slot >= 0)
        {
          EnterCriticalSection (&evt_locks[slot]);
          aio->aio_errno = EBUSY; /* Mark AIO as physically underway now */
          aio->aio_wincb.event = (空 *) evt_handles[slot];
          res = cfd->pwrite ((空 *) aio->aio_buf, aio->aio_nbytes,
                             aio->aio_offset, (空 *) aio);
          LeaveCriticalSection (&evt_locks[slot]);
        }
      否则
        {
          set_errno (ENOBUFS); /* Internal use only */
          res = -1;
        }
    }

  返回 res;
}

/* Have to forward ref because of chicken v. egg situation */
静态 DWORD 属性 ((noreturn)) aioworker (空 *);

静态 空
aioinit (空)
{
  /* First a cheap test to speed processing after initialization completes */
  如果 (aioinitialized >= 0)
    {
      /* Guard against multiple threads initializing at same time */
      如果 (0 == InterlockedExchangeAdd (&aioinitialized, 1))
        {
          整数       i = AIO_MAX;
          字符     *tnames = (字符 *) malloc (AIO_MAX * 8);

          如果 (!tnames)
            api_fatal ("couldn't create aioworker tname table");

          InitializeCriticalSection (&slotcrit);
          InitializeCriticalSection (&workcrit);
          sem_init (&worksem, 0, 0);
          TAILQ_INIT(&worklist);

          /* Create AIO_MAX number of aioworker threads for queued AIOs */
          当 (i--)
            {
              __small_sprintf (&tnames[i * 8], "aio%d", AIO_MAX - i);
              如果 (!新建 cygthread (aioworker, NULL, &tnames[i * 8]))
                api_fatal ("couldn't create an aioworker thread, %E");
            }

          /* Initialize event handles and slot locks arrays for inline AIOs */
          循环 (i = 0; i < AIO_MAX; ++i)
            {
              /* Events are non-inheritable, auto-reset, init unset, unnamed */
              evt_handles[i] = CreateEvent (NULL, FALSE, FALSE, NULL);
              如果 (!evt_handles[i])
                api_fatal ("couldn't create an event, %E");

              InitializeCriticalSection (&evt_locks[i]);
            }

          /* Create aiowaiter thread; waits for inline AIO completion events */
          如果 (!新建 cygthread (aiowaiter, NULL, "aio"))
            api_fatal ("couldn't create aiowaiter thread, %E");

          /* Indicate we have completed initialization */
          InterlockedExchange (&aioinitialized, -1);
        }
      否则
        /* If 'aioinitialized' is greater than zero, another thread is
         * initializing for us; wait until 'aioinitialized' goes negative
         */
        当 (InterlockedExchangeAdd (&aioinitialized, 0) >= 0)
          yield ();
    }
}

静态 整数
aioqueue (结构体 aiocb *aio)
{ /* Add an AIO to the worklist, to be serviced by a worker thread */
  如果 (aioinitialized >= 0)
    aioinit ();

  EnterCriticalSection (&workcrit);
  TAILQ_INSERT_TAIL(&worklist, aio, aio_chain);
  LeaveCriticalSection (&workcrit);

  debug_printf ("queued aio %p", aio);
  sem_post (&worksem);

  返回 0;
}

静态 DWORD 属性 ((noreturn))
aioworker (空 *unused)
{ /* Multiple instances; called on own cygthreads; runs 'til program exits */
  结构体 aiocb *aio;

  当 (1)
    {
      /* Park here until there's work to do or a slot becomes available */
      sem_wait (&worksem);

look4work:
      EnterCriticalSection (&workcrit);
      如果 (TAILQ_EMPTY(&worklist))
        {
          /* Another aioworker picked up the work already */
          LeaveCriticalSection (&workcrit);
          继续;
        }

      /* Make sure a slot is available before starting this AIO */
      aio = TAILQ_FIRST(&worklist);
      整数 slot = aiogetslot (NULL);
      如果 (slot >= 0) // a slot is available
        TAILQ_REMOVE(&worklist, aio, aio_chain);
      LeaveCriticalSection (&workcrit);
      如果 (slot < 0) // no slot is available, so worklist unchanged and we park
        继续;

      debug_printf ("starting aio %p", aio);
      开关 (aio->aio_lio_opcode)
        {
          情况 LIO_NOP:
            aio->aio_rbytes = 0;
            中断;

          情况 LIO_READ:
            aio->aio_rbytes = asyncread (aio);
            中断;

          情况 LIO_WRITE:
            aio->aio_rbytes = asyncwrite (aio);
            中断;

          默认:
            errno = EINVAL;
            aio->aio_rbytes = -1;
            中断;
        }

      /* If operation still underway, let aiowaiter hear about its finish */
      如果 (aio->aio_rbytes == 0 && aio->aio_nbytes != 0) // not racy
        继续;

      /* If operation errored, save error number, else clear it */
      如果 (aio->aio_rbytes == -1)
        aio->aio_errno = get_errno ();
      否则
        aio->aio_errno = 0;

      /* If a slot for this queued async AIO was available, but we lost out */
      如果 (aio->aio_errno == ENOBUFS)
        {
          aio->aio_errno = EINPROGRESS;
          aioqueue (aio); /* Re-queue the AIO */

          /* Another option would be to fail the AIO with error EAGAIN, but
           * experience with iozone showed apps might not expect to see a
           * deferred EAGAIN.  I.e. they should expect EAGAIN on their call to
           * aio_read() or aio_write() but probably not expect to see EAGAIN
           * on an aio_error() query after they'd previously seen EINPROGRESS
           * on the initial AIO call.
           */
          继续;
        }

      /* If seeks aren't permitted on given fd, or pread|pwrite not legal */
      如果 (aio->aio_errno == ESPIPE)
        {
          ssize_t res = 0;
          off_t curpos;

          cygheap_fdget cfd (aio->aio_fildes);
          如果 (cfd < 0)
            {
              res = -1;
              跳转 done; /* errno has been set to EBADF */
            }

          /* If we can get current file position, seek to aio_offset */
          curpos = cfd->lseek (0, SEEK_CUR);
          如果 (curpos < 0 || cfd->lseek (aio->aio_offset, SEEK_SET) < 0)
            {
              /* Can't seek */
              res = curpos;
              set_errno (0); /* Get rid of ESPIPE we've incurred */
              aio->aio_errno = 0; /* Here too */
            }

          /* Do the requested AIO operation manually, synchronously */
          开关 (aio->aio_lio_opcode)
            {
              情况 LIO_READ:
                /* 2nd argument to cfd->read() is passed by reference... */
                cfd->read ((空 *) aio->aio_buf, aio->aio_nbytes);
                /* ...so on return it contains the number of bytes read */
                res = aio->aio_nbytes;
                中断;

              情况 LIO_WRITE:
                res = cfd->write ((空 *) aio->aio_buf, aio->aio_nbytes);
                中断;
            }

          /* If we had seeked successfully, restore original file position */
          如果 (curpos >= 0)
            如果 (cfd->lseek (curpos, SEEK_SET) < 0)
              res = -1;

done:
          /* Update AIO to reflect final result */
          aio->aio_rbytes = res;
          aio->aio_errno = res == -1 ? get_errno () : 0;

          /* Make like the requested async operation completed normally */
          循环 (整数 i = 0; i < AIO_MAX; i++)
            如果 (evt_aiocbs[i] == aio)
              {
                SetEvent (evt_handles[i]);
                跳转 truly_done;
              }

          /* Free up the slot we ended up not using */
          整数 slot = aiorelslot (aio);
          debug_printf ("slot %d released", slot);
        }

      /* Send completion signal if user requested it */
      aionotify (aio);

truly_done:
      debug_printf ("completed aio %p", aio);
      跳转 look4work;
    }
}

整数
aio_cancel (整数 fildes, 结构体 aiocb *aio)
{
  整数           aiocount = 0;
  结构体 aiocb *ptr;
  siginfo_t     si = {0};
  si.si_code = SI_ASYNCIO;

  /* Note 'aio' is allowed to be NULL here; it's used as a wildcard */
restart:
  EnterCriticalSection (&workcrit);
  TAILQ_FOREACH(ptr, &worklist, aio_chain)
    {
      如果 (ptr->aio_fildes == fildes && (!aio || ptr == aio))
        {
          /* This queued AIO qualifies for cancellation */
          TAILQ_REMOVE(&worklist, ptr, aio_chain);
          LeaveCriticalSection (&workcrit);

          ptr->aio_errno = ECANCELED;
          ptr->aio_rbytes = -1;

          /* If signal notification wanted, send AIO-canceled signal */
          开关 (ptr->aio_sigevent.sigev_notify) {
          情况 SIGEV_NONE:
            中断;

          情况 SIGEV_SIGNAL:
            si.si_signo = ptr->aio_sigevent.sigev_signo;
            si.si_value = ptr->aio_sigevent.sigev_value;
            如果 (si.si_signo)
              sig_send (myself, si);
            中断;

          情况 SIGEV_THREAD:
            aionotify_on_pthread (&ptr->aio_sigevent);
            中断;
          }

          ++aiocount;
          跳转 restart;
        }
    }
  LeaveCriticalSection (&workcrit);

  /* Note that AIO_NOTCANCELED is not possible in this implementation.  That's
   * because AIOs are dequeued to execute; the worklist search above won't
   * find an AIO that's been dequeued from the worklist.
   */
  如果 (aiocount)
    返回 AIO_CANCELED;
  否则
    返回 AIO_ALLDONE;
}

整数
aio_error (常量 结构体 aiocb *aio)
{
  整数 res;

  如果 (!aio)
    {
      set_errno (EINVAL);
      返回 -1;
    }

  开关 (aio->aio_errno)
    {
      情况 EBUSY:   /* This state for internal use only; not visible to app */
      情况 ENOBUFS: /* This state for internal use only; not visible to app */
        res = EINPROGRESS;
        中断;

      默认:
        res = aio->aio_errno;
    }

  返回 res;
}

整数
aio_fsync (整数 mode, 结构体 aiocb *aio)
{
  如果 (!aio)
    {
      set_errno (EINVAL);
      返回 -1;
    }

  开关 (mode)
    {
#if defined(O_SYNC)
      情况 O_SYNC:
        aio->aio_rbytes = fsync (aio->aio_fildes);
        中断;

#if defined(O_DSYNC) && O_DSYNC != O_SYNC
      情况 O_DSYNC:
        aio->aio_rbytes = fdatasync (aio->aio_fildes);
        中断;
#endif
#endif

      默认:
        set_errno (EINVAL);
        返回 -1;
    }

  如果 (aio->aio_rbytes == -1)
    aio->aio_errno = get_errno ();

  返回 aio->aio_rbytes;
}

整数
aio_read (结构体 aiocb *aio)
{
  ssize_t       res = 0;

  如果 (!aio)
    {
      set_errno (EINVAL);
      返回 -1;
    }
  如果 (aioinitialized >= 0)
    aioinit ();
  如果 (aio->aio_errno == EINPROGRESS || -1 != aiochkslot (aio))
    {
      set_errno (EAGAIN);
      返回 -1;
    }

  aio->aio_lio_opcode = LIO_READ;
  aio->aio_errno = EINPROGRESS;
  aio->aio_rbytes = -1;

  /* Ensure zeroed (i.e. initialized but unused) aio_sigevent doesn't signal */
  如果 (aio->aio_sigevent.sigev_signo == 0)
    aio->aio_sigevent.sigev_notify = SIGEV_NONE;

  /* Try to launch inline async read; only on ESPIPE/ENOBUFS is it queued */
  pthread_testcancel ();
  res = asyncread (aio);

  /* If async read couldn't be launched, queue the AIO for a worker thread */
  如果 (res == -1)
    开关 (get_errno ()) {
    情况 ESPIPE:
      {
        整数 slot = aiorelslot (aio);
        如果 (slot >= 0)
          debug_printf ("slot %d released", slot);
      }
      fallthrough;

    情况 ENOBUFS:
      aio->aio_errno = EINPROGRESS;
      aio->aio_rbytes = -1;

      res = aioqueue (aio);
      中断;

    默认:
      ; /* I think this is not possible */
    }

  返回 res < 0 ? (整数) res : 0; /* return 0 on success */
}

ssize_t
aio_return (结构体 aiocb *aio)
{
  如果 (!aio)
    {
      set_errno (EINVAL);
      返回 -1;
    }

  开关 (aio->aio_errno)
    {
      情况 EBUSY:       /* AIO is currently underway (internal state) */
      情况 ENOBUFS:     /* AIO is currently underway (internal state) */
      情况 EINPROGRESS: /* AIO has been queued successfully */
        set_errno (EINPROGRESS);
        返回 -1;

      情况 EINVAL:      /* aio_return() has already been called on this AIO */
        set_errno (aio->aio_errno);
        返回 -1;

      默认:          /* AIO has completed, successfully or not */
        ;
    }

  /* This AIO has completed so grab any error status if present */
  如果 (aio->aio_rbytes == -1)
    set_errno (aio->aio_errno);

  /* Set this AIO's errno so later aio_return() calls on this AIO fail */
  aio->aio_errno = EINVAL;

  返回 aio->aio_rbytes;
}

静态 整数
aiosuspend (常量 结构体 aiocb *常量 aiolist[],
         整数 nent, 常量 结构体 timespec *timeout)
{
  /* Returns lowest list index of completed aios, else 'nent' if all completed.
   * If none completed on entry, wait for interval specified by 'timeout'.
   */
  整数       res;
  sigset_t  sigmask;
  siginfo_t si;
  ULONGLONG nsecs = 0;
  ULONGLONG time0, time1;
  结构体 timespec to = {0};

  如果 (timeout)
    {
      to = *timeout;
      如果 (!valid_timespec (to))
        {
          set_errno (EINVAL);
          返回 -1;
        }
      nsecs = (NSPERSEC * to.tv_sec) + to.tv_nsec;
    }

retry:
  sigemptyset (&sigmask);
  整数 aiocount = 0;
  循环 (整数 i = 0; i < nent; ++i)
    如果 (aiolist[i] && aiolist[i]->aio_liocb)
      {
        如果 (aiolist[i]->aio_errno == EINPROGRESS ||
            aiolist[i]->aio_errno == ENOBUFS ||
            aiolist[i]->aio_errno == EBUSY)
          {
            ++aiocount;
            如果 (aiolist[i]->aio_sigevent.sigev_notify == SIGEV_SIGNAL ||
                aiolist[i]->aio_sigevent.sigev_notify == SIGEV_THREAD)
              sigaddset (&sigmask, aiolist[i]->aio_sigevent.sigev_signo);
          }
        否则
          返回 i;
      }

  如果 (aiocount == 0)
    返回 nent;

  如果 (timeout && nsecs == 0)
    {
      set_errno (EAGAIN);
      返回 -1;
    }

  time0 = get_clock (CLOCK_MONOTONIC)->nsecs ();
  /* Note wait below is abortable even w/ empty sigmask and infinite timeout */
  res = sigtimedwait (&sigmask, &si, timeout ? &to : NULL);
  如果 (res == -1)
    返回 -1; /* Return with errno set by failed sigtimedwait() */
  time1 = get_clock (CLOCK_MONOTONIC)->nsecs ();

  /* Adjust timeout to account for time just waited */
  time1 -= time0;
  如果 (time1 > nsecs)
    nsecs = 0; // just in case we didn't get rescheduled very quickly
  否则
    nsecs -= time1;
  to.tv_sec = nsecs / NSPERSEC;
  to.tv_nsec = nsecs % NSPERSEC;

  跳转 retry;
}

整数
aio_suspend (常量 结构体 aiocb *常量 aiolist[],
             整数 nent, 常量 结构体 timespec *timeout)
{
  整数 res;

  如果 (nent < 0)
    {
      set_errno (EINVAL);
      返回 -1;
    }

  pthread_testcancel ();
  res = aiosuspend (aiolist, nent, timeout);

  /* If there was an error, or no AIOs completed before or during timeout */
  如果 (res == -1)
    返回 res; /* If no AIOs completed, errno has been set to EAGAIN */

  /* Else if all AIOs have completed */
  否则 如果 (res == nent)
    返回 0;

  /* Else at least one of the AIOs completed */
  否则
    返回 0;
}

整数
aio_write (结构体 aiocb *aio)
{
  ssize_t       res = 0;

  如果 (!aio)
    {
      set_errno (EINVAL);
      返回 -1;
    }
  如果 (aioinitialized >= 0)
    aioinit ();
  如果 (aio->aio_errno == EINPROGRESS || -1 != aiochkslot (aio))
    {
      set_errno (EAGAIN);
      返回 -1;
    }

  aio->aio_lio_opcode = LIO_WRITE;
  aio->aio_errno = EINPROGRESS;
  aio->aio_rbytes = -1;

  /* Ensure zeroed (i.e. initialized but unused) aio_sigevent doesn't signal */
  如果 (aio->aio_sigevent.sigev_signo == 0)
    aio->aio_sigevent.sigev_notify = SIGEV_NONE;

  /* Try to launch inline async write; only on ESPIPE/ENOBUFS is it queued */
  pthread_testcancel ();
  res = asyncwrite (aio);

  /* If async write couldn't be launched, queue the AIO for a worker thread */
  如果 (res == -1)
    开关 (get_errno ()) {
    情况 ESPIPE:
      {
        整数 slot = aiorelslot (aio);
        如果 (slot >= 0)
          debug_printf ("slot %d released", slot);
      }
      fallthrough;

    情况 ENOBUFS:
      aio->aio_errno = EINPROGRESS;
      aio->aio_rbytes = -1;

      res = aioqueue (aio);
      中断;

    默认:
      ; /* I think this is not possible */
    }

  返回 res < 0 ? (整数) res : 0; /* return 0 on success */
}

整数
lio_listio (整数 mode, 结构体 aiocb *__restrict 常量 aiolist[__restrict_arr],
            整数 nent, 结构体 sigevent *__restrict sig)
{
  结构体 aiocb *aio;
  结构体 __liocb *lio;

  pthread_testcancel ();

  如果 ((mode != LIO_WAIT && mode != LIO_NOWAIT) ||
      (nent < 0 || nent > AIO_LISTIO_MAX))
    {
      set_errno (EINVAL);
      返回 -1;
    }

  如果 (sig && nent && mode == LIO_NOWAIT)
    {
      lio = (结构体 __liocb *) malloc (大小 (结构体 __liocb));
      如果 (!lio)
        {
          set_errno (ENOMEM);
          返回 -1;
        }

      lio->lio_count = nent;
      lio->lio_sigevent = sig;
    }
  否则
    lio = NULL;

  整数 aiocount = 0;
  循环 (整数 i = 0; i < nent; ++i)
    {
      aio = (结构体 aiocb *) aiolist[i];
      如果 (!aio)
        {
          如果 (lio)
            InterlockedDecrement (&lio->lio_count);
          继续;
        }

      aio->aio_liocb = lio;
      开关 (aio->aio_lio_opcode)
        {
          情况 LIO_NOP:
            如果 (lio)
              InterlockedDecrement (&lio->lio_count);
            继续;

          情况 LIO_READ:
            aio_read (aio);
            ++aiocount;
            继续;

          情况 LIO_WRITE:
            aio_write (aio);
            ++aiocount;
            继续;

          默认:
            中断;
        }

      如果 (lio)
        InterlockedDecrement (&lio->lio_count);
      aio->aio_errno = EINVAL;
      aio->aio_rbytes = -1;
    }

  /* mode is LIO_NOWAIT so return some kind of answer immediately */
  如果 (mode == LIO_NOWAIT)
    {
      /* At least one AIO has been launched or queued */
      如果 (aiocount)
        返回 0;

      /* No AIOs have been launched or queued */
      set_errno (EAGAIN);
      返回 -1;
    }

  /* Else mode is LIO_WAIT so wait for all AIOs to complete or error */
  当 (nent)
    {
      整数 i = aiosuspend ((常量 结构体 aiocb *常量 *) aiolist, nent, NULL);
      如果 (i >= nent)
        中断;
      否则
        aiolist[i]->aio_liocb = NULL; /* Avoids repeating notify on this AIO */
    }

  返回 0;
}

#ifdef __cplusplus
}
#endif
