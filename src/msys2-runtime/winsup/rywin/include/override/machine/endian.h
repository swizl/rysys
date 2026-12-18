/* machine/endian.h -- musl 后端下的 <machine/endian.h>。

   newlib 的版本会包含 <sys/_types.h>（依赖 newlib 内部类型），musl 下
   不需要；winsup 的 <endian.h> 只用这里定义的字节序与字节交换宏。 */

#ifndef __MACHINE_ENDIAN_H__
#define __MACHINE_ENDIAN_H__

#include <machine/_endian.h>

#ifndef __bswap16
#define __bswap16(_x)	__builtin_bswap16 (_x)
#define __bswap32(_x)	__builtin_bswap32 (_x)
#define __bswap64(_x)	__builtin_bswap64 (_x)
#endif

#endif /* __MACHINE_ENDIAN_H__ */
