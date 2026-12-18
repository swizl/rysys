/* sys/ucontext.h -- musl 的该头只是转发到 <ucontext.h>；这里改走
   winsup 的 <sys/ucontext.h>（Cygwin mcontext_t/ucontext_t 布局）。 */

#ifndef __RYWIN_OVERRIDE_SYS_UCONTEXT_H__
#define __RYWIN_OVERRIDE_SYS_UCONTEXT_H__

#include "../../sys/ucontext.h"

#endif /* __RYWIN_OVERRIDE_SYS_UCONTEXT_H__ */
