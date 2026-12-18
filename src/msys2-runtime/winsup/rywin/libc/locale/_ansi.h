/* _ansi.h -- 迁入 winsup 的 locale 引擎所需的最小 _ansi 兼容头。

   原 newlib <_ansi.h> 依赖 newlib 的 sys/cdefs.h 方言；这里只提供
   setlocale.h 实际用到的少量宏，底层用 musl 的 <sys/cdefs.h>。 */

#ifndef _ANSIDECL_H_
#define _ANSIDECL_H_

#include <sys/cdefs.h>

#ifndef _BEGIN_STD_C
#define _BEGIN_STD_C
#endif
#ifndef _END_STD_C
#define _END_STD_C
#endif

#ifndef _PARAMS
#define _PARAMS(protos) protos
#endif

#ifndef _ELIDABLE_INLINE
#define _ELIDABLE_INLINE static __inline__
#endif

#ifndef _ATTRIBUTE
#define _ATTRIBUTE(attrs) __attribute__ ((attrs))
#endif

#endif /* _ANSIDECL_H_ */
