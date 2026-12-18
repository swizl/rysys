/*	$NetBSD: strptime.c,v 1.28 2008/04/28 20:23:01 martin Exp $	*/

/*-
 * Copyright (c) 1997, 1998, 2005, 2008 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code was contributed to The NetBSD Foundation by Klaus Klein.
 * Heavily optimised by David Laight
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE NETBSD FOUNDATION, INC. AND CONTRIBUTORS
 * ``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
 * TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE FOUNDATION OR CONTRIBUTORS
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

#ifdef __日月__
#include "winsup.h"
#endif

#include <sys/cdefs.h>
#if defined(LIBC_SCCS) && !defined(lint)
__RCSID("$NetBSD: strptime.c,v 1.28 2008/04/28 20:23:01 martin Exp $");
#endif

#ifdef __日月__
#ifdef __日月_musl运行库__
#include "setlocale.h"		/* 迁入的 locale 引擎（libc/locale） */
#else
#include "../locale/setlocale.h"
#endif
#else
#include "namespace.h"
#include <sys/localedef.h>
#endif
#include <ctype.h>
#include <stdlib.h>
#include <locale.h>
#include <string.h>
#include <time.h>
#include <tzfile.h>

#ifdef __TM_GMTOFF
# define TM_GMTOFF __TM_GMTOFF
#endif
#ifdef __TM_ZONE
# define TM_ZONE __TM_ZONE
#endif

#ifdef __weak_alias
__weak_alias(strptime,_strptime)
#endif

#define	_ctloc(x)		(_CurrentTimeLocale->x)

#define ALT_E			0x01
#define ALT_O			0x02
#define	LEGAL_ALT(x)		{ 如果 (alt_format & ~(x)) 返回 NULL; }

静态 常量 整数 _DAYS_BEFORE_MONTH[12] =
{0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};

#define SET_MDAY 1
#define SET_MON  2
#define SET_YEAR 4
#define SET_WDAY 8
#define SET_YDAY 16
#define SET_YMD  (SET_YEAR | SET_MON | SET_MDAY)

静态 常量 字符 gmt[4] = { "GMT" };

类型定义 结构体 _era_info_t {
  size_t num;		/* Only in first entry: Number of entries,
			   1 otherwise. */
  整数 dir;		/* Direction */
  长整型 offset;		/* Number of year closest to start_date in the era. */
  结构体 tm start;	/* Start date of era */
  结构体 tm end;	/* End date of era */
  CHAR *era_C;		/* Era string */
  CHAR *era_Y;		/* Replacement for %EY */
} era_info_t;

静态 空
释放纪元信息 (era_info_t *era_info)
{
  size_t num = era_info->num;

  循环 (size_t i = 0; i < num; ++i)
    {
      free (era_info[i].era_C);
      free (era_info[i].era_Y);
    }
  free (era_info);
}

静态 era_info_t *
取纪元信息 (常量 字符 *era, locale_t locale)
{
  字符 *c;
  era_info_t *ei = NULL;
  size_t num = 0, cur = 0, len;

  当 (*era)
    {
      ++num;
      era_info_t *tmp = (era_info_t *) realloc (ei, num * 大小 (era_info_t));
      如果 (!tmp)
	{
	  ei->num = cur;
	  释放纪元信息 (ei);
	  返回 NULL;
	}
      ei = tmp;
      ei[cur].num = 1;
      ei[cur].dir = (*era == '+') ? 1 : -1;
      era += 2;
      ei[cur].offset = strtol_l (era, &c, 10, locale);
      era = c + 1;
      ei[cur].start.tm_year = strtol_l (era, &c, 10, locale);
      /* Adjust offset for negative gregorian dates. */
      如果 (ei[cur].start.tm_year < 0)
	++ei[cur].start.tm_year;
      ei[cur].start.tm_mon = strtol_l (c + 1, &c, 10, locale);
      ei[cur].start.tm_mday = strtol_l (c + 1, &c, 10, locale);
      ei[cur].start.tm_hour = ei[cur].start.tm_min = ei[cur].start.tm_sec = 0;
      era = c + 1;
      如果 (era[0] == '-' && era[1] == '*')
	{
	  ei[cur].end = ei[cur].start;
	  ei[cur].start.tm_year = INT_MIN;
	  ei[cur].start.tm_mon = ei[cur].start.tm_mday = ei[cur].start.tm_hour
	  = ei[cur].start.tm_min = ei[cur].start.tm_sec = 0;
	  era += 3;
	}
      否则 如果 (era[0] == '+' && era[1] == '*')
	{
	  ei[cur].end.tm_year = INT_MAX;
	  ei[cur].end.tm_mon = 12;
	  ei[cur].end.tm_mday = 31;
	  ei[cur].end.tm_hour = 23;
	  ei[cur].end.tm_min = ei[cur].end.tm_sec = 59;
	  era += 3;
	}
      否则
	{
	  ei[cur].end.tm_year = strtol_l (era, &c, 10, locale);
	  /* Adjust offset for negative gregorian dates. */
	  如果 (ei[cur].end.tm_year < 0)
	    ++ei[cur].end.tm_year;
	  ei[cur].end.tm_mon = strtol_l (c + 1, &c, 10, locale);
	  ei[cur].end.tm_mday = strtol_l (c + 1, &c, 10, locale);
	  ei[cur].end.tm_mday = 31;
	  ei[cur].end.tm_hour = 23;
	  ei[cur].end.tm_min = ei[cur].end.tm_sec = 59;
	  era = c + 1;
	}
      /* era_C */
      c = strchr (era, ':');
      len = c - era;
      ei[cur].era_C = (CHAR *) malloc ((len + 1) * 大小 (CHAR));
      如果 (!ei[cur].era_C)
	{
	  ei->num = cur;
	  释放纪元信息 (ei);
	  返回 NULL;
	}
      strncpy (ei[cur].era_C, era, len);
      era += len;
      ei[cur].era_C[len] = '\0';
      /* era_Y */
      ++era;
      c = strchr (era, ';');
      如果 (!c)
	c = strchr (era, '\0');
      len = c - era;
      ei[cur].era_Y = (CHAR *) malloc ((len + 1) * 大小 (CHAR));
      如果 (!ei[cur].era_Y)
	{
	  free (ei[cur].era_C);
	  ei->num = cur;
	  释放纪元信息 (ei);
	  返回 NULL;
	}
      strncpy (ei[cur].era_Y, era, len);
      era += len;
      ei[cur].era_Y[len] = '\0';
      ++cur;
      如果 (*c)
	era = c + 1;
    }
  ei->num = num;
  返回 ei;
}

类型定义 结构体 _alt_digits_t {
  size_t num;
  字符 **digit;
  字符 *buffer;
} alt_digits_t;

静态 alt_digits_t *
取替代数字 (常量 字符 *alt_digits)
{
  alt_digits_t *adi;
  常量 字符 *a, *e;
  字符 *aa, *ae;
  size_t len;

  adi = (alt_digits_t *) calloc (1, 大小 (alt_digits_t));
  如果 (!adi)
    返回 NULL;

  /* Compute number of alt_digits. */
  adi->num = 1;
  循环 (a = alt_digits; (e = strchr (a, ';')) != NULL; a = e + 1)
      ++adi->num;
  /* Allocate the `digit' array, which is an array of `num' pointers into
     `buffer'. */
  adi->digit = (CHAR **) calloc (adi->num, 大小 (CHAR **));
  如果 (!adi->digit)
    {
      free (adi);
      返回 NULL;
    }
  /* Compute memory required for `buffer'. */
  len = strlen (alt_digits);
  /* Allocate it. */
  adi->buffer = (CHAR *) malloc ((len + 1) * 大小 (CHAR));
  如果 (!adi->buffer)
    {
      free (adi->digit);
      free (adi);
      返回 NULL;
    }
  /* Store digits in it. */
  strcpy (adi->buffer, alt_digits);
  /* Store the pointers into `buffer' into the appropriate `digit' slot. */
  循环 (len = 0, aa = adi->buffer; (ae = strchr (aa, ';')) != NULL;
       ++len, aa = ae + 1)
    {
      *ae = '\0';
      adi->digit[len] = aa;
    }
  adi->digit[len] = aa;
  返回 adi;
}

静态 空
释放替代数字 (alt_digits_t *adi)
{
  free (adi->digit);
  free (adi->buffer);
  free (adi);
}

静态 常量 无符号 字符 *
查找替代数字 (常量 无符号 字符 *bp, alt_digits_t *adi, uint *pval)
{
  /* This is rather error-prone, but the entire idea of alt_digits
     isn't thought out well.  If you start to look for matches at the
     start, there's a high probability that you find short matches but
     the entire translation is wrong.  So we scan the alt_digits array
     from the highest to the lowest digits instead, hoping that it's
     more likely to catch digits consisting of multiple characters. */
  循环 (整数 i = (整数) adi->num - 1; i >= 0; --i)
    {
      size_t len = strlen (adi->digit[i]);
      如果 (!strncmp ((常量 字符 *) bp, adi->digit[i], len))
	{
	  *pval = i;
	  返回 bp + len;
	}
    }
  返回 NULL;
}

静态 整数
是否闰年 (整数 year)
{
  返回 (year % 4) == 0 && ((year % 100) != 0 || (year % 400) == 0);
}

静态 整数
首日 (整数 year)
{
  整数 ret = 4;

  当 (--year >= 1970)
    ret = (ret + 365 + 是否闰年 (year)) % 7;
  返回 ret;
}

/* This simplifies the calls to __conv_num enormously. */
#define ALT_DIGITS	((alt_format & ALT_O) ? *alt_digits : NULL)

#define conv_num(_b,_d,_l,_u,_a)	\
		({							\
		  常量 无符号 字符 *_ret;				\
		  _ret = 转换数字((_b),(_d),(_l),(_u),(_a));		\
		  如果 (!_ret)						\
		    返回 NULL;					\
		  _ret;							\
		})

静态 常量 无符号 字符 *转换数字(常量 无符号 字符 *, 整数 *, uint, uint,
				     alt_digits_t *);
静态 常量 无符号 字符 *查找字符串(常量 无符号 字符 *, 整数 *,
					常量 字符 * 常量 *,
					常量 字符 * 常量 *, 整数,
					locale_t);

静态 字符 *
解析时间(常量 字符 *buf, 常量 字符 *fmt, 结构体 tm *tm,
	   era_info_t **era_info, alt_digits_t **alt_digits,
	   locale_t locale)
{
	无符号 字符 c;
	常量 无符号 字符 *bp;
	整数 alt_format, i, split_year = 0;
	era_info_t *era = NULL;
	整数 era_offset, got_eoff = 0;
	整数 saw_padding;
	无符号 长整型 width;
	常量 字符 *new_fmt;
	uint ulim;
	整数 ymd = 0;
	布尔类型 got_I = 假;
	布尔类型 got_pm = 假;

	bp = (常量 无符号 字符 *)buf;
	常量 结构体 lc_time_T *_CurrentTimeLocale = __get_time_locale (locale);

	当 (bp != NULL && (c = *fmt++) != '\0') {
		/* Clear `alternate' modifier prior to new conversion. */
		saw_padding = 0;
		width = 0;
		alt_format = 0;
		i = 0;

		/* Eat up white-space. */
		如果 (isspace_l(c, locale)) {
			当 (isspace_l(*bp, locale))
				bp++;
			继续;
		}

		如果 (c != '%')
			跳转 literal;


again:		开关 (c = *fmt++) {
		情况 '%':	/* "%%" is converted to "%". */
literal:
			如果 (c != *bp++)
				返回 NULL;
			LEGAL_ALT(0);
			继续;

		/*
		 * "Alternative" modifiers. Just set the appropriate flag
		 * and start over again.
		 */
		情况 'E':	/* "%E?" alternative conversion modifier. */
			LEGAL_ALT(0);
			alt_format |= ALT_E;
			如果 (!*era_info && *_CurrentTimeLocale->era)
			  *era_info = 取纪元信息 (_CurrentTimeLocale->era,
						    locale);
			跳转 again;

		情况 'O':	/* "%O?" alternative conversion modifier. */
			LEGAL_ALT(0);
			alt_format |= ALT_O;
			如果 (!*alt_digits && *_CurrentTimeLocale->alt_digits)
			  *alt_digits =
			      取替代数字 (_CurrentTimeLocale->alt_digits);
			跳转 again;
		情况 '0':
		情况 '+':
			LEGAL_ALT(0);
			如果 (saw_padding)
			  返回 NULL;
			saw_padding = 1;
			跳转 again;
		情况 '1': 情况 '2': 情况 '3': 情况 '4': 情况 '5':
		情况 '6': 情况 '7': 情况 '8': 情况 '9':
			/* POSIX-1.2008 maximum field width.  Per POSIX,
			   the width is only defined for the 'C', 'F', and 'Y'
			   conversion specifiers. */
			LEGAL_ALT(0);
			{
			  字符 *end;
			  width = strtoul_l (fmt - 1, &end, 10, locale);
			  fmt = (常量 字符 *) end;
			  跳转 again;
			}
		/*
		 * "Complex" conversion rules, implemented through recursion.
		 */
		情况 'c':	/* Date and time, using the locale's format. */
			new_fmt = (alt_format & ALT_E)
				  ? _ctloc (era_d_t_fmt) : _ctloc(c_fmt);
			LEGAL_ALT(ALT_E);
			ymd |= SET_WDAY | SET_YMD;
			跳转 recurse;

		情况 'D':	/* The date as "%m/%d/%y". */
			new_fmt = "%m/%d/%y";
			LEGAL_ALT(0);
			ymd |= SET_YMD;
			跳转 recurse;

		情况 'F':	/* The date as "%Y-%m-%d". */
			{
			  LEGAL_ALT(0);
			  字符 *tmp = 解析时间 ((常量 字符 *) bp, "%Y-%m-%d",
						  tm, era_info, alt_digits,
						  locale);
			  /* width max chars converted, default 10, < 6 => 6 */
			  如果 (tmp && (字符 *) bp +
				(!width ? 10 : width < 6 ? 6 : width) < tmp)
			    返回 NULL;
			  bp = (常量 无符号 字符 *) tmp;
			  ymd |= SET_YMD;
			  继续;
			}

		情况 'R':	/* The time as "%H:%M". */
			new_fmt = "%H:%M";
			LEGAL_ALT(0);
			跳转 recurse;

		情况 'r':	/* The time in 12-hour clock representation. */
			new_fmt =_ctloc(ampm_fmt);
			LEGAL_ALT(0);
			跳转 recurse;

		情况 'T':	/* The time as "%H:%M:%S". */
			new_fmt = "%H:%M:%S";
			LEGAL_ALT(0);
			跳转 recurse;

		情况 'X':	/* The time, using the locale's format. */
			new_fmt = (alt_format & ALT_E)
				  ? _ctloc (era_t_fmt) : _ctloc(X_fmt);
			LEGAL_ALT(ALT_E);
			跳转 recurse;

		情况 'x':	/* The date, using the locale's format. */
			new_fmt = (alt_format & ALT_E)
				  ? _ctloc (era_d_fmt) : _ctloc(x_fmt);
			LEGAL_ALT(ALT_E);
			ymd |= SET_YMD;
		    recurse:
			bp = (常量 无符号 字符 *)
			     解析时间((常量 字符 *)bp, new_fmt, tm,
					era_info, alt_digits, locale);
			继续;

		/*
		 * "Elementary" conversion rules.
		 */
		情况 'A':	/* The day of week, using the locale's form. */
		情况 'a':
			bp = 查找字符串(bp, &tm->tm_wday, _ctloc(weekday),
					_ctloc(wday), 7, locale);
			LEGAL_ALT(0);
			ymd |= SET_WDAY;
			继续;

		情况 'B':	/* The month, using the locale's form. */
		情况 'b':
		情况 'h':
			bp = 查找字符串(bp, &tm->tm_mon, _ctloc(month),
					_ctloc(mon), 12, locale);
			LEGAL_ALT(0);
			ymd |= SET_WDAY;
			继续;

		情况 'C':	/* The century number. */
			LEGAL_ALT(ALT_E);
			ymd |= SET_YEAR;
			如果 ((alt_format & ALT_E) && *era_info)
			  {
			    /* With E modifier, an era.  We potentially
			       don't know the era offset yet, so we have to
			       store the value in a local variable.
			       The final computation of tm_year is only done
			       right before this function returns. */
			    size_t num = (*era_info)->num;
			    循环 (size_t i = 0; i < num; ++i)
			      如果 (!strncmp ((常量 字符 *) bp,
					    (*era_info)[i].era_C,
					    strlen ((*era_info)[i].era_C)))
				{
				  era = (*era_info) + i;
				  bp += strlen (era->era_C);
				  中断;
				}
			    如果 (!era)
			      返回 NULL;
			    继续;
			  }
			i = 20;
			循环 (ulim = 99; width && width < 2; ++width)
			  ulim /= 10;
			bp = conv_num(bp, &i, 0, ulim, NULL);

			i = i * 100 - TM_YEAR_BASE;
			如果 (split_year)
				i += tm->tm_year % 100;
			split_year = 1;
			tm->tm_year = i;
			era = NULL;
			got_eoff = 0;
			继续;

		情况 'd':	/* The day of month. */
		情况 'e':
			LEGAL_ALT(ALT_O);
			ymd |= SET_MDAY;
			bp = conv_num(bp, &tm->tm_mday, 1, 31, ALT_DIGITS);
			继续;

		情况 'k':	/* The hour (24-hour clock representation). */
			LEGAL_ALT(0);
			fallthrough;
		情况 'H':
			LEGAL_ALT(ALT_O);
			bp = conv_num(bp, &tm->tm_hour, 0, 23, ALT_DIGITS);
			got_I = 假;
			继续;

		情况 'l':	/* The hour (12-hour clock representation). */
			LEGAL_ALT(0);
			fallthrough;
		情况 'I':
			LEGAL_ALT(ALT_O);
			bp = conv_num(bp, &tm->tm_hour, 1, 12, ALT_DIGITS);
			如果 (tm->tm_hour == 12)
				tm->tm_hour = 0;
			got_I = 真;
			继续;

		情况 'j':	/* The day of year. */
			i = 1;
			bp = conv_num(bp, &i, 1, 366, NULL);
			tm->tm_yday = i - 1;
			LEGAL_ALT(0);
			ymd |= SET_YDAY;
			继续;

		情况 'M':	/* The minute. */
			LEGAL_ALT(ALT_O);
			bp = conv_num(bp, &tm->tm_min, 0, 59, ALT_DIGITS);
			继续;

		情况 'm':	/* The month. */
			LEGAL_ALT(ALT_O);
			ymd |= SET_MON;
			i = 1;
			bp = conv_num(bp, &i, 1, 12, ALT_DIGITS);
			tm->tm_mon = i - 1;
			继续;

		情况 'p':	/* The locale's equivalent of AM/PM. */
			bp = 查找字符串(bp, &i, _ctloc(am_pm), NULL, 2,
					 locale);
			got_pm = (i == 1);
			LEGAL_ALT(0);
			继续;

		情况 'q':	/* The quarter year. GNU extension. */
			LEGAL_ALT(0);
			i = 1;
			bp = conv_num(bp, &i, 1, 4, ALT_DIGITS);
			tm->tm_mon = (i - 1)*3;
			ymd |= SET_MON;
			继续;

		情况 'S':	/* The seconds. */
			LEGAL_ALT(ALT_O);
			bp = conv_num(bp, &tm->tm_sec, 0, 61, ALT_DIGITS);
			继续;

		情况 's' :	/* The seconds since Unix epoch - GNU extension */
		    {
			长整型 长整型 sec;
			time_t t;
			字符 *end;
			save_errno save;

			LEGAL_ALT(0);
			sec = strtoll_l ((字符 *)bp, &end, 10, locale);
			t = sec;
			如果 (end == (字符 *)bp
			    || errno != 0
			    || t != sec
			    || localtime_r (&t, tm) != tm)
			    返回 NULL;
			bp = (常量 无符号 字符 *)end;
			ymd |= SET_YDAY | SET_WDAY | SET_YMD;
			中断;
		    }

		情况 'U':	/* The week of year, beginning on sunday. */
		情况 'W':	/* The week of year, beginning on monday. */
			/*
			 * XXX This is bogus, as we can not assume any valid
			 * information present in the tm structure at this
			 * point to calculate a real value, so just check the
			 * range for now.
			 */
			 LEGAL_ALT(ALT_O);
			 bp = conv_num(bp, &i, 0, 53, ALT_DIGITS);
			 继续;

		情况 'u':	/* The day of week, beginning on monday. */
			LEGAL_ALT(ALT_O);
			ymd |= SET_WDAY;
			bp = conv_num(bp, &i, 1, 7, ALT_DIGITS);
			tm->tm_wday = i % 7;
			继续;
		情况 'w':	/* The day of week, beginning on sunday. */
			LEGAL_ALT(ALT_O);
			ymd |= SET_WDAY;
			bp = conv_num(bp, &tm->tm_wday, 0, 6, ALT_DIGITS);
			继续;

		情况 'Y':	/* The year. */
			LEGAL_ALT(ALT_E);
			ymd |= SET_YEAR;
			如果 ((alt_format & ALT_E) && *era_info)
			  {
			    布尔类型 gotit = 假;
			    size_t num = (*era_info)->num;
			    (*era_info)->num = 1;
			    循环 (size_t i = 0; i < num; ++i)
			      {
				era_info_t *tmp_ei = (*era_info) + i;
				字符 *tmp = 解析时间 ((常量 字符 *) bp,
							tmp_ei->era_Y,
							tm, &tmp_ei,
							alt_digits, locale);
				如果 (tmp)
				  {
				    bp = (常量 无符号 字符 *) tmp;
				    gotit = 真;
				    中断;
				  }
			      }
			    (*era_info)->num = num;
			    如果 (gotit)
			      继续;
			    返回 NULL;
			  }
			i = TM_YEAR_BASE;	/* just for data sanity... */
			循环 (ulim = 9999; width && width < 4; ++width)
			  ulim /= 10;
			bp = conv_num(bp, &i, 0, ulim, NULL);
			tm->tm_year = i - TM_YEAR_BASE;
			era = NULL;
			got_eoff = 0;
			继续;

		情况 'y':	/* The year within 100 years of the century or era. */
			/* LEGAL_ALT(ALT_E | ALT_O); */
			ymd |= SET_YEAR;
			如果 ((alt_format & ALT_E) && *era_info)
			  {
			    /* With E modifier, the offset to the start date
			       of the era specified with %EC.  We potentially
			       don't know the era yet, so we have to store the
			       value in a local variable, just like era itself.
			       The final computation of tm_year is only done
			       right before this function returns. */
			    bp = conv_num(bp, &era_offset, 0, UINT_MAX, NULL);
			    got_eoff = 1;
			    继续;
			  }
			bp = conv_num(bp, &i, 0, 99, ALT_DIGITS);

			如果 (split_year) /* preserve century */
				i += (tm->tm_year / 100) * 100;
			否则 {
				split_year = 1;
				如果 (i <= 68)
					i = i + 2000 - TM_YEAR_BASE;
				否则
					i = i + 1900 - TM_YEAR_BASE;
			}
			tm->tm_year = i;
			era = NULL;
			got_eoff = 0;
			继续;

		情况 'Z':
			tzset();
			如果 (strncmp((常量 字符 *)bp, gmt, 3) == 0) {
				tm->tm_isdst = 0;
#ifdef TM_GMTOFF
				如果 (CYGWIN_VERSION_CHECK_FOR_EXTRA_TM_MEMBERS)
				  tm->TM_GMTOFF = 0;
#endif
#ifdef TM_ZONE
				如果 (CYGWIN_VERSION_CHECK_FOR_EXTRA_TM_MEMBERS)
				  tm->TM_ZONE = gmt;
#endif
				bp += 3;
			} 否则 {
				常量 无符号 字符 *ep;

				ep = 查找字符串(bp, &i,
						 (常量 字符 * 常量 *)tzname,
						  NULL, 2, locale);
				如果 (ep != NULL) {
					tm->tm_isdst = i;
#ifdef TM_GMTOFF
					如果 (CYGWIN_VERSION_CHECK_FOR_EXTRA_TM_MEMBERS)
#ifdef __日月_musl运行库__
					  tm->TM_GMTOFF = -(_timezone);
#else
					  tm->TM_GMTOFF = -(timezone);
#endif
#endif
#ifdef TM_ZONE
					如果 (CYGWIN_VERSION_CHECK_FOR_EXTRA_TM_MEMBERS)
					  tm->TM_ZONE = tzname[i];
#endif
				}
				bp = ep;
			}
			继续;

		/*
		 * Miscellaneous conversions.
		 */
		情况 'n':	/* Any kind of white-space. */
		情况 't':
			当 (isspace_l(*bp, locale))
				bp++;
			LEGAL_ALT(0);
			继续;


		默认:	/* Unknown/unsupported conversion. */
			返回 NULL;
		}

	}

	如果 (got_I && got_pm)
	  tm->tm_hour += 12;

	如果 (bp && (era || got_eoff))
	  {
	    /* Default to current era. */
	    如果 (!era)
	      era = *era_info;
	    /* Default to first year of era if offset is missing */
	    如果 (!got_eoff)
	      era_offset = era->offset;
	    tm->tm_year = (era->start.tm_year != INT_MIN
			   ? era->start.tm_year : era->end.tm_year)
			   + (era_offset - era->offset) * era->dir;
	    /* Check if year falls into the era.  If not, it's an
	       invalid combination of era and offset. */
	    如果 (era->start.tm_year > tm->tm_year
		|| era->end.tm_year < tm->tm_year)
	      返回 NULL;
	    tm->tm_year -= TM_YEAR_BASE;
	  }

	如果 ((ymd & SET_YMD) == SET_YMD)
	  {
	    /* all of tm_year, tm_mon and tm_mday, but... */
	    如果 (!(ymd & SET_YDAY))
	      {
		/* ...not tm_yday, so fill it in */
		tm->tm_yday = _DAYS_BEFORE_MONTH[tm->tm_mon] + tm->tm_mday;
		如果 (!是否闰年 (tm->tm_year + TM_YEAR_BASE)
		    || tm->tm_mon < 2)
		  tm->tm_yday--;
		ymd |= SET_YDAY;
	      }
	  }
	否则 如果 ((ymd & (SET_YEAR | SET_YDAY)) == (SET_YEAR | SET_YDAY))
	  {
	    /* both of tm_year and tm_yday, but... */
	    如果 (!(ymd & SET_MON))
	      {
		/* ...not tm_mon, so fill it in, and/or... */
		如果 (tm->tm_yday < _DAYS_BEFORE_MONTH[1])
		  tm->tm_mon = 0;
		否则
		  {
		    整数 leap = 是否闰年 (tm->tm_year + TM_YEAR_BASE);
		    循环 (i = 2; i < 12; ++i)
		      如果 (tm->tm_yday < _DAYS_BEFORE_MONTH[i] + leap)
			中断;
		    tm->tm_mon = i - 1;
		  }
	      }
	    如果 (!(ymd & SET_MDAY))
	      {
		/* ...not tm_mday, so fill it in */
		tm->tm_mday = tm->tm_yday - _DAYS_BEFORE_MONTH[tm->tm_mon];
		如果 (!是否闰年 (tm->tm_year + TM_YEAR_BASE)
		    || tm->tm_mon < 2)
		  tm->tm_mday++;
	      }
	  }

	如果 ((ymd & (SET_YEAR | SET_YDAY | SET_WDAY)) == (SET_YEAR | SET_YDAY))
	  {
	    /* fill in tm_wday */
	    整数 fday = 首日 (tm->tm_year + TM_YEAR_BASE);
	    tm->tm_wday = (fday + tm->tm_yday) % 7;
	  }
	返回 (字符 *) bp;
}

#ifdef __日月_musl运行库__
/* musl 的 <time.h> 不声明 strptime_l，必须显式给 C 链接（导出 ABI）。 */
外部 "C"
#endif
字符 *
strptime_l (常量 字符 *__restrict buf, 常量 字符 *__restrict fmt,
	    结构体 tm *__restrict tm, locale_t locale)
{
  era_info_t *era_info = NULL;
  alt_digits_t *alt_digits = NULL;
  字符 *ret = 解析时间 (buf, fmt, tm, &era_info, &alt_digits, locale);
  如果 (era_info)
    释放纪元信息 (era_info);
  如果 (alt_digits)
    释放替代数字 (alt_digits);
  返回 ret;
}

字符 *
strptime (常量 字符 *__restrict buf, 常量 字符 *__restrict fmt,
	  结构体 tm *__restrict tm)
{
  era_info_t *era_info = NULL;
  alt_digits_t *alt_digits = NULL;
  字符 *ret = 解析时间 (buf, fmt, tm, &era_info, &alt_digits,
			  __get_current_locale ());
  如果 (era_info)
    释放纪元信息 (era_info);
  如果 (alt_digits)
    释放替代数字 (alt_digits);
  返回 ret;
}

静态 常量 无符号 字符 *
转换数字(常量 无符号 字符 *buf, 整数 *dest, uint llim, uint ulim,
	 alt_digits_t *alt_digits)
{
	uint result = 0;
	无符号 字符 ch;

	如果 (alt_digits)
	  buf = 查找替代数字 (buf, alt_digits, &result);
	否则
	  {
	    /* The limit also determines the number of valid digits. */
	    uint rulim = ulim;

	    ch = *buf;
	    如果 (ch < '0' || ch > '9')
		    返回 NULL;

	    做 {
		    result *= 10;
		    result += ch - '0';
		    rulim /= 10;
		    ch = *++buf;
	    } 当 ((result * 10 <= ulim) && rulim && ch >= '0' && ch <= '9');
	  }

	如果 (result < llim || result > ulim)
		返回 NULL;

	*dest = result;
	返回 buf;
}

静态 常量 无符号 字符 *
查找字符串(常量 无符号 字符 *bp, 整数 *tgt, 常量 字符 * 常量 *n1,
	    常量 字符 * 常量 *n2, 整数 c, locale_t locale)
{
	整数 i;
	无符号 整数 len;

	/* check full name - then abbreviated ones */
	循环 (; n1 != NULL; n1 = n2, n2 = NULL) {
		循环 (i = 0; i < c; i++, n1++) {
			len = strlen(*n1);
			如果 (strncasecmp_l(*n1, (常量 字符 *)bp, len,
					  locale) == 0) {
				*tgt = i;
				返回 bp + len;
			}
		}
	}

	/* Nothing matched */
	返回 NULL;
}
