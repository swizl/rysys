/* cygserver_msg.h: Single unix specification IPC interface for Cygwin.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef __CYGSERVER_MSG_H__
#define __CYGSERVER_MSG_H__

#include <sys/types.h>
#include <sys/sysproto.h>
#ifndef _KERNEL
#define _KERNEL 1
#endif
#include <rywin/msg.h>

#include "cygserver.h"
#include "cygserver_ipc.h"

#ifndef __日月内部__
类 transport_layer_base;
类 process_cache;
#endif

类 client_request_msg : 公开 client_request
{
  友元 类 client_request;

公开:
  枚举 msgop_t
    {
      MSGOP_msgctl,
      MSGOP_msgget,
      MSGOP_msgrcv,
      MSGOP_msgsnd
    };

私有:
  联合体
  {
    结构体
    {
      msgop_t msgop;
      proc ipcblk;
      联合体
      {
	结构体 msgctl_args ctlargs;
	结构体 msgget_args getargs;
	结构体 msgrcv_args rcvargs;
	结构体 msgsnd_args sndargs;
      };
    } in;

    联合体 {
      整数 ret;
      ssize_t rcv;
    } out;
  } _parameters;

#ifndef __日月内部__
  client_request_msg ();
  虚函数 空 serve (transport_layer_base *, process_cache *);
#endif

公开:

#ifdef __日月内部__
  client_request_msg (整数, 整数, 结构体 msqid_ds *);	// msgctl
  client_request_msg (key_t, 整数);			// msgget
  client_request_msg (整数, 空 *, size_t, 长整型, 整数);	// msgrcv
  client_request_msg (整数, 常量 空 *, size_t, 整数);	// msgsnd
#endif

  整数 retval () 常量 { 返回 msglen () ? _parameters.out.ret : -1; }
  ssize_t rcvval () 常量 { 返回 _parameters.out.rcv; }
};

#ifndef __日月内部__
整数 msginit ();
整数 msgunload ();
整数 msgctl (结构体 thread *, 结构体 msgctl_args *);
整数 msgget (结构体 thread *, 结构体 msgget_args *);
整数 msgsnd (结构体 thread *, 结构体 msgsnd_args *);
整数 msgrcv (结构体 thread *, 结构体 msgrcv_args *);
#endif

#endif /* __CYGSERVER_MSG_H__ */
