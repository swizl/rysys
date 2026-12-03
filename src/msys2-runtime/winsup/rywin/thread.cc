/* thread.cc: Locking and threading module functions

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

/* Implementation overview and caveats:

   Win32 puts some contraints on what can and cannot be implemented.  Where
   possible we work around those contrainsts.  Where we cannot work around
   the constraints we either pretend to be conformant, or return an error
   code.

   Some caveats: PROCESS_SHARED objects, while they pretend to be process
   shared, may not actually work.  Some test cases are needed to determine
   win32's behaviour.  My suspicion is that the win32 handle needs to be
   opened with different flags for proper operation.

   R.Collins, April 2001.  */

#include "winsup.h"
#include "create_posix_thread.h"
#include "path.h"
#include <sched.h>
#include <stdlib.h>
#include "sigproc.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#include "ntdll.h"
#include "cygwait.h"
#include "exception.h"

/* For Linux compatibility, the length of a thread name is 16 characters. */
#define THRNAMELEN 16

外部 "C" 空 __fp_lock_all ();
外部 "C" 空 __fp_unlock_all ();
外部 "C" 布尔类型 valid_sched_parameters(常量 结构体 sched_param *);
外部 "C" 整数 sched_get_thread_priority(HANDLE thread);
外部 "C" 整数 sched_set_thread_priority(HANDLE thread, 整数 priority);

外部 整数 threadsafe;

常量 pthread_t pthread_mutex::_new_mutex = (pthread_t) 1;
常量 pthread_t pthread_mutex::_unlocked_mutex = (pthread_t) 2;
常量 pthread_t pthread_mutex::_destroyed_mutex = (pthread_t) 3;

模板 <类型名 T>
静态 内联
空
delete_and_clear (T * * 常量 ptr)
{
  删除 *ptr;
  *ptr = 0;
}

内联 布尔类型
pthread_mutex::no_owner()
{
    整数 res;
    如果 (!owner)
      {
	debug_printf ("NULL owner value");
	res = 1;
      }
    否则 如果 (owner == _destroyed_mutex)
      {
	paranoid_printf ("attempt to use destroyed mutex");
	res = 1;
      }
    否则 如果 (owner == _new_mutex || owner == _unlocked_mutex)
      res = 1;
    否则
      res = 0;
    返回 res;
}

#undef __getreent
外部 "C" 结构体 _reent *
__getreent ()
{
  返回 &_my_tls.local_clib;
}

外部 "C" 空
__cygwin_lock_init (_LOCK_T *lock)
{
  *lock = _LOCK_T_INITIALIZER;
}

外部 "C" 空
__cygwin_lock_init_recursive (_LOCK_T *lock)
{
  *lock = _LOCK_T_RECURSIVE_INITIALIZER;
}

外部 "C" 空
__cygwin_lock_fini (_LOCK_T *lock)
{
  pthread_mutex_destroy ((pthread_mutex_t*) lock);
}

外部 "C" 空
__cygwin_lock_lock (_LOCK_T *lock)
{
  paranoid_printf ("threadcount %d.  locking", MT_INTERFACE->threadcount);
  pthread_mutex_lock ((pthread_mutex_t*) lock);
}

外部 "C" 整数
__cygwin_lock_trylock (_LOCK_T *lock)
{
  返回 pthread_mutex_trylock ((pthread_mutex_t*) lock);
}


外部 "C" 空
__cygwin_lock_unlock (_LOCK_T *lock)
{
  pthread_mutex_unlock ((pthread_mutex_t*) lock);
  paranoid_printf ("threadcount %d.  unlocked", MT_INTERFACE->threadcount);
}

静态 内联 verifyable_object_state
verifyable_object_isvalid (空 常量 *objectptr, thread_magic_t magic,
			   空 *static_ptr1 = NULL,
			   空 *static_ptr2 = NULL,
			   空 *static_ptr3 = NULL)
{
  verifyable_object_state state = INVALID_OBJECT;

  __try
    {
      如果 (!objectptr || !(*(常量 字符 **) objectptr))
	__leave;

      verifyable_object **object = (verifyable_object **) objectptr;

      如果 ((static_ptr1 && *object == static_ptr1) ||
	  (static_ptr2 && *object == static_ptr2) ||
	  (static_ptr3 && *object == static_ptr3))
	state = VALID_STATIC_OBJECT;
      否则 如果 ((*object)->magic == magic)
	state = VALID_OBJECT;
    }
  __except (NO_ERROR) {}
  __endtry
  返回 state;
}

/* static members */
内联 布尔类型
pthread_attr::is_good_object (pthread_attr_t 常量 *attr)
{
  如果 (verifyable_object_isvalid (attr, PTHREAD_ATTR_MAGIC) != VALID_OBJECT)
    返回 假;
  返回 真;
}

内联 布尔类型
pthread_condattr::is_good_object (pthread_condattr_t 常量 *attr)
{
  如果 (verifyable_object_isvalid (attr, PTHREAD_CONDATTR_MAGIC) != VALID_OBJECT)
    返回 假;
  返回 真;
}

内联 布尔类型
pthread_rwlockattr::is_good_object (pthread_rwlockattr_t 常量 *attr)
{
  如果 (verifyable_object_isvalid (attr, PTHREAD_RWLOCKATTR_MAGIC) != VALID_OBJECT)
    返回 假;
  返回 真;
}

内联 布尔类型
pthread_key::is_good_object (pthread_key_t 常量 *key)
{
  如果 (verifyable_object_isvalid (key, PTHREAD_KEY_MAGIC) != VALID_OBJECT)
    返回 假;
  返回 真;
}

内联 布尔类型
pthread_spinlock::is_good_object (pthread_spinlock_t 常量 *mutex)
{
  如果 (verifyable_object_isvalid (mutex, PTHREAD_SPINLOCK_MAGIC) != VALID_OBJECT)
    返回 假;
  返回 真;
}

内联 布尔类型
pthread_mutex::is_good_object (pthread_mutex_t 常量 *mutex)
{
  如果 (verifyable_object_isvalid (mutex, PTHREAD_MUTEX_MAGIC) != VALID_OBJECT)
    返回 假;
  返回 真;
}

内联 布尔类型
pthread_mutex::is_initializer (pthread_mutex_t 常量 *mutex)
{
  如果 (verifyable_object_isvalid (mutex, PTHREAD_MUTEX_MAGIC,
				 PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP,
				 PTHREAD_NORMAL_MUTEX_INITIALIZER_NP,
				 PTHREAD_ERRORCHECK_MUTEX_INITIALIZER_NP) != VALID_STATIC_OBJECT)
    返回 假;
  返回 真;
}

内联 布尔类型
pthread_mutex::is_initializer_or_object (pthread_mutex_t 常量 *mutex)
{
  如果 (verifyable_object_isvalid (mutex, PTHREAD_MUTEX_MAGIC,
				 PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP,
				 PTHREAD_NORMAL_MUTEX_INITIALIZER_NP,
				 PTHREAD_ERRORCHECK_MUTEX_INITIALIZER_NP) == INVALID_OBJECT)
    返回 假;
  返回 真;
}

/* FIXME: Accommodate PTHREAD_MUTEX_ERRORCHECK */
内联 布尔类型
pthread_mutex::can_be_unlocked ()
{
  pthread_t self = pthread::self ();
  /* Check if the mutex is owned by the current thread and can be unlocked.
   * Also check for the ANONYMOUS owner to cover NORMAL mutexes as well. */
  布尔类型 res = type == PTHREAD_MUTEX_NORMAL || no_owner ()
	     || (recursion_counter == 1 && pthread::equal (owner, self));
  pthread_printf ("recursion_counter %u res %d", recursion_counter, res);
  返回 res;
}

内联 布尔类型
pthread_mutexattr::is_good_object (pthread_mutexattr_t 常量 * attr)
{
  如果 (verifyable_object_isvalid (attr, PTHREAD_MUTEXATTR_MAGIC) != VALID_OBJECT)
    返回 假;
  返回 真;
}

内联 布尔类型 属性 ((used))
pthread::is_good_object (pthread_t 常量 *thread)
{
  如果 (verifyable_object_isvalid (thread, PTHREAD_MAGIC) != VALID_OBJECT)
    返回 假;
  返回 真;
}

/* Thread synchronisation */
内联 布尔类型
pthread_cond::is_good_object (pthread_cond_t 常量 *cond)
{
  如果 (verifyable_object_isvalid (cond, PTHREAD_COND_MAGIC) != VALID_OBJECT)
    返回 假;
  返回 真;
}

内联 布尔类型
pthread_cond::is_initializer (pthread_cond_t 常量 *cond)
{
  如果 (verifyable_object_isvalid (cond, PTHREAD_COND_MAGIC, PTHREAD_COND_INITIALIZER) != VALID_STATIC_OBJECT)
    返回 假;
  返回 真;
}

内联 布尔类型
pthread_cond::is_initializer_or_object (pthread_cond_t 常量 *cond)
{
  如果 (verifyable_object_isvalid (cond, PTHREAD_COND_MAGIC, PTHREAD_COND_INITIALIZER) == INVALID_OBJECT)
    返回 假;
  返回 真;
}

内联 布尔类型
pthread_barrierattr::is_good_object (pthread_barrierattr_t 常量 *cond)
{
  如果 (verifyable_object_isvalid (cond, PTHREAD_BARRIERATTR_MAGIC)
      != VALID_OBJECT)
    返回 假;
  返回 真;
}

内联 布尔类型
pthread_barrier::is_good_object (pthread_barrier_t 常量 *cond)
{
  如果 (verifyable_object_isvalid (cond, PTHREAD_BARRIER_MAGIC) != VALID_OBJECT)
    返回 假;
  返回 真;
}

/* RW locks */
内联 布尔类型
pthread_rwlock::is_good_object (pthread_rwlock_t 常量 *rwlock)
{
  如果 (verifyable_object_isvalid (rwlock, PTHREAD_RWLOCK_MAGIC) != VALID_OBJECT)
    返回 假;
  返回 真;
}

内联 布尔类型
pthread_rwlock::is_initializer (pthread_rwlock_t 常量 *rwlock)
{
  如果 (verifyable_object_isvalid (rwlock, PTHREAD_RWLOCK_MAGIC, PTHREAD_RWLOCK_INITIALIZER) != VALID_STATIC_OBJECT)
    返回 假;
  返回 真;
}

内联 布尔类型
pthread_rwlock::is_initializer_or_object (pthread_rwlock_t 常量 *rwlock)
{
  如果 (verifyable_object_isvalid (rwlock, PTHREAD_RWLOCK_MAGIC, PTHREAD_RWLOCK_INITIALIZER) == INVALID_OBJECT)
    返回 假;
  返回 真;
}

内联 布尔类型
semaphore::is_good_object (sem_t 常量 * sem)
{
  如果 (verifyable_object_isvalid (sem, SEM_MAGIC) != VALID_OBJECT)
    返回 假;
  返回 真;
}

空
MTinterface::Init ()
{
  pthread_mutex::init_mutex ();
  pthread_cond::init_mutex ();
  pthread_rwlock::init_mutex ();
}

空
MTinterface::fixup_before_fork ()
{
  pthread_key::fixup_before_fork ();
  semaphore::fixup_before_fork ();
}

/* This function is called from a single threaded process */
空
MTinterface::fixup_after_fork ()
{
  pthread_key::fixup_after_fork ();

  threadcount = 0;
  pthread::init_mainthread ();

  pthread::fixup_after_fork ();
  pthread_mutex::fixup_after_fork ();
  pthread_cond::fixup_after_fork ();
  pthread_rwlock::fixup_after_fork ();
  semaphore::fixup_after_fork ();
}

/* pthread calls */

/* static methods */
空
pthread::init_mainthread ()
{
  pthread *thread = _my_tls.tid;
  如果 (!thread || thread == pthread_null::get_null_pthread ())
    {
      thread = 新建 pthread ();
      如果 (!thread)
	api_fatal ("failed to create mainthread object");
    }

  thread->set_tls_self_pointer ();
  thread->thread_id = GetCurrentThreadId ();
  如果 (!DuplicateHandle (GetCurrentProcess (), GetCurrentThread (),
			GetCurrentProcess (), &thread->win32_obj_id,
			0, FALSE, DUPLICATE_SAME_ACCESS))
    api_fatal ("failed to create mainthread handle");
  如果 (!thread->create_cancel_event ())
    api_fatal ("couldn't create cancel event for main thread");
  VerifyHandle (thread->win32_obj_id);
  /* Make sure the pthread mutex is recursive.  See comment in
     pthread::precreate (called only for subsequent pthreads)
     for a description. */
  thread->mutex.set_type (PTHREAD_MUTEX_RECURSIVE);
  thread->postcreate ();
}

pthread *
pthread::self ()
{
  pthread *thread = _my_tls.tid;
  如果 (!thread)
    {
      thread = pthread_null::get_null_pthread ();
      thread->set_tls_self_pointer ();
    }
  返回 thread;
}

空
pthread::set_tls_self_pointer ()
{
  cygtls = &_my_tls;
  _my_tls.tid = 这个;
}

List<pthread> pthread::threads;

/* member methods */
pthread::pthread ():verifyable_object (PTHREAD_MAGIC), win32_obj_id (0),
		    valid (假), suspended (假), canceled (假),
		    cancelstate (0), canceltype (0), cancel_event (0),
		    joiner (NULL), next (NULL), cleanup_stack (NULL)
{
  如果 (这个 != pthread_null::get_null_pthread ())
    threads.insert (这个);
  sigprocmask (SIG_SETMASK, NULL, &parent_sigmask);
}

pthread::~pthread ()
{
  如果 (win32_obj_id)
    CloseHandle (win32_obj_id);
  如果 (cancel_event)
    CloseHandle (cancel_event);

  如果 (这个 != pthread_null::get_null_pthread ())
    threads.remove (这个);
}

布尔类型
pthread::create_cancel_event ()
{
  cancel_event = ::CreateEvent (&sec_none_nih, 真, 假, NULL);
  如果 (!cancel_event)
    {
      system_printf ("couldn't create cancel event, %E");
      /* we need the event for correct behaviour */
      返回 假;
    }
  返回 真;
}

空
pthread::precreate (pthread_attr *newattr)
{
  pthread_mutex *verifyable_mutex_obj = &mutex;

  /* already running ? */
  如果 (win32_obj_id)
    返回;

  如果 (newattr)
    {
      attr.joinable = newattr->joinable;
      attr.contentionscope = newattr->contentionscope;
      attr.inheritsched = newattr->inheritsched;
      attr.schedparam = newattr->schedparam;
      attr.stackaddr = newattr->stackaddr;
      attr.stacksize = newattr->stacksize;
      attr.guardsize = newattr->guardsize;
    }

  如果 (!pthread_mutex::is_good_object (&verifyable_mutex_obj))
    {
      thread_printf ("New thread object access mutex is not valid. this %p",
		     这个);
      magic = 0;
      返回;
    }
  /* This mutex MUST be recursive.  Consider the following scenario:
     - The thread installs a cleanup handler.
     - The cleanup handler calls a function which itself installs a
       cleanup handler.
     - pthread_cancel is called for this thread.
     - The thread's cleanup handler is called under mutex lock condition.
     - The cleanup handler calls the subsequent function with cleanup handler.
     - The function runs to completion, so it calls pthread_cleanup_pop.
     - pthread_cleanup_pop calls pthread::pop_cleanup_handler which will again
       try to lock the mutex.
     - Deadlock. */
  mutex.set_type (PTHREAD_MUTEX_RECURSIVE);
  如果 (!create_cancel_event ())
    magic = 0;
}

布尔类型
pthread::create (空 *(*func) (空 *), pthread_attr *newattr,
		 空 *threadarg)
{
  布尔类型 retval;

  precreate (newattr);
  如果 (!magic)
    返回 假;

  function = func;
  arg = threadarg;

  mutex.lock ();
  /* stackaddr holds the uppermost stack address.  See the comments in
     pthread_attr_setstack and pthread_attr_setstackaddr for a description. */
  ULONG stacksize = attr.stacksize ?: get_rlimit_stack ();
  PVOID stackaddr = attr.stackaddr ? ((caddr_t) attr.stackaddr - stacksize)
				   : NULL;
  win32_obj_id = create_posix_thread (thread_init_wrapper, 这个, stackaddr,
				      stacksize, attr.guardsize, 0, &thread_id);

  如果 (!win32_obj_id)
    {
      thread_printf ("CreateThread failed: this %p, %E", 这个);
      magic = 0;
    }
  否则
    {
      postcreate ();
      当 (!cygtls)
	yield ();
    }
  retval = magic;
  mutex.unlock ();
  返回 retval;
}

空
pthread::postcreate ()
{
  valid = 真;

  InterlockedIncrement (&MT_INTERFACE->threadcount);

  /* Per POSIX the new thread inherits the sched priority from its caller
     thread if PTHREAD_INHERIT_SCHED is set.
     FIXME: set the priority appropriately for system contention scope */
  如果 (attr.inheritsched == PTHREAD_INHERIT_SCHED)
    attr.schedparam.sched_priority
	= sched_get_thread_priority (GetCurrentThread ());
  如果 (attr.schedparam.sched_priority)
    sched_set_thread_priority (win32_obj_id, attr.schedparam.sched_priority);
}

空
pthread::exit (空 *value_ptr)
{
  类 pthread *thread = 这个;
  _cygtls *tls = cygtls;	/* Save cygtls before deleting this. */

  // run cleanup handlers
  pop_all_cleanup_handlers ();

  pthread_key::run_all_destructors ();

  mutex.lock ();
  // cleanup if thread is in detached state and not joined
  如果 (equal (joiner, thread))
    删除 这个;
  否则
    {
      valid = 假;
      return_ptr = value_ptr;
      mutex.unlock ();
    }

  如果 (_my_tls.local_clib.__cleanup == _cygtls::cleanup_early)
    _my_tls.local_clib.__cleanup = NULL;
  _reclaim_reent (_REENT);

  如果 (InterlockedDecrement (&MT_INTERFACE->threadcount) == 0)
    ::exit (0);
  否则
    {
      如果 (tls == _main_tls)
	{
	  cygheap->find_tls (tls); /* Lock _main_tls mutex. */
	  _cygtls *dummy = (_cygtls *) malloc (大小 (_cygtls));
	  *dummy = *_main_tls;
	  _main_tls = dummy;
	  _main_tls->initialized = 0;
	}
      /* This also unlocks and closes the _main_tls mutex. */
      tls->remove (INFINITE);
      ExitThread (0);
    }
}

整数
pthread::cancel ()
{
  类 pthread *thread = 这个;
  类 pthread *self = pthread::self ();

  mutex.lock ();

  如果 (!valid)
    {
      mutex.unlock ();
      返回 0;
    }

  如果 (canceltype == PTHREAD_CANCEL_DEFERRED ||
      cancelstate == PTHREAD_CANCEL_DISABLE)
    {
      // cancel deferred
      mutex.unlock ();
      canceled = 真;
      SetEvent (cancel_event);
      返回 0;
    }
  否则 如果 (equal (thread, self))
    {
      mutex.unlock ();
      cancel_self ();
      返回 0; // Never reached
    }

  // cancel asynchronous
  SuspendThread (win32_obj_id);
  如果 (WaitForSingleObject (win32_obj_id, 0) == WAIT_TIMEOUT)
    {
      CONTEXT context;
      context.ContextFlags = CONTEXT_CONTROL;
      GetThreadContext (win32_obj_id, &context);
      /* The OS is not foolproof in terms of asynchronous thread cancellation
	 and tends to hang infinitely if we change the instruction pointer.
	 So just don't cancel asynchronously if the thread is currently
	 executing Windows code.  Rely on deferred cancellation in this case. */
      threadlist_t *tl_entry = cygheap->find_tls (cygtls);
      如果 (!cygtls->inside_kernel (&context))
	{
#if defined(__x86_64__)
	  /* Need to maintain the alignment of the stack pointer.
	     https://learn.microsoft.com/en-us/cpp/build/stack-usage?view=msvc-170
	     states,
	       "The stack will always be maintained 16-byte aligned,
		except within the prolog (for example, after the return
		address is pushed),",
	     that is, we need 16n + 8 byte alignment here because the stack
	     pointer must be maintaiined to the same alignment required by
	     the function prologue. Since the call instruction pushes the
	     return address (rip) onto the stack, which is 8 bytes,
	     an additional 8 bytes is required to emulate this behaviour.
	     However, we do not need to push return address itself, because
	     pthread::static_cancel_self() must not return. */
	  context.Rsp &= ~0x07UL;
	  如果 ((context.Rsp & 8) == 0)
	    context.Rsp -= 8;
	  context.Rip = (ULONG_PTR) pthread::static_cancel_self;
#else
#error unimplemented for this target
#endif
	  SetThreadContext (win32_obj_id, &context);
	}
      cygheap->unlock_tls (tl_entry);
    }
  mutex.unlock ();
  /* See above.  For instance, a thread which waits for a semaphore in sem_wait
     will call cygwait which in turn calls WFMO.  While this WFMO call
     is cancelable by setting the thread's cancel_event object, the OS
     apparently refuses to set the thread's context and continues to wait for
     the WFMO conditions.  This is *not* reflected in the return value of
     SetThreadContext or ResumeThread, btw.
     So, what we do here is to set the cancel_event as well to allow at least
     a deferred cancel. */
  canceled = 真;
  SetEvent (cancel_event);
  ResumeThread (win32_obj_id);

  返回 0;
}

/* TODO: Insert pthread_testcancel into the required functions.

   Here are the lists of required and optional functions per POSIX.1-2001
   and POSIX.1-2008. A star (*) indicates that the Cygwin function already
   is a cancellation point (aka "calls pthread_testcancel"), an o (o)
   indicates that the function is not implemented in Cygwin.

   Required cancellation points:

    * accept ()
    * aio_suspend ()
    * clock_nanosleep ()
    * close ()
    * connect ()
    * creat ()
    * fcntl () F_SETLKW
    * fdatasync ()
    * fsync ()
    o getmsg ()
    o getpmsg ()
    * lockf () F_LOCK
    * mq_receive ()
    * mq_send ()
    * mq_timedreceive ()
    * mq_timedsend ()
      msgrcv ()
      msgsnd ()
    * msync ()
    * nanosleep ()
    * open ()
    * openat ()
    * pause ()
    * poll ()
    * pread ()
    * pselect ()
    * pthread_cond_timedwait ()
    * pthread_cond_wait ()
    * pthread_join ()
    * pthread_testcancel ()
    o putmsg ()
    o putpmsg ()
    * pwrite ()
    * read ()
    * readv ()
    * recv ()
    * recvfrom ()
    * recvmsg ()
    * select ()
    * sem_timedwait ()
    * sem_wait ()
    * send ()
    * sendmsg ()
    * sendto ()
    * sigpause ()
    * sigsuspend ()
    * sigtimedwait ()
    * sigwait ()
    * sigwaitinfo ()
    * sleep ()
    * system ()
    * tcdrain ()
    * usleep ()
    * wait ()
    * wait3()
    o waitid ()
    * waitpid ()
    * write ()
    * writev ()

   Optional cancellation points:

      access ()
      asctime ()
      asctime_r ()
      catclose ()	Implemented externally: libcatgets
      catgets ()	Implemented externally: libcatgets
      catopen ()	Implemented externally: libcatgets
      chmod ()
      chown ()
      closedir ()
      closelog ()
      ctermid ()
      ctime ()
      ctime_r ()
      dbm_close ()	Implemented externally: libgdbm
      dbm_delete ()	Implemented externally: libgdbm
      dbm_fetch ()	Implemented externally: libgdbm
      dbm_nextkey ()	Implemented externally: libgdbm
      dbm_open ()	Implemented externally: libgdbm
      dbm_store ()	Implemented externally: libgdbm
      dlclose ()
      dlopen ()
      dprintf ()
      endgrent ()
      endhostent ()
    o endnetent ()
      endprotoent ()
      endpwent ()
      endservent ()
      endutxent ()
      faccessat ()
      fchmod ()
      fchmodat ()
      fchown ()
      fchownat ()
    * fclose ()
    * fcntl () (any value)
      fflush ()
      fgetc ()
      fgetpos ()
      fgets ()
      fgetwc ()
      fgetws ()
    o fmtmsg ()
      fopen ()
      fpathconf ()
      fprintf ()
      fputc ()
      fputs ()
      fputwc ()
      fputws ()
      fread ()
      freopen ()
      fscanf ()
      fseek ()
      fseeko ()
      fsetpos ()
      fstat ()
      fstatat ()
      ftell ()
      ftello ()
      ftw ()
      futimens ()
      fwprintf ()
      fwrite ()
      fwscanf ()
      getaddrinfo ()
      getc ()
      getc_unlocked ()
      getchar ()
      getchar_unlocked ()
      getcwd ()
    o getdate ()
      getdelim ()
      getgrent ()
      getgrgid ()
      getgrgid_r ()
      getgrnam ()
      getgrnam_r ()
      gethostbyaddr ()
      gethostbyname ()
      gethostent ()
      gethostid ()
      gethostname ()
      getline ()
      getlogin ()
      getlogin_r ()
      getnameinfo ()
    o getnetbyaddr ()
    o getnetbyname ()
    o getnetent ()
      getopt () (if opterr is nonzero)
      getprotobyname ()
      getprotobynumber ()
      getprotoent ()
      getpwent ()
    * getpwnam ()
    * getpwnam_r ()
    * getpwuid ()
    * getpwuid_r ()
      gets ()
      getservbyname ()
      getservbyport ()
      getservent ()
      getutxent ()
      getutxid ()
      getutxline ()
      getwc ()
      getwchar ()
      getwd ()
      glob ()
      iconv_close ()	Implemented externally: libiconv
      iconv_open ()	Implemented externally: libiconv
      ioctl ()
      link ()
      linkat ()
    * lio_listio ()
      localtime ()
      localtime_r ()
    * lockf ()
      lseek ()
      lstat ()
      mkdir ()
      mkdirat ()
      mkdtemp ()
      mkfifo ()
      mkfifoat ()
      mknod ()
      mknodat ()
      mkstemp ()
      mktime ()
      nftw ()
      opendir ()
      openlog ()
      pathconf ()
      pclose ()
      perror ()
      popen ()
      posix_fadvise ()
      posix_fallocate ()
      posix_madvise ()
      posix_openpt ()
      posix_spawn ()
      posix_spawnp ()
    o posix_trace_clear ()
    o posix_trace_close ()
    o posix_trace_create ()
    o posix_trace_create_withlog ()
    o posix_trace_eventtypelist_getnext_id ()
    o posix_trace_eventtypelist_rewind ()
    o posix_trace_flush ()
    o posix_trace_get_attr ()
    o posix_trace_get_filter ()
    o posix_trace_get_status ()
    o posix_trace_getnext_event ()
    o posix_trace_open ()
    o posix_trace_rewind ()
    o posix_trace_set_filter ()
    o posix_trace_shutdown ()
    o posix_trace_timedgetnext_event ()
    o posix_typed_mem_open ()
      printf ()
      psiginfo ()
      psignal ()
      pthread_rwlock_rdlock ()
    o pthread_rwlock_timedrdlock ()
    o pthread_rwlock_timedwrlock ()
      pthread_rwlock_wrlock ()
      putc ()
      putc_unlocked ()
      putchar ()
      putchar_unlocked ()
      puts ()
      pututxline ()
      putwc ()
      putwchar ()
      readdir ()
      readdir_r ()
      readlink ()
      readlinkat ()
      remove ()
      rename ()
      renameat ()
      rewind ()
      rewinddir ()
      scandir ()
      scanf ()
      seekdir ()
      semop ()
      setgrent ()
      sethostent ()
    o setnetent ()
      setprotoent ()
      setpwent ()
      setservent ()
      setutxent ()
      sigpause ()
      stat ()
      strerror ()
      strerror_r ()
      strftime ()
      symlink ()
      symlinkat ()
      sync ()
      syslog ()
      tmpfile ()
      tmpnam ()
      ttyname ()
      ttyname_r ()
      tzset ()
      ungetc ()
      ungetwc ()
      unlink ()
      unlinkat ()
      utime ()
      utimensat ()
      utimes ()
      vdprintf ()
      vfprintf ()
      vfwprintf ()
      vprintf ()
      vwprintf ()
      wcsftime ()
      wordexp ()
      wprintf ()
      wscanf ()

   An implementation may also mark other functions not specified in the
   standard as cancellation points.  In particular, an implementation is
   likely to mark any nonstandard function that may block as a
   cancellation point. */

空
pthread::testcancel ()
{
  如果 (cancelstate == PTHREAD_CANCEL_DISABLE)
    返回;

  /* We check for the canceled flag first.  This allows to use the
     pthread_testcancel function a lot without adding the overhead of
     an OS call.  Only if the thread is marked as canceled, we wait for
     cancel_event being really set, on the off-chance that pthread_cancel
     gets interrupted or terminated before calling SetEvent. */
  如果 (canceled && IsEventSignalled (cancel_event))
    cancel_self ();
}

/* Return cancel event handle if it exists *and* cancel is not disabled.
   This function is supposed to be used from other functions which are
   cancelable and need the cancel event in a WFMO call. */
HANDLE
pthread::get_cancel_event ()
{
  pthread_t thread = pthread::self ();

  返回 (thread && thread->cancel_event
	  && thread->cancelstate != PTHREAD_CANCEL_DISABLE)
	  ? thread->cancel_event : NULL;
}

空
pthread::static_cancel_self ()
{
  pthread::self ()->cancel_self ();
}

整数
pthread::setcancelstate (整数 state, 整数 *oldstate)
{
  如果 (state != PTHREAD_CANCEL_ENABLE && state != PTHREAD_CANCEL_DISABLE)
    返回 EINVAL;

  如果 (oldstate)
    *oldstate = cancelstate;
  cancelstate = state;

  返回 0;
}

整数
pthread::setcanceltype (整数 type, 整数 *oldtype)
{
  如果 (type != PTHREAD_CANCEL_DEFERRED && type != PTHREAD_CANCEL_ASYNCHRONOUS)
    返回 EINVAL;

  如果 (oldtype)
    *oldtype = canceltype;
  canceltype = type;

  返回 0;
}

空
pthread::push_cleanup_handler (__pthread_cleanup_handler *handler)
{
  如果 (这个 != self ())
    // TODO: do it?
    api_fatal ("Attempt to push a cleanup handler across threads");
  handler->next = cleanup_stack;
  cleanup_stack = handler;
}

空
pthread::pop_cleanup_handler (整数 常量 execute)
{
  如果 (这个 != self ())
    // TODO: send a signal or something to the thread ?
    api_fatal ("Attempt to execute a cleanup handler across threads");

  mutex.lock ();

  如果 (cleanup_stack != NULL)
    {
      __pthread_cleanup_handler *handler = cleanup_stack;

      如果 (execute)
	(*handler->function) (handler->arg);
      cleanup_stack = handler->next;
    }

  mutex.unlock ();
}

空
pthread::pop_all_cleanup_handlers ()
{
  /* We will no honor cancels since the thread is exiting.  */
  cancelstate = PTHREAD_CANCEL_DISABLE;

  当 (cleanup_stack != NULL)
    pop_cleanup_handler (1);
}

空
pthread::cancel_self ()
{
  /* Can someone explain why the pthread:: is needed here?  g++ complains
     without it. */
  pthread::exit (PTHREAD_CANCELED);
}

DWORD
pthread::get_thread_id ()
{
  返回 thread_id;
}

空
pthread::_fixup_after_fork ()
{
  /* set thread to not running if it is not the forking thread */
  如果 (这个 != pthread::self ())
    {
      magic = 0;
      valid = 假;
      win32_obj_id = NULL;
      canceled = 假;
      cancel_event = NULL;
    }
}

空
pthread::suspend_except_self ()
{
  如果 (valid && 这个 != pthread::self ())
    SuspendThread (win32_obj_id);
}

空
pthread::resume ()
{
  如果 (valid)
    ResumeThread (win32_obj_id);
}

/* instance members */

pthread_attr::pthread_attr ():verifyable_object (PTHREAD_ATTR_MAGIC),
joinable (PTHREAD_CREATE_JOINABLE), contentionscope (PTHREAD_SCOPE_PROCESS),
inheritsched (PTHREAD_INHERIT_SCHED), stackaddr (NULL), stacksize (0),
guardsize (wincap.def_guard_page_size ()), name (NULL)
{
  schedparam.sched_priority = 0;
}

pthread_attr::~pthread_attr ()
{
}

pthread_condattr::pthread_condattr ():verifyable_object
  (PTHREAD_CONDATTR_MAGIC), shared (PTHREAD_PROCESS_PRIVATE),
  clock_id (CLOCK_REALTIME)
{
}

pthread_condattr::~pthread_condattr ()
{
}

List<pthread_cond> pthread_cond::conds;

/* This is used for cond creation protection within a single process only */
fast_mutex NO_COPY pthread_cond::cond_initialization_lock;

/* We can only be called once.
   TODO: (no rush) use a non copied memory section to
   hold an initialization flag.  */
空
pthread_cond::init_mutex ()
{
  如果 (!cond_initialization_lock.init ())
    api_fatal ("Could not create win32 Mutex for pthread cond static initializer support.");
}

pthread_cond::pthread_cond (pthread_condattr *attr) :
  verifyable_object (PTHREAD_COND_MAGIC),
  shared (0), clock_id (CLOCK_REALTIME), waiting (0), pending (0),
  sem_wait (NULL), mtx_cond(NULL), next (NULL)
{
  pthread_mutex *verifyable_mutex_obj;

  如果 (attr)
    {
      clock_id = attr->clock_id;

      如果 (attr->shared != PTHREAD_PROCESS_PRIVATE)
	{
	  magic = 0;
	  返回;
	}
    }

  verifyable_mutex_obj = &mtx_in;
  如果 (!pthread_mutex::is_good_object (&verifyable_mutex_obj))
    {
      thread_printf ("Internal cond mutex is not valid. this %p", 这个);
      magic = 0;
      返回;
    }
  /*
   * Change the mutex type to NORMAL.
   * This mutex MUST be of type normal
  */
  mtx_in.set_type (PTHREAD_MUTEX_NORMAL);

  verifyable_mutex_obj = &mtx_out;
  如果 (!pthread_mutex::is_good_object (&verifyable_mutex_obj))
    {
      thread_printf ("Internal cond mutex is not valid. this %p", 这个);
      magic = 0;
      返回;
    }
  /* Change the mutex type to NORMAL to speed up mutex operations */
  mtx_out.set_type (PTHREAD_MUTEX_NORMAL);

  sem_wait = ::CreateSemaphore (&sec_none_nih, 0, INT32_MAX, NULL);
  如果 (!sem_wait)
    {
      pthread_printf ("CreateSemaphore failed. %E");
      magic = 0;
      返回;
    }

  conds.insert (这个);
}

pthread_cond::~pthread_cond ()
{
  如果 (sem_wait)
    CloseHandle (sem_wait);

  conds.remove (这个);
}

空
pthread_cond::unblock (常量 布尔类型 all)
{
  LONG releaseable;

  /*
   * Block outgoing threads (and avoid simultanous unblocks)
   */
  mtx_out.lock ();

  releaseable = waiting - pending;
  如果 (releaseable)
    {
      LONG released;

      如果 (!pending)
	{
	  /*
	   * Block incoming threads until all waiting threads are released.
	   */
	  mtx_in.lock ();

	  /*
	   * Calculate releaseable again because threads can enter until
	   * the semaphore has been taken, but they can not leave, therefore pending
	   * is unchanged and releaseable can only get higher
	   */
	  releaseable = waiting - pending;
	}

      released = all ? releaseable : 1;
      pending += released;
      /*
       * Signal threads
       */
      ::ReleaseSemaphore (sem_wait, released, NULL);
    }

  /*
   * And let the threads release.
   */
  mtx_out.unlock ();
}

整数
pthread_cond::wait (pthread_mutex_t mutex, PLARGE_INTEGER timeout)
{
  DWORD rv;

  mtx_in.lock ();
  如果 (InterlockedIncrement (&waiting) == 1)
    mtx_cond = mutex;
  否则 如果 (mtx_cond != mutex)
    {
      InterlockedDecrement (&waiting);
      mtx_in.unlock ();
      返回 EINVAL;
    }
  mtx_in.unlock ();

  /*
   * Release the mutex and wait on semaphore
   */
  ++mutex->condwaits;
  mutex->unlock ();

  rv = cygwait (sem_wait, timeout, cw_cancel | cw_sig_restart);

  mtx_out.lock ();

  如果 (rv != WAIT_OBJECT_0 && WaitForSingleObject (sem_wait, 0) == WAIT_OBJECT_0)
    /* Thread got cancelled ot timed out while a signalling is in progress.
       Set wait result back to signaled */
    rv = WAIT_OBJECT_0;

  InterlockedDecrement (&waiting);

  如果 (rv == WAIT_OBJECT_0 && --pending == 0)
    /*
     * All signaled threads are released,
     * new threads can enter Wait
     */
    mtx_in.unlock ();

  mtx_out.unlock ();

  mutex->lock ();
  --mutex->condwaits;

  如果 (rv == WAIT_CANCELED)
    pthread::static_cancel_self ();
  否则 如果 (rv == WAIT_TIMEOUT)
    返回 ETIMEDOUT;

  返回 0;
}

空
pthread_cond::_fixup_after_fork ()
{
  waiting = pending = 0;
  mtx_cond = NULL;

  /* Unlock eventually locked mutexes */
  mtx_in.unlock ();
  mtx_out.unlock ();

  sem_wait = ::CreateSemaphore (&sec_none_nih, 0, INT32_MAX, NULL);
  如果 (!sem_wait)
    api_fatal ("pthread_cond::_fixup_after_fork () failed to recreate win32 semaphore");
}

pthread_barrierattr::pthread_barrierattr ()
  : verifyable_object (PTHREAD_BARRIERATTR_MAGIC)
  , shared (PTHREAD_PROCESS_PRIVATE)
{
}

pthread_barrierattr::~pthread_barrierattr ()
{
}

pthread_barrier::pthread_barrier ()
  : verifyable_object (PTHREAD_BARRIER_MAGIC)
{
}

pthread_barrier::~pthread_barrier ()
{
}

pthread_rwlockattr::pthread_rwlockattr ():verifyable_object
  (PTHREAD_RWLOCKATTR_MAGIC), shared (PTHREAD_PROCESS_PRIVATE)
{
}

pthread_rwlockattr::~pthread_rwlockattr ()
{
}

List<pthread_rwlock> pthread_rwlock::rwlocks;

/* This is used for rwlock creation protection within a single process only */
fast_mutex NO_COPY pthread_rwlock::rwlock_initialization_lock;

/* We can only be called once.
   TODO: (no rush) use a non copied memory section to
   hold an initialization flag.  */
空
pthread_rwlock::init_mutex ()
{
  如果 (!rwlock_initialization_lock.init ())
    api_fatal ("Could not create win32 Mutex for pthread rwlock static initializer support.");
}

pthread_rwlock::pthread_rwlock (pthread_rwlockattr *attr) :
  verifyable_object (PTHREAD_RWLOCK_MAGIC),
  shared (0), waiting_readers (0), waiting_writers (0), writer (NULL),
  readers (NULL), readers_mx (), mtx (NULL), cond_readers (NULL), cond_writers (NULL),
  next (NULL)
{
  pthread_mutex *verifyable_mutex_obj = &mtx;
  pthread_cond *verifyable_cond_obj;

  如果 (!readers_mx.init ())
    {
      thread_printf ("Internal rwlock synchronisation mutex is not valid. this %p", 这个);
      magic = 0;
      返回;
    }

  如果 (attr)
    如果 (attr->shared != PTHREAD_PROCESS_PRIVATE)
      {
	magic = 0;
	返回;
      }

  如果 (!pthread_mutex::is_good_object (&verifyable_mutex_obj))
    {
      thread_printf ("Internal rwlock mutex is not valid. this %p", 这个);
      magic = 0;
      返回;
    }
  /* Change the mutex type to NORMAL to speed up mutex operations */
  mtx.set_type (PTHREAD_MUTEX_NORMAL);

  verifyable_cond_obj = &cond_readers;
  如果 (!pthread_cond::is_good_object (&verifyable_cond_obj))
    {
      thread_printf ("Internal rwlock readers cond is not valid. this %p", 这个);
      magic = 0;
      返回;
    }

  verifyable_cond_obj = &cond_writers;
  如果 (!pthread_cond::is_good_object (&verifyable_cond_obj))
    {
      thread_printf ("Internal rwlock writers cond is not valid. this %p", 这个);
      magic = 0;
      返回;
    }


  rwlocks.insert (这个);
}

pthread_rwlock::~pthread_rwlock ()
{
  rwlocks.remove (这个);
}

整数
pthread_rwlock::rdlock (PLARGE_INTEGER timeout)
{
  整数 result = 0;
  结构体 RWLOCK_READER *reader;

  mtx.lock ();

  reader = lookup_reader ();
  如果 (reader)
    {
      如果 (reader->n < UINT32_MAX)
	++reader->n;
      否则
	result = EAGAIN;
      跳转 DONE;
    }

  当 (writer || waiting_writers)
    {
      整数 ret;

      pthread_cleanup_push (pthread_rwlock::rdlock_cleanup, 这个);

      ++waiting_readers;
      ret = cond_readers.wait (&mtx, timeout);
      --waiting_readers;

      pthread_cleanup_pop (0);

      如果 (ret == ETIMEDOUT)
	{
	  result = ETIMEDOUT;
	  跳转 DONE;
	}
    }

  如果 ((reader = add_reader ()))
    ++reader->n;
  否则
    {
      result = EAGAIN;
      跳转 DONE;
    }

 DONE:
  mtx.unlock ();

  返回 result;
}

整数
pthread_rwlock::tryrdlock ()
{
  整数 result = 0;

  mtx.lock ();

  如果 (writer || waiting_writers)
    result = EBUSY;
  否则
    {
      RWLOCK_READER *reader = lookup_reader ();
      如果 (!reader)
	reader = add_reader ();
      如果 (reader && reader->n < UINT32_MAX)
	++reader->n;
      否则
	result = EAGAIN;
    }

  mtx.unlock ();

  返回 result;
}

整数
pthread_rwlock::wrlock (PLARGE_INTEGER timeout)
{
  整数 result = 0;
  pthread_t self = pthread::self ();

  mtx.lock ();

  如果 (writer == self || lookup_reader ())
    {
      result = EDEADLK;
      跳转 DONE;
    }

  当 (writer || readers)
    {
      整数 ret;

      pthread_cleanup_push (pthread_rwlock::wrlock_cleanup, 这个);

      ++waiting_writers;
      ret = cond_writers.wait (&mtx, timeout);
      --waiting_writers;

      pthread_cleanup_pop (0);

      如果 (ret == ETIMEDOUT)
	{
	  result = ETIMEDOUT;
	  跳转 DONE;
	}
    }

  writer = self;

 DONE:
  mtx.unlock ();

  返回 result;
}

整数
pthread_rwlock::trywrlock ()
{
  整数 result = 0;
  pthread_t self = pthread::self ();

  mtx.lock ();

  如果 (writer || readers)
    result = EBUSY;
  否则
    writer = self;

  mtx.unlock ();

  返回 result;
}

整数
pthread_rwlock::unlock ()
{
  整数 result = 0;

  mtx.lock ();

  如果 (writer)
    {
      如果 (writer != pthread::self ())
	{
	  result = EPERM;
	  跳转 DONE;
	}

      writer = NULL;
    }
  否则
    {
      结构体 RWLOCK_READER *reader = lookup_reader ();

      如果 (!reader)
	{
	  result = EPERM;
	  跳转 DONE;
	}
      如果 (--reader->n > 0)
	跳转 DONE;

      remove_reader (reader);
      删除 reader;
    }

  release ();

 DONE:
  mtx.unlock ();

  返回 result;
}

pthread_rwlock::RWLOCK_READER *
pthread_rwlock::add_reader ()
{
  RWLOCK_READER *rd = 新建 RWLOCK_READER;
  如果 (rd)
    List_insert_nolock (readers, rd);
  返回 rd;
}

空
pthread_rwlock::remove_reader (结构体 RWLOCK_READER *rd)
{
  List_remove (readers_mx, readers, rd);
}

结构体 pthread_rwlock::RWLOCK_READER *
pthread_rwlock::lookup_reader ()
{
  readers_mx.lock ();
  pthread_t thread = pthread::self ();

  结构体 RWLOCK_READER *cur = readers;

  当 (cur && cur->thread != thread)
    cur = cur->next;

  readers_mx.unlock ();

  返回 cur;
}

空
pthread_rwlock::rdlock_cleanup (空 *arg)
{
  pthread_rwlock *rwlock = (pthread_rwlock *) arg;

  --(rwlock->waiting_readers);
  rwlock->release ();
  rwlock->mtx.unlock ();
}

空
pthread_rwlock::wrlock_cleanup (空 *arg)
{
  pthread_rwlock *rwlock = (pthread_rwlock *) arg;

  --(rwlock->waiting_writers);
  rwlock->release ();
  rwlock->mtx.unlock ();
}

空
pthread_rwlock::_fixup_after_fork ()
{
  pthread_t self = pthread::self ();
  结构体 RWLOCK_READER **temp = &readers;

  waiting_readers = 0;
  waiting_writers = 0;

  如果 (!readers_mx.init ())
    api_fatal ("pthread_rwlock::_fixup_after_fork () failed to recreate mutex");

  /* Unlock eventually locked mutex */
  mtx.unlock ();
  /*
   * Remove all readers except self
   */
  当 (*temp)
    {
      如果 ((*temp)->thread == self)
	temp = &((*temp)->next);
      否则
	{
	  结构体 RWLOCK_READER *cur = *temp;
	  *temp = (*temp)->next;
	  删除 cur;
	}
    }
}

/* pthread_key */
/* static members */
/* This stores pthread_key information across fork() boundaries */
List<pthread_key> pthread_key::keys;

/* non-static members */

pthread_key::pthread_key (空 (*aDestructor) (空 *)):verifyable_object (PTHREAD_KEY_MAGIC), destructor (aDestructor)
{
  tls_index = TlsAlloc ();
  如果 (tls_index == TLS_OUT_OF_INDEXES)
    magic = 0;
  否则
    keys.insert (这个);
}

pthread_key::~pthread_key ()
{
  /* We may need to make the list code lock the list during operations
   */
  如果 (magic != 0)
    {
      keys.remove (这个);
      TlsFree (tls_index);
    }
}

空
pthread_key::_fixup_before_fork ()
{
  fork_buf = get ();
}

空
pthread_key::_fixup_after_fork ()
{
  tls_index = TlsAlloc ();
  如果 (tls_index == TLS_OUT_OF_INDEXES)
    api_fatal ("pthread_key::recreate_key_from_buffer () failed to reallocate Tls storage");
  set (fork_buf);
}

布尔类型 pthread_key::iterate_dtors_once_more;

空
pthread_key::run_destructor ()
{
  如果 (destructor)
    {
      空 *oldValue = get ();
      如果 (oldValue)
	{
	  set (NULL);
	  destructor (oldValue);
	  如果 (get ())
	    iterate_dtors_once_more = 真;
	}
    }
}

/* pshared mutexs */

/* static members */

List<pthread_mutex> pthread_mutex::mutexes;

/* This is used for mutex creation protection within a single process only */
fast_mutex NO_COPY pthread_mutex::mutex_initialization_lock;

空
pthread_mutex::init_mutex ()
{
  如果 (!mutex_initialization_lock.init ())
    api_fatal ("Could not create win32 Mutex for pthread mutex static initializer support.");
}

pthread_mutex::pthread_mutex (pthread_mutexattr *attr) :
  verifyable_object (0),	/* set magic to zero initially */
  lock_counter (0),
  win32_obj_id (NULL), owner (_new_mutex),
#ifdef DEBUGGING
  tid (0),
#endif
  recursion_counter (0), condwaits (0),
  type (PTHREAD_MUTEX_NORMAL),
  pshared (PTHREAD_PROCESS_PRIVATE)
{
  win32_obj_id = ::CreateEvent (&sec_none_nih, 假, 假, NULL);
  如果 (!win32_obj_id)
    返回;
  /*attr checked in the C call */
  如果 (!attr)
    /* handled in the caller */;
  否则 如果 (attr->pshared != PTHREAD_PROCESS_SHARED)
    type = attr->mutextype;
  否则
    返回;		/* Not implemented */

  magic = PTHREAD_MUTEX_MAGIC;
  mutexes.insert (这个);
}

pthread_mutex::~pthread_mutex ()
{
  如果 (win32_obj_id)
    {
      CloseHandle (win32_obj_id);
      win32_obj_id = NULL;
    }

  mutexes.remove (这个);
  owner = _destroyed_mutex;
  magic = 0;
}

整数
pthread_mutex::lock (PLARGE_INTEGER timeout)
{
  pthread_t self = ::pthread_self ();
  整数 result = 0;

  如果 (InterlockedIncrement (&lock_counter) == 1)
    set_owner (self);
  否则 如果 (type == PTHREAD_MUTEX_NORMAL /* potentially causes deadlock */
	   || !pthread::equal (owner, self))
    {
      如果 (cygwait (win32_obj_id, timeout, cw_sig | cw_sig_restart)
	  != WAIT_TIMEOUT)
	set_owner (self);
      否则
	{
	  InterlockedDecrement (&lock_counter);
	  result = ETIMEDOUT;
	}
    }
  否则
    {
      InterlockedDecrement (&lock_counter);
      如果 (type == PTHREAD_MUTEX_RECURSIVE)
	result = lock_recursive ();
      否则
	result = EDEADLK;
    }

  pthread_printf ("mutex %p, self %p, owner %p, lock_counter %d, recursion_counter %u",
		  这个, self, owner, lock_counter, recursion_counter);
  返回 result;
}

整数
pthread_mutex::unlock ()
{
  整数 res = 0;
  pthread_t self = ::pthread_self ();
  如果 (type == PTHREAD_MUTEX_NORMAL)
    /* no error checking */;
  否则 如果 (no_owner ())
    res = type == PTHREAD_MUTEX_ERRORCHECK ? EPERM : 0;
  否则 如果 (!pthread::equal (owner, self))
    res = EPERM;
  如果 (!res && recursion_counter > 0 && --recursion_counter == 0)
    /* Don't try to unlock anything if recursion_counter == 0.
       This means the mutex was never locked or that we've forked. */
    {
      owner = (pthread_t) _unlocked_mutex;
#ifdef DEBUGGING
      tid = 0;		// thread-id
#endif
      如果 (InterlockedDecrement (&lock_counter))
	::SetEvent (win32_obj_id); // Another thread is waiting
      res = 0;
    }

  pthread_printf ("mutex %p, owner %p, self %p, lock_counter %d, recursion_counter %u, type %d, res %d",
		  这个, owner, self, lock_counter, recursion_counter, type, res);
  返回 res;
}

整数
pthread_mutex::trylock ()
{
  pthread_t self = ::pthread_self ();
  整数 result = 0;

  如果 (InterlockedCompareExchange (&lock_counter, 1, 0) == 0)
    set_owner (self);
  否则 如果 (type == PTHREAD_MUTEX_RECURSIVE && pthread::equal (owner, self))
    result = lock_recursive ();
  否则
    result = EBUSY;

  返回 result;
}

整数
pthread_mutex::destroy ()
{
  如果 (condwaits || trylock ())
    // Do not destroy a condwaited or locked mutex
    返回 EBUSY;
  否则 如果 (recursion_counter > 1)
    {
      // Do not destroy a recursive locked mutex
      recursion_counter--;
      返回 EBUSY;
    }

  删除 这个;
  返回 0;
}

空
pthread_mutex::_fixup_after_fork ()
{
  pthread_printf ("mutex %p", 这个);
  如果 (pshared != PTHREAD_PROCESS_PRIVATE)
    api_fatal ("pthread_mutex::_fixup_after_fork () doesn't understand PROCESS_SHARED mutex's");

  /* All waiting threads are gone after a fork */
  recursion_counter = 0;
  lock_counter = 0;
  condwaits = 0;
#ifdef DEBUGGING
  tid = 0xffffffff;	/* Don't know the tid after a fork */
#endif
  win32_obj_id = ::CreateEvent (&sec_none_nih, 假, 假, NULL);
  如果 (!win32_obj_id)
    api_fatal ("pthread_mutex::_fixup_after_fork () failed to recreate win32 event for mutex");
}

pthread_mutexattr::pthread_mutexattr ():verifyable_object (PTHREAD_MUTEXATTR_MAGIC),
pshared (PTHREAD_PROCESS_PRIVATE), mutextype (PTHREAD_MUTEX_NORMAL)
{
}

pthread_mutexattr::~pthread_mutexattr ()
{
}

/* pshared spinlocks

   The infrastructure is provided by the underlying pthread_mutex class.
   The rest is a simplification implementing spin locking. */

pthread_spinlock::pthread_spinlock (整数 pshared) :
  pthread_mutex (NULL)
{
  magic = PTHREAD_SPINLOCK_MAGIC;
  set_type (PTHREAD_MUTEX_NORMAL);
  set_shared (pshared);
}

整数
pthread_spinlock::lock ()
{
  pthread_t self = ::pthread_self ();
  整数 result = -1;
  无符号 spins = 0;

  /*
    We want to spin using 'pause' instruction on multi-core system but we
    want to avoid this on single-core systems.

    The limit of 1000 spins is semi-arbitrary. Microsoft suggests (in their
    InitializeCriticalSectionAndSpinCount documentation on MSDN) they are
    using spin count limit 4000 for their heap manager critical
    sections. Other source suggest spin count as small as 200 for fast path
    of mutex locking.
   */
  无符号 常量 FAST_SPINS_LIMIT = wincap.cpu_count () != 1 ? 1000 : 0;

  做
    {
      如果 (InterlockedExchange (&lock_counter, 1) == 0)
	{
	  set_owner (self);
	  result = 0;
	}
      否则 如果 (unlikely(pthread::equal (owner, self)))
	result = EDEADLK;
      否则 如果 (spins < FAST_SPINS_LIMIT)
        {
          ++spins;
          __asm__ 易变 ("pause":::);
        }
      否则
	{
	  /* Minimal timeout to minimize CPU usage while still spinning. */
	  LARGE_INTEGER timeout;
	  timeout.QuadPart = -10000LL;
	  /* FIXME: no cancel? */
	  cygwait (win32_obj_id, &timeout, cw_sig);
	}
    }
  当 (result == -1);
  pthread_printf ("spinlock %p, self %p, owner %p", 这个, self, owner);
  返回 result;
}

整数
pthread_spinlock::unlock ()
{
  pthread_t self = ::pthread_self ();
  整数 result = 0;

  如果 (!pthread::equal (owner, self))
    result = EPERM;
  否则
    {
      owner = (pthread_t) _unlocked_mutex;
#ifdef DEBUGGING
      tid = 0;		// thread-id
#endif
      InterlockedExchange (&lock_counter, 0);
      ::SetEvent (win32_obj_id);
      result = 0;
    }
  pthread_printf ("spinlock %p, owner %p, self %p, res %d",
		  这个, owner, self, result);
  返回 result;
}

DWORD
pthread::thread_init_wrapper (空 *arg)
{
  exception protect;
  pthread *thread = (pthread *) arg;
  /* This *must* be set prior to calling set_tls_self_pointer or there is
     a race with the signal processing code which may miss the signal mask
     settings. */
  _my_tls.sigmask = thread->parent_sigmask;
  thread->set_tls_self_pointer ();

  // Give thread default name
  SetThreadName (GetCurrentThreadId (), program_invocation_short_name);

  thread->mutex.lock ();

  // if thread is detached force cleanup on exit
  如果 (thread->attr.joinable == PTHREAD_CREATE_DETACHED && thread->joiner == NULL)
    thread->joiner = thread;
  thread->mutex.unlock ();

  debug_printf ("tid %p", &_my_tls);
  thread_printf ("started thread %p %p %p %p %p %p", arg, &_my_tls.local_clib,
		 _impure_ptr, thread, thread->function, thread->arg);

  // call the user's thread
  空 *ret = thread->function (thread->arg);

  thread->exit (ret);

  返回 0;	// just for show.  Never returns.
}

无符号 长整型
pthread::getsequence_np ()
{
  返回 get_thread_id ();
}

整数
pthread::create (pthread_t *thread, 常量 pthread_attr_t *attr,
		  空 *(*start_routine) (空 *), 空 *arg)
{
  如果 (attr && !pthread_attr::is_good_object (attr))
    返回 EINVAL;

  *thread = 新建 pthread ();
  如果 (!(*thread)->create (start_routine, attr ? *attr : NULL, arg))
    {
      删除 (*thread);
      *thread = NULL;
      返回 EAGAIN;
    }

  返回 0;
}

整数
pthread::once (pthread_once_t *once_control, 空 (*init_routine) (空))
{
  /* Sign bit of once_control->state is used as done flag.
     Similarly, the next significant bit is used as destroyed flag. */
  常量 int32_t DONE = 0x80000000;
  常量 int32_t  DESTROYED = 0x40000000;
  断言 (大小 (once_control->state) >= 大小 (int32_t));
  断言 (大小 (once_control->state) == 大小 (LONG));
  如果 (once_control->state & DONE)
    返回 0;

  /* The type of &once_control->state is int *, which is compatible with
     LONG * (that is the type of the pointer argument of InterlockedXxx()). */
  如果 ((InterlockedIncrement (&once_control->state) & DONE) == 0)
    {
      pthread_mutex_lock (&once_control->mutex);
      如果 (!(once_control->state & DONE))
	{
	  init_routine ();
	  InterlockedOr (&once_control->state, DONE);
	}
      pthread_mutex_unlock (&once_control->mutex);
    }
  InterlockedDecrement (&once_control->state);
  如果 (InterlockedCompareExchange (&once_control->state,
				  DONE | DESTROYED, DONE) == DONE)
    pthread_mutex_destroy (&once_control->mutex);
  返回 0;
}

整数
pthread::cancel (pthread_t thread)
{
  如果 (!is_good_object (&thread))
    返回 ESRCH;

  返回 thread->cancel ();
}

空
pthread::atforkprepare ()
{
  callback *cb = MT_INTERFACE->pthread_prepare;
  当 (cb)
    {
      cb->cb ();
      cb = cb->next;
    }

  __fp_lock_all ();

  MT_INTERFACE->fixup_before_fork ();
}

空
pthread::atforkparent ()
{
  __fp_unlock_all ();

  callback *cb = MT_INTERFACE->pthread_parent;
  当 (cb)
    {
      cb->cb ();
      cb = cb->next;
    }
}

空
pthread::atforkchild ()
{
  MT_INTERFACE->fixup_after_fork ();

  __fp_unlock_all ();

  callback *cb = MT_INTERFACE->pthread_child;
  当 (cb)
    {
      cb->cb ();
      cb = cb->next;
    }
}

/* Register a set of functions to run before and after fork.
   prepare calls are called in LI-FC order.
   parent and child calls are called in FI-FC order.  */
整数
pthread::atfork (空 (*prepare)(空), 空 (*parent)(空), 空 (*child)(空))
{
  callback *prepcb = NULL, *parentcb = NULL, *childcb = NULL;
  如果 (prepare)
    {
      prepcb = 新建 callback;
      如果 (!prepcb)
	返回 ENOMEM;
    }
  如果 (parent)
    {
      parentcb = 新建 callback;
      如果 (!parentcb)
	{
	  如果 (prepcb)
	    删除 prepcb;
	  返回 ENOMEM;
	}
    }
  如果 (child)
    {
      childcb = 新建 callback;
      如果 (!childcb)
	{
	  如果 (prepcb)
	    删除 prepcb;
	  如果 (parentcb)
	    删除 parentcb;
	  返回 ENOMEM;
	}
    }

  如果 (prepcb)
  {
    prepcb->cb = prepare;
    List_insert_nolock (MT_INTERFACE->pthread_prepare, prepcb);
  }
  如果 (parentcb)
  {
    parentcb->cb = parent;
    callback **t = &MT_INTERFACE->pthread_parent;
    当 (*t)
      t = &(*t)->next;
    /* t = pointer to last next in the list */
    List_insert_nolock (*t, parentcb);
  }
  如果 (childcb)
  {
    childcb->cb = child;
    callback **t = &MT_INTERFACE->pthread_child;
    当 (*t)
      t = &(*t)->next;
    /* t = pointer to last next in the list */
    List_insert_nolock (*t, childcb);
  }
  返回 0;
}

整数
pthread::join (pthread_t *thread, 空 **return_val, PLARGE_INTEGER timeout)
{
   pthread_t joiner = self ();

   joiner->testcancel ();

   // Initialize return val with NULL
   如果 (return_val)
     *return_val = NULL;

   如果 (!is_good_object (&joiner))
     返回 EINVAL;

  如果 (!is_good_object (thread))
    返回 ESRCH;

  如果 (equal (*thread,joiner))
    返回 EDEADLK;

  (*thread)->mutex.lock ();

  如果 ((*thread)->attr.joinable == PTHREAD_CREATE_DETACHED)
    {
      (*thread)->mutex.unlock ();
      返回 EINVAL;
    }
  否则
    {
      (*thread)->joiner = joiner;
      (*thread)->attr.joinable = PTHREAD_CREATE_DETACHED;
      (*thread)->mutex.unlock ();

      开关 (cygwait ((*thread)->win32_obj_id, timeout,
		       cw_sig | cw_sig_restart | cw_cancel))
	{
	情况 WAIT_OBJECT_0:
	  如果 (return_val)
	    *return_val = (*thread)->return_ptr;
	  删除 (*thread);
	  中断;
	情况 WAIT_CANCELED:
	  // set joined thread back to joinable since we got canceled
	  (*thread)->joiner = NULL;
	  (*thread)->attr.joinable = PTHREAD_CREATE_JOINABLE;
	  joiner->cancel_self ();
	  // never reached
	  中断;
	情况 WAIT_TIMEOUT:
	  // set joined thread back to joinable since we got canceled
	  (*thread)->joiner = NULL;
	  (*thread)->attr.joinable = PTHREAD_CREATE_JOINABLE;
	  返回 (timeout && timeout->QuadPart == 0LL) ? EBUSY : ETIMEDOUT;
	默认:
	  // should never happen
	  返回 EINVAL;
	}
    }

  返回 0;
}

整数
pthread::detach (pthread_t *thread)
{
  如果 (!is_good_object (thread))
    返回 ESRCH;

  (*thread)->mutex.lock ();
  如果 ((*thread)->attr.joinable == PTHREAD_CREATE_DETACHED)
    {
      (*thread)->mutex.unlock ();
      返回 EINVAL;
    }

  // check if thread is still alive
  如果 ((*thread)->valid && WaitForSingleObject ((*thread)->win32_obj_id, 0) == WAIT_TIMEOUT)
    {
      // force cleanup on exit
      (*thread)->joiner = *thread;
      (*thread)->attr.joinable = PTHREAD_CREATE_DETACHED;
      (*thread)->mutex.unlock ();
    }
  否则
    {
      // thread has already terminated.
      (*thread)->mutex.unlock ();
      删除 (*thread);
    }

  返回 0;
}

整数
pthread::suspend (pthread_t *thread)
{
  如果 (!is_good_object (thread))
    返回 ESRCH;

  如果 ((*thread)->suspended == 假)
    {
      (*thread)->suspended = 真;
      SuspendThread ((*thread)->win32_obj_id);
    }

  返回 0;
}


整数
pthread::resume (pthread_t *thread)
{
  如果 (!is_good_object (thread))
    返回 ESRCH;

  如果 ((*thread)->suspended == 真)
    ResumeThread ((*thread)->win32_obj_id);
  (*thread)->suspended = 假;

  返回 0;
}

静态 内联 整数
pthread_convert_abstime (clockid_t clock_id, 常量 结构体 timespec *abstime,
			 PLARGE_INTEGER timeout)
{
  结构体 timespec tp;

  /* According to SUSv3, the abstime value must be checked for validity. */
  如果 (!valid_timespec (*abstime))
    返回 EINVAL;

  /* Check for immediate timeout before converting */
  clock_gettime (clock_id, &tp);
  如果 (tp.tv_sec > abstime->tv_sec
      || (tp.tv_sec == abstime->tv_sec
	  && tp.tv_nsec > abstime->tv_nsec))
    返回 ETIMEDOUT;

  timeout->QuadPart = abstime->tv_sec * NS100PERSEC
		     + (abstime->tv_nsec + (NSPERSEC/NS100PERSEC) - 1)
		       / (NSPERSEC/NS100PERSEC);
  开关 (clock_id)
    {
    情况 CLOCK_REALTIME_COARSE:
    情况 CLOCK_REALTIME:
      timeout->QuadPart += FACTOR;
      中断;
    默认:
      /* other clocks must be handled as relative timeout */
      timeout->QuadPart -= tp.tv_sec * NS100PERSEC + tp.tv_nsec
			   / (NSPERSEC/NS100PERSEC);
      timeout->QuadPart *= -1LL;
      中断;
    }
  返回 0;
}

整数
pthread_cond::init (pthread_cond_t *cond, 常量 pthread_condattr_t *attr)
{
  pthread_cond_t new_cond;

  如果 (attr && !pthread_condattr::is_good_object (attr))
    返回 EINVAL;

  cond_initialization_lock.lock ();

  new_cond = 新建 pthread_cond (attr ? (*attr) : NULL);
  如果 (!is_good_object (&new_cond))
    {
      删除 new_cond;
      cond_initialization_lock.unlock ();
      返回 EAGAIN;
    }

  整数 ret = 0;

  __try
    {
      *cond = new_cond;
    }
  __except (NO_ERROR)
    {
      删除 new_cond;
      ret = EINVAL;
    }
  __endtry
  cond_initialization_lock.unlock ();
  返回 ret;
}

整数
pthread_rwlock::init (pthread_rwlock_t *rwlock, 常量 pthread_rwlockattr_t *attr)
{
  pthread_rwlock_t new_rwlock;

  如果 (attr && !pthread_rwlockattr::is_good_object (attr))
    返回 EINVAL;

  rwlock_initialization_lock.lock ();

  new_rwlock = 新建 pthread_rwlock (attr ? (*attr) : NULL);
  如果 (!is_good_object (&new_rwlock))
    {
      删除 new_rwlock;
      rwlock_initialization_lock.unlock ();
      返回 EAGAIN;
    }

  整数 ret = 0;

  __try
    {
      *rwlock = new_rwlock;
    }
  __except (NO_ERROR)
    {
      删除 new_rwlock;
      ret = EINVAL;
    }
  __endtry
  rwlock_initialization_lock.unlock ();
  返回 ret;
}

/* Mutexes  */

整数
pthread_mutex::init (pthread_mutex_t *mutex,
		     常量 pthread_mutexattr_t *attr,
		     常量 pthread_mutex_t initializer)
{
  如果 (attr && !pthread_mutexattr::is_good_object (attr))
    返回 EINVAL;

  mutex_initialization_lock.lock ();
  如果 (initializer == NULL || pthread_mutex::is_initializer (mutex))
    {
      pthread_mutex_t new_mutex = 新建 pthread_mutex (attr ? (*attr) : NULL);
      如果 (!is_good_object (&new_mutex))
	{
	  删除 new_mutex;
	  mutex_initialization_lock.unlock ();
	  返回 EAGAIN;
	}

      如果 (!attr && initializer)
	{
	  如果 (initializer == PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP)
	    new_mutex->type = PTHREAD_MUTEX_RECURSIVE;
	  否则 如果 (initializer == PTHREAD_NORMAL_MUTEX_INITIALIZER_NP)
	    new_mutex->type = PTHREAD_MUTEX_NORMAL;
	  否则 如果 (initializer == PTHREAD_ERRORCHECK_MUTEX_INITIALIZER_NP)
	    new_mutex->type = PTHREAD_MUTEX_ERRORCHECK;
	}

      __try
	{
	  *mutex = new_mutex;
	}
      __except (NO_ERROR)
	{
	  删除 new_mutex;
	  mutex_initialization_lock.unlock ();
	  返回 EINVAL;
	}
      __endtry
    }
  mutex_initialization_lock.unlock ();
  pthread_printf ("*mutex %p, attr %p, initializer %p", *mutex, attr, initializer);

  返回 0;
}

/* Spinlocks  */

整数
pthread_spinlock::init (pthread_spinlock_t *spinlock, 整数 pshared)
{
  pthread_spinlock_t new_spinlock = 新建 pthread_spinlock (pshared);
  如果 (!is_good_object (&new_spinlock))
    {
      删除 new_spinlock;
      返回 EAGAIN;
    }

  __try
    {
      *spinlock = new_spinlock;
    }
  __except (NO_ERROR)
    {
      删除 new_spinlock;
      返回 EINVAL;
    }
  __endtry
  pthread_printf ("*spinlock %p, pshared %d", *spinlock, pshared);
  返回 0;
}

/* Semaphores */

List<semaphore> semaphore::semaphores;

semaphore::semaphore (整数 pshared, 无符号 整数 value)
: verifyable_object (SEM_MAGIC),
  shared (pshared),
  currentvalue (-1),
  startvalue (value),
  fd (-1),
  hash (0ULL),
  sem (NULL)
{
  SECURITY_ATTRIBUTES sa = (pshared != PTHREAD_PROCESS_PRIVATE)
			   ? sec_all : sec_none_nih;
  这个->win32_obj_id = ::CreateSemaphore (&sa, value, INT32_MAX, NULL);
  如果 (!这个->win32_obj_id)
    magic = 0;

  semaphores.insert (这个);
}

semaphore::semaphore (无符号 长整型 长整型 shash, LUID sluid, 整数 sfd,
		      sem_t *ssem, 整数 oflag, mode_t mode, 无符号 整数 value)
: verifyable_object (SEM_MAGIC),
  shared (PTHREAD_PROCESS_SHARED),
  currentvalue (-1),		/* Unused for named semaphores. */
  startvalue (value),
  fd (sfd),
  hash (shash),
  luid (sluid),
  sem (ssem)
{
  字符 name[MAX_PATH];

  __small_sprintf (name, "semaphore/%016X%08x%08x",
		   hash, luid.HighPart, luid.LowPart);
  这个->win32_obj_id = ::CreateSemaphore (&sec_all, value, INT32_MAX, name);
  如果 (!这个->win32_obj_id)
    magic = 0;
  如果 (GetLastError () == ERROR_ALREADY_EXISTS && (oflag & O_EXCL))
    {
      __seterrno ();
      CloseHandle (这个->win32_obj_id);
      magic = 0;
    }

  semaphores.insert (这个);
}

semaphore::~semaphore ()
{
  如果 (win32_obj_id)
    CloseHandle (win32_obj_id);

  semaphores.remove (这个);
}

空
semaphore::_post ()
{
  LONG dummy;
  ReleaseSemaphore (win32_obj_id, 1, &dummy);
}

整数
semaphore::_getvalue (整数 *sval)
{
  NTSTATUS status;
  SEMAPHORE_BASIC_INFORMATION sbi;

  status = NtQuerySemaphore (win32_obj_id, SemaphoreBasicInformation, &sbi,
			     大小 sbi, NULL);
  整数 res;
  如果 (NT_SUCCESS (status))
    {
      *sval = sbi.CurrentCount;
      res = 0;
    }
  否则
    {
      *sval = startvalue;
      __seterrno_from_nt_status (status);
      res = -1;
    }
  返回 res;
}

整数
semaphore::_trywait ()
{
  /* FIXME: signals should be able to interrupt semaphores...
    We probably need WaitForMultipleObjects here.  */
  如果 (WaitForSingleObject (win32_obj_id, 0) == WAIT_TIMEOUT)
    {
      set_errno (EAGAIN);
      返回 -1;
    }
  返回 0;
}

整数
semaphore::_wait (PLARGE_INTEGER timeout)
{
  __try
    {
      开关 (cygwait (win32_obj_id, timeout,
		       cw_cancel | cw_cancel_self | cw_sig_eintr))
	{
	情况 WAIT_OBJECT_0:
	  中断;
	情况 WAIT_SIGNALED:
	  set_errno (EINTR);
	  返回 -1;
	情况 WAIT_TIMEOUT:
	  set_errno (ETIMEDOUT);
	  返回 -1;
	默认:
	  pthread_printf ("cygwait failed. %E");
	  __seterrno ();
	  返回 -1;
	}
    }
  __except (NO_ERROR) {}
  __endtry
  返回 0;
}

空
semaphore::_fixup_before_fork ()
{
  NTSTATUS status;
  SEMAPHORE_BASIC_INFORMATION sbi;

  status = NtQuerySemaphore (win32_obj_id, SemaphoreBasicInformation, &sbi,
			     大小 sbi, NULL);
  如果 (NT_SUCCESS (status))
    currentvalue = sbi.CurrentCount;
  否则
    currentvalue = startvalue;
}

空
semaphore::_fixup_after_fork ()
{
  如果 (shared == PTHREAD_PROCESS_PRIVATE)
    {
      pthread_printf ("sem %p", 这个);
      win32_obj_id = ::CreateSemaphore (&sec_none_nih, currentvalue,
					INT32_MAX, NULL);
      如果 (!win32_obj_id)
	api_fatal ("failed to create new win32 semaphore, "
		   "currentvalue %ld, %E", currentvalue);
    }
}

空
semaphore::_terminate ()
{
  整数 _sem_close (sem_t *, 布尔类型);

  如果 (sem)
    _sem_close (sem, 假);
}

/* static members */

整数
semaphore::init (sem_t *sem, 整数 pshared, 无符号 整数 value)
{
  /*
     We can't tell the difference between reinitialising an
     existing semaphore and initialising a semaphore who's
     contents happen to be a valid pointer
   */
  如果 (is_good_object (sem))
    paranoid_printf ("potential attempt to reinitialise a semaphore");

  如果 (value > SEM_VALUE_MAX)
    {
      set_errno(EINVAL);
      返回 -1;
    }

  *sem = 新建 semaphore (pshared, value);

  如果 (!is_good_object (sem))
    {
      删除 (*sem);
      *sem = NULL;
      set_errno(EAGAIN);
      返回 -1;
    }
  返回 0;
}

整数
semaphore::destroy (sem_t *sem)
{
  如果 (!is_good_object (sem))
    {
      set_errno(EINVAL);
      返回 -1;
    }

  /* It's invalid to destroy a semaphore not opened with sem_init. */
  如果 ((*sem)->fd != -1)
    {
      set_errno(EINVAL);
      返回 -1;
    }

  /* FIXME - new feature - test for busy against threads... */

  删除 (*sem);
  *sem = NULL;
  返回 0;
}

整数
semaphore::close (sem_t *sem)
{
  如果 (!is_good_object (sem))
    {
      set_errno(EINVAL);
      返回 -1;
    }

  /* It's invalid to close a semaphore not opened with sem_open. */
  如果 ((*sem)->fd == -1)
    {
      set_errno(EINVAL);
      返回 -1;
    }

  删除 (*sem);
  删除 sem;
  返回 0;
}

sem_t *
semaphore::open (无符号 长整型 长整型 hash, LUID luid, 整数 fd, 整数 oflag,
		 mode_t mode, 无符号 整数 value, 布尔类型 &wasopen)
{
  如果 (value > SEM_VALUE_MAX)
    {
      set_errno (EINVAL);
      返回 NULL;
    }

  /* sem_open is supposed to return the same pointer, if the same named
     semaphore is opened multiple times in the same process, as long as
     the semaphore hasn't been closed or unlinked in the meantime. */
  semaphores.mx.lock ();
  循环 (semaphore *sema = semaphores.head; sema; sema = sema->next)
    如果 (sema->fd >= 0 && sema->hash == hash
	&& sema->luid.HighPart == luid.HighPart
	&& sema->luid.LowPart == luid.LowPart)
      {
	wasopen = 真;
	semaphores.mx.unlock ();
	返回 sema->sem;
      }
  semaphores.mx.unlock ();

  wasopen = 假;
  sem_t *sem = 新建 sem_t;
  如果 (!sem)
    {
      set_errno (ENOMEM);
      返回 NULL;
    }

  *sem = 新建 semaphore (hash, luid, fd, sem, oflag, mode, value);

  如果 (!is_good_object (sem))
    {
      删除 *sem;
      删除 sem;
      返回 NULL;
    }
  返回 sem;
}

整数
semaphore::wait (sem_t *sem)
{
  pthread_testcancel ();

  如果 (!is_good_object (sem))
    {
      set_errno (EINVAL);
      返回 -1;
    }

  返回 (*sem)->_wait ();
}

整数
semaphore::trywait (sem_t *sem)
{
  如果 (!is_good_object (sem))
    {
      set_errno (EINVAL);
      返回 -1;
    }

  返回 (*sem)->_trywait ();
}

整数
semaphore::clockwait (sem_t *sem, clockid_t clock_id,
		      常量 结构体 timespec *abstime)
{
  LARGE_INTEGER timeout;

  如果 (!is_good_object (sem))
    {
      set_errno (EINVAL);
      返回 -1;
    }

  /* According to SUSv3, abstime need not be checked for validity,
     if the semaphore can be locked immediately. */
  如果 (!(*sem)->_trywait ())
    返回 0;

  __try
    {
      整数 err = pthread_convert_abstime (clock_id, abstime, &timeout);
      如果 (err)
	返回 err;

      返回 (*sem)->_wait (&timeout);
    }
  __except (NO_ERROR) {}
  __endtry
  返回 EINVAL;
}

整数
semaphore::post (sem_t *sem)
{
  如果 (!is_good_object (sem))
    {
      set_errno (EINVAL);
      返回 -1;
    }

  (*sem)->_post ();
  返回 0;
}

整数
semaphore::getvalue (sem_t *sem, 整数 *sval)
{
  __try
    {
      如果 (is_good_object (sem))
	返回 (*sem)->_getvalue (sval);
    }
  __except (NO_ERROR) {}
  __endtry
  set_errno (EINVAL);
  返回 -1;
}

整数
semaphore::getinternal (sem_t *sem, 整数 *sfd, 无符号 长整型 长整型 *shash,
			LUID *sluid, 无符号 整数 *sval)
{
  __try
    {
      如果 (!is_good_object (sem))
	__leave;
      如果 ((*sfd = (*sem)->fd) < 0)
	__leave;
      *shash = (*sem)->hash;
      *sluid = (*sem)->luid;
      /* POSIX defines the value in calls to sem_init/sem_open as unsigned,
	 but the sem_getvalue gets a pointer to int to return the value.
	 Go figure! */
      返回 (*sem)->_getvalue ((整数 *)sval);
    }
  __except (NO_ERROR) {}
  __endtry
  set_errno (EINVAL);
  返回 -1;
}

/* pthread_null */
pthread *
pthread_null::get_null_pthread ()
{
  /* because of weird entry points */
  _instance.magic = 0;
  返回 &_instance;
}

pthread_null::pthread_null ()
{
  attr.joinable = PTHREAD_CREATE_DETACHED;
  /* Mark ourselves as invalid */
  magic = 0;
}

pthread_null::~pthread_null ()
{
}

布尔类型
pthread_null::create (空 *(*)(空 *), pthread_attr *, 空 *)
{
  返回 真;
}

空
pthread_null::exit (空 *value_ptr)
{
  _my_tls.remove (INFINITE);
  ExitThread (0);
}

整数
pthread_null::cancel ()
{
  返回 0;
}

空
pthread_null::testcancel ()
{
}

整数
pthread_null::setcancelstate (整数 state, 整数 *oldstate)
{
  返回 EINVAL;
}

整数
pthread_null::setcanceltype (整数 type, 整数 *oldtype)
{
  返回 EINVAL;
}

空
pthread_null::push_cleanup_handler (__pthread_cleanup_handler *handler)
{
}

空
pthread_null::pop_cleanup_handler (整数 常量 execute)
{
}

无符号 长整型
pthread_null::getsequence_np ()
{
  返回 0;
}

pthread_null pthread_null::_instance;

整数
pthread_barrier::init (常量 pthread_barrierattr_t * attr, 无符号 count)
{
  pthread_mutex_t * mutex = NULL;

  如果 (unlikely ((attr != NULL
                 && (! pthread_barrierattr::is_good_object (attr)
                     || (*attr)->shared == PTHREAD_PROCESS_SHARED))
                || count == 0))
    返回 EINVAL;

  整数 retval = pthread_mutex_init (&mtx, NULL);
  如果 (unlikely (retval != 0))
    返回 retval;

  retval = pthread_cond_init (&cond, NULL);
  如果 (unlikely (retval != 0))
    {
      整数 ret = pthread_mutex_destroy (mutex);
      如果 (ret != 0)
        api_fatal ("pthread_mutex_destroy (%p) = %d", mutex, ret);

      mtx = NULL;
      返回 retval;
    }

  cnt = count;
  cyc = 0;
  wt = 0;

  返回 0;
}

整数
pthread_barrier::destroy ()
{
  如果 (unlikely (wt != 0))
    返回 EBUSY;

  整数 retval = pthread_cond_destroy (&cond);
  如果 (unlikely (retval != 0))
    返回 retval;
  否则
    cond = NULL;

  retval = pthread_mutex_destroy (&mtx);
  如果 (unlikely (retval != 0))
    返回 retval;
  否则
    mtx = NULL;

  cnt = 0;
  cyc = 0;
  wt = 0;

  返回 0;
}

整数
pthread_barrier::wait ()
{
  整数 retval = pthread_mutex_lock (&mtx);
  如果 (unlikely (retval != 0))
    返回 retval;

  如果 (unlikely (wt >= cnt))
    {
      api_fatal ("wt >= cnt (%u >= %u)", wt, cnt);
      返回 EINVAL;
    }

  如果 (unlikely (++wt == cnt))
    {
      ++cyc;
      /* This is the last thread to reach the barrier. Signal the waiting
         threads to wake up and continue.  */
      retval = pthread_cond_broadcast (&cond);
      如果 (unlikely (retval != 0))
        跳转 cond_error;

      wt = 0;
      retval = pthread_mutex_unlock (&mtx);
      如果 (unlikely (retval != 0))
        abort ();

      返回 PTHREAD_BARRIER_SERIAL_THREAD;
    }
  否则
    {
      uint64_t cycle = cyc;
      做
        {
          retval = pthread_cond_wait (&cond, &mtx);
          如果 (unlikely (retval != 0))
            跳转 cond_error;
        }
      当 (unlikely (cycle == cyc));

      retval = pthread_mutex_unlock (&mtx);
      如果 (unlikely (retval != 0))
        api_fatal ("pthread_mutex_unlock (%p) = %d", &mtx, retval);

      返回 0;
    }

 cond_error:
  {
    --wt;
    整数 ret = pthread_mutex_unlock (&mtx);
    如果 (unlikely (ret != 0))
        api_fatal ("pthread_mutex_unlock (%p) = %d", &mtx, ret);

    返回 retval;
  }
}

/* Returns running thread's name; works for both cygthreads and pthreads */
字符 *
mythreadname (空)
{
  字符 *result = (字符 *) cygthread::name ();

  如果 (result == _my_tls.locals.unknown_thread_name)
    {
      result[0] = '\0';
      pthread_getname_np (pthread_self (), result, (size_t) THRNAMELEN);
    }

  返回 result;
}

外部 "C"
{

/*  Thread creation */

整数
pthread_create (pthread_t *thread, 常量 pthread_attr_t *attr,
		空 *(*start_routine) (空 *), 空 *arg)
{
  返回 pthread::create (thread, attr, start_routine, arg);
}

整数
pthread_once (pthread_once_t * once_control, 空 (*init_routine) (空))
{
  返回 pthread::once (once_control, init_routine);
}

整数
pthread_atfork (空 (*prepare)(空), 空 (*parent)(空), 空 (*child)(空))
{
  返回 pthread::atfork (prepare, parent, child);
}

/*  ID */

pthread_t pthread_self ()
{
  返回 pthread::self ();
}

整数
pthread_equal (pthread_t t1, pthread_t t2)
{
  返回 pthread::equal (t1, t2);
}

无符号 长整型
pthread_getsequence_np (pthread_t * thread)
{
  如果 (!pthread::is_good_object (thread))
    返回 EINVAL;
  返回 (*thread)->getsequence_np ();
}

/* Thread name */

整数
pthread_getname_np (pthread_t thread, 字符 *buf, size_t buflen)
{
  字符 *name;

  如果 (!pthread::is_good_object (&thread))
    返回 ESRCH;

  如果 (!thread->attr.name)
    name = program_invocation_short_name;
  否则
    name = thread->attr.name;

  /* Return ERANGE if the provided buffer is less than THRNAMELEN.  Truncate
     and zero-terminate the name to fit in buf.  This means we always return
     something if the buffer is THRNAMELEN or larger, but there is no way to
     tell if we have the whole name. */
  如果 (buflen < THRNAMELEN)
    返回 ERANGE;

  整数 ret = 0;
  __try
    {
      strlcpy (buf, name, buflen);
    }
  __except (NO_ERROR)
    {
      ret = EFAULT;
    }
  __endtry

  返回 ret;
}

整数
pthread_setname_np (pthread_t thread, 常量 字符 *name)
{
  字符 *oldname, *cp;

  如果 (!pthread::is_good_object (&thread))
    返回 ESRCH;

  如果 (strlen (name) > THRNAMELEN)
    返回 ERANGE;

  cp = strdup (name);
  如果 (!cp)
    返回 ENOMEM;

  oldname = thread->attr.name;
  thread->attr.name = cp;

  SetThreadName (GetThreadId (thread->win32_obj_id), thread->attr.name);

  如果 (oldname)
    free (oldname);

  返回 0;
}

/* Thread exit */

空
pthread_exit (空 *value_ptr)
{
  pthread::self ()->exit (value_ptr);
  __builtin_unreachable ();	/* FIXME: don't know why this is necessary */
}

整数
pthread_detach (pthread_t thread)
{
  返回 pthread::detach (&thread);
}

整数
pthread_join (pthread_t thread, 空 **return_val)
{
  返回 pthread::join (&thread, (空 **) return_val, NULL);
}

整数
pthread_tryjoin_np (pthread_t thread, 空 **return_val)
{
  LARGE_INTEGER timeout = { QuadPart:0LL };

  返回 pthread::join (&thread, (空 **) return_val, &timeout);
}

整数
pthread_timedjoin_np (pthread_t thread, 空 **return_val,
		      常量 结构体 timespec *abstime)
{
  LARGE_INTEGER timeout;

  整数 err = pthread_convert_abstime (CLOCK_REALTIME, abstime, &timeout);
  如果 (err)
    返回 err;
  返回 pthread::join (&thread, (空 **) return_val, &timeout);
}

/* Thread suspend/resume */

/* This isn't a posix call... should we keep it? */
整数
pthread_suspend (pthread_t thread)
{
  返回 pthread::suspend (&thread);
}

/* same */
整数
pthread_continue (pthread_t thread)
{
  返回 pthread::resume (&thread);
}

/* Thread signal */

整数
pthread_kill (pthread_t thread, 整数 sig)
{
  // lock myself, for the use of thread2signal
  // two different kills might clash: FIXME

  如果 (!pthread::is_good_object (&thread))
    返回 EINVAL;

  /* check that sig is in right range */
  如果 (sig < 0 || sig >= _NSIG)
      返回 EINVAL;

  siginfo_t si = {0};
  si.si_signo = sig;
  si.si_code = SI_USER;
  si.si_pid = myself->pid;
  si.si_uid = myself->uid;
  整数 rval;
  如果 (!thread->valid)
    rval = ESRCH;
  否则 如果 (sig)
    {
      rval = (整数) sig_send (NULL, si, thread->cygtls);
      如果 (rval == -1)
	rval = get_errno ();
    }
  否则
    开关 (WaitForSingleObject (thread->win32_obj_id, 0))
      {
      情况 WAIT_TIMEOUT:
	rval = 0;
	中断;
      默认:
	rval = ESRCH;
	中断;
      }

  // unlock myself
  返回 rval;
}

整数
pthread_sigmask (整数 operation, 常量 sigset_t *set, sigset_t *old_set)
{
  整数 res = handle_sigprocmask (operation, set, old_set, _my_tls.sigmask);
  syscall_printf ("%d = pthread_sigmask(%d, %p, %p)",
		  res, operation, set, old_set);
  返回 res;
}

整数
pthread_sigqueue (pthread_t thread, 整数 sig, 常量 联合体 sigval value)
{
  siginfo_t si = {0};

  如果 (!pthread::is_good_object (&thread))
    返回 EINVAL;
  如果 (!thread->valid)
    返回 ESRCH;

  si.si_signo = sig;
  si.si_code = SI_QUEUE;
  si.si_value = value;
  si.si_pid = myself->pid;
  si.si_uid = myself->uid;
  返回 (整数) sig_send (NULL, si, thread->cygtls);
}

/* Cancelability */

整数
pthread_cancel (pthread_t thread)
{
  返回 pthread::cancel (thread);
}

整数
pthread_setcancelstate (整数 state, 整数 *oldstate)
{
  返回 pthread::self ()->setcancelstate (state, oldstate);
}

整数
pthread_setcanceltype (整数 type, 整数 *oldtype)
{
  返回 pthread::self ()->setcanceltype (type, oldtype);
}

空
pthread_testcancel ()
{
  pthread::self ()->testcancel ();
}

空
_pthread_cleanup_push (__pthread_cleanup_handler *handler)
{
  pthread::self ()->push_cleanup_handler (handler);
}

空
_pthread_cleanup_pop (整数 execute)
{
  pthread::self ()->pop_cleanup_handler (execute);
}

/* provided for source level compatability.
   See http://www.opengroup.org/onlinepubs/007908799/xsh/pthread_getconcurrency.html
*/
整数
pthread_getconcurrency ()
{
  返回 MT_INTERFACE->concurrency;
}

/* provided for source level compatability.  See
http://www.opengroup.org/onlinepubs/007908799/xsh/pthread_getconcurrency.html
*/
整数
pthread_setconcurrency (整数 new_level)
{
  如果 (new_level < 0)
    返回 EINVAL;
  MT_INTERFACE->concurrency = new_level;
  返回 0;
}

/* Thread scheduling */

/* keep this in sync with sched.cc */
整数
pthread_getschedparam (pthread_t thread, 整数 *policy,
			 结构体 sched_param *param)
{
  如果 (!pthread::is_good_object (&thread))
    返回 ESRCH;
  *policy = SCHED_FIFO;
  param->sched_priority = sched_get_thread_priority (thread->win32_obj_id);
  返回 0;
}

/* keep this in sync with sched.cc */
整数
pthread_setschedparam (pthread_t thread, 整数 policy,
			 常量 结构体 sched_param *param)
{
  如果 (!pthread::is_good_object (&thread))
    返回 ESRCH;
  如果 (policy != SCHED_FIFO)
    返回 ENOTSUP;
  如果 (!param)
    返回 EINVAL;
  整数 rv =
    sched_set_thread_priority (thread->win32_obj_id, param->sched_priority);
  如果 (!rv)
    thread->attr.schedparam.sched_priority = param->sched_priority;
  返回 rv;
}

整数
pthread_setschedprio (pthread_t thread, 整数 priority)
{
  如果 (!pthread::is_good_object (&thread))
    返回 ESRCH;
  整数 rv =
    sched_set_thread_priority (thread->win32_obj_id, priority);
  如果 (!rv)
    thread->attr.schedparam.sched_priority = priority;
  返回 rv;
}

/* Thread affinity */

整数
pthread_getaffinity_np (pthread_t thread, size_t sizeof_set, cpu_set_t *set)
{
  如果 (!pthread::is_good_object (&thread))
    返回 ESRCH;

  返回 sched_get_thread_affinity (thread->win32_obj_id, sizeof_set, set);
}

整数
pthread_setaffinity_np (pthread_t thread, size_t sizeof_set, 常量 cpu_set_t *set)
{
  如果 (!pthread::is_good_object (&thread))
    返回 ESRCH;

  返回 sched_set_thread_affinity (thread->win32_obj_id, sizeof_set, set);
}

/* pthread_attr */

整数
pthread_attr_init (pthread_attr_t *attr)
{
  *attr = 新建 pthread_attr;
  如果 (!pthread_attr::is_good_object (attr))
    {
      删除 (*attr);
      *attr = NULL;
      返回 ENOMEM;
    }
  返回 0;
}

整数
pthread_attr_getinheritsched (常量 pthread_attr_t *attr,
				整数 *inheritsched)
{
  如果 (!pthread_attr::is_good_object (attr))
    返回 EINVAL;
  *inheritsched = (*attr)->inheritsched;
  返回 0;
}

整数
pthread_attr_getschedparam (常量 pthread_attr_t *attr,
			      结构体 sched_param *param)
{
  如果 (!pthread_attr::is_good_object (attr))
    返回 EINVAL;
  *param = (*attr)->schedparam;
  返回 0;
}

/* From a pure code point of view, this should call a helper in sched.cc,
   to allow for someone adding scheduler policy changes to win32 in the future.
   However that's extremely unlikely, so short and sweet will do us */
整数
pthread_attr_getschedpolicy (常量 pthread_attr_t *attr, 整数 *policy)
{
  如果 (!pthread_attr::is_good_object (attr))
    返回 EINVAL;
  *policy = SCHED_FIFO;
  返回 0;
}


整数
pthread_attr_getscope (常量 pthread_attr_t *attr, 整数 *contentionscope)
{
  如果 (!pthread_attr::is_good_object (attr))
    返回 EINVAL;
  *contentionscope = (*attr)->contentionscope;
  返回 0;
}

整数
pthread_attr_setdetachstate (pthread_attr_t *attr, 整数 detachstate)
{
  如果 (!pthread_attr::is_good_object (attr))
    返回 EINVAL;
  如果 (detachstate < 0 || detachstate > 1)
    返回 EINVAL;
  (*attr)->joinable = detachstate;
  返回 0;
}

整数
pthread_attr_getdetachstate (常量 pthread_attr_t *attr, 整数 *detachstate)
{
  如果 (!pthread_attr::is_good_object (attr))
    返回 EINVAL;
  *detachstate = (*attr)->joinable;
  返回 0;
}

整数
pthread_attr_setinheritsched (pthread_attr_t *attr, 整数 inheritsched)
{
  如果 (!pthread_attr::is_good_object (attr))
    返回 EINVAL;
  如果 (inheritsched != PTHREAD_INHERIT_SCHED
      && inheritsched != PTHREAD_EXPLICIT_SCHED)
    返回 ENOTSUP;
  (*attr)->inheritsched = inheritsched;
  返回 0;
}

整数
pthread_attr_setschedparam (pthread_attr_t *attr,
			      常量 结构体 sched_param *param)
{
  如果 (!pthread_attr::is_good_object (attr))
    返回 EINVAL;
  如果 (!valid_sched_parameters (param))
    返回 ENOTSUP;
  (*attr)->schedparam = *param;
  返回 0;
}

/* See __pthread_attr_getschedpolicy for some notes */
整数
pthread_attr_setschedpolicy (pthread_attr_t *attr, 整数 policy)
{
  如果 (!pthread_attr::is_good_object (attr))
    返回 EINVAL;
  如果 (policy != SCHED_FIFO)
    返回 ENOTSUP;
  返回 0;
}

整数
pthread_attr_setscope (pthread_attr_t *attr, 整数 contentionscope)
{
  如果 (!pthread_attr::is_good_object (attr))
    返回 EINVAL;
  如果 (contentionscope != PTHREAD_SCOPE_SYSTEM
      && contentionscope != PTHREAD_SCOPE_PROCESS)
    返回 EINVAL;
  /* In future, we may be able to support system scope by escalating the thread
     priority to exceed the priority class. For now we only support PROCESS scope. */
  如果 (contentionscope != PTHREAD_SCOPE_PROCESS)
    返回 ENOTSUP;
  (*attr)->contentionscope = contentionscope;
  返回 0;
}

整数
pthread_attr_setstack (pthread_attr_t *attr, 空 *addr, size_t size)
{
  如果 (!pthread_attr::is_good_object (attr))
    返回 EINVAL;
  如果 (addr == NULL)
    返回 EINVAL;
  如果 (size < PTHREAD_STACK_MIN)
    返回 EINVAL;
  /* The incoming address addr points to the lowest addressable byte of a
     buffer of size bytes.  Due to the way pthread_attr_setstackaddr is defined
     on Linux, the lowest address ot the stack can't be reliably computed when
     using pthread_attr_setstackaddr/pthread_attr_setstacksize.  Therefore we
     store the uppermost address of the stack in stackaddr.  See also the
     comment in pthread_attr_setstackaddr. */
  (*attr)->stackaddr = (caddr_t) addr + size;
  (*attr)->stacksize = size;
  返回 0;
}

整数
pthread_attr_getstack (常量 pthread_attr_t *attr, 空 **addr, size_t *size)
{
  如果 (!pthread_attr::is_good_object (attr))
    返回 EINVAL;
  /* stackaddr holds the uppermost stack address.  See the comment in
     pthread_attr_setstack. */
  *addr = (caddr_t) (*attr)->stackaddr - (*attr)->stacksize;
  *size = (*attr)->stacksize;
  返回 0;
}

整数
pthread_attr_setstackaddr (pthread_attr_t *attr, 空 *addr)
{
  如果 (!pthread_attr::is_good_object (attr))
    返回 EINVAL;
  如果 (addr == NULL)
    返回 EINVAL;
  /* This function is deprecated in SUSv4, but SUSv3 didn't define
     if the incoming stack address is the lowest address of the memory
     area defined as stack, or if it's the start address of the stack
     at which it begins its growth.  On Linux it's the latter which
     means the uppermost stack address on x86 based systems.  See comment
     in pthread_attr_setstack as well. */
  (*attr)->stackaddr = addr;
  返回 0;
}

整数
pthread_attr_getstackaddr (常量 pthread_attr_t *attr, 空 **addr)
{
  如果 (!pthread_attr::is_good_object (attr))
    返回 EINVAL;
  /* See comment in pthread_attr_setstackaddr. */
  *addr = (*attr)->stackaddr;
  返回 0;
}

整数
pthread_attr_setstacksize (pthread_attr_t *attr, size_t size)
{
  如果 (!pthread_attr::is_good_object (attr))
    返回 EINVAL;
  如果 (size < PTHREAD_STACK_MIN)
    返回 EINVAL;
  (*attr)->stacksize = size;
  返回 0;
}

整数
pthread_attr_getstacksize (常量 pthread_attr_t *attr, size_t *size)
{
  如果 (!pthread_attr::is_good_object (attr))
    返回 EINVAL;
  /* If the stacksize has not been set by the application, return the
     default stacksize.  Note that this is different from what
     pthread_attr_getstack returns. */
  *size = (*attr)->stacksize ?: get_rlimit_stack ();
  返回 0;
}

整数
pthread_attr_setguardsize (pthread_attr_t *attr, size_t size)
{
  如果 (!pthread_attr::is_good_object (attr))
    返回 EINVAL;
  /* We don't support a guardsize of more than 1 Meg. */
  如果 (size > 1024 * 1024)
    返回 EINVAL;
  (*attr)->guardsize = size;
  返回 0;
}

整数
pthread_attr_getguardsize (常量 pthread_attr_t *attr, size_t *size)
{
  如果 (!pthread_attr::is_good_object (attr))
    返回 EINVAL;
  *size = (*attr)->guardsize;
  返回 0;
}

整数
pthread_attr_destroy (pthread_attr_t *attr)
{
  如果 (!pthread_attr::is_good_object (attr))
    返回 EINVAL;
  删除 (*attr);
  *attr = NULL;
  返回 0;
}

整数
pthread_getattr_np (pthread_t thread, pthread_attr_t *attr)
{
  THREAD_BASIC_INFORMATION tbi;
  NTSTATUS status;

  如果 (!pthread::is_good_object (&thread))
    返回 ESRCH;

  /* attr may not be pre-initialized */
  如果 (!pthread_attr::is_good_object (attr))
  {
    整数 rv = pthread_attr_init (attr);
    如果 (rv != 0)
      返回 rv;
  }

  (*attr)->joinable = thread->attr.joinable;
  (*attr)->contentionscope = thread->attr.contentionscope;
  (*attr)->inheritsched = thread->attr.inheritsched;
  (*attr)->schedparam = thread->attr.schedparam;
  (*attr)->guardsize = thread->attr.guardsize;

  status = NtQueryInformationThread (thread->win32_obj_id,
				     ThreadBasicInformation,
				     &tbi, 大小 (tbi), NULL);
  如果 (NT_SUCCESS (status))
    {
      PTEB teb = (PTEB) tbi.TebBaseAddress;
      /* stackaddr holds the uppermost stack address.  See the comments
	 in pthread_attr_setstack and pthread_attr_setstackaddr for a
	 description. */
      (*attr)->stackaddr = teb->Tib.StackBase;
      (*attr)->stacksize = (uintptr_t) teb->Tib.StackBase
	       - (uintptr_t) (teb->DeallocationStack ?: teb->Tib.StackLimit);
    }
  否则
    {
      debug_printf ("NtQueryInformationThread(ThreadBasicInformation), "
		    "status %y", status);
      (*attr)->stackaddr = thread->attr.stackaddr;
      (*attr)->stacksize = thread->attr.stacksize;
    }

  返回 0;
}

/* Thread Specific Data */

整数
pthread_key_create (pthread_key_t *key, 空 (*destructor) (空 *))
{
  *key = 新建 pthread_key (destructor);

  如果 (!pthread_key::is_good_object (key))
    {
      删除 (*key);
      *key = NULL;
      返回 EAGAIN;
    }
  返回 0;
}

整数
pthread_key_delete (pthread_key_t key)
{
  如果 (!pthread_key::is_good_object (&key))
    返回 EINVAL;

  删除 (key);
  返回 0;
}

空 *
pthread_getspecific (pthread_key_t key)
{
  如果 (!pthread_key::is_good_object (&key))
    返回 NULL;

  返回 (key)->get ();
}

整数
pthread_setspecific (pthread_key_t key, 常量 空 *value)
{
  如果 (!pthread_key::is_good_object (&key))
    返回 EINVAL;
  (key)->set (value);
  返回 0;
}

/* Mutexes  */

整数
pthread_mutex_init (pthread_mutex_t * mutex, 常量 pthread_mutexattr_t * attr)
{
  返回 pthread_mutex::init (mutex, attr, NULL);
}

整数
pthread_mutex_getprioceiling (常量 pthread_mutex_t *mutex,
				整数 *prioceiling)
{
  /* We don't define _POSIX_THREAD_PRIO_PROTECT because we do't currently support
     mutex priorities.

     We can support mutex priorities in the future though:
     Store a priority with each mutex.
     When the mutex is optained, set the thread priority as appropriate
     When the mutex is released, reset the thread priority.  */
  返回 ENOSYS;
}

整数
pthread_mutex_lock (pthread_mutex_t *mutex)
{
  如果 (pthread_mutex::is_initializer (mutex))
    pthread_mutex::init (mutex, NULL, *mutex);
  如果 (!pthread_mutex::is_good_object (mutex))
    返回 EINVAL;
  返回 (*mutex)->lock ();
}

整数
pthread_mutex_clocklock (pthread_mutex_t *mutex, clockid_t clock_id,
			 常量 结构体 timespec *abstime)
{
  LARGE_INTEGER timeout;

  如果 (pthread_mutex::is_initializer (mutex))
    pthread_mutex::init (mutex, NULL, *mutex);
  如果 (!pthread_mutex::is_good_object (mutex))
    返回 EINVAL;

  /* According to SUSv3, abstime need not be checked for validity,
     if the mutex can be locked immediately. */
  如果 (!(*mutex)->trylock ())
    返回 0;

  __try
    {
      整数 err = pthread_convert_abstime (clock_id, abstime, &timeout);
      如果 (err)
	返回 err;

      返回 (*mutex)->lock (&timeout);
    }
  __except (NO_ERROR) {}
  __endtry
  返回 EINVAL;
}

整数
pthread_mutex_timedlock (pthread_mutex_t *mutex, 常量 结构体 timespec *abstime)
{
  返回 pthread_mutex_clocklock (mutex, CLOCK_REALTIME, abstime);
}

整数
pthread_mutex_trylock (pthread_mutex_t *mutex)
{
  如果 (pthread_mutex::is_initializer (mutex))
    pthread_mutex::init (mutex, NULL, *mutex);
  如果 (!pthread_mutex::is_good_object (mutex))
    返回 EINVAL;
  返回 (*mutex)->trylock ();
}

整数
pthread_mutex_unlock (pthread_mutex_t *mutex)
{
  如果 (pthread_mutex::is_initializer (mutex))
    pthread_mutex::init (mutex, NULL, *mutex);
  如果 (!pthread_mutex::is_good_object (mutex))
    返回 EINVAL;
  返回 (*mutex)->unlock ();
}

整数
pthread_mutex_destroy (pthread_mutex_t *mutex)
{
  整数 rv;

  如果 (pthread_mutex::is_initializer (mutex))
    返回 0;
  如果 (!pthread_mutex::is_good_object (mutex))
    返回 EINVAL;

  rv = (*mutex)->destroy ();
  如果 (rv)
    返回 rv;

  *mutex = NULL;
  返回 0;
}

整数
pthread_mutex_setprioceiling (pthread_mutex_t *mutex, 整数 prioceiling,
				整数 *old_ceiling)
{
  返回 ENOSYS;
}

/* Mutex attributes */

/* Win32 doesn't support mutex priorities - see __pthread_mutex_getprioceiling
   for more detail */
整数
pthread_mutexattr_getprotocol (常量 pthread_mutexattr_t *attr,
				 整数 *protocol)
{
  如果 (!pthread_mutexattr::is_good_object (attr))
    返回 EINVAL;
  返回 ENOSYS;
}

整数
pthread_mutexattr_getpshared (常量 pthread_mutexattr_t *attr,
				整数 *pshared)
{
  如果 (!pthread_mutexattr::is_good_object (attr))
    返回 EINVAL;
  *pshared = (*attr)->pshared;
  返回 0;
}

整数
pthread_mutexattr_gettype (常量 pthread_mutexattr_t *attr, 整数 *type)
{
  如果 (!pthread_mutexattr::is_good_object (attr))
    返回 EINVAL;
  *type = (*attr)->mutextype;
  返回 0;
}

/* FIXME: write and test process shared mutex's.  */
整数
pthread_mutexattr_init (pthread_mutexattr_t *attr)
{
  *attr = 新建 pthread_mutexattr ();
  如果 (!pthread_mutexattr::is_good_object (attr))
    {
      删除 (*attr);
      *attr = NULL;
      返回 ENOMEM;
    }
  返回 0;
}

整数
pthread_mutexattr_destroy (pthread_mutexattr_t *attr)
{
  如果 (!pthread_mutexattr::is_good_object (attr))
    返回 EINVAL;
  删除 (*attr);
  *attr = NULL;
  返回 0;
}


/* Win32 doesn't support mutex priorities */
整数
pthread_mutexattr_setprotocol (pthread_mutexattr_t *attr, 整数 protocol)
{
  如果 (!pthread_mutexattr::is_good_object (attr))
    返回 EINVAL;
  返回 ENOSYS;
}

/* Win32 doesn't support mutex priorities */
整数
pthread_mutexattr_setprioceiling (pthread_mutexattr_t *attr,
				    整数 prioceiling)
{
  如果 (!pthread_mutexattr::is_good_object (attr))
    返回 EINVAL;
  返回 ENOSYS;
}

整数
pthread_mutexattr_getprioceiling (常量 pthread_mutexattr_t *attr,
				    整数 *prioceiling)
{
  如果 (!pthread_mutexattr::is_good_object (attr))
    返回 EINVAL;
  返回 ENOSYS;
}

整数
pthread_mutexattr_setpshared (pthread_mutexattr_t *attr, 整数 pshared)
{
  如果 (!pthread_mutexattr::is_good_object (attr))
    返回 EINVAL;
  /* we don't use pshared for anything as yet. We need to test PROCESS_SHARED
   *functionality
   */
  如果 (pshared != PTHREAD_PROCESS_PRIVATE)
    返回 EINVAL;
  (*attr)->pshared = pshared;
  返回 0;
}

/* see pthread_mutex_gettype */
整数
pthread_mutexattr_settype (pthread_mutexattr_t *attr, 整数 type)
{
  如果 (!pthread_mutexattr::is_good_object (attr))
    返回 EINVAL;

  开关 (type)
    {
    情况 PTHREAD_MUTEX_ERRORCHECK:
    情况 PTHREAD_MUTEX_RECURSIVE:
    情况 PTHREAD_MUTEX_NORMAL:
      (*attr)->mutextype = type;
      中断;
    默认:
      返回 EINVAL;
    }

  返回 0;
}

/* Spinlocks */

整数
pthread_spin_init (pthread_spinlock_t *spinlock, 整数 pshared)
{
  返回 pthread_spinlock::init (spinlock, pshared);
}

整数
pthread_spin_lock (pthread_spinlock_t *spinlock)
{
  如果 (!pthread_spinlock::is_good_object (spinlock))
    返回 EINVAL;
  返回 (*spinlock)->lock ();
}

整数
pthread_spin_trylock (pthread_spinlock_t *spinlock)
{
  如果 (!pthread_spinlock::is_good_object (spinlock))
    返回 EINVAL;
  返回 (*spinlock)->trylock ();
}

整数
pthread_spin_unlock (pthread_spinlock_t *spinlock)
{
  如果 (!pthread_spinlock::is_good_object (spinlock))
    返回 EINVAL;
  返回 (*spinlock)->unlock ();
}

整数
pthread_spin_destroy (pthread_spinlock_t *spinlock)
{
  如果 (!pthread_spinlock::is_good_object (spinlock))
    返回 EINVAL;
  返回 (*spinlock)->destroy ();
}

/* Synchronisation */

整数
pthread_cond_init (pthread_cond_t * cond, 常量 pthread_condattr_t * attr)
{
  返回 pthread_cond::init (cond, attr);
}

整数
pthread_cond_destroy (pthread_cond_t *cond)
{
  如果 (pthread_cond::is_initializer (cond))
    返回 0;
  如果 (!pthread_cond::is_good_object (cond))
    返回 EINVAL;

  /* reads are atomic */
  如果 ((*cond)->waiting)
    返回 EBUSY;

  删除 (*cond);
  *cond = NULL;

  返回 0;
}

整数
pthread_cond_broadcast (pthread_cond_t *cond)
{
  如果 (pthread_cond::is_initializer (cond))
    返回 0;
  如果 (!pthread_cond::is_good_object (cond))
    返回 EINVAL;

  (*cond)->unblock (真);

  返回 0;
}

整数
pthread_cond_signal (pthread_cond_t *cond)
{
  如果 (pthread_cond::is_initializer (cond))
    返回 0;
  如果 (!pthread_cond::is_good_object (cond))
    返回 EINVAL;

  (*cond)->unblock (假);

  返回 0;
}

静态 整数
__pthread_cond_wait_init (pthread_cond_t *cond, pthread_mutex_t *mutex)
{
  如果 (!pthread_mutex::is_good_object (mutex))
    返回 EINVAL;
  如果 (!(*mutex)->can_be_unlocked ())
    返回 EPERM;

  如果 (pthread_cond::is_initializer (cond))
    pthread_cond::init (cond, NULL);
  如果 (!pthread_cond::is_good_object (cond))
    返回 EINVAL;

  返回 0;
}

静态 整数
__pthread_cond_clockwait (pthread_cond_t *cond, pthread_mutex_t *mutex,
			  clockid_t clock_id, 常量 结构体 timespec *abstime)
{
  整数 err = 0;
  LARGE_INTEGER timeout;

  做
    {
      err = pthread_convert_abstime (clock_id, abstime, &timeout);
      如果 (err)
	中断;

      err = (*cond)->wait (*mutex, &timeout);
    }
  当 (err == ETIMEDOUT);
  返回 err;
}

整数
pthread_cond_clockwait (pthread_cond_t *cond, pthread_mutex_t *mutex,
			clockid_t clock_id, 常量 结构体 timespec *abstime)
{
  整数 err = 0;

  pthread_testcancel ();

  __try
    {
      err = __pthread_cond_wait_init (cond, mutex);
      如果 (err)
	__leave;
      err = __pthread_cond_clockwait (cond, mutex, clock_id, abstime);
    }
  __except (NO_ERROR)
    {
      返回 EINVAL;
    }
  __endtry
  返回 err;
}

整数
pthread_cond_timedwait (pthread_cond_t *cond, pthread_mutex_t *mutex,
			常量 结构体 timespec *abstime)
{
  整数 err = 0;

  pthread_testcancel ();

  __try
    {
      err = __pthread_cond_wait_init (cond, mutex);
      如果 (err)
	__leave;
      err = __pthread_cond_clockwait (cond, mutex, (*cond)->clock_id, abstime);
    }
  __except (NO_ERROR)
    {
      返回 EINVAL;
    }
  __endtry
  返回 err;
}

整数
pthread_cond_wait (pthread_cond_t *cond, pthread_mutex_t *mutex)
{
  pthread_testcancel ();

  整数 err = __pthread_cond_wait_init (cond, mutex);
  如果 (err)
    返回 err;
  返回 (*cond)->wait (*mutex, NULL);
}

/* Thread cond attributes */

整数
pthread_condattr_init (pthread_condattr_t *condattr)
{
  *condattr = 新建 pthread_condattr;
  如果 (!pthread_condattr::is_good_object (condattr))
    {
      删除 (*condattr);
      *condattr = NULL;
      返回 ENOMEM;
    }
  返回 0;
}

整数
pthread_condattr_getpshared (常量 pthread_condattr_t *attr, 整数 *pshared)
{
  如果 (!pthread_condattr::is_good_object (attr))
    返回 EINVAL;
  *pshared = (*attr)->shared;
  返回 0;
}

整数
pthread_condattr_setpshared (pthread_condattr_t *attr, 整数 pshared)
{
  如果 (!pthread_condattr::is_good_object (attr))
    返回 EINVAL;
  如果 ((pshared < 0) || (pshared > 1))
    返回 EINVAL;
  /* shared cond vars not currently supported */
  如果 (pshared != PTHREAD_PROCESS_PRIVATE)
    返回 EINVAL;
  (*attr)->shared = pshared;
  返回 0;
}

整数
pthread_condattr_getclock (常量 pthread_condattr_t *attr, clockid_t *clock_id)
{
  如果 (!pthread_condattr::is_good_object (attr))
    返回 EINVAL;
  *clock_id = (*attr)->clock_id;
  返回 0;
}

整数
pthread_condattr_setclock (pthread_condattr_t *attr, clockid_t clock_id)
{
  如果 (!pthread_condattr::is_good_object (attr))
    返回 EINVAL;
  如果 (CLOCKID_IS_PROCESS (clock_id) || CLOCKID_IS_THREAD (clock_id)
      || clock_id >= MAX_CLOCKS)
    返回 EINVAL;
  (*attr)->clock_id = clock_id;
  返回 0;
}

整数
pthread_condattr_destroy (pthread_condattr_t *condattr)
{
  如果 (!pthread_condattr::is_good_object (condattr))
    返回 EINVAL;
  删除 (*condattr);
  *condattr = NULL;
  返回 0;
}

/* RW Locks */

整数
pthread_rwlock_init (pthread_rwlock_t *rwlock, 常量 pthread_rwlockattr_t *attr)
{
  返回 pthread_rwlock::init (rwlock, attr);
}

整数
pthread_rwlock_destroy (pthread_rwlock_t *rwlock)
{
  如果 (pthread_rwlock::is_initializer (rwlock))
    返回 0;
  如果 (!pthread_rwlock::is_good_object (rwlock))
    返回 EINVAL;

  如果 ((*rwlock)->writer || (*rwlock)->readers ||
      (*rwlock)->waiting_readers || (*rwlock)->waiting_writers)
    返回 EBUSY;

  删除 (*rwlock);
  *rwlock = NULL;

  返回 0;
}

整数
pthread_rwlock_rdlock (pthread_rwlock_t *rwlock)
{
  pthread_testcancel ();

  如果 (pthread_rwlock::is_initializer (rwlock))
    pthread_rwlock::init (rwlock, NULL);
  如果 (!pthread_rwlock::is_good_object (rwlock))
    返回 EINVAL;

  返回 (*rwlock)->rdlock ();
}

整数
pthread_rwlock_clockrdlock (pthread_rwlock_t *rwlock, clockid_t clock_id,
			    常量 结构体 timespec *abstime)
{
  LARGE_INTEGER timeout;

  pthread_testcancel ();

  如果 (pthread_rwlock::is_initializer (rwlock))
    pthread_rwlock::init (rwlock, NULL);
  如果 (!pthread_rwlock::is_good_object (rwlock))
    返回 EINVAL;

  /* According to SUSv3, abstime need not be checked for validity,
     if the rwlock can be locked immediately. */
  如果 (!(*rwlock)->tryrdlock ())
    返回 0;

  __try
    {
      整数 err = pthread_convert_abstime (clock_id, abstime, &timeout);
      如果 (err)
	返回 err;

      返回 (*rwlock)->rdlock (&timeout);
    }
  __except (NO_ERROR) {}
  __endtry
  返回 EINVAL;
}

整数
pthread_rwlock_timedrdlock (pthread_rwlock_t *rwlock,
			    常量 结构体 timespec *abstime)
{
  返回 pthread_rwlock_clockrdlock (rwlock, CLOCK_REALTIME, abstime);
}

整数
pthread_rwlock_tryrdlock (pthread_rwlock_t *rwlock)
{
  如果 (pthread_rwlock::is_initializer (rwlock))
    pthread_rwlock::init (rwlock, NULL);
  如果 (!pthread_rwlock::is_good_object (rwlock))
    返回 EINVAL;

  返回 (*rwlock)->tryrdlock ();
}

整数
pthread_rwlock_wrlock (pthread_rwlock_t *rwlock)
{
  pthread_testcancel ();

  如果 (pthread_rwlock::is_initializer (rwlock))
    pthread_rwlock::init (rwlock, NULL);
  如果 (!pthread_rwlock::is_good_object (rwlock))
    返回 EINVAL;

  返回 (*rwlock)->wrlock ();
}

整数
pthread_rwlock_clockwrlock (pthread_rwlock_t *rwlock, clockid_t clock_id,
			    常量 结构体 timespec *abstime)
{
  LARGE_INTEGER timeout;

  pthread_testcancel ();

  如果 (pthread_rwlock::is_initializer (rwlock))
    pthread_rwlock::init (rwlock, NULL);
  如果 (!pthread_rwlock::is_good_object (rwlock))
    返回 EINVAL;

  /* According to SUSv3, abstime need not be checked for validity,
     if the rwlock can be locked immediately. */
  如果 (!(*rwlock)->trywrlock ())
    返回 0;

  __try
    {
      整数 err = pthread_convert_abstime (clock_id, abstime, &timeout);
      如果 (err)
	返回 err;

      返回 (*rwlock)->wrlock (&timeout);
    }
  __except (NO_ERROR) {}
  __endtry
  返回 EINVAL;
}

整数
pthread_rwlock_timedwrlock (pthread_rwlock_t *rwlock,
			    常量 结构体 timespec *abstime)
{
  返回 pthread_rwlock_clockwrlock (rwlock, CLOCK_REALTIME, abstime);
}

整数
pthread_rwlock_trywrlock (pthread_rwlock_t *rwlock)
{
  如果 (pthread_rwlock::is_initializer (rwlock))
    pthread_rwlock::init (rwlock, NULL);
  如果 (!pthread_rwlock::is_good_object (rwlock))
    返回 EINVAL;

  返回 (*rwlock)->trywrlock ();
}

整数
pthread_rwlock_unlock (pthread_rwlock_t *rwlock)
{
  如果 (pthread_rwlock::is_initializer (rwlock))
    返回 0;
  如果 (!pthread_rwlock::is_good_object (rwlock))
    返回 EINVAL;

  返回 (*rwlock)->unlock ();
}

/* RW Lock attributes */

整数
pthread_rwlockattr_init (pthread_rwlockattr_t *rwlockattr)
{
  *rwlockattr = 新建 pthread_rwlockattr;
  如果 (!pthread_rwlockattr::is_good_object (rwlockattr))
    {
      删除 (*rwlockattr);
      *rwlockattr = NULL;
      返回 ENOMEM;
    }
  返回 0;
}

整数
pthread_rwlockattr_getpshared (常量 pthread_rwlockattr_t *attr, 整数 *pshared)
{
  如果 (!pthread_rwlockattr::is_good_object (attr))
    返回 EINVAL;
  *pshared = (*attr)->shared;
  返回 0;
}

整数
pthread_rwlockattr_setpshared (pthread_rwlockattr_t *attr, 整数 pshared)
{
  如果 (!pthread_rwlockattr::is_good_object (attr))
    返回 EINVAL;
  如果 ((pshared < 0) || (pshared > 1))
    返回 EINVAL;
  /* shared rwlock vars not currently supported */
  如果 (pshared != PTHREAD_PROCESS_PRIVATE)
    返回 EINVAL;
  (*attr)->shared = pshared;
  返回 0;
}

整数
pthread_rwlockattr_destroy (pthread_rwlockattr_t *rwlockattr)
{
  如果 (!pthread_rwlockattr::is_good_object (rwlockattr))
    返回 EINVAL;
  删除 (*rwlockattr);
  *rwlockattr = NULL;
  返回 0;
}

/* Barriers */

整数
pthread_barrier_init (pthread_barrier_t * bar,
                      常量 pthread_barrierattr_t * attr, 无符号 count)
{
  如果 (unlikely (bar == NULL))
    返回 EINVAL;

  *bar = 新建 pthread_barrier;
  返回 (*bar)->init (attr, count);
}

整数
pthread_barrier_destroy (pthread_barrier_t * bar)
{
  如果 (unlikely (! pthread_barrier::is_good_object (bar)))
    返回 EINVAL;

  整数 ret;
  ret = (*bar)->destroy ();
  如果 (ret == 0)
    delete_and_clear (bar);

  返回 ret;
}

整数
pthread_barrier_wait (pthread_barrier_t * bar)
{
  如果 (unlikely (! pthread_barrier::is_good_object (bar)))
    返回 EINVAL;

  返回 (*bar)->wait ();
}

/* Barrier attributes */

整数
pthread_barrierattr_init (pthread_barrierattr_t * battr)
{
  如果 (unlikely (battr == NULL))
    返回 EINVAL;

  *battr = 新建 pthread_barrierattr;
  (*battr)->shared = PTHREAD_PROCESS_PRIVATE;

  返回 0;
}

整数
pthread_barrierattr_setpshared (pthread_barrierattr_t * battr, 整数 shared)
{
  如果 (unlikely (! pthread_barrierattr::is_good_object (battr)))
    返回 EINVAL;

  如果 (unlikely (shared != PTHREAD_PROCESS_SHARED
                && shared != PTHREAD_PROCESS_PRIVATE))
    返回 EINVAL;

  (*battr)->shared = shared;
  返回 0;
}

整数
pthread_barrierattr_getpshared (常量 pthread_barrierattr_t * battr,
                                整数 * shared)
{
  如果 (unlikely (! pthread_barrierattr::is_good_object (battr)
                || shared == NULL))
    返回 EINVAL;

  *shared = (*battr)->shared;
  返回 0;
}

整数
pthread_barrierattr_destroy (pthread_barrierattr_t * battr)
{
  如果 (unlikely (! pthread_barrierattr::is_good_object (battr)))
    返回 EINVAL;

  delete_and_clear (battr);
  返回 0;
}

/* Thread clock ID */

整数
pthread_getcpuclockid (pthread_t thread, clockid_t *clk_id)
{
  如果 (!pthread::is_good_object (&thread))
    返回 (ESRCH);
  *clk_id = (clockid_t) THREADID_TO_CLOCKID (thread->getsequence_np ());
  返回 0;
}

}
