/* xdr_private.h - declarations of utility functions for porting xdr
 *
 * Copyright (c) 2009 Charles S. Wilson
 *
 * Permission is hereby granted, free of charge, to any person obtaining a
 * copy of this software and associated documentation files (the "Software"),
 * to deal in the Software without restriction, including without limitation
 * the rights to use, copy, modify, merge, publish, distribute, sublicense,
 * and/or sell copies of the Software, and to permit persons to whom the
 * Software is furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included
 * in all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS
 * OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL
 * THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR
 * OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE,
 * ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR
 * OTHER DEALINGS IN THE SOFTWARE.
 */
#ifndef _XDR_PRIVATE_H
#define _XDR_PRIVATE_H

#include <stdarg.h>
#include <stdint.h>
#include <sys/param.h>
#include <sys/types.h>

/* musl 后端不使用 newlib 的 <_ansi.h>，这里补齐 xdr 源码用到的宏。 */
#ifndef _ATTRIBUTE
#define _ATTRIBUTE(attrs) __attribute__ (attrs)
#endif
#ifndef _ELIDABLE_INLINE
#define _ELIDABLE_INLINE static __inline__
#endif

/* avoid including stdio header here */

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*xdr_vprintf_t) (const char *, va_list);

xdr_vprintf_t xdr_set_vprintf (xdr_vprintf_t);

void xdr_vwarnx (const char *, va_list)
              __attribute__ ((__format__ (__printf__, 1, 0)));

void xdr_warnx (const char *, ...)
              __attribute__ ((__format__ (__printf__, 1, 2)));

/* endian issues：不引入 newlib 的 <machine/endian.h>，按编译器内建宏判断。 */
#if defined(__x86_64__) || defined(_M_X64)
# ifndef __IEEE_LITTLE_ENDIAN
#  define __IEEE_LITTLE_ENDIAN
# endif
#endif
#ifndef BYTE_ORDER
# if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
#  define BIG_ENDIAN 4321
#  define BYTE_ORDER 4321
# else
#  define LITTLE_ENDIAN 1234
#  define BYTE_ORDER 1234
# endif
#endif

/* byteswap and ntohl stuff; platform may provide optimzed version
 * of this, but we don't have access to that here.*/
_ELIDABLE_INLINE uint32_t xdr_ntohl (uint32_t x)
{
#if BYTE_ORDER == BIG_ENDIAN
  return x;
#elif BYTE_ORDER == LITTLE_ENDIAN
  unsigned char *s = (unsigned char *)&x;
  return (uint32_t)(s[0] << 24 | s[1] << 16 | s[2] << 8 | s[3]);
#else
# error Unsupported endian type
#endif
}
#define xdr_htonl(x) xdr_ntohl(x)

#ifdef __cplusplus
}
#endif

#endif /* _XDR_PRIVATE_H */

