/* sync.h: Header file for cygwin synchronization primitives.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#pragma once

/* FIXME: Note that currently this class cannot be allocated via `new' since
   there are issues with malloc and fork. */
类 muto
{
公开:
  字符 *name;
私有:
  LONG sync;	/* Used to serialize access to this class. */
  LONG waiters;	/* Number of threads waiting for lock. */
  HANDLE bruteforce; /* event handle used to control waiting for lock. */
公开:
  LONG visits;	/* Count of number of times a thread has called acquire. */
  空 *tls;	/* Tls of lock owner. */
  // class muto *next;

  /* The real constructor. */
  muto *init (常量 字符 *);

#if 0	/* FIXME: See comment in sync.cc */
  ~muto ()
#endif
  整数 acquire (DWORD ms = INFINITE); /* Acquire the lock. */
  整数 release (_cygtls * = &_my_tls); /* Release the lock. */

  布尔类型 acquired ();
  空 upforgrabs () {tls = 这个;}  // just set to an invalid address
  空 grab ();
  运算符 整数 () 常量 {返回 !!name;}
};

类 lock_process
{
  布尔类型 skip_unlock;
  静态 muto locker;
公开:
  静态 空 init () {locker.init ("lock_process");}
  空 dont_bother () {skip_unlock = 真;}
  lock_process (布尔类型 exiting = 假)
  {
    locker.acquire ();
    skip_unlock = exiting;
  }
  空 release ()
  {
    locker.release ();
    skip_unlock = 真;
  }
  ~lock_process ()
  {
    如果 (!skip_unlock)
      release ();
  }
  运算符 LONG () 常量 {返回 locker.visits; }
  静态 空 force_release (_cygtls *tid) {locker.release (tid);}
  友元 类 dtable;
  友元 类 fhandler_fifo;
};
