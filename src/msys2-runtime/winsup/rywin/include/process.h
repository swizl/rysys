/* cygwin/process.h.  Define spawn family of functions as provided by Cygwin.
   The original file of this name is a MS/DOS invention.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef __PROCESS_H_
#define __PROCESS_H_

#ifdef __cplusplus
外部 "C" {
#endif

/* For the exec functions, include unistd.h. */

整数 spawnl(整数 mode, 常量 字符 *path, 常量 字符 *argv0, ...);
整数 spawnle(整数 mode, 常量 字符 *path, 常量 字符 *argv0, ... /*, char * const *envp */);
整数 spawnlp(整数 mode, 常量 字符 *path, 常量 字符 *argv0, ...);
整数 spawnlpe(整数 mode, 常量 字符 *path, 常量 字符 *argv0, ... /*, char * const *envp */);

整数 spawnv(整数 mode, 常量 字符 *path, 常量 字符 * 常量 *argv);
整数 spawnve(整数 mode, 常量 字符 *path, 常量 字符 * 常量 *argv, 常量 字符 * 常量 *envp);
整数 spawnvp(整数 mode, 常量 字符 *path, 常量 字符 * 常量 *argv);
整数 spawnvpe(整数 mode, 常量 字符 *path, 常量 字符 * 常量 *argv, 常量 字符 * 常量 *envp);

整数 cwait(整数 *, 整数, 整数);

#define _P_WAIT		1
#define _P_NOWAIT	2
#define _P_OVERLAY	3
#define _P_NOWAITO	4
#define _P_DETACH	5

#define WAIT_CHILD 1

#ifdef __cplusplus
}
#endif

#endif
