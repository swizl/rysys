/* loadlib.h

   This file is part of Cygwin.

   This software is a copyrighted work licensed under the terms of the
   Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
   details. */

#ifndef _LOADLIB_H
#define _LOADLIB_H

#include <windows.h>
#include <wchar.h>

/* 运行时 DLL 名由宏统一控制；未预定义时保持上游默认值。 */
#ifndef MSYS_RUNTIME_DLL
#define MSYS_RUNTIME_DLL "新日月.dll"
#endif

/* Load all system libs from the windows system directory by prepending the
   full path.  This doesn't work for loadling msys-2.0.dll.  For this case,
   instead of prepending the path, make sure that the CWD is removed from
   the DLL search path, if possible (XP SP1++, Vista++). */
静态 HMODULE _load_sys_library (常量 宽字符 *dll) 属性 ((used));

静态 HMODULE
_load_sys_library (常量 宽字符 *dll)
{
  静态 BOOL WINAPI (*set_dll_directory)(LPCWSTR);
  静态 WCHAR sysdir[MAX_PATH];
  静态 UINT sysdir_len;

  WCHAR dllpath[MAX_PATH];

  如果 (!sysdir_len)
    {
      sysdir_len = GetSystemDirectoryW (sysdir, MAX_PATH);
      sysdir[sysdir_len++] = L'\\';
      sysdir[sysdir_len] = L'\0';
    }
  如果 (!set_dll_directory)
    {
      HMODULE k32 = GetModuleHandleW (L"kernel32.dll");
      如果 (k32)
      	set_dll_directory = (BOOL WINAPI (*)(LPCWSTR))
		     GetProcAddress (k32, "SetDllDirectoryW");
      如果 (!set_dll_directory)
	set_dll_directory = (BOOL WINAPI (*)(LPCWSTR)) -1;
      否则
      	set_dll_directory (L"");
    }

  如果 (wcscmp (dll, L"" MSYS_RUNTIME_DLL) == 0)
    返回 LoadLibraryExW (L"" MSYS_RUNTIME_DLL, NULL,
			   LOAD_WITH_ALTERED_SEARCH_PATH);

  wcscpy (dllpath, sysdir);
  wcscpy (dllpath + sysdir_len, dll);
  返回 LoadLibraryExW (dllpath, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
}

#define LoadLibraryW(d)	_load_sys_library(d)
#define LoadLibraryA(d)	_load_sys_library(L##d)

#endif /* _LOADLIB_H */
