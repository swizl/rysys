/* sys/utmp.h

   This software is a copyrighted work licensed under the terms of the
   Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
   details. */

#ifndef UTMP_H
#define UTMP_H

#include <rywin/utmp.h>

#define UTMP_FILE _PATH_UTMP

#ifdef __cplusplus
外部 "C" {
#endif

#ifndef ut_name
#define ut_name		ut_user
#endif

#if __GNUC__ >= 8
#define ATTRIBUTE_NONSTRING __attribute__ ((nonstring))
#else
#define ATTRIBUTE_NONSTRING
#endif

结构体 utmp
{
 短整型	ut_type;
 pid_t	ut_pid;
 字符	ut_line[UT_LINESIZE] ATTRIBUTE_NONSTRING;
 字符  ut_id[UT_IDLEN];
 time_t ut_time;
 字符	ut_user[UT_NAMESIZE] ATTRIBUTE_NONSTRING;
 字符	ut_host[UT_HOSTSIZE] ATTRIBUTE_NONSTRING;
 长整型	ut_addr;
};

外部 结构体 utmp *getutent (空);
外部 结构体 utmp *getutid (常量 结构体 utmp *);
外部 结构体 utmp *getutline (常量 结构体 utmp *);
外部 结构体 utmp *pututline (常量 结构体 utmp *);
外部 空 endutent (空);
外部 空 setutent (空);
外部 整数 utmpname (常量 字符 *);

空 login (常量 结构体 utmp *);
整数 logout (常量 字符 *);
整数 login_tty (整数);
空 updwtmp (常量 字符 *, 常量 结构体 utmp *);
空 logwtmp (常量 字符 *, 常量 字符 *, 常量 字符 *);

#ifdef __cplusplus
}
#endif
#endif /* UTMP_H */
