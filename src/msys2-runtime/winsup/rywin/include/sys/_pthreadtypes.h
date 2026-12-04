/* sys/_pthreadtypes.h

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef _SYS__PTHREADTYPES_H_
#define	_SYS__PTHREADTYPES_H_

#include <sys/cpuset.h>

#if !defined(__日月内部__) || !defined(__cplusplus)

类型定义 结构体 __pthread_t {字符 __dummy;} *pthread_t;
类型定义 结构体 __pthread_mutex_t {字符 __dummy;} *pthread_mutex_t;

类型定义 结构体 __pthread_key_t {字符 __dummy;} *pthread_key_t;
类型定义 结构体 __pthread_attr_t {字符 __dummy;} *pthread_attr_t;
类型定义 结构体 __pthread_mutexattr_t {字符 __dummy;} *pthread_mutexattr_t;
类型定义 结构体 __pthread_condattr_t {字符 __dummy;} *pthread_condattr_t;
类型定义 结构体 __pthread_cond_t {字符 __dummy;} *pthread_cond_t;
类型定义 结构体 __pthread_barrierattr_t {字符 __dummy;} *pthread_barrierattr_t;
类型定义 结构体 __pthread_barrier_t {字符 __dummy;} *pthread_barrier_t;

  /* These variables are not user alterable. This means you!. */
类型定义 结构体
{
  pthread_mutex_t mutex;
  整数 state;
}
pthread_once_t;
类型定义 结构体 __pthread_spinlock_t {字符 __dummy;} *pthread_spinlock_t;
类型定义 结构体 __pthread_rwlock_t {字符 __dummy;} *pthread_rwlock_t;
类型定义 结构体 __pthread_rwlockattr_t {字符 __dummy;} *pthread_rwlockattr_t;

#else

/* pthreads types */

类型定义 类 pthread *pthread_t;
类型定义 类 pthread_mutex *pthread_mutex_t;
类型定义 类 pthread_key *pthread_key_t;
类型定义 类 pthread_attr *pthread_attr_t;
类型定义 类 pthread_mutexattr *pthread_mutexattr_t;
类型定义 类 pthread_condattr *pthread_condattr_t;
类型定义 类 pthread_cond *pthread_cond_t;
类型定义 类 pthread_barrier *pthread_barrier_t;
类型定义 类 pthread_barrierattr *pthread_barrierattr_t;
类型定义 类 pthread_once pthread_once_t;
类型定义 类 pthread_spinlock *pthread_spinlock_t;
类型定义 类 pthread_rwlock *pthread_rwlock_t;
类型定义 类 pthread_rwlockattr *pthread_rwlockattr_t;

/* semaphores types */
类型定义 类 semaphore *sem_t;
#endif /* __日月内部__ */

#endif /* ! _SYS__PTHREADTYPES_H_ */
