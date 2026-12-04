/* pthread.h: POSIX pthread interface

   Written by Marco Fuykschot <marco@ddi.nl>

   This file is part of Cygwin.

   This software is a copyrighted work licensed under the terms of the
   Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
   details. */

#include <sys/types.h>
#include <signal.h>
#include <sched.h>
#include <time.h>

#ifndef _PTHREAD_H
#define _PTHREAD_H

#ifdef __cplusplus
外部 "C"
{
#endif


/* Defines. (These are correctly defined here as per
   http://www.opengroup.org/onlinepubs/7908799/xsh/pthread.h.html */

#define PTHREAD_CANCEL_ASYNCHRONOUS 1
/* defaults are enable, deferred */
#define PTHREAD_CANCEL_ENABLE 0
#define PTHREAD_CANCEL_DEFERRED 0
#define PTHREAD_CANCEL_DISABLE 1
#define PTHREAD_CANCELED ((void *)-1)
#define PTHREAD_CREATE_DETACHED 1
/* the default : joinable */
#define PTHREAD_CREATE_JOINABLE 0
#define PTHREAD_EXPLICIT_SCHED 1
#define PTHREAD_INHERIT_SCHED 0
#define PTHREAD_MUTEX_RECURSIVE 0
#define PTHREAD_MUTEX_ERRORCHECK 1
#define PTHREAD_MUTEX_NORMAL 2
#define PTHREAD_MUTEX_DEFAULT PTHREAD_MUTEX_NORMAL
#define PTHREAD_MUTEX_INITIALIZER PTHREAD_NORMAL_MUTEX_INITIALIZER_NP
#define PTHREAD_ONCE_INIT { PTHREAD_MUTEX_INITIALIZER, 0 }
#if defined(_POSIX_THREAD_PRIO_INHERIT) && _POSIX_THREAD_PRIO_INHERIT >= 0
#define PTHREAD_PRIO_NONE 0
#define PTHREAD_PRIO_INHERIT 1
#define PTHREAD_PRIO_PROTECT 2
#endif
#define PTHREAD_PROCESS_SHARED 1
#define PTHREAD_PROCESS_PRIVATE 0
/* process is the default */
#define PTHREAD_SCOPE_PROCESS 0
#define PTHREAD_SCOPE_SYSTEM 1
#define PTHREAD_BARRIER_SERIAL_THREAD (-1)

/* This condition matches the one in <sys/_pthreadtypes.h> */
#if !defined(__日月内部__) || !defined(__cplusplus)
/* Constants for initializer macros */
外部 结构体 __pthread_mutex_t __pthread_recursive_mutex_initializer_np;
外部 结构体 __pthread_mutex_t __pthread_normal_mutex_initializer_np;
外部 结构体 __pthread_mutex_t __pthread_errorcheck_mutex_initializer_np;
外部 结构体 __pthread_cond_t __pthread_cond_initializer;
外部 结构体 __pthread_rwlock_t __pthread_rwlock_initializer;
#define PTHREAD_COND_INITIALIZER (&__pthread_cond_initializer)
#define PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP (&__pthread_recursive_mutex_initializer_np)
#define PTHREAD_NORMAL_MUTEX_INITIALIZER_NP (&__pthread_normal_mutex_initializer_np)
#define PTHREAD_ERRORCHECK_MUTEX_INITIALIZER_NP (&__pthread_errorcheck_mutex_initializer_np)
#define PTHREAD_RWLOCK_INITIALIZER (&__pthread_rwlock_initializer)
#else
/* Inside the Cygwin DLL's C++ code, using absolute linker symbols sometimes
   results in "relocation truncated to fit" errors due to being built with
   -mcmodel=small. */
#define PTHREAD_COND_INITIALIZER (pthread_cond_t)21
#define PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP (pthread_mutex_t)18
#define PTHREAD_NORMAL_MUTEX_INITIALIZER_NP (pthread_mutex_t)19
#define PTHREAD_ERRORCHECK_MUTEX_INITIALIZER_NP (pthread_mutex_t)20
#define PTHREAD_RWLOCK_INITIALIZER (pthread_rwlock_t)22
#endif

/* Register Fork Handlers */
整数 pthread_atfork (空 (*)(空), 空 (*)(空), 空 (*)(空));

/* Attributes */
整数 pthread_attr_destroy (pthread_attr_t *);
整数 pthread_attr_getdetachstate (常量 pthread_attr_t *, 整数 *);
整数 pthread_attr_getguardsize (常量 pthread_attr_t *, size_t *);
整数 pthread_attr_getinheritsched (常量 pthread_attr_t *, 整数 *);
整数 pthread_attr_getschedparam (常量 pthread_attr_t *, 结构体 sched_param *);
整数 pthread_attr_getschedpolicy (常量 pthread_attr_t *, 整数 *);
整数 pthread_attr_getscope (常量 pthread_attr_t *, 整数 *);
整数 pthread_attr_init (pthread_attr_t *);
整数 pthread_attr_setdetachstate (pthread_attr_t *, 整数);
整数 pthread_attr_setguardsize (pthread_attr_t *, size_t);
整数 pthread_attr_setinheritsched (pthread_attr_t *, 整数);
整数 pthread_attr_setschedparam (pthread_attr_t *, 常量 结构体 sched_param *);
整数 pthread_attr_setschedpolicy (pthread_attr_t *, 整数);
整数 pthread_attr_setscope (pthread_attr_t *, 整数);

#if __POSIX_VISIBLE >= 200112
整数 pthread_attr_getstack (常量 pthread_attr_t *, 空 **, size_t *);
整数 pthread_attr_setstack (pthread_attr_t *, 空 *, size_t);
#endif
#if __POSIX_VISIBLE < 200809
整数 pthread_attr_getstackaddr (常量 pthread_attr_t *, 空 **)
    属性 ((__deprecated__));
整数 pthread_attr_setstackaddr (pthread_attr_t *, 空 *)
    属性 ((__deprecated__));
#endif
整数 pthread_attr_getstacksize (常量 pthread_attr_t *, size_t *);
整数 pthread_attr_setstacksize (pthread_attr_t *, size_t);

整数 pthread_cancel (pthread_t);
/* Macros for cleanup_push and pop;
 * The function definitions are
void pthread_cleanup_push (void (*routine)(void*), void *arg);
void pthread_cleanup_pop (int execute);
*/
类型定义 空 (*__cleanup_routine_type) (空 *);
类型定义 结构体 _pthread_cleanup_handler
{
  __cleanup_routine_type function;
  空 *arg;
  结构体 _pthread_cleanup_handler *next;
} __pthread_cleanup_handler;

空 _pthread_cleanup_push (__pthread_cleanup_handler *handler);
空 _pthread_cleanup_pop (整数 execute);

#define pthread_cleanup_push(_fn, _arg) \
  do { \
    __pthread_cleanup_handler __cleanup_handler = { _fn, _arg, NULL }; \
    _pthread_cleanup_push(&__cleanup_handler)
#define pthread_cleanup_pop(_execute) \
    _pthread_cleanup_pop(_execute); \
  } while (0)

/* Condition variables */
整数 pthread_cond_broadcast (pthread_cond_t *);
整数 pthread_cond_destroy (pthread_cond_t *);
整数 pthread_cond_init (pthread_cond_t *, 常量 pthread_condattr_t *);
整数 pthread_cond_signal (pthread_cond_t *);
#if __GNU_VISIBLE
整数 pthread_cond_clockwait (pthread_cond_t *, pthread_mutex_t *,
			    clockid_t, 常量 结构体 timespec *);
#endif
整数 pthread_cond_timedwait (pthread_cond_t *,
			    pthread_mutex_t *, 常量 结构体 timespec *);
整数 pthread_cond_wait (pthread_cond_t *, pthread_mutex_t *);
整数 pthread_condattr_destroy (pthread_condattr_t *);
整数 pthread_condattr_getclock (常量 pthread_condattr_t *, clockid_t *);
整数 pthread_condattr_getpshared (常量 pthread_condattr_t *, 整数 *);
整数 pthread_condattr_init (pthread_condattr_t *);
整数 pthread_condattr_setclock (pthread_condattr_t *, clockid_t);
整数 pthread_condattr_setpshared (pthread_condattr_t *, 整数);

/* Barriers */
#if __POSIX_VISIBLE >= 200112
整数 pthread_barrierattr_init (pthread_barrierattr_t *);
整数 pthread_barrierattr_setpshared (pthread_barrierattr_t *, 整数);
整数 pthread_barrierattr_getpshared (常量 pthread_barrierattr_t *, 整数 *);
整数 pthread_barrierattr_destroy (pthread_barrierattr_t *);
整数 pthread_barrier_init (pthread_barrier_t *,
                          常量 pthread_barrierattr_t *, 无符号);
整数 pthread_barrier_destroy (pthread_barrier_t *);
整数 pthread_barrier_wait (pthread_barrier_t *);
#endif

/* Threads */
整数 pthread_create (pthread_t *, 常量 pthread_attr_t *,
		    空 *(*)(空 *), 空 *);
整数 pthread_detach (pthread_t);
整数 pthread_equal (pthread_t, pthread_t);
空 pthread_exit (空 *) 属性 ((不返回));
#if __POSIX_VISIBLE >= 200112
整数 pthread_getcpuclockid (pthread_t, clockid_t *);
#endif
整数 pthread_getschedparam (pthread_t, 整数 *, 结构体 sched_param *);
空 *pthread_getspecific (pthread_key_t);
整数 pthread_join (pthread_t, 空 **);
整数 pthread_key_create (pthread_key_t *, 空 (*)(空 *));
整数 pthread_key_delete (pthread_key_t);

/* Mutex's */
整数 pthread_mutex_destroy (pthread_mutex_t *);
整数 pthread_mutex_getprioceiling (常量 pthread_mutex_t *, 整数 *);
整数 pthread_mutex_init (pthread_mutex_t *, 常量 pthread_mutexattr_t *);
整数 pthread_mutex_lock (pthread_mutex_t *);
整数 pthread_mutex_setprioceiling (pthread_mutex_t *, 整数, 整数 *);
#if __GNU_VISIBLE
整数 pthread_mutex_clocklock (pthread_mutex_t *, clockid_t,
			     常量 结构体 timespec *);
#endif
整数 pthread_mutex_timedlock (pthread_mutex_t *, 常量 结构体 timespec *);
整数 pthread_mutex_trylock (pthread_mutex_t *);
整数 pthread_mutex_unlock (pthread_mutex_t *);
整数 pthread_mutexattr_destroy (pthread_mutexattr_t *);
整数 pthread_mutexattr_getprioceiling (常量 pthread_mutexattr_t *, 整数 *);
整数 pthread_mutexattr_getprotocol (常量 pthread_mutexattr_t *, 整数 *);
整数 pthread_mutexattr_getpshared (常量 pthread_mutexattr_t *, 整数 *);
整数 pthread_mutexattr_gettype (常量 pthread_mutexattr_t *, 整数 *);
整数 pthread_mutexattr_init (pthread_mutexattr_t *);
整数 pthread_mutexattr_setprioceiling (pthread_mutexattr_t *, 整数);
整数 pthread_mutexattr_setprotocol (pthread_mutexattr_t *, 整数);
整数 pthread_mutexattr_setpshared (pthread_mutexattr_t *, 整数);
整数 pthread_mutexattr_settype (pthread_mutexattr_t *, 整数);

/* Spinlocks */
#if __POSIX_VISIBLE >= 200112
整数 pthread_spin_destroy (pthread_spinlock_t *);
整数 pthread_spin_init (pthread_spinlock_t *, 整数);
整数 pthread_spin_lock (pthread_spinlock_t *);
整数 pthread_spin_trylock (pthread_spinlock_t *);
整数 pthread_spin_unlock (pthread_spinlock_t *);
#endif

/* RW Locks */
#if __XSI_VISIBLE >= 500 || __POSIX_VISIBLE >= 200112 || __cplusplus >= 201402L
整数 pthread_rwlock_destroy (pthread_rwlock_t *);
整数 pthread_rwlock_init (pthread_rwlock_t *, 常量 pthread_rwlockattr_t *);
整数 pthread_rwlock_rdlock (pthread_rwlock_t *);
#if __GNU_VISIBLE
整数 pthread_rwlock_clockrdlock (pthread_rwlock_t *, clockid_t,
				常量 结构体 timespec *);
#endif
整数 pthread_rwlock_timedrdlock (pthread_rwlock_t *, 常量 结构体 timespec *);
整数 pthread_rwlock_tryrdlock (pthread_rwlock_t *);
整数 pthread_rwlock_wrlock (pthread_rwlock_t *);
#if __GNU_VISIBLE
整数 pthread_rwlock_clockwrlock (pthread_rwlock_t *, clockid_t,
				常量 结构体 timespec *);
#endif
整数 pthread_rwlock_timedwrlock (pthread_rwlock_t *, 常量 结构体 timespec *);
整数 pthread_rwlock_trywrlock (pthread_rwlock_t *);
整数 pthread_rwlock_unlock (pthread_rwlock_t *);
整数 pthread_rwlockattr_init (pthread_rwlockattr_t *);
整数 pthread_rwlockattr_getpshared (常量 pthread_rwlockattr_t *, 整数 *);
整数 pthread_rwlockattr_setpshared (pthread_rwlockattr_t *, 整数);
整数 pthread_rwlockattr_destroy (pthread_rwlockattr_t *);
#endif

整数 pthread_once (pthread_once_t *, 空 (*)(空));

#if __XSI_VISIBLE >= 500
/* Concurrency levels - X/Open interface */
整数 pthread_getconcurrency (空);
整数 pthread_setconcurrency (整数);
#endif


pthread_t pthread_self (空);
整数 pthread_setcancelstate (整数, 整数 *);
整数 pthread_setcanceltype (整数, 整数 *);
整数 pthread_setschedparam (pthread_t, 整数, 常量 结构体 sched_param *);
整数 pthread_setschedprio (pthread_t, 整数);
整数 pthread_setspecific (pthread_key_t, 常量 空 *);
空 pthread_testcancel (空);

/* Non posix calls */

#if __GNU_VISIBLE
整数 pthread_getaffinity_np (pthread_t, size_t, cpu_set_t *);
整数 pthread_getattr_np (pthread_t, pthread_attr_t *);
整数 pthread_getname_np (pthread_t, 字符 *, size_t) 属性((__nonnull__(2)));
整数 pthread_setaffinity_np (pthread_t, size_t, 常量 cpu_set_t *);
整数 pthread_setname_np (pthread_t, 常量 字符 *) 属性((__nonnull__(2)));
整数 pthread_sigqueue (pthread_t, 整数, 常量 联合体 sigval);
整数 pthread_timedjoin_np (pthread_t, 空 **, 常量 结构体 timespec *);
整数 pthread_tryjoin_np (pthread_t, 空 **);
#endif
#if __BSD_VISIBLE || __GNU_VISIBLE
整数 pthread_yield (空);
#endif
#if __MISC_VISIBLE /* HP-UX, others? */
整数 pthread_suspend (pthread_t);
整数 pthread_continue (pthread_t);
#endif

#ifdef __cplusplus
}
#endif

#endif /* _PTHREAD_H */
