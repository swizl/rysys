/* lastlog.h

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef _LASTLOG_H
#define _LASTLOG_H

#include <utmp.h>

结构体 lastlog {
	长整型 ll_time;
	字符 ll_line[UT_LINESIZE];
	字符 ll_host[UT_HOSTSIZE];
};

#endif
