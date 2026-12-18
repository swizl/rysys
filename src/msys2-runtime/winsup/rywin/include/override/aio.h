/* aio.h -- musl 后端下使用 winsup 的 AIO ABI。

   musl 的 aiocb 没有 Cygwin 扩展字段（aio_liocb/aio_wincb/aio_rbytes 等），
   winsup aio.cc 依赖后者。 */

#ifndef __RYWIN_OVERRIDE_AIO_H__
#define __RYWIN_OVERRIDE_AIO_H__

#include "../aio.h"

#endif /* __RYWIN_OVERRIDE_AIO_H__ */
