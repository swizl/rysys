/* cygxdr.h:

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */
#ifndef _CYGXDR_H
#define _CYGXDR_H

外部 "C"
{

类型定义 空 (*xdr_vprintf_t)(常量 字符 *, va_list);

xdr_vprintf_t xdr_set_vprintf (xdr_vprintf_t);

空 cygxdr_vwarnx (常量 字符 *, va_list);

}

#endif

