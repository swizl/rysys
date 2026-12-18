/* wchar.h: Extra wchar defs

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef _CYGWIN_WCHAR_H
#define _CYGWIN_WCHAR_H

#include_next <wchar.h>

/* Internal headers from newlib */
#ifdef __日月_musl运行库__
/* musl 后端：locale 引擎已迁入 winsup，从 -I 目录解析本地副本。 */
#include "setlocale.h"
#else
#include "../locale/setlocale.h"
#endif
#include <uchar.h>

#define ENCODING_LEN 31

#ifdef __cplusplus
外部 "C" {
#endif

类型定义 整数 mbtowc_f (结构体 _reent *, wchar_t *, 常量 字符 *, size_t,
		      mbstate_t *);
类型定义 mbtowc_f *mbtowc_p;

外部 mbtowc_f __ascii_mbtowc;
外部 mbtowc_f __utf8_mbtowc;
外部 mbtowc_p __iso_mbtowc (整数);
外部 mbtowc_p __cp_mbtowc (整数);

#define __MBTOWC (__get_current_locale ()->mbtowc)

类型定义 整数 wctomb_f (结构体 _reent *, 字符 *, wchar_t, mbstate_t *);
类型定义 wctomb_f *wctomb_p;

外部 wctomb_f __ascii_wctomb;
外部 wctomb_f __utf8_wctomb;

#define __WCTOMB (__get_current_locale ()->wctomb)

/* convert wint_t string to wchar_t string.  Make sure dest
   has room for at least twice as much characters to account
   for surrogate pairs, plus a wchar_t NUL. */
空 wcintowcs (wchar_t *, wint_t *, size_t);

/* replacement function for wcrtomb, converting a UTF-32 char to a
   multibyte string. */
静态 内联 size_t
wirtomb (字符 *s, wint_t wc, mbstate_t *ps)
{
  返回 c32rtomb (s,(char32_t) wc, ps);
}

/* replacement function for mbrtowc, returning a wint_t representing
   a UTF-32 value. */
静态 内联 size_t
mbrtowi (wint_t *pwc, 常量 字符 *s, size_t n, mbstate_t *ps)
{
  返回 mbrtoc32 ((char32_t *) pwc, s, n, ps);
}

/* replacement function for mbsnrtowcs, returning a wint_t representing
   a UTF-32 value. Defined in strfuncs.cc.
   Deviation from standard: If the input is broken, the output will be
   broken.  I. e., we just copy the current byte over into the wint_t
   destination and try to pick up on the next byte.  This is in line
   with the way fnmatch works. */
外部 size_t mbsnrtowci(wint_t *, 常量 字符 **, size_t, size_t, mbstate_t *);

/* convert wint_t string to char string, but *only* if the string consists
   entirely of ASCII chars */
静态 内联 空
wcitoascii(字符 *dst, wint_t *src)
{
        当 ((*dst++ = *src++));
}

/* like wcslen, just for wint_t */
静态 内联 size_t
wcilen (常量 wint_t *wcs)
{
  size_t ret = 0;

  如果 (wcs)
    当 (*wcs++)
      ++ret;
  返回 ret;
}

/* like wcschr, just for wint_t */
静态 内联 wint_t *
wcichr (常量 wint_t *str, wint_t chr)
{
  做
    {
      如果 (*str == chr)
	返回 (wint_t *) str;
    }
  当 (*str++);
  返回 NULL;
}

/* like wcscmp, just for wint_t */
静态 内联 整数
wcicmp (常量 wint_t *s1, 常量 wint_t *s2)
{
  当 (*s1 == *s2++)
    如果 (*s1++ == 0)
      返回 (0);
  返回 (*s1 - *--s2);
}

/* like wcsncmp, just for wint_t */
静态 内联 整数
wcincmp (常量 wint_t *s1, 常量 wint_t *s2, size_t n)
{
  如果 (n == 0)
    返回 (0);
  做
    {
      如果 (*s1 != *s2++)
        {
          返回 (*s1 - *--s2);
        }
      如果 (*s1++ == 0)
        中断;
    }
  当 (--n != 0);
  返回 (0);
}

/* like wcpcpy, just for wint_t */
静态 内联 wint_t *
wcipcpy (wint_t *s1, 常量 wint_t *s2)
{
  当 ((*s1++ = *s2++))
    ;
  返回 --s1;
}

/* like wcpncpy, just for wint_t */
静态 内联 wint_t *
wcipncpy (wint_t *dst, 常量 wint_t *src, size_t count)
{
  wint_t *ret = NULL;

  当 (count > 0)
    {
      --count;
      如果 ((*dst++ = *src++) == L'\0')
        {
          ret = dst - 1;
          中断;
        }
    }
  当 (count-- > 0)
    *dst++ = L'\0';

  返回 ret ? ret : dst;
}

#ifdef __cplusplus
}
#endif

#ifdef __日月内部__
#ifdef __cplusplus
外部 size_t _sys_wcstombs (字符 *dst, size_t len, 常量 宽字符 *src,
			     size_t nwc, 布尔类型 is_path);
外部 size_t _sys_wcstombs_alloc (字符 **dst_p, 整数 type, 常量 宽字符 *src,
				   size_t nwc, 布尔类型 is_path);

静态 内联 size_t
sys_wcstombs (字符 *dst, size_t len, 常量 宽字符 * src,
	      size_t nwc = (size_t) -1)
{
  返回 _sys_wcstombs (dst, len, src, nwc, 真);
}

静态 内联 size_t
sys_wcstombs_no_path (字符 *dst, size_t len, 常量 宽字符 * src,
		      size_t nwc = (size_t) -1)
{
  返回 _sys_wcstombs (dst, len, src, nwc, 假);
}

静态 内联 size_t
sys_wcstombs_alloc (字符 **dst_p, 整数 type, 常量 宽字符 *src,
		    size_t nwc = (size_t) -1)
{
  返回 _sys_wcstombs_alloc (dst_p, type, src, nwc, 真);
}

静态 内联 size_t
sys_wcstombs_alloc_no_path (字符 **dst_p, 整数 type, 常量 宽字符 *src,
			    size_t nwc = (size_t) -1)
{
  返回 _sys_wcstombs_alloc (dst_p, type, src, nwc, 假);
}

size_t _sys_mbstowcs (mbtowc_p, 宽字符 *, size_t, 常量 字符 *,
		      size_t = (size_t) -1);

静态 内联 size_t
sys_mbstowcs (宽字符 * dst, size_t dlen, 常量 字符 *src,
	      size_t nms = (size_t) -1)
{
  mbtowc_p f_mbtowc = (__MBTOWC == __ascii_mbtowc) ? __utf8_mbtowc : __MBTOWC;
  返回 _sys_mbstowcs (f_mbtowc, dst, dlen, src, nms);
}

size_t sys_mbstowcs_alloc (宽字符 **, 整数, 常量 字符 *, size_t = (size_t) -1);

静态 内联 size_t
sys_mbstouni (PUNICODE_STRING dst, 整数 type, 常量 字符 *src,
	      size_t nms = (size_t) -1)
{
  /* sys_mbstowcs returns length *excluding* trailing \0 */
  size_t len = sys_mbstowcs (dst->Buffer, type, src, nms);
  dst->Length = len * 大小 (WCHAR);
  dst->MaximumLength = dst->Length + 大小 (WCHAR);
  返回 dst->Length;
}

静态 内联 size_t
sys_mbstouni_alloc (PUNICODE_STRING dst, 整数 type, 常量 字符 *src,
		    size_t nms = (size_t) -1)
{
  /* sys_mbstowcs_alloc returns length *including* trailing \0 */
  size_t len = sys_mbstowcs_alloc (&dst->Buffer, type, src, nms);
  dst->MaximumLength = len * 大小 (WCHAR);
  dst->Length = dst->MaximumLength - 大小 (WCHAR);
  返回 dst->MaximumLength;
}

#endif /* __cplusplus */
#endif /* __日月内部__ */

#endif /* _CYGWIN_WCHAR_H */
