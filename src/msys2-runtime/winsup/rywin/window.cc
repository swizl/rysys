/* window.cc: hidden windows for signals/itimer support

   Written by Sergey Okhapkin <sos@prospect.com.ru>

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include <sys/time.h>
#define USE_SYS_TYPES_FD_SET
#include <winsock2.h>
#include "perprocess.h"
#include "cygtls.h"
#include "sync.h"
#include "wininfo.h"

wininfo NO_COPY winmsg;

muto NO_COPY wininfo::_lock;

整数
wininfo::process (HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
#ifndef NOSTRACE
  strace.wm (uMsg, wParam, lParam);
#endif
  开关 (uMsg)
    {
    情况 WM_PAINT:
      返回 0;
    情况 WM_DESTROY:
      PostQuitMessage (0);
      返回 0;
    情况 WM_ASYNCIO:
      如果 (WSAGETSELECTEVENT (lParam) == FD_OOB)
	raise (SIGURG);
      否则
	raise (SIGIO);
      返回 0;
    默认:
      返回 DefWindowProcW (hwnd, uMsg, wParam, lParam);
    }
}

静态 LRESULT CALLBACK
process_window_events (HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
  返回 winmsg.process (hwnd, uMsg, wParam, lParam);
}

/* Handle windows events.  Inherits ownership of the wininfo lock */
DWORD
wininfo::winthread ()
{
  MSG msg;
  WNDCLASSW wc;
  静态 NO_COPY WCHAR classname[] = L"CygwinWndClass";

  _lock.grab ();
  /* Register the window class for the main window. */

  wc.style = 0;
  wc.lpfnWndProc = (WNDPROC) process_window_events;
  wc.cbClsExtra = 0;
  wc.cbWndExtra = 0;
  wc.hInstance = user_data->hmodule;
  wc.hIcon = NULL;
  wc.hCursor = NULL;
  wc.hbrBackground = NULL;
  wc.lpszMenuName = NULL;
  wc.lpszClassName = classname;

  如果 (!RegisterClassW (&wc))
    api_fatal ("cannot register window class, %E");

  /* Create hidden window. */
  hwnd = CreateWindowExW (0, classname, classname, WS_POPUP, CW_USEDEFAULT,
			  CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
			  (HWND) NULL, (HMENU) NULL, user_data->hmodule,
			  (LPVOID) NULL);
  如果 (!hwnd)
    api_fatal ("couldn't create window, %E");
  release ();

  整数 ret;
  当 ((ret = (整数) GetMessageW (&msg, hwnd, 0, 0)) > 0)
    DispatchMessageW (&msg);

  返回 0;
}

静态 DWORD
winthread (VOID *arg)
{
  返回  ((wininfo *) arg)->winthread ();
}

wininfo::运算符
HWND ()
{
  如果 (hwnd)
    返回 hwnd;

  lock ();
  如果 (!hwnd)
    {
      _lock.upforgrabs ();
      cygthread *h = 新建 cygthread (::winthread, 这个, "win");
      h->SetThreadPriority (THREAD_PRIORITY_HIGHEST);
      h->zap_h ();
      lock ();
    }
  release ();
  返回 hwnd;
}

空
wininfo::lock ()
{
  _lock.init ("wininfo_lock")->acquire ();
}

空
wininfo::release ()
{
  _lock.release ();
}
