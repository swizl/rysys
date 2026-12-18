/* override/utmpx.h -- 转发到 winsup 的 <utmpx.h>（Cygwin utmpx ABI）。

   musl 的 <utmpx.h> 布局与 Cygwin 不同（ut_id 宽度、ut_tv 等），
   winsup 内部与客户端都必须使用 Cygwin 布局。 */

#include "../utmpx.h"
