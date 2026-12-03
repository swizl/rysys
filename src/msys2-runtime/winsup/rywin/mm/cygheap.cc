/* cygheap.cc: Cygwin heap manager.

   This file is part of Cygwin.

   This software is a copyrighted work licensed under the terms of the
   Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
   details. */

#include "winsup.h"
#include <assert.h>
#include <stdlib.h>
#include "cygerrno.h"
#include "security.h"
#include "path.h"
#include "tty.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#include "child_info.h"
#include "heap.h"
#include "sigproc.h"
#include "pinfo.h"
#include "registry.h"
#include "ntdll.h"
#include "memory_layout.h"
#include <unistd.h>
#include <wchar.h>
#include <sys/param.h>

静态 mini_cygheap NO_COPY cygheap_dummy =
{
  {__utf8_mbtowc}
};

init_cygheap NO_COPY *cygheap = (init_cygheap *) &cygheap_dummy;
空 NO_COPY *cygheap_max;

SRWLOCK NO_COPY init_cygheap::cygheap_protect = SRWLOCK_INIT;

结构体 cygheap_entry
{
  整数 type;
  结构体 cygheap_entry *next;
  字符 data[0];
};

类 tls_sentry
{
公开:
  静态 muto lock;
  整数 destroy;
  空 init ();
  布尔类型 acquired () {返回 lock.acquired ();}
  tls_sentry () {destroy = 0;}
  tls_sentry (DWORD wait) {destroy = lock.acquire (wait);}
  ~tls_sentry () {如果 (destroy) lock.release ();}
};

muto NO_COPY tls_sentry::lock;
静态 NO_COPY uint32_t nthreads;

#define THREADLIST_CHUNK 256

#define to_cmalloc(s) ((_cmalloc_entry *) (((char *) (s)) - offsetof (_cmalloc_entry, data)))

#define CFMAP_OPTIONS (SEC_RESERVE | PAGE_READWRITE)
#define MVMAP_OPTIONS (FILE_MAP_WRITE)

外部 "C" {
静态 空 释放堆块 (空 *);
静态 空 *扩展堆区 (整数);
}

#define nextpage(x) ((char *) roundup2 ((uintptr_t) (x), \
					wincap.allocation_granularity ()))
#define allocsize(x) ((SIZE_T) nextpage (x))
#ifdef DEBUGGING
#define somekinda_printf debug_printf
#else
#define somekinda_printf malloc_printf
#endif

/* Called by fork or spawn to reallocate cygwin heap */
空
cygheap_fixup_in_child (布尔类型 execed)
{
  SIZE_T commit_size = CYGHEAP_STORAGE_INITIAL - CYGHEAP_STORAGE_LOW;

  如果 (child_proc_info->cygheap_max > (空 *) CYGHEAP_STORAGE_INITIAL)
    commit_size = allocsize ((字符 *) child_proc_info->cygheap_max
                   - CYGHEAP_STORAGE_LOW);
  cygheap = (init_cygheap *) VirtualAlloc ((LPVOID) CYGHEAP_STORAGE_LOW,
					   CYGHEAP_STORAGE_HIGH
					   - CYGHEAP_STORAGE_LOW,
					   MEM_RESERVE, PAGE_NOACCESS);
  cygheap = (init_cygheap *) VirtualAlloc ((LPVOID) CYGHEAP_STORAGE_LOW,
					   commit_size, MEM_COMMIT,
					   PAGE_READWRITE);
  如果 (dynamically_loaded && execed)
    spawn_info->moreinfo->myself_pinfo = NULL;
  cygheap_max = child_proc_info->cygheap_max;
  child_copy (child_proc_info->parent, 假, child_proc_info->silentfail (),
	      "cygheap", cygheap, cygheap_max, NULL);
  cygheap_init ();
  debug_fixup_after_fork_exec ();
  如果 (execed)
    {
      cygheap->hooks.next = NULL;
      cygheap->user_heap.base = NULL;		/* We can allocate the heap anywhere */
    }
  /* Walk the allocated memory chain looking for orphaned memory from
     previous execs or forks */
  循环 (_cmalloc_entry *rvc = cygheap->chain; rvc; rvc = rvc->prev)
    {
      cygheap_entry *ce = (cygheap_entry *) rvc->data;
      如果 (!rvc->ptr || rvc->b >= NBUCKETS || ce->type <= HEAP_1_START)
	继续;
      否则 如果 (ce->type > HEAP_2_MAX)
	释放堆块 (ce);		/* Marked for freeing in any child */
      否则 如果 (!execed)
	继续;
      否则 如果 (ce->type > HEAP_1_MAX)
	释放堆块 (ce);		/* Marked for freeing in execed child */
      否则
	ce->type += HEAP_1_MAX;	/* Mark for freeing after next exec */
    }
}

空
init_cygheap::close_ctty ()
{
  debug_printf ("closing cygheap->ctty %p", cygheap->ctty);
  如果 (cygheap->ctty->tc ()->getsid () == pid)
    cygheap->ctty->tc ()->setsid (0); /* Release CTTY ownership */
  cygheap->ctty->close_with_arch ();
  cygheap->ctty = NULL;
}

/* Use absolute path of cygwin1.dll to derive the Win32 dir which
   is our installation_root.  Note that we can't handle Cygwin installation
   root dirs of more than 4K path length.  I assume that's ok...

   This function also generates the installation_key value.  It's a 64 bit
   hash value based on the path of the Cygwin DLL itself.  It's subsequently
   used when generating shared object names.  Thus, different Cygwin
   installations generate different object names and so are isolated from
   each other.

   Having this information, the installation key together with the
   installation root path is written to the registry.  The idea is that
   cygcheck can print the paths into which the Cygwin DLL has been
   installed for debugging purposes.

   Last but not least, the new cygwin properties datastructure is checked
   for the "disabled_key" value, which is used to determine whether the
   installation key is actually added to all object names or not.  This is
   used as a last resort for debugging purposes, usually.  However, there
   could be another good reason to re-enable object name collisions between
   multiple Cygwin DLLs, which we're just not aware of right now.  Cygcheck
   can be used to change the value in an existing Cygwin DLL binary. */
空
init_cygheap::init_installation_root ()
{
  ptrdiff_t len = 0;

  如果 (!GetModuleFileNameW (cygwin_hmodule, installation_root_buf, PATH_MAX))
    api_fatal ("Can't initialize Cygwin installation root dir.\n"
	       "GetModuleFileNameW(%p, %p, %u), %E",
	       cygwin_hmodule, installation_root_buf, PATH_MAX);

  /* We don't care if fetching the final pathname fails, it's non-fatal and
     the path returned by GetModuleFileNameW is still valid. */
  HANDLE h;
  h = CreateFileW (installation_root_buf, GENERIC_READ, FILE_SHARE_VALID_FLAGS,
		   &sec_none, OPEN_EXISTING, 0, 0);
  如果 (h != INVALID_HANDLE_VALUE)
    {
      GetFinalPathNameByHandleW (h, installation_root_buf, PATH_MAX,
				 FILE_NAME_NORMALIZED);
      CloseHandle (h);
    }

  PWCHAR p = installation_root_buf;
  如果 (wcsncasecmp (p, L"\\\\", 2))	/* Normal drive letter path */
    {
      len = 4;
      memmove (p + 4, p, PATH_MAX - 4);
      p = wcpncpy (p, L"\\\\?\\", 4);
    }
  否则
    {
      布尔类型 unc = 假;
      如果 (wcsncmp (p + 2, L"?\\", 2))	/* No long path prefix, so UNC path. */
	{
	  len = 6;
	  memmove (p + 6, p, PATH_MAX - 6);
	  p = wcpncpy (p, L"\\??\\UN", 6);
	  *p = L'C';
	  unc = 真;
	}
      否则 如果 (!wcsncmp (p + 4, L"UNC\\", 4)) /* Native NT UNC path. */
	unc = 真;
      如果 (unc)
	{
	  p = wcschr (p + 2, L'\\');    /* Skip server name */
	  如果 (p)
	    p = wcschr (p + 1, L'\\');  /* Skip share name */
	}
      否则 /* Long path prefix followed by drive letter path */
	{
	  len = 4;
	  p += 4;
	}
    }
  installation_root_buf[1] = L'?';
  RtlInitEmptyUnicodeString (&installation_key, installation_key_buf,
			     大小 installation_key_buf);
  RtlInt64ToHexUnicodeString (hash_path_name (0, installation_root_buf),
			      &installation_key, FALSE);

  /* Strip off last path component ("\\cygwin1.dll") */
  PWCHAR w = wcsrchr (installation_root_buf, L'\\');
#ifdef __日月系统__
  /* Back two folders to get root as we have all stuff in usr subfolder */
  循环 (整数 i=1; i >=0; --i)
  {
#endif
  如果 (w)
    {
      *w = L'\0';
      w = wcsrchr (installation_root_buf, L'\\');
    }
  如果 (!w)
    api_fatal ("Can't initialize MSYS2 installation root dir.\n"
	       "Invalid DLL path");
#ifdef __日月系统__
  }
#endif

  /* Copy result into installation_dir before stripping off "bin" dir and
     revert to Win32 path.  This path is added to the Windows environment
     in build_env.  See there for a description. */
  wcpncpy (installation_dir_buf, installation_root_buf + len, PATH_MAX);

  如果 (len == 4)		/* Local path */
    ;
  否则 如果 (len == 6)	/* UNC path */
    installation_dir_buf[0] = L'\\';
  否则			/* Long, prefixed path */
    installation_dir_buf[1] = L'\\';

  /* If w < p, the Cygwin DLL resides in the root dir of a drive or network
     path.  In that case, if we strip off yet another backslash, the path
     becomes invalid.  We avoid that here so that the DLL also works in this
     scenario.  The /usr/bin and /usr/lib default mounts will probably point
     to something non-existing, but that's life. */
  如果 (w > p)
    *w = L'\0';

  RtlInitUnicodeString (&installation_root, installation_root_buf);
  RtlInitUnicodeString (&installation_dir, installation_dir_buf);

#ifndef __日月系统__
  循环 (整数 i = 1; i >= 0; --i)
    {
      reg_key r (i, KEY_WRITE, _WIDE (CYGWIN_INFO_INSTALLATIONS_NAME),
		 NULL);
      如果 (NT_SUCCESS (r.set_string (installation_key_buf,
				    installation_root_buf)))
	中断;
    }
#endif
}

/* Initialize bucket_val.  The value is the max size of a block
   fitting into the bucket.  The values are powers of two and their
   medians: 32, 48, 64, 96, ...
   The idea is to have better matching bucket sizes (not wasting
   space) without trading in performance compared to the old powers
   of 2 method. */
静态 常量 uint32_t bucket_val[NBUCKETS] = {
  32, 48, 64, 96, 128, 192, 256, 384,
  512, 768, 1024, 1536, 2048, 3072, 4096, 6144,
  8192, 12288, 16384, 24576, 32768, 49152, 65536, 98304,
  131072, 196608, 262144, 393216, 524288, 786432, 1048576, 1572864
};

空
cygheap_init ()
{
  如果 (cygheap == &cygheap_dummy)
    {
      cygheap = (init_cygheap *) VirtualAlloc ((LPVOID) CYGHEAP_STORAGE_LOW,
					       CYGHEAP_STORAGE_HIGH
					       - CYGHEAP_STORAGE_LOW,
					       MEM_RESERVE, PAGE_NOACCESS);
      cygheap = (init_cygheap *) VirtualAlloc ((LPVOID) CYGHEAP_STORAGE_LOW,
					       CYGHEAP_STORAGE_INITIAL
					       - CYGHEAP_STORAGE_LOW,
					       MEM_COMMIT, PAGE_READWRITE);
      cygheap_max = (字符 *) cygheap + 大小 (*cygheap);
      /* Default locale settings. */
      cygheap->locale.mbtowc = __utf8_mbtowc;
      /* Set umask to a sane default. */
      cygheap->umask = 022;
      cygheap->rlim_core = 0;
    }
  如果 (!cygheap->fdtab)
    cygheap->fdtab.init ();
  如果 (!cygheap->sigs)
    sigalloc ();
  cygheap->init_tls_list ();
}

/* Initial Cygwin heap setup.
   Called by root process of a Cygwin process tree. */
空
setup_cygheap ()
{
  cygheap_init ();
  cygheap->user.init ();
  cygheap->init_installation_root (); /* Requires user.init! */
  cygheap->pg.init ();
}

静态 空 *
扩展堆区 (整数 sbs)
{
  空 *prebrk = cygheap_max;
  字符 *newbase = nextpage (prebrk);
  cygheap_max = (字符 *) cygheap_max + sbs;
  如果 (!sbs || newbase >= cygheap_max
      || cygheap_max <= (空 *) CYGHEAP_STORAGE_INITIAL)
    /* nothing to do */;
  否则
    {
      如果 (prebrk <= (空 *) CYGHEAP_STORAGE_INITIAL)
	newbase = (字符 *) CYGHEAP_STORAGE_INITIAL;

      SIZE_T adjsbs = allocsize ((字符 *) cygheap_max - newbase);
      如果 (adjsbs && !VirtualAlloc (newbase, adjsbs, MEM_COMMIT, PAGE_READWRITE))
	{
	  MEMORY_BASIC_INFORMATION m;
	  如果 (!VirtualQuery (newbase, &m, 大小 m))
	    system_printf ("couldn't get memory info, %E");
	  somekinda_printf ("Couldn't reserve/commit %ld bytes of space for cygwin's heap, %E",
			    adjsbs);
	  somekinda_printf ("AllocationBase %p, BaseAddress %p, RegionSize %lx, State %x\n",
			    m.AllocationBase, m.BaseAddress, m.RegionSize, m.State);
	  __seterrno ();
	  cygheap_max = (字符 *) cygheap_max - sbs;
	  返回 NULL;
	}
    }

  返回 prebrk;
}

/* Copyright (C) 1997, 2000 DJ Delorie */

静态 空 *分配堆块 (无符号 size);
静态 空 *重分配堆块 (空 *ptr, 无符号 size);

静态 空 *
分配堆块 (无符号 size)
{
  _cmalloc_entry *rvc;
  无符号 b = 0;

  /* Calculate "bit bucket". */
  如果 (size > bucket_val[0])
    {
      常量 无符号 clz = __builtin_clzl (size - 1);
      b = (59 - clz) << 1;
      b -= !((size - 1) & (1 << (62 - clz)));
    }
  如果 (b >= NBUCKETS)
    返回 NULL;

  cygheap->lock ();
  如果 (cygheap->buckets[b])
    {
      rvc = (_cmalloc_entry *) cygheap->buckets[b];
      cygheap->buckets[b] = rvc->ptr;
      rvc->b = b;
    }
  否则
    {
      rvc = (_cmalloc_entry *) 扩展堆区 (bucket_val[b] + 大小 (_cmalloc_entry));
      如果 (!rvc)
	{
	  cygheap->unlock ();
	  返回 NULL;
	}

      rvc->b = b;
      rvc->prev = cygheap->chain;
      cygheap->chain = rvc;
    }
  cygheap->unlock ();
  返回 rvc->data;
}

静态 空
释放堆块 (空 *ptr)
{
  cygheap->lock ();
  _cmalloc_entry *rvc = to_cmalloc (ptr);
  无符号 b = rvc->b;
  rvc->ptr = cygheap->buckets[b];
  cygheap->buckets[b] = (字符 *) rvc;
  cygheap->unlock ();
}

静态 空 *
重分配堆块 (空 *ptr, 无符号 size)
{
  空 *newptr;
  如果 (ptr == NULL)
    newptr = 分配堆块 (size);
  否则
    {
      无符号 oldsize = bucket_val[to_cmalloc (ptr)->b];
      如果 (size <= oldsize)
	返回 ptr;
      newptr = 分配堆块 (size);
      如果 (newptr)
	{
	  memcpy (newptr, ptr, oldsize);
	  释放堆块 (ptr);
	}
    }
  返回 newptr;
}

/* End Copyright (C) 1997 DJ Delorie */

#define sizeof_cygheap(n) ((n) + sizeof (cygheap_entry))

#define tocygheap(s) ((cygheap_entry *) (((char *) (s)) - offsetof (cygheap_entry, data)))

内联 静态 空 *
creturn (cygheap_types x, cygheap_entry * c, 无符号 len, 常量 字符 *fn = NULL)
{
  如果 (c)
    /* nothing to do */;
  否则 如果 (fn)
    api_fatal ("%s would have returned NULL", fn);
  否则
    {
      set_errno (ENOMEM);
      返回 NULL;
    }
  c->type = x;
  字符 *cend = ((字符 *) c + 大小 (*c) + len);
  如果 (cygheap_max < cend)
    cygheap_max = cend;
  返回 (空 *) c->data;
}

内联 静态 空 *
cmalloc (cygheap_types x, size_t n, 常量 字符 *fn)
{
  cygheap_entry *c;
  c = (cygheap_entry *) 分配堆块 (sizeof_cygheap (n));
  返回 creturn (x, c, n, fn);
}

外部 "C" 空 *
cmalloc (cygheap_types x, size_t n)
{
  返回 cmalloc (x, n, NULL);
}

外部 "C" 空 *
cmalloc_abort (cygheap_types x, size_t n)
{
  返回 cmalloc (x, n, "cmalloc");
}

内联 静态 空 *
crealloc (空 *s, size_t n, 常量 字符 *fn)
{
  如果 (s == NULL)
    返回 cmalloc (HEAP_STR, n);	// kludge

  assert (!inheap (s));
  cygheap_entry *c = tocygheap (s);
  cygheap_types t = (cygheap_types) c->type;
  c = (cygheap_entry *) 重分配堆块 (c, sizeof_cygheap (n));
  返回 creturn (t, c, n, fn);
}

外部 "C" 空 *
crealloc (空 *s, size_t n)
{
  返回 crealloc (s, n, NULL);
}

外部 "C" 空 *
crealloc_abort (空 *s, size_t n)
{
  返回 crealloc (s, n, "crealloc");
}

外部 "C" 空
cfree (空 *s)
{
  assert (!inheap (s));
  释放堆块 (tocygheap (s));
}

外部 "C" 空
cfree_and_set (字符 *&s, 字符 *what)
{
  如果 (s && s != almost_null)
    cfree (s);
  s = what;
}

内联 静态 空 *
ccalloc (cygheap_types x, size_t n, size_t size, 常量 字符 *fn)
{
  cygheap_entry *c;
  n *= size;
  c = (cygheap_entry *) 分配堆块 (sizeof_cygheap (n));
  如果 (c)
    memset (c->data, 0, n);
  返回 creturn (x, c, n, fn);
}

外部 "C" 空 *
ccalloc (cygheap_types x, size_t n, size_t size)
{
  返回 ccalloc (x, n, size, NULL);
}

外部 "C" 空 *
ccalloc_abort (cygheap_types x, size_t n, size_t size)
{
  返回 ccalloc (x, n, size, "ccalloc");
}

外部 "C" PWCHAR
cwcsdup (PCWSTR s)
{
  PWCHAR p = (PWCHAR) cmalloc (HEAP_STR, (wcslen (s) + 1) * 大小 (WCHAR));
  如果 (!p)
    返回 NULL;
  wcpcpy (p, s);
  返回 p;
}

外部 "C" PWCHAR
cwcsdup1 (PCWSTR s)
{
  PWCHAR p = (PWCHAR) cmalloc (HEAP_1_STR, (wcslen (s) + 1) * 大小 (WCHAR));
  如果 (!p)
    返回 NULL;
  wcpcpy (p, s);
  返回 p;
}

外部 "C" 字符 *
cstrdup (常量 字符 *s)
{
  字符 *p = (字符 *) cmalloc (HEAP_STR, strlen (s) + 1);
  如果 (!p)
    返回 NULL;
  strcpy (p, s);
  返回 p;
}

外部 "C" 字符 *
cstrdup1 (常量 字符 *s)
{
  字符 *p = (字符 *) cmalloc (HEAP_1_STR, strlen (s) + 1);
  如果 (!p)
    返回 NULL;
  strcpy (p, s);
  返回 p;
}

空
cygheap_root::set (常量 字符 *posix, 常量 字符 *native, 布尔类型 caseinsensitive)
{
  如果 (*posix == '/' && posix[1] == '\0')
    {
      如果 (m)
	{
	  cfree (m);
	  m = NULL;
	}
      返回;
    }
  如果 (!m)
    m = (结构体 cygheap_root_mount_info *) ccalloc (HEAP_MOUNT, 1, 大小 (*m));
  strcpy (m->posix_path, posix);
  m->posix_pathlen = strlen (posix);
  如果 (m->posix_pathlen >= 1 && m->posix_path[m->posix_pathlen - 1] == '/')
    m->posix_path[--m->posix_pathlen] = '\0';

  strcpy (m->native_path, native);
  m->native_pathlen = strlen (native);
  如果 (m->native_pathlen >= 1 && m->native_path[m->native_pathlen - 1] == '\\')
    m->native_path[--m->native_pathlen] = '\0';
  m->caseinsensitive = caseinsensitive;
}

cygheap_user::~cygheap_user ()
{
}

空
cygheap_user::set_name (常量 字符 *new_name)
{
  布尔类型 allocated = !!pname;

  如果 (allocated)
    {
      /* Windows user names are case-insensitive.  Here we want the correct
	 username, though, even if it only differs by case. */
      如果 (!strcmp (new_name, pname))
	返回;
      cfree (pname);
    }

  pname = cstrdup (new_name ? new_name : "");
  如果 (!allocated)
    返回;		/* Initializing.  Don't bother with other stuff. */

  cfree_and_set (homedrive);
  cfree_and_set (homepath);
  cfree_and_set (plogsrv);
  cfree_and_set (pdomain);
  cfree_and_set (pwinname);
}

空
init_cygheap::init_tls_list ()
{
  如果 (threadlist)
    memset (cygheap->threadlist, 0, cygheap->sthreads * 大小 (cygheap->threadlist[0]));
  否则
    {
      sthreads = THREADLIST_CHUNK;
      threadlist = (threadlist_t *)
		   ccalloc_abort (HEAP_TLS, cygheap->sthreads,
				  大小 (cygheap->threadlist[0]));
    }
  tls_sentry::lock.init ("thread_tls_sentry");
}

空
init_cygheap::add_tls (_cygtls *t)
{
  cygheap->user.reimpersonate ();
  tls_sentry here (INFINITE);
  如果 (nthreads >= cygheap->sthreads)
    {
      threadlist = (threadlist_t *)
	crealloc_abort (threadlist, (sthreads += THREADLIST_CHUNK)
			* 大小 (threadlist[0]));
#if 0
      memset (threadlist + nthreads, 0,
	      THREADLIST_CHUNK * 大小 (threadlist[0]));
#endif
    }

  /* Create a mutex to lock the thread's _cygtls area.  This is required for
     the following reason:  The thread's _cygtls area is on the thread's
     own stack.  Thus, when the thread exits, its _cygtls area is automatically
     destroyed by the OS.  Thus, when this happens while the signal thread
     still utilizes the thread's _cygtls area, things go awry.

     The following methods take this into account:

     - The thread mutex is generally only locked under tls_sentry locking.
     - remove_tls, called from _cygtls::remove, locks the mutex before
       removing the threadlist entry and _cygtls::remove then unlocks and
       destroyes the mutex.
     - find_tls, called from several places but especially from the signal
       thread, will lock the mutex on exit and the caller can access the
       _cygtls area locked.  Always make sure to unlock the mutex when the
       _cygtls area isn't needed anymore. */
  threadlist[nthreads].thread = t;
  threadlist[nthreads].mutex = CreateMutexW (&sec_none_nih, FALSE, NULL);
  如果 (!threadlist[nthreads].mutex)
    api_fatal ("Can't create per-thread mutex, %E");
  ++nthreads;
}

HANDLE
init_cygheap::remove_tls (_cygtls *t)
{
  HANDLE mutex = NULL;

  tls_sentry here (INFINITE);
  如果 (here.acquired ())
    {
      循环 (uint32_t i = 0; i < nthreads; i++)
	如果 (t == threadlist[i].thread)
	  {
	    mutex = threadlist[i].mutex;
	    WaitForSingleObject (mutex, INFINITE);
	    如果 (i < --nthreads)
	      threadlist[i] = threadlist[nthreads];
	    debug_only_printf ("removed %p element %u", 这个, i);
	    中断;
	  }
    }
  /* Leave with locked mutex.  The calling function is responsible for
     unlocking the mutex. */
  返回 mutex;
}

threadlist_t *
init_cygheap::find_tls (_cygtls *tls)
{
  tls_sentry here (INFINITE);

  threadlist_t *t = NULL;
  整数 ix = -1;
  当 (++ix < (整数) nthreads)
    {
      如果 (!threadlist[ix].thread->tid
	  || !threadlist[ix].thread->initialized)
	;
      如果 (threadlist[ix].thread == tls)
	{
	  t = &threadlist[ix];
	  中断;
	}
    }
  /* Leave with locked mutex.  The calling function is responsible for
     unlocking the mutex. */
  如果 (t)
    WaitForSingleObject (t->mutex, INFINITE);
  返回 t;
}

threadlist_t *
init_cygheap::find_tls (整数 sig, 布尔类型& issig_wait)
{
  debug_printf ("sig %d\n", sig);
  tls_sentry here (INFINITE);

  threadlist_t *t = NULL;
  issig_wait = 假;

  整数 ix = -1;
  /* Scan thread list looking for valid signal-delivery candidates */
  当 (++ix < (整数) nthreads)
    {
      /* Only pthreads have tid set to non-0. */
      threadlist[ix].thread->lock ();
      如果 (!threadlist[ix].thread->tid
	  || !threadlist[ix].thread->initialized)
	;
      否则 如果 (sigismember (&(threadlist[ix].thread->sigwait_mask), sig))
	{
	  t = &cygheap->threadlist[ix];
	  issig_wait = 真;
	  中断;
	}
      否则 如果 (!t && !sigismember (&(threadlist[ix].thread->sigmask), sig)
	       && !sigismember (&(threadlist[ix].thread->deltamask), sig))
	{
	  t = &cygheap->threadlist[ix];
	  中断;
	}
      threadlist[ix].thread->unlock ();
    }
  /* Leave with locked mutex.  The calling function is responsible for
     unlocking the mutex. */
  如果 (t)
    {
      threadlist[ix].thread->unlock ();
      WaitForSingleObject (t->mutex, INFINITE);
    }
  返回 t;
}

sigset_t
init_cygheap::compute_sigblkmask ()
{
  sigset_t ret_mask = -1;

  tls_sentry here (INFINITE);

  整数 ix = -1;
  /* Scan thread list looking for valid signal-receiving threads */
  当 (++ix < (整数) nthreads)
    {
      /* Only pthreads have tid set to non-0. */
      如果 (threadlist[ix].thread->tid && threadlist[ix].thread->initialized)
	ret_mask &= threadlist[ix].thread->sigmask;
    }
  返回 ret_mask;
}

/* Called from profil.c to sample all non-main thread PC values for profiling */
外部 "C" 空
cygheap_profthr_all (空 (*profthr_byhandle) (HANDLE))
{
  循环 (uint32_t ix = 0; ix < nthreads; ix++)
    {
      _cygtls *tls = cygheap->threadlist[ix].thread;
      如果 (tls->tid)
	profthr_byhandle (tls->tid->win32_obj_id);
    }
}
