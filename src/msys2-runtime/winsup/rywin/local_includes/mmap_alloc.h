#include "memory_layout.h"

类 mmap_allocator
{
  caddr_t mmap_current_low;

公开:
  mmap_allocator () : mmap_current_low ((caddr_t) MMAP_STORAGE_HIGH) {}

  PVOID alloc (PVOID in_addr, SIZE_T in_size, 布尔类型 fixed);
};

外部 mmap_allocator mmap_alloc;
