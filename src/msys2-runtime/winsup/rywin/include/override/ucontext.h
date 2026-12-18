/* ucontext.h -- musl 后端下使用 winsup 的 ucontext 类型与原型。

   musl 的 <ucontext.h> 会用 musl 的 mcontext_t/ucontext_t 布局，
   winsup 的 cygtls 需要 Cygwin 布局（内含 Windows CONTEXT）。 */

#ifndef __RYWIN_OVERRIDE_UCONTEXT_H__
#define __RYWIN_OVERRIDE_UCONTEXT_H__

#include "../ucontext.h"

#endif /* __RYWIN_OVERRIDE_UCONTEXT_H__ */
