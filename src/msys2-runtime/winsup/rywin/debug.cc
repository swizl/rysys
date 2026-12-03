/* debug.cc

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include "cygerrno.h"
#ifdef DEBUGGING
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#endif

#undef CloseHandle

#ifdef DEBUGGING
/* Here lies extra debugging routines which help track down internal
   Cygwin problems when compiled with -DDEBUGGING . */
#define NFREEH (sizeof (cygheap->debug.freeh) / sizeof (cygheap->debug.freeh[0]))

类 lock_debug
{
  静态 NO_COPY SRWLOCK lock;
 公开:
  lock_debug () { AcquireSRWLockExclusive (&lock); }
  ~lock_debug () { ReleaseSRWLockExclusive (&lock); }
};

SRWLOCK NO_COPY lock_debug::lock = SRWLOCK_INIT;

静态 布尔类型 mark_closed (常量 字符 *, 整数, HANDLE, 常量 字符 *, 布尔类型);

/* Find a registered handle in the linked list of handles. */
静态 handle_list *
find_handle (HANDLE h)
{
  handle_list *hl;
  循环 (hl = &cygheap->debug.starth; hl->next != NULL; hl = hl->next)
    如果 (hl->next->h == h)
      跳转 out;
  hl = NULL;

out:
  返回 hl;
}

空
verify_handle (常量 字符 *func, 整数 ln, HANDLE h)
{
  lock_debug here;
  handle_list *hl = find_handle (h);
  如果 (!hl)
    返回;
  system_printf ("%s:%d - multiple attempts to add handle %p", func, ln, h);

  system_printf (" previously allocated by %s:%d(%s<%p>) winpid %d",
		 hl->func, hl->ln, hl->name, hl->h, hl->pid);
}

空
setclexec (HANDLE oh, HANDLE nh, 布尔类型 not_inheriting)
{
  lock_debug here;
  handle_list *hl = find_handle (oh);
  如果 (hl)
    {
      hl = hl->next;
      hl->inherited = !not_inheriting;
      hl->h = nh;
    }
}

/* Create a new handle record */
静态 handle_list *
newh ()
{
  handle_list *hl;

  循环 (hl = cygheap->debug.freeh; hl < cygheap->debug.freeh + NFREEH; hl++)
    如果 (hl->name == NULL)
      返回 hl;

  返回 NULL;
}

空
modify_handle (常量 字符 *func, 整数 ln, HANDLE h, 常量 字符 *name, 布尔类型 inh)
{
  lock_debug here;
  handle_list *hl = find_handle (h);
  如果 (!hl)
    {
      system_printf ("%s:%d handle %s<%p> not found", func, ln, name, h);
      返回;
    }
  hl->next->inherited = inh;
  debug_printf ("%s:%d set handle %s<%p> inheritance flag to %d", func, ln,
		name, h, inh);
}

/* Add a handle to the linked list of known handles. */
空
add_handle (常量 字符 *func, 整数 ln, HANDLE h, 常量 字符 *name, 布尔类型 inh)
{
  handle_list *hl;

  如果 (!cygheap)
    返回;

  lock_debug here;
  如果 ((hl = find_handle (h)))
    {
      hl = hl->next;
      如果 (hl->name == name && hl->func == func && hl->ln == ln)
	返回;
      system_printf ("%s:%d - multiple attempts to add handle %s<%p>", func,
		     ln, name, h);
      system_printf (" previously allocated by %s:%d(%s<%p>) winpid %d",
		     hl->func, hl->ln, hl->name, hl->h, hl->pid);
      返回;
    }

  如果 ((hl = newh ()) == NULL)
    {
      debug_printf ("couldn't allocate memory for %s(%d): %s(%p)",
		    func, ln, name, h);
      返回;
    }
  hl->h = h;
  hl->name = name;
  hl->func = func;
  hl->ln = ln;
  hl->inherited = inh;
  hl->pid = GetCurrentProcessId ();
  hl->next = cygheap->debug.starth.next;
  cygheap->debug.starth.next = hl;
  SetHandleInformation (h, HANDLE_FLAG_PROTECT_FROM_CLOSE, HANDLE_FLAG_PROTECT_FROM_CLOSE);
  debug_printf ("protecting handle '%s'(%p), inherited flag %d", hl->name, hl->h, hl->inherited);
}

静态 空
delete_handle (handle_list *hl)
{
  handle_list *hnuke = hl->next;
  debug_printf ("nuking handle '%s' (%p)", hnuke->name, hnuke->h);
  hl->next = hnuke->next;
  memset (hnuke, 0, 大小 (*hnuke));
}

空
debug_fixup_after_fork_exec ()
{
  /* No lock needed at this point */
  handle_list *hl;
  循环 (hl = &cygheap->debug.starth; hl->next != NULL; /* nothing */)
    如果 (hl->next->inherited)
      hl = hl->next;
    否则
      delete_handle (hl);	// removes hl->next
}

静态 布尔类型
mark_closed (常量 字符 *func, 整数 ln, HANDLE h, 常量 字符 *name, 布尔类型 force)
{
  handle_list *hl;

  如果 (!cygheap)
    返回 真;

  如果 ((hl = find_handle (h)) && !force)
    {
      hl = hl->next;
      system_printf ("attempt to close protected handle %s:%d(%s<%p>) winpid %d",
		     hl->func, hl->ln, hl->name, hl->h, hl->pid);
      system_printf (" by %s:%d(%s<%p>)", func, ln, name, h);
      返回 假;
    }

  handle_list *hln;
  如果 (hl && (hln = hl->next) && strcmp (name, hln->name) != 0)
    {
      system_printf ("closing protected handle %s:%d(%s<%p>)",
		     hln->func, hln->ln, hln->name, hln->h);
      system_printf (" by %s:%d(%s<%p>)", func, ln, name, h);
    }

  如果 (hl)
    delete_handle (hl);

  返回 真;
}

/* Close a known handle.  Complain if !force and closing a known handle or
   if the name of the handle being closed does not match the registered name. */
布尔类型
close_handle (常量 字符 *func, 整数 ln, HANDLE h, 常量 字符 *name, 布尔类型 force)
{
  布尔类型 ret;

  lock_debug here;
  如果 (!mark_closed (func, ln, h, name, force))
    返回 假;

  SetHandleInformation (h, HANDLE_FLAG_PROTECT_FROM_CLOSE, 0);
  ret = CloseHandle (h);

  如果 (!ret)
    {
      system_printf ("CloseHandle(%s<%p>) failed %s:%d, %E", name, h, func, ln);
      try_to_debug ();
    }
  返回 ret;
}
#endif /*DEBUGGING*/
