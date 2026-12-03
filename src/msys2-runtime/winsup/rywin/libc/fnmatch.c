/*
 * Copyright (c) 1989, 1993, 1994
 *	The Regents of the University of California.  All rights reserved.
 *
 * This code is derived from software contributed to Berkeley by
 * Guido van Rossum.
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
 * 4. Neither the name of the University nor the names of its contributors
 *    may be used to endorse or promote products derived from this software
 *    without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE REGENTS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE REGENTS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

#if defined(LIBC_SCCS) && !defined(lint)
静态 字符 sccsid[] = "@(#)fnmatch.c	8.2 (Berkeley) 4/16/94";
#endif /* LIBC_SCCS and not lint */
#include "winsup.h"
#include <sys/cdefs.h>
__FBSDID("$FreeBSD: head/lib/libc/gen/fnmatch.c 288309 2015-09-27 12:52:18Z jilles $");

/*
 * Function fnmatch() as specified in POSIX 1003.2-1992, section B.6.
 * Compares a filename or pathname to a pattern.
 */

/*
 * Some notes on multibyte character support:
 * 1. Patterns with illegal byte sequences match nothing.
 * 2. Illegal byte sequences in the "string" argument are handled by treating
 *    them as single-byte characters with a value of the first byte of the
 *    sequence cast to wint_t.
 * 3. Multibyte conversion state objects (mbstate_t) are passed around and
 *    used for most, but not all, conversions. Further work will be required
 *    to support state-dependent encodings.
 */

#include <fnmatch.h>
#include <limits.h>
#include <string.h>
#include <wchar.h>
#include <wctype.h>

#include "collate.h"

#define	EOS	'\0'

#define RANGE_MATCH     1
#define RANGE_NOMATCH   0
#define RANGE_ERROR     (-1)

静态 整数 rangematch(常量 wint_t *, wint_t *, 整数, wint_t **, mbstate_t *);

整数
fnmatch(常量 字符 *in_pattern, 常量 字符 *in_string, 整数 flags)
{
	size_t pclen = strlen (in_pattern);
	size_t sclen = strlen (in_string);
	wint_t *pattern = (wint_t *) alloca ((pclen + 1) * 大小 (wint_t));
	wint_t *string = (wint_t *) alloca ((sclen + 1) * 大小 (wint_t));

	常量 wint_t *stringstart = string;
	常量 wint_t *bt_pattern, *bt_string;
	mbstate_t patmbs = { 0 };
	mbstate_t strmbs = { 0 };
	mbstate_t bt_patmbs, bt_strmbs;
	wint_t *newp;
	wint_t *c;
	wint_t *pc, *sc;

	pclen = mbsnrtowci (pattern, &in_pattern, (size_t) -1, pclen, &patmbs);
	如果 (pclen == (size_t) -1)
		返回 (FNM_NOMATCH);
	pattern[pclen] = '\0';
	sclen = mbsnrtowci (string, &in_string, (size_t) -1, sclen, &strmbs);
	如果 (sclen == (size_t) -1)
		返回 (FNM_NOMATCH);
	string[sclen] = '\0';

	bt_pattern = bt_string = NULL;
	循环 (;;) {
		pc = pattern++;
		sc = string;
		开关 (*pc) {
		情况 EOS:
			如果 ((flags & FNM_LEADING_DIR) && *sc == '/')
				返回 (0);
			如果 (*sc == EOS)
				返回 (0);
			跳转 backtrack;
		情况 '?':
			如果 (*sc == EOS)
				返回 (FNM_NOMATCH);
			如果 (*sc == '/' && (flags & FNM_PATHNAME))
				跳转 backtrack;
			如果 (*sc == '.' && (flags & FNM_PERIOD) &&
			    (string == stringstart ||
			    ((flags & FNM_PATHNAME) && *(string - 1) == '/')))
				跳转 backtrack;
			++string;
			中断;
		情况 '*':
			c = pattern;
			/* Collapse multiple stars. */
			当 (*c == '*')
				*c = *++pattern;

			如果 (*sc == '.' && (flags & FNM_PERIOD) &&
			    (string == stringstart ||
			    ((flags & FNM_PATHNAME) && *(string - 1) == '/')))
				跳转 backtrack;

			/* Optimize for pattern with * at end or before /. */
			如果 (*c == EOS)
				如果 (flags & FNM_PATHNAME)
					返回 ((flags & FNM_LEADING_DIR) ||
					    wcichr(string, '/') == NULL ?
					    0 : FNM_NOMATCH);
				否则
					返回 (0);
			否则 如果 (*c == '/' && flags & FNM_PATHNAME) {
				如果 ((string = wcichr(string, '/')) == NULL)
					返回 (FNM_NOMATCH);
				中断;
			}

			/*
			 * First try the shortest match for the '*' that
			 * could work. We can forget any earlier '*' since
			 * there is no way having it match more characters
			 * can help us, given that we are already here.
			 */
			bt_pattern = pattern;
			bt_patmbs = patmbs;
			bt_string = string;
			bt_strmbs = strmbs;
			中断;
		情况 '[':
			如果 (*sc == EOS)
				返回 (FNM_NOMATCH);
			如果 (*sc == '/' && (flags & FNM_PATHNAME))
				跳转 backtrack;
			如果 (*sc == '.' && (flags & FNM_PERIOD) &&
			    (string == stringstart ||
			    ((flags & FNM_PATHNAME) && *(string - 1) == '/')))
				跳转 backtrack;

			整数 ret = rangematch(pattern, sc, flags, &newp,
					     &patmbs);
			开关 (ret) {
			情况 RANGE_ERROR:
				跳转 norm;
			情况 RANGE_NOMATCH:
				跳转 backtrack;
			默认: /* > 0 ... case RANGE_MATCH */
				pattern = newp;
				中断;
			}
			string += ret;
			中断;
		情况 '\\':
			如果 (!(flags & FNM_NOESCAPE)) {
				pc = pattern++;
			}
			fallthrough;
		默认:
		norm:
			++string;
			如果 (*pc == *sc)
				;
			否则 如果 ((flags & FNM_CASEFOLD) &&
				 (towlower(*pc) == towlower(*sc)))
				;
			否则 {
		backtrack:
				/*
				 * If we have a mismatch (other than hitting
				 * the end of the string), go back to the last
				 * '*' seen and have it match one additional
				 * character.
				 */
				如果 (bt_pattern == NULL)
					返回 (FNM_NOMATCH);
				sc = (wint_t *) bt_string;
				如果 (*sc == EOS)
					返回 (FNM_NOMATCH);
				如果 (*sc == '/' && flags & FNM_PATHNAME)
					返回 (FNM_NOMATCH);
				++bt_string;
				pattern = (wint_t *) bt_pattern;
				patmbs = bt_patmbs;
				string = (wint_t *) bt_string;
				strmbs = bt_strmbs;
			}
			中断;
		}
	}
	/* NOTREACHED */
}

/* Return value is either '\0', ':', '.', '=', or '[' if no class
   expression found.  cptr_p is set to the next character which needs
   checking. */
静态 内联 wint_t
check_classes_expr(常量 wint_t **cptr_p, wint_t *classbuf, size_t classbufsize)
{
	常量 wint_t *ctype = NULL;
	常量 wint_t *cptr = *cptr_p;

	如果 (*cptr == '[' &&
	    (cptr[1] == ':' || cptr[1] == '.' || cptr[1] == '=')) {
		ctype = ++cptr;
		当 (*++cptr && (*cptr != *ctype || cptr[1] != ']'))
			;
		如果 (!*cptr)
			返回 '\0';
		如果 (classbuf) {
			常量 wint_t *class_p = ctype + 1;
			size_t clen = cptr - class_p;

			如果 (clen < classbufsize)
				*wcipncpy (classbuf, class_p, clen) = '\0';
			否则
				ctype = NULL;
		}
		cptr += 2; /* Advance cptr to next char after class expr. */
	}
	*cptr_p = cptr;
	返回 ctype ? *ctype : '[';
}

静态 整数
rangematch(常量 wint_t *pattern, wint_t *test, 整数 flags, wint_t **newp,
    mbstate_t *patmbs)
{
	整数 negate, ok;
	wint_t *c, *c2;
	//size_t pclen;
	常量 wint_t *origpat;
	size_t tlen = next_unicode_char (test);

	/*
	 * A bracket expression starting with an unquoted circumflex
	 * character produces unspecified results (IEEE 1003.2-1992,
	 * 3.13.2).  This implementation treats it like '!', for
	 * consistency with the regular expression syntax.
	 * J.T. Conklin (conklin@ngai.kaleida.com)
	 */
	如果 ( (negate = (*pattern == '!' || *pattern == '^')) )
		++pattern;

	如果 (flags & FNM_CASEFOLD) {
		循环 (整数 idx = 0; idx < tlen; ++idx)
			test[idx] = towlower(test[idx]);
	}

	/*
	 * A right bracket shall lose its special meaning and represent
	 * itself in a bracket expression if it occurs first in the list.
	 * -- POSIX.2 2.8.3.2
	 */
	ok = 0;
	origpat = pattern;
	循环 (;;) {
		wint_t wclass[64], wclass2[64];
		字符 cclass[64];
		wint_t ctype;
		size_t clen = 1, c2len = 1;

		如果 (*pattern == ']' && pattern > origpat) {
			pattern++;
			中断;
		} 否则 如果 (*pattern == '\0') {
			返回 (RANGE_ERROR);
		} 否则 如果 (*pattern == '/' && (flags & FNM_PATHNAME)) {
			返回 (RANGE_NOMATCH);
		} 否则 如果 (*pattern == '\\' && !(flags & FNM_NOESCAPE))
			pattern++;
		开关 (ctype = check_classes_expr (&pattern, wclass, 64)) {
		情况 ':':
			/* No worries, char classes are ASCII-only */
			wcitoascii (cclass, wclass);
			如果 (iswctype (*test, wctype (cclass)))
				ok = 1;
			继续;
		情况 '=':
			如果 (wcilen (wclass) == 1 &&
			    is_unicode_equiv (*test, *wclass))
				ok = 1;
			继续;
		情况 '.':
			如果 (!is_unicode_coll_elem (wclass))
				返回 (RANGE_NOMATCH);
			c = wclass;
			clen = wcilen (wclass);
			中断;
		默认:
			c = (wint_t *) pattern++;
			中断;
		}
		如果 (flags & FNM_CASEFOLD) {
			循环 (整数 idx = 0; idx < tlen; ++idx)
				c[idx] = towlower(c[idx]);
		}

		如果 (*pattern == '-' && *(pattern + 1) != EOS &&
		    *(pattern + 1) != ']') {
			如果 (*++pattern == '\\' && !(flags & FNM_NOESCAPE))
				如果 (*pattern != EOS)
					pattern++;
			常量 wint_t *orig_pattern = pattern;
			开关 (ctype = check_classes_expr (&pattern, wclass2,
							    64)) {
			情况 '.':
				如果 (!is_unicode_coll_elem (wclass2))
					返回 (RANGE_NOMATCH);
				c2 = wclass2;
				c2len = wcilen (wclass2);
				中断;
			默认:
				pattern = orig_pattern;
				c2 = (wint_t *) pattern++;
			}
			如果 (*c2 == EOS)
				返回 (RANGE_ERROR);

			如果 (flags & FNM_CASEFOLD) {
				循环 (整数 idx = 0; idx < tlen; ++idx)
					c2[idx] = towlower(c2[idx]);
			}

			如果 ((!__get_current_collate_locale ()->win_locale[0]) ?
			    *c <= *test && *test <= *c2 :
			       __wscollate_range_cmp(c, test, clen, tlen) <= 0
			    && __wscollate_range_cmp(test, c2, tlen, c2len) <= 0
			   )
				ok = 1;
		} 否则 如果 (clen == tlen && wcincmp (c, test, clen) == 0)
			ok = 1;
	}

	*newp = (wint_t *) pattern;
	返回 (ok == negate ? RANGE_NOMATCH : tlen);
}
