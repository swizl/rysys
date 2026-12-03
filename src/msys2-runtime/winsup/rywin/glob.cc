/*
 * Copyright (c) 1989, 1993
 *	The Regents of the University of California.  All rights reserved.
 *
 * This code is derived from software contributed to Berkeley by
 * Guido van Rossum.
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

#ifdef __日月__
#include "winsup.h"
#endif

#if defined(LIBC_SCCS) && !defined(lint)
静态 字符 sccsid[] = "@(#)glob.c	8.3 (Berkeley) 10/13/93";
#endif /* LIBC_SCCS and not lint */
#include <sys/cdefs.h>
__FBSDID("$FreeBSD: src/lib/libc/gen/glob.c,v 1.28 2010/05/12 17:44:00 gordon Exp $");

/*
 * glob(3) -- a superset of the one defined in POSIX 1003.2.
 *
 * The [!...] convention to negate a range is supported (SysV, Posix, ksh).
 *
 * Optional extra services, controlled by flags not defined by POSIX:
 *
 * GLOB_QUOTE:
 *	Escaping convention: \ inhibits any special meaning the following
 *	character might have (except \ at end of string is retained).
 * GLOB_MAGCHAR:
 *	Set in gl_flags if pattern contained a globbing character.
 * GLOB_NOMAGIC:
 *	Same as GLOB_NOCHECK, but it will only append pattern if it did
 *	not contain any magic characters.  [Used in csh style globbing]
 * GLOB_ALTDIRFUNC:
 *	Use alternately specified directory access functions.
 * GLOB_TILDE:
 *	expand ~user/foo to the /home/dir/of/user/foo
 * GLOB_BRACE:
 *	expand {1,2}{a,b} to 1a 1b 2a 2b
 * gl_matchc:
 *	Number of matches in the current invocation of glob.
 */

/*
 * Some notes on multibyte character support:
 * 1. Patterns with illegal byte sequences match nothing - even if
 *    GLOB_NOCHECK is specified.
 * 2. Illegal byte sequences in filenames are handled by treating them as
 *    single-byte characters with a value of the first byte of the sequence
 *    cast to wint_t.
 * 3. State-dependent encodings are not currently supported.
 */

#include <sys/param.h>
#include <sys/stat.h>

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <glob.h>
#include <limits.h>
#include <pwd.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <wchar.h>
#include <wctype.h>

#include "collate.h"

#ifdef __日月__
#define Cchar(c)	(ignore_case_with_glob ? towlower (c) : (c))
#endif

#undef MAXPATHLEN
#define MAXPATHLEN 8192

#define	DOLLAR		'$'
#define	DOT		'.'
#define	COLON		':'
#define	EQUALS		'='
#define	EOS		'\0'
#define	LBRACKET	'['
#define	NOT		'!'
#define	QUESTION	'?'
#define	QUOTE		'\\'
#define	RANGE		'-'
#define	RBRACKET	']'
#define	SEP		'/'
#define	STAR		'*'
#define	TILDE		'~'
#define	UNDERSCORE	'_'
#define	LBRACE		'{'
#define	RBRACE		'}'
#define	SLASH		'/'
#define	COMMA		','

#ifndef DEBUG

#define	M_QUOTE		0x40000000U
#define	M_PROTECT	0x20000000U
#define	M_MASK		0x70ffffffU
#define	M_COLL_MASK	0x700000ffU
#define	M_CHAR		0x00ffffffU

类型定义 wint_t Char;

#else

#define	M_QUOTE		0x80
#define	M_PROTECT	0x40
#define	M_MASK		0xff
#define	M_CHAR		0x7f

类型定义 字符 Char;

#endif


#define	CHAR(c)		((Char)((c)&M_CHAR))
#define	META(c)		((Char)((c)|M_QUOTE))
#define	M_ALL		META('*')
#define	M_END		META(']')
#define	M_NOT		META('!')
#define	M_ONE		META('?')
#define	M_RNG		META('-')
#define	M_SET		META('[')
#define	M_NAMED		META(':')
#define	M_EQUIV		META('=')
#define	M_COLL(_ccnt)	META('.' | ((_ccnt) << 8))
#define M_COLL_P(_c)	(((_c) & M_COLL_MASK) == META('.'))
#define M_COLL_CNT(_c)	(((_c) & ~M_COLL_MASK) >> 8)
#define	ismeta(c)	(((c)&M_QUOTE) != 0)

静态 整数	 compare(常量 空 *, 常量 空 *);
静态 整数	 g_Ctoc(常量 Char *, 字符 *, size_t);
静态 整数	 g_lstat(Char *, 结构体 stat *, glob_t *);
静态 DIR	*g_opendir(Char *, glob_t *);
静态 常量 Char *g_strchr(常量 Char *, wint_t);
#ifdef notdef
静态 Char	*g_strcat(Char *, 常量 Char *);
#endif
静态 整数	 g_stat(Char *, 结构体 stat *, glob_t *);
静态 整数	 glob0(常量 Char *, glob_t *, size_t *);
静态 整数	 glob1(Char *, glob_t *, size_t *);
静态 整数	 glob2(Char *, Char *, Char *, Char *, glob_t *, size_t *);
静态 整数	 glob3(Char *, Char *, Char *, Char *, Char *, glob_t *, size_t *);
静态 整数	 globextend(常量 Char *, glob_t *, size_t *);
静态 常量 Char *
		 globtilde(常量 Char *, Char *, size_t, glob_t *);
静态 整数	 globexp1(常量 Char *, glob_t *, size_t *);
静态 整数	 globexp2(常量 Char *, 常量 Char *, glob_t *, 整数 *, size_t *);
静态 整数	 match(Char *, Char *, Char *);
#ifdef DEBUG
静态 空	 qprintf(常量 字符 *, Char *);
#endif

/* Return value is either EOS, COLON, DOT, EQUALS, or LBRACKET if no class
   expression found. */
静态 内联 Char
check_classes_expr(常量 Char *&cptr, wint_t *classbuf = NULL,
		   size_t classbufsize = 0)
{
	常量 Char *ctype = NULL;

	如果 (*cptr == LBRACKET &&
	    (cptr[1] == COLON || cptr[1] == DOT || cptr[1] == EQUALS)) {
		ctype = ++cptr;
		当 (*++cptr != EOS &&
		       (*cptr != *ctype || cptr[1] != RBRACKET))
			;
		如果 (*cptr == EOS)
			返回 EOS;
		如果 (classbuf) {
			常量 Char *class_p = ctype + 1;
			size_t clen = cptr - class_p;

			如果 (clen < classbufsize)
				*wcipncpy (classbuf, class_p, clen) = '\0';
			否则
				ctype = NULL;
		}
		cptr++; /* Advance cptr to closing RBRACKET of class expr */
	}
	返回 ctype ? *ctype : LBRACKET;
}

整数
glob(常量 字符 *__restrict pattern, 整数 flags, 整数 (*errfunc)(常量 字符 *, 整数), glob_t *__restrict pglob)
{
	常量 字符 *patnext;
	size_t limit;
	Char *bufnext, *bufend, patbuf[MAXPATHLEN], prot;
	mbstate_t mbs;
	wint_t wc;
	size_t clen;

	patnext = pattern;
	如果 (!(flags & GLOB_APPEND)) {
		pglob->gl_pathc = 0;
		pglob->gl_pathv = NULL;
		如果 (!(flags & GLOB_DOOFFS))
			pglob->gl_offs = 0;
	}
	如果 (flags & GLOB_LIMIT) {
		limit = pglob->gl_matchc;
		如果 (limit == 0)
			limit = ARG_MAX;
	} 否则
		limit = 0;
	pglob->gl_flags = flags & ~GLOB_MAGCHAR;
	pglob->gl_errfunc = errfunc;
	pglob->gl_matchc = 0;

	bufnext = patbuf;
	bufend = bufnext + MAXPATHLEN - 1;
	如果 (flags & GLOB_NOESCAPE) {
		memset(&mbs, 0, 大小(mbs));
		当 (bufend - bufnext >= MB_CUR_MAX) {
			clen = mbrtowi(&wc, patnext, MB_LEN_MAX, &mbs);
			如果 (clen == (size_t)-1 || clen == (size_t)-2)
				返回 (GLOB_NOMATCH);
			否则 如果 (clen == 0)
				中断;
			*bufnext++ = wc;
			patnext += clen;
		}
	} 否则 {
		/* Protect the quoted characters. */
		memset(&mbs, 0, 大小(mbs));
		当 (bufend - bufnext >= MB_CUR_MAX) {
			如果 (*patnext == QUOTE) {
				如果 (*++patnext == EOS) {
					*bufnext++ = QUOTE | M_PROTECT;
					继续;
				}
				prot = M_PROTECT;
			} 否则
				prot = 0;
			clen = mbrtowi(&wc, patnext, MB_LEN_MAX, &mbs);
			如果 (clen == (size_t)-1 || clen == (size_t)-2)
				返回 (GLOB_NOMATCH);
			否则 如果 (clen == 0)
				中断;
			*bufnext++ = wc | prot;
			patnext += clen;
		}
	}
	*bufnext = EOS;

	如果 (flags & GLOB_BRACE)
	    返回 globexp1(patbuf, pglob, &limit);
	否则
	    返回 glob0(patbuf, pglob, &limit);
}

/*
 * Expand recursively a glob {} pattern. When there is no more expansion
 * invoke the standard globbing routine to glob the rest of the magic
 * characters
 */
静态 整数
globexp1(常量 Char *pattern, glob_t *pglob, size_t *limit)
{
	常量 Char* ptr = pattern;
	整数 rv;

	/* Protect a single {}, for find(1), like csh */
	如果 (pattern[0] == LBRACE && pattern[1] == RBRACE && pattern[2] == EOS)
		返回 glob0(pattern, pglob, limit);

	当 ((ptr = g_strchr(ptr, LBRACE)) != NULL)
		如果 (!globexp2(ptr, pattern, pglob, &rv, limit))
			返回 rv;

	返回 glob0(pattern, pglob, limit);
}


/*
 * Recursive brace globbing helper. Tries to expand a single brace.
 * If it succeeds then it invokes globexp1 with the new pattern.
 * If it fails then it tries to glob the rest of the pattern and returns.
 */
静态 整数
globexp2(常量 Char *ptr, 常量 Char *pattern, glob_t *pglob, 整数 *rv, size_t *limit)
{
	整数     i;
	Char   *lm, *ls;
	常量 Char *pe, *pm, *pm1, *pl;
	Char    patbuf[MAXPATHLEN];

	/* copy part up to the brace */
	循环 (lm = patbuf, pm = pattern; pm != ptr; *lm++ = *pm++)
		继续;
	*lm = EOS;
	ls = lm;

	/* Find the balanced brace */
	循环 (i = 0, pe = ++ptr; *pe; pe++)
		如果 (*pe == LBRACKET) {
			/* Ignore everything between [] */
			循环 (pm = pe++; *pe != RBRACKET && *pe != EOS; pe++) {
				如果 (check_classes_expr (pe) == EOS)
					中断;
			}
			如果 (*pe == EOS) {
				/*
				 * We could not find a matching RBRACKET.
				 * Ignore and just look for RBRACE
				 */
				pe = pm;
			}
		}
		否则 如果 (*pe == LBRACE)
			i++;
		否则 如果 (*pe == RBRACE) {
			如果 (i == 0)
				中断;
			i--;
		}

	/* Non matching braces; just glob the pattern */
	如果 (i != 0 || *pe == EOS) {
		*rv = glob0(patbuf, pglob, limit);
		返回 0;
	}

	循环 (i = 0, pl = pm = ptr; pm <= pe; pm++)
		开关 (*pm) {
		情况 LBRACKET:
			/* Ignore everything between [] */
			循环 (pm1 = pm++; *pm != RBRACKET && *pm != EOS; pm++) {
				如果 (check_classes_expr (pm) == EOS)
					中断;
			}
			如果 (*pm == EOS) {
				/*
				 * We could not find a matching RBRACKET.
				 * Ignore and just look for RBRACE
				 */
				pm = pm1;
			}
			中断;

		情况 LBRACE:
			i++;
			中断;

		情况 RBRACE:
			如果 (i) {
			    i--;
			    中断;
			}
			fallthrough;
		情况 COMMA:
			如果 (i && *pm == COMMA)
				中断;
			否则 {
				/* Append the current string */
				循环 (lm = ls; (pl < pm); *lm++ = *pl++)
					继续;
				/*
				 * Append the rest of the pattern after the
				 * closing brace
				 */
				循环 (pl = pe + 1; (*lm++ = *pl++) != EOS;)
					继续;

				/* Expand the current pattern */
#ifdef DEBUG
				qprintf("globexp2:", patbuf);
#endif
				*rv = globexp1(patbuf, pglob, limit);

				/* move after the comma, to the next string */
				pl = pm + 1;
			}
			中断;

		默认:
			中断;
		}
	*rv = 0;
	返回 0;
}



/*
 * expand tilde from the passwd file.
 */
静态 常量 Char *
globtilde(常量 Char *pattern, Char *patbuf, size_t patbuf_len, glob_t *pglob)
{
	结构体 passwd *pwd;
	字符 *h;
	常量 Char *p;
	Char *b, *eb;

	如果 (*pattern != TILDE || !(pglob->gl_flags & GLOB_TILDE))
		返回 pattern;

	/*
	 * Copy up to the end of the string or /
	 */
	eb = &patbuf[patbuf_len - 1];
	循环 (p = pattern + 1, h = (字符 *) patbuf;
	    h < (字符 *)eb && *p && *p != SLASH; *h++ = *p++)
		继续;

	*h = EOS;

	如果 (((字符 *) patbuf)[0] == EOS) {
		/*
		 * handle a plain ~ or ~/ by expanding $HOME first (iff
		 * we're not running setuid or setgid) and then trying
		 * the password file
		 */
		如果 (issetugid() != 0 ||
		    (h = getenv("HOME")) == NULL) {
			如果 (((h = getlogin()) != NULL &&
			     (pwd = getpwnam(h)) != NULL) ||
			    (pwd = getpwuid(getuid())) != NULL)
				h = pwd->pw_dir;
			否则
				返回 pattern;
		}
	}
	否则 {
		/*
		 * Expand a ~user
		 */
		如果 ((pwd = getpwnam((字符*) patbuf)) == NULL)
			返回 pattern;
		否则
			h = pwd->pw_dir;
	}

	/* Copy the home directory */
	循环 (b = patbuf; b < eb && *h; *b++ = *h++)
		继续;

	/* Append the rest of the pattern */
	当 (b < eb && (*b++ = *p++) != EOS)
		继续;
	*b = EOS;

	返回 patbuf;
}

/*
 * The main glob() routine: compiles the pattern (optionally processing
 * quotes), calls glob1() to do the real pattern matching, and finally
 * sorts the list (unless unsorted operation is requested).  Returns 0
 * if things went well, nonzero if errors occurred.
 */
静态 整数
glob0(常量 Char *pattern, glob_t *pglob, size_t *limit)
{
	常量 Char *qpatnext, *qpatrbsrch;
	整数 err;
	size_t oldpathc;
	Char *bufnext, c, patbuf[MAXPATHLEN];

	qpatnext = globtilde(pattern, patbuf, MAXPATHLEN, pglob);
	oldpathc = pglob->gl_pathc;
	bufnext = patbuf;

	/* We don't need to check for buffer overflow any more. */
	当 ((c = *qpatnext++) != EOS) {
		开关 (c) {
		情况 LBRACKET:
			c = *qpatnext;
			如果 (c == NOT)
				++qpatnext;
			循环 (qpatrbsrch = qpatnext;
			     *qpatrbsrch != RBRACKET && *qpatrbsrch != EOS;
			     ++qpatrbsrch) {
				如果 (check_classes_expr (qpatrbsrch) == EOS)
					中断;
			}
			如果 (*qpatrbsrch == EOS) {
				*bufnext++ = LBRACKET;
				如果 (c == NOT)
					--qpatnext;
				中断;
			}
			*bufnext++ = M_SET;
			如果 (c == NOT)
				*bufnext++ = M_NOT;
			c = *qpatnext++;
			做 {
				wint_t wclass[64];
				Char ctype;

				ctype = check_classes_expr(--qpatnext, wclass,
							   64);
				++qpatnext;
				如果 (ctype == COLON) {
					wctype_t type;
					字符 cclass[64];

					/* No worries, char classes are
					   ASCII-only anyway */
					wcitoascii (cclass, wclass);
					如果 ((type = wctype (cclass))) {
					    *bufnext++ = M_NAMED;
					    *bufnext++ = CHAR (type);
					}
					继续;
				}
				如果 (ctype == EQUALS) {
					如果 (wclass[0] && !wclass[1]) {
					    *bufnext++ = M_EQUIV;
					    *bufnext++ = CHAR (wclass[0]);
					}
					继续;
				}
				如果 (ctype == DOT &&
				    is_unicode_coll_elem (wclass)) {
					*bufnext++ =
					    M_COLL (wcilen (wclass));
					wint_t *wcp = wclass;
					当 ((*bufnext++ = *wcp++))
					    ;
					--bufnext; /* drop NUL */
				} 否则
					*bufnext++ = CHAR(c);
				如果 (*qpatnext == RANGE &&
				    (c = qpatnext[1]) != RBRACKET) {
					*bufnext++ = M_RNG;

					ctype = check_classes_expr(++qpatnext,
								   wclass, 64);
					如果 (ctype == DOT &&
					    is_unicode_coll_elem (wclass)) {
						*bufnext++ =
						    M_COLL (wcilen (wclass));
						wint_t *wcp = wclass;
						当 ((*bufnext++ = *wcp++))
						    ;
						--bufnext; /* drop NUL */
					} 否则
						*bufnext++ = CHAR(c);
					++qpatnext;
				}
			} 当 ((c = *qpatnext++) != RBRACKET);
			pglob->gl_flags |= GLOB_MAGCHAR;
			*bufnext++ = M_END;
			中断;
		情况 QUESTION:
			pglob->gl_flags |= GLOB_MAGCHAR;
			*bufnext++ = M_ONE;
			中断;
		情况 STAR:
			pglob->gl_flags |= GLOB_MAGCHAR;
			/* collapse adjacent stars to one,
			 * to avoid exponential behavior
			 */
			如果 (bufnext == patbuf || bufnext[-1] != M_ALL)
			    *bufnext++ = M_ALL;
			中断;
		默认:
			*bufnext++ = CHAR(c);
			中断;
		}
	}
	*bufnext = EOS;
#ifdef DEBUG
	qprintf("glob0:", patbuf);
#endif

	如果 ((err = glob1(patbuf, pglob, limit)) != 0)
		返回(err);

	/*
	 * If there was no match we are going to append the pattern
	 * if GLOB_NOCHECK was specified or if GLOB_NOMAGIC was specified
	 * and the pattern did not contain any magic characters
	 * GLOB_NOMAGIC is there just for compatibility with csh.
	 */
	如果 (pglob->gl_pathc == oldpathc) {
		如果 (((pglob->gl_flags & GLOB_NOCHECK) ||
		    ((pglob->gl_flags & GLOB_NOMAGIC) &&
			!(pglob->gl_flags & GLOB_MAGCHAR))))
			返回(globextend(pattern, pglob, limit));
		否则
			返回(GLOB_NOMATCH);
	}
	如果 (!(pglob->gl_flags & GLOB_NOSORT))
		qsort(pglob->gl_pathv + pglob->gl_offs + oldpathc,
		    pglob->gl_pathc - oldpathc, 大小(字符 *), compare);
	返回(0);
}

静态 整数
compare(常量 空 *p, 常量 空 *q)
{
	返回(strcoll(*(字符 **)p, *(字符 **)q));
}

静态 整数
glob1(Char *pattern, glob_t *pglob, size_t *limit)
{
	Char pathbuf[MAXPATHLEN];

	/* A null pathname is invalid -- POSIX 1003.1 sect. 2.4. */
	如果 (*pattern == EOS)
		返回(0);
	返回(glob2(pathbuf, pathbuf, pathbuf + MAXPATHLEN - 1,
	    pattern, pglob, limit));
}

/*
 * The functions glob2 and glob3 are mutually recursive; there is one level
 * of recursion for each segment in the pattern that contains one or more
 * meta characters.
 */
静态 整数
glob2(Char *pathbuf, Char *pathend, Char *pathend_last, Char *pattern,
      glob_t *pglob, size_t *limit)
{
	结构体 stat sb;
	Char *p, *q;
	整数 anymeta;

	/*
	 * Loop over pattern segments until end of pattern or until
	 * segment with meta character found.
	 */
	循环 (anymeta = 0;;) {
		如果 (*pattern == EOS) {		/* End of pattern? */
			*pathend = EOS;
			如果 (g_lstat(pathbuf, &sb, pglob))
				返回(0);

			如果 (((pglob->gl_flags & GLOB_MARK) &&
			    pathend[-1] != SEP) && (S_ISDIR(sb.st_mode)
			    || (S_ISLNK(sb.st_mode) &&
			    (g_stat(pathbuf, &sb, pglob) == 0) &&
			    S_ISDIR(sb.st_mode)))) {
				如果 (pathend + 1 > pathend_last)
					返回 (GLOB_ABORTED);
				*pathend++ = SEP;
				*pathend = EOS;
			}
			++pglob->gl_matchc;
			返回(globextend(pathbuf, pglob, limit));
		}

		/* Find end of next segment, copy tentatively to pathend. */
		q = pathend;
		p = pattern;
		当 (*p != EOS && *p != SEP) {
			如果 (ismeta(*p))
				anymeta = 1;
			如果 (q + 1 > pathend_last)
				返回 (GLOB_ABORTED);
			*q++ = *p++;
		}

		如果 (!anymeta) {		/* No expansion, do next segment. */
			pathend = q;
			pattern = p;
			当 (*pattern == SEP) {
				如果 (pathend + 1 > pathend_last)
					返回 (GLOB_ABORTED);
				*pathend++ = *pattern++;
			}
		} 否则			/* Need expansion, recurse. */
			返回(glob3(pathbuf, pathend, pathend_last, pattern, p,
			    pglob, limit));
	}
	/* NOTREACHED */
}

静态 整数
glob3(Char *pathbuf, Char *pathend, Char *pathend_last,
      Char *pattern, Char *restpattern,
      glob_t *pglob, size_t *limit)
{
	结构体 dirent *dp;
	DIR *dirp;
	整数 err;
	字符 buf[MAXPATHLEN];

	/*
	 * The readdirfunc declaration can't be prototyped, because it is
	 * assigned, below, to two functions which are prototyped in glob.h
	 * and dirent.h as taking pointers to differently typed opaque
	 * structures.
	 * CYGWIN: Needs prototype and subsequently wild casting to avoid
	 * compiler error.
	 */
	结构体 dirent *(*readdirfunc)(空 *);

	如果 (pathend > pathend_last)
		返回 (GLOB_ABORTED);
	*pathend = EOS;
	errno = 0;

	如果 ((dirp = g_opendir(pathbuf, pglob)) == NULL) {
		/* TODO: don't call for ENOENT or ENOTDIR? */
		如果 (pglob->gl_errfunc) {
			如果 (g_Ctoc(pathbuf, buf, 大小(buf)))
				返回 (GLOB_ABORTED);
			如果 (pglob->gl_errfunc(buf, errno) ||
			    pglob->gl_flags & GLOB_ERR)
				返回 (GLOB_ABORTED);
		}
		返回(0);
	}

	err = 0;

	/* Search directory for matching names. */
	如果 (pglob->gl_flags & GLOB_ALTDIRFUNC)
		readdirfunc = pglob->gl_readdir;
	否则
		readdirfunc = (dirent*(*)(空*)) readdir;
	当 ((dp = (*readdirfunc)(dirp))) {
		字符 *sc;
		Char *dc;
		wint_t wc;
		size_t clen;
		mbstate_t mbs;

		/* Initial DOT must be matched literally. */
		如果 (dp->d_name[0] == DOT && *pattern != DOT)
			继续;
		memset(&mbs, 0, 大小(mbs));
		dc = pathend;
		sc = dp->d_name;
		当 (dc < pathend_last) {
			clen = mbrtowi(&wc, sc, MB_LEN_MAX, &mbs);
			如果 (clen == (size_t)-1 || clen == (size_t)-2) {
				wc = *sc;
				clen = 1;
				memset(&mbs, 0, 大小(mbs));
			}
			如果 ((*dc++ = wc) == EOS)
				中断;
			sc += clen;
		}
		如果 (!match(pathend, pattern, restpattern)) {
			*pathend = EOS;
			继续;
		}
		err = glob2(pathbuf, --dc, pathend_last, restpattern,
		    pglob, limit);
		如果 (err)
			中断;
	}

	如果 (pglob->gl_flags & GLOB_ALTDIRFUNC)
		(*pglob->gl_closedir)(dirp);
	否则
		closedir(dirp);
	返回(err);
}


/*
 * Extend the gl_pathv member of a glob_t structure to accomodate a new item,
 * add the new item, and update gl_pathc.
 *
 * This assumes the BSD realloc, which only copies the block when its size
 * crosses a power-of-two boundary; for v7 realloc, this would cause quadratic
 * behavior.
 *
 * Return 0 if new item added, error code if memory couldn't be allocated.
 *
 * Invariant of the glob_t structure:
 *	Either gl_pathc is zero and gl_pathv is NULL; or gl_pathc > 0 and
 *	gl_pathv points to (gl_offs + gl_pathc + 1) items.
 */
静态 整数
globextend(常量 Char *path, glob_t *pglob, size_t *limit)
{
	字符 **pathv;
	size_t i, newsize, len;
	字符 *copy;
	常量 Char *p;

	如果 (*limit && pglob->gl_pathc > *limit) {
		errno = 0;
		返回 (GLOB_NOSPACE);
	}

	newsize = 大小(*pathv) * (2 + pglob->gl_pathc + pglob->gl_offs);
	pathv = pglob->gl_pathv ?
		    (字符 **) realloc((字符 *)pglob->gl_pathv, newsize) :
		    (字符 **) malloc(newsize);
	如果 (pathv == NULL) {
		如果 (pglob->gl_pathv) {
			free(pglob->gl_pathv);
			pglob->gl_pathv = NULL;
		}
		返回(GLOB_NOSPACE);
	}

	如果 (pglob->gl_pathv == NULL && pglob->gl_offs > 0) {
		/* first time around -- clear initial gl_offs items */
		pathv += pglob->gl_offs;
		循环 (i = pglob->gl_offs + 1; --i > 0; )
			*--pathv = NULL;
	}
	pglob->gl_pathv = pathv;

	循环 (p = path; *p++;)
		继续;
	len = MB_CUR_MAX * (size_t)(p - path);	/* XXX overallocation */
	如果 ((copy = (字符 *) malloc(len)) != NULL) {
		如果 (g_Ctoc(path, copy, len)) {
			free(copy);
			返回 (GLOB_NOSPACE);
		}
		pathv[pglob->gl_offs + pglob->gl_pathc++] = copy;
	}
	pathv[pglob->gl_offs + pglob->gl_pathc] = NULL;
	返回(copy == NULL ? GLOB_NOSPACE : 0);
}

/*
 * pattern matching function for filenames.  Each occurrence of the *
 * pattern causes a recursion level.
 */
静态 整数
match(Char *name, Char *pat, Char *patend)
{
	整数 ok, negate_range;
	Char *c, *k;
	size_t k_len;

	当 (pat < patend) {
		c = pat++;
		开关 (*c & M_MASK) {
		情况 M_ALL:
			如果 (pat == patend)
				返回(1);
			做
			    如果 (match(name, pat, patend))
				    返回(1);
			当 (*name++ != EOS);
			返回(0);
		情况 M_ONE:
			如果 (*name++ == EOS)
				返回(0);
			中断;
		情况 M_SET:
			ok = 0;
			如果 (*(k = name) == EOS)
				返回(0);
			k_len = next_unicode_char (k);
			name += k_len;
			如果 ((negate_range = ((*pat & M_MASK) == M_NOT)) != EOS)
				++pat;
			当 ((*(c = pat++) & M_MASK) != M_END) {
				size_t len1 = 1, len2 = 1;

				如果 ((*c & M_MASK) == M_NAMED) {
					如果 (iswctype (*k, *pat++))
						ok = 1;
					继续;
				}
				如果 ((*c & M_MASK) == M_EQUIV) {
					如果 (is_unicode_equiv (*k, *pat++))
						ok = 1;
					继续;
				}
				如果 (M_COLL_P(*c)) {
					len1 = M_COLL_CNT(*c);
					++c;
					pat += len1;
				}
				如果 ((*pat & M_MASK) == M_RNG) {
					如果 (M_COLL_P(pat[1]))
						len2 = M_COLL_CNT(*++pat);
#ifdef __日月__
					如果 ((!__get_current_collate_locale ()->win_locale[0]) ?
#else
					如果 (__collate_load_error ?
#endif
					    *c <= *k && *k <= pat[1] :
					       __wscollate_range_cmp(c, k, len1, k_len) <= 0
					    && __wscollate_range_cmp(k, pat + 1, k_len, len2) <= 0
					   )
						ok = 1;
					pat += len2 + 1;
				} 否则 如果 (len1 == k_len &&
					   wcincmp (c, k, len1) == 0)
					ok = 1;
			}
			如果 (ok == negate_range)
				返回(0);
			中断;
		默认:
			如果 (Cchar(*name++) != Cchar(*c))
				返回(0);
			中断;
		}
	}
	返回(*name == EOS);
}

/* Free allocated data belonging to a glob_t structure. */
空
globfree(glob_t *pglob)
{
	size_t i;
	字符 **pp;

	如果 (pglob->gl_pathv != NULL) {
		pp = pglob->gl_pathv + pglob->gl_offs;
		循环 (i = pglob->gl_pathc; i--; ++pp)
			如果 (*pp)
				free(*pp);
		free(pglob->gl_pathv);
		pglob->gl_pathv = NULL;
	}
}

静态 DIR *
g_opendir(Char *str, glob_t *pglob)
{
	字符 buf[MAXPATHLEN];

	如果 (!*str)
		strcpy(buf, ".");
	否则 {
		如果 (g_Ctoc(str, buf, 大小(buf)))
			返回 (NULL);
	}

	如果 (pglob->gl_flags & GLOB_ALTDIRFUNC)
		返回 (DIR *) ((*pglob->gl_opendir)((常量 字符 *) buf));

	返回(opendir(buf));
}

#define CYGWIN_gl_stat(sfptr) ((*pglob->sfptr) (buf, sb))

静态 整数
g_lstat(Char *fn, 结构体 stat *sb, glob_t *pglob)
{
	字符 buf[MAXPATHLEN];

	如果 (g_Ctoc(fn, buf, 大小(buf))) {
		errno = ENAMETOOLONG;
		返回 (-1);
	}
	如果 (pglob->gl_flags & GLOB_ALTDIRFUNC)
		返回 CYGWIN_gl_stat (gl_lstat);
	返回(lstat(buf, sb));
}

静态 整数
g_stat(Char *fn, 结构体 stat *sb, glob_t *pglob)
{
	字符 buf[MAXPATHLEN];

	如果 (g_Ctoc(fn, buf, 大小(buf))) {
		errno = ENAMETOOLONG;
		返回 (-1);
	}
	如果 (pglob->gl_flags & GLOB_ALTDIRFUNC)
		返回 CYGWIN_gl_stat (gl_stat);
	返回(stat(buf, sb));
}

静态 常量 Char *
g_strchr(常量 Char *str, wint_t ch)
{

	做 {
		如果 (*str == ch)
			返回 (str);
	} 当 (*str++);
	返回 (NULL);
}

静态 整数
g_Ctoc(常量 Char *str, 字符 *buf, size_t len)
{
	mbstate_t mbs;
	size_t clen;

	memset(&mbs, 0, 大小(mbs));
	当 (len >= (size_t) MB_CUR_MAX) {
		clen = wirtomb(buf, CHAR (*str), &mbs);
		如果 (clen == (size_t)-1)
			返回 (1);
		如果 (*str == L'\0')
			返回 (0);
		str++;
		buf += clen;
		len -= clen;
	}
	返回 (1);
}

#ifdef DEBUG
静态 空
qprintf(常量 字符 *str, Char *s)
{
	Char *p;

	(空)printf("%s:\n", str);
	循环 (p = s; *p; p++)
		(空)printf("%c", CHAR(*p));
	(空)printf("\n");
	循环 (p = s; *p; p++)
		(空)printf("%c", *p & M_PROTECT ? '"' : ' ');
	(空)printf("\n");
	循环 (p = s; *p; p++)
		(空)printf("%c", ismeta(*p) ? '_' : ' ');
	(空)printf("\n");
}
#endif
