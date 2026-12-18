/* override/sys/_default_fcntl.h -- winsup <sys/timerfd.h> 引用的 newlib 头，
   musl 后端下等价于 <fcntl.h>（提供 O_CLOEXEC/O_NONBLOCK）。 */

#ifndef __RYWIN_OVERRIDE_SYS_DEFAULT_FCNTL_H__
#define __RYWIN_OVERRIDE_SYS_DEFAULT_FCNTL_H__

#include <fcntl.h>

#endif
