/* cygwin_dll.h

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef __CYGWIN_CYGWIN_DLL_H__
#define __CYGWIN_CYGWIN_DLL_H__

#include <windows.h>

#ifdef __cplusplus
#define CDECL_BEGIN 外部 "C" {
#define CDECL_END }
#else
#define CDECL_BEGIN
#define CDECL_END
#endif

#define DECLARE_CYGWIN_DLL(Entry)					      \
									      \
CDECL_BEGIN								      \
  整数 Entry (HINSTANCE h, DWORD reason, 空 *ptr);	              \
  类型定义 整数 (*mainfunc) (整数, 字符 **, 字符 **);			      \
  外部 PVOID msys_attach_dll (HMODULE, mainfunc);			      \
  外部 空 msys_detach_dll (PVOID);				      \
CDECL_END								      \
									      \
静态 HINSTANCE storedHandle;						      \
静态 DWORD storedReason;						      \
静态 空* storedPtr;							      \
整数 __dynamically_loaded;						      \
									      \
静态 整数 __dllMain (整数 a 属性 ((未使用)),		      \
		      字符 **b 属性 ((未使用)),		      \
		      字符 **c 属性 ((未使用)))		      \
{									      \
  返回 Entry (storedHandle, storedReason, storedPtr);		              \
}									      \
									      \
静态 PVOID dll_index;							      \
									      \
整数 _msys_dll_entry (HINSTANCE h, DWORD reason, 空 *ptr)	      \
{									      \
  整数 ret;								      \
  ret = 1;								      \
									      \
  开关 (reason)							      \
  {									      \
    情况 DLL_PROCESS_ATTACH:						      \
    {									      \
      storedHandle = h;							      \
      storedReason = reason;						      \
      storedPtr = ptr;							      \
      __dynamically_loaded = (ptr == NULL);				      \
      dll_index = msys_attach_dll (h, &__dllMain);			      \
      如果 (dll_index == (PVOID) -1)					      \
	ret = 0;							      \
    }									      \
    中断;								      \
									      \
    情况 DLL_PROCESS_DETACH:						      \
    {									      \
      ret = Entry (h, reason, ptr);					      \
      如果 (ret)								      \
      {									      \
	msys_detach_dll (dll_index);					      \
	dll_index = (PVOID) -1;						      \
      }									      \
    }									      \
    中断;								      \
									      \
    情况 DLL_THREAD_ATTACH:						      \
    {									      \
      ret = Entry (h, reason, ptr);					      \
    }									      \
    中断;								      \
									      \
    情况 DLL_THREAD_DETACH:						      \
    {									      \
      ret = Entry (h, reason, ptr);					      \
    }									      \
    中断;								      \
  }									      \
  返回 ret;								      \
}									      \

#endif /* __CYGWIN_CYGWIN_DLL_H__ */
