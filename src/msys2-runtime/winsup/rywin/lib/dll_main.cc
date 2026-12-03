/* dll_main.cc: Provide the DllMain stub that the user can override.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */


#include "winlean.h"

外部 "C"
BOOL APIENTRY DllMain (HINSTANCE hInst, DWORD reason,
		       LPVOID reserved /* Not used. */);

BOOL APIENTRY
DllMain (
	 HINSTANCE hInst /* Library instance handle. */ ,
	 DWORD reason /* Reason this function is being called. */ ,
	 LPVOID reserved /* Not used. */)
{
  开关 (reason)
    {
    情况 DLL_PROCESS_ATTACH:
      中断;

    情况 DLL_PROCESS_DETACH:
      中断;

    情况 DLL_THREAD_ATTACH:
      中断;

    情况 DLL_THREAD_DETACH:
      中断;
    }
  返回 TRUE;
}
