/* cygserver_sem.h: Single unix specification IPC interface for Cygwin.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef __CYGSERVER_SEM_H__
#define __CYGSERVER_SEM_H__

#include <sys/types.h>
#include <sys/sysproto.h>
#ifndef _KERNEL
#define _KERNEL 1
#endif
#include <rywin/sem.h>

#include "cygserver.h"
#include "cygserver_ipc.h"

#ifndef __日月内部__
类 transport_layer_base;
类 process_cache;
#endif

类 client_request_sem : 公开 client_request
{
  友元 类 client_request;

公开:
  枚举 semop_t
    {
      SEMOP_semctl,
      SEMOP_semget,
      SEMOP_semop
    };

私有:
  联合体
  {
    结构体
    {
      semop_t semop;
      proc ipcblk;
      联合体
      {
	结构体 semctl_args ctlargs;
	结构体 semget_args getargs;
	结构体 semop_args  opargs;
      };
    } in;

    联合体 {
      整数 ret;
    } out;
  } _parameters;

#ifndef __日月内部__
  client_request_sem ();
  虚函数 空 serve (transport_layer_base *, process_cache *);
#endif

公开:

#ifdef __日月内部__
  client_request_sem (整数, 整数, 整数, 联合体 semun *);	// semctl
  client_request_sem (key_t, 整数, 整数);			// semget
  client_request_sem (整数, 结构体 sembuf *, size_t);	// semop
#endif

  整数 retval () 常量 { 返回 msglen () ? _parameters.out.ret : -1; }
};

#ifndef __日月内部__
整数 seminit ();
整数 semunload ();
空 semexit_myhook(空 *arg, 结构体 proc *p);

整数 semctl (结构体 thread *, 结构体 semctl_args *);
整数 semget (结构体 thread *, 结构体 semget_args *);
整数 semop (结构体 thread *, 结构体 semop_args *);
#endif

#endif /* __CYGSERVER_SEM_H__ */
