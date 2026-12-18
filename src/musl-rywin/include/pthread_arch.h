/* rysys musl 移植层：替换 musl x86_64 的线程指针访问。
 *
 * 原实现用 %fs:0（依赖 WRFSBASE 设置的 FS 基址）。在 Windows 上，
 * FS 基址可能被系统在上下文切换/内核回调中清零，导致 errno/TLS 访问崩溃。
 * 这里改为 Windows TLS 槽（TlsAlloc/TlsGetValue），支持多线程。
 */
#ifndef RY_PTHREAD_ARCH_H
#define RY_PTHREAD_ARCH_H

#include <stdint.h>

unsigned char *__ry_get_tp(void);

static inline uintptr_t __get_tp(void)
{
	return (uintptr_t)__ry_get_tp();
}

#define MC_PC gregs[REG_RIP]

#endif
