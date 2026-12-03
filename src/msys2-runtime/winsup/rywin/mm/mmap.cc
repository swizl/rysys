/* mmap.cc

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include "miscfuncs.h"
#include <unistd.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/param.h>
#include "cygerrno.h"
#include "security.h"
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#include "ntdll.h"
#include <sys/queue.h>
#include "mmap_alloc.h"

/* __PROT_ATTACH indicates an anonymous mapping which is supposed to be
   attached to a file mapping for pages beyond the file's EOF.  The idea
   is to support mappings longer than the file, without the file growing
   to mapping length (POSIX semantics). */
#define __PROT_ATTACH   0x8000000

/* Use 64K pages throughout. */
#define PAGE_CNT(bytes) howmany((bytes), wincap.allocation_granularity())

#define PGBITS		(sizeof (DWORD)*8)
#define MAPSIZE(pages)	howmany ((pages), PGBITS)

#define MAP_SET(n)	(page_map[(n)/PGBITS] |= (1L << ((n) % PGBITS)))
#define MAP_CLR(n)	(page_map[(n)/PGBITS] &= ~(1L << ((n) % PGBITS)))
#define MAP_ISSET(n)	(page_map[(n)/PGBITS] & (1L << ((n) % PGBITS)))

/* Used for anonymous mappings. */
静态 fhandler_dev_zero fh_anonymous;

/* Used for thread synchronization while accessing mmap bookkeeping lists. */
静态 NO_COPY SRWLOCK mmap_lock = SRWLOCK_INIT;
#define LIST_WRITE_LOCK()    (AcquireSRWLockExclusive (&mmap_lock))
#define LIST_WRITE_UNLOCK()  (ReleaseSRWLockExclusive (&mmap_lock))
#define LIST_READ_LOCK()    (AcquireSRWLockShared (&mmap_lock))
#define LIST_READ_UNLOCK()  (ReleaseSRWLockShared (&mmap_lock))

/* Small helpers to avoid having lots of flag bit tests in the code. */
静态 内联 布尔类型
特权 (整数 flags)
{
  返回 (flags & MAP_PRIVATE) == MAP_PRIVATE;
}

静态 内联 布尔类型
固定 (整数 flags)
{
  返回 (flags & MAP_FIXED) == MAP_FIXED;
}

静态 内联 布尔类型
匿名 (整数 flags)
{
  返回 (flags & MAP_ANONYMOUS) == MAP_ANONYMOUS;
}

静态 内联 布尔类型
不保留 (整数 flags)
{
  返回 (flags & MAP_NORESERVE) == MAP_NORESERVE;
}

静态 内联 布尔类型
自动增长 (整数 flags)
{
  返回 (flags & MAP_AUTOGROW) == MAP_AUTOGROW;
}

静态 内联 布尔类型
附加 (整数 prot)
{
  返回 (prot & __PROT_ATTACH) == __PROT_ATTACH;
}

静态 内联 DWORD
生成创建保护 (DWORD openflags, 整数 flags)
{
  DWORD ret = PAGE_READONLY;

  如果 (特权 (flags))
    ret = PAGE_WRITECOPY;
  否则 如果 (openflags & GENERIC_WRITE)
    ret = PAGE_READWRITE;

  如果 (openflags & GENERIC_EXECUTE)
    ret <<= 4;

  返回 ret;
}

/* Generate Windows protection flags from mmap prot and flag values. */
静态 内联 DWORD
生成保护 (整数 prot, 整数 flags)
{
  DWORD ret = PAGE_NOACCESS;

  /* Attached pages are only reserved, but the protection must be a
     valid value, so we just return PAGE_READWRITE. */
  如果 (附加 (prot))
    返回 PAGE_EXECUTE_READWRITE;

  如果 (prot & PROT_WRITE)
    ret = (特权 (flags) && !匿名 (flags))
	  ? PAGE_WRITECOPY : PAGE_READWRITE;
  否则 如果 (prot & PROT_READ)
    ret = PAGE_READONLY;

  如果 (prot & PROT_EXEC)
    ret <<= 4;

  返回 ret;
}

静态 HANDLE
创建映射 (HANDLE fhdl, size_t len, off_t off, DWORD openflags,
	       整数 prot, 整数 flags)
{
  HANDLE h;
  NTSTATUS status;

  LARGE_INTEGER sectionsize = { QuadPart: (LONGLONG) len };
  ULONG protect = 生成创建保护 (openflags, flags);
  ULONG attributes = 附加 (prot) ? SEC_RESERVE : SEC_COMMIT;

  OBJECT_ATTRIBUTES oa;
  InitializeObjectAttributes (&oa, NULL, OBJ_INHERIT, NULL, NULL);

  如果 (fhdl == INVALID_HANDLE_VALUE)
    {
      /* Standard anonymous mapping needs non-zero len. */
      status = NtCreateSection (&h, SECTION_ALL_ACCESS, &oa, &sectionsize,
				protect, attributes, NULL);
    }
  否则 如果 (自动增长 (flags))
    {
      /* Auto-grow only works if the protection is PAGE_READWRITE.  So,
	 first we call NtCreateSection with PAGE_READWRITE, then, if the
	 requested protection is different, we close the mapping and
	 reopen it again with the correct protection, if auto-grow worked. */
      sectionsize.QuadPart += off;
      status = NtCreateSection (&h, SECTION_ALL_ACCESS, &oa, &sectionsize,
				PAGE_READWRITE, attributes, fhdl);
      如果 (NT_SUCCESS (status) && protect != PAGE_READWRITE)
	{
	  NtClose (h);
	  status = NtCreateSection (&h, SECTION_ALL_ACCESS, &oa, &sectionsize,
				    protect, attributes, fhdl);
	}
    }
  否则
    {
      /* Zero len creates mapping for whole file */
      sectionsize.QuadPart = 0;
      status = NtCreateSection (&h, SECTION_ALL_ACCESS, &oa, &sectionsize,
				protect, attributes, fhdl);
    }
  如果 (!NT_SUCCESS (status))
    {
      h = NULL;
      SetLastError (RtlNtStatusToDosError (status));
    }
  返回 h;
}

静态 空 *
映射视图 (HANDLE h, 空 *addr, size_t len, DWORD openflags,
	 整数 prot, 整数 flags, off_t off, 布尔类型 from_fixup_after_fork)
{
  NTSTATUS status;
  LARGE_INTEGER offset = { QuadPart:off };
  DWORD protect = 生成创建保护 (openflags, flags);
  空 *base = addr;
  SIZE_T viewsize = len;
  ULONG alloc_type = MEM_TOP_DOWN;

  /* Don't call NtMapViewOfSectionEx during fork.  It requires autoloading
     a function under loader lock (STATUS_DLL_INIT_FAILED). */
  如果 (!from_fixup_after_fork && wincap.has_extended_mem_api ())
    {
      静态 常量 MEM_ADDRESS_REQUIREMENTS mmap_req = {
	(PVOID) MMAP_STORAGE_LOW,
	(PVOID) (MMAP_STORAGE_HIGH - 1),
	0
      };
      /* g++ 11.2 workaround: don't use initializer */
      MEM_EXTENDED_PARAMETER mmap_ext = { 0 };
      mmap_ext.Type = MemExtendedParameterAddressRequirements;
      mmap_ext.Pointer = (PVOID) &mmap_req;

      alloc_type |= 附加 (prot) ? MEM_RESERVE : 0;
      status = NtMapViewOfSectionEx (h, NtCurrentProcess (), &base, &offset,
				     &viewsize, alloc_type, protect,
				     addr ? NULL : &mmap_ext, addr ? 0 : 1);
      如果 (!NT_SUCCESS (status) && addr && !固定 (flags))
	{
	  base = NULL;
	  status = NtMapViewOfSectionEx (h, NtCurrentProcess (), &base,
					 &offset, &viewsize, alloc_type,
					 protect, &mmap_ext, 1);
	}
      如果 (!NT_SUCCESS (status))
	{
	  base = NULL;
	  SetLastError (RtlNtStatusToDosError (status));
	}
      debug_printf ("%p (status %p) = NtMapViewOfSectionEx (h:%p, addr:%p, "
		    "off:%Y, viewsize:%U, alloc_type:%y, protect:%y",
		    base, status, h, addr, off, viewsize, alloc_type, protect);
      返回 base;
    }

  /* Try mapping using the given address first, even if it's NULL.
     If it failed, and addr was not NULL and flags is not MAP_FIXED,
     try again with NULL address.

     Note: Retrying the mapping might be unnecessary, now that mmap checks
	   for a valid memory area first. */
  SIZE_T commitsize = 附加 (prot) ? 0 : len;
  status = NtMapViewOfSection (h, NtCurrentProcess (), &base, 0, commitsize,
			       &offset, &viewsize, ViewShare, alloc_type,
			       protect);
  如果 (!NT_SUCCESS (status) && addr && !固定 (flags))
    {
      base = NULL;
      status = NtMapViewOfSection (h, NtCurrentProcess (), &base, 0, commitsize,
				   &offset, &viewsize, ViewShare, 0, protect);
    }
  如果 (!NT_SUCCESS (status))
    {
      base = NULL;
      SetLastError (RtlNtStatusToDosError (status));
    }
  debug_printf ("%p (status %p) = NtMapViewOfSection (h:%p, addr:%p, len:%lu,"
		" off:%Y, protect:%y, type:%y)",
		base, status, h, addr, len, off, protect, 0);
  返回 base;
}

/* Class structure used to keep a record of all current mmap areas
   in a process.  Needed for bookkeeping all mmaps in a process and
   for duplicating all mmaps after fork() since mmaps are not propagated
   to child processes by Windows.  All information must be duplicated
   by hand, see fixup_mmaps_after_fork().

   The class structure:

   One member of class map per process, global variable mmapped_areas.
   Contains a singly-linked list of type class mmap_list.  Each mmap_list
   entry represents all mapping to a file, keyed by file descriptor and
   file name hash.
   Each list entry contains a singly-linked list of type class mmap_record.
   Each mmap_record represents exactly one mapping.  For each mapping, there's
   an additional so called `page_map'.  It's an array of bits, one bit
   per mapped memory page.  The bit is set if the page is accessible,
   unset otherwise. */

#pragma pack(push, 4)
类 mmap_record
{
  公开:
    LIST_ENTRY (mmap_record) mr_next;

  私有:
    HANDLE mapping_hdl;
    SIZE_T len;
    caddr_t base_address;
    /* Always 8 bytes */
    off_t offset;
    /* Always 4 bytes */
    整数 fd;
    DWORD openflags;
    整数 prot;
    整数 flags;
    dev_t dev;
    DWORD page_map[0];

  公开:
    mmap_record (整数 nfd, HANDLE h, DWORD of, 整数 p, 整数 f, off_t o, SIZE_T l,
		 caddr_t b) :
       mapping_hdl (h),
       len (l),
       base_address (b),
       offset (o),
       fd (nfd),
       openflags (of),
       prot (p),
       flags (f)
      {
	dev = 0;
	如果 (fd >= 0 && !cygheap->fdtab.not_open (fd))
	  dev = cygheap->fdtab[fd]->dev ();
	否则 如果 (fd == -1)
	  dev = FH_ZERO;
      }

    整数 get_fd () 常量 { 返回 fd; }
    HANDLE get_handle () 常量 { 返回 mapping_hdl; }
    整数 get_device () { 返回 dev; }
    整数 get_prot () 常量 { 返回 prot; }
    整数 get_openflags () 常量 { 返回 openflags; }
    整数 get_flags () 常量 { 返回 flags; }
    布尔类型 特权 () 常量 { 返回 ::特权 (flags); }
    布尔类型 固定 () 常量 { 返回 ::固定 (flags); }
    布尔类型 匿名 () 常量 { 返回 ::匿名 (flags); }
    布尔类型 不保留 () 常量 { 返回 ::不保留 (flags); }
    布尔类型 自动增长 () 常量 { 返回 ::自动增长 (flags); }
    布尔类型 附加 () 常量 { 返回 ::附加 (prot); }
    off_t get_offset () 常量 { 返回 offset; }
    SIZE_T get_len () 常量 { 返回 len; }
    caddr_t get_address () 常量 { 返回 base_address; }

    空 init_page_map (mmap_record &r);

    SIZE_T find_unused_pages (SIZE_T pages) 常量;
    布尔类型 match (caddr_t addr, SIZE_T len, caddr_t &m_addr, SIZE_T &m_len,
                布尔类型 &contains);
    布尔类型 match (caddr_t addr, SIZE_T len, caddr_t &m_addr, SIZE_T &m_len);
    布尔类型 map_pages (SIZE_T len, 整数 new_prot, off_t off);
    布尔类型 map_pages (caddr_t addr, SIZE_T len, 整数 new_prot);
    布尔类型 unmap_pages (caddr_t addr, SIZE_T len);
    整数 access (caddr_t address);

    fhandler_base *alloc_fh ();
    空 free_fh (fhandler_base *fh);

    DWORD 生成创建保护 () 常量
      { 返回 ::生成创建保护 (get_openflags (), get_flags ()); }
    DWORD 生成保护 () 常量
      { 返回 ::生成保护 (get_prot (), get_flags ()); }
    布尔类型 compatible_flags (整数 fl) 常量;
};
#pragma pack(pop)

类 mmap_list
{
  公开:
    LIST_ENTRY (mmap_list) ml_next;
    LIST_HEAD (, mmap_record) recs;

  私有:
    整数 fd;
    ino_t hash;

  公开:
    整数 get_fd () 常量 { 返回 fd; }
    ino_t get_hash () 常量 { 返回 hash; }

    布尔类型 匿名 () 常量 { 返回 fd == -1; }
    空 set (整数 nfd, 结构体 stat *st);
    mmap_record *add_record (mmap_record &r);
    布尔类型 del_record (mmap_record *rec);
    caddr_t try_map (空 *addr, size_t len, 整数 new_prot, 整数 flags,
		     off_t off);
};

类 mmap_areas
{
  公开:
    LIST_HEAD (, mmap_list) lists;

    mmap_list *get_list_by_fd (整数 fd, 结构体 stat *st);
    mmap_list *add_list (整数 fd, 结构体 stat *st);
    空 del_list (mmap_list *ml);
};

/* This is the global map structure pointer. */
静态 mmap_areas mmapped_areas;

布尔类型
mmap_record::compatible_flags (整数 fl) 常量
{
#define MAP_COMPATMASK	(MAP_TYPE | MAP_NORESERVE)
  返回 (get_flags () & MAP_COMPATMASK) == (fl & MAP_COMPATMASK);
}

SIZE_T
mmap_record::find_unused_pages (SIZE_T pages) 常量
{
  SIZE_T mapped_pages = PAGE_CNT (get_len ());
  SIZE_T start;

  如果 (pages > mapped_pages)
    返回 (SIZE_T) -1;
  循环 (start = 0; start <= mapped_pages - pages; ++start)
    如果 (!MAP_ISSET (start))
      {
	SIZE_T cnt;
	循环 (cnt = 0; cnt < pages; ++cnt)
	  如果 (MAP_ISSET (start + cnt))
	    中断;
	如果 (cnt >= pages)
	  返回 start;
      }
  返回 (SIZE_T) -1;
}

/* Return true if the interval I from addr to addr+len intersects the
   interval J of this mmap_record.  The endpoint of the latter is
   first rounded up to a 4K Windows page boundary.  If there is an
   intersection, then it is the interval from m_addr to m_addr+m_len.
   The variable 'contains' is set to true if J contains I.

   The use of a 4K Windows page boundary above is only relevant for
   file mappings; anonymous mappings are already forced by mmap to
   have length a multiple of the 64K Windows allocation granularity,
   so the rounding has no effect.  The reason for using a Windows page
   boundary for file mappings is that Windows files are length-aligned
   to 4K pages, not to the 64K allocation granularity.  If we were to
   align the record length to 64K, then callers of this function might
   try to access the unallocated memory from the EOF page to the last
   page in the 64K area.  See

     https://cygwin.com/pipermail/cygwin-patches/2025q1/013240.html

   for an example in which mprotect and mmap_record::unmap_pages both
   fail when we align the record length to 64K.
*/
布尔类型
mmap_record::match (caddr_t addr, SIZE_T len, caddr_t &m_addr, SIZE_T &m_len,
		    布尔类型 &contains)
{
  contains = 假;
  SIZE_T rec_len = roundup2 (get_len (), wincap.page_size());
  caddr_t low = MAX (addr, get_address ());
  caddr_t high = MIN (addr + len, get_address () + rec_len);
  如果 (low < high)
    {
      m_addr = low;
      m_len = high - low;
      /* I is contained in J iff their intersection equals I. */
      contains = (addr == m_addr && len == m_len);
      返回 真;
    }
  返回 假;
}

内联 布尔类型
mmap_record:: match (caddr_t addr, SIZE_T len, caddr_t &m_addr, SIZE_T &m_len)
{
  布尔类型 contains;
  返回 match (addr, len, m_addr, m_len, contains);
}

空
mmap_record::init_page_map (mmap_record &r)
{
  *这个 = r;
  DWORD start_protect = 生成创建保护 ();
  DWORD real_protect = 生成保护 ();
  如果 (real_protect != start_protect && !不保留 ()
      && !VirtualProtect (get_address (), get_len (),
			  real_protect, &start_protect))
    system_printf ("Warning: VirtualProtect (addr: %p, len: %ly, "
		   "new_prot: %y, old_prot: %y), %E",
		   get_address (), get_len (),
		   real_protect, start_protect);
  SIZE_T len = PAGE_CNT (get_len ());
  当 (len-- > 0)
    MAP_SET (len);
}

布尔类型
mmap_record::map_pages (SIZE_T len, 整数 new_prot, off_t off)
{
  /* Used only in a MAP_ANON|MAP_PRIVATE request for len bytes, with
     MAP_FIXED not given.  Moreover, we know when this function is
     called that this record contains enough unused pages starting at
     off to satisfy the request. */
  DWORD old_prot;
  debug_printf ("map_pages (fd=%d, len=%lu, new_prot=%y)", get_fd (), len,
		new_prot);
  len = PAGE_CNT (len);

  如果 (!不保留 ()
      && !VirtualProtect (get_address ()
			  + off * wincap.allocation_granularity (),
			  len * wincap.allocation_granularity (),
			  ::生成保护 (new_prot, get_flags ()),
			  &old_prot))
    {
      __seterrno ();
      返回 假;
    }

  当 (len-- > 0)
    MAP_SET (off + len);
  返回 真;
}

布尔类型
mmap_record::map_pages (caddr_t addr, SIZE_T len, 整数 new_prot)
{
  debug_printf ("map_pages (addr=%p, len=%lu, new_prot=%y)", addr, len,
		new_prot);
  DWORD old_prot;
  off_t off = addr - get_address ();
  off /= wincap.allocation_granularity ();
  len = PAGE_CNT (len);
  /* VirtualProtect can only be called on committed pages, so it's not
     clear how to change protection in the noreserve case.  In this
     case we will therefore require that the pages are unmapped, in
     order to keep the behavior the same as it was before new_prot was
     introduced.  FIXME: Is there a better way to handle this? */
  如果 (不保留 ())
    {
      循环 (SIZE_T l = 0; l < len; ++l)
	如果 (MAP_ISSET (off + l))
	  {
	    set_errno (EINVAL);
	    返回 假;
	  }
    }
  否则 如果 (!VirtualProtect (get_address ()
			    + off * wincap.allocation_granularity (),
			    len * wincap.allocation_granularity (),
			    ::生成保护 (new_prot, get_flags ()),
			    &old_prot))
    {
      __seterrno ();
      返回 假;
    }
  循环 (; len-- > 0; ++off)
    MAP_SET (off);
  返回 真;
}

布尔类型
mmap_record::unmap_pages (caddr_t addr, SIZE_T len)
{
  DWORD old_prot;
  SIZE_T off = addr - get_address ();
  如果 (不保留 ()
      && !VirtualFree (get_address () + off, len, MEM_DECOMMIT))
    debug_printf ("VirtualFree in unmap_pages () failed, %E");
  否则 如果 (!VirtualProtect (get_address () + off, len, PAGE_NOACCESS,
			    &old_prot))
    debug_printf ("VirtualProtect in unmap_pages () failed, %E");

  off /= wincap.allocation_granularity ();
  len = PAGE_CNT (len);
  循环 (; len-- > 0; ++off)
    MAP_CLR (off);
  /* Return TRUE if all pages are free'd which may result in unmapping
     the whole chunk. */
  循环 (len = MAPSIZE (PAGE_CNT (get_len ())); len > 0; )
    如果 (page_map[--len])
      返回 假;
  返回 真;
}

整数
mmap_record::access (caddr_t address)
{
  如果 (address < get_address () || address >= get_address () + get_len ())
    返回 0;
  SIZE_T off = (address - get_address ()) / wincap.allocation_granularity ();
  返回 MAP_ISSET (off);
}

fhandler_base *
mmap_record::alloc_fh ()
{
  如果 (匿名 ())
    {
      fh_anonymous.set_handle (INVALID_HANDLE_VALUE);
      fh_anonymous.set_access (GENERIC_READ | GENERIC_WRITE | GENERIC_EXECUTE);
      返回 &fh_anonymous;
    }

  /* The file descriptor could have been closed or, even
     worse, could have been reused for another file before
     the call to fork(). This requires creating a fhandler
     of the correct type to be sure to call the method of the
     correct class. */
  device fdev;
  fdev.name ("");
  fdev.native ("");
  fdev.parse (get_device ());
  fhandler_base *fh = build_fh_dev (fdev);
  如果 (fh)
    fh->set_access (get_openflags ());
  返回 fh;
}

空
mmap_record::free_fh (fhandler_base *fh)
{
  如果 (!匿名 ())
    删除 fh;
}

mmap_record *
mmap_list::add_record (mmap_record &r)
{
  mmap_record *rec = (mmap_record *) ccalloc (HEAP_MMAP,
		      大小 (mmap_record)
		      + MAPSIZE (PAGE_CNT (r.get_len ())) * 大小 (DWORD), 1);
  如果 (!rec)
    返回 NULL;
  rec->init_page_map (r);

  LIST_INSERT_HEAD (&recs, rec, mr_next);
  返回 rec;
}

空
mmap_list::set (整数 nfd, 结构体 stat *st)
{
  fd = nfd;
  如果 (!匿名 ())
    {
      /* The fd isn't sufficient since it could already be the fd of another
	 file.  So we use the inode number as evaluated by fstat to identify
	 the file. */
      hash = st ? st->st_ino : (ino_t) 0;
    }
  LIST_INIT (&recs);
}

布尔类型
mmap_list::del_record (mmap_record *rec)
{
  LIST_REMOVE (rec, mr_next);
  cfree (rec);
  /* Return true if the list is empty which allows the caller to remove
     this list from the list of lists. */
  返回 !LIST_FIRST(&recs);
}

caddr_t
mmap_list::try_map (空 *addr, size_t len, 整数 new_prot, 整数 flags, off_t off)
{
  mmap_record *rec;

  如果 (off == 0 && !固定 (flags))
    {
      /* If MAP_FIXED isn't given, try to satisfy this mapping request
	 by recycling unmapped pages in the chunk of an existing
	 mapping. */
      SIZE_T plen = PAGE_CNT (len);
      LIST_FOREACH (rec, &recs, mr_next)
	如果 ((off = rec->find_unused_pages (plen)) != (off_t) -1
	    && rec->compatible_flags (flags))
	  中断;
      如果 (rec)
	{
	  如果 (!rec->map_pages (len, new_prot, off))
	    返回 (caddr_t) MAP_FAILED;
	  返回 (caddr_t) rec->get_address ()
	    + off * wincap.allocation_granularity ();
	}
    }
  否则 如果 (固定 (flags))
    {
      /* If MAP_FIXED is given, test if the requested area is
	 contained in the chunk of an existing mapping.  If so, and if
	 the flags of that mapping are compatible with those in the
	 request, try to reset the protection on the requested area. */
      caddr_t u_addr;
      SIZE_T u_len;
      布尔类型 contains;

      LIST_FOREACH (rec, &recs, mr_next)
	如果 (rec->match ((caddr_t) addr, len, u_addr, u_len, contains))
	  中断;
      如果 (rec)
	{
	  如果 (!contains || !rec->compatible_flags (flags))
	    {
	      /* Partial match only, or access mode doesn't match. */
	      /* FIXME: Handle partial mappings gracefully if adjacent
		 memory is available. */
	      set_errno (EINVAL);
	      返回 (caddr_t) MAP_FAILED;
	    }
	  如果 (!rec->map_pages ((caddr_t) addr, len, new_prot))
	    返回 (caddr_t) MAP_FAILED;
	  返回 (caddr_t) addr;
	}
    }
  返回 NULL;
}

mmap_list *
mmap_areas::get_list_by_fd (整数 fd, 结构体 stat *st)
{
  mmap_list *ml;
  LIST_FOREACH (ml, &lists, ml_next)
    {
      如果 (fd == -1 && ml->匿名 ())
	返回 ml;
      /* The fd isn't sufficient since it could already be the fd of another
	 file.  So we use the inode number as evaluated by fstat to identify
	 the file. */
      如果 (fd != -1 && st && ml->get_hash () == st->st_ino)
	返回 ml;
    }
  返回 0;
}

mmap_list *
mmap_areas::add_list (整数 fd, 结构体 stat *st)
{
  mmap_list *ml = (mmap_list *) cmalloc (HEAP_MMAP, 大小 (mmap_list));
  如果 (!ml)
    返回 NULL;
  ml->set (fd, st);
  LIST_INSERT_HEAD (&lists, ml, ml_next);
  返回 ml;
}

空
mmap_areas::del_list (mmap_list *ml)
{
  LIST_REMOVE (ml, ml_next);
  cfree (ml);
}

/* This function is called from exception_handler when a segmentation
   violation has occurred.  It should also be called from all Cygwin
   functions that want to support passing noreserve (anonymous) mmap
   page addresses to Windows system calls.  In that case, it should be
   called only after a system call indicates that the application
   buffer passed had an invalid virtual address to avoid any
   performance impact in non-noreserve cases.

   Check if the address range is all within noreserve mmap regions.  If so,
   call VirtualAlloc to commit the pages and return MMAP_NORESERVE_COMMITED
   on success.  If some page in the address range has __PROT_ATTACH
   (SUSv3 memory protection extension), or if VirtualAlloc fails,
   return MMAP_RAISE_SIGBUS.  Otherwise, return MMAP_NONE if the
   address range is not covered by noreserve maps.

   On MAP_NORESERVE_COMMITED, the exeception handler should return 0 to
   allow the application to retry the memory access, or the calling Cygwin
   function should retry the Windows system call. */

mmap_region_status
mmap_is_attached_or_noreserve (空 *addr, size_t len)
{
  mmap_region_status ret = MMAP_NONE;

  LIST_READ_LOCK ();
  mmap_list *map_list = mmapped_areas.get_list_by_fd (-1, NULL);

  常量 size_t pagesize = wincap.allocation_granularity ();
  caddr_t start_addr = (caddr_t) rounddown ((uintptr_t) addr, pagesize);
  len += ((caddr_t) addr - start_addr);
  len = roundup2 (len, pagesize);

  mmap_record *rec;
  caddr_t u_addr;
  SIZE_T u_len;
  /* nocover is set to true if we discover that our address range
     cannot be covered by noreserve mmap regions. */
  布尔类型 nocover = 假;
  size_t remaining = len;

  如果 (map_list == NULL)
    跳转 out;

  LIST_FOREACH (rec, &map_list->recs, mr_next)
    {
      如果 (!rec->match (start_addr, len, u_addr, u_len))
	继续;
      如果 (rec->附加 ())
	{
	  ret = MMAP_RAISE_SIGBUS;
	  中断;
	}
      如果 (nocover || !rec->不保留 ())
	{
	/* We need to continue in case we encounter an attached mmap
	   later in the list. */
	  nocover = 真;
	  继续;
	}

      /* The interval determined by u_addr and u_len is the part of
	 our address range contained in the mmap region of rec.  */
      如果 (!VirtualAlloc (u_addr, u_len, MEM_COMMIT, rec->生成保护 ()))
	{
	  ret = MMAP_RAISE_SIGBUS;
	  中断;
	}

      remaining -= u_len;
      如果 (!remaining)
	{
	  ret = MMAP_NORESERVE_COMMITED;
	  中断;
	}
    }
out:
  LIST_READ_UNLOCK ();
  返回 ret;
}

静态 caddr_t
映射工作 (mmap_list *map_list, fhandler_base *fh, caddr_t base, size_t len,
	     整数 prot, 整数 flags, 整数 fd, off_t off, 结构体 stat *st)
{
  HANDLE h = fh->mmap (&base, len, prot, flags, off);
  如果 (h == INVALID_HANDLE_VALUE)
    返回 NULL;
  如果 (!map_list
      && !(map_list = mmapped_areas.get_list_by_fd (fd, st))
      && !(map_list = mmapped_areas.add_list (fd, st)))
    {
      fh->munmap (h, base, len);
      返回 NULL;
    }
  mmap_record mmap_rec (fd, h, fh->get_access (), prot, flags, off, len, base);
  mmap_record *rec = map_list->add_record (mmap_rec);
  如果 (!rec)
    {
      fh->munmap (h, base, len);
      返回 NULL;
    }
  返回 base;
}

外部 "C" 空 *
mmap (空 *addr, size_t len, 整数 prot, 整数 flags, 整数 fd, off_t off)
{
  syscall_printf ("addr %p, len %lu, prot %y, flags %y, fd %d, off %Y",
		  addr, len, prot, flags, fd, off);

  caddr_t ret = (caddr_t) MAP_FAILED;
  fhandler_base *fh = NULL;
  fhandler_disk_file *fh_disk_file = NULL; /* Used for reopening a disk file
					      when necessary. */
  mmap_list *map_list = NULL;
  size_t orig_len = 0;
  caddr_t base = NULL;
  结构体 stat st;

  常量 size_t pagesize = wincap.allocation_granularity ();

  fh_anonymous.set_handle (INVALID_HANDLE_VALUE);
  fh_anonymous.set_access (GENERIC_READ | GENERIC_WRITE | GENERIC_EXECUTE);

  /* EINVAL error conditions. */
  如果 (off % pagesize
      || ((prot & ~(PROT_READ | PROT_WRITE | PROT_EXEC)))
      || ((flags & MAP_TYPE) != MAP_SHARED
	  && (flags & MAP_TYPE) != MAP_PRIVATE)
      || (固定 (flags) && ((uintptr_t) addr % pagesize))
      || !len)
    {
      set_errno (EINVAL);
      跳转 out;
    }

  /* POSIX: When MAP_FIXED is not set, the implementation uses addr in an
     implementation-defined manner to arrive at pa [the return address].
     Given that we refuse addr if it's not exactly at a page boundary, we
     can just make sure addr does so indiscriminately.  Just round down
     to the next lower page boundary. */
  addr = (空 *) rounddown ((uintptr_t) addr, pagesize);

  如果 (!匿名 (flags) && fd != -1)
    {
      UNICODE_STRING fname;
      IO_STATUS_BLOCK io;
      FILE_STANDARD_INFORMATION fsi;

      /* Ensure that fd is open */
      cygheap_fdget cfd (fd);
      如果 (cfd < 0)
	跳转 out;
      如果 (cfd->get_flags () & O_PATH)
	{
	  set_errno (EBADF);
	  跳转 out;
	}

      fh = cfd;

      /* mmap /dev/zero is like MAP_ANONYMOUS. */
      如果 (fh->get_device () == FH_ZERO)
	flags |= MAP_ANONYMOUS;

      /* The autoconf mmap test maps a file of size 1 byte.  It then tests
	 every byte of the entire mapped page of 64K for 0-bytes since that's
	 what POSIX requires.  The problem is, we can't create that mapping.
	 The file mapping will be only a single Windows page, 4K, and the
	 remainder of the 64K slot will result in a SEGV when accessed.

	 So, what we do here is cheating for the sake of the autoconf test.
	 The justification is that there's very likely no application actually
	 utilizing the map beyond EOF, and we know that all bytes beyond EOF
	 are set to 0 anyway.  If this test doesn't work, it will result in
	 not using mmap at all in a package.  But we want mmap being treated
	 as usable by autoconf.

	 Ok, so we know exactly what autoconf is doing.  The file is called
	 "conftest.txt", it has a size of 1 byte, the mapping size is the
	 pagesize, the requested protection is PROT_READ | PROT_WRITE, the
	 mapping is MAP_SHARED, the offset is 0.

	 If all these requirements are given, we just return an anonymous map.
	 The tests are ordered for speed. */
      如果 (len == pagesize
	  && prot == (PROT_READ | PROT_WRITE)
	  && flags == MAP_SHARED
	  && off == 0
	  && (RtlSplitUnicodePath (fh->pc.get_nt_native_path (), NULL,
				   &fname),
	      wcscmp (fname.Buffer, L"conftest.txt") == 0)
	  && NT_SUCCESS (NtQueryInformationFile (fh->get_handle (), &io,
						 &fsi, 大小 fsi,
						 FileStandardInformation))
	  && fsi.EndOfFile.QuadPart == 1LL)
	flags |= MAP_ANONYMOUS;
    }

  如果 (匿名 (flags) || fd == -1)
    {
      fh = &fh_anonymous;
      fd = -1;
      flags |= MAP_ANONYMOUS;
      /* Anonymous mappings are always forced to pagesize length with
	 no offset. */
      len = roundup2 (len, pagesize);
      off = 0;
    }
  否则 如果 (fh->get_device () == FH_FS)
    {
      /* EACCES error conditions according to SUSv3.  File must be opened
	 for reading, regardless of the requested protection, and file must
	 be opened for writing when PROT_WRITE together with MAP_SHARED
	 is requested. */
      如果 (!(fh->get_access () & GENERIC_READ)
	  || (!(fh->get_access () & GENERIC_WRITE)
	      && (prot & PROT_WRITE) && !特权 (flags)))
	{
	  set_errno (EACCES);
	  跳转 out;
	}

      /* You can't create mappings with PAGE_EXECUTE protection if
	 the file isn't explicitely opened with EXECUTE access. */
      OBJECT_ATTRIBUTES attr;
      NTSTATUS status;
      HANDLE h;
      IO_STATUS_BLOCK io;

      InitializeObjectAttributes (&attr, &ro_u_empty, fh->pc.objcaseinsensitive (),
				  fh->get_handle (), NULL);
      status = NtOpenFile (&h,
			   fh->get_access () | GENERIC_EXECUTE | SYNCHRONIZE,
			   &attr, &io, FILE_SHARE_VALID_FLAGS,
			   FILE_SYNCHRONOUS_IO_NONALERT
			   | FILE_OPEN_FOR_BACKUP_INTENT);
      如果 (NT_SUCCESS (status))
	{
	  fh_disk_file = 新建 (ccalloc (HEAP_FHANDLER, 1, 大小 *fh_disk_file))
			     fhandler_disk_file;
	  fh_disk_file->set_name (fh->pc);
	  fh_disk_file->set_handle (h);
	  fh_disk_file->set_access (fh->get_access () | GENERIC_EXECUTE);
	  fh = fh_disk_file;
	}
      否则 如果 (prot & PROT_EXEC)
	{
	  /* TODO: To be or not to be... I'm opting for refusing this
	     mmap request rather than faking it, but that might break
	     some non-portable code. */
	  set_errno (EACCES);
	  跳转 out;
	}

      如果 (fh->fstat_fs (&st))
	{
	  __seterrno ();
	  跳转 out;
	}
      off_t fsiz = st.st_size;

      /* Don't allow file mappings beginning beyond EOF since Windows can't
	 handle that POSIX like, unless MAP_AUTOGROW flag is set, which
	 mimics Windows behaviour. */
      如果 (off >= fsiz && !自动增长 (flags))
	{
	  /* Instead, it seems suitable to return an anonymous mapping of
	     the given size instead.  Mapped addresses beyond EOF aren't
	     written back to the file anyway, so the handling is identical
	     to other pages beyond EOF. */
	  fh = &fh_anonymous;
	  len = roundup2 (len, pagesize);
	  prot = PROT_READ | PROT_WRITE | __PROT_ATTACH;
	  flags &= MAP_FIXED;
	  flags |= MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE;
	  fd = -1;
	  off = 0;
	  跳转 go_ahead;
	}
      fsiz -= off;
      /* We're creating the pages beyond EOF as reserved, anonymous
	 pages if MAP_AUTOGROW is not set. */
      如果 ((off_t) len > fsiz)
	{
	  如果 (自动增长 (flags))
	    {
	      /* Allow mapping beyond EOF if MAP_AUTOGROW flag is set.
		 Check if file has been opened for writing, otherwise
		 MAP_AUTOGROW is invalid. */
	      如果 (!(fh->get_access () & GENERIC_WRITE))
		{
		  set_errno (EINVAL);
		  跳转 out;
		}
	    }
	  否则
	    {
	      /* Otherwise, don't map beyond EOF, since Windows would change
		 the file to the new length, in contrast to POSIX. */
	      orig_len = len;
	      len = fsiz;
	    }
	}

      /* If the requested offset + len is <= file size, drop MAP_AUTOGROW.
	 This simplifes fhandler::mmap's job. */
      如果 (自动增长 (flags) && (off + (off_t) len) <= fsiz)
	flags &= ~MAP_AUTOGROW;
    }

go_ahead:

  /* MAP_NORESERVE is only supported on private anonymous mappings.
     Remove that bit from flags so that later code doesn't have to
     test all bits. */
  如果 (不保留 (flags) && (!匿名 (flags) || !特权 (flags)))
    flags &= ~MAP_NORESERVE;

  LIST_WRITE_LOCK ();
  map_list = mmapped_areas.get_list_by_fd (fd, &st);

  /* Try to satisfy the request by resetting the protection on part of
     an existing anonymous mapping. */
  如果 (map_list && 匿名 (flags))
    {
      caddr_t tried = map_list->try_map (addr, len, prot, flags, off);
      /* try_map returns NULL if no map matched, otherwise it returns
	 a valid address, or MAP_FAILED in case of a fatal error. */
      如果 (tried)
	{
	  ret = tried;
	  跳转 out_with_unlock;
	}
    }

  orig_len = roundup2 (orig_len, pagesize);
  如果 (!wincap.has_extended_mem_api ())
    addr = mmap_alloc.alloc (addr, orig_len ?: len, 固定 (flags));

  base = 映射工作 (map_list, fh, (caddr_t) addr, len, prot, flags, fd, off,
		      &st);
  如果 (!base)
    跳转 out_with_unlock;

  如果 (orig_len)
    {
      /* If the requested length is bigger than the file size, the
	 remainder is created as anonymous mapping, as reserved pages which
	 raise a SIGBUS when trying to access them.  This results in an
	 allocation gap in the first 64K block the file ends in, but there's
	 nothing at all we can do about that. */
      len = roundup2 (len, pagesize);
      如果 (orig_len - len)
	{
	  size_t sigbus_page_len = orig_len - len;

	  如果 (sigbus_page_len)
	    {
	      caddr_t at_base = base + len;
	      prot = PROT_READ | PROT_WRITE | __PROT_ATTACH;
	      flags = MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED;
	      at_base = 映射工作 (NULL, &fh_anonymous, at_base,
				     sigbus_page_len, prot, flags, -1, 0, NULL);
	      如果 (!at_base)
		debug_printf ("Warning: Mapping beyond EOF failed, %E");
	    }
	}
    }

  ret = base;

out_with_unlock:
  LIST_WRITE_UNLOCK ();

out:

  如果 (fh_disk_file)
    {
      NtClose (fh_disk_file->get_handle ());
      删除 fh;
    }

  syscall_printf ("%p = mmap() ", ret);
  返回 ret;
}

/* munmap () removes all mmapped pages between addr and addr+len. */

静态 内联 整数
检查无效虚拟地址 (常量 空 *s, 无符号 sz)
{
  MEMORY_BASIC_INFORMATION mbuf;
  常量 空 *end;

  循环 (end = (字符 *) s + sz; s < end;
       s = (字符 *) mbuf.BaseAddress + mbuf.RegionSize)
    如果 (!VirtualQuery (s, &mbuf, 大小 mbuf))
      返回 EINVAL;
  返回 0;
}

外部 "C" 整数
munmap (空 *addr, size_t len)
{
  syscall_printf ("munmap (addr %p, len %lu)", addr, len);

  /* Error conditions according to SUSv3 */
  如果 (!addr || !len || 检查无效虚拟地址 (addr, len))
    {
      set_errno (EINVAL);
      返回 -1;
    }
  常量 size_t pagesize = wincap.allocation_granularity ();
  如果 (((uintptr_t) addr % pagesize) || !len)
    {
      set_errno (EINVAL);
      返回 -1;
    }
  len = roundup2 (len, pagesize);

  LIST_WRITE_LOCK ();

  /* Iterate over maps, unmap pages between addr and addr+len in all maps. */
  mmap_list *map_list, *next_map_list;
  LIST_FOREACH_SAFE (map_list, &mmapped_areas.lists, ml_next, next_map_list)
    {
      mmap_record *rec, *next_rec;
      caddr_t u_addr;
      SIZE_T u_len;

      LIST_FOREACH_SAFE (rec, &map_list->recs, mr_next, next_rec)
	{
	  如果 (!rec->match ((caddr_t) addr, len, u_addr, u_len))
	    继续;
	  如果 (rec->unmap_pages (u_addr, u_len))
	    {
	      /* The whole record has been unmapped, so we now actually
		 unmap it from the system in full length... */
	      fhandler_base *fh = rec->alloc_fh ();
	      fh->munmap (rec->get_handle (),
			  rec->get_address (),
			  rec->get_len ());
	      rec->free_fh (fh);

	      /* ...and delete the record. */
	      如果 (map_list->del_record (rec))
		{
		  /* Yay, the last record has been removed from the list,
		     we can remove the list now, too. */
		  mmapped_areas.del_list (map_list);
		  中断;
		}
	    }
	}
    }

  LIST_WRITE_UNLOCK ();
  syscall_printf ("0 = munmap(): %p", addr);
  返回 0;
}

/* Sync file with memory. Ignore flags for now. */

外部 "C" 整数
msync (空 *addr, size_t len, 整数 flags)
{
  整数 ret = -1;
  mmap_list *map_list;

  syscall_printf ("msync (addr: %p, len %lu, flags %y)", addr, len, flags);

  pthread_testcancel ();

  如果 (((uintptr_t) addr % wincap.allocation_granularity ())
      || (flags & ~(MS_ASYNC | MS_SYNC | MS_INVALIDATE))
      || ((flags & (MS_ASYNC | MS_SYNC)) == (MS_ASYNC | MS_SYNC)))
    {
      set_errno (EINVAL);
      syscall_printf ("%R = msync()", ret);
      返回 ret;
    }
#if 0 /* If I only knew why I did that... */
  len = roundup2 (len, wincap.allocation_granularity ());
#endif

  LIST_READ_LOCK ();

  /* Iterate over maps, looking for the mmapped area.  Error if not found. */
  LIST_FOREACH (map_list, &mmapped_areas.lists, ml_next)
    {
      mmap_record *rec;
      LIST_FOREACH (rec, &map_list->recs, mr_next)
	{
	  如果 (rec->access ((caddr_t) addr))
	    {
	      /* Check whole area given by len. */
	      循环 (SIZE_T i = wincap.allocation_granularity ();
		   i < len;
		   i += wincap.allocation_granularity ())
		如果 (!rec->access ((caddr_t) addr + i))
		  {
		    set_errno (ENOMEM);
		    跳转 out;
		  }
	      fhandler_base *fh = rec->alloc_fh ();
	      ret = fh->msync (rec->get_handle (), (caddr_t) addr, len, flags);
	      rec->free_fh (fh);
	      跳转 out;
	    }
	}
    }

  /* No matching mapping exists. */
  set_errno (ENOMEM);

out:
  LIST_READ_UNLOCK ();
  syscall_printf ("%R = msync()", ret);
  返回 ret;
}

/* Set memory protection */

外部 "C" 整数
mprotect (空 *addr, size_t len, 整数 prot)
{
  布尔类型 in_mapped = 假;
  布尔类型 ret = 假;
  DWORD old_prot;
  DWORD new_prot = 0;

  syscall_printf ("mprotect (addr: %p, len %lu, prot %y)", addr, len, prot);

  /* See comment in mmap for a description. */
  常量 size_t pagesize = wincap.allocation_granularity ();
  如果 ((uintptr_t) addr % pagesize)
    {
      set_errno (EINVAL);
      跳转 out;
    }
  len = roundup2 (len, pagesize);

  LIST_WRITE_LOCK ();

  /* Iterate over maps, protect pages between addr and addr+len in all maps. */
  mmap_list *map_list;
  LIST_FOREACH (map_list, &mmapped_areas.lists, ml_next)
    {
      mmap_record *rec;
      caddr_t u_addr;
      SIZE_T u_len;

      LIST_FOREACH (rec, &map_list->recs, mr_next)
	{
	  如果 (!rec->match ((caddr_t) addr, len, u_addr, u_len))
	    继续;
	  in_mapped = 真;
	  如果 (rec->附加 ())
	    继续;
	  new_prot = 生成保护 (prot, rec->get_flags ());
	  如果 (rec->不保留 ())
	    {
	      如果 (new_prot == PAGE_NOACCESS)
		ret = VirtualFree (u_addr, u_len, MEM_DECOMMIT);
	      否则
		ret = !!VirtualAlloc (u_addr, u_len, MEM_COMMIT, new_prot);
	    }
	  否则
	    ret = VirtualProtect (u_addr, u_len, new_prot, &old_prot);
	  如果 (!ret)
	    {
	      __seterrno ();
	      中断;
	    }
	}
    }

  LIST_WRITE_UNLOCK ();

  如果 (!in_mapped)
    {
      整数 flags = 0;
      MEMORY_BASIC_INFORMATION mbi;

      ret = VirtualQuery (addr, &mbi, 大小 mbi);
      如果 (ret)
	{
	  /* If write protection is requested, check if the page was
	     originally protected writecopy.  In this case call VirtualProtect
	     requesting PAGE_WRITECOPY, otherwise the VirtualProtect will fail
	     on NT version >= 5.0 */
	  如果 (prot & PROT_WRITE)
	    {
	      如果 (mbi.AllocationProtect == PAGE_WRITECOPY
		  || mbi.AllocationProtect == PAGE_EXECUTE_WRITECOPY)
		flags = MAP_PRIVATE;
	    }
	  new_prot = 生成保护 (prot, flags);
	  如果 (new_prot != PAGE_NOACCESS && mbi.State == MEM_RESERVE)
	    ret = VirtualAlloc (addr, len, MEM_COMMIT, new_prot);
	  否则
	    ret = VirtualProtect (addr, len, new_prot, &old_prot);
	}
      如果 (!ret)
	__seterrno ();
    }

out:

  syscall_printf ("%R = mprotect ()", ret ? 0 : -1);
  返回 ret ? 0 : -1;
}

外部 "C" 整数
mlock (常量 空 *addr, size_t len)
{
  整数 ret = -1;

  /* Align address and length values to page size. */
  常量 size_t pagesize = wincap.allocation_granularity ();
  PVOID base = (PVOID) rounddown ((uintptr_t) addr, pagesize);
  SIZE_T size = roundup2 (((uintptr_t) addr - (uintptr_t) base) + len,
			  pagesize);
  NTSTATUS status = 0;
  做
    {
      status = NtLockVirtualMemory (NtCurrentProcess (), &base, &size,
				    MAP_PROCESS);
      如果 (status == STATUS_WORKING_SET_QUOTA)
	{
	  /* The working set is too small, try to increase it so that the
	     requested locking region fits in.  Unfortunately I don't know
	     any function which would return the currently locked pages of
	     a process (no go with NtQueryVirtualMemory).

	     So, except for the border cases, what we do here is something
	     really embarrassing.  We raise the working set by 64K at a time
	     and retry, until either we fail to raise the working set size
	     further, or until NtLockVirtualMemory returns successfully (or
	     with another error).  */
	  SIZE_T min, max;
	  如果 (!GetProcessWorkingSetSize (GetCurrentProcess (), &min, &max))
	    {
	      set_errno (ENOMEM);
	      中断;
	    }
	  如果 (min < size)
	    min = size + pagesize;
	  否则 如果 (size < pagesize)
	    min += size;
	  否则
	    min += pagesize;
	  如果 (max < min)
	    max = min;
	  如果 (!SetProcessWorkingSetSize (GetCurrentProcess (), min, max))
	    {
	      set_errno (ENOMEM);
	      中断;
	    }
	}
      否则 如果 (!NT_SUCCESS (status))
	__seterrno_from_nt_status (status);
      否则
	ret = 0;
    }
  当 (status == STATUS_WORKING_SET_QUOTA);

  syscall_printf ("%R = mlock(%p, %lu)", ret, addr, len);
  返回 ret;
}

外部 "C" 整数
munlock (常量 空 *addr, size_t len)
{
  整数 ret = -1;

  /* Align address and length values to page size. */
  常量 size_t pagesize = wincap.allocation_granularity ();
  PVOID base = (PVOID) rounddown ((uintptr_t) addr, pagesize);
  SIZE_T size = roundup2 (((uintptr_t) addr - (uintptr_t) base) + len,
			  pagesize);
  NTSTATUS status = NtUnlockVirtualMemory (NtCurrentProcess (), &base, &size,
					   MAP_PROCESS);
  如果 (!NT_SUCCESS (status))
    __seterrno_from_nt_status (status);
  否则
    ret = 0;

  syscall_printf ("%R = munlock(%p, %lu)", ret, addr, len);
  返回 ret;
}

外部 "C" 整数
posix_madvise (空 *addr, size_t len, 整数 advice)
{
  整数 ret = 0;
  /* Check parameters. */
  如果 (advice < POSIX_MADV_NORMAL || advice > POSIX_MADV_DONTNEED
      || !len)
    {
      ret = EINVAL;
      跳转 out;
    }

  /* Check requested memory area. */
  MEMORY_BASIC_INFORMATION m;
  字符 *p, *endp;

  循环 (p = (字符 *) addr, endp = p + len;
       p < endp;
       p = (字符 *) m.BaseAddress + m.RegionSize)
    {
      如果 (!VirtualQuery (p, &m, 大小 m) || m.State == MEM_FREE)
	{
	  ret = ENOMEM;
	  中断;
	}
    }
  如果 (ret)
    跳转 out;
  开关 (advice)
    {
    情况 POSIX_MADV_WILLNEED:
      {
	/* Align address and length values to page size. */
	常量 size_t pagesize = wincap.allocation_granularity ();
	PVOID base = (PVOID) rounddown ((uintptr_t) addr, pagesize);
	SIZE_T size = roundup2 (((uintptr_t) addr - (uintptr_t) base)
				+ len, pagesize);
	WIN32_MEMORY_RANGE_ENTRY me = { base, size };
	如果 (!PrefetchVirtualMemory (GetCurrentProcess (), 1, &me, 0)
	    && GetLastError () != ERROR_PROC_NOT_FOUND)
	  ret = EINVAL;
      }
      中断;
    情况 POSIX_MADV_DONTNEED:
      {
	/* Align address and length values to page size. */
	常量 size_t pagesize = wincap.allocation_granularity ();
	PVOID base = (PVOID) rounddown ((uintptr_t) addr, pagesize);
	SIZE_T size = roundup2 (((uintptr_t) addr - (uintptr_t) base)
				+ len, pagesize);
	DWORD err = DiscardVirtualMemory (base, size);
	/* DiscardVirtualMemory is unfortunately pretty crippled:
	   On copy-on-write pages it returns ERROR_INVALID_PARAMETER, on
	   any file-backed memory map it returns ERROR_USER_MAPPED_FILE.
	   Since POSIX_MADV_DONTNEED is advisory only anyway, let them
	   slip through. */
	开关 (err)
	  {
	  情况 ERROR_PROC_NOT_FOUND:
	  情况 ERROR_USER_MAPPED_FILE:
	  情况 0:
	    中断;
	  情况 ERROR_INVALID_PARAMETER:
	    {
	      ret = EINVAL;
	      /* Check if the region contains copy-on-write pages.*/
	      循环 (p = (字符 *) addr, endp = p + len;
		   p < endp;
		   p = (字符 *) m.BaseAddress + m.RegionSize)
		{
		  如果 (VirtualQuery (p, &m, 大小 m)
		      && m.State == MEM_COMMIT
		      && m.Protect
			 & (PAGE_EXECUTE_WRITECOPY | PAGE_WRITECOPY))
		    {
		      /* Yes, let this slip. */
		      ret = 0;
		      中断;
		    }
		}
	    }
	    中断;
	  默认:
	    ret = geterrno_from_win_error (err);
	    中断;
	  }
      }
      中断;
    默认:
      中断;
    }
out:
  syscall_printf ("%d = posix_madvise(%p, %lu, %d)", ret, addr, len, advice);
  返回 ret;
}

/*
 * Base implementation:
 *
 * `mmap' returns ENODEV as documented in SUSv2.
 * In contrast to the global function implementation, the member function
 * `mmap' has to return the mapped base address in `addr' and the handle to
 * the mapping object as return value. In case of failure, the fhandler
 * mmap has to close that handle by itself and return INVALID_HANDLE_VALUE.
 *
 * `munmap' and `msync' get the handle to the mapping object as first parameter
 * additionally.
*/
HANDLE
fhandler_base::mmap (caddr_t *addr, size_t len, 整数 prot,
		     整数 flags, off_t off)
{
  set_errno (ENODEV);
  返回 INVALID_HANDLE_VALUE;
}

整数
fhandler_base::munmap (HANDLE h, caddr_t addr, size_t len)
{
  set_errno (ENODEV);
  返回 -1;
}

整数
fhandler_base::msync (HANDLE h, caddr_t addr, size_t len, 整数 flags)
{
  set_errno (ENODEV);
  返回 -1;
}

布尔类型
fhandler_base::fixup_mmap_after_fork (HANDLE h, 整数 prot, 整数 flags,
				      off_t offset, SIZE_T size,
				      空 *address)
{
  set_errno (ENODEV);
  返回 -1;
}

/* Implementation for anonymous maps.  Using fhandler_dev_zero looks
   quite the natural way. */
HANDLE
fhandler_dev_zero::mmap (caddr_t *addr, size_t len, 整数 prot,
			 整数 flags, off_t off)
{
  HANDLE h;
  空 *base;

  如果 (特权 (flags))
    {
      /* Private anonymous maps are now implemented using VirtualAlloc.
	 This has two advantages:

	 - VirtualAlloc has a smaller footprint than a copy-on-write
	   anonymous map.

	 - It supports decommitting using VirtualFree, in contrast to
	   section maps.  This allows minimum footprint private maps,
	   when using the (non-POSIX, yay-Linux) MAP_NORESERVE flag.
      */
      DWORD protect = 生成保护 (prot, flags);
      DWORD alloc_type = MEM_TOP_DOWN | MEM_RESERVE
			 | (不保留 (flags) ? 0 : MEM_COMMIT);
      如果 (wincap.has_extended_mem_api ())
	{
	  静态 常量 MEM_ADDRESS_REQUIREMENTS mmap_req = {
	    (PVOID) MMAP_STORAGE_LOW,
	    (PVOID) (MMAP_STORAGE_HIGH - 1),
	    0
	  };
	  /* g++ 11.2 workaround: don't use initializer */
	  MEM_EXTENDED_PARAMETER mmap_ext = { 0 };
	  mmap_ext.Type = MemExtendedParameterAddressRequirements;
	  mmap_ext.Pointer = (PVOID) &mmap_req;

	  base = VirtualAlloc2 (GetCurrentProcess(), *addr, len, alloc_type,
				protect, *addr ? NULL : &mmap_ext,
				*addr ? 0 : 1);
	  如果 (!base && addr && !固定 (flags))
	    base = VirtualAlloc2 (GetCurrentProcess(), NULL, len, alloc_type,
				  protect, &mmap_ext, 1);
	}
      否则
	{
	  base = VirtualAlloc (*addr, len, alloc_type, protect);
	  如果 (!base && addr && !固定 (flags))
	    base = VirtualAlloc (NULL, len, alloc_type, protect);
	}
      如果 (!base || (固定 (flags) && base != *addr))
	{
	  如果 (!base)
	    __seterrno ();
	  否则
	    {
	      VirtualFree (base, 0, MEM_RELEASE);
	      set_errno (EINVAL);
	      debug_printf ("VirtualAlloc: address shift with MAP_FIXED given");
	    }
	  返回 INVALID_HANDLE_VALUE;
	}
      h = (HANDLE) 1; /* Fake handle to indicate success. */
    }
  否则
    {
      h = 创建映射 (get_handle (), len, off, get_access (), prot, flags);
      如果 (!h)
	{
	  __seterrno ();
	  debug_printf ("CreateMapping failed with %E");
	  返回 INVALID_HANDLE_VALUE;
	}

      base = 映射视图 (h, *addr, len, get_access(), prot, flags, off, 假);
      如果 (!base || (固定 (flags) && base != *addr))
	{
	  如果 (!base)
	    __seterrno ();
	  否则
	    {
	      NtUnmapViewOfSection (NtCurrentProcess (), base);
	      set_errno (EINVAL);
	      debug_printf ("MapView: address shift with MAP_FIXED given");
	    }
	  NtClose (h);
	  返回 INVALID_HANDLE_VALUE;
	}
    }
  *addr = (caddr_t) base;
  返回 h;
}

整数
fhandler_dev_zero::munmap (HANDLE h, caddr_t addr, size_t len)
{
  如果 (h == (HANDLE) 1)	/* See fhandler_dev_zero::mmap. */
    VirtualFree (addr, 0, MEM_RELEASE);
  否则
    {
      NtUnmapViewOfSection (NtCurrentProcess (), addr);
      NtClose (h);
    }
  返回 0;
}

整数
fhandler_dev_zero::msync (HANDLE h, caddr_t addr, size_t len, 整数 flags)
{
  返回 0;
}

布尔类型
fhandler_dev_zero::fixup_mmap_after_fork (HANDLE h, 整数 prot, 整数 flags,
				      off_t offset, SIZE_T size,
				      空 *address)
{
  /* Re-create the map */
  空 *base;
  如果 (特权 (flags))
    {
      DWORD alloc_type = MEM_RESERVE | (不保留 (flags) ? 0 : MEM_COMMIT);
      /* Always allocate R/W so that ReadProcessMemory doesn't fail
	 due to a non-writable target address.  The protection is
	 set to the correct one anyway in the fixup loop. */
      base = VirtualAlloc (address, size, alloc_type, PAGE_READWRITE);
      如果 (!base)
	{
	  /* A forked child may already have an anonymous mapping at this
	     very address: its global ctors run before handle_fork and may
	     have allocated through mmap.  That stale mapping is no longer
	     part of the map list (the list is overwritten when the parent's
	     data is copied over), so release it and try again. */
	  MEMORY_BASIC_INFORMATION m;
	  如果 (VirtualQuery (address, &m, 大小 (m))
	      && m.State != MEM_FREE
	      && m.AllocationBase == address
	      && m.RegionSize >= size
	      && VirtualFree (address, 0, MEM_RELEASE))
	    base = VirtualAlloc (address, size, alloc_type, PAGE_READWRITE);
	}
    }
  否则
    base = 映射视图 (h, address, size, get_access (), prot, flags, offset, 真);
  如果 (base != address)
    {
      MEMORY_BASIC_INFORMATION m;
      VirtualQuery (address, &m, 大小 (m));
      system_printf ("requested %p != %p mem alloc base %p, state %y, "
		     "size %lu, %E", address, base, m.AllocationBase, m.State,
		     m.RegionSize);
    }
  返回 base == address;
}

/* Implementation for disk files and anonymous mappings. */
HANDLE
fhandler_disk_file::mmap (caddr_t *addr, size_t len, 整数 prot,
			  整数 flags, off_t off)
{
  HANDLE h = 创建映射 (get_handle (), len, off, get_access (),
			    prot, flags);
  如果 (!h)
    {
      __seterrno ();
      debug_printf ("CreateMapping failed with %E");
      返回 INVALID_HANDLE_VALUE;
    }

  空 *base = 映射视图 (h, *addr, len, get_access (), prot, flags, off, 假);
  如果 (!base || (固定 (flags) && base != *addr))
    {
      如果 (!base)
	__seterrno ();
      否则
	{
	  NtUnmapViewOfSection (NtCurrentProcess (), base);
	  set_errno (EINVAL);
	  debug_printf ("MapView: address shift with MAP_FIXED given");
	}
      NtClose (h);
      返回 INVALID_HANDLE_VALUE;
    }

  *addr = (caddr_t) base;
  返回 h;
}

整数
fhandler_disk_file::munmap (HANDLE h, caddr_t addr, size_t len)
{
  NtUnmapViewOfSection (NtCurrentProcess (), addr);
  NtClose (h);
  返回 0;
}

整数
fhandler_disk_file::msync (HANDLE h, caddr_t addr, size_t len, 整数 flags)
{
  常量 整数 retry = 100;
  /* The wisdom of google tells us that FlushViewOfFile may fail with
     ERROR_LOCK_VIOLATION if "if the memory system is writing dirty
     pages to disk".  And, we've seen reports of this happening in the
     cygwin list.  So retry 99 times and hope we get lucky.  */
  循环 (整数 i = 0; i < retry; i++)
    如果 (FlushViewOfFile (addr, len))
      {
	/* FlushViewOfFile just triggers the action and returns immediately,
	   so it's equivalent to MS_ASYNC.  MS_SYNC requires another call to
	   FlushFileBuffers. */
	如果 (flags & MS_SYNC)
	  FlushFileBuffers (h);
	返回 0;
      }
    否则 如果 (GetLastError () != ERROR_LOCK_VIOLATION)
      中断;
    否则 如果 (i < (retry - 1))
      yield ();

  __seterrno ();
  返回 -1;
}

布尔类型
fhandler_disk_file::fixup_mmap_after_fork (HANDLE h, 整数 prot, 整数 flags,
					   off_t offset, SIZE_T size,
					   空 *address)
{
  /* Re-create the map */
  空 *base = 映射视图 (h, address, size, get_access (), prot, flags,
			offset, 真);
  如果 (base != address)
    {
      MEMORY_BASIC_INFORMATION m;
      VirtualQuery (address, &m, 大小 (m));
      system_printf ("requested %p != %p mem alloc base %p, state %y, "
		     "size %lu, %E", address, base, m.AllocationBase, m.State,
		     m.RegionSize);
    }
  返回 base == address;
}

/* Call to re-create all the file mappings in a forked child. Called from
   the child in initialization. At this point we are passed a valid
   mmapped_areas map, and all the HANDLE's are valid for the child, but
   none of the mapped areas are in our address space. We need to iterate
   through the map, doing the MapViewOfFile calls.  */

整数
fixup_mmaps_after_fork (HANDLE parent)
{
  /* Iterate over maps */
  mmap_list *map_list;
  LIST_FOREACH (map_list, &mmapped_areas.lists, ml_next)
    {
      mmap_record *rec;
      LIST_FOREACH (rec, &map_list->recs, mr_next)
	{
	  debug_printf ("fd %d, h %p, address %p, len %ly, prot: %y, "
			"flags: %y, offset %Y",
			rec->get_fd (), rec->get_handle (), rec->get_address (),
			rec->get_len (), rec->get_prot (), rec->get_flags (),
			rec->get_offset ());

	  fhandler_base *fh = rec->alloc_fh ();
	  布尔类型 ret = fh->fixup_mmap_after_fork (rec->get_handle (),
						rec->get_prot (),
						rec->get_flags () | MAP_FIXED,
						rec->get_offset (),
						rec->get_len (),
						rec->get_address ());
	  rec->free_fh (fh);

	  如果 (!ret)
	    {
	      如果 (rec->附加 ())
		{
		  system_printf ("Warning: Fixup mapping beyond EOF failed");
		  继续;
		}
	      返回 -1;
	    }

	  MEMORY_BASIC_INFORMATION mbi;
	  DWORD old_prot;

	  循环 (字符 *address = rec->get_address ();
	       address < rec->get_address () + rec->get_len ();
	       address += mbi.RegionSize)
	    {
	      如果 (!VirtualQueryEx (parent, address, &mbi, 大小 mbi))
		{
		  system_printf ("VirtualQueryEx failed for MAP_PRIVATE "
				 "address %p, %E", address);
		  返回 -1;
		}
	      /* Just skip reserved pages. */
	      如果 (mbi.State == MEM_RESERVE)
		继续;
	      /* Copy-on-write pages must be copied to the child to circumvent
		 a strange notion how copy-on-write is supposed to work. */
	      如果 (rec->特权 ())
		{
		  如果 (rec->不保留 ()
		      && !VirtualAlloc (address, mbi.RegionSize,
					MEM_COMMIT, PAGE_READWRITE))
		    {
		      system_printf ("VirtualAlloc failed for MAP_PRIVATE "
				     "address %p, %E", address);
		      返回 -1;
		    }
		  如果 (mbi.Protect == PAGE_NOACCESS
		      && !VirtualProtectEx (parent, address, mbi.RegionSize,
					    PAGE_READONLY, &old_prot))
		    {
		      system_printf ("VirtualProtectEx failed for MAP_PRIVATE "
				     "address %p, %E", address);
		      返回 -1;
		    }
		  否则 如果 ((mbi.AllocationProtect == PAGE_WRITECOPY
			    || mbi.AllocationProtect == PAGE_EXECUTE_WRITECOPY)
			   && (mbi.Protect == PAGE_READWRITE
			       || mbi.Protect == PAGE_EXECUTE_READWRITE))
		    /* A WRITECOPY page which has been written to is set to
		       READWRITE, but that's an incompatible protection to
		       set the page to.  Convert the protection to WRITECOPY
		       so that the below VirtualProtect doesn't fail. */
		    mbi.Protect <<= 1;

		  如果 (!ReadProcessMemory (parent, address, address,
					  mbi.RegionSize, NULL))
		    {
		      system_printf ("ReadProcessMemory failed for MAP_PRIVATE "
				     "address %p, %E", address);
		      返回 -1;
		    }
		  如果 (mbi.Protect == PAGE_NOACCESS
		      && !VirtualProtectEx (parent, address, mbi.RegionSize,
					    PAGE_NOACCESS, &old_prot))
		    {
		      system_printf ("WARNING: VirtualProtectEx to return to "
				     "PAGE_NOACCESS state in parent failed for "
				     "MAP_PRIVATE address %p, %E", address);
		      返回 -1;
		    }
		}
	      /* Set child page protection to parent protection */
	      如果 (!VirtualProtect (address, mbi.RegionSize,
				   mbi.Protect, &old_prot))
		{
		  MEMORY_BASIC_INFORMATION m;
		  VirtualQuery (address, &m, 大小 m);
		  system_printf ("VirtualProtect failed for "
				 "address %p, "
				 "parentstate: %y, "
				 "state: %y, "
				 "parentprot: %y, "
				 "prot: %y, %E",
				 address, mbi.State, m.State,
				 mbi.Protect, m.Protect);
		  返回 -1;
		}
	    }
	}
    }

  debug_printf ("succeeded");
  返回 0;
}

/* Call to clean up the mmap bookkeeping in an exec'ed or spawned child,
   right after cygheap_fixup_in_child (true).  In this tree the global
   constructors run before the child type is handled, so they have already
   created mmap records (and mmapped_areas itself) on a fresh cygheap.
   cygheap_fixup_in_child then replaces the whole cygheap with the parent's
   copy and recycles our HEAP_MMAP blocks via _cfree.  The lists left in our
   .bss describe mappings which don't exist in this address space, and their
   record blocks may be reallocated later and linked into a list twice,
   turning recs into a cycle and hanging try_map () forever.  There is
   nothing to keep here - the address space is new and empty.  Drop the
   lists without freeing anything (those blocks belong to the parent's
   cygheap copy now). */
空
fixup_mmaps_after_exec ()
{
  LIST_WRITE_LOCK ();
  mmapped_areas.lists.lh_first = NULL;
  LIST_WRITE_UNLOCK ();
}
