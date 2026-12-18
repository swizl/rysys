/* rysys musl 移植层：把 musl 的内联 syscall 汇编替换为调用 ry_syscall.c 的 Windows 垫片。
 *
 * 关键：Windows x64 是 LLP64，long 只有 32 位，而 musl 假定 LP64（long == 指针宽度）。
 * 因此这里把所有 syscall 参数/返回值统一改成 intptr_t，并在包含
 * src/internal/syscall.h 之前抢先定义 __scc / syscall_arg_t，
 * 避免 musl 的 ((long)(X)) 把指针截断。
 */
#ifndef RY_SYSCALL_ARCH_H
#define RY_SYSCALL_ARCH_H

#include <stdint.h>

#define __SYSCALL_LL_E(x) (x)
#define __SYSCALL_LL_O(x) (x)

#define __scc(X) ((intptr_t)(X))
typedef intptr_t syscall_arg_t;

intptr_t __ry_syscall6(intptr_t n, intptr_t a1, intptr_t a2, intptr_t a3,
                       intptr_t a4, intptr_t a5, intptr_t a6);

static __inline intptr_t __syscall0(intptr_t n)
{
	return __ry_syscall6(n, 0, 0, 0, 0, 0, 0);
}
static __inline intptr_t __syscall1(intptr_t n, intptr_t a1)
{
	return __ry_syscall6(n, a1, 0, 0, 0, 0, 0);
}
static __inline intptr_t __syscall2(intptr_t n, intptr_t a1, intptr_t a2)
{
	return __ry_syscall6(n, a1, a2, 0, 0, 0, 0);
}
static __inline intptr_t __syscall3(intptr_t n, intptr_t a1, intptr_t a2, intptr_t a3)
{
	return __ry_syscall6(n, a1, a2, a3, 0, 0, 0);
}
static __inline intptr_t __syscall4(intptr_t n, intptr_t a1, intptr_t a2, intptr_t a3, intptr_t a4)
{
	return __ry_syscall6(n, a1, a2, a3, a4, 0, 0);
}
static __inline intptr_t __syscall5(intptr_t n, intptr_t a1, intptr_t a2, intptr_t a3, intptr_t a4, intptr_t a5)
{
	return __ry_syscall6(n, a1, a2, a3, a4, a5, 0);
}
static __inline intptr_t __syscall6(intptr_t n, intptr_t a1, intptr_t a2, intptr_t a3, intptr_t a4, intptr_t a5, intptr_t a6)
{
	return __ry_syscall6(n, a1, a2, a3, a4, a5, a6);
}
static __inline intptr_t __syscall7(intptr_t n, intptr_t a1, intptr_t a2, intptr_t a3, intptr_t a4, intptr_t a5, intptr_t a6, intptr_t a7)
{
	return __ry_syscall6(n, a1, a2, a3, a4, a5, a6);
}

#endif
