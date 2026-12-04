/* bits/byteswap.h

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef _BITS_BYTESWAP_H
#define _BITS_BYTESWAP_H

#ifdef __cplusplus
外部 "C" {
#endif

静态 __inline 无符号 短整型
__bswap_16 (无符号 短整型 __x)
{
  返回 (__x >> 8) | (__x << 8);
}

静态 __inline 无符号 整数
__bswap_32 (无符号 整数 __x)
{
  返回 (__bswap_16 (__x & 0xffff) << 16) | (__bswap_16 (__x >> 16));
}

静态 __inline 无符号 长整型 长整型
__bswap_64 (无符号 长整型 长整型 __x)
{
  返回 (((无符号 长整型 长整型) __bswap_32 (__x & 0xffffffffull)) << 32) | (__bswap_32 (__x >> 32));
}

#ifdef __cplusplus
}
#endif
#endif /* _BITS_BYTESWAP_H */
