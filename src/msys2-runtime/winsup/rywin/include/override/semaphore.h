/* semaphore.h -- musl 后端下使用 winsup 的 sem_t 与信号量接口。

   winsup 的 sem_t 是 semaphore*（C++）/*__sem_t（C），与 musl 的
   sem_t 内建结构不兼容；转给 winsup 的 include/semaphore.h。 */

#ifndef __RYWIN_OVERRIDE_SEMAPHORE_H__
#define __RYWIN_OVERRIDE_SEMAPHORE_H__

#include "../semaphore.h"

#endif /* __RYWIN_OVERRIDE_SEMAPHORE_H__ */
