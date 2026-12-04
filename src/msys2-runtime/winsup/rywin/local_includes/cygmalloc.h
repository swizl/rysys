/* cygmalloc.h: cygwin DLL malloc stuff

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifdef __cplusplus
外部 "C" {
#endif

空 dlfree (空 *p);
空 *dlmalloc (size_t size);
空 *dlrealloc (空 *p, size_t size);
空 *dlcalloc (size_t nmemb, size_t size);
空 *dlmemalign (size_t alignment, size_t bytes);
空 *dlvalloc (size_t bytes);
size_t dlmalloc_usable_size (空 *p);
整数 dlmalloc_trim (size_t);
整数 dlmallopt (整数 p, 整数 v);
空 dlmalloc_stats ();

#define MALLOC_ALIGNMENT ((size_t)16U)

#if defined (DLMALLOC_VERSION)	/* Building malloc.cc */

外部 "C" 空 __set_ENOMEM ();
# define MALLOC_FAILURE_ACTION	__set_ENOMEM ()
# define USE_DL_PREFIX 1

#elif defined (__日月内部__)

# define __malloc_lock() AcquireSRWLockExclusive (&mallock)
# define __malloc_unlock() ReleaseSRWLockExclusive (&mallock)
外部 SRWLOCK NO_COPY mallock;
空 malloc_init ();

#endif

#ifdef __cplusplus
}
#endif
