/* sem.cc: XSI IPC interface for Cygwin.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include <unistd.h>

#include "sigproc.h"

#include "cygserver_sem.h"
#include "cygtls.h"

/*
 * client_request_sem Constructors
 */

client_request_sem::client_request_sem (整数 semid,
					整数 semnum,
					整数 cmd,
					联合体 semun *arg)
  : client_request (CYGSERVER_REQUEST_SEM, &_parameters, 大小 (_parameters))
{
  _parameters.in.semop = SEMOP_semctl;
  ipc_set_proc_info (_parameters.in.ipcblk);

   _parameters.in.ctlargs.semid = semid;
   _parameters.in.ctlargs.semnum = semnum;
   _parameters.in.ctlargs.cmd = cmd;
   _parameters.in.ctlargs.arg = arg;

  msglen (大小 (_parameters.in));
}

client_request_sem::client_request_sem (key_t key,
					整数 nsems,
					整数 semflg)
  : client_request (CYGSERVER_REQUEST_SEM, &_parameters, 大小 (_parameters))
{
  _parameters.in.semop = SEMOP_semget;
  ipc_set_proc_info (_parameters.in.ipcblk);

  _parameters.in.getargs.key = key;
  _parameters.in.getargs.nsems = nsems;
  _parameters.in.getargs.semflg = semflg;

  msglen (大小 (_parameters.in));
}

client_request_sem::client_request_sem (整数 semid,
					结构体 sembuf *sops,
					size_t nsops)
  : client_request (CYGSERVER_REQUEST_SEM, &_parameters, 大小 (_parameters))
{
  _parameters.in.semop = SEMOP_semop;
  ipc_set_proc_info (_parameters.in.ipcblk);

  _parameters.in.opargs.semid = semid;
  _parameters.in.opargs.sops = sops;
  _parameters.in.opargs.nsops = nsops;

  msglen (大小 (_parameters.in));
}

/*
 * XSI semaphore API.  These are exported by the DLL.
 */

外部 "C" 整数
semctl (整数 semid, 整数 semnum, 整数 cmd, ...)
{
  联合体 semun arg = {0};
  如果 (cmd == IPC_STAT || cmd == IPC_SET || cmd == IPC_INFO || cmd == SEM_INFO
      || cmd == GETALL || cmd == SETALL || cmd == SETVAL)
    {
      va_list ap;
      va_start (ap, cmd);
      arg = va_arg (ap, 联合体 semun);
      va_end (ap);
    }
  syscall_printf ("semctl (semid = %d, semnum = %d, cmd = %d, arg = %p)",
		  semid, semnum, cmd, arg.buf);
  __try
    {
      client_request_sem request (semid, semnum, cmd, &arg);
      如果 (request.make_request () == -1 || request.retval () == -1)
	{
	  syscall_printf ("-1 [%d] = semctl ()", request.error_code ());
	  set_errno (request.error_code ());
	  __leave;
	}
      返回 request.retval ();
    }
  __except (EFAULT) {}
  __endtry
  返回 -1;
}

外部 "C" 整数
semget (key_t key, 整数 nsems, 整数 semflg)
{
  syscall_printf ("semget (key = %U, nsems = %d, semflg = %y)",
		  key, nsems, semflg);
  client_request_sem request (key, nsems, semflg);
  如果 (request.make_request () == -1 || request.retval () == -1)
    {
      syscall_printf ("-1 [%d] = semget ()", request.error_code ());
      set_errno (request.error_code ());
      返回 -1;
    }
  返回 request.retval ();
}

外部 "C" 整数
semop (整数 semid, 结构体 sembuf *sops, size_t nsops)
{
  syscall_printf ("semop (semid = %d, sops = %p, nsops = %ld)",
		  semid, sops, nsops);
  __try
    {
      client_request_sem request (semid, sops, nsops);
      如果 (request.make_request () == -1 || request.retval () == -1)
	{
	  syscall_printf ("-1 [%d] = semop ()", request.error_code ());
	  set_errno (request.error_code ());
	  __leave;
	}
      返回 request.retval ();
    }
  __except (EFAULT) {}
  __endtry
  返回 -1;
}
