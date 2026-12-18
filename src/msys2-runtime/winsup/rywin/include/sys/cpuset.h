/* sys/cpuset.h

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef _SYS_CPUSET_H_
#define _SYS_CPUSET_H_

/* 本头是 cpu_set_t / CPU_* 的唯一提供者：musl 的 <sched.h> 看到此宏后
   跳过同名定义（两边布局一致：1024 位 = 128 字节）。 */
#define __RYWIN_CPUSET_OWNED__ 1

#include <sys/features.h>

#ifdef __cplusplus
外部 "C" {
#endif

类型定义 __SIZE_TYPE__ __cpu_mask;
#define __CPU_SETSIZE 1024  /* maximum number of logical processors tracked */
#define __NCPUBITS (8 * 大小 (__cpu_mask))  /* max size of processor group */
#define __CPU_GROUPMAX (__CPU_SETSIZE / __NCPUBITS)  /* maximum group number */

#define __CPUELT(cpu)  ((cpu) / __NCPUBITS)
#define __CPUMASK(cpu) ((__cpu_mask) 1 << ((cpu) % __NCPUBITS))

类型定义 结构体
{
  __cpu_mask __bits[__CPU_GROUPMAX];
} cpu_set_t;

#if __GNU_VISIBLE
整数 __sched_getaffinity_sys (__pid_t, __size_t, cpu_set_t *);

/* These macros alloc or free dynamically-sized cpu sets of size 'num' cpus.
   Allocations are padded such that full-word operations can be done easily. */
#define CPU_ALLOC_SIZE(num) __cpuset_alloc_size (num)
静态 __inline __size_t
__cpuset_alloc_size (整数 num)
{
  返回 (__size_t) (((num + __NCPUBITS - 1) / __NCPUBITS) * 大小 (__cpu_mask));
}

#define CPU_ALLOC(num) __cpuset_alloc (num)
外部 cpu_set_t * __cpuset_alloc (整数);

#define CPU_FREE(set) __cpuset_free (set)
空 __cpuset_free (cpu_set_t *);

/* These _S macros operate on dynamically-sized cpu sets of size 'siz' bytes */
#define CPU_ZERO_S(siz, set) __cpuset_zero_s (siz, set)
静态 __inline 空
__cpuset_zero_s (__size_t siz, cpu_set_t *set)
{
#if __GNUC_PREREQ (2, 91)
  __builtin_memset (set, 0, siz);
#else
  siz /= 大小 (__cpu_mask);
  当 (siz > 0)
    set->_bits[--siz] = 0;
#endif
}

#define CPU_SET_S(cpu, siz, set) __cpuset_set_s (cpu, siz, set)
静态 __inline 空
__cpuset_set_s (整数 cpu, __size_t siz, cpu_set_t *set)
{
  如果 (cpu >= 0 && cpu < 8 * siz)
    (set)->__bits[__CPUELT(cpu)] |= __CPUMASK(cpu);
}

#define CPU_CLR_S(cpu, siz, set) __cpuset_clr_s (cpu, siz, set)
静态 __inline 空
__cpuset_clr_s (整数 cpu, __size_t siz, cpu_set_t *set)
{
  如果 (cpu >= 0 && cpu < 8 * siz)
    (set)->__bits[__CPUELT(cpu)] &= ~(__CPUMASK(cpu));
}

#define CPU_ISSET_S(cpu, siz, set) __cpuset_isset_s (cpu, siz, set)
静态 __inline 整数
__cpuset_isset_s (整数 cpu, __size_t siz, cpu_set_t *set)
{
  整数 res = 0;
  如果 (cpu >= 0 && cpu < 8 * siz)
    res = !!((set)->__bits[__CPUELT(cpu)] & __CPUMASK(cpu));
  返回 res;
}

#define CPU_COUNT_S(siz, set) __cpuset_count_s (siz, set)
静态 __inline 整数
__cpuset_count_s (__size_t siz, cpu_set_t *set)
{
  整数 i, res = 0;
  循环 (i = 0; i < siz / 大小 (__cpu_mask); i++)
    res += __builtin_popcountl ((set)->__bits[i]);
  返回 res;
}

#define CPU_AND_S(siz, dst, src1, src2) __cpuset_and_s (siz, dst, src1, src2)
静态 __inline 空
__cpuset_and_s (__size_t siz, cpu_set_t *dst, cpu_set_t *src1, cpu_set_t *src2)
{
  整数 i;
  循环 (i = 0; i < siz / 大小 (__cpu_mask); i++)
    (dst)->__bits[i] = (src1)->__bits[i] & (src2)->__bits[i];
}

#define CPU_OR_S(siz, dst, src1, src2) __cpuset_or_s (siz, dst, src1, src2)
静态 __inline 空
__cpuset_or_s (__size_t siz, cpu_set_t *dst, cpu_set_t *src1, cpu_set_t *src2)
{
  整数 i;
  循环 (i = 0; i < siz / 大小 (__cpu_mask); i++)
    (dst)->__bits[i] = (src1)->__bits[i] | (src2)->__bits[i];
}

#define CPU_XOR_S(siz, dst, src1, src2) __cpuset_xor_s (siz, dst, src1, src2)
静态 __inline 空
__cpuset_xor_s (__size_t siz, cpu_set_t *dst, cpu_set_t *src1, cpu_set_t *src2)
{
  整数 i;
  循环 (i = 0; i < siz / 大小 (__cpu_mask); i++)
    (dst)->__bits[i] = (src1)->__bits[i] ^ (src2)->__bits[i];
}

#define CPU_EQUAL_S(siz, src1, src2) __cpuset_equal_s (siz, src1, src2)
静态 __inline 整数
__cpuset_equal_s (__size_t siz, cpu_set_t *src1, cpu_set_t *src2)
{
  整数 i, res = 1;
  循环 (i = 0; res && i < siz / 大小 (__cpu_mask); i++)
    res &= (src1)->__bits[i] == (src2)->__bits[i];
  返回 res;
}

/* These macros operate on fixed-size cpu sets of size __CPU_SETSIZE cpus */
#define CPU_ZERO(set)             CPU_ZERO_S(大小 (cpu_set_t), set)

#define CPU_SET(cpu, set)         CPU_SET_S(cpu, 大小 (cpu_set_t), set)
#define CPU_CLR(cpu, set)         CPU_CLR_S(cpu, 大小 (cpu_set_t), set)
#define CPU_ISSET(cpu, set)       CPU_ISSET_S(cpu, 大小 (cpu_set_t), set)

#define CPU_COUNT(set)            CPU_COUNT_S(大小 (cpu_set_t), set)
#define CPU_AND(dst, src1, src2)  CPU_AND_S(大小 (cpu_set_t), dst, src1, src2)
#define CPU_OR(dst, src1, src2)   CPU_OR_S(大小 (cpu_set_t), dst, src1, src2)
#define CPU_XOR(dst, src1, src2)  CPU_XOR_S(大小 (cpu_set_t), dst, src1, src2)
#define CPU_EQUAL(src1, src2)     CPU_EQUAL_S(大小 (cpu_set_t), src1, src2)

#define CPU_SETSIZE               __CPU_SETSIZE
#endif /* __GNU_VISIBLE */

#ifdef __cplusplus
}
#endif

#endif /* _SYS_CPUSET_H_ */
