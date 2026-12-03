/* strfuncs.cc: string functions

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include <stdlib.h>
#include <sys/param.h>
#include <wchar.h>
#include <uchar.h>
#include <ntdll.h>
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"

/* Transform characters invalid for Windows filenames to the Unicode private
   use area in the U+f0XX range.  The affected characters are all control
   chars 1 <= c <= 31, as well as the characters " * : < > ? |.  The backslash
   is affected as well, but we can't transform it as long as we accept Win32
   paths as input. */
静态 常量 WCHAR tfx_chars[] = {
            0, 0xf000 |   1, 0xf000 |   2, 0xf000 |   3,
 0xf000 |   4, 0xf000 |   5, 0xf000 |   6, 0xf000 |   7,
 0xf000 |   8, 0xf000 |   9, 0xf000 |  10, 0xf000 |  11,
 0xf000 |  12, 0xf000 |  13, 0xf000 |  14, 0xf000 |  15,
 0xf000 |  16, 0xf000 |  17, 0xf000 |  18, 0xf000 |  19,
 0xf000 |  20, 0xf000 |  21, 0xf000 |  22, 0xf000 |  23,
 0xf000 |  24, 0xf000 |  25, 0xf000 |  26, 0xf000 |  27,
 0xf000 |  28, 0xf000 |  29, 0xf000 |  30, 0xf000 |  31,
	  ' ',          '!', 0xf000 | '"',          '#',
	  '$',          '%',          '&',           39,
	  '(',          ')', 0xf000 | '*',          '+',
	  ',',          '-',          '.',          '\\',
	  '0',          '1',          '2',          '3',
	  '4',          '5',          '6',          '7',
	  '8',          '9', 0xf000 | ':',          ';',
 0xf000 | '<',          '=', 0xf000 | '>', 0xf000 | '?',
	  '@',          'A',          'B',          'C',
	  'D',          'E',          'F',          'G',
	  'H',          'I',          'J',          'K',
	  'L',          'M',          'N',          'O',
	  'P',          'Q',          'R',          'S',
	  'T',          'U',          'V',          'W',
	  'X',          'Y',          'Z',          '[',
	  '\\',          ']',          '^',          '_',
	  '`',          'a',          'b',          'c',
	  'd',          'e',          'f',          'g',
	  'h',          'i',          'j',          'k',
	  'l',          'm',          'n',          'o',
	  'p',          'q',          'r',          's',
	  't',          'u',          'v',          'w',
	  'x',          'y',          'z',          '{',
 0xf000 | '|',          '}',          '~',          127
};

/* This is the table for the reverse functionality in sys_wcstombs.
   It differs deliberately in two code places (space and dot) to allow
   converting back space and dot on filesystems only supporting DOS
   filenames. */
静态 常量 WCHAR tfx_rev_chars[] = {
            0, 0xf000 |   1, 0xf000 |   2, 0xf000 |   3,
 0xf000 |   4, 0xf000 |   5, 0xf000 |   6, 0xf000 |   7,
 0xf000 |   8, 0xf000 |   9, 0xf000 |  10, 0xf000 |  11,
 0xf000 |  12, 0xf000 |  13, 0xf000 |  14, 0xf000 |  15,
 0xf000 |  16, 0xf000 |  17, 0xf000 |  18, 0xf000 |  19,
 0xf000 |  20, 0xf000 |  21, 0xf000 |  22, 0xf000 |  23,
 0xf000 |  24, 0xf000 |  25, 0xf000 |  26, 0xf000 |  27,
 0xf000 |  28, 0xf000 |  29, 0xf000 |  30, 0xf000 |  31,
 0xf000 | ' ',          '!', 0xf000 | '"',          '#',
	  '$',          '%',          '&',           39,
	  '(',          ')', 0xf000 | '*',          '+',
	  ',',          '-', 0xf000 | '.',          '\\',
	  '0',          '1',          '2',          '3',
	  '4',          '5',          '6',          '7',
	  '8',          '9', 0xf000 | ':',          ';',
 0xf000 | '<',          '=', 0xf000 | '>', 0xf000 | '?',
	  '@',          'A',          'B',          'C',
	  'D',          'E',          'F',          'G',
	  'H',          'I',          'J',          'K',
	  'L',          'M',          'N',          'O',
	  'P',          'Q',          'R',          'S',
	  'T',          'U',          'V',          'W',
	  'X',          'Y',          'Z',          '[',
	  '\\',          ']',          '^',          '_',
	  '`',          'a',          'b',          'c',
	  'd',          'e',          'f',          'g',
	  'h',          'i',          'j',          'k',
	  'l',          'm',          'n',          'o',
	  'p',          'q',          'r',          's',
	  't',          'u',          'v',          'w',
	  'x',          'y',          'z',          '{',
 0xf000 | '|',          '}',          '~',          127
};

空
transform_chars (PWCHAR path, PWCHAR path_end)
{
  循环 (; path <= path_end; ++path)
    如果 (*path < 128)
      *path = tfx_chars[*path];
}

PWCHAR
transform_chars_af_unix (PWCHAR out, 常量 字符 *path, __socklen_t len)
{
  len -= 大小 (__sa_family_t);
  循环 (常量 无符号 字符 *p = (常量 无符号 字符 *) path; len-- > 0; ++p)
    *out++ = (*p <= 0x7f) ? (*p == 0) ? 0xf000 : tfx_chars[*p] : *p;
  返回 out;
}

/* convert wint_t string to wchar_t string.  Make sure dest
   has room for at least twice as much characters to account
   for surrogate pairs, plus a wchar_t NUL. */
外部 "C" 空
wcintowcs (宽字符 *dest, wint_t *src, size_t len)
{
  当 (*src && len-- > 0)
    如果 (*src > 0xffff)
      {
	*dest++ = ((*src - 0x10000) >> 10) + 0xd800;
	*dest++ = ((*src++ - 0x10000) & 0x3ff) + 0xdc00;
      }
    否则
	*dest++ = *src++;
  *dest = '\0';
}

/* replacement function for wcrtomb, converting a UTF-32 char to a
   multibyte string. */
外部 "C" size_t
c32rtomb (字符 *s, 字符32 wc, mbstate_t *ps)
{
  如果 (ps == NULL)
    {
      _REENT_CHECK_MISC(_REENT);
      ps = &(_REENT_C32RTOMB_STATE(_REENT));
    }

    /* If s is NULL, behave as if s pointed to an internal buffer and wc
       was a null wide character (L'').  wcrtomb will do that for us*/
    如果 (wc <= 0xffff || !s)
      返回 wcrtomb (s, (宽字符) wc, ps);

    /* Check for character outside valid UNICODE planes */
    如果 (wc > 0x10ffff)
      {
	_REENT_ERRNO(_REENT) = EILSEQ;
	返回 (size_t)(-1);
      }

    宽字符 wc_arr[2];
    常量 宽字符 *wcp = wc_arr;

    wc -= 0x10000;
    wc_arr[0] = (wc >> 10) + 0xd800;
    wc_arr[1] = (wc & 0x3ff) + 0xdc00;
    返回 wcsnrtombs (s, &wcp, 2, SIZE_MAX, ps);
}

外部 "C" size_t
c16rtomb (字符 *s, 字符16 wc, mbstate_t *ps)
{
  如果 (ps == NULL)
    {
      _REENT_CHECK_MISC(_REENT);
      ps = &(_REENT_C16RTOMB_STATE(_REENT));
    }

  返回 wcrtomb (s, (宽字符) wc, ps);
}

外部 "C" size_t
c8rtomb (字符 *s, char8_t c8, mbstate_t *ps)
{
  结构体 _reent *reent = _REENT;
  字符32 wc;

  如果 (ps == NULL)
    {
      _REENT_CHECK_MISC(reent);
      ps = &(_REENT_C8RTOMB_STATE(reent));
    }

  如果 (s == NULL)
    {
      ps->__count = 0;
      返回 1;
    }
  如果 ((ps->__count & 0xff00) != 0xc800)
    {
      开关 (c8)
	{
	情况 0 ... 0x7f:	/* single octet */
	  ps->__count = 0;
	  wc = c8;
	  中断;
	情况 0xc2 ... 0xf4:	/* valid lead byte */
	  ps->__count = 0xc801;
	  ps->__value.__wchb[0] = c8;
	  返回 0;
	默认:
	  跳转 ilseq;
	}
    }
  否则
    {
      /* We already collected something... */
      整数 idx = ps->__count & 0x3;
      无符号 字符 &c1 = ps->__value.__wchb[0];
      无符号 字符 &c2 = ps->__value.__wchb[1];
      无符号 字符 &c3 = ps->__value.__wchb[2];

      开关 (idx)
	{
	  情况 1:
	    /* Annoyingly complex check for validity for 2nd octet. */
	    如果 (c8 <= 0x7f || c8 >= 0xc0)
	      跳转 ilseq;
	    如果 (c1 == 0xe0 && c8 <= 0x9f)
	      跳转 ilseq;
	    如果 (c1 == 0xed && c8 >= 0xa0)
	      跳转 ilseq;
	    如果 (c1 == 0xf0 && c8 <= 0x8f)
	      跳转 ilseq;
	    如果 (c1 == 0xf4 && c8 >= 0x90)
	      跳转 ilseq;
	    如果 (c1 >= 0xe0)
	      {
		ps->__count = 0xc802;
		c2 = c8;
		返回 0;
	      }
	    wc =   ((c1 & 0x1f) << 6)
		 |  (c8 & 0x3f);
	    中断;
	  情况 2:
	    如果 (c8 <= 0x7f || c8 >= 0xc0)
	      跳转 ilseq;
	    如果 (c1 >= 0xf0)
	      {
		ps->__count = 0xc803;
		c3 = c8;
		返回 0;
	      }
	    wc =   ((c1 & 0x0f) << 12)
		 | ((c2 & 0x3f) <<  6)
		 |  (c8 & 0x3f);
	    中断;
	  情况 3:
	    如果 (c8 <= 0x7f || c8 >= 0xc0)
	      跳转 ilseq;
	    wc =   ((c1 & 0x07) << 18)
		 | ((c2 & 0x3f) << 12)
		 | ((c3 & 0x3f) <<  6)
		 |  (c8 & 0x3f);
	    中断;
	  默认: /* Shouldn't happen */
	    跳转 ilseq;
	}
    }
  ps->__count = 0;
  返回 c32rtomb (s, wc, ps);
ilseq:
  ps->__count = 0;
  _REENT_ERRNO(reent) = EILSEQ;
  返回 (size_t)(-1);
}

外部 "C" size_t
mbrtoc32 (字符32 *pwc, 常量 字符 *s, size_t n, mbstate_t *ps)
{
  size_t len, len2;
  宽字符 w1, w2;

  如果 (ps == NULL)
    {
      _REENT_CHECK_MISC(_REENT);
      ps = &(_REENT_MBRTOC32_STATE(_REENT));
    }

  len = mbrtowc (&w1, s, n, ps);
  如果 (len == (size_t) -1 || len == (size_t) -2)
    返回 len;
  如果 (pwc && s)
    *pwc = w1;
  /* Convert surrogate pair to wint_t value */
  如果 (len > 0 && w1 >= 0xd800 && w1 <= 0xdbff)
    {
      s += len;
      n -= len;
      len2 = mbrtowc (&w2, s, n, ps);
      如果 (len2 > 0 && w2 >= 0xdc00 && w2 <= 0xdfff)
	{
	  len += len2;
	  如果 (pwc && s)
	    *pwc = (((w1 & 0x3ff) << 10) | (w2 & 0x3ff)) + 0x10000;
	}
      否则
	{
	  len = (size_t) -1;
	  errno = EILSEQ;
	}
    }
  返回 len;
}

/* Like mbrtowc, but we already defined how to return a surrogate, and
   the definition of mbrtoc16 differes from that.
   Return the high surrogate with a return value representing the length
   of the entire multibyte sequence, and in the next call return the low
   surrogate with a return value of -3. */
外部 "C" size_t
mbrtoc16 (字符16 *pwc, 常量 字符 *s, size_t n, mbstate_t *ps)
{
  整数 retval = 0;
  结构体 _reent *reent = _REENT;
  宽字符 wc;

  如果 (ps == NULL)
    {
      _REENT_CHECK_MISC(reent);
      ps = &(_REENT_MBRTOC16_STATE(reent));
    }

  如果 (s == NULL)
    retval = __MBTOWC (reent, NULL, "", 1, ps);
  否则 如果 (ps->__count == 0xdc00)
    {
      /* Return stored second half of the surrogate. */
      如果 (pwc)
	*pwc = ps->__value.__wch;
      ps->__count = 0;
      返回 -3;
    }
  否则
    retval = __MBTOWC (reent, &wc, s, n, ps);

  如果 (retval == -1)
    跳转 ilseq;

  如果 (pwc)
    *pwc = wc;
  /* Did we catch the first half of a surrogate? */
  如果 (wc >= 0xd800 && wc <= 0xdbff)
    {
      如果 (n <= (size_t) retval)
	跳转 ilseq;
      整数 r2 = __MBTOWC (reent, &wc, s + retval, n, ps);
      如果 (r2 == -1)
	跳转 ilseq;
      /* Store second half of the surrogate in state, and return the
	 length of the entire multibyte sequence. */
      ps->__count = 0xdc00;
      ps->__value.__wch = wc;
      retval += r2;
    }
  返回 (size_t)retval;

ilseq:
  ps->__count = 0;
  _REENT_ERRNO(reent) = EILSEQ;
  返回 (size_t)(-1);
}

外部 "C" size_t
mbrtoc8 (char8_t *pc8, 常量 字符 *s, size_t n, mbstate_t *ps)
{
  结构体 _reent *reent = _REENT;
  size_t len;
  字符32 wc;

  如果 (ps == NULL)
    {
      _REENT_CHECK_MISC(reent);
      ps = &(_REENT_MBRTOC8_STATE(reent));
    }

  如果 (s == NULL)
    {
      如果 (ps)
	ps->__count = 0;
      返回 1;
    }
  否则 如果 ((ps->__count & 0xff00) == 0xc800)
    {
      /* Return next utf-8 octet in line. */
      整数 idx = ps->__count & 0x3;

      如果 (pc8)
	*pc8 = ps->__value.__wchb[--idx];
      如果 (idx == 0)
	ps->__count = 0;
      返回 -3;
    }
  len = mbrtoc32 (&wc, s, n, ps);
  如果 (len > 0)
    {
      /* octets stored back to front for easier indexing */
      开关 (wc)
	{
	情况 0 ... 0x7f:
	  ps->__value.__wchb[0] = wc;
	  ps->__count = 0;
	  中断;
	情况 0x80 ... 0x7ff:
	  ps->__value.__wchb[1] = 0xc0 | ((wc & 0x7c0) >> 6);
	  ps->__value.__wchb[0] = 0x80 |  (wc &  0x3f);
	  ps->__count = 0xc800 | 1;
	  中断;
	情况 0x800 ... 0xffff:
	  ps->__value.__wchb[2] = 0xe0 | ((wc & 0xf000) >> 12);
	  ps->__value.__wchb[1] = 0x80 | ((wc &  0xfc0) >> 6);
	  ps->__value.__wchb[0] = 0x80 |  (wc &   0x3f);
	  ps->__count = 0xc800 | 2;
	  中断;
	情况 0x10000 ... 0x10ffff:
	  ps->__value.__wchb[3] = 0xf0 | ((wc & 0x1c0000) >> 18);
	  ps->__value.__wchb[2] = 0x80 | ((wc &  0x3f000) >> 12);
	  ps->__value.__wchb[1] = 0x80 | ((wc &    0xfc0) >> 6);
	  ps->__value.__wchb[0] = 0x80 |  (wc &     0x3f);
	  ps->__count = 0xc800 | 3;
	  中断;
	默认:
	  ps->__count = 0;
	  _REENT_ERRNO(reent) = EILSEQ;
	  返回 (size_t)(-1);
	}
      如果 (pc8)
	*pc8 = ps->__value.__wchb[ps->__count & 0x3];
    }
  返回 len;
}

外部 "C" size_t
mbsnrtowci(wint_t *dst, 常量 字符 **src, size_t nms, size_t len, mbstate_t *ps)
{
  wint_t *ptr = dst;
  常量 字符 *tmp_src;
  size_t max;
  size_t count = 0;
  size_t bytes;

  如果 (dst == NULL)
    {
      /* Ignore original len value and do not alter src pointer if the
         dst pointer is NULL.  */
      len = (size_t)-1;
      tmp_src = *src;
      src = &tmp_src;
    }
  max = len;
  当 (len > 0)
    {
      bytes = mbrtowi (ptr, *src, MB_CUR_MAX, ps);
      如果 (bytes > 0)
        {
          *src += bytes;
          nms -= bytes;
          ++count;
          ptr = (dst == NULL) ? NULL : ptr + 1;
          --len;
        }
      否则 如果 (bytes == 0)
        {
          *src = NULL;
          返回 count;
        }
      否则
        {
	  /* Deviation from standard: If the input is broken, the output
	     will be broken.  I. e., we just copy the current byte over
	     into the wint_t destination and try to pick up on the next
	     byte.  This is in line with the way fnmatch works. */
          ps->__count = 0;
          如果 (dst)
	    {
	      *ptr++ = (常量 wint_t) *(*src)++;
	      ++count;
	      --nms;
	      --len;
	    }
        }
    }
  返回 (size_t) max;
}

/* The SJIS, JIS and eucJP conversion in newlib does not use UTF as
   wchar_t character representation.  That's unfortunate for us since
   we require UTF for the OS.  What we do here is to have our own
   implementation of the base functions for the conversion using
   the MulitByteToWideChar/WideCharToMultiByte functions. */

/* FIXME: We can't support JIS (ISO-2022-JP) at all right now.  It's a
   stateful charset encoding.  The translation from mbtowc to
   MulitByteToWideChar is quite complex.  Given that we support SJIS and
   eucJP, the both most used Japanese charset encodings, this shouldn't
   be such a big problem. */

/* GBK, GB18030, eucKR, and Big5 conversions are not available so far
   in newlib. */

静态 整数
__db_wctomb (结构体 _reent *r, 字符 *s, 宽字符 wchar, UINT cp)
{
  如果 (s == NULL)
    返回 0;

  如果 (wchar < 0x80)
    {
      *s = (字符) wchar;
      返回 1;
    }

  BOOL def_used = 假;
  整数 ret = WideCharToMultiByte (cp, WC_NO_BEST_FIT_CHARS, &wchar, 1, s,
				 2, NULL, &def_used);
  如果 (ret > 0 && !def_used)
    返回 ret;

  _REENT_ERRNO(r) = EILSEQ;
  返回 -1;
}

外部 "C" 整数
__sjis_wctomb (结构体 _reent *r, 字符 *s, 宽字符 wchar, mbstate_t *state)
{
  返回 __db_wctomb (r,s, wchar, 932);
}

外部 "C" 整数
__eucjp_wctomb (结构体 _reent *r, 字符 *s, 宽字符 wchar, mbstate_t *state)
{
  /* Unfortunately, the Windows eucJP codepage 20932 is not really 100%
     compatible to eucJP.  It's a cute approximation which makes it a
     doublebyte codepage.
     The JIS-X-0212 three byte codes (0x8f,0xa1-0xfe,0xa1-0xfe) are folded
     into two byte codes as follows: The 0x8f is stripped, the next byte is
     taken as is, the third byte is mapped into the lower 7-bit area by
     masking it with 0x7f.  So, for instance, the eucJP code 0x8f,0xdd,0xf8
     becomes 0xdd,0x78 in CP 20932.

     To be really eucJP compatible, we have to map the JIS-X-0212 characters
     between CP 20932 and eucJP ourselves. */
  如果 (s == NULL)
    返回 0;

  如果 (wchar < 0x80)
    {
      *s = (字符) wchar;
      返回 1;
    }

  BOOL def_used = 假;
  整数 ret = WideCharToMultiByte (20932, WC_NO_BEST_FIT_CHARS, &wchar, 1, s,
				 3, NULL, &def_used);
  如果 (ret > 0 && !def_used)
    {
      /* CP20932 representation of JIS-X-0212 character? */
      如果 (ret == 2 && (无符号 字符) s[1] <= 0x7f)
	{
	  /* Yes, convert to eucJP three byte sequence */
	  s[2] = s[1] | 0x80;
	  s[1] = s[0];
	  s[0] = 0x8f;
	  ++ret;
	}
      返回 ret;
    }

  _REENT_ERRNO(r) = EILSEQ;
  返回 -1;
}

外部 "C" 整数
__gbk_wctomb (结构体 _reent *r, 字符 *s, 宽字符 wchar, mbstate_t *state)
{
  返回 __db_wctomb (r,s, wchar, 936);
}

外部 "C" 整数
__gb18030_wctomb (结构体 _reent *r, 字符 *s, 宽字符 wchar, mbstate_t *state)
{
  整数 ret;
  宽字符 wres[2];

  如果 (s == NULL)
    返回 0;

  如果 (state->__count == 0)
    {
      如果 (wchar <= 0x7f)
	{
	  *s = (字符) wchar;
	  返回 1;
	}

      如果 (wchar >= 0xd800 && wchar <= 0xdbff)
	{
	  /* First half of a surrogate pair */
	  state->__count = 18030;
	  state->__value.__wch = wchar;
	  返回 0;
	}
      ret = WideCharToMultiByte (54936, WC_ERR_INVALID_CHARS, &wchar, 1, s,
				 4, NULL, NULL);
      如果 (ret > 0)
	返回 ret;
      跳转 ilseq;
    }
  否则 如果 (state->__count == 18030 && state->__value.__wch >= 0xd800
	   && state->__value.__wch <= 0xdbff)
    {
      如果 (wchar >= 0xdc00 && wchar <= 0xdfff)
	{
	  /* Create multibyte sequence from full surrogate pair. */
	  wres[0] = state->__value.__wch;
	  wres[1] = wchar;
	  ret = WideCharToMultiByte (54936, WC_ERR_INVALID_CHARS, wres, 2, s, 4,
				     NULL, NULL);
	  如果 (ret > 0)
	    {
	      state->__count = 0;
	      返回 ret;
	    }
	}
ilseq:
      _REENT_ERRNO(r) = EILSEQ;
      返回 -1;
    }
  _REENT_ERRNO(r) = EINVAL;
  返回 -1;
}

外部 "C" 整数
__kr_wctomb (结构体 _reent *r, 字符 *s, 宽字符 wchar, mbstate_t *state)
{
  返回 __db_wctomb (r,s, wchar, 949);
}

外部 "C" 整数
__big5_wctomb (结构体 _reent *r, 字符 *s, 宽字符 wchar, mbstate_t *state)
{
  返回 __db_wctomb (r,s, wchar, 950);
}

静态 整数
__db_mbtowc (结构体 _reent *r, 宽字符 *pwc, 常量 字符 *s, size_t n, UINT cp,
	     mbstate_t *state)
{
  宽字符 dummy;
  整数 ret;

  如果 (s == NULL)
    返回 0;  /* not state-dependent */

  如果 (n == 0)
    返回 -2;

  如果 (pwc == NULL)
    pwc = &dummy;

  如果 (state->__count == 0)
    {
      如果 (*(无符号 字符 *) s < 0x80)
	{
	  *pwc = *(无符号 字符 *) s;
	  返回 *s ? 1 : 0;
	}
      size_t cnt = MIN (n, 2);
      ret = MultiByteToWideChar (cp, MB_ERR_INVALID_CHARS, s, cnt, pwc, 1);
      如果 (ret)
	返回 cnt;
      如果 (n == 1)
	{
	  state->__count = n;
	  state->__value.__wchb[0] = *s;
	  返回 -2;
	}
      /* These Win32 functions are really crappy.  Assuming n is 2 but the
	 first byte is a singlebyte charcode, the function does not convert
	 that byte and return 1, rather it just returns 0.  So, what we do
	 here is to check if the first byte returns a valid value... */
      否则 如果 (MultiByteToWideChar (cp, MB_ERR_INVALID_CHARS, s, 1, pwc, 1))
	返回 1;
      _REENT_ERRNO(r) = EILSEQ;
      返回 -1;
    }
  state->__value.__wchb[state->__count] = *s;
  ret = MultiByteToWideChar (cp, MB_ERR_INVALID_CHARS,
			     (常量 字符 *) state->__value.__wchb, 2, pwc, 1);
  如果 (!ret)
    {
      _REENT_ERRNO(r) = EILSEQ;
      返回 -1;
    }
  state->__count = 0;
  返回 1;
}

外部 "C" 整数
__sjis_mbtowc (结构体 _reent *r, 宽字符 *pwc, 常量 字符 *s, size_t n,
	       mbstate_t *state)
{
  返回 __db_mbtowc (r, pwc, s, n, 932, state);
}

外部 "C" 整数
__eucjp_mbtowc (结构体 _reent *r, 宽字符 *pwc, 常量 字符 *s, size_t n,
		mbstate_t *state)
{
  /* See comment in __eucjp_wctomb above. */
  宽字符 dummy;
  整数 ret = 0;

  如果 (s == NULL)
    返回 0;  /* not state-dependent */

  如果 (n == 0)
    返回 -2;

  如果 (pwc == NULL)
    pwc = &dummy;

  如果 (state->__count == 0)
    {
      如果 (*(无符号 字符 *) s < 0x80)
	{
	  *pwc = *(无符号 字符 *) s;
	  返回 *s ? 1 : 0;
	}
      如果 (*(无符号 字符 *) s == 0x8f)	/* JIS-X-0212 lead byte? */
	{
	  /* Yes.  Store sequence in mbstate and handle in the __count != 0
	     case at the end of the function. */
	  size_t i;
	  循环 (i = 0; i < 3 && i < n; i++)
	    state->__value.__wchb[i] = s[i];
	  如果 ((state->__count = i) < 3)	/* Incomplete sequence? */
	    返回 -2;
	  ret = 3;
	  跳转 jis_x_0212;
	}
      size_t cnt = MIN (n, 2);
      如果 (MultiByteToWideChar (20932, MB_ERR_INVALID_CHARS, s, cnt, pwc, 1))
	返回 cnt;
      如果 (n == 1)
	{
	  state->__count = 1;
	  state->__value.__wchb[0] = *s;
	  返回 -2;
	}
      否则 如果 (MultiByteToWideChar (20932, MB_ERR_INVALID_CHARS, s, 1, pwc, 1))
	返回 1;
      _REENT_ERRNO(r) = EILSEQ;
      返回 -1;
    }
  state->__value.__wchb[state->__count++] = *s;
  ret = 1;
jis_x_0212:
  如果 (state->__value.__wchb[0] == 0x8f)
    {
      如果 (state->__count == 2)
	{
	  如果 (n == 1)
	    返回 -2;
	  state->__value.__wchb[state->__count] = s[1];
	  ret = 2;
	}
      /* Ok, we have a full JIS-X-0212 sequence in mbstate.  Convert it
	 to the CP 20932 representation and feed it to MultiByteToWideChar. */
      state->__value.__wchb[0] = state->__value.__wchb[1];
      state->__value.__wchb[1] = state->__value.__wchb[2] & 0x7f;
    }
  如果 (!MultiByteToWideChar (20932, MB_ERR_INVALID_CHARS,
			    (常量 字符 *) state->__value.__wchb, 2, pwc, 1))
    {
      _REENT_ERRNO(r) = EILSEQ;
      返回 -1;
    }
  state->__count = 0;
  返回 ret;
}

外部 "C" 整数
__gbk_mbtowc (结构体 _reent *r, 宽字符 *pwc, 常量 字符 *s, size_t n,
	      mbstate_t *state)
{
  返回 __db_mbtowc (r, pwc, s, n, 936, state);
}

外部 "C" 整数
__gb18030_mbtowc (结构体 _reent *r, 宽字符 *pwc, 常量 字符 *s, size_t n,
		  mbstate_t *state)
{
  宽字符 wres[2], dummy;
  无符号 字符 ch;
  整数 ret, len, ocount;
  size_t ncopy;

  如果 (state->__count < 0 || (state->__count > (整数) 大小 state->__value.__wchb
			     && state->__count != 18030))
    {
      errno = EINVAL;
      返回 -1;
    }

  如果 (s == NULL)
    {
      s = "";
      n = 1;
      pwc = NULL;
    }

  如果 (state->__count == 18030)
    {
      /* Return second half of the surrogate pair */
      *pwc = state->__value.__wch;
      state->__count = 0;
      返回 1;
    }

  ncopy = MIN (MIN (n, MB_CUR_MAX),
	       大小 state->__value.__wchb - state->__count);
  memcpy (state->__value.__wchb + state->__count, s, ncopy);
  ocount = state->__count;
  state->__count += ncopy;
  s = (字符 *) state->__value.__wchb;
  n = state->__count;

  如果 (n == 0) /* Incomplete multibyte sequence */
    返回 -2;

  如果 (!pwc)
    pwc = &dummy;

  /* Check if input is a valid GB18030 char (per FreeBSD):
   * Single byte:         [00-7f]
   * Two byte:            [81-fe][40-7e,80-fe]
   * Four byte:           [81-fe][30-39][81-fe][30-39]
   */
  ch = *(无符号 字符 *) s;
  如果 (ch <= 0x7f)
    {
      *pwc = ch;
      state->__count = 0;
      返回 ch ? 1 : 0;
    }
  如果 (ch >= 0x81 && ch <= 0xfe)
    {
      如果 (n < 2)
	返回 -2;
      ch = (无符号 字符) s[1];
      如果 ((ch >= 0x40 && ch <= 0x7e) || (ch >= 0x80 && ch <= 0xfe))
	len = 2;
      否则 如果 (ch >= 0x30 && ch <= 0x39)
	{
	  如果 (n < 3)
	    返回 -2;
	  ch = (无符号 字符) s[2];
	  如果 (ch < 0x81 || ch > 0xfe)
	    跳转 ilseq;
	  如果 (n < 4)
	    返回 -2;
	  ch = (无符号 字符) s[3];
	  如果 (ch < 0x30 || ch > 0x39)
	    跳转 ilseq;
	  len = 4;
	}
      否则
	跳转 ilseq;
    }
  否则
    跳转 ilseq;
  ret = MultiByteToWideChar (54936, MB_ERR_INVALID_CHARS, s, len, wres, 2);
  如果 (ret)
    {
      *pwc = wres[0];
      如果 (ret == 2)
	{
	  /* Surrogate pair. Store second half for later and return
	     first half. Return real count - 1, return 1 when the second
	     half of the pair is returned in the next run. */
	  state->__count = 18030;
	  state->__value.__wch = wres[1];
	  --len;
	}
      否则
	state->__count = 0;
      返回 len - ocount;
    }
ilseq:
  _REENT_ERRNO(r) = EILSEQ;
  返回 -1;
}

外部 "C" 整数
__kr_mbtowc (结构体 _reent *r, 宽字符 *pwc, 常量 字符 *s, size_t n,
	     mbstate_t *state)
{
  返回 __db_mbtowc (r, pwc, s, n, 949, state);
}

外部 "C" 整数
__big5_mbtowc (结构体 _reent *r, 宽字符 *pwc, 常量 字符 *s, size_t n,
	       mbstate_t *state)
{
  返回 __db_mbtowc (r, pwc, s, n, 950, state);
}

/* Our own sys_wcstombs/sys_mbstowcs functions differ from the
   wcstombs/mbstowcs API in three ways:

   - The UNICODE private use area is used in filenames to specify
     characters not allowed in Windows filenames ('*', '?', etc).
     The sys_wcstombs converts characters in the private use area
     back to the corresponding ASCII chars.

   - If a wide character in a filename has no representation in the current
     multibyte charset, then usually you wouldn't be able to access the
     file.  To fix this problem, sys_wcstombs creates a replacement multibyte
     sequences for the non-representable wide-char.  The sequence starts with
     an ASCII CAN (0x18, Ctrl-X), followed by the UTF-8 representation of the
     character.  The sys_(cp_)mbstowcs function detects ASCII CAN characters
     in the input multibyte string and converts the following multibyte
     sequence in by treating it as an UTF-8 char.  If that fails, the ASCII
     CAN was probably standalone and it gets just copied over as ASCII CAN.

   - Three cases have to be distinguished for the return value:

     - dst == NULL; len is ignored, the return value is the number of bytes
       required for the string without the trailing NUL, just like the return
       value of the wcstombs function.

     - dst != NULL, len == (size_t) -1; the return value is the size in bytes
       of the destination string without the trailing NUL.  If the incoming
       wide char string was not NUL-terminated, the target string won't be
       NUL-terminated either.

     - dst != NULL; len != (size_t) -1; the return value is the size in bytes
       of the destination string without the trailing NUL.  The target string
       will be NUL-terminated, no matter what.  If the result is truncated due
       to buffer size, it's a bug in Cygwin and the buffer in the calling
       function should be raised.
*/
size_t
_sys_wcstombs (字符 *dst, size_t len, 常量 宽字符 *src, size_t nwc,
	       布尔类型 is_path)
{
  字符 buf[10];
  字符 *ptr = dst;
  宽字符 *pwcs = (宽字符 *) src;
  size_t n = 0;
  mbstate_t ps;
  save_errno save;
  wctomb_p f_wctomb = __WCTOMB;

  如果 (f_wctomb == __ascii_wctomb)
    f_wctomb = __utf8_wctomb;
  memset (&ps, 0, 大小 ps);
  如果 (dst == NULL)
    len = (size_t) -1;
  当 (n < len && nwc-- > 0)
    {
      宽字符 pw = *pwcs;
      整数 bytes;
      无符号 字符 cwc;

      /* Convert UNICODE private use area.  Reverse functionality for the
	 ASCII area <= 0x7f (only for path names) is transform_chars above.

	 Reverse functionality for invalid bytes in a multibyte sequence is
	 in _sys_mbstowcs below.

	 FIXME? The conversion of invalid bytes from the private use area
	 like we do here is not actually necessary.  If we skip it, the
	 generated multibyte string is not identical to the original multibyte
	 string, but it's equivalent in the sense, that another mbstowcs will
	 generate the same wide-char string.  It would also be identical to
	 the same string converted by wcstombs.  And while the original
	 multibyte string can't be converted by mbstowcs, this string can. */
      如果 (is_path && (pw & 0xff00) == 0xf000
	  && (((cwc = (pw & 0xff)) <= 0x7f && tfx_rev_chars[cwc] >= 0xf000)
	      || (cwc >= 0x80 && MB_CUR_MAX > 1)))
	{
	  buf[0] = (字符) cwc;
	  bytes = 1;
	}
      否则
	{
	  bytes = f_wctomb (_REENT, buf, pw, &ps);
	  如果 (bytes == -1 && f_wctomb != __utf8_wctomb)
	    {
	      /* Convert chars invalid in the current codepage to a sequence
		 ASCII CAN; UTF-8 representation of invalid char. */
	      buf[0] = 0x18; /* ASCII CAN */
	      bytes = __utf8_wctomb (_REENT, buf + 1, pw, &ps);
	      如果 (bytes == -1)
		{
		  ++pwcs;
		  ps.__count = 0;
		  继续;
		}
	      ++bytes; /* Add the ASCII CAN to the byte count. */
	      如果 (ps.__count == -4 && nwc > 0)
		{
		  /* First half of a surrogate pair. */
		  ++pwcs;
		  如果 ((*pwcs & 0xfc00) != 0xdc00) /* Invalid second half. */
		    {
		      ++pwcs;
		      ps.__count = 0;
		      继续;
		    }
		  bytes += __utf8_wctomb (_REENT, buf + bytes, *pwcs, &ps);
		  nwc--;
		}
	    }
	}
      如果 (n + bytes <= len)
	{
	  如果 (dst)
	    {
	      循环 (整数 i = 0; i < bytes; ++i)
		*ptr++ = buf[i];
	    }
	  如果 (*pwcs++ == 0x00)
	    中断;
	  n += bytes;
	}
      否则
	中断;
    }
  如果 (n && dst && len != (size_t) -1)
    {
      n = (n < len) ? n : len - 1;
      dst[n] = '\0';
    }

  返回 n;
}

/* Allocate a buffer big enough for the string, always including the
   terminating '\0'.  The buffer pointer is returned in *dst_p, the return
   value is the number of bytes written to the buffer, as usual.
   The "type" argument determines where the resulting buffer is stored.
   It's either one of the cygheap_types values, or it's "HEAP_NOTHEAP".
   In the latter case the allocation uses simple calloc.

   Note that this code is shared by cygserver (which requires it via
   __small_vsprintf) and so when built there plain calloc is the
   only choice.  */
size_t
_sys_wcstombs_alloc (字符 **dst_p, 整数 type, 常量 宽字符 *src, size_t nwc,
		布尔类型 is_path)
{
  size_t ret;

  ret = _sys_wcstombs (NULL, (size_t) -1, src, nwc, is_path);
  如果 (ret > 0)
    {
      size_t dlen = ret + 1;

      如果 (type == HEAP_NOTHEAP)
	*dst_p = (字符 *) calloc (dlen, 大小 (字符));
      否则
	*dst_p = (字符 *) ccalloc ((cygheap_types) type, dlen, 大小 (字符));
      如果 (!*dst_p)
	返回 0;
      ret = _sys_wcstombs (*dst_p, dlen, src, nwc, is_path);
    }
  返回 ret;
}

/* _sys_mbstowcs is actually most of the time called as sys_mbstowcs with
   a 0 codepage.  If cp is not 0, the codepage is evaluated and used for the
   conversion.  This is so that fhandler_console can switch to an alternate
   charset, which is the charset returned by GetConsoleCP ().  Most of the
   time this is used for box and line drawing characters. */
size_t
_sys_mbstowcs (mbtowc_p f_mbtowc, 宽字符 *dst, size_t dlen, 常量 字符 *src,
	       size_t nms)
{
  宽字符 *ptr = dst;
  无符号 常量 字符 *pmbs = (无符号 常量 字符 *) src;
  无符号 常量 字符 *got_high_surrogate = NULL;
  size_t count = 0;
  size_t len = dlen;
  整数 bytes;
  mbstate_t ps;
  save_errno save;

  memset (&ps, 0, 大小 ps);
  如果 (dst == NULL)
    len = (size_t)-1;
  当 (len > 0 && nms > 0)
    {
      /* ASCII CAN handling. */
      如果 (*pmbs == 0x18)
	{
	  /* Sanity check: If this is a lead CAN byte for a following UTF-8
	     sequence, there must be at least two more bytes left, and the
	     next byte must be a valid UTF-8 start byte.  If the charset
	     isn't UTF-8 anyway, try to convert the following bytes as UTF-8
	     sequence. */
	  如果 (nms > 2 && pmbs[1] >= 0xc2 && pmbs[1] <= 0xf4
	      && f_mbtowc != __utf8_mbtowc)
	    {
	      bytes = __utf8_mbtowc (_REENT, ptr, (常量 字符 *) pmbs + 1,
				     nms - 1, &ps);
	      如果 (bytes < 0)
		{
		  /* Invalid UTF-8 sequence?  Treat the ASCII CAN character as
		     stand-alone ASCII CAN char. */
		  bytes = 1;
		  如果 (dst)
		    *ptr = 0x18;
		  memset (&ps, 0, 大小 ps);
		}
	      否则
		{
		  ++bytes; /* Count CAN byte */
		  如果 (bytes > 1 && ps.__count == 4)
		    {
		      /* First half of a surrogate. */
		      宽字符 *ptr2 = dst ? ptr + 1 : NULL;
		      整数 bytes2 = __utf8_mbtowc (_REENT, ptr2,
						  (常量 字符 *) pmbs + bytes,
						  nms - bytes, &ps);
		      如果 (bytes2 < 0)
			memset (&ps, 0, 大小 ps);
		      否则
			{
			  bytes += bytes2;
			  ++count;
			  ptr = dst ? ptr + 1 : NULL;
			  --len;
			}
		    }
		}
	    }
	  /* Otherwise it's just a simple ASCII CAN. */
	  否则
	    {
	      bytes = 1;
	      如果 (dst)
		*ptr = 0x18;
	    }
	}
      否则 如果 ((bytes = f_mbtowc (_REENT, ptr, (常量 字符 *) pmbs, nms,
				  &ps)) < 0)
	{
	  /* The technique is based on a discussion here:
	     http://www.mail-archive.com/linux-utf8@nl.linux.org/msg00080.html

	     Invalid bytes in a multibyte sequence are converted to
	     the private use area which is already used to store ASCII
	     chars invalid in Windows filenames.  This technique allows
	     to store them in a symmetric way. */

	  /* Special case high surrogate: if we already converted the first
	     3 bytes of a sequence to a high surrogate, and only then encounter
	     a non-matching forth byte, the sequence is simply cut short.  In
	     that case not the currently handled 4th byte is the invalid
	     sequence, but the 3 bytes converted to the high surrogate.  So we
	     have to backtrack to the high surrogate and convert it to a
	     sequence of bytes in the private use area.  Next, reset the
	     mbstate and retry to convert starting at the current byte. */
	  如果 (got_high_surrogate)
	    {
	      如果 (dst)
		{
		  --ptr;
		  *ptr++ = L'\xf000' | *got_high_surrogate++;
		  /* we know len > 0 at this point */
		  *ptr++ = L'\xf000' | *got_high_surrogate++;
		}
	      --len;
	      如果 (len > 0)
		{
		  如果 (dst)
		    *ptr++ = L'\xf000' | *got_high_surrogate++;
		  --len;
		}
	      count += 2; /* Actually 3, but we already counted one when
			     generating the high surrogate. */
	      memset (&ps, 0, 大小 ps);
	      继续;
	    }
	  /* Never convert ASCII NUL */
	  如果 (*pmbs)
	    {
	      bytes = 1;
	      如果 (dst)
		*ptr = L'\xf000' | *pmbs;
	    }
	  memset (&ps, 0, 大小 ps);
	}

      got_high_surrogate = NULL;
      如果 (bytes > 0)
	{
	  /* Check if we got the high surrogate from a UTF-8 4 byte sequence.
	     This is used above to handle an invalid 4 byte sequence cut short
	     at byte 3. */
	  /* FIXME: do we need an equivalent check for gb18030? */
	  如果 (bytes == 3 && ps.__count == 4 && f_mbtowc == __utf8_mbtowc)
	    got_high_surrogate = pmbs;

	  pmbs += bytes;
	  nms -= bytes;
	  ++count;
	  ptr = dst ? ptr + 1 : NULL;
	  --len;
	}
      否则
	{
	  如果 (bytes == 0)
	    ++count;
	  中断;
	}
    }

  如果 (count && dst)
    {
      count = (count < dlen) ? count : dlen - 1;
      dst[count] = L'\0';
    }

  返回 count;
}

/* Same as sys_wcstombs_alloc, just backwards. */
size_t
sys_mbstowcs_alloc (宽字符 **dst_p, 整数 type, 常量 字符 *src, size_t nms)
{
  size_t ret;

  ret = sys_mbstowcs (NULL, (size_t) -1, src, nms);
  如果 (ret > 0)
    {
      size_t dlen = ret + 1;

      如果 (type == HEAP_NOTHEAP)
	*dst_p = (宽字符 *) calloc (dlen, 大小 (宽字符));
      否则
	*dst_p = (宽字符 *) ccalloc ((cygheap_types) type, dlen,
				      大小 (宽字符));
      如果 (!*dst_p)
	返回 0;
      ret = sys_mbstowcs (*dst_p, dlen, src, nms);
    }
  返回 ret;
}

/* Copy string, until c or <nul> is encountered.
   NUL-terminate the destination string (s1).
   Return pointer to terminating byte in dst string.  */
字符 *
strccpy (字符 *__restrict s1, 常量 字符 **__restrict s2, 字符 c)
{
  当 (**s2 && **s2 != c)
    *s1++ = *((*s2)++);
  *s1 = 0;

  返回 s1;
}

常量 无符号 字符 case_folded_lower[] = {
   0,   1,   2,   3,   4,   5,   6,   7,   8,   9,  10,  11,  12,  13,  14,  15,
  16,  17,  18,  19,  20,  21,  22,  23,  24,  25,  26,  27,  28,  29,  30,  31,
  32, '!', '"', '#', '$', '%', '&',  39, '(', ')', '*', '+', ',', '-', '.', '/',
 '0', '1', '2', '3', '4', '5', '6', '7', '8', '9', ':', ';', '<', '=', '>', '?',
 '@', 'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 'i', 'j', 'k', 'l', 'm', 'n', 'o',
 'p', 'q', 'r', 's', 't', 'u', 'v', 'w', 'x', 'y', 'z', '[',  92, ']', '^', '_',
 '`', 'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 'i', 'j', 'k', 'l', 'm', 'n', 'o',
 'p', 'q', 'r', 's', 't', 'u', 'v', 'w', 'x', 'y', 'z', '{', '|', '}', '~', 127,
 128, 129, 130, 131, 132, 133, 134, 135, 136, 137, 138, 139, 140, 141, 142, 143,
 144, 145, 146, 147, 148, 149, 150, 151, 152, 153, 154, 155, 156, 157, 158, 159,
 160, 161, 162, 163, 164, 165, 166, 167, 168, 169, 170, 171, 172, 173, 174, 175,
 176, 177, 178, 179, 180, 181, 182, 183, 184, 185, 186, 187, 188, 189, 190, 191,
 192, 193, 194, 195, 196, 197, 198, 199, 200, 201, 202, 203, 204, 205, 206, 207,
 208, 209, 210, 211, 212, 213, 214, 215, 216, 217, 218, 219, 220, 221, 222, 223,
 224, 225, 226, 227, 228, 229, 230, 231, 232, 233, 234, 235, 236, 237, 238, 239,
 240, 241, 242, 243, 244, 245, 246, 247, 248, 249, 250, 251, 252, 253, 254, 255
};

常量 无符号 字符 case_folded_upper[] = {
   0,   1,   2,   3,   4,   5,   6,   7,   8,   9,  10,  11,  12,  13,  14,  15,
  16,  17,  18,  19,  20,  21,  22,  23,  24,  25,  26,  27,  28,  29,  30,  31,
  32, '!', '"', '#', '$', '%', '&',  39, '(', ')', '*', '+', ',', '-', '.', '/',
 '0', '1', '2', '3', '4', '5', '6', '7', '8', '9', ':', ';', '<', '=', '>', '?',
 '@', 'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J', 'K', 'L', 'M', 'N', 'O',
 'P', 'Q', 'R', 'S', 'T', 'U', 'V', 'W', 'X', 'Y', 'Z', '[',  92, ']', '^', '_',
 '`', 'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J', 'K', 'L', 'M', 'N', 'O',
 'P', 'Q', 'R', 'S', 'T', 'U', 'V', 'W', 'X', 'Y', 'Z', '{', '|', '}', '~', 127,
 128, 129, 130, 131, 132, 133, 134, 135, 136, 137, 138, 139, 140, 141, 142, 143,
 144, 145, 146, 147, 148, 149, 150, 151, 152, 153, 154, 155, 156, 157, 158, 159,
 160, 161, 162, 163, 164, 165, 166, 167, 168, 169, 170, 171, 172, 173, 174, 175,
 176, 177, 178, 179, 180, 181, 182, 183, 184, 185, 186, 187, 188, 189, 190, 191,
 192, 193, 194, 195, 196, 197, 198, 199, 200, 201, 202, 203, 204, 205, 206, 207,
 208, 209, 210, 211, 212, 213, 214, 215, 216, 217, 218, 219, 220, 221, 222, 223,
 224, 225, 226, 227, 228, 229, 230, 231, 232, 233, 234, 235, 236, 237, 238, 239,
 240, 241, 242, 243, 244, 245, 246, 247, 248, 249, 250, 251, 252, 253, 254, 255
};

常量 字符 isalpha_array[] = {
   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
   0,0x20,0x20,0x20,0x20,0x20,0x20,0x20,0x20,0x20,0x20,0x20,0x20,0x20,0x20,0x20,
0x20,0x20,0x20,0x20,0x20,0x20,0x20,0x20,0x20,0x20,0x20,   0,   0,   0,   0,   0,
   0,0x20,0x20,0x20,0x20,0x20,0x20,0x20,0x20,0x20,0x20,0x20,0x20,0x20,0x20,0x20,
0x20,0x20,0x20,0x20,0x20,0x20,0x20,0x20,0x20,0x20,0x20,   0,   0,   0,   0,   0,
   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0
};

外部 "C" 整数
cygwin_wcscasecmp (常量 宽字符 *ws, 常量 宽字符 *wt)
{
  UNICODE_STRING us, ut;

  RtlInitUnicodeString (&us, ws);
  RtlInitUnicodeString (&ut, wt);
  返回 RtlCompareUnicodeString (&us, &ut, TRUE);
}

外部 "C" 整数
cygwin_wcsncasecmp (常量 宽字符  *ws, 常量 宽字符 *wt, size_t n)
{
  UNICODE_STRING us, ut;
  size_t ls = 0, lt = 0;

  当 (ws[ls] && ls < n)
    ++ls;
  RtlInitCountedUnicodeString (&us, ws, ls * 大小 (WCHAR));
  当 (wt[lt] && lt < n)
    ++lt;
  RtlInitCountedUnicodeString (&ut, wt, lt * 大小 (WCHAR));
  返回 RtlCompareUnicodeString (&us, &ut, TRUE);
}

外部 "C" 整数
cygwin_strcasecmp (常量 字符 *cs, 常量 字符 *ct)
{
  UNICODE_STRING us, ut;
  ULONG len, ulen;

  len = strlen (cs) + 1;
  ulen = len * 大小 (WCHAR);
  RtlInitEmptyUnicodeString (&us, (PWCHAR) alloca (ulen), ulen);
  us.Length = sys_mbstowcs (us.Buffer, len, cs) * 大小 (WCHAR);

  len = strlen (ct) + 1;
  ulen = len * 大小 (WCHAR);
  RtlInitEmptyUnicodeString (&ut, (PWCHAR) alloca (ulen), ulen);
  ut.Length = sys_mbstowcs (ut.Buffer, len, ct) * 大小 (WCHAR);

  返回 RtlCompareUnicodeString (&us, &ut, TRUE);
}

外部 "C" 整数
cygwin_strncasecmp (常量 字符 *cs, 常量 字符 *ct, size_t n)
{
  UNICODE_STRING us, ut;
  ULONG ulen;
  size_t ls = 0, lt = 0;

  当 (cs[ls] && ls < n)
    ++ls;
  ulen = (ls + 1) * 大小 (WCHAR);
  RtlInitEmptyUnicodeString (&us, (PWCHAR) alloca (ulen), ulen);
  us.Length = sys_mbstowcs (us.Buffer, ls + 1, cs, ls) * 大小 (WCHAR);

  当 (ct[lt] && lt < n)
    ++lt;
  ulen = (lt + 1) * 大小 (WCHAR);
  RtlInitEmptyUnicodeString (&ut, (PWCHAR) alloca (ulen), ulen);
  ut.Length = sys_mbstowcs (ut.Buffer, lt + 1, ct, lt)  * 大小 (WCHAR);

  返回 RtlCompareUnicodeString (&us, &ut, TRUE);
}

外部 "C" 字符 *
strlwr (字符 *string)
{
  UNICODE_STRING us;
  size_t len = (strlen (string) + 1) * 大小 (WCHAR);

  us.MaximumLength = len; us.Buffer = (PWCHAR) alloca (len);
  us.Length = sys_mbstowcs (us.Buffer, len, string) * 大小 (WCHAR)
	      - 大小 (WCHAR);
  RtlDowncaseUnicodeString (&us, &us, FALSE);
  sys_wcstombs (string, len / 大小 (WCHAR), us.Buffer);
  返回 string;
}

外部 "C" 字符 *
strupr (字符 *string)
{
  UNICODE_STRING us;
  size_t len = (strlen (string) + 1) * 大小 (WCHAR);

  us.MaximumLength = len; us.Buffer = (PWCHAR) alloca (len);
  us.Length = sys_mbstowcs (us.Buffer, len, string) * 大小 (WCHAR)
	      - 大小 (WCHAR);
  RtlUpcaseUnicodeString (&us, &us, FALSE);
  sys_wcstombs (string, len / 大小 (WCHAR), us.Buffer);
  返回 string;
}

/* backslashify: Convert all forward slashes in src path to back slashes
   in dst path.  Add a trailing slash to dst when trailing_slash_p arg
   is set to 1. */

空
backslashify (常量 字符 *src, 字符 *dst, 布尔类型 trailing_slash_p)
{
  常量 字符 *start = src;

  当 (*src)
    {
      如果 (*src == '/')
	*dst++ = '\\';
      否则
	*dst++ = *src;
      ++src;
    }
  如果 (trailing_slash_p
      && src > start
      && !isdirsep (src[-1]))
    *dst++ = '\\';
  *dst++ = 0;
}

/* slashify: Convert all back slashes in src path to forward slashes
   in dst path.  Add a trailing slash to dst when trailing_slash_p arg
   is set to 1. */

空
slashify (常量 字符 *src, 字符 *dst, 布尔类型 trailing_slash_p)
{
  常量 字符 *start = src;

  当 (*src)
    {
      如果 (*src == '\\')
	*dst++ = '/';
      否则
	*dst++ = *src;
      ++src;
    }
  如果 (trailing_slash_p
      && src > start
      && !isdirsep (src[-1]))
    *dst++ = '/';
  *dst++ = 0;
}

静态 WCHAR hex_wchars[] = L"0123456789abcdef";

NTSTATUS
RtlInt64ToHexUnicodeString (ULONGLONG value, PUNICODE_STRING dest,
			    BOOLEAN append)
{
  USHORT len = append ? dest->Length : 0;
  如果 (dest->MaximumLength - len < 16 * (整数) 大小 (WCHAR))
    返回 STATUS_BUFFER_OVERFLOW;
  宽字符 *end = (PWCHAR) ((PBYTE) dest->Buffer + len);
  PWCHAR p = end + 16;
  当 (p-- > end)
    {
      *p = hex_wchars[value & 0xf];
      value >>= 4;
    }
  dest->Length += 16 * 大小 (WCHAR);
  返回 STATUS_SUCCESS;
}
