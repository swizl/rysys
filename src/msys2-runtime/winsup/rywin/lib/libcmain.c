/* libcmain.c

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include <windows.h>

#define SP " \t\n"

/* Allow apps which don't have a main to work, as long as they define WinMain */
整数
main ()
{
  HMODULE x = GetModuleHandle (0);
  字符 *s = GetCommandLine ();
  STARTUPINFO si;
  字符 *nexts;

  s += strspn (s, SP);

  如果 (*s != '"')
    nexts = strpbrk (s, SP);
  否则
    当 ((nexts = strchr (s + 1, '"')) != NULL && nexts[-1] == '\\')
      s = nexts;

  如果 (!nexts)
    nexts = strchr (s, '\0');
  否则 如果 (*++nexts)
    nexts += strspn (nexts, SP);

  GetStartupInfo (&si);

  返回 WinMain (x, 0, nexts,
		  ((si.dwFlags & STARTF_USESHOWWINDOW) != 0
		   ? si.wShowWindow
		   : SW_SHOWNORMAL));
}
