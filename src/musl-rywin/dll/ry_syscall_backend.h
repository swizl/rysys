/* rysys musl 移植层：可注入的文件 IO 后端。
 *
 * 纯静态 exe 里 musl 的 SYS_* 直接落到 ry_syscall.c 的 Win32 直连；
 * 但在 新日月.dll 内，stdio 必须走 winsup 的 dtable/fhandler（否则同一个
 * 进程里会出现两套 fd 语义）。DLL 启动时由 winsup 注册下面这组回调，
 * ry_syscall.c 的 __ry_syscall6 会优先把文件类 syscall 交给它们。
 *
 * 约定：回调遵循 musl 语义，成功返回非负结果，失败返回 -errno
 * （不是 -1 + errno）；适配 winsup 的实现负责做 errno 与结构体转换。
 */
#ifndef RY_SYSCALL_BACKEND_H
#define RY_SYSCALL_BACKEND_H

#include <stddef.h>
#include <stdint.h>
#include <sys/stat.h>
#include <sys/uio.h>

struct ry_syscall_ops {
	intptr_t (*read)(int, void *, size_t);
	intptr_t (*write)(int, const void *, size_t);
	intptr_t (*readv)(int, const struct iovec *, int);
	intptr_t (*writev)(int, const struct iovec *, int);
	intptr_t (*openat)(int, const char *, int, int);
	intptr_t (*close)(int);
	intptr_t (*lseek)(int, int64_t, int);
	intptr_t (*fstat)(int, struct stat *);
	intptr_t (*newfstatat)(int, const char *, struct stat *, int);
	intptr_t (*fcntl)(int, int, intptr_t);
	intptr_t (*ioctl)(int, int, void *);
	intptr_t (*dup)(int);
	intptr_t (*dup2)(int, int);
	intptr_t (*pipe)(int *);
	intptr_t (*getdents64)(int, void *, size_t);
	intptr_t (*unlinkat)(int, const char *, int);
	intptr_t (*fsync)(int);
};

/* 传 0 表示注销（回到 Win32 直连）。 */
void ry_syscall_backend_set(const struct ry_syscall_ops *ops);
const struct ry_syscall_ops *ry_syscall_backend_get(void);

/* ry_syscall.c 的 weak 钩子调用：已接管时返回 1 并写 *out。 */
int ry_syscall_backend(intptr_t n, intptr_t a1, intptr_t a2, intptr_t a3,
                       intptr_t a4, intptr_t a5, intptr_t a6, intptr_t *out);

#endif
