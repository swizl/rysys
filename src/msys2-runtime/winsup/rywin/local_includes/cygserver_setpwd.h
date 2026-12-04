/* cygserver_setpwd.h: Set LSA private data password for current user.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef __CYGSERVER_SETPWD_H__
#define __CYGSERVER_SETPWD_H__

#include <sys/types.h>
#include "cygserver.h"

#ifdef __日月系统__
#define CYGWIN_LSA_KEY_PREFIX	L"L$MSYS_"
#else
#define CYGWIN_LSA_KEY_PREFIX	L"L$CYGWIN_"
#endif

#ifndef __日月内部__
类 transport_layer_base;
类 process_cache;
#endif

类 client_request_setpwd : 公开 client_request
{
  友元 类 client_request;

私有:
  联合体
  {
    结构体
    {
      WCHAR passwd[256];
    } in;
  } _parameters;

#ifndef __日月内部__
  client_request_setpwd ();
  虚函数 空 serve (transport_layer_base *, process_cache *);
#endif

公开:

#ifdef __日月内部__
  client_request_setpwd (PUNICODE_STRING);
#endif
};

#ifdef __日月内部__
无符号 长整型 setlsapwd (常量 字符 *passwd, 常量 字符 *username);
#endif

#endif /* __CYGSERVER_SETPWD_H__ */
