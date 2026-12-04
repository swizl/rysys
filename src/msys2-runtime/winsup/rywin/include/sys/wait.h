/* sys/wait.h

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef _SYS_WAIT_H
#define _SYS_WAIT_H

#include <sys/types.h>
#include <sys/resource.h>
#include <rywin/wait.h>

#ifdef __cplusplus
外部 "C" {
#endif

pid_t wait (整数 *__status);
pid_t waitpid (pid_t __pid, 整数 *__status, 整数 __options);
pid_t wait3 (整数 *__status, 整数 __options, 结构体 rusage *__rusage);
pid_t wait4 (pid_t __pid, 整数 *__status, 整数 __options, 结构体 rusage *__rusage);

#ifdef _LIBC
pid_t _wait (整数 *);
#endif

#ifdef __cplusplus
}
#endif

#endif /* _SYS_WAIT_H */
