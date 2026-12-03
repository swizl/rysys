/* smallprint.cc: small print routines for WIN32

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include "ntdll.h"
#include "sync.h"
#include <stdlib.h>
#include <ctype.h>
#include <wchar.h>

/*
  Meaning of format conversion specifiers.  If 'l' isn't explicitely mentioned,
  it's ignored!

   0       modifier: pad with zero instead of spaces
   0-9     modifier: field length
   +       modifier: always add sign
   l       modifier to d, o, R, u, x, y: 4 byte on 32 bit, 8 byte on 64 bit
   l       modifier to s, S, W: non-ASCII tweaking
   _       modifier: print lower case hex chars a-f instead of A-F

   c       char
   C       WCHAR/wchar_t
   d       signed int, 4 byte
   D       signed long long, 8 byte
   E       GetLastError
   o       octal unsigned int, 4 byte
   O       octal unsigned long long, 8 byte
   p       address
   P       process name
   R       return value, 4 byte.
   s       char *
   S       PUNICODE_STRING
   u       unsigned int, 4 byte
   U       unsigned long long, 8 byte
   W       PWCHAR/wchar_t *
   x       hex unsigned int, 4 byte
   X       hex unsigned long long, 8 byte
   y       0x hex unsigned int, 4 byte
   Y       0x hex unsigned long long, 8 byte
*/

#define LLMASK	(0xffffffffffffffffULL)
#define LMASK	(0xffffffff)

#define rnarg(dst, base, dosign, len, pad) __rn ((dst), (base), (dosign), va_arg (ap, int32_t), len, pad, LMASK)
#define rnargLL(dst, base, dosign, len, pad) __rn ((dst), (base), (dosign), va_arg (ap, uint64_t), len, pad, LLMASK)

静态 常量 字符 hex_str_upper[] = "0123456789ABCDEF";
静态 常量 字符 hex_str_lower[] = "0123456789abcdef";

类 tmpbuf
{
  PWCHAR buf;

公开:
  运算符 WCHAR * ()
  {
    如果 (!buf)
      buf = (PWCHAR) HeapAlloc (GetProcessHeap (), 0,
				NT_MAX_PATH * 大小 (WCHAR));
    返回 buf;
  }
  运算符 字符 * ()  { 返回 (字符 *) ((WCHAR *) *这个); }

  tmpbuf () : buf (NULL) {}
  ~tmpbuf ()
  {
    如果 (buf)
      HeapFree (GetProcessHeap (), 0, buf);
  }
};

静态 字符 *
__rn (字符 *dst, 整数 base, 整数 dosign, 长整型 长整型 val, 整数 len, 整数 pad, 无符号 长整型 长整型 mask)
{
  /* longest number is ULLONG_MAX, 18446744073709551615, 20 digits */
  无符号 长整型 长整型 uval = 0;
  字符 res[20];
  整数 l = 0;
  常量 字符 *hex_str;

  如果 (base < 0)
    {
      base = -base;
      hex_str = hex_str_lower;
    }
  否则
    hex_str = hex_str_upper;

  如果 (dosign && val < 0)
    {
      *dst++ = '-';
      uval = -val;
    }
  否则 如果 (dosign > 0 && val > 0)
    {
      *dst++ = '+';
      uval = val;
    }
  否则
    uval = val;

  uval &= mask;

  做
    {
      res[l++] = hex_str[uval % base];
      uval /= base;
    }
  当 (uval);

  当 (len-- > l)
    *dst++ = pad;

  当 (l > 0)
    *dst++ = res[--l];

  返回 dst;
}

外部 "C" 整数
__small_vsprintf (字符 *dst, 常量 字符 *fmt, va_list ap)
{
  tmpbuf tmp;
  字符 *orig = dst;
  常量 字符 *s;
  PWCHAR w;
  UNICODE_STRING uw, *us;
  整数 base = 0;

  DWORD err = GetLastError ();

  intptr_t Rval = 0;
  当 (*fmt)
    {
      整数 i, n = 0x7fff;
      布尔类型 l_opt = 假;
      /* set to -1 on '_', indicates upper (1)/lower(-1) case */
      整数 h_opt = 1;
      常量 字符 *hex_str = hex_str_upper;
      如果 (*fmt != '%')
	*dst++ = *fmt++;
      否则
	{
	  整数 len = 0;
	  字符 pad = ' ';
	  整数 addsign = -1;

	  开关 (*++fmt)
	  {
	    情况 '+':
	      addsign = 1;
	      fmt++;
	      中断;
	    情况 '%':
	      *dst++ = *fmt++;
	      继续;
	  }

	  循环 (;;)
	    {
	      字符 c = *fmt++;
	      开关 (c)
		{
		情况 '0':
		  如果 (len == 0)
		    {
		      pad = '0';
		      继续;
		    }
		  fallthrough;
		情况 '1' ... '9':
		  len = len * 10 + (c - '0');
		  继续;
		情况 'l':
		  l_opt = 真;
		  继续;
		情况 '_':
		  h_opt = -1;
		  hex_str = hex_str_lower;
		  继续;
		情况 'c':
		  {
		    无符号 字符 c = (va_arg (ap, 整数) & 0xff);
		    如果 (isprint (c) || pad != '0')
		      *dst++ = c;
		    否则
		      {
			*dst++ = '0';
			*dst++ = 'x';
			dst = __rn (dst, h_opt * 16, 0, c, len, pad, LMASK);
		      }
		  }
		  中断;
		情况 'C':
		  {
		    WCHAR wc = (WCHAR) va_arg (ap, 整数);
		    字符 buf[MB_LEN_MAX+1] = "", *c;
		    sys_wcstombs (buf, MB_LEN_MAX+1, &wc, 1);
		    循环 (c = buf; *c; ++c)
		      *dst++ = *c;
		  }
		  中断;
		情况 'E':
		  strcpy (dst, "Win32 error ");
		  dst = __rn (dst + 大小 ("Win32 error"), 10, 0, err, len, pad, LMASK);
		  中断;
		情况 'R':
		  {
		    如果 (l_opt)
		      Rval = va_arg (ap, int64_t);
		    否则
		      Rval = va_arg (ap, int32_t);
		    dst = __rn (dst, 10, addsign, Rval, len, pad, LMASK);
		  }
		  中断;
		情况 'd':
		  base = 10;
		  如果 (l_opt)
		    跳转 gen_decimalLL;
		  跳转 gen_decimal;
		情况 'u':
		  base = 10;
		  addsign = 0;
		  如果 (l_opt)
		    跳转 gen_decimalLL;
		  跳转 gen_decimal;
		情况 'o':
		  base = 8;
		  addsign = 0;
		  如果 (l_opt)
		    跳转 gen_decimalLL;
		  跳转 gen_decimal;
		情况 'y':
		  *dst++ = '0';
		  *dst++ = 'x';
		  fallthrough;
		情况 'x':
		  base = 16;
		  addsign = 0;
		  如果 (l_opt)
		    跳转 gen_decimalLL;
gen_decimal:
		  dst = rnarg (dst, h_opt * base, addsign, len, pad);
		  中断;
		情况 'D':
		  base = 10;
		  跳转 gen_decimalLL;
		情况 'U':
		  base = 10;
		  addsign = 0;
		  跳转 gen_decimalLL;
		情况 'O':
		  base = 8;
		  addsign = 0;
		  跳转 gen_decimalLL;
		情况 'Y':
		  *dst++ = '0';
		  *dst++ = 'x';
		  fallthrough;
		情况 'X':
		  base = 16;
		  addsign = 0;
gen_decimalLL:
		  dst = rnargLL (dst, h_opt * base, addsign, len, pad);
		  中断;
		情况 'p':
		  *dst++ = '0';
		  *dst++ = 'x';
		  dst = rnargLL (dst, h_opt * 16, 0, len, pad);
		  中断;
		情况 '.':
		  n = strtol (fmt, (字符 **) &fmt, 10);
		  如果 (*fmt++ != 's')
		    跳转 endfor;
		  fallthrough;
		情况 's':
		  s = va_arg (ap, 字符 *);
		  如果 (s == NULL)
		    s = "(null)";
		fillin:
		  循环 (i = 0; *s && i < n; i++)
		    如果 (l_opt && ((*(无符号 字符 *)s <= 0x1f && *s != '\n')
				  || *(无符号 字符 *)s >= 0x7f))
		      {
			*dst++ = '\\';
			*dst++ = 'x';
			*dst++ = hex_str[*(无符号 字符 *)s >> 4];
			*dst++ = hex_str[*(无符号 字符 *)s++ & 0xf];
		      }
		    否则
		      *dst++ = *s++;
		  中断;
		情况 'P':
		  RtlInitUnicodeString (us = &uw, global_progname);
		  跳转 wfillin;
		情况 'W':
		  w = va_arg (ap, PWCHAR);
		  RtlInitUnicodeString (us = &uw, w ?: L"(null)");
		  跳转 wfillin;
		情况 'S':
		  us = va_arg (ap, PUNICODE_STRING);
		  如果 (!us)
		    RtlInitUnicodeString (us = &uw, L"(null)");
		wfillin:
		  如果 (l_opt)
		    {
		      循环 (USHORT i = 0; i < us->Length / 大小 (WCHAR); ++i)
			{
			  WCHAR w = us->Buffer[i];
			  如果 ((w <= 0x1f && w != '\n') || w >= 0x7f)
			    {
			      *dst++ = '\\';
			      *dst++ = 'x';
			      *dst++ = hex_str[(w >> 12) & 0xf];
			      *dst++ = hex_str[(w >>  8) & 0xf];
			      *dst++ = hex_str[(w >>  4) & 0xf];
			      *dst++ = hex_str[w & 0xf];
			    }
			  否则
			    *dst++ = w;
			}
		    }
		  否则 如果 (sys_wcstombs (tmp, NT_MAX_PATH, us->Buffer,
				    us->Length / 大小 (WCHAR)))
		    {
		      s = tmp;
		      跳转 fillin;
		    }
		  中断;
		默认:
		  *dst++ = '?';
		  *dst++ = fmt[-1];
		}
	    endfor:
	      中断;
	    }
	}
    }
  如果 (Rval < 0)
    {
      dst = stpcpy (dst, ", errno ");
      dst = __rn (dst, 10, 假, get_errno (), 0, 0, LMASK);
    }
  *dst = 0;
  SetLastError (err);
  返回 dst - orig;
}

外部 "C" 整数
__small_sprintf (字符 *dst, 常量 字符 *fmt, ...)
{
  整数 r;
  va_list ap;
  va_start (ap, fmt);
  r = __small_vsprintf (dst, fmt, ap);
  va_end (ap);
  返回 r;
}

空
small_printf (常量 字符 *fmt, ...)
{
  字符 buf[16384];
  va_list ap;
  DWORD done;
  整数 count;

#if 0	/* Turn on to force console errors */
  外部 SECURITY_ATTRIBUTES sec_none;
  HANDLE h = CreateFileA ("CONOUT$", GENERIC_READ|GENERIC_WRITE,
		   FILE_SHARE_WRITE | FILE_SHARE_WRITE, &sec_none,
		   OPEN_EXISTING, 0, 0);
  如果 (h)
    SetStdHandle (STD_ERROR_HANDLE, h);
#endif

  va_start (ap, fmt);
  count = __small_vsprintf (buf, fmt, ap);
  va_end (ap);

  WriteFile (GetStdHandle (STD_ERROR_HANDLE), buf, count, &done, NULL);
  FlushFileBuffers (GetStdHandle (STD_ERROR_HANDLE));
}

#ifdef DEBUGGING
静态 HANDLE NO_COPY console_handle = NULL;
空
console_printf (常量 字符 *fmt, ...)
{
  字符 buf[16384];
  va_list ap;
  DWORD done;
  整数 count;

  如果 (!console_handle)
    console_handle = CreateFileA ("CON", GENERIC_WRITE,
				  FILE_SHARE_READ | FILE_SHARE_WRITE,
				  NULL, OPEN_EXISTING, 0, 0);

  如果 (console_handle == INVALID_HANDLE_VALUE)
    console_handle = GetStdHandle (STD_ERROR_HANDLE);

  va_start (ap, fmt);
  count = __small_vsprintf (buf, fmt, ap);
  va_end (ap);

  WriteFile (console_handle, buf, count, &done, NULL);
  FlushFileBuffers (console_handle);
}
#endif

#define wrnarg(dst, base, dosign, len, pad) __wrn ((dst), (base), (dosign), va_arg (ap, long), len, pad, LMASK)
#define wrnargLL(dst, base, dosign, len, pad) __wrn ((dst), (base), (dosign), va_arg (ap, unsigned long long), len, pad, LLMASK)

静态 PWCHAR
__wrn (PWCHAR dst, 整数 base, 整数 dosign, 长整型 长整型 val, 整数 len, 整数 pad, 无符号 长整型 长整型 mask)
{
  /* longest number is ULLONG_MAX, 18446744073709551615, 20 digits */
  无符号 长整型 长整型 uval = 0;
  WCHAR res[20];
  整数 l = 0;
  常量 字符 *hex_str;

  如果 (base < 0)
    {
      base = -base;
      hex_str = hex_str_lower;
    }
  否则
    hex_str = hex_str_upper;

  如果 (dosign && val < 0)
    {
      *dst++ = L'-';
      uval = -val;
    }
  否则 如果 (dosign > 0 && val > 0)
    {
      *dst++ = L'+';
      uval = val;
    }
  否则
    uval = val;

  uval &= mask;

  做
    {
      res[l++] = hex_str[uval % base];
      uval /= base;
    }
  当 (uval);

  当 (len-- > l)
    *dst++ = pad;

  当 (l > 0)
    *dst++ = res[--l];

  返回 dst;
}

整数
__small_vswprintf (PWCHAR dst, 常量 WCHAR *fmt, va_list ap)
{
  tmpbuf tmp;
  PWCHAR orig = dst;
  常量 字符 *s;
  PWCHAR w;
  UNICODE_STRING uw, *us;
  整数 base = 0;

  DWORD err = GetLastError ();

  intptr_t Rval = 0;
  当 (*fmt)
    {
      无符号 整数 n = 0x7fff;
      布尔类型 l_opt = 假;
      /* set to -1 on '_', indicates upper (1)/lower(-1) case */
      整数 h_opt = 1;
      如果 (*fmt != L'%')
	*dst++ = *fmt++;
      否则
	{
	  整数 len = 0;
	  WCHAR pad = L' ';
	  整数 addsign = -1;

	  开关 (*++fmt)
	  {
	    情况 L'+':
	      addsign = 1;
	      fmt++;
	      中断;
	    情况 L'%':
	      *dst++ = *fmt++;
	      继续;
	  }

	  循环 (;;)
	    {
	      字符 c = *fmt++;
	      开关 (c)
		{
		情况 L'0':
		  如果 (len == 0)
		    {
		      pad = L'0';
		      继续;
		    }
		  fallthrough;
		情况 L'1' ... L'9':
		  len = len * 10 + (c - L'0');
		  继续;
		情况 L'l':
		  l_opt = 真;
		  继续;
		情况 '_':
		  h_opt = -1;
		  继续;
		情况 L'c':
		情况 L'C':
		  *dst++ = va_arg (ap, 无符号);
		  中断;
		情况 L'E':
		  wcscpy (dst, L"Win32 error ");
		  dst = __wrn (dst + 大小 ("Win32 error"), 10, 0, err, len, pad, LMASK);
		  中断;
		情况 'R':
		  {
		    如果 (l_opt)
		      Rval = va_arg (ap, int64_t);
		    否则
		      Rval = va_arg (ap, int32_t);
		    dst = __wrn (dst, 10, addsign, Rval, len, pad, LMASK);
		  }
		  中断;
		情况 L'd':
		  base = 10;
		  如果 (l_opt)
		    跳转 gen_decimalLL;
		  跳转 gen_decimal;
		情况 'u':
		  base = 10;
		  addsign = 0;
		  如果 (l_opt)
		    跳转 gen_decimalLL;
		  跳转 gen_decimal;
		情况 'o':
		  base = 8;
		  addsign = 0;
		  如果 (l_opt)
		    跳转 gen_decimalLL;
		  跳转 gen_decimal;
		情况 'y':
		  *dst++ = '0';
		  *dst++ = 'x';
		  fallthrough;
		情况 'x':
		  base = 16;
		  addsign = 0;
		  如果 (l_opt)
		    跳转 gen_decimalLL;
gen_decimal:
		  dst = wrnarg (dst, h_opt * base, addsign, len, pad);
		  中断;
		情况 'D':
		  base = 10;
		  跳转 gen_decimalLL;
		情况 'U':
		  base = 10;
		  addsign = 0;
		  跳转 gen_decimalLL;
		情况 'O':
		  base = 8;
		  addsign = 0;
		  跳转 gen_decimalLL;
		情况 'Y':
		  *dst++ = '0';
		  *dst++ = 'x';
		  fallthrough;
		情况 'X':
		  base = 16;
		  addsign = 0;
gen_decimalLL:
		  dst = wrnargLL (dst, h_opt * base, addsign, len, pad);
		  中断;
		情况 L'p':
		  *dst++ = L'0';
		  *dst++ = L'x';
		  dst = wrnargLL (dst, h_opt * 16, 0, len, pad);
		  中断;
		情况 L'P':
		  RtlInitUnicodeString (us = &uw, global_progname);
		  跳转 fillin;
		情况 L'.':
		  n = wcstoul (fmt, (宽字符 **) &fmt, 10);
		  如果 (*fmt++ != L's')
		    跳转 endfor;
		  fallthrough;
		情况 L's':
		  s = va_arg (ap, 字符 *);
		  如果 (s == NULL)
		    s = "(null)";
		  sys_mbstowcs (tmp, NT_MAX_PATH, s, n < 0x7fff ? (整数) n : -1);
		  RtlInitUnicodeString (us = &uw, tmp);
		  跳转 fillin;
		  中断;
		情况 L'W':
		  w = va_arg (ap, PWCHAR);
		  RtlInitUnicodeString (us = &uw, w ?: L"(null)");
		  跳转 fillin;
		情况 L'S':
		  us = va_arg (ap, PUNICODE_STRING);
		  如果 (!us)
		    RtlInitUnicodeString (us = &uw, L"(null)");
		fillin:
		  如果 (us->Length / 大小 (WCHAR) < n)
		    n = us->Length / 大小 (WCHAR);
		  w = us->Buffer;
		  循环 (无符号 整数 i = 0; i < n; i++)
		    *dst++ = *w++;
		  中断;
		默认:
		  *dst++ = L'?';
		  *dst++ = fmt[-1];
		}
	    endfor:
	      中断;
	    }
	}
    }
  如果 (Rval < 0)
    {
      dst = wcpcpy (dst, L", errno ");
      dst = __wrn (dst, 10, 假, get_errno (), 0, 0, LMASK);
    }
  *dst = L'\0';
  SetLastError (err);
  返回 dst - orig;
}

整数
__small_swprintf (PWCHAR dst, 常量 WCHAR *fmt, ...)
{
  整数 r;
  va_list ap;
  va_start (ap, fmt);
  r = __small_vswprintf (dst, fmt, ap);
  va_end (ap);
  返回 r;
}
