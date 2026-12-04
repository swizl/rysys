// -*- C++ -*-
/* thread.h: Locking and threading module definitions

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#pragma once

#define LOCK_MMAP_LIST   1

#define WRITE_LOCK 1
#define READ_LOCK  2

/* resource.cc */
外部 size_t get_rlimit_stack (空);

/* thread.cc */
字符 *mythreadname (空);

#include <pthread.h>
#include <limits.h>
#include "security.h"
#include <errno.h>
#include "cygerrno.h"
#include "cygwait.h"

类 fast_mutex
{
公开:
  fast_mutex () :
    tid (0), counter_self (0), lock_counter (0), win32_obj_id (0)
  {
  }

  ~fast_mutex ()
  {
    如果(win32_obj_id)
      CloseHandle (win32_obj_id);
  }

  布尔类型 init ()
  {
    lock_counter = 0;
    win32_obj_id = ::CreateEvent (&sec_none_nih, 假, 假, NULL);
    如果 (!win32_obj_id)
      {
	debug_printf ("CreateEvent failed. %E");
	返回 假;
      }
    返回 真;
  }

  空 lock ()
  {
    如果 (!locked () && InterlockedIncrement (&lock_counter) != 1)
      cygwait (win32_obj_id, cw_infinite, cw_sig | cw_sig_restart);
    tid = GetCurrentThreadId ();
    counter_self++;
  }

  空 unlock ()
  {
    如果 (!locked () || --counter_self > 0)
      返回;
    tid = 0;
    如果 (InterlockedDecrement (&lock_counter))
      ::SetEvent (win32_obj_id);
  }

  布尔类型 locked ()
  {
    返回 tid == GetCurrentThreadId ();
  }

私有:
  DWORD tid;
  整数 counter_self;
  LONG lock_counter;
  HANDLE win32_obj_id;
};

类 per_process;
类 pinfo;

#define PTHREAD_MAGIC 0xdf0df045
#define PTHREAD_MUTEX_MAGIC PTHREAD_MAGIC+1
#define PTHREAD_KEY_MAGIC PTHREAD_MAGIC+2
#define PTHREAD_ATTR_MAGIC PTHREAD_MAGIC+3
#define PTHREAD_MUTEXATTR_MAGIC PTHREAD_MAGIC+4
#define PTHREAD_COND_MAGIC PTHREAD_MAGIC+5
#define PTHREAD_CONDATTR_MAGIC PTHREAD_MAGIC+6
#define SEM_MAGIC PTHREAD_MAGIC+7
#define PTHREAD_ONCE_MAGIC PTHREAD_MAGIC+8
#define PTHREAD_RWLOCK_MAGIC PTHREAD_MAGIC+9
#define PTHREAD_RWLOCKATTR_MAGIC PTHREAD_MAGIC+10
#define PTHREAD_SPINLOCK_MAGIC PTHREAD_MAGIC+11
#define PTHREAD_BARRIER_MAGIC PTHREAD_MAGIC+12
#define PTHREAD_BARRIERATTR_MAGIC PTHREAD_MAGIC+13

#define MUTEX_OWNER_ANONYMOUS ((pthread_t) -1)

类型定义 uint32_t thread_magic_t;

/* verifyable_object should not be defined here - it's a general purpose class */

类 verifyable_object
{
公开:
  thread_magic_t magic;

  verifyable_object (thread_magic_t verifyer): magic (verifyer) {}
  虚函数 ~verifyable_object () { magic = 0; }
};

类型定义 枚举
{
  VALID_OBJECT,
  INVALID_OBJECT,
  VALID_STATIC_OBJECT
} verifyable_object_state;

模板 <类 list_node> 内联 空
List_insert (fast_mutex &mx, list_node *&head, list_node *node)
{
  如果 (!node)
    返回;
  mx.lock ();
  做
    node->next = head;
  当 (InterlockedCompareExchangePointer ((PVOID 易变 *) &head,
					    node, node->next) != node->next);
  mx.unlock ();
}

模板 <类 list_node> 内联 空
List_insert_nolock (list_node *&head, list_node *node)
{
  如果 (!node)
    返回;
  做
    node->next = head;
  当 (InterlockedCompareExchangePointer ((PVOID 易变 *) &head,
					    node, node->next) != node->next);
}

模板 <类 list_node> 内联 空
List_remove (fast_mutex &mx, list_node *&head, list_node *node)
{
  如果 (!node)
    返回;
  mx.lock ();
  如果 (head)
    {
      如果 (InterlockedCompareExchangePointer ((PVOID 易变 *) &head,
					     node->next, node) != node)
	{
	  list_node *cur = head;

	  当 (cur->next && node != cur->next)
	    cur = cur->next;
	  如果 (node == cur->next)
	    cur->next = cur->next->next;
	}
    }
  mx.unlock ();
}


模板 <类 list_node> 类 List
{
 公开:
  List() : head(NULL)
  {
    mx_init ();
  }

  ~List()
  {
  }

  空 fixup_after_fork ()
  {
    mx_init ();
  }

  空 insert (list_node *node)
  {
    List_insert (mx, head, node);
  }

  空 remove (list_node *node)
  {
    List_remove (mx, head, node);
  }

  空 for_each (空 (list_node::*callback) ())
  {
    mx.lock ();
    list_node *cur = head;
    当 (cur)
      {
	(cur->*callback) ();
	cur = cur->next;
      }
    mx.unlock ();
  }

  fast_mutex mx;
  list_node *head;

保护:
  空 mx_init ()
  {
    如果 (!mx.init ())
      api_fatal ("Could not create mutex for list synchronisation.");
  }
};

类 pthread_key: 公开 verifyable_object
{
  DWORD tls_index;
  静态 布尔类型 iterate_dtors_once_more;
公开:
  静态 布尔类型 is_good_object (pthread_key_t 常量 *);

  整数 set (常量 空 *value) {TlsSetValue (tls_index, (空 *) value); 返回 0;}
  空 *get () 常量 {返回 TlsGetValue (tls_index);}

  pthread_key (空 (*)(空 *));
  ~pthread_key ();
  静态 空 fixup_before_fork ()
  {
    keys.for_each (&pthread_key::_fixup_before_fork);
  }

  静态 空 fixup_after_fork ()
  {
    keys.fixup_after_fork ();
    keys.for_each (&pthread_key::_fixup_after_fork);
  }

  静态 空 run_all_destructors ()
  {
    /* POSIX requires at least four iterations of running destructors:

       If, after all the destructors have been called for all non-NULL
       values with associated destructors, there are still some non-NULL
       values with associated destructors, then the process is repeated.
       If, after at least {PTHREAD_DESTRUCTOR_ITERATIONS} iterations of
       destructor calls for outstanding non-NULL values, there are still
       some non-NULL values with associated destructors, implementations
       may stop calling destructors, or they may continue calling
       destructors until no non-NULL values with associated destructors
       exist, even though this might result in an infinite loop. */
    循环 (整数 i = 0; i < PTHREAD_DESTRUCTOR_ITERATIONS; ++i)
      {
	iterate_dtors_once_more = 假;
	keys.for_each (&pthread_key::run_destructor);
	如果 (!iterate_dtors_once_more)
	  中断;
      }
  }

  /* List support calls */
  类 pthread_key *next;
私有:
  静态 List<pthread_key> keys;
  空 _fixup_before_fork ();
  空 _fixup_after_fork ();
  空 (*destructor) (空 *);
  空 run_destructor ();
  空 *fork_buf;
};

类 pthread_attr: 公开 verifyable_object
{
公开:
  静态 布尔类型 is_good_object(pthread_attr_t 常量 *);
  整数 joinable;
  整数 contentionscope;
  整数 inheritsched;
  结构体 sched_param schedparam;
  空 *stackaddr;
  size_t stacksize;
  size_t guardsize;
  字符 *name;

  pthread_attr ();
  ~pthread_attr ();
};

类 pthread_mutexattr: 公开 verifyable_object
{
公开:
  静态 布尔类型 is_good_object(pthread_mutexattr_t 常量 *);
  整数 pshared;
  整数 mutextype;
  pthread_mutexattr ();
  ~pthread_mutexattr ();
};

类 pthread_mutex: 公开 verifyable_object
{
公开:
  静态 空 init_mutex ();
  静态 整数 init (pthread_mutex_t *, 常量 pthread_mutexattr_t *attr,
		   常量 pthread_mutex_t);
  静态 布尔类型 is_good_object (pthread_mutex_t 常量 *);
  静态 布尔类型 is_initializer (pthread_mutex_t 常量 *);
  静态 布尔类型 is_initializer_or_object (pthread_mutex_t 常量 *);
  静态 布尔类型 is_initializer_or_bad_object (pthread_mutex_t 常量 *);

  整数 lock (PLARGE_INTEGER timeout = NULL);
  整数 trylock ();
  整数 unlock ();
  整数 destroy ();
  空 set_type (整数 in_type) {type = in_type;}

  整数 lock_recursive ()
  {
    如果 (recursion_counter == UINT_MAX)
      返回 EAGAIN;
    recursion_counter++;
    返回 0;
  }

  布尔类型 can_be_unlocked ();

  pthread_mutex (pthread_mutexattr * = NULL);
  pthread_mutex (pthread_mutex_t *, pthread_mutexattr *);
  ~pthread_mutex ();

  类 pthread_mutex *next;
  静态 空 fixup_after_fork ()
  {
    mutexes.fixup_after_fork ();
    mutexes.for_each (&pthread_mutex::_fixup_after_fork);
  }

保护:
  LONG lock_counter;
  HANDLE win32_obj_id;
  pthread_t owner;
#ifdef DEBUGGING
  DWORD tid;		/* the thread id of the owner */
#endif

  空 set_shared (整数 in_shared) { pshared = in_shared; }
  空 set_owner (pthread_t self)
  {
    recursion_counter = 1;
    owner = self;
#ifdef DEBUGGING
    tid = GetCurrentThreadId ();
#endif
  }

  静态 常量 pthread_t _new_mutex;
  静态 常量 pthread_t _unlocked_mutex;
  静态 常量 pthread_t _destroyed_mutex;

私有:
  无符号 整数 recursion_counter;
  LONG condwaits;
  整数 type;
  整数 pshared;

  布尔类型 no_owner ();
  空 _fixup_after_fork ();

  静态 List<pthread_mutex> mutexes;
  静态 fast_mutex mutex_initialization_lock;
  友元 类 pthread_cond;
};

类 pthread_spinlock: 公开 pthread_mutex
{
公开:
  静态 布尔类型 is_good_object (pthread_spinlock_t 常量 *);
  静态 整数 init (pthread_spinlock_t *, 整数);

  整数 lock ();
  整数 unlock ();

  pthread_spinlock (整数);
};

类 _cygtls;
类 pthread: 公开 verifyable_object
{
公开:
  HANDLE win32_obj_id;
  类 pthread_attr attr;
  空 *(*function) (空 *);
  空 *arg;
  空 *return_ptr;
  布尔类型 valid;
  布尔类型 suspended;
  布尔类型 canceled;
  整数 cancelstate, canceltype;
  _cygtls *cygtls;
  HANDLE cancel_event;
  pthread_t joiner;

  虚函数 布尔类型 create (空 *(*)(空 *), pthread_attr *, 空 *);

  pthread ();
  虚函数 ~pthread ();

  静态 空 init_mainthread ();
  静态 布尔类型 is_good_object(pthread_t 常量 *);
  静态 空 atforkprepare();
  静态 空 atforkparent();
  静态 空 atforkchild();

  /* API calls */
  静态 整数 cancel (pthread_t);
  静态 整数 join (pthread_t * thread, 空 **return_val, PLARGE_INTEGER);
  静态 整数 detach (pthread_t * thread);
  静态 整数 create (pthread_t * thread, 常量 pthread_attr_t * attr,
			      空 *(*start_routine) (空 *), 空 *arg);
  静态 整数 once (pthread_once_t *, 空 (*)(空));
  静态 整数 atfork(空 (*)(空), 空 (*)(空), 空 (*)(空));
  静态 整数 suspend (pthread_t * thread);
  静态 整数 resume (pthread_t * thread);

  虚函数 空 exit (空 *value_ptr) 属性 ((noreturn));

  虚函数 整数 cancel ();

  虚函数 空 testcancel ();
  静态 HANDLE get_cancel_event ();
  静态 空 static_cancel_self () 属性 ((noreturn));

  虚函数 整数 setcancelstate (整数 state, 整数 *oldstate);
  虚函数 整数 setcanceltype (整数 type, 整数 *oldtype);

  虚函数 空 push_cleanup_handler (__pthread_cleanup_handler *handler);
  虚函数 空 pop_cleanup_handler (整数 常量 execute);

  静态 pthread* self ();
  静态 DWORD thread_init_wrapper (空 *);

  虚函数 无符号 长整型 getsequence_np();

  静态 整数 equal (pthread_t t1, pthread_t t2)
  {
    返回 t1 == t2;
  }

  /* List support calls */
  类 pthread *next;
  静态 空 fixup_after_fork ()
  {
    threads.fixup_after_fork ();
    threads.for_each (&pthread::_fixup_after_fork);
  }

  静态 空 suspend_all_except_self ()
  {
    threads.for_each (&pthread::suspend_except_self);
  }

  静态 空 resume_all ()
  {
    threads.for_each (&pthread::resume);
  }

私有:
  静态 List<pthread> threads;
  DWORD thread_id;
  __pthread_cleanup_handler *cleanup_stack;
  pthread_mutex mutex;
  sigset_t parent_sigmask;

  空 suspend_except_self ();
  空 resume ();

  空 _fixup_after_fork ();

  空 pop_all_cleanup_handlers ();
  空 precreate (pthread_attr *);
  空 postcreate ();
  布尔类型 create_cancel_event ();
  空 set_tls_self_pointer ();
  空 cancel_self () 属性 ((noreturn));
  DWORD get_thread_id ();
};

类 pthread_null : 公开 pthread
{
  公开:
  静态 pthread *get_null_pthread();
  ~pthread_null();

  /* From pthread These should never get called
  * as the ojbect is not verifyable
  */
  布尔类型 create (空 *(*)(空 *), pthread_attr *, 空 *);
  空 exit (空 *value_ptr) 属性 ((noreturn));
  整数 cancel ();
  空 testcancel ();
  整数 setcancelstate (整数 state, 整数 *oldstate);
  整数 setcanceltype (整数 type, 整数 *oldtype);
  空 push_cleanup_handler (__pthread_cleanup_handler *handler);
  空 pop_cleanup_handler (整数 常量 execute);
  无符号 长整型 getsequence_np();

  私有:
  pthread_null ();
  静态 pthread_null _instance;
};

类 pthread_condattr: 公开 verifyable_object
{
公开:
  静态 布尔类型 is_good_object(pthread_condattr_t 常量 *);
  整数 shared;
  clockid_t clock_id;

  pthread_condattr ();
  ~pthread_condattr ();
};

类 pthread_cond: 公开 verifyable_object
{
公开:
  静态 布尔类型 is_good_object (pthread_cond_t 常量 *);
  静态 布尔类型 is_initializer (pthread_cond_t 常量 *);
  静态 布尔类型 is_initializer_or_object (pthread_cond_t 常量 *);
  静态 布尔类型 is_initializer_or_bad_object (pthread_cond_t 常量 *);
  静态 空 init_mutex ();
  静态 整数 init (pthread_cond_t *, 常量 pthread_condattr_t *);

  整数 shared;
  clockid_t clock_id;

  LONG waiting;
  LONG pending;
  HANDLE sem_wait;

  pthread_mutex mtx_in;
  pthread_mutex mtx_out;

  pthread_mutex_t mtx_cond;

  空 unblock (常量 布尔类型 all);
  整数 wait (pthread_mutex_t mutex, PLARGE_INTEGER timeout = NULL);

  pthread_cond (pthread_condattr *);
  ~pthread_cond ();

  类 pthread_cond * next;
  静态 空 fixup_after_fork ()
  {
    conds.fixup_after_fork ();
    conds.for_each (&pthread_cond::_fixup_after_fork);
  }

私有:
  空 _fixup_after_fork ();

  静态 List<pthread_cond> conds;
  静态 fast_mutex cond_initialization_lock;
};


类 pthread_barrierattr: 公开 verifyable_object
{
公开:
  静态 布尔类型 is_good_object(pthread_barrierattr_t 常量 *);
  整数 shared;

  pthread_barrierattr ();
  ~pthread_barrierattr ();
};


类 pthread_barrier: 公开 verifyable_object
{
公开:
  静态 布尔类型 is_good_object(pthread_barrier_t 常量 *);

  pthread_mutex_t mtx; /* Mutex protecting everything below. */
  pthread_cond_t cond; /* Conditional variable to wait on. */
  无符号 cnt; /* Barrier count. Threads to wait for. */
  uint64_t cyc; /* Cycle count. */
  无符号 wt; /* Already waiting threads count. */

  整数 init (常量 pthread_barrierattr_t *, 无符号);
  整数 wait();
  整数 destroy ();

  pthread_barrier ();
  ~pthread_barrier ();
};


类 pthread_rwlockattr: 公开 verifyable_object
{
公开:
  静态 布尔类型 is_good_object(pthread_rwlockattr_t 常量 *);
  整数 shared;

  pthread_rwlockattr ();
  ~pthread_rwlockattr ();
};

类 pthread_rwlock: 公开 verifyable_object
{
公开:
  静态 布尔类型 is_good_object (pthread_rwlock_t 常量 *);
  静态 布尔类型 is_initializer (pthread_rwlock_t 常量 *);
  静态 布尔类型 is_initializer_or_object (pthread_rwlock_t 常量 *);
  静态 布尔类型 is_initializer_or_bad_object (pthread_rwlock_t 常量 *);
  静态 空 init_mutex ();
  静态 整数 init (pthread_rwlock_t *, 常量 pthread_rwlockattr_t *);

  整数 shared;

  uint32_t waiting_readers;
  uint32_t waiting_writers;
  pthread_t writer;
  结构体 RWLOCK_READER
  {
    结构体 RWLOCK_READER *next;
    pthread_t thread;
    uint32_t n;
    RWLOCK_READER (): next (NULL), thread (pthread::self ()), n (0) {}
  } *readers;
  fast_mutex readers_mx;

  整数 rdlock (PLARGE_INTEGER timeout = NULL);
  整数 tryrdlock ();

  整数 wrlock (PLARGE_INTEGER timeout = NULL);
  整数 trywrlock ();

  整数 unlock ();

  pthread_mutex mtx;
  pthread_cond cond_readers;
  pthread_cond cond_writers;

  pthread_rwlock (pthread_rwlockattr *);
  ~pthread_rwlock ();

  类 pthread_rwlock * next;
  静态 空 fixup_after_fork ()
  {
    rwlocks.fixup_after_fork ();
    rwlocks.for_each (&pthread_rwlock::_fixup_after_fork);
  }

私有:
  静态 List<pthread_rwlock> rwlocks;

  RWLOCK_READER *add_reader ();
  空 remove_reader (结构体 RWLOCK_READER *rd);
  结构体 RWLOCK_READER *lookup_reader ();

  空 release ()
  {
    如果 (waiting_writers)
      {
	如果 (!readers)
	  cond_writers.unblock (假);
      }
    否则 如果 (waiting_readers)
      cond_readers.unblock (真);
  }


  静态 空 rdlock_cleanup (空 *arg);
  静态 空 wrlock_cleanup (空 *arg);

  空 _fixup_after_fork ();

  静态 fast_mutex rwlock_initialization_lock;
};

类 pthread_once
{
公开:
  pthread_mutex_t mutex;
  易变 整数 state;
};

/* shouldn't be here */
类 semaphore: 公开 verifyable_object
{
公开:
  静态 布尔类型 is_good_object(sem_t 常量 *);
  /* API calls */
  静态 整数 init (sem_t *sem, 整数 pshared, 无符号 整数 value);
  静态 整数 destroy (sem_t *sem);
  静态 sem_t *open (无符号 长整型 长整型 hash, LUID luid, 整数 fd, 整数 oflag,
		      mode_t mode, 无符号 整数 value, 布尔类型 &wasopen);
  静态 整数 close (sem_t *sem);
  静态 整数 wait (sem_t *sem);
  静态 整数 post (sem_t *sem);
  静态 整数 getvalue (sem_t *sem, 整数 *sval);
  静态 整数 trywait (sem_t *sem);
  静态 整数 clockwait (sem_t *sem, clockid_t clock_id,
			常量 结构体 timespec *abstime);

  静态 整数 getinternal (sem_t *sem, 整数 *sfd, 无符号 长整型 长整型 *shash,
			  LUID *sluid, 无符号 整数 *sval);

  HANDLE win32_obj_id;
  整数 shared;
  LONG currentvalue;
  LONG startvalue;
  整数 fd;
  无符号 长整型 长整型 hash;
  LUID luid;
  sem_t *sem;

  semaphore (整数, 无符号 整数);
  semaphore (无符号 长整型 长整型, LUID, 整数, sem_t *, 整数, mode_t, 无符号 整数);
  ~semaphore ();

  类 semaphore * next;
  静态 空 fixup_before_fork ()
  {
    semaphores.for_each (&semaphore::_fixup_before_fork);
  }
  静态 空 fixup_after_fork ()
  {
    semaphores.fixup_after_fork ();
    semaphores.for_each (&semaphore::_fixup_after_fork);
  }
  静态 空 terminate ()
  {
    save_errno save;
    semaphores.for_each (&semaphore::_terminate);
  }

私有:
  空 _post ();
  整数 _getvalue (整数 *sval);
  整数 _trywait ();
  整数 _wait (PLARGE_INTEGER timeout = NULL);

  空 _fixup_before_fork ();
  空 _fixup_after_fork ();
  空 _terminate ();

  静态 List<semaphore> semaphores;
};

类 callback
{
公开:
  空 (*cb)(空);
  类 callback * next;
};

结构体 MTinterface
{
  // General
  整数 concurrency;
  LONG threadcount;

  callback *pthread_prepare;
  callback *pthread_child;
  callback *pthread_parent;

  空 Init ();
  空 fixup_before_fork ();
  空 fixup_after_fork ();

#if 0 // avoid initialization since zero is implied and
  MTinterface () :
    concurrency (0), threadcount (0),
    pthread_prepare (NULL), pthread_child (NULL), pthread_parent (NULL)
  {
  }
#endif
};

#define MT_INTERFACE user_data->threadinterface
