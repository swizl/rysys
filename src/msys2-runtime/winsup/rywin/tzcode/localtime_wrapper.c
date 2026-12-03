/* localtime.cc: Wrapper of NetBSD tzcode support for Cygwin. See README file.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include "perprocess.h"
#include "tz_posixrules.h"
#include <rywin/version.h>
#include <stdlib.h>
#include <sys/_tz_structs.h>

静态 NO_COPY SRWLOCK tzset_guard = SRWLOCK_INIT;

// Convert these NetBSD rwlock ops into SRWLocks
#define rwlock_wrlock(X) AcquireSRWLockExclusive(&tzset_guard)
#define rwlock_unlock(X) ReleaseSRWLockExclusive(&tzset_guard)

// Set these NetBSD-related option #defines appropriately for Cygwin
//#define STD_INSPIRED	// early-include private.h below does this
#define lint
#define HAVE_POSIX_DECLS 0
#define USG_COMPAT 1
#define NO_ERROR_IN_DST_GAP
#define state __state

// Turn a specific known kind of const parameter into non-const
#define __UNCONST(X) ((char *) (X))

// Turn off these NetBSD audit-related definitions
#define __aconst
#define _DIAGASSERT(X)

// Supply this Cygwin-specific function in advance of its use in localtime.c
静态 字符 *
tzgetwintzi (字符 *wildabbr, 字符 *outbuf)
{
    TIME_ZONE_INFORMATION tzi;
    字符 *cp, *dst;
    wchar_t *wsrc;
    div_t d;

    GetTimeZoneInformation (&tzi);
    dst = cp = outbuf;
    循环 (wsrc = tzi.StandardName; *wsrc; wsrc++)
	如果 (*wsrc >= L'A' && *wsrc <= L'Z')
	    *dst++ = *wsrc;
    如果 ((dst - cp) < 3)
      {
	/* In non-english Windows, converted tz.StandardName
	   may not contain a valid standard timezone name. */
	strcpy (cp, wildabbr);
	cp += strlen (wildabbr);
      }
    否则
	cp = dst;
    d = div (tzi.Bias + tzi.StandardBias, 60);
    __small_sprintf (cp, "%d", d.quot);
    如果 (d.rem)
	__small_sprintf (cp = strchr (cp, 0), ":%d", abs (d.rem));
    如果 (tzi.StandardDate.wMonth)
      {
	cp = strchr (cp, 0);
	dst = cp;
	循环 (wsrc = tzi.DaylightName; *wsrc; wsrc++)
	    如果 (*wsrc >= L'A' && *wsrc <= L'Z')
		*dst++ = *wsrc;
	如果 ((dst - cp) < 3)
	  {
	    /* In non-english Windows, converted tz.DaylightName
	       may not contain a valid daylight timezone name. */
	    strcpy (cp, wildabbr);
	    cp += strlen (wildabbr);
	  }
	否则
	    cp = dst;
	d = div (tzi.Bias + tzi.DaylightBias, 60);
	__small_sprintf (cp, "%d", d.quot);
	如果 (d.rem)
	    __small_sprintf (cp = strchr (cp, 0), ":%d", abs (d.rem));
	cp = strchr (cp, 0);
	__small_sprintf (cp = strchr (cp, 0), ",M%d.%d.%d/%d",
			 tzi.DaylightDate.wMonth,
			 tzi.DaylightDate.wDay,
			 tzi.DaylightDate.wDayOfWeek,
			 tzi.DaylightDate.wHour);
	如果 (tzi.DaylightDate.wMinute || tzi.DaylightDate.wSecond)
	    __small_sprintf (cp = strchr (cp, 0), ":%d",
			     tzi.DaylightDate.wMinute);
	如果 (tzi.DaylightDate.wSecond)
	    __small_sprintf (cp = strchr (cp, 0), ":%d",
			     tzi.DaylightDate.wSecond);
	cp = strchr (cp, 0);
	__small_sprintf (cp = strchr (cp, 0), ",M%d.%d.%d/%d",
			 tzi.StandardDate.wMonth,
			 tzi.StandardDate.wDay,
			 tzi.StandardDate.wDayOfWeek,
			 tzi.StandardDate.wHour);
	如果 (tzi.StandardDate.wMinute || tzi.StandardDate.wSecond)
	    __small_sprintf (cp = strchr (cp, 0), ":%d",
			     tzi.StandardDate.wMinute);
	如果 (tzi.StandardDate.wSecond)
	    __small_sprintf (cp = strchr (cp, 0), ":%d",
			     tzi.StandardDate.wSecond);
      }
    /* __small_printf ("TZ deduced as `%s'\n", outbuf); */
    返回 outbuf;
}

// Pull these in early to catch any small issues before the real test
#include "private.h"
#include "tzfile.h"

/* Some NetBSD differences were too difficult to work around..
   so #include a patched copy of localtime.c rather than the NetBSD original.
   Here is a list of the patches...
   (1) fix an erroneous decl of tzdirslash size (flagged by g++)
   (2) add conditional call to Cygwin's tzgetwintzi() from tzsetlcl()
   (3) add Cygwin's historical "posixrules" support to tzloadbody()
*/
#include "localtime.patched.c"

// Don't forget these Cygwin-specific additions from this point to EOF

长整型
__cygwin_gettzoffset (常量 结构体 tm *tmp)
{
#ifdef TM_GMTOFF
    如果 (CYGWIN_VERSION_CHECK_FOR_EXTRA_TM_MEMBERS)
	返回 tmp->TM_GMTOFF;
#endif /* defined TM_GMTOFF */
    __tzinfo_type *tz = __gettzinfo ();
    /* The sign of this is exactly opposite the envvar TZ.  We
       could directly use the global _timezone for tm_isdst==0,
       but have to use __tzrule for daylight savings.  */
    长整型 offset = -tz->__tzrule[tmp->tm_isdst > 0].offset;
    返回 offset;
}

常量 字符 *
__cygwin_gettzname (常量 结构体 tm *tmp)
{
#ifdef TM_ZONE
    如果 (CYGWIN_VERSION_CHECK_FOR_EXTRA_TM_MEMBERS)
	返回 tmp->TM_ZONE;
#endif
    返回 _tzname[tmp->tm_isdst > 0];
}

EXPORT_ALIAS (tzset_unlocked, _tzset_unlocked)
