/* fhandler_windows.cc: code to access windows message queues.

   Written by Sergey S. Okhapkin (sos@prospect.com.ru).
   Feedback and testing by Andy Piper (andyp@parallax.co.uk).

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include "cygerrno.h"
#include "path.h"
#include "fhandler.h"
#include "sigproc.h"
#include "thread.h"


/*
The following unix-style calls are supported:

	open ("/dev/windows", flags, mode=0)
		- create a unix fd for message queue.

	read (fd, buf, len)
		- return next message from queue. buf must point to MSG
		  structure, len must be >= sizeof (MSG). If read is set to
		  non-blocking and the queue is empty, read call returns -1
		  immediately with errno set to EAGAIN, otherwise it blocks
		  untill the message will be received.

	write (fd, buf, len)
		- send a message pointed by buf. len argument ignored.

	ioctl (fd, command, *param)
		- control read()/write() behavior.
		ioctl (fd, WINDOWS_POST, NULL): write() will PostMessage();
		ioctl (fd, WINDOWS_SEND, NULL): write() will SendMessage();
		ioctl (fd, WINDOWS_HWND, &hWnd): read() messages for
			hWnd window.

	select () call marks read fd when any message posted to queue.
*/

fhandler_windows::fhandler_windows ()
  : fhandler_base (), hWnd_ (NULL), method_ (WINDOWS_POST)
{
}

整数
fhandler_windows::open (整数 flags, mode_t mode)
{
  返回 fhandler_base::open ((flags & ~O_TEXT) | O_BINARY, mode);
}

ssize_t
fhandler_windows::write (常量 空 *buf, size_t)
{
  MSG *ptr = (MSG *) buf;

  如果 (method_ == WINDOWS_POST)
    {
      如果 (!PostMessageW (ptr->hwnd, ptr->message, ptr->wParam, ptr->lParam))
	{
	  __seterrno ();
	  返回 -1;
	}
    }
  否则 如果 (!SendNotifyMessageW (ptr->hwnd, ptr->message, ptr->wParam,
				ptr->lParam))
    {
      __seterrno ();
      返回 -1;
    }
  返回 大小 (MSG);
}

空
fhandler_windows::read (空 *buf, size_t& len)
{
  MSG *ptr = (MSG *) buf;

  如果 (len < 大小 (MSG))
    {
      set_errno (EINVAL);
      len = (size_t) -1;
      返回;
    }

  HANDLE w4[2];
  wait_signal_arrived here (w4[0]);
  DWORD cnt = 1;
  如果 ((w4[1] = pthread::get_cancel_event ()) != NULL)
    ++cnt;
  循环 (;;)
    {
      开关 (MsgWaitForMultipleObjectsEx (cnt, w4,
					   is_nonblocking () ? 0 : INFINITE,
					   QS_ALLINPUT | QS_ALLPOSTMESSAGE,
					   MWMO_INPUTAVAILABLE))
	{
	情况 WAIT_OBJECT_0:
	  如果 (_my_tls.call_signal_handler ())
	    继续;
	  len = (size_t) -1;
	  set_errno (EINTR);
	  中断;
	情况 WAIT_OBJECT_0 + 1:
	  如果 (cnt > 1) /* WAIT_OBJECT_0 + 1 is the cancel event object. */
	    {
	      pthread::static_cancel_self ();
	      中断;
	    }
	  fallthrough;
	情况 WAIT_OBJECT_0 + 2:
	  如果 (!PeekMessageW (ptr, hWnd_, 0, 0, PM_REMOVE))
	    {
	      len = (size_t) -1;
	      __seterrno ();
	    }
	  否则 如果 (ptr->message == WM_QUIT)
	    len = 0;
	  否则
	    len = 大小 (MSG);
	  中断;
	情况 WAIT_TIMEOUT:
	  len = (size_t) -1;
	  set_errno (EAGAIN);
	  中断;
	默认:
	  len = (size_t) -1;
	  __seterrno ();
	  中断;
	}
      中断;
    }
}

整数
fhandler_windows::ioctl (无符号 整数 cmd, 空 *val)
{
  开关 (cmd)
    {
    情况 WINDOWS_POST:
    情况 WINDOWS_SEND:
      method_ = cmd;
      中断;
    情况 WINDOWS_HWND:
      如果 (val == NULL)
	{
	  set_errno (EINVAL);
	  返回 -1;
	}
      hWnd_ = * ((HWND *) val);
      中断;
    默认:
      返回 fhandler_base::ioctl (cmd, val);
    }
  返回 0;
}
