/* sys/utsname.h -- musl 后端下使用 winsup 的 utsname ABI。

   winsup 的 <sys/utsname.h> 定义 Cygwin 的 struct utsname（含
   _UTSNAME_LENGTH 与域名等字段），uname.cc 依赖之。 */

#ifndef __RYWIN_OVERRIDE_SYS_UTSNAME_H__
#define __RYWIN_OVERRIDE_SYS_UTSNAME_H__

#include "../../sys/utsname.h"

#endif /* __RYWIN_OVERRIDE_SYS_UTSNAME_H__ */
