/* fcntl.h -- musl 的 <fcntl.h> + winsup/newlib 扩展。

   系统包含顺序里 musl 头先于 winsup 头，<fcntl.h> 会命中 musl 版本，
   因此在这里补齐 winsup 内部和 Cygwin ABI 需要的扩展常量。 */

#ifndef __RYWIN_OVERRIDE_FCNTL_H__
#define __RYWIN_OVERRIDE_FCNTL_H__

#include_next <fcntl.h>

/* newlib <sys/_default_fcntl.h> 的二进制/文本模式标志（Cygwin ABI）。 */
#ifndef O_BINARY
#define O_BINARY	0x10000
#endif
#ifndef O_TEXT
#define O_TEXT		0x20000
#endif

/* winsup <fcntl.h> 的扩展（musl 的 FALLOC_FL_* 取值与 Cygwin 不同，
   必须覆盖成 Cygwin ABI 的值，见 winsup include/fcntl.h）。 */
#ifndef F_LCK_MANDATORY
#define F_LCK_MANDATORY	0x99
#endif
#ifndef O_TTY_INIT
#define O_TTY_INIT	0
#endif
#ifndef _AT_NULL_PATHNAME_ALLOWED
#define _AT_NULL_PATHNAME_ALLOWED	0x4000
#endif

#ifndef POSIX_FADV_NORMAL
#define POSIX_FADV_NORMAL	0
#define POSIX_FADV_SEQUENTIAL	1
#define POSIX_FADV_RANDOM	2
#define POSIX_FADV_WILLNEED	3
#define POSIX_FADV_DONTNEED	4
#define POSIX_FADV_NOREUSE	5
#endif

#undef FALLOC_FL_PUNCH_HOLE
#undef FALLOC_FL_KEEP_SIZE
#define FALLOC_FL_PUNCH_HOLE		0x0001
#define FALLOC_FL_ZERO_RANGE		0x0002
#define FALLOC_FL_UNSHARE_RANGE		0x0004
#define FALLOC_FL_COLLAPSE_RANGE	0x0008
#define FALLOC_FL_INSERT_RANGE		0x0010
#define FALLOC_FL_KEEP_SIZE		0x1000
#define __FALLOC_FL_TRUNCATE		0x2000
#define __FALLOC_FL_ZERO_HOLES		0x4000

#endif /* __RYWIN_OVERRIDE_FCNTL_H__ */
