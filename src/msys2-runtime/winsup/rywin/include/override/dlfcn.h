/* dlfcn.h -- musl 后端下使用 winsup 的 <dlfcn.h>。

   musl 的 dl_phdr_info 与 Cygwin 的布局/成员（dli_fname 数组等）不同，
   winsup dlfcn.cc 依赖后者。 */

#ifndef __RYWIN_OVERRIDE_DLFCN_H__
#define __RYWIN_OVERRIDE_DLFCN_H__

#include "../dlfcn.h"

#endif /* __RYWIN_OVERRIDE_DLFCN_H__ */
