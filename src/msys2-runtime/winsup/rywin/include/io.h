/* io.h

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef _IO_H_
#define _IO_H_

#ifdef __cplusplus
外部 "C" {
#endif /* __cplusplus */

/*
 * Function to return a Win32 HANDLE from a fd.
 */
外部 长整型 _get_osfhandle(整数);
#define get_osfhandle(i) _get_osfhandle(i)
外部 整数 _setmode (整数 __fd, 整数 __mode);
#define setmode(f,m) _setmode((f),(m))

#ifdef __cplusplus
};
#endif /* __cplusplus */

#endif /* _IO_H_ */
