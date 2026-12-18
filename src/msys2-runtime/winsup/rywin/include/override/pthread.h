/* pthread.h -- musl 后端下使用 winsup 自己的 pthread ABI 头。

   winsup 的 include/pthread.h 定义 cygwin 的 pthread_t 布局与
   __pthread_cleanup_handler 等扩展；musl 的 pthread.h 不兼容。
   本头排在 musl 头之前，把 <pthread.h> 转给 winsup 的版本。 */

#ifndef __RYWIN_OVERRIDE_PTHREAD_H__
#define __RYWIN_OVERRIDE_PTHREAD_H__

#include "../pthread.h"

#endif /* __RYWIN_OVERRIDE_PTHREAD_H__ */
