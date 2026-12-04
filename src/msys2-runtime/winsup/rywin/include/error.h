/* error.h: GNU error reporting functions

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef _ERROR_H
#define _ERROR_H

#ifdef __cplusplus
外部 "C"
{
#endif

空 error (整数, 整数, 常量 字符 *, ...);
空 error_at_line (整数, 整数, 常量 字符 *, 无符号 整数, 常量 字符 *, ...);

#ifdef  __日月内部__
外部 无符号 整数 error_message_count;
外部 整数 error_one_per_line;
外部 空 (*error_print_progname) (空);
#else
外部 __declspec(dllimport) 无符号 整数 error_message_count;
外部 __declspec(dllimport) 整数 error_one_per_line;
外部 __declspec(dllimport) 空 (*error_print_progname) (空);
#endif

#ifdef __cplusplus
}
#endif

#endif /* _ERROR_H */
