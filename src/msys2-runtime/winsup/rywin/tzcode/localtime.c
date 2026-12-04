/*	$NetBSD: localtime.c,v 1.122 2019/07/03 15:50:16 christos Exp $	*/

/* Convert timestamp from time_t to struct tm.  */

/*
** This file is in the public domain, so clarified as of
** 1996-06-05 by Arthur David Olson.
*/

#include <sys/cdefs.h>
#if defined(LIBC_SCCS) && !defined(lint)
#if 0
静态 字符	elsieid[] = "@(#)localtime.c	8.17";
#else
__RCSID("$NetBSD: localtime.c,v 1.122 2019/07/03 15:50:16 christos Exp $");
#endif
#endif /* LIBC_SCCS and not lint */

/*
** Leap second handling from Bradley White.
** POSIX-style TZ environment variable handling from Guy Harris.
*/

/*LINTLIBRARY*/

#include "namespace.h"
#include <assert.h>
#define LOCALTIME_IMPLEMENTATION
#include "private.h"

#include "tzfile.h"
#include <fcntl.h>

#if NETBSD_INSPIRED
# define NETBSD_INSPIRED_EXTERN
#else
# define NETBSD_INSPIRED_EXTERN static
#endif

#if defined(__weak_alias)
__weak_alias(daylight,_daylight)
__weak_alias(tzname,_tzname)
#endif

#ifndef TZ_ABBR_MAX_LEN
#define TZ_ABBR_MAX_LEN	16
#endif /* !defined TZ_ABBR_MAX_LEN */

#ifndef TZ_ABBR_CHAR_SET
#define TZ_ABBR_CHAR_SET \
	"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 :+-._"
#endif /* !defined TZ_ABBR_CHAR_SET */

#ifndef TZ_ABBR_ERR_CHAR
#define TZ_ABBR_ERR_CHAR	'_'
#endif /* !defined TZ_ABBR_ERR_CHAR */

/*
** SunOS 4.1.1 headers lack O_BINARY.
*/

#ifdef O_BINARY
#define OPEN_MODE	(O_RDONLY | O_BINARY | O_CLOEXEC)
#endif /* defined O_BINARY */
#ifndef O_BINARY
#define OPEN_MODE	(O_RDONLY | O_CLOEXEC)
#endif /* !defined O_BINARY */

#ifndef WILDABBR
/*
** Someone might make incorrect use of a time zone abbreviation:
**	1.	They might reference tzname[0] before calling tzset (explicitly
**		or implicitly).
**	2.	They might reference tzname[1] before calling tzset (explicitly
**		or implicitly).
**	3.	They might reference tzname[1] after setting to a time zone
**		in which Daylight Saving Time is never observed.
**	4.	They might reference tzname[0] after setting to a time zone
**		in which Standard Time is never observed.
**	5.	They might reference tm.TM_ZONE after calling offtime.
** What's best to do in the above cases is open to debate;
** for now, we just set things up so that in any of the five cases
** WILDABBR is used. Another possibility: initialize tzname[0] to the
** string "tzname[0] used before set", and similarly for the other cases.
** And another: initialize tzname[0] to "ERA", with an explanation in the
** manual page of what this "time zone abbreviation" means (doing this so
** that tzname[0] has the "normal" length of three characters).
*/
#define WILDABBR	"   "
#endif /* !defined WILDABBR */

静态 常量 字符	wildabbr[] = WILDABBR;

静态 常量 字符	gmt[] = "GMT";

/*
** The DST rules to use if TZ has no rules and we can't load TZDEFRULES.
** Default to US rules as of 2017-05-07.
** POSIX does not specify the default DST rules;
** for historical reasons, US rules are a common default.
*/
#ifndef TZDEFRULESTRING
#define TZDEFRULESTRING ",M3.2.0,M11.1.0"
#endif

结构体 ttinfo {				/* time type information */
	int_fast32_t	tt_utoff;	/* UT offset in seconds */
	bool		tt_isdst;	/* used to set tm_isdst */
	整数		tt_desigidx;	/* abbreviation list index */
	bool		tt_ttisstd;	/* transition is std time */
	bool		tt_ttisut;	/* transition is UT */
};

结构体 lsinfo {				/* leap second information */
	time_t		ls_trans;	/* transition time */
	int_fast64_t	ls_corr;	/* correction to apply */
};

#define SMALLEST(a, b)	(((a) < (b)) ? (a) : (b))
#define BIGGEST(a, b)	(((a) > (b)) ? (a) : (b))

#ifdef TZNAME_MAX
#define MY_TZNAME_MAX	TZNAME_MAX
#endif /* defined TZNAME_MAX */
#ifndef TZNAME_MAX
#define MY_TZNAME_MAX	255
#endif /* !defined TZNAME_MAX */

#define state __state
结构体 state {
	整数		leapcnt;
	整数		timecnt;
	整数		typecnt;
	整数		charcnt;
	bool		goback;
	bool		goahead;
	time_t		ats[TZ_MAX_TIMES];
	无符号 字符	types[TZ_MAX_TIMES];
	结构体 ttinfo	ttis[TZ_MAX_TYPES];
	字符		chars[/*CONSTCOND*/BIGGEST(BIGGEST(TZ_MAX_CHARS + 1,
				大小 gmt), (2 * (MY_TZNAME_MAX + 1)))];
	结构体 lsinfo	lsis[TZ_MAX_LEAPS];

	/* The time type to use for early times or if no transitions.
	   It is always zero for recent tzdb releases.
	   It might be nonzero for data from tzdb 2018e or earlier.  */
	整数 defaulttype;
};

枚举 r_type {
  JULIAN_DAY,		/* Jn = Julian day */
  DAY_OF_YEAR,		/* n = day of year */
  MONTH_NTH_DAY_OF_WEEK	/* Mm.n.d = month, week, day of week */
};

结构体 rule {
	枚举 r_type	r_type;		/* type of rule */
	整数		r_day;		/* day number of rule */
	整数		r_week;		/* week number of rule */
	整数		r_mon;		/* month number of rule */
	int_fast32_t	r_time;		/* transition time of rule */
};

静态 结构体 tm *gmtsub(结构体 state 常量 *, time_t 常量 *, int_fast32_t,
			 结构体 tm *);
静态 bool increment_overflow(整数 *, 整数);
静态 bool increment_overflow_time(time_t *, int_fast32_t);
静态 bool normalize_overflow32(int_fast32_t *, 整数 *, 整数);
静态 结构体 tm *timesub(time_t 常量 *, int_fast32_t, 结构体 state 常量 *,
			  结构体 tm *);
静态 bool typesequiv(结构体 state 常量 *, 整数, 整数);
静态 bool tzparse(字符 常量 *, 结构体 state *, bool);

静态 timezone_t gmtptr;

#ifndef TZ_STRLEN_MAX
#define TZ_STRLEN_MAX 255
#endif /* !defined TZ_STRLEN_MAX */

静态 字符		lcl_TZname[TZ_STRLEN_MAX + 1];
静态 整数		lcl_is_set;


#if !defined(__LIBC12_SOURCE__)
timezone_t __lclptr;
#ifdef _REENTRANT
rwlock_t __lcl_lock = RWLOCK_INITIALIZER;
#endif
#endif

/*
** Section 4.12.3 of X3.159-1989 requires that
**	Except for the strftime function, these functions [asctime,
**	ctime, gmtime, localtime] return values in one of two static
**	objects: a broken-down time structure and an array of char.
** Thanks to Paul Eggert for noting this.
*/

静态 结构体 tm	tm;

#if !HAVE_POSIX_DECLS || TZ_TIME_T || defined(__NetBSD__)
# if !defined(__LIBC12_SOURCE__)

__aconst 字符 *		tzname[2] = {
	(__aconst 字符 *)__UNCONST(wildabbr),
	(__aconst 字符 *)__UNCONST(wildabbr)
};

# else

外部 __aconst 字符 *	tzname[2];

# endif /* __LIBC12_SOURCE__ */

# if USG_COMPAT
#  if !defined(__LIBC12_SOURCE__)
长整型 			timezone = 0;
整数			daylight = 0;
#  else
外部 整数		daylight;
外部 长整型		timezone __RENAME(__timezone13);
#  endif /* __LIBC12_SOURCE__ */
# endif /* defined USG_COMPAT */

# ifdef ALTZONE
长整型			altzone = 0;
# endif /* defined ALTZONE */
#endif /* !HAVE_POSIX_DECLS */

/* Initialize *S to a value based on UTOFF, ISDST, and DESIGIDX.  */
静态 空
init_ttinfo(结构体 ttinfo *s, int_fast32_t utoff, bool isdst, 整数 desigidx)
{
	s->tt_utoff = utoff;
	s->tt_isdst = isdst;
	s->tt_desigidx = desigidx;
	s->tt_ttisstd = false;
	s->tt_ttisut = false;
}

静态 int_fast32_t
detzcode(常量 字符 *常量 codep)
{
	int_fast32_t result;
	整数	i;
	int_fast32_t one = 1;
	int_fast32_t halfmaxval = one << (32 - 2);
	int_fast32_t maxval = halfmaxval - 1 + halfmaxval;
	int_fast32_t minval = -1 - maxval;

	result = codep[0] & 0x7f;
	循环 (i = 1; i < 4; ++i)
		result = (result << 8) | (codep[i] & 0xff);

	如果 (codep[0] & 0x80) {
	  /* Do two's-complement negation even on non-two's-complement machines.
	     If the result would be minval - 1, return minval.  */
	    result -= !TWOS_COMPLEMENT(int_fast32_t) && result != 0;
	    result += minval;
	}
 	返回 result;
}

静态 int_fast64_t
detzcode64(常量 字符 *常量 codep)
{
	int_fast64_t result;
	整数	i;
	int_fast64_t one = 1;
	int_fast64_t halfmaxval = one << (64 - 2);
	int_fast64_t maxval = halfmaxval - 1 + halfmaxval;
	int_fast64_t minval = -TWOS_COMPLEMENT(int_fast64_t) - maxval;

	result = codep[0] & 0x7f;
	循环 (i = 1; i < 8; ++i)
		result = (result << 8) | (codep[i] & 0xff);

	如果 (codep[0] & 0x80) {
	  /* Do two's-complement negation even on non-two's-complement machines.
	     If the result would be minval - 1, return minval.  */
	  result -= !TWOS_COMPLEMENT(int_fast64_t) && result != 0;
	  result += minval;
	}
 	返回 result;
}

#include <stdio.h>

常量 字符 *
tzgetname(常量 timezone_t sp, 整数 isdst)
{
	整数 i;
	常量 字符 *name = NULL;
	循环 (i = 0; i < sp->typecnt; ++i) {
		常量 结构体 ttinfo *常量 ttisp = &sp->ttis[i];
		如果 (ttisp->tt_isdst == isdst)
			name = &sp->chars[ttisp->tt_desigidx];
	}
	如果 (name != NULL)
		返回 name;
	errno = ESRCH;
	返回 NULL;
}

长整型
tzgetgmtoff(常量 timezone_t sp, 整数 isdst)
{
	整数 i;
	长整型 l = -1;
	循环 (i = 0; i < sp->typecnt; ++i) {
		常量 结构体 ttinfo *常量 ttisp = &sp->ttis[i];

		如果 (ttisp->tt_isdst == isdst) {
			l = ttisp->tt_utoff;
		}
	}
	如果 (l == -1)
		errno = ESRCH;
	返回 l;
}

静态 空
scrub_abbrs(结构体 state *sp)
{
	整数 i;

	/*
	** First, replace bogus characters.
	*/
	循环 (i = 0; i < sp->charcnt; ++i)
		如果 (strchr(TZ_ABBR_CHAR_SET, sp->chars[i]) == NULL)
			sp->chars[i] = TZ_ABBR_ERR_CHAR;
	/*
	** Second, truncate long abbreviations.
	*/
	循环 (i = 0; i < sp->typecnt; ++i) {
		常量 结构体 ttinfo * 常量	ttisp = &sp->ttis[i];
		字符 *cp = &sp->chars[ttisp->tt_desigidx];

		如果 (strlen(cp) > TZ_ABBR_MAX_LEN &&
			strcmp(cp, GRANDPARENTED) != 0)
				*(cp + TZ_ABBR_MAX_LEN) = '\0';
	}
}

静态 空
update_tzname_etc(常量 结构体 state *sp, 常量 结构体 ttinfo *ttisp)
{
#if HAVE_TZNAME
	tzname[ttisp->tt_isdst] = __UNCONST(&sp->chars[ttisp->tt_desigidx]);
#endif
#if USG_COMPAT
	如果 (!ttisp->tt_isdst)
		timezone = - ttisp->tt_utoff;
#endif
#ifdef ALTZONE
	如果 (ttisp->tt_isdst)
	    altzone = - ttisp->tt_utoff;
#endif /* defined ALTZONE */
}

静态 空
settzname(空)
{
	timezone_t 常量	sp = __lclptr;
	整数			i;

#if HAVE_TZNAME
	tzname[0] = tzname[1] =
	    (__aconst 字符 *) __UNCONST(sp ? wildabbr : gmt);
#endif
#if USG_COMPAT
	daylight = 0;
	timezone = 0;
#endif
#ifdef ALTZONE
	altzone = 0;
#endif /* defined ALTZONE */
	如果 (sp == NULL) {
		返回;
	}
	/*
	** And to get the latest time zone abbreviations into tzname. . .
	*/
	循环 (i = 0; i < sp->typecnt; ++i)
		update_tzname_etc(sp, &sp->ttis[i]);

	循环 (i = 0; i < sp->timecnt; ++i) {
		常量 结构体 ttinfo * 常量 ttisp = &sp->ttis[sp->types[i]];
		update_tzname_etc(sp, ttisp);
#if USG_COMPAT
		如果 (ttisp->tt_isdst)
			daylight = 1;
#endif
	}
}

静态 bool
differ_by_repeat(常量 time_t t1, 常量 time_t t0)
{
	如果 (TYPE_BIT(time_t) - TYPE_SIGNED(time_t) < SECSPERREPEAT_BITS)
		返回 0;
	返回 (int_fast64_t)t1 - (int_fast64_t)t0 == SECSPERREPEAT;
}

联合体 input_buffer {
	/* The first part of the buffer, interpreted as a header.  */
	结构体 tzhead tzhead;

	/* The entire buffer.  */
	字符 buf[2 * 大小(结构体 tzhead) + 2 * 大小 (结构体 state)
	  + 4 * TZ_MAX_TIMES];
};

/* TZDIR with a trailing '/' rather than a trailing '\0'.  */
静态 字符 常量 tzdirslash[大小 TZDIR] = TZDIR "/";

/* Local storage needed for 'tzloadbody'.  */
联合体 local_storage {
	/* The results of analyzing the file's contents after it is opened.  */
	结构体 file_analysis {
		/* The input buffer.  */
		联合体 input_buffer u;

		/* A temporary state used for parsing a TZ string in the file.  */
		结构体 state st;
	} u;

	/* The file name to be opened.  */
	字符 fullname[/*CONSTCOND*/BIGGEST(大小 (结构体 file_analysis),
	    大小 tzdirslash + 1024)];
};

/* Load tz data from the file named NAME into *SP.  Read extended
   format if DOEXTEND.  Use *LSP for temporary storage.  Return 0 on
   success, an errno value on failure.  */
静态 整数
tzloadbody(字符 常量 *name, 结构体 state *sp, bool doextend,
  联合体 local_storage *lsp)
{
	整数			i;
	整数			fid;
	整数			stored;
	ssize_t			nread;
	bool			doaccess;
	联合体 input_buffer	*up = &lsp->u.u;
	size_t			tzheadsize = 大小(结构体 tzhead);

	sp->goback = sp->goahead = false;

	如果 (! name) {
		name = TZDEFAULT;
		如果 (! name)
			返回 EINVAL;
	}

	如果 (name[0] == ':')
		++name;
#ifdef SUPPRESS_TZDIR
	/* Do not prepend TZDIR.  This is intended for specialized
	   applications only, due to its security implications.  */
	doaccess = true;
#else
	doaccess = name[0] == '/';
#endif
	如果 (!doaccess) {
		字符 常量 *dot;
		size_t namelen = strlen(name);
		如果 (大小 lsp->fullname - 大小 tzdirslash <= namelen)
			返回 ENAMETOOLONG;

		/* Create a string "TZDIR/NAME".  Using sprintf here
		   would pull in stdio (and would fail if the
		   resulting string length exceeded INT_MAX!).  */
		memcpy(lsp->fullname, tzdirslash, 大小 tzdirslash);
		strcpy(lsp->fullname + 大小 tzdirslash, name);

		/* Set doaccess if NAME contains a ".." file name
		   component, as such a name could read a file outside
		   the TZDIR virtual subtree.  */
		循环 (dot = name; (dot = strchr(dot, '.')) != NULL; dot++)
		  如果 ((dot == name || dot[-1] == '/') && dot[1] == '.'
		      && (dot[2] == '/' || !dot[2])) {
		    doaccess = true;
		    中断;
		  }

		name = lsp->fullname;
	}
	如果 (doaccess && access(name, R_OK) != 0)
		返回 errno;

	fid = open(name, OPEN_MODE);
	如果 (fid < 0)
		返回 errno;
	nread = read(fid, up->buf, 大小 up->buf);
	如果 (nread < (ssize_t)tzheadsize) {
		整数 err = nread < 0 ? errno : EINVAL;
		close(fid);
		返回 err;
	}
	如果 (close(fid) < 0)
		返回 errno;
	循环 (stored = 4; stored <= 8; stored *= 2) {
		int_fast32_t ttisstdcnt = detzcode(up->tzhead.tzh_ttisstdcnt);
		int_fast32_t ttisutcnt = detzcode(up->tzhead.tzh_ttisutcnt);
		int_fast64_t prevtr = 0;
		int_fast32_t prevcorr = 0;
		int_fast32_t leapcnt = detzcode(up->tzhead.tzh_leapcnt);
		int_fast32_t timecnt = detzcode(up->tzhead.tzh_timecnt);
		int_fast32_t typecnt = detzcode(up->tzhead.tzh_typecnt);
		int_fast32_t charcnt = detzcode(up->tzhead.tzh_charcnt);
		字符 常量 *p = up->buf + tzheadsize;
		/* Although tzfile(5) currently requires typecnt to be nonzero,
		   support future formats that may allow zero typecnt
		   in files that have a TZ string and no transitions.  */
		如果 (! (0 <= leapcnt && leapcnt < TZ_MAX_LEAPS
		       && 0 <= typecnt && typecnt < TZ_MAX_TYPES
		       && 0 <= timecnt && timecnt < TZ_MAX_TIMES
		       && 0 <= charcnt && charcnt < TZ_MAX_CHARS
		       && (ttisstdcnt == typecnt || ttisstdcnt == 0)
		       && (ttisutcnt == typecnt || ttisutcnt == 0)))
		  返回 EINVAL;
		如果 ((size_t)nread
		    < (tzheadsize		/* struct tzhead */
		       + timecnt * stored	/* ats */
		       + timecnt		/* types */
		       + typecnt * 6		/* ttinfos */
		       + charcnt		/* chars */
		       + leapcnt * (stored + 4)	/* lsinfos */
		       + ttisstdcnt		/* ttisstds */
		       + ttisutcnt))		/* ttisuts */
		  返回 EINVAL;
		sp->leapcnt = leapcnt;
		sp->timecnt = timecnt;
		sp->typecnt = typecnt;
		sp->charcnt = charcnt;

		/* Read transitions, discarding those out of time_t range.
		   But pretend the last transition before TIME_T_MIN
		   occurred at TIME_T_MIN.  */
		timecnt = 0;
		循环 (i = 0; i < sp->timecnt; ++i) {
			int_fast64_t at
			  = stored == 4 ? detzcode(p) : detzcode64(p);
			sp->types[i] = at <= TIME_T_MAX;
			如果 (sp->types[i]) {
				time_t attime
				    = ((TYPE_SIGNED(time_t) ?
				    at < TIME_T_MIN : at < 0)
				    ? TIME_T_MIN : (time_t)at);
				如果 (timecnt && attime <= sp->ats[timecnt - 1]) {
					如果 (attime < sp->ats[timecnt - 1])
						返回 EINVAL;
					sp->types[i - 1] = 0;
					timecnt--;
				}
				sp->ats[timecnt++] = attime;
			}
			p += stored;
		}

		timecnt = 0;
		循环 (i = 0; i < sp->timecnt; ++i) {
			无符号 字符 typ = *p++;
			如果 (sp->typecnt <= typ)
			  返回 EINVAL;
			如果 (sp->types[i])
				sp->types[timecnt++] = typ;
		}
		sp->timecnt = timecnt;
		循环 (i = 0; i < sp->typecnt; ++i) {
			结构体 ttinfo *	ttisp;
			无符号 字符 isdst, desigidx;

			ttisp = &sp->ttis[i];
			ttisp->tt_utoff = detzcode(p);
			p += 4;
			isdst = *p++;
			如果 (! (isdst < 2))
				返回 EINVAL;
			ttisp->tt_isdst = isdst;
			desigidx = *p++;
			如果 (! (desigidx < sp->charcnt))
				返回 EINVAL;
			ttisp->tt_desigidx = desigidx;
		}
		循环 (i = 0; i < sp->charcnt; ++i)
			sp->chars[i] = *p++;
		sp->chars[i] = '\0';	/* ensure '\0' at end */

		/* Read leap seconds, discarding those out of time_t range.  */
		leapcnt = 0;
		循环 (i = 0; i < sp->leapcnt; ++i) {
			int_fast64_t tr = stored == 4 ? detzcode(p) :
			    detzcode64(p);
			int_fast32_t corr = detzcode(p + stored);
			p += stored + 4;
			/* Leap seconds cannot occur before the Epoch.  */
			如果 (tr < 0)
				返回 EINVAL;
			如果 (tr <= TIME_T_MAX) {
		    /* Leap seconds cannot occur more than once per UTC month,
		       and UTC months are at least 28 days long (minus 1
		       second for a negative leap second).  Each leap second's
		       correction must differ from the previous one's by 1
		       second.  */
				如果 (tr - prevtr < 28 * SECSPERDAY - 1
				    || (corr != prevcorr - 1
				    && corr != prevcorr + 1))
					  返回 EINVAL;

				sp->lsis[leapcnt].ls_trans =
				    (time_t)(prevtr = tr);
				sp->lsis[leapcnt].ls_corr = prevcorr = corr;
				leapcnt++;
			}
		}
		sp->leapcnt = leapcnt;

		循环 (i = 0; i < sp->typecnt; ++i) {
			结构体 ttinfo *	ttisp;

			ttisp = &sp->ttis[i];
			如果 (ttisstdcnt == 0)
				ttisp->tt_ttisstd = false;
			否则 {
				如果 (*p != true && *p != false)
				  返回 EINVAL;
				ttisp->tt_ttisstd = *p++;
			}
		}
		循环 (i = 0; i < sp->typecnt; ++i) {
			结构体 ttinfo *	ttisp;

			ttisp = &sp->ttis[i];
			如果 (ttisutcnt == 0)
				ttisp->tt_ttisut = false;
			否则 {
				如果 (*p != true && *p != false)
						返回 EINVAL;
				ttisp->tt_ttisut = *p++;
			}
		}
		/*
		** If this is an old file, we're done.
		*/
		如果 (up->tzhead.tzh_version[0] == '\0')
			中断;
		nread -= p - up->buf;
		memmove(up->buf, p, (size_t)nread);
	}
	如果 (doextend && nread > 2 &&
		up->buf[0] == '\n' && up->buf[nread - 1] == '\n' &&
		sp->typecnt + 2 <= TZ_MAX_TYPES) {
			结构体 state *ts = &lsp->u.st;

			up->buf[nread - 1] = '\0';
			如果 (tzparse(&up->buf[1], ts, false)) {

			  /* Attempt to reuse existing abbreviations.
			     Without this, America/Anchorage would be right on
			     the edge after 2037 when TZ_MAX_CHARS is 50, as
			     sp->charcnt equals 40 (for LMT AST AWT APT AHST
			     AHDT YST AKDT AKST) and ts->charcnt equals 10
			     (for AKST AKDT).  Reusing means sp->charcnt can
			     stay 40 in this example.  */
			  整数 gotabbr = 0;
			  整数 charcnt = sp->charcnt;
			  循环 (i = 0; i < ts->typecnt; i++) {
			    字符 *tsabbr = ts->chars + ts->ttis[i].tt_desigidx;
			    整数 j;
			    循环 (j = 0; j < charcnt; j++)
			      如果 (strcmp(sp->chars + j, tsabbr) == 0) {
				ts->ttis[i].tt_desigidx = j;
				gotabbr++;
				中断;
			      }
			    如果 (! (j < charcnt)) {
			      size_t tsabbrlen = strlen(tsabbr);
			      如果 (j + tsabbrlen < TZ_MAX_CHARS) {
				strcpy(sp->chars + j, tsabbr);
				charcnt = (int_fast32_t)(j + tsabbrlen + 1);
				ts->ttis[i].tt_desigidx = j;
				gotabbr++;
			      }
			    }
			  }
			  如果 (gotabbr == ts->typecnt) {
			    sp->charcnt = charcnt;

			    /* Ignore any trailing, no-op transitions generated
			       by zic as they don't help here and can run afoul
			       of bugs in zic 2016j or earlier.  */
			    当 (1 < sp->timecnt
				   && (sp->types[sp->timecnt - 1]
				       == sp->types[sp->timecnt - 2]))
			      sp->timecnt--;

			    循环 (i = 0; i < ts->timecnt; i++)
			      如果 (sp->timecnt == 0
				  || sp->ats[sp->timecnt - 1] < ts->ats[i])
				中断;
			    当 (i < ts->timecnt
				   && sp->timecnt < TZ_MAX_TIMES) {
			      sp->ats[sp->timecnt] = ts->ats[i];
			      sp->types[sp->timecnt] = (sp->typecnt
							+ ts->types[i]);
			      sp->timecnt++;
			      i++;
			    }
			    循环 (i = 0; i < ts->typecnt; i++)
			      sp->ttis[sp->typecnt++] = ts->ttis[i];
			  }
			}
	}
	如果 (sp->typecnt == 0)
	  返回 EINVAL;
	如果 (sp->timecnt > 1) {
		循环 (i = 1; i < sp->timecnt; ++i)
			如果 (typesequiv(sp, sp->types[i], sp->types[0]) &&
				differ_by_repeat(sp->ats[i], sp->ats[0])) {
					sp->goback = true;
					中断;
				}
		循环 (i = sp->timecnt - 2; i >= 0; --i)
			如果 (typesequiv(sp, sp->types[sp->timecnt - 1],
				sp->types[i]) &&
				differ_by_repeat(sp->ats[sp->timecnt - 1],
				sp->ats[i])) {
					sp->goahead = true;
					中断;
		}
	}

	/* Infer sp->defaulttype from the data.  Although this default
	   type is always zero for data from recent tzdb releases,
	   things are trickier for data from tzdb 2018e or earlier.

	   The first set of heuristics work around bugs in 32-bit data
	   generated by tzdb 2013c or earlier.  The workaround is for
	   zones like Australia/Macquarie where timestamps before the
	   first transition have a time type that is not the earliest
	   standard-time type.  See:
	   https://mm.icann.org/pipermail/tz/2013-May/019368.html */
	/*
	** If type 0 is unused in transitions,
	** it's the type to use for early times.
	*/
	循环 (i = 0; i < sp->timecnt; ++i)
		如果 (sp->types[i] == 0)
			中断;
	i = i < sp->timecnt ? -1 : 0;
	/*
	** Absent the above,
	** if there are transition times
	** and the first transition is to a daylight time
	** find the standard type less than and closest to
	** the type of the first transition.
	*/
	如果 (i < 0 && sp->timecnt > 0 && sp->ttis[sp->types[0]].tt_isdst) {
		i = sp->types[0];
		当 (--i >= 0)
			如果 (!sp->ttis[i].tt_isdst)
				中断;
	}
	/* The next heuristics are for data generated by tzdb 2018e or
	   earlier, for zones like EST5EDT where the first transition
	   is to DST.  */
	/*
	** If no result yet, find the first standard type.
	** If there is none, punt to type zero.
	*/
	如果 (i < 0) {
		i = 0;
		当 (sp->ttis[i].tt_isdst)
			如果 (++i >= sp->typecnt) {
				i = 0;
				中断;
			}
	}
	/* A simple 'sp->defaulttype = 0;' would suffice here if we
	   didn't have to worry about 2018e-or-earlier data.  Even
	   simpler would be to remove the defaulttype member and just
	   use 0 in its place.  */
	sp->defaulttype = i;

	返回 0;
}

/* Load tz data from the file named NAME into *SP.  Read extended
   format if DOEXTEND.  Return 0 on success, an errno value on failure.  */
静态 整数
tzload(字符 常量 *name, 结构体 state *sp, bool doextend)
{
	联合体 local_storage *lsp = malloc(大小 *lsp);
	如果 (!lsp)
		返回 errno;
	否则 {
		整数 err = tzloadbody(name, sp, doextend, lsp);
		free(lsp);
		返回 err;
	}
}

静态 bool
typesequiv(常量 结构体 state *sp, 整数 a, 整数 b)
{
	bool result;

	如果 (sp == NULL ||
		a < 0 || a >= sp->typecnt ||
		b < 0 || b >= sp->typecnt)
			result = false;
	否则 {
		常量 结构体 ttinfo *	ap = &sp->ttis[a];
		常量 结构体 ttinfo *	bp = &sp->ttis[b];
		result = (ap->tt_utoff == bp->tt_utoff
			  && ap->tt_isdst == bp->tt_isdst
			  && ap->tt_ttisstd == bp->tt_ttisstd
			  && ap->tt_ttisut == bp->tt_ttisut
			  && (strcmp(&sp->chars[ap->tt_desigidx],
				     &sp->chars[bp->tt_desigidx])
			      == 0));
	}
	返回 result;
}

静态 常量 整数	mon_lengths[2][MONSPERYEAR] = {
	{ 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 },
	{ 31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 }
};

静态 常量 整数	year_lengths[2] = {
	DAYSPERNYEAR, DAYSPERLYEAR
};

/*
** Given a pointer into a timezone string, scan until a character that is not
** a valid character in a time zone abbreviation is found.
** Return a pointer to that character.
*/

静态 ATTRIBUTE_PURE 常量 字符 *
getzname(常量 字符 *strp)
{
	字符	c;

	当 ((c = *strp) != '\0' && !is_digit(c) && c != ',' && c != '-' &&
		c != '+')
			++strp;
	返回 strp;
}

/*
** Given a pointer into an extended timezone string, scan until the ending
** delimiter of the time zone abbreviation is located.
** Return a pointer to the delimiter.
**
** As with getzname above, the legal character set is actually quite
** restricted, with other characters producing undefined results.
** We don't do any checking here; checking is done later in common-case code.
*/

静态 ATTRIBUTE_PURE 常量 字符 *
getqzname(常量 字符 *strp, 常量 整数 delim)
{
	整数	c;

	当 ((c = *strp) != '\0' && c != delim)
		++strp;
	返回 strp;
}

/*
** Given a pointer into a timezone string, extract a number from that string.
** Check that the number is within a specified range; if it is not, return
** NULL.
** Otherwise, return a pointer to the first character not part of the number.
*/

静态 常量 字符 *
getnum(常量 字符 *strp, 整数 *常量 nump, 常量 整数 min, 常量 整数 max)
{
	字符	c;
	整数	num;

	如果 (strp == NULL || !is_digit(c = *strp)) {
		errno = EINVAL;
		返回 NULL;
	}
	num = 0;
	做 {
		num = num * 10 + (c - '0');
		如果 (num > max) {
			errno = EOVERFLOW;
			返回 NULL;	/* illegal value */
		}
		c = *++strp;
	} 当 (is_digit(c));
	如果 (num < min) {
		errno = EINVAL;
		返回 NULL;		/* illegal value */
	}
	*nump = num;
	返回 strp;
}

/*
** Given a pointer into a timezone string, extract a number of seconds,
** in hh[:mm[:ss]] form, from the string.
** If any error occurs, return NULL.
** Otherwise, return a pointer to the first character not part of the number
** of seconds.
*/

静态 常量 字符 *
getsecs(常量 字符 *strp, int_fast32_t *常量 secsp)
{
	整数	num;

	/*
	** 'HOURSPERDAY * DAYSPERWEEK - 1' allows quasi-Posix rules like
	** "M10.4.6/26", which does not conform to Posix,
	** but which specifies the equivalent of
	** "02:00 on the first Sunday on or after 23 Oct".
	*/
	strp = getnum(strp, &num, 0, HOURSPERDAY * DAYSPERWEEK - 1);
	如果 (strp == NULL)
		返回 NULL;
	*secsp = num * (int_fast32_t) SECSPERHOUR;
	如果 (*strp == ':') {
		++strp;
		strp = getnum(strp, &num, 0, MINSPERHOUR - 1);
		如果 (strp == NULL)
			返回 NULL;
		*secsp += num * SECSPERMIN;
		如果 (*strp == ':') {
			++strp;
			/* 'SECSPERMIN' allows for leap seconds.  */
			strp = getnum(strp, &num, 0, SECSPERMIN);
			如果 (strp == NULL)
				返回 NULL;
			*secsp += num;
		}
	}
	返回 strp;
}

/*
** Given a pointer into a timezone string, extract an offset, in
** [+-]hh[:mm[:ss]] form, from the string.
** If any error occurs, return NULL.
** Otherwise, return a pointer to the first character not part of the time.
*/

静态 常量 字符 *
getoffset(常量 字符 *strp, int_fast32_t *常量 offsetp)
{
	bool neg = false;

	如果 (*strp == '-') {
		neg = true;
		++strp;
	} 否则 如果 (*strp == '+')
		++strp;
	strp = getsecs(strp, offsetp);
	如果 (strp == NULL)
		返回 NULL;		/* illegal time */
	如果 (neg)
		*offsetp = -*offsetp;
	返回 strp;
}

/*
** Given a pointer into a timezone string, extract a rule in the form
** date[/time]. See POSIX section 8 for the format of "date" and "time".
** If a valid rule is not found, return NULL.
** Otherwise, return a pointer to the first character not part of the rule.
*/

静态 常量 字符 *
getrule(常量 字符 *strp, 结构体 rule *常量 rulep)
{
	如果 (*strp == 'J') {
		/*
		** Julian day.
		*/
		rulep->r_type = JULIAN_DAY;
		++strp;
		strp = getnum(strp, &rulep->r_day, 1, DAYSPERNYEAR);
	} 否则 如果 (*strp == 'M') {
		/*
		** Month, week, day.
		*/
		rulep->r_type = MONTH_NTH_DAY_OF_WEEK;
		++strp;
		strp = getnum(strp, &rulep->r_mon, 1, MONSPERYEAR);
		如果 (strp == NULL)
			返回 NULL;
		如果 (*strp++ != '.')
			返回 NULL;
		strp = getnum(strp, &rulep->r_week, 1, 5);
		如果 (strp == NULL)
			返回 NULL;
		如果 (*strp++ != '.')
			返回 NULL;
		strp = getnum(strp, &rulep->r_day, 0, DAYSPERWEEK - 1);
	} 否则 如果 (is_digit(*strp)) {
		/*
		** Day of year.
		*/
		rulep->r_type = DAY_OF_YEAR;
		strp = getnum(strp, &rulep->r_day, 0, DAYSPERLYEAR - 1);
	} 否则	返回 NULL;		/* invalid format */
	如果 (strp == NULL)
		返回 NULL;
	如果 (*strp == '/') {
		/*
		** Time specified.
		*/
		++strp;
		strp = getoffset(strp, &rulep->r_time);
	} 否则	rulep->r_time = 2 * SECSPERHOUR;	/* default = 2:00:00 */
	返回 strp;
}

/*
** Given a year, a rule, and the offset from UT at the time that rule takes
** effect, calculate the year-relative time that rule takes effect.
*/

静态 int_fast32_t
transtime(常量 整数 year, 常量 结构体 rule *常量 rulep,
	  常量 int_fast32_t offset)
{
	bool	leapyear;
	int_fast32_t value;
	整数	i;
	整数		d, m1, yy0, yy1, yy2, dow;

	INITIALIZE(value);
	leapyear = isleap(year);
	开关 (rulep->r_type) {

	情况 JULIAN_DAY:
		/*
		** Jn - Julian day, 1 == January 1, 60 == March 1 even in leap
		** years.
		** In non-leap years, or if the day number is 59 or less, just
		** add SECSPERDAY times the day number-1 to the time of
		** January 1, midnight, to get the day.
		*/
		value = (rulep->r_day - 1) * SECSPERDAY;
		如果 (leapyear && rulep->r_day >= 60)
			value += SECSPERDAY;
		中断;

	情况 DAY_OF_YEAR:
		/*
		** n - day of year.
		** Just add SECSPERDAY times the day number to the time of
		** January 1, midnight, to get the day.
		*/
		value = rulep->r_day * SECSPERDAY;
		中断;

	情况 MONTH_NTH_DAY_OF_WEEK:
		/*
		** Mm.n.d - nth "dth day" of month m.
		*/

		/*
		** Use Zeller's Congruence to get day-of-week of first day of
		** month.
		*/
		m1 = (rulep->r_mon + 9) % 12 + 1;
		yy0 = (rulep->r_mon <= 2) ? (year - 1) : year;
		yy1 = yy0 / 100;
		yy2 = yy0 % 100;
		dow = ((26 * m1 - 2) / 10 +
			1 + yy2 + yy2 / 4 + yy1 / 4 - 2 * yy1) % 7;
		如果 (dow < 0)
			dow += DAYSPERWEEK;

		/*
		** "dow" is the day-of-week of the first day of the month. Get
		** the day-of-month (zero-origin) of the first "dow" day of the
		** month.
		*/
		d = rulep->r_day - dow;
		如果 (d < 0)
			d += DAYSPERWEEK;
		循环 (i = 1; i < rulep->r_week; ++i) {
			如果 (d + DAYSPERWEEK >=
				mon_lengths[leapyear][rulep->r_mon - 1])
					中断;
			d += DAYSPERWEEK;
		}

		/*
		** "d" is the day-of-month (zero-origin) of the day we want.
		*/
		value = d * SECSPERDAY;
		循环 (i = 0; i < rulep->r_mon - 1; ++i)
			value += mon_lengths[leapyear][i] * SECSPERDAY;
		中断;
	}

	/*
	** "value" is the year-relative time of 00:00:00 UT on the day in
	** question. To get the year-relative time of the specified local
	** time on that day, add the transition time and the current offset
	** from UT.
	*/
	返回 value + rulep->r_time + offset;
}

/*
** Given a POSIX section 8-style TZ string, fill in the rule tables as
** appropriate.
*/

静态 bool
tzparse(常量 字符 *name, 结构体 state *sp, bool lastditch)
{
	常量 字符 *	stdname;
	常量 字符 *	dstname;
	size_t		stdlen;
	size_t		dstlen;
	size_t		charcnt;
	int_fast32_t	stdoffset;
	int_fast32_t	dstoffset;
	字符 *		cp;
	bool		load_ok;

	dstname = NULL; /* XXX gcc */
	stdname = name;
	如果 (lastditch) {
		stdlen = 大小 gmt - 1;
		name += stdlen;
		stdoffset = 0;
	} 否则 {
		如果 (*name == '<') {
			name++;
			stdname = name;
			name = getqzname(name, '>');
			如果 (*name != '>')
			  返回 false;
			stdlen = name - stdname;
			name++;
		} 否则 {
			name = getzname(name);
			stdlen = name - stdname;
		}
		如果 (!stdlen)
			返回 false;
		name = getoffset(name, &stdoffset);
		如果 (name == NULL)
			返回 false;
	}
	charcnt = stdlen + 1;
	如果 (大小 sp->chars < charcnt)
		返回 false;
	load_ok = tzload(TZDEFRULES, sp, false) == 0;
	如果 (!load_ok)
		sp->leapcnt = 0;		/* so, we're off a little */
	如果 (*name != '\0') {
		如果 (*name == '<') {
			dstname = ++name;
			name = getqzname(name, '>');
			如果 (*name != '>')
				返回 false;
			dstlen = name - dstname;
			name++;
		} 否则 {
			dstname = name;
			name = getzname(name);
			dstlen = name - dstname; /* length of DST abbr. */
		}
		如果 (!dstlen)
		  返回 false;
		charcnt += dstlen + 1;
		如果 (大小 sp->chars < charcnt)
		  返回 false;
		如果 (*name != '\0' && *name != ',' && *name != ';') {
			name = getoffset(name, &dstoffset);
			如果 (name == NULL)
			  返回 false;
		} 否则	dstoffset = stdoffset - SECSPERHOUR;
		如果 (*name == '\0' && !load_ok)
			name = TZDEFRULESTRING;
		如果 (*name == ',' || *name == ';') {
			结构体 rule	start;
			结构体 rule	end;
			整数		year;
			整数		yearlim;
			整数		timecnt;
			time_t		janfirst;
			int_fast32_t janoffset = 0;
			整数 yearbeg;

			++name;
			如果 ((name = getrule(name, &start)) == NULL)
				返回 false;
			如果 (*name++ != ',')
				返回 false;
			如果 ((name = getrule(name, &end)) == NULL)
				返回 false;
			如果 (*name != '\0')
				返回 false;
			sp->typecnt = 2;	/* standard time and DST */
			/*
			** Two transitions per year, from EPOCH_YEAR forward.
			*/
			init_ttinfo(&sp->ttis[0], -stdoffset, false, 0);
			init_ttinfo(&sp->ttis[1], -dstoffset, true, 
			    (整数)(stdlen + 1));
			sp->defaulttype = 0;
			timecnt = 0;
			janfirst = 0;
			yearbeg = EPOCH_YEAR;

			做 {
			  int_fast32_t yearsecs
			    = year_lengths[isleap(yearbeg - 1)] * SECSPERDAY;
			  yearbeg--;
			  如果 (increment_overflow_time(&janfirst, -yearsecs)) {
			    janoffset = -yearsecs;
			    中断;
			  }
			} 当 (EPOCH_YEAR - YEARSPERREPEAT / 2 < yearbeg);

			yearlim = yearbeg + YEARSPERREPEAT + 1;
			循环 (year = yearbeg; year < yearlim; year++) {
				int_fast32_t
				  starttime = transtime(year, &start, stdoffset),
				  endtime = transtime(year, &end, dstoffset);
				int_fast32_t
				  yearsecs = (year_lengths[isleap(year)]
					      * SECSPERDAY);
				bool reversed = endtime < starttime;
				如果 (reversed) {
					int_fast32_t swap = starttime;
					starttime = endtime;
					endtime = swap;
				}
				如果 (reversed
				    || (starttime < endtime
					&& (endtime - starttime
					    < (yearsecs
					       + (stdoffset - dstoffset))))) {
					如果 (TZ_MAX_TIMES - 2 < timecnt)
						中断;
					sp->ats[timecnt] = janfirst;
					如果 (! increment_overflow_time
					    (&sp->ats[timecnt],
					     janoffset + starttime))
					  sp->types[timecnt++] = !reversed;
					sp->ats[timecnt] = janfirst;
					如果 (! increment_overflow_time
					    (&sp->ats[timecnt],
					     janoffset + endtime)) {
					  sp->types[timecnt++] = reversed;
					  yearlim = year + YEARSPERREPEAT + 1;
					}
				}
				如果 (increment_overflow_time
				    (&janfirst, janoffset + yearsecs))
					中断;
				janoffset = 0;
			}
			sp->timecnt = timecnt;
			如果 (! timecnt) {
				sp->ttis[0] = sp->ttis[1];
				sp->typecnt = 1;	/* Perpetual DST.  */
			} 否则 如果 (YEARSPERREPEAT < year - yearbeg)
				sp->goback = sp->goahead = true;
		} 否则 {
			int_fast32_t	theirstdoffset;
			int_fast32_t	theirdstoffset;
			int_fast32_t	theiroffset;
			bool		isdst;
			整数		i;
			整数		j;

			如果 (*name != '\0')
				返回 false;
			/*
			** Initial values of theirstdoffset and theirdstoffset.
			*/
			theirstdoffset = 0;
			循环 (i = 0; i < sp->timecnt; ++i) {
				j = sp->types[i];
				如果 (!sp->ttis[j].tt_isdst) {
					theirstdoffset =
						- sp->ttis[j].tt_utoff;
					中断;
				}
			}
			theirdstoffset = 0;
			循环 (i = 0; i < sp->timecnt; ++i) {
				j = sp->types[i];
				如果 (sp->ttis[j].tt_isdst) {
					theirdstoffset =
						- sp->ttis[j].tt_utoff;
					中断;
				}
			}
			/*
			** Initially we're assumed to be in standard time.
			*/
			isdst = false;
			theiroffset = theirstdoffset;
			/*
			** Now juggle transition times and types
			** tracking offsets as you do.
			*/
			循环 (i = 0; i < sp->timecnt; ++i) {
				j = sp->types[i];
				sp->types[i] = sp->ttis[j].tt_isdst;
				如果 (sp->ttis[j].tt_ttisut) {
					/* No adjustment to transition time */
				} 否则 {
					/*
					** If daylight saving time is in
					** effect, and the transition time was
					** not specified as standard time, add
					** the daylight saving time offset to
					** the transition time; otherwise, add
					** the standard time offset to the
					** transition time.
					*/
					/*
					** Transitions from DST to DDST
					** will effectively disappear since
					** POSIX provides for only one DST
					** offset.
					*/
					如果 (isdst && !sp->ttis[j].tt_ttisstd) {
						sp->ats[i] += (time_t)
						    (dstoffset - theirdstoffset);
					} 否则 {
						sp->ats[i] += (time_t)
						    (stdoffset - theirstdoffset);
					}
				}
				theiroffset = -sp->ttis[j].tt_utoff;
				如果 (sp->ttis[j].tt_isdst)
					theirstdoffset = theiroffset;
				否则	theirdstoffset = theiroffset;
			}
			/*
			** Finally, fill in ttis.
			*/
			init_ttinfo(&sp->ttis[0], -stdoffset, false, 0);
			init_ttinfo(&sp->ttis[1], -dstoffset, true,
			    (整数)(stdlen + 1));
			sp->typecnt = 2;
			sp->defaulttype = 0;
		}
	} 否则 {
		dstlen = 0;
		sp->typecnt = 1;		/* only standard time */
		sp->timecnt = 0;
		init_ttinfo(&sp->ttis[0], -stdoffset, false, 0);
		init_ttinfo(&sp->ttis[1], 0, false, 0);
		sp->defaulttype = 0;
	}
	sp->charcnt = (整数)charcnt;
	cp = sp->chars;
	(空) memcpy(cp, stdname, stdlen);
	cp += stdlen;
	*cp++ = '\0';
	如果 (dstlen != 0) {
		(空) memcpy(cp, dstname, dstlen);
		*(cp + dstlen) = '\0';
	}
	返回 true;
}

静态 空
gmtload(结构体 state *常量 sp)
{
	如果 (tzload(gmt, sp, true) != 0)
		(空) tzparse(gmt, sp, true);
}

静态 整数
zoneinit(结构体 state *sp, 字符 常量 *name)
{
	如果 (name && ! name[0]) {
		/*
		** User wants it fast rather than right.
		*/
		sp->leapcnt = 0;		/* so, we're off a little */
		sp->timecnt = 0;
		sp->typecnt = 1;
		sp->charcnt = 0;
		sp->goback = sp->goahead = false;
		init_ttinfo(&sp->ttis[0], 0, false, 0);
		strcpy(sp->chars, gmt);
		sp->defaulttype = 0;
		返回 0;
	} 否则 {
		整数 err = tzload(name, sp, true);
		如果 (err != 0 && name && name[0] != ':' &&
		    tzparse(name, sp, false))
			err = 0;
		如果 (err == 0)
			scrub_abbrs(sp);
		返回 err;
	}
}
 
静态 空
tzsetlcl(字符 常量 *name)
{
	结构体 state *sp = __lclptr;
	整数 lcl = name ? strlen(name) < 大小 lcl_TZname : -1;
	如果 (lcl < 0 ? lcl_is_set < 0
	    : 0 < lcl_is_set && strcmp(lcl_TZname, name) == 0)
		返回;

	如果 (! sp)
		__lclptr = sp = malloc(大小 *__lclptr);
	如果 (sp) {
		如果 (zoneinit(sp, name) != 0)
			zoneinit(sp, "");
		如果 (0 < lcl)
			strcpy(lcl_TZname, name);
	}
	settzname();
	lcl_is_set = lcl;
}

#ifdef STD_INSPIRED
空
tzsetwall(空)
{
	rwlock_wrlock(&__lcl_lock);
	tzsetlcl(NULL);
	rwlock_unlock(&__lcl_lock);
}
#endif

空
tzset_unlocked(空)
{
	tzsetlcl(getenv("TZ"));
}

空
tzset(空)
{
	rwlock_wrlock(&__lcl_lock);
	tzset_unlocked();
	rwlock_unlock(&__lcl_lock);
}

静态 空
gmtcheck(空)
{
	静态 bool gmt_is_set;
	rwlock_wrlock(&__lcl_lock);
	如果 (! gmt_is_set) {
		gmtptr = malloc(大小 *gmtptr);
		如果 (gmtptr)
			gmtload(gmtptr);
		gmt_is_set = true;
	}
	rwlock_unlock(&__lcl_lock);
}

#if NETBSD_INSPIRED

timezone_t
tzalloc(常量 字符 *name)
{
	timezone_t sp = malloc(大小 *sp);
	如果 (sp) {
		整数 err = zoneinit(sp, name);
		如果 (err != 0) {
			free(sp);
			errno = err;
			返回 NULL;
		}
	}
	返回 sp;
}

空
tzfree(timezone_t sp)
{
	free(sp);
}

/*
** NetBSD 6.1.4 has ctime_rz, but omit it because POSIX says ctime and
** ctime_r are obsolescent and have potential security problems that
** ctime_rz would share.  Callers can instead use localtime_rz + strftime.
**
** NetBSD 6.1.4 has tzgetname, but omit it because it doesn't work
** in zones with three or more time zone abbreviations.
** Callers can instead use localtime_rz + strftime.
*/

#endif

/*
** The easy way to behave "as if no library function calls" localtime
** is to not call it, so we drop its guts into "localsub", which can be
** freely called. (And no, the PANS doesn't require the above behavior,
** but it *is* desirable.)
**
** If successful and SETNAME is nonzero,
** set the applicable parts of tzname, timezone and altzone;
** however, it's OK to omit this step if the timezone is POSIX-compatible,
** since in that case tzset should have already done this step correctly.
** SETNAME's type is intfast32_t for compatibility with gmtsub,
** but it is actually a boolean and its value should be 0 or 1.
*/

/*ARGSUSED*/
静态 结构体 tm *
localsub(结构体 state 常量 *sp, time_t 常量 *timep, int_fast32_t setname,
	 结构体 tm *常量 tmp)
{
	常量 结构体 ttinfo *	ttisp;
	整数			i;
	结构体 tm *		result;
	常量 time_t			t = *timep;

	如果 (sp == NULL) {
		/* Don't bother to set tzname etc.; tzset has already done it.  */
		返回 gmtsub(gmtptr, timep, 0, tmp);
	}
	如果 ((sp->goback && t < sp->ats[0]) ||
		(sp->goahead && t > sp->ats[sp->timecnt - 1])) {
			time_t			newt = t;
			time_t		seconds;
			time_t		years;

			如果 (t < sp->ats[0])
				seconds = sp->ats[0] - t;
			否则	seconds = t - sp->ats[sp->timecnt - 1];
			--seconds;
			years = (time_t)((seconds / SECSPERREPEAT + 1) * YEARSPERREPEAT);
			seconds = (time_t)(years * AVGSECSPERYEAR);
			如果 (t < sp->ats[0])
				newt += seconds;
			否则	newt -= seconds;
			如果 (newt < sp->ats[0] ||
				newt > sp->ats[sp->timecnt - 1]) {
				errno = EINVAL;
				返回 NULL;	/* "cannot happen" */
			}
			result = localsub(sp, &newt, setname, tmp);
			如果 (result) {
				int_fast64_t newy;

				newy = result->tm_year;
				如果 (t < sp->ats[0])
					newy -= years;
				否则	newy += years;
				如果 (! (INT_MIN <= newy && newy <= INT_MAX)) {
					errno = EOVERFLOW;
					返回 NULL;
				}
				result->tm_year = (整数)newy;
			}
			返回 result;
	}
	如果 (sp->timecnt == 0 || t < sp->ats[0]) {
		i = sp->defaulttype;
	} 否则 {
		整数	lo = 1;
		整数	hi = sp->timecnt;

		当 (lo < hi) {
			整数	mid = (lo + hi) / 2;

			如果 (t < sp->ats[mid])
				hi = mid;
			否则	lo = mid + 1;
		}
		i = (整数) sp->types[lo - 1];
	}
	ttisp = &sp->ttis[i];
	/*
	** To get (wrong) behavior that's compatible with System V Release 2.0
	** you'd replace the statement below with
	**	t += ttisp->tt_utoff;
	**	timesub(&t, 0L, sp, tmp);
	*/
	result = timesub(&t, ttisp->tt_utoff, sp, tmp);
	如果 (result) {
		result->tm_isdst = ttisp->tt_isdst;
#ifdef TM_ZONE
		result->TM_ZONE = __UNCONST(&sp->chars[ttisp->tt_desigidx]);
#endif /* defined TM_ZONE */
		如果 (setname)
			update_tzname_etc(sp, ttisp);
	}
	返回 result;
}

#if NETBSD_INSPIRED

结构体 tm *
localtime_rz(timezone_t sp, time_t 常量 *timep, 结构体 tm *tmp)
{
	返回 localsub(sp, timep, 0, tmp);
}

#endif

静态 结构体 tm *
localtime_tzset(time_t 常量 *timep, 结构体 tm *tmp, bool setname)
{
	rwlock_wrlock(&__lcl_lock);
	如果 (setname || !lcl_is_set)
		tzset_unlocked();
	tmp = localsub(__lclptr, timep, setname, tmp);
	rwlock_unlock(&__lcl_lock);
	返回 tmp;
}

结构体 tm *
localtime(常量 time_t *timep)
{
	返回 localtime_tzset(timep, &tm, true);
}

结构体 tm *
localtime_r(常量 time_t * __restrict timep, 结构体 tm *tmp)
{
	返回 localtime_tzset(timep, tmp, true);
}

/*
** gmtsub is to gmtime as localsub is to localtime.
*/

静态 结构体 tm *
gmtsub(结构体 state 常量 *sp, 常量 time_t *timep, int_fast32_t offset,
       结构体 tm *tmp)
{
	结构体 tm *	result;

	result = timesub(timep, offset, gmtptr, tmp);
#ifdef TM_ZONE
	/*
	** Could get fancy here and deliver something such as
	** "+xx" or "-xx" if offset is non-zero,
	** but this is no time for a treasure hunt.
	*/
	如果 (result)
		result->TM_ZONE = offset ? __UNCONST(wildabbr) : gmtptr ?
		    gmtptr->chars : __UNCONST(gmt);
#endif /* defined TM_ZONE */
	返回 result;
}


/*
** Re-entrant version of gmtime.
*/

结构体 tm *
gmtime_r(常量 time_t *timep, 结构体 tm *tmp)
{
	gmtcheck();
	返回 gmtsub(NULL, timep, 0, tmp);
}

结构体 tm *
gmtime(常量 time_t *timep)
{
	返回 gmtime_r(timep, &tm);
}
#ifdef STD_INSPIRED

结构体 tm *
offtime(常量 time_t *timep, 长整型 offset)
{
	gmtcheck();
	返回 gmtsub(gmtptr, timep, (int_fast32_t)offset, &tm);
}

结构体 tm *
offtime_r(常量 time_t *timep, 长整型 offset, 结构体 tm *tmp)
{
	gmtcheck();
	返回 gmtsub(NULL, timep, (int_fast32_t)offset, tmp);
}

#endif /* defined STD_INSPIRED */

#if TZ_TIME_T

# if USG_COMPAT
#  define daylight 0
#  define timezone 0
# endif
# ifndef ALTZONE
#  define altzone 0
# endif
 
/* Convert from the underlying system's time_t to the ersatz time_tz,
   which is called 'time_t' in this file.  Typically, this merely
   converts the time's integer width.  On some platforms, the system
   time is local time not UT, or uses some epoch other than the POSIX
   epoch.

   Although this code appears to define a function named 'time' that
   returns time_t, the macros in private.h cause this code to actually
   define a function named 'tz_time' that returns tz_time_t.  The call
   to sys_time invokes the underlying system's 'time' function.  */
 
time_t
time(time_t *p)
{
  time_t r = sys_time(0);
  如果 (r != (time_t) -1) {
    int_fast32_t offset = EPOCH_LOCAL ? (daylight ? timezone : altzone) : 0;
    如果 (increment_overflow32(&offset, -EPOCH_OFFSET)
	|| increment_overflow_time (&r, offset)) {
      errno = EOVERFLOW;
      r = -1;
    }
  }
  如果 (p)
    *p = r;
  返回 r;
}
#endif

/*
** Return the number of leap years through the end of the given year
** where, to make the math easy, the answer for year zero is defined as zero.
*/
静态 整数
leaps_thru_end_of_nonneg(整数 y)
{
	返回 y / 4 - y / 100 + y / 400;
}

静态 整数 ATTRIBUTE_PURE
leaps_thru_end_of(常量 整数 y)
{
	返回 (y < 0
		? -1 - leaps_thru_end_of_nonneg(-1 - y)
		: leaps_thru_end_of_nonneg(y));
}

静态 结构体 tm *
timesub(常量 time_t *timep, int_fast32_t offset,
    常量 结构体 state *sp, 结构体 tm *tmp)
{
	常量 结构体 lsinfo *	lp;
	time_t			tdays;
	整数			idays;	/* unsigned would be so 2003 */
	int_fast64_t		rem;
	整数			y;
	常量 整数 *		ip;
	int_fast64_t		corr;
	整数			hit;
	整数			i;

	corr = 0;
	hit = false;
	i = (sp == NULL) ? 0 : sp->leapcnt;
	当 (--i >= 0) {
		lp = &sp->lsis[i];
		如果 (*timep >= lp->ls_trans) {
			corr = lp->ls_corr;
			hit = (*timep == lp->ls_trans
			       && (i == 0 ? 0 : lp[-1].ls_corr) < corr);
			中断;
		}
	}
	y = EPOCH_YEAR;
	tdays = (time_t)(*timep / SECSPERDAY);
	rem = *timep % SECSPERDAY;
	当 (tdays < 0 || tdays >= year_lengths[isleap(y)]) {
		整数		newy;
		time_t	tdelta;
		整数	idelta;
		整数	leapdays;

		tdelta = tdays / DAYSPERLYEAR;
		如果 (! ((! TYPE_SIGNED(time_t) || INT_MIN <= tdelta)
		       && tdelta <= INT_MAX))
			跳转 out_of_range;
		_DIAGASSERT(__type_fit(整数, tdelta));
		idelta = (整数)tdelta;
		如果 (idelta == 0)
			idelta = (tdays < 0) ? -1 : 1;
		newy = y;
		如果 (increment_overflow(&newy, idelta))
			跳转 out_of_range;
		leapdays = leaps_thru_end_of(newy - 1) -
			leaps_thru_end_of(y - 1);
		tdays -= ((time_t) newy - y) * DAYSPERNYEAR;
		tdays -= leapdays;
		y = newy;
	}
	/*
	** Given the range, we can now fearlessly cast...
	*/
	idays = (整数) tdays;
	rem += offset - corr;
	当 (rem < 0) {
		rem += SECSPERDAY;
		--idays;
	}
	当 (rem >= SECSPERDAY) {
		rem -= SECSPERDAY;
		++idays;
	}
	当 (idays < 0) {
		如果 (increment_overflow(&y, -1))
			跳转 out_of_range;
		idays += year_lengths[isleap(y)];
	}
	当 (idays >= year_lengths[isleap(y)]) {
		idays -= year_lengths[isleap(y)];
		如果 (increment_overflow(&y, 1))
			跳转 out_of_range;
	}
	tmp->tm_year = y;
	如果 (increment_overflow(&tmp->tm_year, -TM_YEAR_BASE))
		跳转 out_of_range;
	tmp->tm_yday = idays;
	/*
	** The "extra" mods below avoid overflow problems.
	*/
	tmp->tm_wday = EPOCH_WDAY +
		((y - EPOCH_YEAR) % DAYSPERWEEK) *
		(DAYSPERNYEAR % DAYSPERWEEK) +
		leaps_thru_end_of(y - 1) -
		leaps_thru_end_of(EPOCH_YEAR - 1) +
		idays;
	tmp->tm_wday %= DAYSPERWEEK;
	如果 (tmp->tm_wday < 0)
		tmp->tm_wday += DAYSPERWEEK;
	tmp->tm_hour = (整数) (rem / SECSPERHOUR);
	rem %= SECSPERHOUR;
	tmp->tm_min = (整数) (rem / SECSPERMIN);
	/*
	** A positive leap second requires a special
	** representation. This uses "... ??:59:60" et seq.
	*/
	tmp->tm_sec = (整数) (rem % SECSPERMIN) + hit;
	ip = mon_lengths[isleap(y)];
	循环 (tmp->tm_mon = 0; idays >= ip[tmp->tm_mon]; ++(tmp->tm_mon))
		idays -= ip[tmp->tm_mon];
	tmp->tm_mday = (整数) (idays + 1);
	tmp->tm_isdst = 0;
#ifdef TM_GMTOFF
	tmp->TM_GMTOFF = offset;
#endif /* defined TM_GMTOFF */
	返回 tmp;
out_of_range:
	errno = EOVERFLOW;
	返回 NULL;
}

字符 *
ctime(常量 time_t *timep)
{
/*
** Section 4.12.3.2 of X3.159-1989 requires that
**	The ctime function converts the calendar time pointed to by timer
**	to local time in the form of a string. It is equivalent to
**		asctime(localtime(timer))
*/
	结构体 tm *tmp = localtime(timep);
	返回 tmp ? asctime(tmp) : NULL;
}

字符 *
ctime_r(常量 time_t *timep, 字符 *buf)
{
	结构体 tm mytm;
	结构体 tm *tmp = localtime_r(timep, &mytm);
	返回 tmp ? asctime_r(tmp, buf) : NULL;
}

字符 *
ctime_rz(常量 timezone_t sp, 常量 time_t * timep, 字符 *buf)
{
	结构体 tm	mytm, *rtm;

	rtm = localtime_rz(sp, timep, &mytm);
	如果 (rtm == NULL)
		返回 NULL;
	返回 asctime_r(rtm, buf);
}

/*
** Adapted from code provided by Robert Elz, who writes:
**	The "best" way to do mktime I think is based on an idea of Bob
**	Kridle's (so its said...) from a long time ago.
**	It does a binary search of the time_t space. Since time_t's are
**	just 32 bits, its a max of 32 iterations (even at 64 bits it
**	would still be very reasonable).
*/

#ifndef WRONG
#define WRONG	((time_t)-1)
#endif /* !defined WRONG */

/*
** Normalize logic courtesy Paul Eggert.
*/

静态 bool
increment_overflow(整数 *ip, 整数 j)
{
	整数 常量	i = *ip;

	/*
	** If i >= 0 there can only be overflow if i + j > INT_MAX
	** or if j > INT_MAX - i; given i >= 0, INT_MAX - i cannot overflow.
	** If i < 0 there can only be overflow if i + j < INT_MIN
	** or if j < INT_MIN - i; given i < 0, INT_MIN - i cannot overflow.
	*/
	如果 ((i >= 0) ? (j > INT_MAX - i) : (j < INT_MIN - i))
		返回 true;
	*ip += j;
	返回 false;
}

静态 bool
increment_overflow32(int_fast32_t *常量 lp, 整数 常量 m)
{
	int_fast32_t 常量 l = *lp;

	如果 ((l >= 0) ? (m > INT_FAST32_MAX - l) : (m < INT_FAST32_MIN - l))
		返回 true;
	*lp += m;
	返回 false;
}

静态 bool
increment_overflow_time(time_t *tp, int_fast32_t j)
{
	/*
	** This is like
	** 'if (! (TIME_T_MIN <= *tp + j && *tp + j <= TIME_T_MAX)) ...',
	** except that it does the right thing even if *tp + j would overflow.
	*/
	如果 (! (j < 0
	       ? (TYPE_SIGNED(time_t) ? TIME_T_MIN - j <= *tp : -1 - j < *tp)
	       : *tp <= TIME_T_MAX - j))
		返回 true;
	*tp += j;
	返回 false;
}

静态 bool
normalize_overflow(整数 *常量 tensptr, 整数 *常量 unitsptr, 常量 整数 base)
{
	整数	tensdelta;

	tensdelta = (*unitsptr >= 0) ?
		(*unitsptr / base) :
		(-1 - (-1 - *unitsptr) / base);
	*unitsptr -= tensdelta * base;
	返回 increment_overflow(tensptr, tensdelta);
}

静态 bool
normalize_overflow32(int_fast32_t *tensptr, 整数 *unitsptr, 整数 base)
{
	整数	tensdelta;

	tensdelta = (*unitsptr >= 0) ?
		(*unitsptr / base) :
		(-1 - (-1 - *unitsptr) / base);
	*unitsptr -= tensdelta * base;
	返回 increment_overflow32(tensptr, tensdelta);
}

静态 整数
tmcomp(常量 结构体 tm *常量 atmp,
       常量 结构体 tm *常量 btmp)
{
	整数	result;

	如果 (atmp->tm_year != btmp->tm_year)
		返回 atmp->tm_year < btmp->tm_year ? -1 : 1;
	如果 ((result = (atmp->tm_mon - btmp->tm_mon)) == 0 &&
		(result = (atmp->tm_mday - btmp->tm_mday)) == 0 &&
		(result = (atmp->tm_hour - btmp->tm_hour)) == 0 &&
		(result = (atmp->tm_min - btmp->tm_min)) == 0)
			result = atmp->tm_sec - btmp->tm_sec;
	返回 result;
}

静态 time_t
time2sub(结构体 tm *常量 tmp,
	 结构体 tm *(*funcp)(结构体 state 常量 *, time_t 常量 *,
			     int_fast32_t, 结构体 tm *),
	 结构体 state 常量 *sp,
 	 常量 int_fast32_t offset,
	 bool *okayp,
	 bool do_norm_secs)
{
	整数			dir;
	整数			i, j;
	整数			saved_seconds;
	int_fast32_t		li;
	time_t			lo;
	time_t			hi;
#ifdef NO_ERROR_IN_DST_GAP
	time_t			ilo;
#endif
	int_fast32_t		y;
	time_t			newt;
	time_t			t;
	结构体 tm		yourtm, mytm;

	*okayp = false;
	yourtm = *tmp;
#ifdef NO_ERROR_IN_DST_GAP
again:
#endif
	如果 (do_norm_secs) {
		如果 (normalize_overflow(&yourtm.tm_min, &yourtm.tm_sec,
		    SECSPERMIN))
			跳转 out_of_range;
	}
	如果 (normalize_overflow(&yourtm.tm_hour, &yourtm.tm_min, MINSPERHOUR))
		跳转 out_of_range;
	如果 (normalize_overflow(&yourtm.tm_mday, &yourtm.tm_hour, HOURSPERDAY))
		跳转 out_of_range;
	y = yourtm.tm_year;
	如果 (normalize_overflow32(&y, &yourtm.tm_mon, MONSPERYEAR))
		跳转 out_of_range;
	/*
	** Turn y into an actual year number for now.
	** It is converted back to an offset from TM_YEAR_BASE later.
	*/
	如果 (increment_overflow32(&y, TM_YEAR_BASE))
		跳转 out_of_range;
	当 (yourtm.tm_mday <= 0) {
		如果 (increment_overflow32(&y, -1))
			跳转 out_of_range;
		li = y + (1 < yourtm.tm_mon);
		yourtm.tm_mday += year_lengths[isleap(li)];
	}
	当 (yourtm.tm_mday > DAYSPERLYEAR) {
		li = y + (1 < yourtm.tm_mon);
		yourtm.tm_mday -= year_lengths[isleap(li)];
		如果 (increment_overflow32(&y, 1))
			跳转 out_of_range;
	}
	循环 ( ; ; ) {
		i = mon_lengths[isleap(y)][yourtm.tm_mon];
		如果 (yourtm.tm_mday <= i)
			中断;
		yourtm.tm_mday -= i;
		如果 (++yourtm.tm_mon >= MONSPERYEAR) {
			yourtm.tm_mon = 0;
			如果 (increment_overflow32(&y, 1))
				跳转 out_of_range;
		}
	}
	如果 (increment_overflow32(&y, -TM_YEAR_BASE))
		跳转 out_of_range;
	如果 (! (INT_MIN <= y && y <= INT_MAX))
		跳转 out_of_range;
	yourtm.tm_year = (整数)y;
	如果 (yourtm.tm_sec >= 0 && yourtm.tm_sec < SECSPERMIN)
		saved_seconds = 0;
	否则 如果 (y + TM_YEAR_BASE < EPOCH_YEAR) {
		/*
		** We can't set tm_sec to 0, because that might push the
		** time below the minimum representable time.
		** Set tm_sec to 59 instead.
		** This assumes that the minimum representable time is
		** not in the same minute that a leap second was deleted from,
		** which is a safer assumption than using 58 would be.
		*/
		如果 (increment_overflow(&yourtm.tm_sec, 1 - SECSPERMIN))
			跳转 out_of_range;
		saved_seconds = yourtm.tm_sec;
		yourtm.tm_sec = SECSPERMIN - 1;
	} 否则 {
		saved_seconds = yourtm.tm_sec;
		yourtm.tm_sec = 0;
	}
	/*
	** Do a binary search (this works whatever time_t's type is).
	*/
	lo = TIME_T_MIN;
	hi = TIME_T_MAX;
#ifdef NO_ERROR_IN_DST_GAP
	ilo = lo;
#endif
	循环 ( ; ; ) {
		t = lo / 2 + hi / 2;
		如果 (t < lo)
			t = lo;
		否则 如果 (t > hi)
			t = hi;
		如果 (! funcp(sp, &t, offset, &mytm)) {
			/*
			** Assume that t is too extreme to be represented in
			** a struct tm; arrange things so that it is less
			** extreme on the next pass.
			*/
			dir = (t > 0) ? 1 : -1;
		} 否则	dir = tmcomp(&mytm, &yourtm);
		如果 (dir != 0) {
			如果 (t == lo) {
				如果 (t == TIME_T_MAX)
					跳转 out_of_range;
				++t;
				++lo;
			} 否则 如果 (t == hi) {
				如果 (t == TIME_T_MIN)
					跳转 out_of_range;
				--t;
				--hi;
			}
#ifdef NO_ERROR_IN_DST_GAP
			如果 (ilo != lo && lo - 1 == hi && yourtm.tm_isdst < 0 &&
			    do_norm_secs) {
				循环 (i = sp->typecnt - 1; i >= 0; --i) {
					循环 (j = sp->typecnt - 1; j >= 0; --j) {
						time_t off;
						如果 (sp->ttis[j].tt_isdst ==
						    sp->ttis[i].tt_isdst)
							继续;
						off = sp->ttis[j].tt_utoff -
						    sp->ttis[i].tt_utoff;
						yourtm.tm_sec += off < 0 ?
						    -off : off;
						跳转 again;
					}
				}
			}
#endif
			如果 (lo > hi)
				跳转 invalid;
			如果 (dir > 0)
				hi = t;
			否则	lo = t;
			继续;
		}
#if defined TM_GMTOFF && ! UNINIT_TRAP
		如果 (mytm.TM_GMTOFF != yourtm.TM_GMTOFF
		    && (yourtm.TM_GMTOFF < 0
			? (-SECSPERDAY <= yourtm.TM_GMTOFF
			   && (mytm.TM_GMTOFF <=
			       (/*CONSTCOND*/SMALLEST (INT_FAST32_MAX, LONG_MAX)
				+ yourtm.TM_GMTOFF)))
			: (yourtm.TM_GMTOFF <= SECSPERDAY
			   && ((/*CONSTCOND*/BIGGEST (INT_FAST32_MIN, LONG_MIN)
				+ yourtm.TM_GMTOFF)
			       <= mytm.TM_GMTOFF)))) {
		  /* MYTM matches YOURTM except with the wrong UT offset.
		     YOURTM.TM_GMTOFF is plausible, so try it instead.
		     It's OK if YOURTM.TM_GMTOFF contains uninitialized data,
		     since the guess gets checked.  */
		  time_t altt = t;
		  int_fast32_t diff = (int_fast32_t)
		      (mytm.TM_GMTOFF - yourtm.TM_GMTOFF);
		  如果 (!increment_overflow_time(&altt, diff)) {
		    结构体 tm alttm;
		    如果 (! funcp(sp, &altt, offset, &alttm)
			&& alttm.tm_isdst == mytm.tm_isdst
			&& alttm.TM_GMTOFF == yourtm.TM_GMTOFF
			&& tmcomp(&alttm, &yourtm)) {
		      t = altt;
		      mytm = alttm;
		    }
		  }
		}
#endif
		如果 (yourtm.tm_isdst < 0 || mytm.tm_isdst == yourtm.tm_isdst)
			中断;
		/*
		** Right time, wrong type.
		** Hunt for right time, right type.
		** It's okay to guess wrong since the guess
		** gets checked.
		*/
		如果 (sp == NULL)
			跳转 invalid;
		循环 (i = sp->typecnt - 1; i >= 0; --i) {
			如果 (sp->ttis[i].tt_isdst != yourtm.tm_isdst)
				继续;
			循环 (j = sp->typecnt - 1; j >= 0; --j) {
				如果 (sp->ttis[j].tt_isdst == yourtm.tm_isdst)
					继续;
				newt = (time_t)(t + sp->ttis[j].tt_utoff -
				    sp->ttis[i].tt_utoff);
				如果 (! funcp(sp, &newt, offset, &mytm))
					继续;
				如果 (tmcomp(&mytm, &yourtm) != 0)
					继续;
				如果 (mytm.tm_isdst != yourtm.tm_isdst)
					继续;
				/*
				** We have a match.
				*/
				t = newt;
				跳转 label;
			}
		}
		跳转 invalid;
	}
label:
	newt = t + saved_seconds;
	如果 ((newt < t) != (saved_seconds < 0))
		跳转 out_of_range;
	t = newt;
	如果 (funcp(sp, &t, offset, tmp)) {
		*okayp = true;
		返回 t;
	}
out_of_range:
	errno = EOVERFLOW;
	返回 WRONG;
invalid:
	errno = EINVAL;
	返回 WRONG;
}

静态 time_t
time2(结构体 tm * 常量	tmp,
      结构体 tm *(*funcp)(结构体 state 常量 *, time_t 常量 *,
			  int_fast32_t, 结构体 tm *),
      结构体 state 常量 *sp,
      常量 int_fast32_t offset,
      bool *okayp)
{
	time_t	t;

	/*
	** First try without normalization of seconds
	** (in case tm_sec contains a value associated with a leap second).
	** If that fails, try with normalization of seconds.
	*/
	t = time2sub(tmp, funcp, sp, offset, okayp, false);
	返回 *okayp ? t : time2sub(tmp, funcp, sp, offset, okayp, true);
}

静态 time_t
time1(结构体 tm *常量 tmp,
      结构体 tm *(*funcp) (结构体 state 常量 *, time_t 常量 *,
			   int_fast32_t, 结构体 tm *),
      结构体 state 常量 *sp,
      常量 int_fast32_t offset)
{
	time_t			t;
	整数			samei, otheri;
	整数			sameind, otherind;
	整数			i;
	整数			nseen;
	整数			save_errno;
	字符				seen[TZ_MAX_TYPES];
	无符号 字符			types[TZ_MAX_TYPES];
	bool				okay;

	如果 (tmp == NULL) {
		errno = EINVAL;
		返回 WRONG;
	}
	如果 (tmp->tm_isdst > 1)
		tmp->tm_isdst = 1;
	save_errno = errno;
	t = time2(tmp, funcp, sp, offset, &okay);
	如果 (okay) {
		errno = save_errno;
		返回 t;
	}
	如果 (tmp->tm_isdst < 0)
#ifdef PCTS
		/*
		** POSIX Conformance Test Suite code courtesy Grant Sullivan.
		*/
		tmp->tm_isdst = 0;	/* reset to std and try again */
#else
		返回 t;
#endif /* !defined PCTS */
	/*
	** We're supposed to assume that somebody took a time of one type
	** and did some math on it that yielded a "struct tm" that's bad.
	** We try to divine the type they started from and adjust to the
	** type they need.
	*/
	如果 (sp == NULL) {
		errno = EINVAL;
		返回 WRONG;
	}
	循环 (i = 0; i < sp->typecnt; ++i)
		seen[i] = false;
	nseen = 0;
	循环 (i = sp->timecnt - 1; i >= 0; --i)
		如果 (!seen[sp->types[i]]) {
			seen[sp->types[i]] = true;
			types[nseen++] = sp->types[i];
		}
	循环 (sameind = 0; sameind < nseen; ++sameind) {
		samei = types[sameind];
		如果 (sp->ttis[samei].tt_isdst != tmp->tm_isdst)
			继续;
		循环 (otherind = 0; otherind < nseen; ++otherind) {
			otheri = types[otherind];
			如果 (sp->ttis[otheri].tt_isdst == tmp->tm_isdst)
				继续;
			tmp->tm_sec += (整数)(sp->ttis[otheri].tt_utoff -
					sp->ttis[samei].tt_utoff);
			tmp->tm_isdst = !tmp->tm_isdst;
			t = time2(tmp, funcp, sp, offset, &okay);
			如果 (okay) {
				errno = save_errno;
				返回 t;
			}
			tmp->tm_sec -= (整数)(sp->ttis[otheri].tt_utoff -
					sp->ttis[samei].tt_utoff);
			tmp->tm_isdst = !tmp->tm_isdst;
		}
	}
	errno = EOVERFLOW;
	返回 WRONG;
}

静态 time_t
mktime_tzname(timezone_t sp, 结构体 tm *tmp, bool setname)
{
	如果 (sp)
		返回 time1(tmp, localsub, sp, setname);
	否则 {
		gmtcheck();
		返回 time1(tmp, gmtsub, gmtptr, 0);
	}
}

#if NETBSD_INSPIRED

time_t
mktime_z(timezone_t sp, 结构体 tm *常量 tmp)
{
	返回 mktime_tzname(sp, tmp, false);
}

#endif

time_t
mktime(结构体 tm *tmp)
{
	time_t t;

	rwlock_wrlock(&__lcl_lock);
	tzset_unlocked();
	t = mktime_tzname(__lclptr, tmp, true);
	rwlock_unlock(&__lcl_lock);
	返回 t;
}

#ifdef STD_INSPIRED

time_t
timelocal_z(常量 timezone_t sp, 结构体 tm *常量 tmp)
{
	如果 (tmp != NULL)
		tmp->tm_isdst = -1;	/* in case it wasn't initialized */
	返回 mktime_z(sp, tmp);
}

time_t
timelocal(结构体 tm *tmp)
{
	如果 (tmp != NULL)
		tmp->tm_isdst = -1;	/* in case it wasn't initialized */
	返回 mktime(tmp);
}

time_t
timegm(结构体 tm *tmp)
{

	返回 timeoff(tmp, 0);
}

time_t
timeoff(结构体 tm *tmp, 长整型 offset)
{
	如果 (tmp)
		tmp->tm_isdst = 0;
	gmtcheck();
	返回 time1(tmp, gmtsub, gmtptr, (int_fast32_t)offset);
}

#endif /* defined STD_INSPIRED */

/*
** XXX--is the below the right way to conditionalize??
*/

#ifdef STD_INSPIRED

/*
** IEEE Std 1003.1 (POSIX) says that 536457599
** shall correspond to "Wed Dec 31 23:59:59 UTC 1986", which
** is not the case if we are accounting for leap seconds.
** So, we provide the following conversion routines for use
** when exchanging timestamps with POSIX conforming systems.
*/

静态 int_fast64_t
leapcorr(常量 timezone_t sp, time_t t)
{
	结构体 lsinfo 常量 * lp;
	整数		i;

	i = sp->leapcnt;
	当 (--i >= 0) {
		lp = &sp->lsis[i];
		如果 (t >= lp->ls_trans)
			返回 lp->ls_corr;
	}
	返回 0;
}

NETBSD_INSPIRED_EXTERN time_t
time2posix_z(timezone_t sp, time_t t)
{
	返回 (time_t)(t - leapcorr(sp, t));
}

time_t
time2posix(time_t t)
{
	rwlock_wrlock(&__lcl_lock);
	如果 (!lcl_is_set)
		tzset_unlocked();
	如果 (__lclptr)
		t = (time_t)(t - leapcorr(__lclptr, t));
	rwlock_unlock(&__lcl_lock);
	返回 t;
}

NETBSD_INSPIRED_EXTERN time_t
posix2time_z(timezone_t sp, time_t t)
{
	time_t	x;
	time_t	y;

	/*
	** For a positive leap second hit, the result
	** is not unique. For a negative leap second
	** hit, the corresponding time doesn't exist,
	** so we return an adjacent second.
	*/
	x = (time_t)(t + leapcorr(sp, t));
	y = (time_t)(x - leapcorr(sp, x));
	如果 (y < t) {
		做 {
			x++;
			y = (time_t)(x - leapcorr(sp, x));
		} 当 (y < t);
		x -= y != t;
	} 否则 如果 (y > t) {
		做 {
			--x;
			y = (time_t)(x - leapcorr(sp, x));
		} 当 (y > t);
		x += y != t;
	}
	返回 x;
}

time_t
posix2time(time_t t)
{
	rwlock_wrlock(&__lcl_lock);
	如果 (!lcl_is_set)
		tzset_unlocked();
	如果 (__lclptr)
		t = posix2time_z(__lclptr, t);
	rwlock_unlock(&__lcl_lock);
	返回 t;
}

#endif /* defined STD_INSPIRED */
