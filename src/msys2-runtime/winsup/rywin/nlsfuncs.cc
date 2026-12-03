/* nlsfuncs.cc: NLS helper functions

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include <stdio.h>
#include <stdlib.h>
#include <locale.h>
#include <wchar.h>
#include <wctype.h>
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#include "tls_pbuf.h"
#include "collate.h"
#include "lc_msg.h"
#include "lc_era.h"
#include "lc_collelem.h"
#include "lc_def_codesets.h"

#define _LC(x)	&lc_##x##_ptr,lc_##x##_end-lc_##x##_ptr

#define getlocaleinfo(category,type) \
	    __getlocaleinfo(win_locale,(type),_LC(category))
#define getlocaleint(type) \
	    __getlocaleint(win_locale,(type))
#define setlocaleinfo(category,val) \
	    __setlocaleinfo(_LC(category),(val))
#define eval_datetimefmt(type,flags) \
	    __eval_datetimefmt(win_locale,(type),(flags),&lc_time_ptr,\
			       lc_time_end-lc_time_ptr)
#define charfromwchar(category,in) \
	    __charfromwchar (_##category##_locale->in,_LC(category),f_wctomb)

/* Check for @cjk* modifier.  Try to be as fast as possible */
#define __is_cjk_modifier(_in, _cmp, _L) ({ \
	_in[1] == 'c' \
	&& _in[2] == 'j' \
	&& _in[3] == 'k'\
	&& (_cmp (_in + 4, _L##"narrow") == 0 \
	    || _cmp (_in + 4, _L##"wide") == 0 \
	    || _cmp (_in + 4, _L##"single") == 0); \
})
#define is_cjk_modifier(_in)	__is_cjk_modifier(_in, strcmp, )
#define w_is_cjk_modifier(_in)	__is_cjk_modifier(_in, wcscmp, L)

/* ResolveLocaleName does not what we want.  It converts anything which
   vaguely resembles a locale into some other locale it supports.  Bad
   examples are: "en-XY" gets converted to "en-US", and worse, "ff-BF" gets
   converted to "ff-Latn-SN", even though "ff-Adlm-BF" exists!  Useless.
   To check if a locale is supported, we have to enumerate all valid
   Windows locales, and return the match, even if the locale in Windows
   requires a script. */
结构体 res_loc_t {
  常量 宽字符 *search_iso639;
  常量 宽字符 *search_iso3166;
  宽字符 *resolved_locale;
  整数 res_len;
};

静态 BOOL
resolve_locale_proc (LPWSTR win_locale, DWORD info, LPARAM param)
{
  res_loc_t *loc = (res_loc_t *) param;
  宽字符 *iso639, *iso639_end;
  宽字符 *iso3166;

  iso639 = win_locale;
  iso639_end = wcschr (iso639, L'-');
  如果 (!iso639_end)
    返回 TRUE;
  如果 (wcsncmp (loc->search_iso639, iso639, iso639_end - iso639) != 0)
    返回 TRUE;
  iso3166 = ++iso639_end;
  /* Territory is all upper case */
  当 (!iswupper (iso3166[0]) || !iswupper (iso3166[1]))
    {
      iso3166 = wcschr (iso3166, L'-');
      如果 (!iso3166)
	返回 TRUE;
      ++iso3166;
    }
  如果 (wcsncmp (loc->search_iso3166, iso3166, wcslen (loc->search_iso3166)))
    返回 TRUE;
  wcsncat (loc->resolved_locale, win_locale, loc->res_len - 1);
  返回 FALSE;
}

静态 整数
resolve_locale_name (常量 宽字符 *search, 宽字符 *result, 整数 rlen)
{
  res_loc_t loc;

  loc.search_iso639 = search;
  loc.search_iso3166 = wcschr (search, L'-') + 1;
  loc.resolved_locale = result;
  loc.res_len = rlen;
  result[0] = L'\0';
  EnumSystemLocalesEx (resolve_locale_proc,
		       LOCALE_WINDOWS | LOCALE_SUPPLEMENTAL,
		       (LPARAM) &loc, NULL);
  返回 wcslen (result);
}

/* Fetch Windows RFC 5646 locale from POSIX locale specifier.
   Return values:

     -1: Invalid locale
      0: C or POSIX
      1: valid locale
*/
静态 整数
__get_rfc5646_from_locale (常量 字符 *name, 宽字符 *win_locale)
{
  宽字符 wlocale[ENCODING_LEN + 1] = { 0 };
  宽字符 locale[ENCODING_LEN + 1];
  宽字符 *c;

  win_locale[0] = L'\0';
  mbstowcs (locale, name, ENCODING_LEN + 1);
  /* Remember modifier for later use. */
  常量 字符 *modifier = strchr (name, '@') ? : "";
  /* Drop charset and modifier */
  c = wcschr (locale, L'.');
  如果 (!c)
    c = wcschr (locale, L'@');
  如果 (c)
    *c = L'\0';
  /* "POSIX" already converted to "C" in loadlocale. */
  如果 (!wcscmp (locale, L"C"))
    返回 0;
  c = wcschr (locale, '_');
  如果 (!c)
    {
      /* try if the locale can be resolved from the language tag
         fix up Linux-only locale first */
      如果 (!wcscmp (locale, L"ber"))
	wcscpy (locale, L"tzm");
      如果 (ResolveLocaleName (locale, wlocale, ENCODING_LEN + 1) <= 1)
	{
	  set_errno (ENOENT);
	  返回 -1;
	}
      wcpcpy (win_locale, wlocale);
      返回 1;
    }

  /* Convert to RFC 5646 syntax. */
  *c = '-';
  /* Override a few locales with a different default script as used
     on Linux.  Linux also supports no_NO which is equivalent to nb_NO,
     but Windows can resolve that nicely.  Also, "tzm" and "zgh" are
     subsumed under "ber" on Linux. */
  结构体 {
    常量 宽字符 *loc;
    常量 宽字符 *wloc;
  } override_locale[] = {
    { L"ber-DZ" , L"tzm-Latn-DZ" },
    { L"ber-MA" , L"zgh-Tfng-MA" },
    { L"mn-CN" , L"mn-Mong-CN"   },
    { L"mn-MN" , L"mn-Mong-MN"   },
    { L"pa-PK" , L"pa-Arab-PK"   },
    { L"sd-IN" , L"sd-Deva-IN"   },
    { L"sr-BA" , L"sr-Cyrl-BA"   },
    { L"sr-ME" , L"sr-Cyrl-ME"   },
    { L"sr-RS" , L"sr-Cyrl-RS"   },
    { L"sr-XK" , L"sr-Cyrl-XK"   },
    { L"tzm-MA", L"tzm-Tfng-MA"  },
    { NULL    , NULL	     }
  };

  循环 (整数 i = 0; override_locale[i].loc
		  && override_locale[i].loc[0] <= locale[0]; ++i)
    {
      如果 (!wcscmp (locale, override_locale[i].loc))
	{
	  wcscpy (wlocale, override_locale[i].wloc);
	  中断;
	}
    }
  /* If resolve_locale_name returns with error, or if it returns a
     locale other than the input locale, we don't support this locale. */
  如果 (!wlocale[0]
      && !resolve_locale_name (locale, wlocale, ENCODING_LEN + 1))
    {
      set_errno (ENOENT);
      返回 -1;
    }

  /* Check for modifiers changing the script */
  常量 宽字符 *iso15924_script[] = { L"Latn-", L"Cyrl-", L"Deva-", L"Adlm-" };
  整数 idx = -1;

  如果 (modifier[0])
    {
      如果 (!strcmp (++modifier, "latin"))
	idx = 0;
      否则 如果 (!strcmp (modifier, "cyrillic"))
	idx = 1;
      否则 如果 (!strcmp (modifier, "devanagari"))
	idx = 2;
      否则 如果 (!strcmp (modifier, "adlam"))
	idx = 3;
    }
  如果 (idx >= 0)
    {
      宽字符 *iso3166 = wcschr (wlocale, L'-') + 1;
      宽字符 *wlp;

      /* Copy iso639 language part including dash */
      wlp = wcpncpy (win_locale, wlocale, iso3166 - wlocale);
      /* Concat new iso15924 script */
      wlp = wcpcpy (wlp, iso15924_script[idx]);
      /* Concat iso3166 territory.  Skip script, if already in the locale */
      宽字符 *skip_script = wcschr (iso3166, L'-');
      如果 (skip_script)
	iso3166 = skip_script + 1;
       wcpcpy (wlp, iso3166);
    }
  否则
    wcpcpy (win_locale, wlocale);
  返回 1;
}

/* Never returns -1.  Just skips invalid chars instead.  Only if return_invalid
   is set, s==NULL returns -1 since then it's used to recognize invalid strings
   in the used charset. */
静态 size_t
lc_wcstombs (wctomb_p f_wctomb, 字符 *s, 常量 宽字符 *pwcs, size_t n,
	     布尔类型 return_invalid = 假)
{
  字符 *ptr = s;
  size_t max = n;
  字符 buf[8];
  size_t i, bytes, num_to_copy;
  mbstate_t state;

  memset (&state, 0, 大小 state);
  如果 (s == NULL)
    {
      size_t num_bytes = 0;
      当 (*pwcs != 0)
	{
	  bytes = f_wctomb (_REENT, buf, *pwcs++, &state);
	  如果 (bytes != (size_t) -1)
	    num_bytes += bytes;
	  否则 如果 (return_invalid)
	    返回 (size_t) -1;
	}
      返回 num_bytes;
    }
  当 (n > 0)
    {
      bytes = f_wctomb (_REENT, buf, *pwcs, &state);
      如果 (bytes == (size_t) -1)
	{
	  memset (&state, 0, 大小 state);
	  ++pwcs;
	  继续;
	}
      num_to_copy = (n > bytes ? bytes : n);
      循环 (i = 0; i < num_to_copy; ++i)
	*ptr++ = buf[i];

      如果 (*pwcs == 0x00)
	返回 ptr - s - (n >= bytes);
      ++pwcs;
      n -= num_to_copy;
    }
  返回 max;
}

/* Never returns -1.  Invalid sequences are translated to replacement
   wide-chars. */
静态 size_t
lc_mbstowcs (mbtowc_p f_mbtowc, 宽字符 *pwcs, 常量 字符 *s, size_t n)
{
  size_t ret = 0;
  字符 *t = (字符 *) s;
  size_t bytes;
  mbstate_t state;

  memset (&state, 0, 大小 state);
  如果 (!pwcs)
    n = 1;
  当 (n > 0)
    {
      bytes = f_mbtowc (_REENT, pwcs, t, 6 /* fake, always enough */, &state);
      如果 (bytes == (size_t) -1)
	{
	  state.__count = 0;
	  bytes = 1;
	  如果 (pwcs)
	    *pwcs = L' ';
	}
      否则 如果 (bytes == 0)
	中断;
      t += bytes;
      ++ret;
      如果 (pwcs)
	{
	  ++pwcs;
	  --n;
	}
    }
  返回 ret;
}

静态 整数
locale_cmp (常量 空 *a, 常量 空 *b)
{
  字符 **la = (字符 **) a;
  字符 **lb = (字符 **) b;
  返回 strcmp (*la, *lb);
}

/* Helper function to adjust pointers inside an lc_foo buffer. All lc_foo
   structures consist entirely of pointers so they are practically pointer
   arrays.  What we do here is just treat the lc_foo pointers as char ** and
   rebase all char * pointers within, up to the given size of the structure. */
静态 空
rebase_locale_buf (常量 空 *ptrv, 常量 空 *ptrvend, 常量 字符 *newbase,
		   常量 字符 *oldbase, 常量 字符 *oldend)
{
  常量 字符 **ptrsend = (常量 字符 **) ptrvend;
  循环 (常量 字符 **ptrs = (常量 字符 **) ptrv; ptrs < ptrsend; ++ptrs)
    如果 (*ptrs >= oldbase && *ptrs < oldend)
      *ptrs += newbase - oldbase;
}

/* Helper function to shrink an lc_foo buffer, adjusting pointers */
静态 整数
shrink_locale_buf (常量 空 *ptrv, 常量 空 *ptrvend,
		   字符 *oldbase, 常量 字符 *oldend,
		   字符 **result)
{
  size_t minsize = oldend - oldbase;
  字符 *tmp = (字符 *) malloc (minsize);
  如果 (!tmp)
    {
      free (oldbase);
      返回 -1;
    }

  memcpy (tmp, oldbase, minsize);
  rebase_locale_buf (ptrv, ptrvend, tmp, oldbase, oldend);
  free (oldbase);

  *result = tmp;
  返回 1;
}

静态 宽字符 *
__getlocaleinfo (宽字符 *loc, LCTYPE type, 字符 **ptr, size_t size)
{
  size_t num;
  宽字符 *ret;

  如果 ((uintptr_t) *ptr % 1)
    ++*ptr;
  ret = (宽字符 *) *ptr;
  num = GetLocaleInfoEx (loc, type, ret, size / 大小 (宽字符));
  *ptr = (字符 *) (ret + num);
  返回 ret;
}

静态 宽字符 *
__setlocaleinfo (字符 **ptr, size_t size, 宽字符 val)
{
  宽字符 *ret;

  如果 ((uintptr_t) *ptr % 1)
    ++*ptr;
  ret = (宽字符 *) *ptr;
  ret[0] = val;
  ret[1] = L'\0';
  *ptr = (字符 *) (ret + 2);
  返回 ret;
}

静态 字符 *
__charfromwchar (常量 宽字符 *in, 字符 **ptr, size_t size, wctomb_p f_wctomb)
{
  size_t num;
  字符 *ret;

  num = lc_wcstombs (f_wctomb, ret = *ptr, in, size);
  *ptr += num + 1;
  返回 ret;
}

静态 UINT
__getlocaleint (宽字符 *loc, LCTYPE type)
{
  UINT val;
  返回 GetLocaleInfoEx (loc, type | LOCALE_RETURN_NUMBER, (PWCHAR) &val,
			 大小 val) ? val : 0;
}

枚举 dt_flags {
  DT_DEFAULT	= 0x00,
  DT_AMPM	= 0x01,	/* Enforce 12 hour time format. */
  DT_ABBREV	= 0x02,	/* Enforce abbreviated month and day names. */
};

静态 宽字符 *
__eval_datetimefmt (宽字符 *loc, LCTYPE type, dt_flags flags, 字符 **ptr,
		    size_t size)
{
  宽字符 buf[80];
  宽字符 fc;
  size_t idx;
  常量 宽字符 *day_str = L"edaA";
  常量 宽字符 *mon_str = L"mmbB";
  常量 宽字符 *year_str = L"yyyY";
  常量 宽字符 *hour12_str = L"lI";
  常量 宽字符 *hour24_str = L"kH";
  常量 宽字符 *t_str;

  如果 ((uintptr_t) *ptr % 1)
    ++*ptr;
  宽字符 *ret = (宽字符 *) *ptr;
  宽字符 *p = (宽字符 *) *ptr;
  GetLocaleInfoEx (loc, type, buf, 80);
  循环 (宽字符 *fmt = buf; *fmt; ++fmt)
    开关 (fc = *fmt)
      {
      情况 L'\'':
	如果 (fmt[1] == L'\'')
	  *p++ = L'\'';
	否则
	  当 (fmt[1] && *++fmt != L'\'')
	    *p++ = *fmt;
	中断;
      情况 L'd':
      情况 L'M':
      情况 L'y':
	t_str = (fc == L'd' ? day_str : fc == L'M' ? mon_str : year_str);
	循环 (idx = 0; fmt[1] == fc; ++idx, ++fmt);
	如果 (idx > 3)
	  idx = 3;
	如果 ((flags & DT_ABBREV) && fc != L'y' && idx == 3)
	  idx = 2;
	*p++ = L'%';
	*p++ = t_str[idx];
	中断;
      情况 L'g':
	/* TODO */
	中断;
      情况 L'h':
      情况 L'H':
	t_str = (fc == L'h' || (flags & DT_AMPM) ? hour12_str : hour24_str);
	idx = 0;
	如果 (fmt[1] == fc)
	  {
	    ++fmt;
	    idx = 1;
	  }
	*p++ = L'%';
	*p++ = t_str[idx];
	中断;
      情况 L'm':
      情况 L's':
      情况 L't':
	如果 (fmt[1] == fc)
	  ++fmt;
	*p++ = L'%';
	*p++ = (fc == L'm' ? L'M' : fc == L's' ? L'S' : L'p');
	中断;
      情况 L'\t':
      情况 L'\n':
      情况 L'%':
	*p++ = L'%';
	*p++ = fc;
	中断;
      默认:
	*p++ = *fmt;
	中断;
      }
  *p++ = L'\0';
  *ptr = (字符 *) p;
  返回 ret;
}

/* Convert Windows grouping format into POSIX grouping format. */
静态 字符 *
conv_grouping (宽字符 *loc, LCTYPE type, 字符 **lc_ptr)
{
  宽字符 buf[10]; /* Per MSDN max size of LOCALE_SGROUPING element incl. NUL */
  布尔类型 repeat = 假;
  字符 *ptr = *lc_ptr;
  字符 *ret = ptr;

  GetLocaleInfoEx (loc, type, buf, 10);
  /* Convert Windows grouping format into POSIX grouping format. Note that
     only ASCII chars are used in the grouping format. */
  循环 (宽字符 *c = buf; *c; ++c)
    {
      如果 (*c < L'0' || *c > L'9')
	继续;
      字符 val = *c - L'0';
      如果 (!val)
	{
	  repeat = 真;
	  中断;
	}
      *ptr++ = val;
    }
  如果 (!repeat)
    *ptr++ = CHAR_MAX;
  *ptr++ = '\0';
  *lc_ptr = ptr;
  返回 ret;
}

/* Called from newlib's setlocale() via __time_load_locale() if category
   is LC_TIME.  Returns LC_TIME values fetched from Windows locale data
   in the structure pointed to by _time_locale.  This is subsequently
   accessed by functions like nl_langinfo, strftime, strptime. */
外部 "C" 整数
__set_lc_time_from_win (常量 字符 *name,
			常量 结构体 lc_time_T *_C_time_locale,
			结构体 lc_time_T *_time_locale,
			字符 **lc_time_buf, wctomb_p f_wctomb,
			常量 字符 *charset)
{
  宽字符 win_locale[ENCODING_LEN + 1];
  整数 ret = __get_rfc5646_from_locale (name, win_locale);
  如果 (ret < 0)
    返回 ret;
  如果 (!ret && !strcmp (charset, "ASCII"))
    返回 0;

# define MAX_TIME_BUFFER_SIZE	4096

  字符 *new_lc_time_buf = (字符 *) malloc (MAX_TIME_BUFFER_SIZE);
  常量 字符 *lc_time_end = new_lc_time_buf + MAX_TIME_BUFFER_SIZE;

  如果 (!new_lc_time_buf)
    返回 -1;
  字符 *lc_time_ptr = new_lc_time_buf;

  /* C.foo is just a copy of "C" with fixed charset. */
  如果 (!ret)
    memcpy (_time_locale, _C_time_locale, 大小 (结构体 lc_time_T));
  /* codeset */
  _time_locale->codeset = lc_time_ptr;
  lc_time_ptr = stpcpy (lc_time_ptr, charset) + 1;

  如果 (ret)
    {
      字符 locale[ENCODING_LEN + 1];
      strcpy (locale, name);
      /* Removes the charset from the locale and attach the modifier to the
	 language_TERRITORY part. */
      字符 *c = strchr (locale, '.');
      如果 (c)
	{
	  *c = '\0';
	  字符 *c2 = strchr (c + 1, '@');
	  /* Ignore @cjk* modifiers, they are newlib specials. */
	  如果 (c2 && !is_cjk_modifier (c2))
	    memmove (c, c2, strlen (c2) + 1);
	}
      /* Now search in the alphabetically order lc_era array for the
	 locale. */
      lc_era_t locale_key = { locale, NULL, NULL, NULL, NULL, NULL ,
				      NULL, NULL, NULL, NULL, NULL };
      lc_era_t *era = (lc_era_t *) bsearch ((空 *) &locale_key,
					    (空 *) lc_era,
					    大小 lc_era / 大小 *lc_era,
					    大小 *lc_era, locale_cmp);

      /* mon */
      /* Windows has a bug in "ja-JP" and "ko-KR" (but not in "ko-KP").
         In these locales, strings returned for LOCALE_SABBREVMONTHNAME*
	 are missing the suffix representing a month.

	 A Japanese article describing the problem was
	 https://msdn.microsoft.com/ja-jp/library/cc422084.aspx, which is
	 only available via
	 https://web.archive.org/web/20110922195821/https://msdn.microsoft.com/ja-jp/library/cc422084.aspx
	 these days.  Testing indicates that this problem is still present
	 in Windows 11.

	 The workaround is to use LOCALE_SMONTHNAME* in these locales,
	 even for the abbreviated month name. */
      常量 LCTYPE mon_base = !wcscmp (win_locale, L"ja-JP")
			      || !wcscmp (win_locale, L"ko-KR")
			      ? LOCALE_SMONTHNAME1 : LOCALE_SABBREVMONTHNAME1;
      循环 (整数 i = 0; i < 12; ++i)
	{
	  _time_locale->wmon[i] = getlocaleinfo (time, mon_base + i);
	  _time_locale->mon[i] = charfromwchar (time, wmon[i]);
	}
      /* month and alt_month */
      循环 (整数 i = 0; i < 12; ++i)
	{
	  _time_locale->wmonth[i] = getlocaleinfo (time,
						   LOCALE_SMONTHNAME1 + i);
	  _time_locale->month[i] = _time_locale->alt_month[i]
				 = charfromwchar (time, wmonth[i]);
	}
      /* wday */
      _time_locale->wwday[0] = getlocaleinfo (time, LOCALE_SABBREVDAYNAME7);
      _time_locale->wday[0] = charfromwchar (time, wwday[0]);
      循环 (整数 i = 0; i < 6; ++i)
	{
	  _time_locale->wwday[i + 1] = getlocaleinfo (time,
						      LOCALE_SABBREVDAYNAME1 + i);
	  _time_locale->wday[i + 1] = charfromwchar (time, wwday[i + 1]);
	}
      /* weekday */
      _time_locale->wweekday[0] = getlocaleinfo (time, LOCALE_SDAYNAME7);
      _time_locale->weekday[0] = charfromwchar (time, wweekday[0]);
      循环 (整数 i = 0; i < 6; ++i)
	{
	  _time_locale->wweekday[i + 1] = getlocaleinfo (time,
							 LOCALE_SDAYNAME1 + i);
	  _time_locale->weekday[i + 1] = charfromwchar (time, wweekday[i + 1]);
	}
      size_t len;
      /* X_fmt */
      如果 (era && *era->t_fmt)
	{
	  _time_locale->wX_fmt = (常量 宽字符 *) lc_time_ptr;
	  lc_time_ptr = (字符 *) (wcpcpy ((宽字符 *) _time_locale->wX_fmt,
					  era->t_fmt) + 1);
	}
      否则
	_time_locale->wX_fmt = eval_datetimefmt (LOCALE_STIMEFORMAT, DT_DEFAULT);
      _time_locale->X_fmt = charfromwchar (time, wX_fmt);
      /* x_fmt */
      如果 (era && *era->d_fmt)
	{
	  _time_locale->wx_fmt = (常量 宽字符 *) lc_time_ptr;
	  lc_time_ptr = (字符 *) (wcpcpy ((宽字符 *) _time_locale->wx_fmt,
					  era->d_fmt) + 1);
	}
      否则
	_time_locale->wx_fmt = eval_datetimefmt (LOCALE_SSHORTDATE, DT_DEFAULT);
      _time_locale->x_fmt = charfromwchar (time, wx_fmt);
      /* c_fmt */
      如果 (era && *era->d_t_fmt)
	{
	  _time_locale->wc_fmt = (常量 宽字符 *) lc_time_ptr;
	  lc_time_ptr = (字符 *) (wcpcpy ((宽字符 *) _time_locale->wc_fmt,
					  era->d_t_fmt) + 1);
	}
      否则
	{
	  _time_locale->wc_fmt = eval_datetimefmt (LOCALE_SLONGDATE, DT_ABBREV);
	  ((宽字符 *) lc_time_ptr)[-1] = L' ';
	  eval_datetimefmt (LOCALE_STIMEFORMAT, DT_DEFAULT);
	}
      _time_locale->c_fmt = charfromwchar (time, wc_fmt);
      /* AM/PM */
      _time_locale->wam_pm[0] = getlocaleinfo (time, LOCALE_S1159);
      _time_locale->wam_pm[1] = getlocaleinfo (time, LOCALE_S2359);
      _time_locale->am_pm[0] = charfromwchar (time, wam_pm[0]);
      _time_locale->am_pm[1] = charfromwchar (time, wam_pm[1]);
      /* date_fmt */
      如果 (era && *era->date_fmt)
	{
	  _time_locale->wdate_fmt = (常量 宽字符 *) lc_time_ptr;
	  lc_time_ptr = (字符 *) (wcpcpy ((宽字符 *) _time_locale->wdate_fmt,
					  era->date_fmt) + 1);
	}
      否则
	_time_locale->wdate_fmt = _time_locale->wc_fmt;
      _time_locale->date_fmt = charfromwchar (time, wdate_fmt);
      /* md */
      {
	宽字符 buf[80];
	GetLocaleInfoEx (win_locale, LOCALE_IDATE, buf, 80);
	_time_locale->md_order = (常量 字符 *) lc_time_ptr;
	lc_time_ptr = stpcpy (lc_time_ptr, *buf == L'1' ? "dm" : "md") + 1;
      }
      /* ampm_fmt */
      如果 (era)
	{
	  _time_locale->wampm_fmt = (常量 宽字符 *) lc_time_ptr;
	  lc_time_ptr = (字符 *) (wcpcpy ((宽字符 *) _time_locale->wampm_fmt,
					  era->t_fmt_ampm) + 1);
	}
      否则
	_time_locale->wampm_fmt = eval_datetimefmt (LOCALE_STIMEFORMAT, DT_AMPM);
      _time_locale->ampm_fmt = charfromwchar (time, wampm_fmt);

      如果 (era)
	{
	  /* Evaluate string length in target charset.  Characters invalid in the
	     target charset are simply ignored, as on Linux. */
	  len = 0;
	  len += lc_wcstombs (f_wctomb, NULL, era->era, 0) + 1;
	  len += lc_wcstombs (f_wctomb, NULL, era->era_d_fmt, 0) + 1;
	  len += lc_wcstombs (f_wctomb, NULL, era->era_d_t_fmt, 0) + 1;
	  len += lc_wcstombs (f_wctomb, NULL, era->era_t_fmt, 0) + 1;
	  len += lc_wcstombs (f_wctomb, NULL, era->alt_digits, 0) + 1;
	  len += (wcslen (era->era) + 1) * 大小 (宽字符);
	  len += (wcslen (era->era_d_fmt) + 1) * 大小 (宽字符);
	  len += (wcslen (era->era_d_t_fmt) + 1) * 大小 (宽字符);
	  len += (wcslen (era->era_t_fmt) + 1) * 大小 (宽字符);
	  len += (wcslen (era->alt_digits) + 1) * 大小 (宽字符);

	  /* If necessary, grow the buffer to ensure data fits into it */
	  如果 (lc_time_ptr + len > lc_time_end)
	    {
	      len = lc_time_ptr + len - new_lc_time_buf;
	      字符 *tmp = (字符 *) malloc (len);
	      如果 (!tmp)
		era = NULL;
	      否则
		{
		  memcpy (tmp, new_lc_time_buf, MAX_TIME_BUFFER_SIZE);
		  rebase_locale_buf (_time_locale, _time_locale + 1, tmp,
				     new_lc_time_buf, lc_time_ptr);
		  lc_time_ptr = tmp + (lc_time_ptr - new_lc_time_buf);
		  free(new_lc_time_buf);
		  new_lc_time_buf = tmp;
		  lc_time_end = new_lc_time_buf + len;
		}
	    }
	  /* Copy over */
	  如果 (era)
	    {
	      /* era */
	      _time_locale->wera = (常量 宽字符 *) lc_time_ptr;
	      lc_time_ptr = (字符 *) (wcpcpy ((宽字符 *) _time_locale->wera,
					      era->era) + 1);
	      _time_locale->era = charfromwchar (time, wera);
	      /* era_d_fmt */
	      _time_locale->wera_d_fmt = (常量 宽字符 *) lc_time_ptr;
	      lc_time_ptr = (字符 *) (wcpcpy ((宽字符 *) _time_locale->wera_d_fmt,
					      era->era_d_fmt) + 1);
	      _time_locale->era_d_fmt = charfromwchar (time, wera_d_fmt);
	      /* era_d_t_fmt */
	      _time_locale->wera_d_t_fmt = (常量 宽字符 *) lc_time_ptr;
	      lc_time_ptr = (字符 *) (wcpcpy ((宽字符 *) _time_locale->wera_d_t_fmt,
					      era->era_d_t_fmt) + 1);
	      _time_locale->era_d_t_fmt = charfromwchar (time, wera_d_t_fmt);
	      /* era_t_fmt */
	      _time_locale->wera_t_fmt = (常量 宽字符 *) lc_time_ptr;
	      lc_time_ptr = (字符 *) (wcpcpy ((宽字符 *) _time_locale->wera_t_fmt,
					      era->era_t_fmt) + 1);
	      _time_locale->era_t_fmt = charfromwchar (time, wera_t_fmt);
	      /* alt_digits */
	      _time_locale->walt_digits = (常量 宽字符 *) lc_time_ptr;
	      lc_time_ptr = (字符 *) (wcpcpy ((宽字符 *) _time_locale->walt_digits,
					      era->alt_digits) + 1);
	      _time_locale->alt_digits = charfromwchar (time, walt_digits);
	    }
	}
      如果 (!era)
	{
	  _time_locale->wera =
	  _time_locale->wera_d_fmt =
	  _time_locale->wera_d_t_fmt =
	  _time_locale->wera_t_fmt =
	  _time_locale->walt_digits = (常量 宽字符 *) lc_time_ptr;
	  _time_locale->era =
	  _time_locale->era_d_fmt =
	  _time_locale->era_d_t_fmt =
	  _time_locale->era_t_fmt =
	  _time_locale->alt_digits = (常量 字符 *) lc_time_ptr;
	  /* Twice, to make sure wide char strings are correctly terminated. */
	  *lc_time_ptr++ = '\0';
	  *lc_time_ptr++ = '\0';
	}
    }

  返回 shrink_locale_buf(_time_locale, _time_locale + 1,
			   new_lc_time_buf, lc_time_ptr,
			   lc_time_buf);
}

/* Called from newlib's setlocale() via __ctype_load_locale() if category
   is LC_CTYPE.  Returns LC_CTYPE values fetched from Windows locale data
   in the structure pointed to by _ctype_locale.  This is subsequently
   accessed by functions like nl_langinfo, localeconv, printf, etc. */
外部 "C" 整数
__set_lc_ctype_from_win (常量 字符 *name,
			 常量 结构体 lc_ctype_T *_C_ctype_locale,
			 结构体 lc_ctype_T *_ctype_locale,
			 字符 **lc_ctype_buf, wctomb_p f_wctomb,
			 常量 字符 *charset, 整数 mb_cur_max)
{
  宽字符 win_locale[ENCODING_LEN + 1];
  整数 ret = __get_rfc5646_from_locale (name, win_locale);
  如果 (ret < 0)
    返回 ret;
  如果 (!ret && !strcmp (charset, "ASCII"))
    返回 0;

# define MAX_CTYPE_BUFFER_SIZE	256

  字符 *new_lc_ctype_buf = (字符 *) malloc (MAX_CTYPE_BUFFER_SIZE);

  如果 (!new_lc_ctype_buf)
    返回 -1;
  字符 *lc_ctype_ptr = new_lc_ctype_buf;
  /* C.foo is just a copy of "C" with fixed charset. */
  如果 (!ret)
    memcpy (_ctype_locale, _C_ctype_locale, 大小 (结构体 lc_ctype_T));
  /* codeset */
  _ctype_locale->codeset = lc_ctype_ptr;
  lc_ctype_ptr = stpcpy (lc_ctype_ptr, charset) + 1;
  /* mb_cur_max */
  _ctype_locale->mb_cur_max = lc_ctype_ptr;
  *lc_ctype_ptr++ = mb_cur_max;
  *lc_ctype_ptr++ = '\0';
  如果 (ret)
    {
      /* outdigits and woutdigits */
      宽字符 digits[11];
      GetLocaleInfoEx (win_locale, LOCALE_SNATIVEDIGITS, digits, 11);
      循环 (整数 i = 0; i <= 9; ++i)
	{
	  mbstate_t state;

	  /* Make sure the wchar_t's are always 2 byte aligned. */
	  如果 ((uintptr_t) lc_ctype_ptr % 2)
	    ++lc_ctype_ptr;
	  宽字符 *woutdig = (宽字符 *) lc_ctype_ptr;
	  _ctype_locale->woutdigits[i] = (常量 宽字符 *) woutdig;
	  *woutdig++ = digits[i];
	  *woutdig++ = L'\0';
	  lc_ctype_ptr = (字符 *) woutdig;
	  _ctype_locale->outdigits[i] = lc_ctype_ptr;
	  memset (&state, 0, 大小 state);
	  lc_ctype_ptr += f_wctomb (_REENT, lc_ctype_ptr, digits[i], &state);
	  *lc_ctype_ptr++ = '\0';
	}
    }

  返回 shrink_locale_buf(_ctype_locale, _ctype_locale + 1,
			   new_lc_ctype_buf, lc_ctype_ptr,
			   lc_ctype_buf);
}

/* Called from newlib's setlocale() via __numeric_load_locale() if category
   is LC_NUMERIC.  Returns LC_NUMERIC values fetched from Windows locale data
   in the structure pointed to by _numeric_locale.  This is subsequently
   accessed by functions like nl_langinfo, localeconv, printf, etc. */
外部 "C" 整数
__set_lc_numeric_from_win (常量 字符 *name,
			   常量 结构体 lc_numeric_T *_C_numeric_locale,
			   结构体 lc_numeric_T *_numeric_locale,
			   字符 **lc_numeric_buf, wctomb_p f_wctomb,
			   常量 字符 *charset)
{
  宽字符 win_locale[ENCODING_LEN + 1];
  整数 ret = __get_rfc5646_from_locale (name, win_locale);
  如果 (ret < 0)
    返回 ret;
  如果 (!ret && !strcmp (charset, "ASCII"))
    返回 0;

# define MAX_NUMERIC_BUFFER_SIZE	256

  字符 *new_lc_numeric_buf = (字符 *) malloc (MAX_NUMERIC_BUFFER_SIZE);
  常量 字符 *lc_numeric_end = new_lc_numeric_buf + MAX_NUMERIC_BUFFER_SIZE;

  如果 (!new_lc_numeric_buf)
    返回 -1;
  字符 *lc_numeric_ptr = new_lc_numeric_buf;
  /* C.foo is just a copy of "C" with fixed charset. */
  如果 (!ret)
    memcpy (_numeric_locale, _C_numeric_locale, 大小 (结构体 lc_numeric_T));
  否则
    {
      /* decimal_point and thousands_sep */
      /* fa_IR.  Windows decimal_point is slash, correct is dot */
      如果 (!wcscmp (win_locale, L"fa-IR"))
	{
	  _numeric_locale->wdecimal_point = setlocaleinfo (numeric, L'.');
	  _numeric_locale->wthousands_sep = setlocaleinfo (numeric, L',');
	}
      /* ps_AF.  Windows decimal_point is dot, thousands_sep is comma,
		 correct are arabic separators. */
      否则 如果 (!wcscmp (win_locale, L"ps-AF"))
	{
	  _numeric_locale->wdecimal_point = setlocaleinfo (numeric, 0x066b);
	  _numeric_locale->wthousands_sep = setlocaleinfo (numeric, 0x066c);
	}
      否则
	{
	  _numeric_locale->wdecimal_point = getlocaleinfo (numeric,
							   LOCALE_SDECIMAL);
	  _numeric_locale->wthousands_sep = getlocaleinfo (numeric,
							   LOCALE_STHOUSAND);
	}
      _numeric_locale->decimal_point = charfromwchar (numeric, wdecimal_point);
      _numeric_locale->thousands_sep = charfromwchar (numeric, wthousands_sep);
      /* grouping */
      _numeric_locale->grouping = conv_grouping (win_locale, LOCALE_SGROUPING,
						 &lc_numeric_ptr);
    }
  /* codeset */
  _numeric_locale->codeset = lc_numeric_ptr;
  lc_numeric_ptr = stpcpy (lc_numeric_ptr, charset) + 1;

  返回 shrink_locale_buf(_numeric_locale, _numeric_locale + 1,
			   new_lc_numeric_buf, lc_numeric_ptr,
			   lc_numeric_buf);
}

/* Called from newlib's setlocale() via __monetary_load_locale() if category
   is LC_MONETARY.  Returns LC_MONETARY values fetched from Windows locale data
   in the structure pointed to by _monetary_locale.  This is subsequently
   accessed by functions like nl_langinfo, localeconv, printf, etc. */
外部 "C" 整数
__set_lc_monetary_from_win (常量 字符 *name,
			    常量 结构体 lc_monetary_T *_C_monetary_locale,
			    结构体 lc_monetary_T *_monetary_locale,
			    字符 **lc_monetary_buf, wctomb_p f_wctomb,
			    常量 字符 *charset)
{
  宽字符 win_locale[ENCODING_LEN + 1];
  整数 ret = __get_rfc5646_from_locale (name, win_locale);
  如果 (ret < 0)
    返回 ret;
  如果 (!ret && !strcmp (charset, "ASCII"))
    返回 0;

# define MAX_MONETARY_BUFFER_SIZE	512

  字符 *new_lc_monetary_buf = (字符 *) malloc (MAX_MONETARY_BUFFER_SIZE);
  常量 字符 *lc_monetary_end = new_lc_monetary_buf + MAX_MONETARY_BUFFER_SIZE;

  如果 (!new_lc_monetary_buf)
    返回 -1;
  字符 *lc_monetary_ptr = new_lc_monetary_buf;
  /* C.foo is just a copy of "C" with fixed charset. */
  如果 (!ret)
    memcpy (_monetary_locale, _C_monetary_locale, 大小 (结构体 lc_monetary_T));
  否则
    {
      /* int_curr_symbol */
      _monetary_locale->wint_curr_symbol = getlocaleinfo (monetary,
							  LOCALE_SINTLSYMBOL);
      /* No spacing char means space. */
      如果 (!_monetary_locale->wint_curr_symbol[3])
	{
	  宽字符 *wc = (宽字符 *) _monetary_locale->wint_curr_symbol + 3;
	  *wc++ = L' ';
	  *wc++ = L'\0';
	  lc_monetary_ptr = (字符 *) wc;
	}
      _monetary_locale->int_curr_symbol = charfromwchar (monetary,
							 wint_curr_symbol);
      /* currency_symbol */
      _monetary_locale->wcurrency_symbol = getlocaleinfo (monetary,
							  LOCALE_SCURRENCY);
      /* As on Linux:  If the currency_symbol can't be represented in the
	 given charset, use int_curr_symbol. */
      如果 (lc_wcstombs (f_wctomb, NULL, _monetary_locale->wcurrency_symbol,
		       0, 真) == (size_t) -1)
	_monetary_locale->currency_symbol = _monetary_locale->int_curr_symbol;
      否则
	_monetary_locale->currency_symbol = charfromwchar (monetary,
							   wcurrency_symbol);
      /* mon_decimal_point and mon_thousands_sep */
      /* fa_IR or ps_AF.  Windows mon_decimal_point is slash and comma,
			  mon_thousands_sep is comma and dot, correct
			  are arabic separators. */
      如果 (!wcscmp (win_locale, L"fa-IR")
	  || !wcscmp (win_locale, L"ps-AF"))
	{
	  _monetary_locale->wmon_decimal_point = setlocaleinfo (monetary,
								0x066b);
	  _monetary_locale->wmon_thousands_sep = setlocaleinfo (monetary,
								0x066c);
	}
      否则
	{
	  _monetary_locale->wmon_decimal_point = getlocaleinfo (monetary,
							LOCALE_SMONDECIMALSEP);
	  _monetary_locale->wmon_thousands_sep = getlocaleinfo (monetary,
							LOCALE_SMONTHOUSANDSEP);
	}
      _monetary_locale->mon_decimal_point = charfromwchar (monetary,
							   wmon_decimal_point);
      _monetary_locale->mon_thousands_sep = charfromwchar (monetary,
							   wmon_thousands_sep);
      /* mon_grouping */
      _monetary_locale->mon_grouping = conv_grouping (win_locale,
						      LOCALE_SMONGROUPING,
						      &lc_monetary_ptr);
      /* positive_sign */
      _monetary_locale->wpositive_sign = getlocaleinfo (monetary,
							LOCALE_SPOSITIVESIGN);
      _monetary_locale->positive_sign = charfromwchar (monetary, wpositive_sign);
      /* negative_sign */
      _monetary_locale->wnegative_sign = getlocaleinfo (monetary,
							LOCALE_SNEGATIVESIGN);
      _monetary_locale->negative_sign = charfromwchar (monetary, wnegative_sign);
      /* int_frac_digits */
      *lc_monetary_ptr = (字符) getlocaleint (LOCALE_IINTLCURRDIGITS);
      _monetary_locale->int_frac_digits = lc_monetary_ptr++;
      /* frac_digits */
      *lc_monetary_ptr = (字符) getlocaleint (LOCALE_ICURRDIGITS);
      _monetary_locale->frac_digits = lc_monetary_ptr++;
      /* p_cs_precedes and int_p_cs_precedes */
      *lc_monetary_ptr = (字符) getlocaleint (LOCALE_IPOSSYMPRECEDES);
      _monetary_locale->p_cs_precedes
	    = _monetary_locale->int_p_cs_precedes = lc_monetary_ptr++;
      /* p_sep_by_space and int_p_sep_by_space */
      *lc_monetary_ptr = (字符) getlocaleint (LOCALE_IPOSSEPBYSPACE);
      _monetary_locale->p_sep_by_space
	    = _monetary_locale->int_p_sep_by_space = lc_monetary_ptr++;
      /* n_cs_precedes and int_n_cs_precedes */
      *lc_monetary_ptr = (字符) getlocaleint (LOCALE_INEGSYMPRECEDES);
      _monetary_locale->n_cs_precedes
	    = _monetary_locale->int_n_cs_precedes = lc_monetary_ptr++;
      /* n_sep_by_space and int_n_sep_by_space */
      *lc_monetary_ptr = (字符) getlocaleint (LOCALE_INEGSEPBYSPACE);
      _monetary_locale->n_sep_by_space
	    = _monetary_locale->int_n_sep_by_space = lc_monetary_ptr++;
      /* p_sign_posn and int_p_sign_posn */
      *lc_monetary_ptr = (字符) getlocaleint (LOCALE_IPOSSIGNPOSN);
      _monetary_locale->p_sign_posn
	    = _monetary_locale->int_p_sign_posn = lc_monetary_ptr++;
      /* n_sign_posn and int_n_sign_posn */
      *lc_monetary_ptr = (字符) getlocaleint (LOCALE_INEGSIGNPOSN);
      _monetary_locale->n_sign_posn
	    = _monetary_locale->int_n_sign_posn = lc_monetary_ptr++;
    }
  /* codeset */
  _monetary_locale->codeset = lc_monetary_ptr;
  lc_monetary_ptr = stpcpy (lc_monetary_ptr, charset) + 1;

  返回 shrink_locale_buf(_monetary_locale, _monetary_locale + 1,
			   new_lc_monetary_buf, lc_monetary_ptr,
			   lc_monetary_buf);
}

外部 "C" 整数
__set_lc_messages_from_win (常量 字符 *name,
			    常量 结构体 lc_messages_T *_C_messages_locale,
			    结构体 lc_messages_T *_messages_locale,
			    字符 **lc_messages_buf,
			    wctomb_p f_wctomb, 常量 字符 *charset)
{
  宽字符 win_locale[ENCODING_LEN + 1];
  整数 ret = __get_rfc5646_from_locale (name, win_locale);
  如果 (ret < 0)
    返回 ret;
  如果 (!ret && !strcmp (charset, "ASCII"))
    返回 0;

  字符 locale[ENCODING_LEN + 1];
  字符 *c, *c2;
  lc_msg_t *msg = NULL;

  /* C.foo is just a copy of "C" with fixed charset. */
  如果 (!ret)
    memcpy (_messages_locale, _C_messages_locale, 大小 (结构体 lc_messages_T));
  否则
    {
      strcpy (locale, name);
      /* Removes the charset from the locale and attach the modifer to the
	 language_TERRITORY part. */
      c = strchr (locale, '.');
      如果 (c)
	{
	  *c = '\0';
	  c2 = strchr (c + 1, '@');
	  /* Ignore @cjk* modifiers, they are newlib specials. */
	  如果 (c2 && !is_cjk_modifier (c2))
	    memmove (c, c2, strlen (c2) + 1);
	}
      /* Now search in the alphabetically order lc_msg array for the
	 locale. */
      lc_msg_t locale_key = { locale, NULL, NULL, NULL, NULL };
      msg = (lc_msg_t *) bsearch ((空 *) &locale_key, (空 *) lc_msg,
				  大小 lc_msg / 大小 *lc_msg,
				  大小 *lc_msg, locale_cmp);
      如果 (!msg)
	返回 0;
    }

  /* Evaluate string length in target charset.  Characters invalid in the
     target charset are simply ignored, as on Linux. */
  size_t len = 0;
  len += (strlen (charset) + 1);
  如果 (ret)
    {
      len += lc_wcstombs (f_wctomb, NULL, msg->yesexpr, 0) + 1;
      len += lc_wcstombs (f_wctomb, NULL, msg->noexpr, 0) + 1;
      len += lc_wcstombs (f_wctomb, NULL, msg->yesstr, 0) + 1;
      len += lc_wcstombs (f_wctomb, NULL, msg->nostr, 0) + 1;
      len += (wcslen (msg->yesexpr) + 1) * 大小 (宽字符);
      len += (wcslen (msg->noexpr) + 1) * 大小 (宽字符);
      len += (wcslen (msg->yesstr) + 1) * 大小 (宽字符);
      len += (wcslen (msg->nostr) + 1) * 大小 (宽字符);
      如果 (len % 1)
	++len;
    }
  /* Allocate. */
  字符 *new_lc_messages_buf = (字符 *) malloc (len);
  常量 字符 *lc_messages_end = new_lc_messages_buf + len;

  如果 (!new_lc_messages_buf)
    返回 -1;
  /* Copy over. */
  c = new_lc_messages_buf;
  /* codeset */
  _messages_locale->codeset = c;
  c = stpcpy (c, charset) + 1;
  如果 (ret)
    {
      _messages_locale->yesexpr = (常量 字符 *) c;
      len = lc_wcstombs (f_wctomb, c, msg->yesexpr, lc_messages_end - c);
      _messages_locale->noexpr = (常量 字符 *) (c += len + 1);
      len = lc_wcstombs (f_wctomb, c, msg->noexpr, lc_messages_end - c);
      _messages_locale->yesstr = (常量 字符 *) (c += len + 1);
      len = lc_wcstombs (f_wctomb, c, msg->yesstr, lc_messages_end - c);
      _messages_locale->nostr = (常量 字符 *) (c += len + 1);
      len = lc_wcstombs (f_wctomb, c, msg->nostr, lc_messages_end - c);
      c += len + 1;
      如果 ((uintptr_t) c % 1)
	++c;
      宽字符 *wc = (宽字符 *) c;
      _messages_locale->wyesexpr = (常量 宽字符 *) wc;
      wc = wcpcpy (wc, msg->yesexpr) + 1;
      _messages_locale->wnoexpr = (常量 宽字符 *) wc;
      wc = wcpcpy (wc, msg->noexpr) + 1;
      _messages_locale->wyesstr = (常量 宽字符 *) wc;
      wc = wcpcpy (wc, msg->yesstr) + 1;
      _messages_locale->wnostr = (常量 宽字符 *) wc;
      wcpcpy (wc, msg->nostr);
    }
  *lc_messages_buf = new_lc_messages_buf;
  返回 1;
}

常量 结构体 lc_collate_T _C_collate_locale =
{
  L"",
  __ascii_mbtowc,
  "ASCII"
};

/* Called from newlib's setlocale() if category is LC_COLLATE.  Stores
   LC_COLLATE locale information.  This is subsequently accessed by the
   below functions strcoll, strxfrm, wcscoll, wcsxfrm. */
外部 "C" 整数
__collate_load_locale (结构体 __locale_t *locale, 常量 字符 *name,
		       空 *f_mbtowc, 常量 字符 *charset)
{
  字符 *bufp = NULL;
  结构体 lc_collate_T *cop = NULL;

  宽字符 win_locale[ENCODING_LEN + 1];
  整数 ret = __get_rfc5646_from_locale (name, win_locale);
  如果 (ret < 0)
    返回 ret;
  如果 (ret)
    {
      bufp = (字符 *) malloc (1);	/* dummy */
      如果 (!bufp)
	返回 -1;
      cop = (结构体 lc_collate_T *) calloc (1, 大小 (结构体 lc_collate_T));
      如果 (!cop)
	{
	  free (bufp);
	  返回 -1;
	}
      wcscpy (cop->win_locale, win_locale);
      cop->mbtowc = (mbtowc_p) f_mbtowc;
      stpcpy (cop->codeset, charset);
    }
  结构体 __lc_cats tmp = locale->lc_cat[LC_COLLATE];
  locale->lc_cat[LC_COLLATE].ptr = !win_locale[0] ? &_C_collate_locale : cop;
  locale->lc_cat[LC_COLLATE].buf = bufp;
  /* If buf is not NULL, both pointers have been alloc'ed */
  如果 (tmp.buf)
    {
      free ((空 *) tmp.ptr);
      free (tmp.buf);
    }
  返回 0;
}

/* We use the Windows functions for locale-specific string comparison and
   transformation.  The advantage is that we don't need any files with
   collation information. */

外部 "C" 整数
wcscoll_l (常量 宽字符 *__restrict ws1, 常量 宽字符 *__restrict ws2,
	   结构体 __locale_t *locale)
{
  整数 ret;
  常量 宽字符 *collate_locale = __get_collate_locale (locale)->win_locale;

  如果 (!collate_locale[0])
    返回 wcscmp (ws1, ws2);
  ret = CompareStringEx (collate_locale, 0, ws1, -1, ws2, -1, NULL, NULL, 0);
  如果 (!ret)
    set_errno (EINVAL);
  返回 ret - CSTR_EQUAL;
}

外部 "C" 整数
wcscoll (常量 宽字符 *__restrict ws1, 常量 宽字符 *__restrict ws2)
{
  返回 wcscoll_l (ws1, ws2, __get_current_locale ());
}

外部 "C" 整数
strcoll_l (常量 字符 *__restrict s1, 常量 字符 *__restrict s2,
	   结构体 __locale_t *locale)
{
  size_t n1, n2;
  宽字符 *ws1, *ws2;
  tmp_pathbuf tp;
  整数 ret;
  常量 宽字符 *collate_locale = __get_collate_locale (locale)->win_locale;

  如果 (!collate_locale[0])
    返回 strcmp (s1, s2);
  mbtowc_p collate_mbtowc = __get_collate_locale (locale)->mbtowc;
  n1 = lc_mbstowcs (collate_mbtowc, NULL, s1, 0) + 1;
  ws1 = (n1 > NT_MAX_PATH ? (宽字符 *) malloc (n1 * 大小 (宽字符))
			  : tp.w_get ());
  lc_mbstowcs (collate_mbtowc, ws1, s1, n1);
  n2 = lc_mbstowcs (collate_mbtowc, NULL, s2, 0) + 1;
  ws2 = (n2 > NT_MAX_PATH ? (宽字符 *) malloc (n2 * 大小 (宽字符))
			  : tp.w_get ());
  lc_mbstowcs (collate_mbtowc, ws2, s2, n2);
  ret = CompareStringEx (collate_locale, 0, ws1, -1, ws2, -1, NULL, NULL, 0);
  如果 (n1 > NT_MAX_PATH)
    free (ws1);
  如果 (n2 > NT_MAX_PATH)
    free (ws2);
  如果 (!ret)
    set_errno (EINVAL);
  返回 ret - CSTR_EQUAL;
}

外部 "C" 整数
strcoll (常量 字符 *__restrict s1, 常量 字符 *__restrict s2)
{
  返回 strcoll_l (s1, s2, __get_current_locale ());
}

/* BSD.  Used from glob.cc, fnmatch.c and regcomp.c. */
外部 "C" 整数
__wcollate_range_cmp (wint_t c1, wint_t c2)
{
  宽字符 s1[3] = { (宽字符) c1, L'\0', L'\0' };
  宽字符 s2[3] = { (宽字符) c2, L'\0', L'\0' };

  /* Handle Unicode values >= 0x10000, convert to surrogate pair */
  如果 (c1 > 0xffff)
    {
      s1[0] = ((c1 - 0x10000) >> 10) + 0xd800;
      s1[1] = ((c1 - 0x10000) & 0x3ff) + 0xdc00;
    }
  如果 (c2 > 0xffff)
    {
      s2[0] = ((c2 - 0x10000) >> 10) + 0xd800;
      s2[1] = ((c2 - 0x10000) & 0x3ff) + 0xdc00;
    }
  返回 wcscoll (s1, s2);
}

/* Not so much BSD.  Used from glob.cc, fnmatch.c and regcomp.c.

   The args are pointers to wint_t strings.  This allows to compare
   against collating symbols. */
外部 "C" 整数
__wscollate_range_cmp (wint_t *c1, wint_t *c2,
		       size_t c1len, size_t c2len)
{
  宽字符 s1[c1len * 2 + 1];
  s1[0] = 0; /** # of chars if all are surrogates */
  宽字符 s2[c2len * 2 + 1];
  s2[0] = 0;

  /* wcscoll() ignores case in many locales. but we don't want that
     for filenames... */
  如果 ((iswupper (*c1) && !iswupper (*c2))
      || (iswlower (*c1) && !iswlower (*c2)))
    返回 *c1 - *c2;

  wcintowcs (s1, c1, c1len);
  wcintowcs (s2, c2, c2len);
  返回 wcscoll_l (s1, s2, __get_current_locale ());
}

常量 size_t ce_size = 大小 collating_element / 大小 *collating_element;
常量 size_t ce_e_size = 大小 *collating_element;

/* Check if UTF-32 input character `test' is in the same equivalence class
   as UTF-32 character 'eqv'.
   Note that we only recognize input in Unicode normalization form C, that
   is, we expect all letters to be composed.  A single character is all we
   look at.
   To check equivalence, decompose pattern letter and input letter into
   normalization form KD and check the base character for equality.  Also,
   convert all digits to the ASCII digits 0 - 9 and compare. */
外部 "C" 整数
is_unicode_equiv (wint_t test, wint_t eqv)
{
	宽字符 decomp_testc[24] = { 0 };
	宽字符 decomp_eqvc[24] = { 0 };
	宽字符 testc[3] = { 0 };
	宽字符 eqvc[3] = { 0 };

	/* For equivalence classes, case doesn't matter.  However, be careful.
	   Only convert chars which have a "upper" to "lower". */
	如果 (iswupper (eqv))
		eqv = towlower (eqv);
	如果 (iswupper (test))
		test = towlower (test);
	/* Convert to UTF-16 string */
	如果 (eqv > 0x10000) {
		eqvc[0] = ((eqv - 0x10000) >> 10) + 0xd800;
		eqvc[1] = ((eqv - 0x10000) & 0x3ff) + 0xdc00;
	} 否则
		eqvc[0] = eqv;
	如果 (test > 0x10000) {
		testc[0] = ((test - 0x10000) >> 10) + 0xd800;
		testc[1] = ((test - 0x10000) & 0x3ff) + 0xdc00;
	} 否则
		testc[0] = test;
	/* Convert to decomposed form */
	FoldStringW (MAP_COMPOSITE | MAP_FOLDCZONE | MAP_FOLDDIGITS,
		     eqvc, -1, decomp_eqvc, 24);
	FoldStringW (MAP_COMPOSITE | MAP_FOLDCZONE | MAP_FOLDDIGITS,
		     testc, -1, decomp_testc, 24);
	/* If they are equivalent, the base char must be the same. */
	如果 (decomp_eqvc[0] != decomp_testc[0])
		返回 0;
	/* If it's a surrogate pair, check the second char, too */
	如果 (decomp_eqvc[0] >= 0xd800 && decomp_eqvc[0] <= 0xdbff &&
	    decomp_eqvc[1] != decomp_testc[1])
		返回 0;
	返回 1;
}

静态 整数
comp_coll_elem (常量 空 *key, 常量 空 *array_member)
{
  collating_element_t *ckey = (collating_element_t *) key;
  collating_element_t *carray_member = (collating_element_t *) array_member;

  整数 ret = wcicmp ((常量 wint_t *) ckey->element,
		    (常量 wint_t *) carray_member->element);
  /* The locale in the collating_element array never has a codeset
     attached.  So the length of the collating_element locale is
     always <= length of the key locale, and that's all we need to
     check.  Also, if the collating_element locale is empty, we're
     all set. */
  如果 (ret == 0 && carray_member->locale[0])
    ret = strncmp (ckey->locale, carray_member->locale,
		   strlen (carray_member->locale));
  返回 ret;
}

外部 "C" 整数
is_unicode_coll_elem (常量 wint_t *test)
{
  collating_element_t ct = {
    (常量 字符32 *) test,
    __get_current_locale ()->categories[LC_COLLATE]
  };
  collating_element_t *cmatch;

  如果 (wcilen (test) == 1)
    返回 1;
  cmatch = (collating_element_t *)
	   bsearch (&ct, collating_element, ce_size, ce_e_size, comp_coll_elem);
  返回 !!cmatch;
}

静态 整数
comp_coll_elem_n (常量 空 *key, 常量 空 *array_member)
{
  collating_element_t *ckey = (collating_element_t *) key;
  collating_element_t *carray_member = (collating_element_t *) array_member;

  整数 ret = wcincmp ((常量 wint_t *) ckey->element,
		     (常量 wint_t *) carray_member->element,
		     wcilen ((常量 wint_t *) carray_member->element));
  /* The locale in the collating_element array never has a codeset
     attached.  So the length of the collating_element locale is
     always <= length of the key locale, and that's all we need to
     check.  Also, if the collating_element locale is empty, we're
     all set. */
  如果 (ret == 0 && carray_member->locale[0])
    ret = strncmp (ckey->locale, carray_member->locale,
		   strlen (carray_member->locale));
  返回 ret;
}

/* Return the number of UTF-32 chars making up the next full character in
   inp, taking valid collation elements in the current locale into account. */
外部 "C" size_t
next_unicode_char (wint_t *inp)
{
  collating_element_t ct = {
    (常量 字符32 *) inp,
    __get_current_locale ()->categories[LC_COLLATE]
  };
  collating_element_t *cmatch;

  如果 (wcilen (inp) > 1)
    {
      cmatch = (collating_element_t *)
	       bsearch (&ct, collating_element, ce_size, ce_e_size,
			comp_coll_elem_n);
      如果 (cmatch)
	返回 wcilen ((常量 wint_t *) cmatch->element);
    }
  返回 1;
}

外部 "C" size_t
wcsxfrm_l (宽字符 *__restrict ws1, 常量 宽字符 *__restrict ws2, size_t wsn,
	   结构体 __locale_t *locale)
{
  size_t ret;
  常量 宽字符 *collate_locale = __get_collate_locale (locale)->win_locale;

  如果 (!collate_locale[0])
    返回 wcslcpy (ws1, ws2, wsn);
  /* Don't use LCMAP_SORTKEY in conjunction with LCMAP_BYTEREV.  The cchDest
     parameter is used as byte count with LCMAP_SORTKEY but as char count with
     LCMAP_BYTEREV. */
  ret = LCMapStringEx (collate_locale, LCMAP_SORTKEY, ws2, -1, ws1,
		       wsn * 大小 (宽字符), NULL, NULL, 0);
  如果 (ret)
    {
      ret /= 大小 (宽字符);
      如果 (wsn)
	{
	  /* Byte swap the array ourselves here. */
	  循环 (size_t idx = 0; idx < ret; ++idx)
	    ws1[idx] = __builtin_bswap16 (ws1[idx]);
	  /* LCMapStringW returns byte count including the terminating NUL char.
	     wcsxfrm is supposed to return length in wchar_t excluding the NUL.
	     Since the array is only single byte NUL-terminated yet, make sure
	     the result is wchar_t-NUL terminated. */
	  如果 (ret < wsn)
	    ws1[ret] = L'\0';
	}
      返回 ret;
    }
  如果 (GetLastError () != ERROR_INSUFFICIENT_BUFFER)
    set_errno (EINVAL);
  否则
    {
      ret = LCMapStringEx (collate_locale, LCMAP_SORTKEY, ws2, -1,
			   NULL, 0, NULL, NULL, 0);
      如果 (ret)
	wsn = ret / 大小 (宽字符);
    }
  返回 wsn;
}

外部 "C" size_t
wcsxfrm (宽字符 *__restrict ws1, 常量 宽字符 *__restrict ws2, size_t wsn)
{
  返回 wcsxfrm_l (ws1, ws2, wsn, __get_current_locale ());
}

外部 "C" size_t
strxfrm_l (字符 *__restrict s1, 常量 字符 *__restrict s2, size_t sn,
	   结构体 __locale_t *locale)
{
  size_t ret = 0;
  size_t n2;
  宽字符 *ws2;
  tmp_pathbuf tp;
  常量 宽字符 *collate_locale = __get_collate_locale (locale)->win_locale;

  如果 (!collate_locale[0])
    返回 strlcpy (s1, s2, sn);
  mbtowc_p collate_mbtowc = __get_collate_locale (locale)->mbtowc;
  n2 = lc_mbstowcs (collate_mbtowc, NULL, s2, 0) + 1;
  ws2 = (n2 > NT_MAX_PATH ? (宽字符 *) malloc (n2 * 大小 (宽字符))
			  : tp.w_get ());
  如果 (ws2)
    {
      lc_mbstowcs (collate_mbtowc, ws2, s2, n2);
      /* The sort key is a NUL-terminated byte string. */
      ret = LCMapStringEx (collate_locale, LCMAP_SORTKEY, ws2, -1,
			  (PWCHAR) s1, sn, NULL, NULL, 0);
    }
  如果 (ret == 0)
    {
      ret = sn + 1;
      如果 (!ws2 || GetLastError () != ERROR_INSUFFICIENT_BUFFER)
	set_errno (EINVAL);
      否则
	ret = LCMapStringEx (collate_locale, LCMAP_SORTKEY, ws2, -1,
			     NULL, 0, NULL, NULL, 0);
    }
  如果 (ws2 && n2 > NT_MAX_PATH)
    free (ws2);
  /* LCMapStringW returns byte count including the terminating NUL character.
     strxfrm is supposed to return length excluding the NUL. */
  返回 ret - 1;
}

外部 "C" size_t
strxfrm (字符 *__restrict s1, 常量 字符 *__restrict s2, size_t sn)
{
  返回 strxfrm_l (s1, s2, sn, __get_current_locale ());
}

/* Fetch default ANSI codepage from locale info and generate a setlocale
   compatible character set code.  Called from newlib's setlocale(), if the
   charset isn't given explicitely in the POSIX compatible locale specifier. */
外部 "C" 空
__set_charset_from_locale (常量 字符 *loc, 字符 *charset)
{
  宽字符 win_locale[ENCODING_LEN + 1];
  字符 locale[ENCODING_LEN + 1];
  字符 *modifier;
  字符 *c;
  UINT cp;

  /* Cut out explicit codeset */
  stpcpy (locale, loc);
  modifier = strchr (loc, '@');
  如果 ((c = strchr (locale, '.')))
    stpcpy (c, modifier ?: "");
  /* Ignore @cjk* modifiers, they are newlib specials. */
  modifier = strchr (locale, '@');
  如果 (modifier && is_cjk_modifier (modifier))
    *modifier = '\0';

  default_codeset_t srch_dc = { locale, NULL };
  default_codeset_t *dc = (default_codeset_t *)
	 bsearch ((空 *) &srch_dc, (空 *) default_codeset,
		  大小 default_codeset / 大小 *default_codeset,
		  大小 *default_codeset, locale_cmp);
  如果 (dc)
    {
      stpcpy (charset, dc->codeset);
      返回;
    }

  /* "C" locale, or invalid locale? */
  如果 (__get_rfc5646_from_locale (locale, win_locale) <= 0)
    cp = 20127;
  否则 如果 (GetLocaleInfoEx (win_locale,
			    LOCALE_IDEFAULTANSICODEPAGE | LOCALE_RETURN_NUMBER,
			    (PWCHAR) &cp, 大小 cp))
    cp = 0;
  /* Translate codepage and lcid to a charset closely aligned with the default
     charsets defined in Glibc. */
  常量 字符 *cs;
  开关 (cp)
    {
    情况 20127:
      cs = "ASCII";
      中断;
    情况 874:
      cs = "CP874";
      中断;
    情况 932:
      cs = "EUCJP";
      中断;
    情况 936:
      cs = "GB2312";
      中断;
    情况 949:
      cs = "EUCKR";
      中断;
    情况 950:
      cs = "BIG5";
      中断;
    情况 1250:
      cs = "ISO-8859-2";
      中断;
    情况 1251:
      cs = "ISO-8859-5";
      中断;
    情况 1252:
      cs = "ISO-8859-1";
      中断;
    情况 1253:
      cs = "ISO-8859-7";
      中断;
    情况 1254:
      cs = "ISO-8859-9";
      中断;
    情况 1255:
      cs = "ISO-8859-8";
      中断;
    情况 1256:
      cs = "ISO-8859-6";
      中断;
    情况 1257:
      cs = "ISO-8859-13";
      中断;
    情况 1258:
      cs = "UTF-8";
      中断;
    默认:
      /* Some (pretty new) EU locales don't exist in GLibc and haven't been
	 catched above.  Check for @euro modifier again and make these locales
	 always use ISO-8859-15. */
      如果 (modifier && !strcmp (modifier + 1, "euro"))
	cs = "ISO-8859-15";
      否则
	cs = "UTF-8";
      中断;
    }
  stpcpy (charset, cs);
}

/* Called from fhandler_tty::setup_locale.  Set a codepage which reflects the
   internal charset setting.  This is *not* necessarily the Windows
   codepage connected to a locale by default, so we have to set this
   up explicitely. */
UINT
__eval_codepage_from_internal_charset ()
{
  常量 字符 *charset = __locale_charset (__get_global_locale ());
  UINT codepage = CP_UTF8; /* Default UTF8 */

  /* The internal charset names are well defined, so we can use shortcuts. */
  开关 (charset[0])
    {
    情况 'B': /* BIG5 */
      codepage = 950;
      中断;
    情况 'C': /* CPxxx */
      codepage = strtoul (charset + 2, NULL, 10);
      中断;
    情况 'E': /* EUCxx */
      开关 (charset[3])
	{
	情况 'J': /* EUCJP */
	  codepage = 20932;
	  中断;
	情况 'K': /* EUCKR */
	  codepage = 949;
	  中断;
	情况 'C': /* EUCCN */
	  codepage = 936;
	  中断;
	}
      中断;
    情况 'G': /* GBK/GB2312/GB18030 */
      codepage = (charset[2] == '1') ? 54936 : 936;
      中断;
    情况 'I': /* ISO-8859-x */
      codepage = strtoul (charset + 9, NULL, 10) + 28590;
      中断;
    情况 'S': /* SJIS */
      codepage = 932;
      中断;
    默认: /* All set to UTF8 already */
      中断;
    }
  返回 codepage;
}

/* This function is called from newlib's loadlocale if the locale identifier
   was invalid, one way or the other.  It looks for the file

     /usr/share/locale/locale.alias

   which is part of the gettext package, and if it finds the locale alias
   in that file, it replaces the locale with the correct locale string from
   that file.

   If successful, it returns a pointer to new_locale, NULL otherwise.*/
外部 "C" 字符 *
__set_locale_from_locale_alias (常量 字符 *locale, 字符 *new_locale)
{
  宽字符 wlocale[ENCODING_LEN + 1];
  宽字符 walias[ENCODING_LEN + 1];
#define LOCALE_ALIAS_LINE_LEN 255
  字符 alias_buf[LOCALE_ALIAS_LINE_LEN + 1], *c;
  宽字符 *wc;
  常量 字符 *alias, *replace;
  字符 *ret = NULL;

  FILE *fp = fopen ("/usr/share/locale/locale.alias", "rt");
  如果 (!fp)
    返回 NULL;
  /* The incoming locale is given in the application charset, or in
     the Cygwin internal charset.  We try both. */
  如果 (mbstowcs (wlocale, locale, ENCODING_LEN + 1) == (size_t) -1)
    sys_mbstowcs (wlocale, ENCODING_LEN + 1, locale);
  wlocale[ENCODING_LEN] = L'\0';
  /* Ignore @cjk* modifiers, they are newlib specials. */
  wc = wcschr (wlocale, L'@');
  如果 (wc && w_is_cjk_modifier (wc))
    *wc = L'\0';
  当 (fgets (alias_buf, LOCALE_ALIAS_LINE_LEN + 1, fp))
    {
      alias_buf[LOCALE_ALIAS_LINE_LEN] = '\0';
      c = strrchr (alias_buf, '\n');
      如果 (c)
	*c = '\0';
      c = alias_buf;
      c += strspn (c, " \t");
      如果 (!*c || *c == '#')
	继续;
      alias = c;
      c += strcspn (c, " \t");
      *c++ = '\0';
      c += strspn (c, " \t");
      如果 (*c == '#')
	继续;
      replace = c;
      c += strcspn (c, " \t");
      *c++ = '\0';
      如果 (strlen (replace) > ENCODING_LEN)
	继续;
      /* The file is latin1 encoded */
      lc_mbstowcs (__iso_mbtowc (1), walias, alias, ENCODING_LEN + 1);
      walias[ENCODING_LEN] = L'\0';
      如果 (!wcscmp (wlocale, walias))
	{
	  ret = strcpy (new_locale, replace);
	  中断;
	}
    }
  fclose (fp);
  返回 ret;
}

/* Can be called via rywin_internal (CW_INTERNAL_SETLOCALE) for application
   which really (think they) know what they are doing. */
外部 "C" 空
internal_setlocale ()
{
  /* Each setlocale from the environment potentially changes the
     multibyte representation of the CWD.  Therefore we have to
     reevaluate the CWD's posix path and store in the new charset.
     Same for the PATH environment variable. */
  /* FIXME: Other buffered paths might be affected as well. */
  /* FIXME: It could be necessary to convert the entire environment,
	    not just PATH. */
  tmp_pathbuf tp;
  字符 *path;
  宽字符 *w_path = NULL, *w_cwd;

  /* Don't do anything if the charset hasn't actually changed. */
  如果 (cygheap->locale.mbtowc == __get_global_locale ()->mbtowc)
    返回;

  debug_printf ("Global charset set to %s",
		__locale_charset (__get_global_locale ()));
  /* Fetch PATH and CWD and convert to wchar_t in previous charset. */
  path = getenv ("PATH");
  如果 (path && *path)	/* $PATH can be potentially unset. */
    {
      w_path = tp.w_get ();
      _sys_mbstowcs (cygheap->locale.mbtowc, w_path, 32768, path);
    }
  w_cwd = tp.w_get ();
  cwdstuff::acquire_write ();
  _sys_mbstowcs (cygheap->locale.mbtowc, w_cwd, 32768,
		   cygheap->cwd.get_posix ());
  /* Set charset for internal conversion functions. */
  cygheap->locale.mbtowc = __get_global_locale ()->mbtowc;
  如果 (cygheap->locale.mbtowc == __ascii_mbtowc)
    cygheap->locale.mbtowc = __utf8_mbtowc;
  /* Restore CWD and PATH in new charset. */
  cygheap->cwd.reset_posix (w_cwd);
  cwdstuff::release_write ();
  如果 (w_path)
    {
      字符 *c_path = tp.c_get ();
      sys_wcstombs (c_path, 32768, w_path);
      setenv ("PATH", c_path, 1);
    }
}

/* Called from dll_crt0_1, before fetching the command line from Windows.
   Set the internal charset according to the environment locale settings.
   Check if a required codepage is available, and only switch internal
   charset if so.
   Make sure to reset the application locale to "C" per POSIX. */
空
initial_setlocale ()
{
  字符 *ret = _setlocale_r (_REENT, LC_CTYPE, "");
  如果 (ret)
    internal_setlocale ();
}
