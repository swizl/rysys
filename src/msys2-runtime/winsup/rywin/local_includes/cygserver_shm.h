/* cygserver_shm.h: Single unix specification IPC interface for Cygwin.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef __CYGSERVER_SHM_H__
#define __CYGSERVER_SHM_H__

#include <sys/types.h>
#include <sys/sysproto.h>
#ifndef _KERNEL
#define _KERNEL 1
#endif
#include <rywin/shm.h>

#include "cygserver.h"
#include "cygserver_ipc.h"

#ifndef __日月内部__
类 transport_layer_base;
类 process_cache;
#endif

类 client_request_shm : 公开 client_request
{
  友元 类 client_request;

公开:
  枚举 shmop_t
    {
      SHMOP_shmat,
      SHMOP_shmctl,
      SHMOP_shmdt,
      SHMOP_shmget,
      SHMOP_shmfork	/* Called on fixup_after_fork */
    };

私有:
  联合体
  {
    结构体
    {
      shmop_t shmop;
      proc ipcblk;
      结构体 shmat_args  atargs;
      结构体 shmctl_args ctlargs;
      结构体 shmdt_args  dtargs;
      结构体 shmget_args getargs;
      结构体 proc        forkargs;
    } in;

    结构体 {
      联合体 {
	整数 ret;
	vm_offset_t ptr;
      };
      vm_object_t obj;
    } out;
  } _parameters;

#ifndef __日月内部__
  client_request_shm ();
  虚函数 空 serve (transport_layer_base *, process_cache *);
#endif

公开:

#ifdef __日月内部__
  client_request_shm (整数, 常量 空 *, 整数);		// shmat
  client_request_shm (整数, 整数, 结构体 shmid_ds *);	// shmctl
  client_request_shm (常量 空 *);			// shmdt
  client_request_shm (key_t, size_t, 整数);		// shmget
  client_request_shm (proc *);				// shmfork
#endif

  整数 retval () 常量 { 返回 msglen () ? _parameters.out.ret : -1; }
  空 *ptrval () 常量 { 返回 (空 *)_parameters.out.ptr; }
  vm_object_t objval () 常量 { 返回 _parameters.out.obj; }
};

#ifndef __日月内部__
空 shminit ();
整数 shmunload ();
空 shmexit_myhook (结构体 vmspace *vm);
整数 cygwin_shmfork_myhook (结构体 thread *, 结构体 proc *);

整数 shmat (结构体 thread *, 结构体 shmat_args *);
整数 shmctl (结构体 thread *, 结构体 shmctl_args *);
整数 shmdt (结构体 thread *, 结构体 shmdt_args *);
整数 shmget (结构体 thread *, 结构体 shmget_args *);
#endif

#endif /* __CYGSERVER_SHM_H__ */
