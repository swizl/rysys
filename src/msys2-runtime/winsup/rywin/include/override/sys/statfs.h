/* override/sys/statfs.h -- 转发到 winsup 的 <sys/statfs.h>（经 <sys/vfs.h>，
   Cygwin struct statfs 的 f_fsid 是 unsigned long，不是 musl 的 __fsid_t）。 */

#include "../../sys/statfs.h"
