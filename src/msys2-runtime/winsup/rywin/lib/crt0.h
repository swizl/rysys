/* crt0.h: header file for crt0.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifdef __cplusplus
外部 "C" {
#endif

#include "winlean.h"
结构体 per_process;
类型定义 整数 (*MainFunc) (整数 argc, 字符 *argv[], 字符 **env);
#ifdef __日月系统__
整数 _msys_crt0_common (MainFunc, 结构体 per_process *);
#else
整数 _cygwin_crt0_common (MainFunc, 结构体 per_process *);
#endif
PVOID dll_dllcrt0 (HMODULE, 结构体 per_process *);

#ifdef __cplusplus
}
#endif
