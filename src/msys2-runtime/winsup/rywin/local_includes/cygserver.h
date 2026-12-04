/* cygserver.h

   Written by Egor Duda <deo@logos-m.ru>

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef _CYGSERVER_H_
#define _CYGSERVER_H_

#define CYGWIN_SERVER_VERSION_MAJOR	1
#define CYGWIN_SERVER_VERSION_API	4
#define CYGWIN_SERVER_VERSION_MINOR	0
#define CYGWIN_SERVER_VERSION_PATCH	0

类型定义 枚举 {
  CYGSERVER_UNKNOWN = 0,
  CYGSERVER_OK,
  CYGSERVER_UNAVAIL
} cygserver_states;

/*---------------------------------------------------------------------------*
 * class client_request
 *---------------------------------------------------------------------------*/

类 transport_layer_base;

#ifndef __日月内部__
类 process_cache;
#endif

类 client_request
{
保护:
  类型定义 枚举 {
    CYGSERVER_REQUEST_INVALID,
    CYGSERVER_REQUEST_GET_VERSION,
    CYGSERVER_REQUEST_SHUTDOWN,
    CYGSERVER_REQUEST_ATTACH_TTY,
    CYGSERVER_REQUEST_MSG,
    CYGSERVER_REQUEST_SEM,
    CYGSERVER_REQUEST_SHM,
    CYGSERVER_REQUEST_SETPWD,
    CYGSERVER_REQUEST_PWDGRP,
    CYGSERVER_REQUEST_LAST
  } request_code_t;

  结构体 header_t
  {
    size_t msglen;
    联合体
    {
      request_code_t request_code;
      整数 error_code;
    };

    header_t () {};
    header_t (request_code_t, size_t);
  };

公开:
#ifndef __日月内部__
  静态 空 handle_request (transport_layer_base *, process_cache *);
#endif

  client_request (request_code_t request_code,
		  空 *buf = NULL,
		  size_t bufsiz = 0);
  虚函数 ~client_request ();

  request_code_t request_code () 常量 { 返回 _header.request_code; }

  整数 error_code () 常量 { 返回 _header.error_code; };
  空 error_code (整数 error_code) { _header.error_code = error_code; };

  size_t msglen () 常量 { 返回 _header.msglen; };
  空 msglen (size_t len) { _header.msglen = len; };

  整数 make_request ();

保护:
  虚函数 空 send (transport_layer_base *);

私有:
  header_t _header;
  空 * 常量 _buf;
  常量 size_t _buflen;

#ifndef __日月内部__
  空 handle (transport_layer_base *, process_cache *);
  虚函数 空 serve (transport_layer_base *, process_cache *) = 0;
#endif
};

/*---------------------------------------------------------------------------*
 * class client_request_get_version
 *---------------------------------------------------------------------------*/

类 client_request_get_version : 公开 client_request
{
私有:
  结构体 request_get_version
  {
    DWORD major, api, minor, patch;
  };

公开:
  client_request_get_version ();
  布尔类型 check_version () 常量;

私有:
  结构体 request_get_version version;

#ifndef __日月内部__
  虚函数 空 serve (transport_layer_base *, process_cache *);
#endif
};

/*---------------------------------------------------------------------------*
 * class client_request_shutdown
 *
 * Nb. This whole class is only !__日月内部__ since it is used
 * solely by cygserver itself.
 *---------------------------------------------------------------------------*/

#ifndef __日月内部__

类 client_request_shutdown : 公开 client_request
{
公开:
  client_request_shutdown ();

私有:
  虚函数 空 serve (transport_layer_base *, process_cache *);
};

#endif /* !__日月内部__ */

/*---------------------------------------------------------------------------*
 * class client_request_attach_tty
 *---------------------------------------------------------------------------*/

类 client_request_attach_tty : 公开 client_request
{
私有:
  结构体 request_attach_tty
  {
    DWORD pid, master_pid;
    HANDLE from_master, to_master;
  };

公开:
#ifdef __日月内部__
  client_request_attach_tty (DWORD nmaster_pid,
			     HANDLE nfrom_master, HANDLE nto_master);
#else
  client_request_attach_tty ();
#endif

  HANDLE from_master () 常量 { 返回 req.from_master; };
  HANDLE to_master () 常量 { 返回 req.to_master; };

保护:
  虚函数 空 send (transport_layer_base *);

私有:
  结构体 request_attach_tty req;

#ifndef __日月内部__
  虚函数 空 serve (transport_layer_base *, process_cache *);
#endif
};

#ifndef __日月内部__
外部 PSID admininstrator_group_sid;
#endif

外部 布尔类型 check_cygserver_available ();
外部 空 cygserver_init ();

#endif /* _CYGSERVER_H_ */
