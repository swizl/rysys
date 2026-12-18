/* rysys musl 移植层：覆盖 clang 的 mm_malloc.h。
 * 原文件在 Windows 目标下调用 msvcrt 的 _aligned_malloc/_aligned_free，
 * 这里改用 musl 的 aligned_alloc/free（语义等价，适合 SSE/AVX 对齐分配）。
 */
#ifndef __MM_MALLOC_H
#define __MM_MALLOC_H

#include <stdlib.h>

static __inline void *_mm_malloc(size_t __size, size_t __align)
{
    if (__align < sizeof(void *)) __align = sizeof(void *);
    return aligned_alloc(__align, __size);
}

static __inline void _mm_free(void *__p)
{
    free(__p);
}

#endif /* __MM_MALLOC_H */
