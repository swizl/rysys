/* rysys musl 移植层：文件 IO 后端分发（winsup 接管 stdio 时使用）。
 * 见 ry_syscall_backend.h 的语义说明；未注册时一律返回 0，让
 * ry_syscall.c 继续走 Win32 直连。
 */
#include <fcntl.h>
#include <sys/syscall.h>

#include "ry_syscall_backend.h"

static const struct ry_syscall_ops *ry_ops;

void ry_syscall_backend_set(const struct ry_syscall_ops *ops)
{
	ry_ops = ops;
}

const struct ry_syscall_ops *ry_syscall_backend_get(void)
{
	return ry_ops;
}

int ry_syscall_backend(intptr_t n, intptr_t a1, intptr_t a2, intptr_t a3,
                       intptr_t a4, intptr_t a5, intptr_t a6, intptr_t *out)
{
	const struct ry_syscall_ops *o = ry_ops;
	(void)a5;
	(void)a6;
	if (!o) return 0;

	switch (n) {
	case SYS_read:
		if (!o->read) return 0;
		*out = o->read((int)a1, (void *)a2, (size_t)a3);
		return 1;
	case SYS_write:
		if (!o->write) return 0;
		*out = o->write((int)a1, (const void *)a2, (size_t)a3);
		return 1;
	case SYS_readv:
		if (!o->readv) return 0;
		*out = o->readv((int)a1, (const struct iovec *)a2, (int)a3);
		return 1;
	case SYS_writev:
		if (!o->writev) return 0;
		*out = o->writev((int)a1, (const struct iovec *)a2, (int)a3);
		return 1;
	case SYS_open:
		if (!o->openat) return 0;
		*out = o->openat(AT_FDCWD, (const char *)a1, (int)a2, (int)a3);
		return 1;
	case SYS_openat:
		if (!o->openat) return 0;
		*out = o->openat((int)a1, (const char *)a2, (int)a3, (int)a4);
		return 1;
	case SYS_close:
		if (!o->close) return 0;
		*out = o->close((int)a1);
		return 1;
	case SYS_lseek:
		if (!o->lseek) return 0;
		*out = o->lseek((int)a1, (int64_t)a2, (int)a3);
		return 1;
	case SYS_fstat:
		if (!o->fstat) return 0;
		*out = o->fstat((int)a1, (struct stat *)a2);
		return 1;
	case SYS_stat:
		if (!o->newfstatat) return 0;
		*out = o->newfstatat(AT_FDCWD, (const char *)a1, (struct stat *)a2, 0);
		return 1;
	case SYS_lstat:
		if (!o->newfstatat) return 0;
		*out = o->newfstatat(AT_FDCWD, (const char *)a1, (struct stat *)a2,
		                     AT_SYMLINK_NOFOLLOW);
		return 1;
	case SYS_newfstatat:
		if (!o->newfstatat) return 0;
		*out = o->newfstatat((int)a1, (const char *)a2, (struct stat *)a3, (int)a4);
		return 1;
	case SYS_fcntl:
		if (!o->fcntl) return 0;
		*out = o->fcntl((int)a1, (int)a2, a3);
		return 1;
	case SYS_ioctl:
		if (!o->ioctl) return 0;
		*out = o->ioctl((int)a1, (int)a2, (void *)a3);
		return 1;
	case SYS_dup:
		if (!o->dup) return 0;
		*out = o->dup((int)a1);
		return 1;
	case SYS_dup2:
	case SYS_dup3:
		if (!o->dup2) return 0;
		*out = o->dup2((int)a1, (int)a2);
		return 1;
	case SYS_pipe:
	case SYS_pipe2:
		if (!o->pipe) return 0;
		*out = o->pipe((int *)a1);
		return 1;
	case SYS_getdents64:
		if (!o->getdents64) return 0;
		*out = o->getdents64((int)a1, (void *)a2, (size_t)a3);
		return 1;
	case SYS_unlinkat:
		if (!o->unlinkat) return 0;
		*out = o->unlinkat((int)a1, (const char *)a2, (int)a3);
		return 1;
	case SYS_fsync:
		if (!o->fsync) return 0;
		*out = o->fsync((int)a1);
		return 1;
	default:
		return 0;
	}
}
