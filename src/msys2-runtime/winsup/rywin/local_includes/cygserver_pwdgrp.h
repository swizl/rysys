/* cygserver_pwdgrp.h: Request account information

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef __CYGSERVER_PWDGRP_H__
#define __CYGSERVER_PWDGRP_H__

#include <sys/types.h>
#include "cygserver.h"
#include "userinfo.h"

类 transport_layer_base;
类 process_cache;

类 client_request_pwdgrp : 公开 client_request
{
  友元 类 client_request;

私有:
  联合体 _pwdgrp_param_t
  {
    结构体 _pwdgrp_in_t
    {
      布尔类型 group;
      fetch_user_arg_type_t type;
      联合体
      {
	BYTE sid[40];
	字符 name[UNLEN + 1];
	uint32_t id;
      } arg;
    } in;

    结构体
    {
      字符 line[1024];
    } out;
  } _parameters;

#ifndef __日月内部__
  client_request_pwdgrp ();
  虚函数 空 serve (transport_layer_base *, process_cache *);
  空 pwd_serve ();
  空 grp_serve ();
#endif

公开:

#ifdef __日月内部__
  client_request_pwdgrp (fetch_user_arg_t &arg, 布尔类型 group);
#endif

  常量 字符 *line () 常量 { 返回 (msglen () > 0) ? _parameters.out.line
						     : NULL; }
};

#endif /* __CYGSERVER_PWDGRP_H__ */
