/* exec.cc: exec system call support.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include <process.h>
#include "cygerrno.h"
#include "path.h"
#include "environ.h"
#include "sync.h"
#include "fhandler.h"
#include "dtable.h"
#include "pinfo.h"
#include "cygheap.h"
#include "winf.h"

外部 "C" 整数
execl (常量 字符 *path, 常量 字符 *arg0, ...)
{
  整数 i;
  va_list args;
  常量 字符 *argv[1024];

  va_start (args, arg0);
  argv[0] = arg0;
  i = 1;
  做
      argv[i] = va_arg (args, 常量 字符 *);
  当 (argv[i++] != NULL);
  va_end (args);
  返回 spawnve (_P_OVERLAY, path, (字符 * 常量  *) argv, environ);
}

外部 "C" 整数
execle (常量 字符 *path, 常量 字符 *arg0, ...)
{
  整数 i;
  va_list args;
  常量 字符 *argv[1024];
  常量 字符 * 常量 *envp;

  va_start (args, arg0);
  argv[0] = arg0;
  i = 1;
  做
      argv[i] = va_arg (args, 常量 字符 *);
  当 (argv[i++] != NULL);
  envp = va_arg (args, 常量 字符 * 常量 *);
  va_end (args);
  返回 spawnve (_P_OVERLAY, path, (字符 * 常量  *) argv, envp);
}

外部 "C" 整数
execlp (常量 字符 *file, 常量 字符 *arg0, ...)
{
  整数 i;
  va_list args;
  常量 字符 *argv[1024];
  path_conv buf;

  va_start (args, arg0);
  argv[0] = arg0;
  i = 1;
  做
      argv[i] = va_arg (args, 常量 字符 *);
  当 (argv[i++] != NULL);
  va_end (args);
  返回 spawnve (_P_OVERLAY | _P_PATH_TYPE_EXEC,
		  find_exec (file, buf, "PATH", FE_NNF) ?: "",
		  (字符 * 常量  *) argv, environ);
}

外部 "C" 整数
execv (常量 字符 *path, 字符 * 常量 *argv)
{
  返回 spawnve (_P_OVERLAY, path, argv, environ);
}

外部 "C" 整数
execve (常量 字符 *path, 字符 *常量 argv[], 字符 *常量 envp[])
{
  返回 spawnve (_P_OVERLAY, path, argv, envp);
}

外部 "C" 整数
execvp (常量 字符 *file, 字符 * 常量 *argv)
{
  path_conv buf;

  返回 spawnve (_P_OVERLAY | _P_PATH_TYPE_EXEC,
		  find_exec (file, buf, "PATH", FE_NNF) ?: "",
		  argv, environ);
}

外部 "C" 整数
execvpe (常量 字符 *file, 字符 * 常量 *argv, 字符 *常量 *envp)
{
  path_conv buf;

  返回 spawnve (_P_OVERLAY | _P_PATH_TYPE_EXEC,
		  find_exec (file, buf, "PATH", FE_NNF) ?: "",
		  argv, envp);
}

外部 "C" 整数
fexecve (整数 fd, 字符 * 常量 *argv, 字符 *常量 *envp)
{
  cygheap_fdget cfd (fd);
  如果 (cfd < 0)
    {
      syscall_printf ("-1 = fexecve (%d, %p, %p)", fd, argv, envp);
      返回 -1;
    }

  返回 spawnve (_P_OVERLAY, cfd->pc.get_win32 (), argv, envp);
}

外部 "C" pid_t
sexecve_is_bad ()
{
  set_errno (ENOSYS);
  返回 0;
}

EXPORT_ALIAS (execve, _execve)	/* For newlib */
