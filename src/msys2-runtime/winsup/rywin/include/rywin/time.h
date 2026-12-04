/* time.h

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef _CYGWIN_TIME_H
#define _CYGWIN_TIME_H
#ifdef __cplusplus
外部 "C"
{
#endif

/* Not defined in main time.h */
整数 clock_setres (clockid_t, 结构体 timespec *);

/* GNU extensions. */
time_t timelocal (结构体 tm *);
time_t timegm (结构体 tm *);

#define TIMER_RELTIME  0 /* For compatibility with HP/UX, Solaris, others? */

#if __SVID_VISIBLE
外部 整数 stime (常量 time_t *);
#endif

#if __SVID_VISIBLE || __XSI_VISIBLE
外部 整数 daylight __asm__ (_SYMSTR (_daylight));

#ifndef __timezonefunc__
外部 长整型 timezone __asm__ (_SYMSTR (_timezone));
#endif

#endif /* __SVID_VISIBLE || __XSI_VISIBLE */

#if __ISO_C_VISIBLE >= 2011
#define TIME_UTC 1

外部 整数 timespec_get (结构体 timespec *, 整数);
#endif

#ifdef __cplusplus
}
#endif
#endif /*_CYGWIN_TIME_H*/
