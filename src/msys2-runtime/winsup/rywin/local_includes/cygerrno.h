/* cygerrno.h: main Cygwin header file.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef _CYGERRNO_H
#define _CYGERRNO_H
#include <errno.h>

空 seterrno_from_win_error (常量 字符 *file, 整数 line, DWORD code);
空 seterrno_from_nt_status (常量 字符 *file, 整数 line, NTSTATUS status);
整数 geterrno_from_win_error (DWORD code = GetLastError (), 整数 deferrno = 13 /*EACCESS*/);
整数 geterrno_from_nt_status (NTSTATUS status, 整数 deferrno = 13 /*EACCESS*/);

内联 空 属性 ((always_inline))
seterrno (常量 字符 *file, 整数 line)
{
  seterrno_from_win_error (file, line, GetLastError ());
}

#define __seterrno() seterrno (__FILE__, __LINE__)
#define __seterrno_from_win_error(val) seterrno_from_win_error (__FILE__, __LINE__, val)
#define __seterrno_from_nt_status(status) seterrno_from_nt_status (__FILE__, __LINE__, status)

外部 内联 整数
__set_errno (常量 字符 *fn, 整数 ln, 整数 val)
{
  debug_printf ("%s:%d setting errno %d", fn, ln, val);
  返回 errno = _REENT_ERRNO(_impure_ptr) = val;
}
#define set_errno(val) __set_errno (__PRETTY_FUNCTION__, __LINE__, (val))

整数 find_winsock_errno (DWORD why);
空 __set_winsock_errno (常量 字符 *fn, 整数 ln);
#define set_winsock_errno() __set_winsock_errno (__FUNCTION__, __LINE__)

#define get_errno()  (errno)
外部 "C" 空 set_sig_errno (整数 e);

类 save_errno
  {
    整数 saved;
  公开:
    save_errno () {saved = get_errno ();}
    save_errno (整数 what) {saved = get_errno (); set_errno (what); }
    空 set (整数 what) {set_errno (what); saved = what;}
    空 reset () {saved = get_errno ();}
    ~save_errno () {errno = _REENT_ERRNO(_impure_ptr) = saved;}
  };

外部 常量 字符 *__sp_fn;
外部 整数 __sp_ln;
#endif /*_CYGERRNO_H*/
