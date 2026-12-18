/* glob.h -- musl 后端下使用 winsup 的 glob ABI。

   musl 的 glob_t（gl_pathc/gl_pathv）与 winsup glob.cc 的 BSD 实现
   （gl_matchc/gl_flags/gl_errfunc/gl_closedir…）布局不同。 */

#ifndef __RYWIN_OVERRIDE_GLOB_H__
#define __RYWIN_OVERRIDE_GLOB_H__

#include "../glob.h"

#endif /* __RYWIN_OVERRIDE_GLOB_H__ */
