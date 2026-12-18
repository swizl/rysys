/* musl_stdio_bridge.c -- musl 后端的文件 IO 桥（M4）。

   musl libc.a 的 stdio 通过 syscall 做 open/read/write/lseek/close。在
   新日月.dll 里必须把这些 syscall 交给 winsup 的 dtable/fhandler：同一个
   进程只能有一套 fd 语义（/proc、/dev、pty、文本/二进制转换等）。
   这里注册 ry_syscall_backend 的 ops，把 musl syscall 转发到 winsup 导出。

   约定：ops 回调返回 musl 语义（成功非负，失败 -errno）；winsup 的失败
   是 -1 + errno（winsup 的 errno，不是 musl 的），需要转换。

   本文件与 winsup 一起用 musl 头编译（-定__日月_musl运行库__），因此
   open 标志位、AT_* 常量、struct iovec 等与 musl 库内部完全一致，
   桥里不做数值转换。winsup 的 struct stat 是 Cygwin ABI，与 musl 的
   struct kstat 布局不同，需要逐字段搬运。

   仅当构建清单 musl兼容层=开 时参与编译；newlib 模式没有 musl syscall。 */

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/uio.h>
#include <unistd.h>

#include "../../../../musl-rywin/dll/ry_syscall_backend.h"

/* winsup 的 errno 位置（lib/reent_compat.c 在 musl 模式下提供）。 */
外部 整数 *__errno (空);

/* musl 的 kstat 布局（arch/x86_64/kstat.h）。syscall 层收到的是它，
   不是 musl 对外的 struct stat（x86_64 上两者字段顺序一致，但类型
   按本移植层的 LP64 解释）。字段顺序必须与 ry_syscall.c 的 ry_kstat 一致。 */
结构体 ry_musl_kstat
{
  unsigned long long st_dev, st_ino, st_nlink;
  unsigned int st_mode, st_uid, st_gid, __pad0;
  unsigned long long st_rdev;
  long long st_size;
  long st_blksize;
  long long st_blocks;
  long st_atime_sec, st_atime_nsec;
  long st_mtime_sec, st_mtime_nsec;
  long st_ctime_sec, st_ctime_nsec;
  long __rywin_reserved[3];	/* musl kstat.h 里叫 __unused，此处避开宏 */
};

静态 整数
桥错误 (空)
{
  返回 *__errno ();
}

静态 intptr_t
桥_read (整数 fd, 空 *buf, size_t n)
{
  intptr_t r = read (fd, buf, n);
  返回 r < 0 ? -(intptr_t) *__errno () : r;
}

静态 intptr_t
桥_write (整数 fd, 常量 空 *buf, size_t n)
{
  intptr_t r = write (fd, buf, n);
  返回 r < 0 ? -(intptr_t) *__errno () : r;
}

静态 intptr_t
桥_readv (整数 fd, 常量 结构体 iovec *iov, 整数 cnt)
{
  intptr_t r = readv (fd, iov, cnt);
  返回 r < 0 ? -(intptr_t) *__errno () : r;
}

静态 intptr_t
桥_writev (整数 fd, 常量 结构体 iovec *iov, 整数 cnt)
{
  intptr_t r = writev (fd, iov, cnt);
  返回 r < 0 ? -(intptr_t) *__errno () : r;
}

静态 intptr_t
桥_openat (整数 dirfd, 常量 字符 *path, 整数 flags, 整数 mode)
{
  整数 r = openat (dirfd, path, flags, mode);
  返回 r < 0 ? -(intptr_t) *__errno () : r;
}

静态 intptr_t
桥_close (整数 fd)
{
  整数 r = close (fd);
  返回 r < 0 ? -(intptr_t) *__errno () : r;
}

静态 intptr_t
桥_lseek (整数 fd, int64_t off, 整数 whence)
{
  off_t r = lseek (fd, (off_t) off, whence);
  返回 r < 0 ? -(intptr_t) *__errno () : (intptr_t) r;
}

静态 intptr_t
桥_dup (整数 fd)
{
  整数 r = dup (fd);
  返回 r < 0 ? -(intptr_t) *__errno () : r;
}

静态 intptr_t
桥_dup2 (整数 oldfd, 整数 newfd)
{
  整数 r = dup2 (oldfd, newfd);
  返回 r < 0 ? -(intptr_t) *__errno () : r;
}

静态 intptr_t
桥_pipe (整数 *fds)
{
  整数 r = pipe (fds);
  返回 r < 0 ? -(intptr_t) *__errno () : r;
}

静态 intptr_t
桥_fsync (整数 fd)
{
  整数 r = fsync (fd);
  返回 r < 0 ? -(intptr_t) *__errno () : r;
}

/* Cygwin struct stat → musl kstat。 */
静态 空
搬运状态 (常量 结构体 stat *源, 结构体 ry_musl_kstat *目)
{
  整数 序号;

  for (序号 = 0; 序号 < (整数) sizeof *目; 序号++)
    ((char *) 目)[序号] = 0;
  目->st_dev = (unsigned long long) 源->st_dev;
  目->st_ino = (unsigned long long) 源->st_ino;
  目->st_nlink = (unsigned long long) 源->st_nlink;
  目->st_mode = (unsigned int) 源->st_mode;
  目->st_uid = (unsigned int) 源->st_uid;
  目->st_gid = (unsigned int) 源->st_gid;
  目->st_rdev = (unsigned long long) 源->st_rdev;
  目->st_size = (long long) 源->st_size;
  目->st_blksize = (long) 源->st_blksize;
  目->st_blocks = (long long) 源->st_blocks;
  目->st_atime_sec = (long) 源->st_atim.tv_sec;
  目->st_atime_nsec = (long) 源->st_atim.tv_nsec;
  目->st_mtime_sec = (long) 源->st_mtim.tv_sec;
  目->st_mtime_nsec = (long) 源->st_mtim.tv_nsec;
  目->st_ctime_sec = (long) 源->st_ctim.tv_sec;
  目->st_ctime_nsec = (long) 源->st_ctim.tv_nsec;
}

/* 注意：形参看起来是 struct stat*，实际 musl 传的是 struct kstat*。 */
静态 intptr_t
桥_fstat (整数 fd, 结构体 stat *目)
{
  结构体 stat 源;

  如果 (fstat (fd, &源))
    返回 -(intptr_t) 桥错误 ();
  搬运状态 (&源, (结构体 ry_musl_kstat *) 目);
  返回 0;
}

静态 intptr_t
桥_newfstatat (整数 dirfd, 常量 字符 *path, 结构体 stat *目, 整数 flags)
{
  结构体 stat 源;

  如果 (fstatat (dirfd, path, &源, flags))
    返回 -(intptr_t) 桥错误 ();
  搬运状态 (&源, (结构体 ry_musl_kstat *) 目);
  返回 0;
}

/* 只转接数值参数命令；带 struct flock 的锁命令（F_GETLK/F_SETLK/F_SETLKW）
   在两侧的 flock 布局未统一前不接管，保持 -EINVAL（与旧直连路径一致）。 */
静态 intptr_t
桥_fcntl (整数 fd, 整数 cmd, intptr_t arg)
{
  整数 r;

  开关 (cmd)
    {
    情况 F_DUPFD:
    情况 F_GETFD:
    情况 F_SETFD:
    情况 F_GETFL:
    情况 F_SETFL:
    情况 1030:			/* F_DUPFD_CLOEXEC */
      r = fcntl (fd, cmd, arg);
      返回 r < 0 ? -(intptr_t) *__errno () : r;
    默认:
      返回 -EINVAL;
    }
}

/* musl 的 TIOCGWINSZ 是 Linux 值 0x5413，winsup 的 TIOCGWINSZ 是 0x5401。
   其他命令（尤其 TCGETS）两侧的 struct termios 布局不同，不接管。 */
#define RY_MUSL_TIOCGWINSZ	0x5413
#define RY_CYGWIN_TIOCGWINSZ	0x5401

静态 intptr_t
桥_ioctl (整数 fd, 整数 cmd, 空 *arg)
{
  整数 r;

  如果 (cmd != RY_MUSL_TIOCGWINSZ)
    返回 -ENOTTY;
  r = ioctl (fd, RY_CYGWIN_TIOCGWINSZ, arg);
  返回 r < 0 ? -(intptr_t) *__errno () : r;
}

/* winsup 的 posix_getdents（dir.cc）：每次按 DIR 状态吐若干 struct posix_dent。 */
外部 长整型 posix_getdents (整数, 空 *, size_t, 整数);

/* musl getdents64 的记录格式（Linux x86_64）。 */
结构体 ry_linux_dirent64
{
  uint64_t d_ino;
  int64_t  d_off;
  unsigned short d_reclen;
  unsigned char  d_type;
  char d_name[];
};

/* 一条记录最多 19 + 256 字节，向上 8 对齐 = 280。 */
#define RY_最大目录记录 280

静态 intptr_t
桥_getdents64 (整数 fd, 空 *buf, size_t n)
{
  字符 *出 = (字符 *) buf;
  size_t 已用 = 0;

  如果 (n < RY_最大目录记录)
    返回 -EINVAL;
  /* 只在剩余空间放得下最长记录时才取下一条，避免取出后放不下而丢项。 */
  当 (n - 已用 >= RY_最大目录记录)
    {
      结构体 posix_dent 项;
      结构体 ry_linux_dirent64 *条目;
      长整型 返回量;
      size_t 名长, 记录长;

      返回量 = posix_getdents (fd, &项, sizeof 项, DT_FORCE_TYPE);
      如果 (返回量 < 0)
	返回 已用 ? (intptr_t) 已用 : -(intptr_t) *__errno ();
      如果 (返回量 == 0)
	中断;
      名长 = strlen (项.d_name);
      记录长 = (19 + 名长 + 1 + 7) & ~(size_t) 7;
      条目 = (结构体 ry_linux_dirent64 *) (出 + 已用);
      条目->d_ino = (uint64_t) 项.d_ino;
      条目->d_off = 0;		/* telldir 语义在 musl 后端不参与，置 0 */
      条目->d_reclen = (unsigned short) 记录长;
      条目->d_type = 项.d_type;
      memcpy (条目->d_name, 项.d_name, 名长 + 1);
      memset (出 + 已用 + 19 + 名长 + 1, 0, 记录长 - (19 + 名长 + 1));
      已用 += 记录长;
    }
  返回 (intptr_t) 已用;
}

静态 intptr_t
桥_unlinkat (整数 dirfd, 常量 字符 *path, 整数 flags)
{
  整数 r = unlinkat (dirfd, path, flags);
  返回 r < 0 ? -(intptr_t) *__errno () : r;
}

静态 常量 结构体 ry_syscall_ops 文件操作表 =
{
  .read = 桥_read,
  .write = 桥_write,
  .readv = 桥_readv,
  .writev = 桥_writev,
  .openat = 桥_openat,
  .close = 桥_close,
  .lseek = 桥_lseek,
  .fstat = 桥_fstat,
  .newfstatat = 桥_newfstatat,
  .fcntl = 桥_fcntl,
  .ioctl = 桥_ioctl,
  .dup = 桥_dup,
  .dup2 = 桥_dup2,
  .pipe = 桥_pipe,
  .getdents64 = 桥_getdents64,
  .unlinkat = 桥_unlinkat,
  .fsync = 桥_fsync,
};

/* dll_crt0_1 在 dtable 初始化之后调用。 */
空
ry_musl_install_file_bridge (空)
{
  ry_syscall_backend_set (&文件操作表);
}
