/* wininfo.h: main Cygwin header file.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

类 muto;
类 wininfo
{
  HWND hwnd;
  静态 muto _lock;
公开:
  运算符 HWND ();
  整数 process (HWND, UINT, WPARAM, LPARAM);
  空 lock ();
  空 release ();
  DWORD winthread ();
};

外部 wininfo winmsg;
