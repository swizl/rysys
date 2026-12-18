/* newlib_r.h -- musl 后端下 locale 引擎用到的 newlib _r 接口映射。

   locale 引擎（从 newlib/libc/locale 迁入）调用 _calloc_r/_free_r 等
   reent 版分配器与 _getenv_r。musl 后端没有这些接口，直接映射到标准
   分配器 / getenv；musl 的 malloc 与 errno 本身是线程安全的。 */

#ifndef _NEWLIB_R_H_
#define _NEWLIB_R_H_

#include <stdlib.h>

#ifndef __日月_musl运行库__
/* 非 musl 后端不走本头（vendored setlocale.h 只在 musl 模式编译）。 */
#include <reent.h>
#else

结构体 _reent;

#define _malloc_r(_r, _n)		malloc (_n)
#define _calloc_r(_r, _n, _s)		calloc (_n, _s)
#define _realloc_r(_r, _p, _n)		realloc (_p, _n)
#define _free_r(_r, _p)			free (_p)
#define _getenv_r(_r, _name)		getenv (_name)

#endif /* __日月_musl运行库__ */

#endif /* _NEWLIB_R_H_ */
