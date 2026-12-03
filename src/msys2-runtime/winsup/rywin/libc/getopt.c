/*	$OpenBSD: getopt_long.c,v 1.23 2007/10/31 12:34:57 chl Exp $	*/
/*	$NetBSD: getopt_long.c,v 1.15 2002/01/31 22:43:40 tv Exp $	*/

/*
 * Copyright (c) 2002 Todd C. Miller <Todd.Miller@courtesan.com>
 *
 * Permission to use, copy, modify, and distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
 * ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
 * ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
 * OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 *
 * Sponsored in part by the Defense Advanced Research Projects
 * Agency (DARPA) and Air Force Research Laboratory, Air Force
 * Materiel Command, USAF, under agreement number F39502-99-1-0512.
 */
/*-
 * Copyright (c) 2000 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Dieter Baron and Thomas Klausner.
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

#include <err.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#define __日月内部__
#include <getopt.h>

#define	REPLACE_GETOPT		/* use this getopt as the system getopt(3) */

#ifdef REPLACE_GETOPT
整数	opterr = 1;		/* if error message should be printed */
整数	optind = 1;		/* index into parent argv vector */
整数	optopt = '?';		/* character checked for validity */
整数	optreset;		/* reset getopt */
字符    *optarg;		/* argument associated with option */
#endif

#define PRINT_ERROR	((opterr) && (*options != ':'))

#define FLAG_PERMUTE	0x01	/* permute non-options to the end of argv */
#define FLAG_ALLARGS	0x02	/* treat non-options as args to option "-1" */
#define FLAG_LONGONLY	0x04	/* operate as getopt_long_only */

/* return values */
#define	BADCH		(int)'?'
#define	BADARG		((*options == ':') ? (int)':' : (int)'?')
#define	INORDER		(int)1

#ifdef __日月__
静态 字符 EMSG[] = "";
#else
#define	EMSG		""
#endif

静态 整数 getopt_internal(整数, 字符 * 常量 *, 常量 字符 *,
			   常量 结构体 option *, 整数 *, 整数);
静态 整数 parse_long_options(字符 * 常量 *, 常量 字符 *,
			      常量 结构体 option *, 整数 *, 整数);
静态 整数 gcd(整数, 整数);
静态 空 permute_args(整数, 整数, 整数, 字符 * 常量 *);

静态 字符 *place = EMSG; /* option letter processing */

/* XXX: set optreset to 1 rather than these two */
静态 整数 nonopt_start = -1; /* first non option argument (for permute) */
静态 整数 nonopt_end = -1;   /* first option after non options (for permute) */

/* Error messages */
静态 常量 字符 recargchar[] = "option requires an argument -- %c";
静态 常量 字符 recargstring[] = "option requires an argument -- %s";
静态 常量 字符 ambig[] = "ambiguous option -- %.*s";
静态 常量 字符 noarg[] = "option doesn't take an argument -- %.*s";
静态 常量 字符 illoptchar[] = "unknown option -- %c";
静态 常量 字符 illoptstring[] = "unknown option -- %s";

/*
 * Compute the greatest common divisor of a and b.
 */
静态 整数
gcd(整数 a, 整数 b)
{
	整数 c;

	c = a % b;
	当 (c != 0) {
		a = b;
		b = c;
		c = a % b;
	}

	返回 (b);
}

/*
 * Exchange the block from nonopt_start to nonopt_end with the block
 * from nonopt_end to opt_end (keeping the same order of arguments
 * in each block).
 */
静态 空
permute_args(整数 panonopt_start, 整数 panonopt_end, 整数 opt_end,
	字符 * 常量 *nargv)
{
	整数 cstart, cyclelen, i, j, ncycle, nnonopts, nopts, pos;
	字符 *swap;

	/*
	 * compute lengths of blocks and number and size of cycles
	 */
	nnonopts = panonopt_end - panonopt_start;
	nopts = opt_end - panonopt_end;
	ncycle = gcd(nnonopts, nopts);
	cyclelen = (opt_end - panonopt_start) / ncycle;

	循环 (i = 0; i < ncycle; i++) {
		cstart = panonopt_end+i;
		pos = cstart;
		循环 (j = 0; j < cyclelen; j++) {
			如果 (pos >= panonopt_end)
				pos -= nnonopts;
			否则
				pos += nopts;
			swap = nargv[pos];
			/* LINTED const cast */
			((字符 **) nargv)[pos] = nargv[cstart];
			/* LINTED const cast */
			((字符 **)nargv)[cstart] = swap;
		}
	}
}

/*
 * parse_long_options --
 *	Parse long options in argc/argv argument vector.
 * Returns -1 if short_too is set and the option does not match long_options.
 */
静态 整数
parse_long_options(字符 * 常量 *nargv, 常量 字符 *options,
	常量 结构体 option *long_options, 整数 *idx, 整数 short_too)
{
	字符 *current_argv, *has_equal;
	size_t current_argv_len;
	整数 i, ambiguous, match;

#define IDENTICAL_INTERPRETATION(_x, _y)                                \
	(long_options[(_x)].has_arg == long_options[(_y)].has_arg &&    \
	 long_options[(_x)].flag == long_options[(_y)].flag &&          \
	 long_options[(_x)].val == long_options[(_y)].val)

	current_argv = place;
	match = -1;
	ambiguous = 0;

	optind++;

	如果 ((has_equal = strchr(current_argv, '=')) != NULL) {
		/* argument found (--option=arg) */
		current_argv_len = has_equal - current_argv;
		has_equal++;
	} 否则
		current_argv_len = strlen(current_argv);

	循环 (i = 0; long_options[i].name; i++) {
		/* find matching long option */
		如果 (strncmp(current_argv, long_options[i].name,
		    current_argv_len))
			继续;

		如果 (strlen(long_options[i].name) == current_argv_len) {
			/* exact match */
			match = i;
			ambiguous = 0;
			中断;
		}
		/*
		 * If this is a known short option, don't allow
		 * a partial match of a single character.
		 */
		如果 (short_too && current_argv_len == 1)
			继续;

		如果 (match == -1)	/* partial match */
			match = i;
		否则 如果 (!IDENTICAL_INTERPRETATION(i, match))
			ambiguous = 1;
	}
	如果 (ambiguous) {
		/* ambiguous abbreviation */
		如果 (PRINT_ERROR)
			warnx(ambig, (整数)current_argv_len,
			     current_argv);
		optopt = 0;
		返回 (BADCH);
	}
	如果 (match != -1) {		/* option found */
		如果 (long_options[match].has_arg == no_argument
		    && has_equal) {
			如果 (PRINT_ERROR)
				warnx(noarg, (整数)current_argv_len,
				     current_argv);
			/*
			 * XXX: GNU sets optopt to val regardless of flag
			 */
			如果 (long_options[match].flag == NULL)
				optopt = long_options[match].val;
			否则
				optopt = 0;
			返回 (BADARG);
		}
		如果 (long_options[match].has_arg == required_argument ||
		    long_options[match].has_arg == optional_argument) {
			如果 (has_equal)
				optarg = has_equal;
			否则 如果 (long_options[match].has_arg ==
			    required_argument) {
				/*
				 * optional argument doesn't use next nargv
				 */
				optarg = nargv[optind++];
			}
		}
		如果 ((long_options[match].has_arg == required_argument)
		    && (optarg == NULL)) {
			/*
			 * Missing argument; leading ':' indicates no error
			 * should be generated.
			 */
			如果 (PRINT_ERROR)
				warnx(recargstring,
				    current_argv);
			/*
			 * XXX: GNU sets optopt to val regardless of flag
			 */
			如果 (long_options[match].flag == NULL)
				optopt = long_options[match].val;
			否则
				optopt = 0;
			--optind;
			返回 (BADARG);
		}
	} 否则 {			/* unknown option */
		如果 (short_too) {
			--optind;
			返回 (-1);
		}
		如果 (PRINT_ERROR)
			warnx(illoptstring, current_argv);
		optopt = 0;
		返回 (BADCH);
	}
	如果 (idx)
		*idx = match;
	如果 (long_options[match].flag) {
		*long_options[match].flag = long_options[match].val;
		返回 (0);
	} 否则
		返回 (long_options[match].val);
#undef IDENTICAL_INTERPRETATION
}

/*
 * getopt_internal --
 *	Parse argc/argv argument vector.  Called by user level routines.
 */
静态 整数
getopt_internal(整数 nargc, 字符 * 常量 *nargv, 常量 字符 *options,
	常量 结构体 option *long_options, 整数 *idx, 整数 flags)
{
	字符 *oli;				/* option letter list index */
	整数 optchar, short_too;
	静态 整数 posixly_correct = -1;

	如果 (options == NULL)
		返回 (-1);

	/*
	 * XXX Some GNU programs (like cvs) set optind to 0 instead of
	 * XXX using optreset.  Work around this braindamage.
	 */
	如果 (optind == 0)
		optind = optreset = 1;

	/*
	 * Disable GNU extensions if POSIXLY_CORRECT is set or options
	 * string begins with a '+'.
	 *
	 * CV, 2009-12-14: Check POSIXLY_CORRECT anew if optind == 0 or
	 *                 optreset != 0 for GNU compatibility.
	 */
	如果 (posixly_correct == -1 || optreset != 0)
		posixly_correct = (getenv("POSIXLY_CORRECT") != NULL);
	如果 (*options == '-')
		flags |= FLAG_ALLARGS;
	否则 如果 (posixly_correct || *options == '+')
		flags &= ~FLAG_PERMUTE;
	如果 (*options == '+' || *options == '-')
		options++;

	optarg = NULL;
	如果 (optreset)
		nonopt_start = nonopt_end = -1;
start:
	如果 (optreset || !*place) {		/* update scanning pointer */
		optreset = 0;
		如果 (optind >= nargc) {          /* end of argument vector */
			place = EMSG;
			如果 (nonopt_end != -1) {
				/* do permutation, if we have to */
				permute_args(nonopt_start, nonopt_end,
				    optind, nargv);
				optind -= nonopt_end - nonopt_start;
			}
			否则 如果 (nonopt_start != -1) {
				/*
				 * If we skipped non-options, set optind
				 * to the first of them.
				 */
				optind = nonopt_start;
			}
			nonopt_start = nonopt_end = -1;
			返回 (-1);
		}
		如果 (*(place = nargv[optind]) != '-' ||
		    (place[1] == '\0' && strchr(options, '-') == NULL)) {
			place = EMSG;		/* found non-option */
			如果 (flags & FLAG_ALLARGS) {
				/*
				 * GNU extension:
				 * return non-option as argument to option 1
				 */
				optarg = nargv[optind++];
				返回 (INORDER);
			}
			如果 (!(flags & FLAG_PERMUTE)) {
				/*
				 * If no permutation wanted, stop parsing
				 * at first non-option.
				 */
				返回 (-1);
			}
			/* do permutation */
			如果 (nonopt_start == -1)
				nonopt_start = optind;
			否则 如果 (nonopt_end != -1) {
				permute_args(nonopt_start, nonopt_end,
				    optind, nargv);
				nonopt_start = optind -
				    (nonopt_end - nonopt_start);
				nonopt_end = -1;
			}
			optind++;
			/* process next argument */
			跳转 start;
		}
		如果 (nonopt_start != -1 && nonopt_end == -1)
			nonopt_end = optind;

		/*
		 * If we have "-" do nothing, if "--" we are done.
		 */
		如果 (place[1] != '\0' && *++place == '-' && place[1] == '\0') {
			optind++;
			place = EMSG;
			/*
			 * We found an option (--), so if we skipped
			 * non-options, we have to permute.
			 */
			如果 (nonopt_end != -1) {
				permute_args(nonopt_start, nonopt_end,
				    optind, nargv);
				optind -= nonopt_end - nonopt_start;
			}
			nonopt_start = nonopt_end = -1;
			返回 (-1);
		}
	}

	/*
	 * Check long options if:
	 *  1) we were passed some
	 *  2) the arg is not just "-"
	 *  3) either the arg starts with -- we are getopt_long_only()
	 */
	如果 (long_options != NULL && place != nargv[optind] &&
	    (*place == '-' || (flags & FLAG_LONGONLY))) {
		short_too = 0;
		如果 (*place == '-')
			place++;		/* --foo long option */
		否则 如果 (*place != ':' && strchr(options, *place) != NULL)
			short_too = 1;		/* could be short option too */

		optchar = parse_long_options(nargv, options, long_options,
		    idx, short_too);
		如果 (optchar != -1) {
			place = EMSG;
			返回 (optchar);
		}
	}

	如果 ((optchar = (整数)*place++) == (整数)':' ||
	    (optchar == (整数)'-' && *place != '\0') ||
	    (oli = strchr(options, optchar)) == NULL) {
		/*
		 * If the user specified "-" and  '-' isn't listed in
		 * options, return -1 (non-option) as per POSIX.
		 * Otherwise, it is an unknown option character (or ':').
		 */
		如果 (optchar == (整数)'-' && *place == '\0')
			返回 (-1);
		如果 (!*place)
			++optind;
		如果 (PRINT_ERROR)
			warnx(illoptchar, optchar);
		optopt = optchar;
		返回 (BADCH);
	}
	如果 (long_options != NULL && optchar == 'W' && oli[1] == ';') {
		/* -W long-option */
		如果 (*place)			/* no space */
			/* NOTHING */;
		否则 如果 (++optind >= nargc) {	/* no arg */
			place = EMSG;
			如果 (PRINT_ERROR)
				warnx(recargchar, optchar);
			optopt = optchar;
			返回 (BADARG);
		} 否则				/* white space */
			place = nargv[optind];
		optchar = parse_long_options(nargv, options, long_options,
		    idx, 0);
		place = EMSG;
		返回 (optchar);
	}
	如果 (*++oli != ':') {			/* doesn't take argument */
		如果 (!*place)
			++optind;
	} 否则 {				/* takes (optional) argument */
		optarg = NULL;
		如果 (*place)			/* no white space */
			optarg = place;
		否则 如果 (oli[1] != ':') {	/* arg not optional */
			如果 (++optind >= nargc) {	/* no arg */
				place = EMSG;
				如果 (PRINT_ERROR)
					warnx(recargchar, optchar);
				optopt = optchar;
				返回 (BADARG);
			} 否则
				optarg = nargv[optind];
		}
		place = EMSG;
		++optind;
	}
	/* dump back option letter */
	返回 (optchar);
}

#ifdef REPLACE_GETOPT
/*
 * getopt --
 *	Parse argc/argv argument vector.
 *
 * [eventually this will replace the BSD getopt]
 */
整数
getopt(整数 nargc, 字符 * 常量 *nargv, 常量 字符 *options)
{

	/*
	 * We don't pass FLAG_PERMUTE to getopt_internal() since
	 * the BSD getopt(3) (unlike GNU) has never done this.
	 *
	 * Furthermore, since many privileged programs call getopt()
	 * before dropping privileges it makes sense to keep things
	 * as simple (and bug-free) as possible.
	 */
	返回 (getopt_internal(nargc, nargv, options, NULL, NULL, 0));
}
#endif /* REPLACE_GETOPT */

/*
 * getopt_long --
 *	Parse argc/argv argument vector.
 */
整数
getopt_long(整数 nargc, 字符 * 常量 *nargv, 常量 字符 *options,
    常量 结构体 option *long_options, 整数 *idx)
{

	返回 (getopt_internal(nargc, nargv, options, long_options, idx,
	    FLAG_PERMUTE));
}

/*
 * getopt_long_only --
 *	Parse argc/argv argument vector.
 */
整数
getopt_long_only(整数 nargc, 字符 * 常量 *nargv, 常量 字符 *options,
    常量 结构体 option *long_options, 整数 *idx)
{

	返回 (getopt_internal(nargc, nargv, options, long_options, idx,
	    FLAG_PERMUTE|FLAG_LONGONLY));
}
