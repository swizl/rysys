/* override/regex.h -- winsup 的 <regex.h>（newlib/BSD 兼容布局：
   regex_t 含 re_magic/re_endp/re_g，REG_EMPTY 等扩展错误码）。
   musl 的 <regex.h> 布局不同，不能用于 winsup 的 regex 实现。 */

#include "../regex.h"
