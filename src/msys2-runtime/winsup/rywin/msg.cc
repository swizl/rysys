/* msg.cc: XSI IPC interface for Cygwin.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include <unistd.h>

#include "sigproc.h"
#include "cygtls.h"

#include "cygserver_msg.h"

/*
 * client_request_msg Constructors
 */

client_request_msg::client_request_msg (整数 msqid,
					整数 cmd,
					结构体 msqid_ds *buf)
  : client_request (CYGSERVER_REQUEST_MSG, &_parameters, 大小 (_parameters))
{
  _parameters.in.msgop = MSGOP_msgctl;
  ipc_set_proc_info (_parameters.in.ipcblk);

   _parameters.in.ctlargs.msqid = msqid;
   _parameters.in.ctlargs.cmd = cmd;
   _parameters.in.ctlargs.buf = buf;

  msglen (大小 (_parameters.in));
}

client_request_msg::client_request_msg (key_t key,
					整数 msgflg)
  : client_request (CYGSERVER_REQUEST_MSG, &_parameters, 大小 (_parameters))
{
  _parameters.in.msgop = MSGOP_msgget;
  ipc_set_proc_info (_parameters.in.ipcblk);

  _parameters.in.getargs.key = key;
  _parameters.in.getargs.msgflg = msgflg;

  msglen (大小 (_parameters.in));
}

client_request_msg::client_request_msg (整数 msqid,
					空 *msgp,
					size_t msgsz,
					长整型 msgtyp,
					整数 msgflg)
  : client_request (CYGSERVER_REQUEST_MSG, &_parameters, 大小 (_parameters))
{
  _parameters.in.msgop = MSGOP_msgrcv;
  ipc_set_proc_info (_parameters.in.ipcblk);

  _parameters.in.rcvargs.msqid = msqid;
  _parameters.in.rcvargs.msgp = msgp;
  _parameters.in.rcvargs.msgsz = msgsz;
  _parameters.in.rcvargs.msgtyp = msgtyp;
  _parameters.in.rcvargs.msgflg = msgflg;

  msglen (大小 (_parameters.in));
}

client_request_msg::client_request_msg (整数 msqid,
					常量 空 *msgp,
					size_t msgsz,
					整数 msgflg)
  : client_request (CYGSERVER_REQUEST_MSG, &_parameters, 大小 (_parameters))
{
  _parameters.in.msgop = MSGOP_msgsnd;
  ipc_set_proc_info (_parameters.in.ipcblk);

  _parameters.in.sndargs.msqid = msqid;
  _parameters.in.sndargs.msgp = msgp;
  _parameters.in.sndargs.msgsz = msgsz;
  _parameters.in.sndargs.msgflg = msgflg;

  msglen (大小 (_parameters.in));
}

/*
 * XSI message queue API.  These are exported by the DLL.
 */

外部 "C" 整数
msgctl (整数 msqid, 整数 cmd, 结构体 msqid_ds *buf)
{
  syscall_printf ("msgctl (msqid = %d, cmd = %y, buf = %p)", msqid, cmd, buf);
  __try
    {
      开关 (cmd)
	{
	  情况 IPC_STAT:
	    中断;
	  情况 IPC_SET:
	    中断;
	  情况 IPC_RMID:
	    中断;
	  情况 IPC_INFO:
	    中断;
	  情况 MSG_INFO:
	    中断;
	  默认:
	    syscall_printf ("-1 [%d] = msgctl ()", EINVAL);
	    set_errno (EINVAL);
	    __leave;
	}
      client_request_msg request (msqid, cmd, buf);
      如果 (request.make_request () == -1 || request.retval () == -1)
	{
	  syscall_printf ("-1 [%d] = msgctl ()", request.error_code ());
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
msgget (key_t key, 整数 msgflg)
{
  syscall_printf ("msgget (key = %U, msgflg = %y)", key, msgflg);
  client_request_msg request (key, msgflg);
  如果 (request.make_request () == -1 || request.retval () == -1)
    {
      syscall_printf ("-1 [%d] = msgget ()", request.error_code ());
      set_errno (request.error_code ());
      返回 -1;
    }
  返回 request.retval ();
}

外部 "C" ssize_t
msgrcv (整数 msqid, 空 *msgp, size_t msgsz, 长整型 msgtyp, 整数 msgflg)
{
  syscall_printf ("msgrcv (msqid = %d, msgp = %p, msgsz = %ld, "
		  "msgtyp = %d, msgflg = %y)",
		  msqid, msgp, msgsz, msgtyp, msgflg);
  __try
    {
      client_request_msg request (msqid, msgp, msgsz, msgtyp, msgflg);
      如果 (request.make_request () == -1 || request.rcvval () == -1)
	{
	  syscall_printf ("-1 [%d] = msgrcv ()", request.error_code ());
	  set_errno (request.error_code ());
	  __leave;
	}
      返回 request.rcvval ();
    }
  __except (EFAULT) {}
  __endtry
  返回 -1;
}

外部 "C" 整数
msgsnd (整数 msqid, 常量 空 *msgp, size_t msgsz, 整数 msgflg)
{
  syscall_printf ("msgsnd (msqid = %d, msgp = %p, msgsz = %ld, msgflg = %y)",
		  msqid, msgp, msgsz, msgflg);
  __try
    {
      client_request_msg request (msqid, msgp, msgsz, msgflg);
      如果 (request.make_request () == -1 || request.retval () == -1)
	{
	  syscall_printf ("-1 [%d] = msgsnd ()", request.error_code ());
	  set_errno (request.error_code ());
	  __leave;
	}
      返回 request.retval ();
    }
  __except (EFAULT) {}
  __endtry
  返回 -1;
}
