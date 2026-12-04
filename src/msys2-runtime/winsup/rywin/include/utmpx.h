/* utmpx.h

   This software is a copyrighted work licensed under the terms of the
   Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
   details. */

#ifndef UTMPX_H
#define UTMPX_H

#include <rywin/utmp.h>
#include <sys/time.h>

#define _PATH_UTMPX _PATH_UTMP
#define UTMPX_FILE _PATH_UTMP

#ifdef __cplusplus
外部 "C" {
#endif

/* Must be kept in sync with struct utmp as defined in sys/utmp.h! */
结构体 utmpx
{
 短整型	ut_type;
 pid_t	ut_pid;
 字符	ut_line[UT_LINESIZE];
 字符   ut_id[UT_IDLEN];
 time_t ut_time;
 字符	ut_user[UT_NAMESIZE];
 字符	ut_host[UT_HOSTSIZE];
 长整型	ut_addr;
 结构体 timeval ut_tv;
};

#ifndef ut_name
#define ut_name		ut_user
#endif

#ifndef ut_xtime
#define ut_xtime	ut_tv.tv_sec
#endif

外部 空 endutxent (空);
外部 结构体 utmpx *getutxent (空);
外部 结构体 utmpx *getutxid (常量 结构体 utmpx *id);
外部 结构体 utmpx *getutxline (常量 结构体 utmpx *line);
外部 结构体 utmpx *pututxline (常量 结构体 utmpx *utmpx);
外部 空 setutxent (空);
外部 整数 utmpxname (常量 字符 *file);
外部 空 updwtmpx (常量 字符 *file, 常量 结构体 utmpx *utmpx);

#ifdef __cplusplus
}
#endif
#endif /* UTMPX_H */
