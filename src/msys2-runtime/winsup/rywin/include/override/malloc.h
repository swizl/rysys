/* malloc.h -- musl 后端下的 newlib 兼容 <malloc.h>。

   musl 的 <malloc.h> 没有 struct mallinfo 等 Cygwin/newlib 扩展，
   winsup 的 mm/malloc_wrapper.cc、libc/minires.h 等需要。结构与
   newlib malloc.h 保持一致（Cygwin ABI）。 */

#ifndef _INCLUDE_MALLOC_H_
#define _INCLUDE_MALLOC_H_

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

struct mallinfo {
  size_t arena;    /* total space allocated from system */
  size_t ordblks;  /* number of non-inuse chunks */
  size_t smblks;   /* unused -- always zero */
  size_t hblks;    /* number of mmapped regions */
  size_t hblkhd;   /* total space in mmapped regions */
  size_t usmblks;  /* unused -- always zero */
  size_t fsmblks;  /* unused -- always zero */
  size_t uordblks; /* total allocated space */
  size_t fordblks; /* total non-inuse space */
  size_t keepcost; /* top-most, releasable (via malloc_trim) space */
};

extern void *malloc (size_t);
extern void free (void *);
extern void *realloc (void *, size_t);
extern void *calloc (size_t, size_t);
extern void *memalign (size_t, size_t);
extern struct mallinfo mallinfo (void);
extern void malloc_stats (void);
extern int mallopt (int, int);
extern size_t malloc_usable_size (void *);
extern void *valloc (size_t);
extern void *pvalloc (size_t);
extern int malloc_trim (size_t);

#define M_MXFAST  1
#define M_NLBLKS  2
#define M_GRAIN   3
#define M_KEEP    4

#define M_TRIM_THRESHOLD    -1
#define M_TOP_PAD           -2
#define M_MMAP_THRESHOLD    -3
#define M_MMAP_MAX          -4

#ifdef __cplusplus
}
#endif

#endif /* _INCLUDE_MALLOC_H_ */
