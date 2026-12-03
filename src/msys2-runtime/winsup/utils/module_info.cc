/* module_info.cc

   Written by Egor Duda <deo@logos-m.ru>

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include <stdlib.h>
#include <windows.h>
#define PSAPI_VERSION 1
#include <psapi.h>

/* Returns full name of Dll, which is loaded by hProcess at BaseAddress.
   Uses psapi.dll. */

字符 *
取模块名 (HANDLE hProcess, LPVOID BaseAddress)
{
  DWORD len;
  MODULEINFO mi;
  无符号 整数 i;
  HMODULE dh_buf[1];
  HMODULE *DllHandle = dh_buf;
  DWORD cbNeeded;
  BOOL ok;

  字符 name_buf[MAX_PATH + 1];

  ok = EnumProcessModules (hProcess, DllHandle, 大小 (HMODULE), &cbNeeded);

  如果 (!ok || !cbNeeded)
    跳转 failed;
  DllHandle = (HMODULE *) malloc (cbNeeded);
  如果 (!DllHandle)
    跳转 failed;
  ok = EnumProcessModules (hProcess, DllHandle, cbNeeded, &cbNeeded);
  如果 (!ok)
    {
      free (DllHandle);
      跳转 failed;
    }

  循环 (i = 0; i < cbNeeded / 大小 (HMODULE); i++)
    {
      如果 (!GetModuleInformation (hProcess, DllHandle[i], &mi, 大小 (mi)))
	{
	  free (DllHandle);
	  跳转 failed;
	}

      len = GetModuleFileNameExA (hProcess, DllHandle[i], name_buf, MAX_PATH);
      如果 (len == 0)
	{
	  free (DllHandle);
	  跳转 failed;
	}

      如果 (mi.lpBaseOfDll == BaseAddress)
	{
	  free (DllHandle);
	  返回 strdup (name_buf);
	}
    }

failed:
  返回 NULL;
}
