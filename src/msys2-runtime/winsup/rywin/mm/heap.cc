/* heap.cc: Cygwin heap manager.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include "cygerrno.h"
#include "shared_info.h"
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#include "child_info.h"
#include "ntdll.h"
#include "memory_layout.h"
#include <sys/param.h>

#define assert(x)

静态 ptrdiff_t page_const;

/* Minimum size of the base heap. */
#define MINHEAP_SIZE (4 * 1024 * 1024)
/* Chunksize of subsequent heap reservations. */
#define RAISEHEAP_SIZE (1 * 1024 * 1024)

静态 SIZE_T
计算初始堆大小 ()
{
  PIMAGE_DOS_HEADER dosheader;
  PIMAGE_NT_HEADERS ntheader;
  SIZE_T size;

  dosheader = (PIMAGE_DOS_HEADER) GetModuleHandle (NULL);
  ntheader = (PIMAGE_NT_HEADERS) ((PBYTE) dosheader + dosheader->e_lfanew);
  /* LoaderFlags is an obsolete DWORD member of the PE/COFF file header.
     Its value is ignored by the loader, so we're free to use it for
     Cygwin.  If it's 0, we default to 512.  Otherwise, we use it as
     the default initial heap size in megabyte.  Valid values are
     between 4 and 8388608 Megs. */

  size = ntheader->OptionalHeader.LoaderFlags;
  如果 (size == 0)
    size = 512;
  否则 如果 (size < 4)
    size = 4;
  否则 如果 (size > 8388608)
    size = 8388608;
  返回 size << 20;
}

/* Initialize the heap at process start up.  */
空
user_heap_info::init ()
{
  常量 DWORD alloctype = MEM_RESERVE;
  /* If we're the forkee, we must allocate the heap at exactly the same place
     as our parent.  If not, we (almost) don't care where it ends up.  */

  page_const = wincap.page_size ();
  如果 (!base)
    {
      uintptr_t start_address = USERHEAP_START;
      PVOID largest_found = NULL;
      SIZE_T largest_found_size = 0;
      SIZE_T ret;
      MEMORY_BASIC_INFORMATION mbi;

      chunk = 计算初始堆大小 ();
      做
	{
	  base = VirtualAlloc ((LPVOID) start_address, chunk, alloctype,
			       PAGE_NOACCESS);
	  如果 (base)
	    中断;

	  /* Ok, so we are at the 1% which didn't work with USERHEAP_START out
	     of the box.  What we do now is to search for the next free
	     region which matches our desired heap size.  While doing that,
	     we keep track of the largest region we found, including the
	     region starting at USERHEAP_START. */
	  当 ((ret = VirtualQuery ((LPCVOID) start_address, &mbi,
				      大小 mbi)) != 0)
	    {
	      如果 (mbi.State == MEM_FREE)
		{
		  如果 (mbi.RegionSize >= chunk)
		    中断;
		  如果 (mbi.RegionSize > largest_found_size)
		    {
		      largest_found = mbi.BaseAddress;
		      largest_found_size = mbi.RegionSize;
		    }
		}
	      /* Since VirtualAlloc only reserves at allocation granularity
		 boundaries, we round up here, too.  Otherwise we might end
		 up at a bogus page-aligned address. */
	      start_address = roundup2 (start_address + mbi.RegionSize,
					wincap.allocation_granularity ());
	    }
	  如果 (!ret)
	    {
	      /* In theory this should not happen.  But if it happens, we have
		 collected the information about the largest available region
		 in the above loop.  So, next we squeeze the heap into that
		 region, unless it's smaller than the minimum size. */
	      如果 (largest_found_size >= MINHEAP_SIZE)
		{
		  chunk = largest_found_size;
		  base = VirtualAlloc (largest_found, chunk, alloctype,
				       PAGE_NOACCESS);
		}
	      /* Last resort (but actually we are probably broken anyway):
		 Use the minimal heap size and let the system decide. */
	      如果 (!base)
		{
		  chunk = MINHEAP_SIZE;
		  base = VirtualAlloc (NULL, chunk, alloctype, PAGE_NOACCESS);
		}
	    }
	}
      当 (!base && ret);
      如果 (base == NULL)
	api_fatal ("unable to allocate heap, heap_chunk_size %ly, %E",
		   chunk);
      ptr = top = base;
      max = (字符 *) base + chunk;
    }
  否则
    {
      /* total size commited in parent */
      SIZE_T allocsize = (字符 *) top - (字符 *) base;

      /* Loop until we've managed to reserve an adequate amount of memory. */
      SIZE_T reserve_size = chunk * ((allocsize + (chunk - 1)) / chunk);

      /* With ptmalloc3 there's a good chance that there has been no memory
	 allocated on the heap.  If we don't check that, reserve_size will
	 be 0 and from there, the below loop will end up overallocating due
	 to integer overflow. */
      如果 (!reserve_size)
	reserve_size = chunk;

      字符 *p;
      当 (1)
	{
	  p = (字符 *) VirtualAlloc (base, reserve_size, alloctype,
				     PAGE_READWRITE);
	  如果 (p)
	    中断;
	  如果 ((reserve_size -= page_const) < allocsize)
	    中断;
	}
      如果 (!p && __in_forkee == FORKING && !fork_info->abort (NULL))
	api_fatal ("couldn't allocate heap, %E, base %p, top %p, "
		   "reserve_size %ld, allocsize %ld, page_const %d",
		   base, top,
		   reserve_size, allocsize, page_const);
      如果 (p != base)
	api_fatal ("heap allocated at wrong address %p (mapped) "
		   "!= %p (expected)", p, base);
      如果 (allocsize && !VirtualAlloc (base, allocsize,
				      MEM_COMMIT, PAGE_READWRITE))
	api_fatal ("MEM_COMMIT failed, %E");
    }

  /* CV 2012-05-21: Moved printing heap size here from strace::activate.
     The value printed in strace.activate was always wrong, because at the
     time it's called, cygheap points to cygheap_dummy.  Above all, the heap
     size has not been evaluated yet, except in a forked child.  Since
     heap_init is called early, the heap size is printed pretty much at the
     start of the strace output, so there isn't anything lost. */
  debug_printf ("heap base %p, heap top %p, heap size %ly (%lu)",
		base, top, chunk, chunk);
  page_const--;
}

#define pround(n) (((size_t)(n) + page_const) & ~page_const)
/* Linux defines n to be intptr_t, newlib defines it to be ptrdiff_t.
   It shouldn't matter much, though, since the function is not standarized
   and sizeof(ptrdiff_t) == sizeof(intptr_t) anyway. */
外部 "C" 空 *
sbrk (ptrdiff_t n)
{
  返回 cygheap->user_heap.sbrk (n);
}

空 *
user_heap_info::sbrk (ptrdiff_t n)
{
/* FIXME: This function no longer handles "split heaps". */

  字符 *newtop, *newbrk;
  SIZE_T commitbytes, newbrksize, reservebytes;

  /* Before memory_init() runs (global ctors may allocate), there is no heap.
     Return CMFAIL so dlmalloc falls back to mmap instead of treating a NULL
     brk value as a valid allocation. */
  如果 (!base)
    {
      set_errno (ENOMEM);
      返回 (空 *) -1;
    }
  如果 (n == 0)
    返回 ptr;					/* Just wanted to find current ptr
						   address */

  newbrk = (字符 *) ptr + n;			/* Where new cptr will be */
  newtop = (字符 *) pround (newbrk);		/* Actual top of allocated memory -
						   on page boundary */

  如果 (newtop == top)
    跳转 good;

  如果 (n < 0)
    {						/* Freeing memory */
      assert (newtop < top);
      n = (字符 *) top - newtop;
      /* FIXME: This doesn't work if we cross a virtual memory reservation
	 border.  If that happens, we have to free the space in multiple
	 VirtualFree calls, aligned to the former reservation borders. */
      如果 (VirtualFree (newtop, n, MEM_DECOMMIT)) /* Give it back to OS */
	跳转 good;
      跳转 err;					/*  Didn't take */
    }

  assert (newtop > top);

  /* Find the number of bytes to commit, rounded up to the nearest page. */
  commitbytes = pround (newtop - (字符 *) top);

  /* Need to grab more pages from the OS.  If this fails it may be because
     we have used up previously reserved memory.  Or, we're just plumb out
     of memory.  Only attempt to commit memory that we know we've previously
     reserved.  */
  如果 (newtop <= max)
    {
      如果 (VirtualAlloc (top, commitbytes, MEM_COMMIT, PAGE_READWRITE))
	跳转 good;
      跳转 err;
    }

  /* The remainder of the existing heap is too small to fulfill the memory
     request.  We have to extend the heap, so we reserve some more memory
     and then commit the remainder of the old heap, if any, and the rest of
     the required space from the extended heap. */

  /* For subsequent chunks following the base heap, reserve either 1 Megs
     per chunk, or the requested amount if it's bigger than 1 Megs. */
  reservebytes = commitbytes - ((字符 *) max - (字符 *) top);
  commitbytes -= reservebytes;
  如果 ((newbrksize = RAISEHEAP_SIZE) < reservebytes)
    newbrksize = reservebytes;

  如果 (VirtualAlloc (max, newbrksize, MEM_RESERVE, PAGE_NOACCESS)
      || VirtualAlloc (max, newbrksize = reservebytes, MEM_RESERVE,
		       PAGE_NOACCESS))
    {
      /* Now commit the requested memory.  Windows keeps all virtual
	 reservations separate, so we can't commit the two regions in a single,
	 combined call or we suffer an ERROR_INVALID_ADDRESS.  The same error
	 is returned when trying to VirtualAlloc 0 bytes, which would occur if
	 the existing heap was already full. */
      如果 ((!commitbytes || VirtualAlloc (top, commitbytes, MEM_COMMIT,
					 PAGE_READWRITE))
	  && VirtualAlloc (max, reservebytes, MEM_COMMIT, PAGE_READWRITE))
	{
	  max = (字符 *) max + pround (newbrksize);
	  跳转 good;
	}
      /* If committing the memory failed, we must free the extendend reserved
         region, otherwise any other try to fetch memory (for instance by using
	 mmap) may fail just because we still reserve memory we don't even know
	 about. */
      VirtualFree (max, newbrksize, MEM_RELEASE);
    }

err:
  set_errno (ENOMEM);
  返回 (空 *) -1;

good:
  空 *oldbrk = ptr;
  ptr = newbrk;
  top = newtop;
  返回 oldbrk;
}
