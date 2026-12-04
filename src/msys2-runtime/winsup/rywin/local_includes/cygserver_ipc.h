/* cygserver_ipc.h

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef __CYGSERVER_IPC_H__
#define __CYGSERVER_IPC_H__

/*
 * Datastructure which is part of any IPC input parameter block.
 */
结构体 vmspace {
  空 *vm_map;			/* UNUSED */
  结构体 shmmap_state *vm_shm;
};

结构体 proc {
  pid_t cygpid;
  DWORD winpid;
  uid_t uid;
  gid_t gid;
  整数 gidcnt;
  gid_t *gidlist;
  布尔类型 is_admin;
  结构体 vmspace *p_vmspace;
  HANDLE signal_arrived;
};

#ifdef __日月内部__
#include "sigproc.h"
外部 内联 空
ipc_set_proc_info (proc &blk, 布尔类型 in_fork = 假)
{
  blk.cygpid = getpid ();
  blk.winpid = GetCurrentProcessId ();
  blk.uid = geteuid ();
  blk.gid = getegid ();
  blk.gidcnt = 0;
  blk.gidlist = NULL;
  blk.is_admin = 假;
  blk.signal_arrived = in_fork ? NULL : _my_tls.get_signal_arrived (真);
}
#endif /* __日月内部__ */

#ifndef __日月内部__
类 ipc_retval {
私有:
  联合体 {
    整数 i;
    ssize_t ssz;
    size_t sz;
    vm_offset_t off;
    vm_object_t obj;
  };

公开:
  ipc_retval () { ssz = 0; }
  ipc_retval (ssize_t nssz) { ssz = nssz; }

  运算符 整数 () 常量 { 返回 i; }
  整数 运算符 = (整数 ni) { 返回 i = ni; }

  /* size_t == vm_offset_t == unsigned long. Ssize_t needs overloading */
  运算符 ssize_t () 常量 { 返回 ssz; }
  ssize_t 运算符 = (ssize_t nssz) { 返回 ssz = nssz; }

  运算符 vm_offset_t () 常量 { 返回 off; }
  vm_offset_t 运算符 = (vm_offset_t noff) { 返回 off = noff; }

  运算符 vm_object_t () 常量 { 返回 obj; }
  vm_object_t 运算符 = (vm_object_t nobj) { 返回 obj = nobj; }
};

类 thread {
私有:
  /* Implemented in cgyserver/process.cc */
  空 dup_signal_arrived ();
  空 close_signal_arrived ();
公开:
  类 process *client;
  proc *ipcblk;
  ipc_retval td_retval[2];

  thread (类 process *_client, proc *_proc, 布尔类型 _init_m1)
  : client (_client), ipcblk (_proc)
  {
    td_retval[0] = td_retval[1] = _init_m1 ? -1 : 0;
    dup_signal_arrived ();
  }
  ~thread () { close_signal_arrived (); }
};
#define td_proc ipcblk
#define p_pid cygpid
#endif

#endif /* __CYGSERVER_IPC_H__ */
