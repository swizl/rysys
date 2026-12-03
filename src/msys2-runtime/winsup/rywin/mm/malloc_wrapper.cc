/* malloc_wrapper.cc

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include "cygerrno.h"
#include "security.h"
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "perprocess.h"
#include "miscfuncs.h"
#include "cygmalloc.h"
#include <malloc.h>
外部 "C" 结构体 mallinfo dlmallinfo ();

/* we provide these stubs to call into a user's
   provided malloc if there is one - otherwise
   functions we provide - like strdup will cause
   problems if malloced on our heap and free'd on theirs.
*/

静态 布尔类型 use_internal = 真;
静态 布尔类型 internal_malloc_determined;

/* Helper function to generate the correct caller address.  For external
   calls, the return address on the stack is _sigbe.  In that case the
   actual caller return address is on the cygtls stack.  Use this function
   via the macro caller_return_address. */
外部 "C" 空 _sigbe ();

静态 内联 空 *
调用者返回地址 (空 *builtin_ret_addr)
{
  返回 builtin_ret_addr == &_sigbe
	 ? (空 *) _my_tls.retaddr () : builtin_ret_addr;
}

#define caller_return_address() \
		调用者返回地址 (__builtin_return_address (0))
空 * 调用者返回地址 (空 *);

/* Return an address from the import jmp table of main program.  */
静态 内联 空 *
导入地址 (空 *imp)
{
  __try
    {
      如果 (*((uint16_t *) imp) == 0x25ff)
	{
	  常量 字符 *ptr = (常量 字符 *) imp;
	  常量 uintptr_t *jmpto = (uintptr_t *)
				   (ptr + 6 + *(int32_t *)(ptr + 2));
	  返回 (空 *) *jmpto;
	}
    }
  __except (NO_ERROR) {}
  __endtry
  返回 NULL;
}

/* These routines are used by the application if it
   doesn't provide its own malloc. */

外部 "C" 空
free (空 *p)
{
  malloc_printf ("(%p), called by %p", p, caller_return_address ());
  如果 (!use_internal)
    user_data->free (p);
  否则
    {
      __malloc_lock ();
      dlfree (p);
      __malloc_unlock ();
    }
}

外部 "C" 空 *
malloc (size_t size)
{
  空 *res;
  如果 (!use_internal)
    res = user_data->malloc (size);
  否则
    {
      __malloc_lock ();
      res = dlmalloc (size);
      __malloc_unlock ();
    }
  malloc_printf ("(%ld) = %p, called by %p", size, res,
					     caller_return_address ());
  返回 res;
}

外部 "C" 空 *
realloc (空 *p, size_t size)
{
  空 *res;
  如果 (!use_internal)
    res = user_data->realloc (p, size);
  否则
    {
      __malloc_lock ();
      res = dlrealloc (p, size);
      __malloc_unlock ();
    }
  malloc_printf ("(%p, %ld) = %p, called by %p", p, size, res,
						 caller_return_address ());
  返回 res;
}

/* BSD extension:  Same as realloc, just if it fails to allocate new memory,
   it frees the incoming pointer. */
外部 "C" 空 *
reallocf (空 *p, size_t size)
{
  空 *res = realloc (p, size);
  如果 (!res && p)
    free (p);
  返回 res;
}

外部 "C" 空 *
calloc (size_t nmemb, size_t size)
{
  空 *res;
  如果 (!use_internal)
    res = user_data->calloc (nmemb, size);
  否则
    {
      __malloc_lock ();
      res = dlcalloc (nmemb, size);
      __malloc_unlock ();
    }
  malloc_printf ("(%ld, %ld) = %p, called by %p", nmemb, size, res,
						  caller_return_address ());
  返回 res;
}

外部 "C" 整数
posix_memalign (空 **memptr, size_t alignment, size_t bytes)
{
  save_errno save;

  空 *res;
  如果 (!use_internal)
    返回 user_data->posix_memalign (memptr, alignment, bytes);
  如果 ((alignment & (alignment - 1)) != 0)
    返回 EINVAL;
  __malloc_lock ();
  res = dlmemalign (alignment, bytes);
  __malloc_unlock ();
  如果 (!res)
    返回 ENOMEM;
  *memptr = res;
  返回 0;
}

外部 "C" 空 *
memalign (size_t alignment, size_t bytes)
{
  空 *res;
  如果 (!use_internal)
    {
      set_errno (ENOSYS);
      res = NULL;
    }
  否则
    {
      __malloc_lock ();
      res = dlmemalign (alignment, bytes);
      __malloc_unlock ();
    }

  返回 res;
}

外部 "C" 空 *
valloc (size_t bytes)
{
  空 *res;
  如果 (!use_internal)
    {
      set_errno (ENOSYS);
      res = NULL;
    }
  否则
    {
      __malloc_lock ();
      res = dlvalloc (bytes);
      __malloc_unlock ();
    }

  返回 res;
}

外部 "C" size_t
malloc_usable_size (空 *p)
{
  size_t res;
  如果 (!use_internal)
    {
      set_errno (ENOSYS);
      res = 0;
    }
  否则
    {
      __malloc_lock ();
      res = dlmalloc_usable_size (p);
      __malloc_unlock ();
    }

  返回 res;
}

外部 "C" 整数
malloc_trim (size_t pad)
{
  size_t res;
  如果 (!use_internal)
    {
      set_errno (ENOSYS);
      res = 0;
    }
  否则
    {
      __malloc_lock ();
      res = dlmalloc_trim (pad);
      __malloc_unlock ();
    }

  返回 res;
}

外部 "C" 整数
mallopt (整数 p, 整数 v)
{
  整数 res;
  如果 (!use_internal)
    {
      set_errno (ENOSYS);
      res = 0;
    }
  否则
    {
      __malloc_lock ();
      res = dlmallopt (p, v);
      __malloc_unlock ();
    }

  返回 res;
}

外部 "C" 空
malloc_stats ()
{
  如果 (!use_internal)
    set_errno (ENOSYS);
  否则
    {
      __malloc_lock ();
      dlmalloc_stats ();
      __malloc_unlock ();
    }
}

外部 "C" 结构体 mallinfo
mallinfo ()
{
  结构体 mallinfo m;
  如果 (!use_internal)
    {
      memset (&m, 0, 大小 m);
      set_errno (ENOSYS);
    }
  否则
    {
      __malloc_lock ();
      m = dlmallinfo ();
      __malloc_unlock ();
    }

  返回 m;
}

外部 "C" 字符 *
strdup (常量 字符 *s)
{
  字符 *p;
  size_t len = strlen (s) + 1;
  如果 ((p = (字符 *) malloc (len)) != NULL)
    memcpy (p, s, len);
  返回 p;
}

/* We use a SRW lock to lock access to the malloc data structures.  This
   permits malloc to be called from different threads.  Note that it does
   not make malloc reentrant, and it does not permit a signal handler to
   call malloc.  The malloc code in newlib will call __malloc_lock and
   __malloc_unlock at appropriate times.  */

SRWLOCK NO_COPY mallock = SRWLOCK_INIT;

空
malloc_init ()
{
  /* Check if malloc is provided by application. If so, redirect all
     calls to malloc/free/realloc to application provided. This may
     happen if some other dll calls cygwin's malloc, but main code provides
     its own malloc */
  如果 (!internal_malloc_determined)
    {
      外部 空 *_sigfe_malloc;
      /* Decide if we are using our own version of malloc by testing the import
	 address from user_data.  */
      use_internal = user_data->malloc == malloc
		     || 导入地址 ((空 *) user_data->malloc)
			== &_sigfe_malloc;
      malloc_printf ("using %s malloc", use_internal ? "internal" : "external");
      internal_malloc_determined = 真;
    }
}

外部 "C" 空
__set_ENOMEM ()
{
  set_errno (ENOMEM);
}
