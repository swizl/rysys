/* cygthread.h

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef _CYGTHREAD_H
#define _CYGTHREAD_H

类型定义 空 (*LPVOID_THREAD_START_ROUTINE) (空 *) 属性((noreturn));		// Input queue thread

类 cygthread
{
  LONG inuse;
  DWORD id;
  HANDLE h;
  HANDLE ev;
  HANDLE thread_sync;
  空 *stack_ptr;
  常量 字符 *__name;
#ifdef DEBUGGING
  常量 字符 *__oldname;
  布尔类型 terminated;
#endif
  LPTHREAD_START_ROUTINE func;
  无符号 arglen;
  VOID *arg;
  布尔类型 is_freerange;
  静态 布尔类型 exiting;
  HANDLE notify_detached;
  空 create ();
  静态 空 CALLBACK async_create (ULONG_PTR);
 公开:
  布尔类型 terminate_thread ();
  静态 DWORD stub (VOID *);
  静态 DWORD simplestub (VOID *);
  静态 DWORD main_thread_id;
  静态 常量 字符 *name (DWORD = 0);
  空 callfunc (布尔类型) 属性 ((noinline, ));
  空 auto_release () {func = NULL;}
  空 release (布尔类型);
  cygthread (LPTHREAD_START_ROUTINE start, 无符号 n, LPVOID param, 常量 字符 *name, HANDLE notify = NULL)
  : __name (name), func (start), arglen (n), arg (param),
  notify_detached (notify)
  {
    create ();
  }
  cygthread (LPVOID_THREAD_START_ROUTINE start, LPVOID param, 常量 字符 *name)
  : __name (name), func ((LPTHREAD_START_ROUTINE) start), arglen (0),
    arg (param), notify_detached (NULL)
  {
    QueueUserAPC (async_create, GetCurrentThread (), (ULONG_PTR) 这个);
  }
  cygthread (LPTHREAD_START_ROUTINE start, LPVOID param, 常量 字符 *name, HANDLE notify = NULL)
  : __name (name), func (start), arglen (0), arg (param),
  notify_detached (notify)
  {
    create ();
  }
  cygthread (LPVOID_THREAD_START_ROUTINE start, 无符号 n, LPVOID param, 常量 字符 *name)
  : __name (name), func ((LPTHREAD_START_ROUTINE) start), arglen (n),
    arg (param), notify_detached (NULL)
  {
    QueueUserAPC (async_create, GetCurrentThread (), (ULONG_PTR) 这个);
  }
  cygthread () {};
  静态 空 init ();
  布尔类型 detach (HANDLE = NULL);
  运算符 HANDLE ();
  空 * 运算符 新建 (size_t);
  静态 cygthread *freerange ();
  静态 空 terminate ();
  HANDLE thread_handle () 常量 {返回 h;}
  布尔类型 SetThreadPriority (整数 nPriority) {返回 ::SetThreadPriority (h, nPriority);}
  空 zap_h ()
  {
    CloseHandle (h);
    h = NULL;
  }
};

#define cygself NULL
#endif /*_CYGTHREAD_H*/
