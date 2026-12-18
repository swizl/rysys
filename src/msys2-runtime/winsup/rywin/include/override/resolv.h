/* musl 后端：<resolv.h> 必须用 winsup 的 BIND 头。

   winsup 的 libc/minires.c、libc/base64.c 依赖 BIND 头的内部符号名映射
   （res_query -> __res_query、b64_ntop -> __b64_ntop 等）；musl 自带的
   <resolv.h> 没有这些映射，会让导出 ABI 符号缺失。 */
#include "../resolv.h"
