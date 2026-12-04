/* cygheap_malloc.h: Cygwin heap manager allocation functions.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef _CYGHEAP_MALLOC_H
#define _CYGHEAP_MALLOC_H

#undef cfree

枚举 cygheap_types
{
  HEAP_FHANDLER,
  HEAP_STR,
  HEAP_ARGV,
  HEAP_BUF,
  HEAP_MOUNT,
  HEAP_SIGS,
  HEAP_ARCHETYPES,
  HEAP_TLS,
  HEAP_COMMUNE,
  HEAP_USER,
  HEAP_1_START,
  HEAP_1_HOOK,
  HEAP_1_STR,
  HEAP_1_ARGV,
  HEAP_1_BUF,
  HEAP_1_EXEC,
  HEAP_1_MAX = 100,
  HEAP_2_STR,
  HEAP_2_DLL,
  HEAP_MMAP,
  HEAP_2_MAX = 200,
  HEAP_3_FHANDLER
};

外部 "C" {
空 cfree (空 *);
空 *cmalloc (cygheap_types, size_t);
空 *crealloc (空 *, size_t);
空 *ccalloc (cygheap_types, size_t, size_t);
空 *cmalloc_abort (cygheap_types, size_t);
空 *crealloc_abort (空 *, size_t);
空 *ccalloc_abort (cygheap_types, size_t, size_t);
PWCHAR cwcsdup (PCWSTR);
PWCHAR cwcsdup1 (PCWSTR);
字符 *cstrdup (常量 字符 *);
字符 *cstrdup1 (常量 字符 *);
空 cfree_and_set (字符 *&, 字符 * = NULL);
}

#endif /*_CYGHEAP_MALLOC_H*/
