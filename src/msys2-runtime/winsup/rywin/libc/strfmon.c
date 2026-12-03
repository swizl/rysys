/*-
 * Copyright (c) 2001 Alexey Zelkin <phantom@FreeBSD.org>
 * All rights reserved.
 *
 * Copyright (c) 2011 The FreeBSD Foundation
 * All rights reserved.
 * Portions of this software were developed by David Chisnall
 * under sponsorship from the FreeBSD Foundation.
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 *
 */

#define __日月内部__
#define _GNU_SOURCE
#include <sys/cdefs.h>
__FBSDID("$FreeBSD$");

#include <sys/types.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <locale.h>
#include <monetary.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef __日月__
#include "xlocale_private.h"
#else
#include "../locale/setlocale.h"
#define __get_locale()		__get_current_locale()
#define FIX_LOCALE(__l)
#define localeconv_l		__localeconv_l
#endif

/* internal flags */
#define	NEED_GROUPING		0x01	/* print digits grouped (default) */
#define	SIGN_POSN_USED		0x02	/* '+' or '(' usage flag */
#define	LOCALE_POSN		0x04	/* use locale defined +/- (default) */
#define	PARENTH_POSN		0x08	/* enclose negative amount in () */
#define	SUPRESS_CURR_SYMBOL	0x10	/* suppress the currency from output */
#define	LEFT_JUSTIFY		0x20	/* left justify */
#define	USE_INTL_CURRENCY	0x40	/* use international currency symbol */
#define IS_NEGATIVE		0x80	/* is argument value negative ? */

/* internal macros */
#define PRINT(CH) do {						\
	if (dst >= s + maxsize)					\
		goto e2big_error;				\
	*dst++ = CH;						\
} while (0)

#define PRINTS(STR) do {					\
	char *tmps = STR;					\
	while (*tmps != '\0')					\
		PRINT(*tmps++);					\
} while (0)

#define GET_NUMBER(VAR)	do {					\
	VAR = 0;						\
	while (isdigit((unsigned char)*fmt)) {			\
		if (VAR > INT_MAX / 10)				\
			goto e2big_error;			\
		VAR *= 10;					\
		VAR += *fmt - '0';				\
		if (VAR < 0)					\
			goto e2big_error;			\
		fmt++;						\
	}							\
} while (0)

#define GRPCPY(howmany) do {					\
	int i = howmany;					\
	while (i-- > 0) {					\
		avalue_size--;					\
		*--bufend = *(avalue+avalue_size+padded);	\
	}							\
} while (0)

#define GRPSEP do {						\
	*--bufend = thousands_sep;				\
	groups++;						\
} while (0)

静态 空 __setup_vars(整数, 字符 *, 字符 *, 字符 *, 字符 **);
静态 整数 __calc_left_pad(整数, 字符 *);
静态 字符 *__format_grouped_double(双精度, 整数 *, 整数, 整数, 整数);

静态 ssize_t
vstrfmon_l(字符 * __restrict s, size_t maxsize, locale_t loc,
		常量 字符 * __restrict format, va_list ap)
{
	字符		*dst;		/* output destination pointer */
	常量 字符	*fmt;		/* current format poistion pointer */
	结构体 lconv	*lc;		/* pointer to lconv structure */
	字符		*asciivalue;	/* formatted double pointer */

	整数		flags;		/* formatting options */
	整数		pad_char;	/* padding character */
	整数		pad_size;	/* pad size */
	整数		width;		/* field width */
	整数		left_prec;	/* left precision */
	整数		right_prec;	/* right precision */
	双精度		value;		/* just value */
	字符		space_char = ' '; /* space after currency */

	字符		cs_precedes,	/* values gathered from struct lconv */
			sep_by_space,
			sign_posn,
			*signstr,
			*currency_symbol;

	字符		*tmpptr;	/* temporary vars */
	整数		sverrno;
	FIX_LOCALE(loc);


	lc = localeconv_l(loc);
	dst = s;
	fmt = format;
	asciivalue = NULL;
	currency_symbol = NULL;
	pad_size = 0;

	当 (*fmt) {
		/* pass nonformating characters AS IS */
		如果 (*fmt != '%')
			跳转 literal;

		/* '%' found ! */

		/* "%%" mean just '%' */
		如果 (*(fmt+1) == '%') {
			fmt++;
	literal:
			PRINT(*fmt++);
			继续;
		}

		/* set up initial values */
		flags = (NEED_GROUPING|LOCALE_POSN);
		pad_char = ' ';		/* padding character is "space" */
		left_prec = -1;		/* no left precision specified */
		right_prec = -1;	/* no right precision specified */
		width = -1;		/* no width specified */
		value = 0;		/* we have no value to print now */

		/* Flags */
		当 (1) {
			开关 (*++fmt) {
				情况 '=':	/* fill character */
					pad_char = *++fmt;
					如果 (pad_char == '\0')
						跳转 format_error;
					继续;
				情况 '^':	/* not group currency  */
					flags &= ~(NEED_GROUPING);
					继续;
				情况 '+':	/* use locale defined signs */
					如果 (flags & SIGN_POSN_USED)
						跳转 format_error;
					flags |= (SIGN_POSN_USED|LOCALE_POSN);
					继续;
				情况 '(':	/* enclose negatives with () */
					如果 (flags & SIGN_POSN_USED)
						跳转 format_error;
					flags |= (SIGN_POSN_USED|PARENTH_POSN);
					继续;
				情况 '!':	/* suppress currency symbol */
					flags |= SUPRESS_CURR_SYMBOL;
					继续;
				情况 '-':	/* alignment (left)  */
					flags |= LEFT_JUSTIFY;
					继续;
				默认:
					中断;
			}
			中断;
		}

		/* field Width */
		如果 (isdigit((无符号 字符)*fmt)) {
			GET_NUMBER(width);
			/* Do we have enough space to put number with
			 * required width ?
			 */
			如果 ((无符号 整数)width >= maxsize - (dst - s))
				跳转 e2big_error;
		}

		/* Left precision */
		如果 (*fmt == '#') {
			如果 (!isdigit((无符号 字符)*++fmt))
				跳转 format_error;
			GET_NUMBER(left_prec);
			如果 ((无符号 整数)left_prec >= maxsize - (dst - s))
				跳转 e2big_error;
		}

		/* Right precision */
		如果 (*fmt == '.') {
			如果 (!isdigit((无符号 字符)*++fmt))
				跳转 format_error;
			GET_NUMBER(right_prec);
			如果 ((无符号 整数)right_prec >= maxsize - (dst - s) -
			    left_prec)
				跳转 e2big_error;
		}

		/* Conversion Characters */
		开关 (*fmt++) {
			情况 'i':	/* use internaltion currency format */
				flags |= USE_INTL_CURRENCY;
				中断;
			情况 'n':	/* use national currency format */
				flags &= ~(USE_INTL_CURRENCY);
				中断;
			默认:	/* required character is missing or
					   premature EOS */
				跳转 format_error;
		}

		如果 (currency_symbol != NULL)
			free(currency_symbol);
		如果 (flags & USE_INTL_CURRENCY) {
			currency_symbol = strdup(lc->int_curr_symbol);
			如果 (currency_symbol != NULL)
				space_char = *(currency_symbol+3);
		} 否则
			currency_symbol = strdup(lc->currency_symbol);

		如果 (currency_symbol == NULL)
			跳转 end_error;			/* ENOMEM. */

		/* value itself */
		value = va_arg(ap, 双精度);

		/* detect sign */
		如果 (value < 0) {
			flags |= IS_NEGATIVE;
			value = -value;
		}

		/* fill left_prec with amount of padding chars */
		如果 (left_prec >= 0) {
			pad_size = __calc_left_pad((flags ^ IS_NEGATIVE),
							currency_symbol) -
				   __calc_left_pad(flags, currency_symbol);
			如果 (pad_size < 0)
				pad_size = 0;
		}

		如果 (asciivalue != NULL)
			free(asciivalue);
		asciivalue = __format_grouped_double(value, &flags,
				left_prec, right_prec, pad_char);
		如果 (asciivalue == NULL)
			跳转 end_error;		/* errno already set     */
						/* to ENOMEM by malloc() */

		/* set some variables for later use */
		__setup_vars(flags, &cs_precedes, &sep_by_space,
				&sign_posn, &signstr);

		/*
		 * Description of some LC_MONETARY's values:
		 *
		 * p_cs_precedes & n_cs_precedes
		 *
		 * = 1 - $currency_symbol precedes the value
		 *       for a monetary quantity with a non-negative value
		 * = 0 - symbol succeeds the value
		 *
		 * p_sep_by_space & n_sep_by_space
                 *
		 * = 0 - no space separates $currency_symbol
		 *       from the value for a monetary quantity with a
		 *	 non-negative value
		 * = 1 - space separates the symbol from the value
		 * = 2 - space separates the symbol and the sign string,
		 *       if adjacent.
                 *
		 * p_sign_posn & n_sign_posn
                 *
		 * = 0 - parentheses enclose the quantity and the
		 *	 $currency_symbol
		 * = 1 - the sign string precedes the quantity and the
		 *       $currency_symbol
		 * = 2 - the sign string succeeds the quantity and the
		 *       $currency_symbol
		 * = 3 - the sign string precedes the $currency_symbol
		 * = 4 - the sign string succeeds the $currency_symbol
                 *
		 */

		tmpptr = dst;

		当 (pad_size-- > 0)
			PRINT(' ');

		如果 (sign_posn == 0 && (flags & IS_NEGATIVE))
			PRINT('(');

		如果 (cs_precedes == 1) {
			如果 (sign_posn == 1 || sign_posn == 3) {
				PRINTS(signstr);
				如果 (sep_by_space == 2)		/* XXX: ? */
					PRINT(' ');
			}

			如果 (!(flags & SUPRESS_CURR_SYMBOL)) {
				PRINTS(currency_symbol);

				如果 (sign_posn == 4) {
					如果 (sep_by_space == 2)
						PRINT(space_char);
					PRINTS(signstr);
					如果 (sep_by_space == 1)
						PRINT(' ');
				} 否则 如果 (sep_by_space == 1)
					PRINT(space_char);
			}
		} 否则 如果 (sign_posn == 1)
			PRINTS(signstr);

		PRINTS(asciivalue);

		如果 (cs_precedes == 0) {
			如果 (sign_posn == 3) {
				如果 (sep_by_space == 1)
					PRINT(' ');
				PRINTS(signstr);
			}

			如果 (!(flags & SUPRESS_CURR_SYMBOL)) {
				如果 ((sign_posn == 3 && sep_by_space == 2)
				    || (sep_by_space == 1
				    && (sign_posn == 0
				    || sign_posn == 1
				    || sign_posn == 2
				    || sign_posn == 4)))
					PRINT(space_char);
				PRINTS(currency_symbol); /* XXX: len */
				如果 (sign_posn == 4) {
					如果 (sep_by_space == 2)
						PRINT(' ');
					PRINTS(signstr);
				}
			}
		}

		如果 (sign_posn == 2) {
			如果 (sep_by_space == 2)
				PRINT(' ');
			PRINTS(signstr);
		}

		如果 (sign_posn == 0 && (flags & IS_NEGATIVE))
			PRINT(')');

		如果 (dst - tmpptr < width) {
			如果 (flags & LEFT_JUSTIFY) {
				当 (dst - tmpptr < width)
					PRINT(' ');
			} 否则 {
				pad_size = dst-tmpptr;
				memmove(tmpptr + width-pad_size, tmpptr,
				    pad_size);
				memset(tmpptr, ' ', width-pad_size);
				dst += width-pad_size;
			}
		}
	}

	PRINT('\0');
	free(asciivalue);
	free(currency_symbol);
	返回 (dst - s - 1);	/* return size of put data except trailing '\0' */

e2big_error:
	errno = E2BIG;
	跳转 end_error;

format_error:
	errno = EINVAL;

end_error:
	sverrno = errno;
	如果 (asciivalue != NULL)
		free(asciivalue);
	如果 (currency_symbol != NULL)
		free(currency_symbol);
	errno = sverrno;
	返回 (-1);
}
ssize_t
strfmon_l(字符 * __restrict s, size_t maxsize, locale_t loc, 常量 字符 * __restrict format,
    ...)
{
	size_t ret;
	va_list ap;
	va_start(ap, format);
	ret = vstrfmon_l(s, maxsize, loc, format, ap);
	va_end(ap);
	返回 ret;
}

ssize_t
strfmon(字符 * __restrict s, size_t maxsize, 常量 字符 * __restrict format,
    ...)
{
	size_t ret;
	va_list ap;
	va_start(ap, format);
	ret = vstrfmon_l(s, maxsize, __get_locale(), format, ap);
	va_end(ap);
	返回 ret;
}


静态 空
__setup_vars(整数 flags, 字符 *cs_precedes, 字符 *sep_by_space,
		字符 *sign_posn, 字符 **signstr) {

	结构体 lconv *lc = localeconv();

	如果 ((flags & IS_NEGATIVE) && (flags & USE_INTL_CURRENCY)) {
		*cs_precedes = lc->int_n_cs_precedes;
		*sep_by_space = lc->int_n_sep_by_space;
		*sign_posn = (字符) ((flags & PARENTH_POSN) ? 0 : lc->int_n_sign_posn);
		*signstr = (字符 *) ((lc->negative_sign[0] == '\0') ? "-"
		    : lc->negative_sign);
	} 否则 如果 (flags & USE_INTL_CURRENCY) {
		*cs_precedes = lc->int_p_cs_precedes;
		*sep_by_space = lc->int_p_sep_by_space;
		*sign_posn = (字符) ((flags & PARENTH_POSN) ? 0 : lc->int_p_sign_posn);
		*signstr = lc->positive_sign;
	} 否则 如果 (flags & IS_NEGATIVE) {
		*cs_precedes = lc->n_cs_precedes;
		*sep_by_space = lc->n_sep_by_space;
		*sign_posn = (字符) ((flags & PARENTH_POSN) ? 0 : lc->n_sign_posn);
		*signstr = (字符 *) ((lc->negative_sign[0] == '\0') ? "-"
		    : lc->negative_sign);
	} 否则 {
		*cs_precedes = lc->p_cs_precedes;
		*sep_by_space = lc->p_sep_by_space;
		*sign_posn = (字符) ((flags & PARENTH_POSN) ? 0 : lc->p_sign_posn);
		*signstr = (字符 *) lc->positive_sign;
	}

	/* Set defult values for unspecified information. */
	如果 (*cs_precedes != 0)
		*cs_precedes = 1;
	如果 (*sep_by_space == CHAR_MAX)
		*sep_by_space = 0;
	如果 (*sign_posn == CHAR_MAX)
		*sign_posn = 0;
}

静态 整数
__calc_left_pad(整数 flags, 字符 *cur_symb) {

	字符 cs_precedes, sep_by_space, sign_posn, *signstr;
	整数 left_chars = 0;

	__setup_vars(flags, &cs_precedes, &sep_by_space, &sign_posn, &signstr);

	如果 (cs_precedes != 0) {
		left_chars += strlen(cur_symb);
		如果 (sep_by_space != 0)
			left_chars++;
	}

	开关 (sign_posn) {
		情况 1:
			left_chars += strlen(signstr);
			中断;
		情况 3:
		情况 4:
			如果 (cs_precedes != 0)
				left_chars += strlen(signstr);
	}
	返回 (left_chars);
}

静态 整数
get_groups(整数 size, 字符 *grouping) {

	整数	chars = 0;

	如果 (*grouping == CHAR_MAX || *grouping <= 0)	/* no grouping ? */
		返回 (0);

	当 (size > (整数)*grouping) {
		chars++;
		size -= (整数)*grouping++;
		/* no more grouping ? */
		如果 (*grouping == CHAR_MAX)
			中断;
		/* rest grouping with same value ? */
		如果 (*grouping == 0) {
			chars += (size - 1) / *(grouping - 1);
			中断;
		}
	}
	返回 (chars);
}

/* convert double to ASCII */
静态 字符 *
__format_grouped_double(双精度 value, 整数 *flags,
			整数 left_prec, 整数 right_prec, 整数 pad_char) {

	字符		*rslt;
	字符		*avalue;
	整数		avalue_size;

	size_t		bufsize;
	字符		*bufend;

	整数		padded;

	结构体 lconv	*lc = localeconv();
	字符		*grouping;
	字符		decimal_point;
	字符		thousands_sep;

	整数 groups = 0;

	grouping = lc->mon_grouping;
	decimal_point = *lc->mon_decimal_point;
	如果 (decimal_point == '\0')
		decimal_point = *lc->decimal_point;
	thousands_sep = *lc->mon_thousands_sep;
	如果 (thousands_sep == '\0')
		thousands_sep = *lc->thousands_sep;

	/* fill left_prec with default value */
	如果 (left_prec == -1)
		left_prec = 0;

	/* fill right_prec with default value */
	如果 (right_prec == -1) {
                如果 (*flags & USE_INTL_CURRENCY)
                        right_prec = lc->int_frac_digits;
                否则
                        right_prec = lc->frac_digits;

		如果 (right_prec == CHAR_MAX)	/* POSIX locale ? */
			right_prec = 2;
	}

	如果 (*flags & NEED_GROUPING)
		left_prec += get_groups(left_prec, grouping);

	/* convert to string */
	avalue_size = asprintf(&avalue, "%*.*f", left_prec + right_prec + 1,
	    right_prec, value);
	如果 (avalue_size < 0)
		返回 (NULL);

	/* make sure that we've enough space for result string */
	bufsize = avalue_size * 2 + 1;
	rslt = calloc(1, bufsize);
	如果 (rslt == NULL) {
		free(avalue);
		返回 (NULL);
	}
	bufend = rslt + bufsize - 1;	/* reserve space for trailing '\0' */

	/* skip spaces at beginning */
	padded = 0;
	当 (avalue[padded] == ' ') {
		padded++;
		avalue_size--;
	}

	如果 (right_prec > 0) {
		bufend -= right_prec;
		memcpy(bufend, avalue + avalue_size+padded-right_prec,
		    right_prec);
		*--bufend = decimal_point;
		avalue_size -= (right_prec + 1);
	}

	如果 ((*flags & NEED_GROUPING) &&
	    thousands_sep != '\0' &&	/* XXX: need investigation */
	    *grouping != CHAR_MAX &&
	    *grouping > 0) {
		当 (avalue_size > (整数)*grouping) {
			GRPCPY(*grouping);
			GRPSEP;
			grouping++;

			/* no more grouping ? */
			如果 (*grouping == CHAR_MAX)
				中断;

			/* rest grouping with same value ? */
			如果 (*grouping == 0) {
				grouping--;
				当 (avalue_size > *grouping) {
					GRPCPY(*grouping);
					GRPSEP;
				}
			}
		}
		如果 (avalue_size != 0)
			GRPCPY(avalue_size);
		padded -= groups;

	} 否则 {
		bufend -= avalue_size;
		memcpy(bufend, avalue+padded, avalue_size);
		如果 (right_prec == 0)
			padded--;	/* decrease assumed $decimal_point */
	}

	/* do padding with pad_char */
	如果 (padded > 0) {
		bufend -= padded;
		memset(bufend, pad_char, padded);
	}

	bufsize = bufsize - (bufend - rslt) + 1;
	memmove(rslt, bufend, bufsize);
	free(avalue);
	返回 (rslt);
}
