/* semaphore.h: POSIX semaphore interface

   Written by Robert Collins <rbtcollins@hotmail.com>

   This file is part of Cygwin.

   This software is a copyrighted work licensed under the terms of the
   Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
   details. */

#include <sys/types.h>

#ifndef _SEMAPHORE_H
#define _SEMAPHORE_H

#ifdef __cplusplus
外部 "C"
{
#endif

#ifndef __日月内部__
  类型定义 结构体 __sem_t {字符 __dummy;} *sem_t;
#endif

#define SEM_FAILED ((sem_t *) 0)

/* Semaphores */
  整数 sem_init (sem_t *__sem, 整数 __pshared, 无符号 整数 __value);
  整数 sem_destroy (sem_t *__sem);
  sem_t *sem_open (常量 字符 *__name, 整数 __oflag, ...);
  整数 sem_close (sem_t *__sem);
  整数 sem_unlink (常量 字符 *__name);
  整数 sem_wait (sem_t *__sem);
  整数 sem_trywait (sem_t *__sem);
#if __GNU_VISIBLE
  整数 sem_clockwait (sem_t *__sem, clockid_t __clock_id, 常量 结构体 timespec *__abstime);
#endif
  整数 sem_timedwait (sem_t *__sem, 常量 结构体 timespec *__abstime);
  整数 sem_post (sem_t *__sem);
  整数 sem_getvalue (sem_t *__sem, 整数 *__sval);

#ifdef __cplusplus
}
#endif

#endif				/* _SEMAPHORE_H */
