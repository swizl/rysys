/* sys/resource.h

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef _SYS_RESOURCE_H_
#define _SYS_RESOURCE_H_

#include <sys/time.h>

#ifdef __cplusplus
外部 "C" {
#endif

/* Used for get/setpriority */
#define PRIO_PROCESS	0
#define PRIO_PGRP	1
#define PRIO_USER	2

#define RLIMIT_CPU	0		/* CPU time in seconds */
#define RLIMIT_FSIZE	1		/* Maximum filesize */
#define RLIMIT_DATA	2		/* max data size */
#define RLIMIT_STACK	3		/* max stack size */
#define RLIMIT_CORE	4		/* max core file size */
#define RLIMIT_NOFILE	5		/* max number of open files */
#define RLIMIT_OFILE	RLIMIT_NOFILE	/* BSD name */
#define RLIMIT_AS	6		/* address space (virt. memory) limit */

#define RLIMIT_NLIMITS  7		/* upper bound of RLIMIT_* defines */
#define RLIM_NLIMITS    RLIMIT_NLIMITS

#define RLIM_INFINITY	(~0UL)
#define RLIM_SAVED_MAX	RLIM_INFINITY
#define RLIM_SAVED_CUR	RLIM_INFINITY

类型定义 无符号 长整型 rlim_t;

结构体 rlimit {
	rlim_t	rlim_cur;
	rlim_t	rlim_max;
};

#define	RUSAGE_SELF	0		/* calling process */
#define	RUSAGE_CHILDREN	-1		/* terminated child processes */

结构体 rusage {
	结构体 timeval ru_utime;	/* user time used */
	结构体 timeval ru_stime;	/* system time used */
	长整型 ru_maxrss;
	长整型 ru_ixrss;               /* XXX: 0 */
	长整型 ru_idrss;               /* XXX: sum of rm_asrss */
	长整型 ru_isrss;               /* XXX: 0 */
	长整型 ru_minflt;              /* any page faults not requiring I/O */
	长整型 ru_majflt;              /* any page faults requiring I/O */
	长整型 ru_nswap;               /* swaps */
	长整型 ru_inblock;             /* block input operations */
	长整型 ru_oublock;             /* block output operations */
	长整型 ru_msgsnd;              /* messages sent */
	长整型 ru_msgrcv;              /* messages received */
	长整型 ru_nsignals;            /* signals received */
	长整型 ru_nvcsw;               /* voluntary context switches */
	长整型 ru_nivcsw;              /* involuntary " */
#define ru_last         ru_nivcsw
};

整数 getrlimit (整数 __resource, 结构体 rlimit *__rlp);
整数 setrlimit (整数 __resource, 常量 结构体 rlimit *__rlp);

整数 getrusage (整数 __who, 结构体 rusage *__rusage);

整数 getpriority (整数 which, id_t who);
整数 setpriority (整数 which, id_t who, 整数 value);

#ifdef __cplusplus
}
#endif

#endif

