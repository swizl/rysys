/* registry.h: shared info for cygwin

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

类 reg_key
{
私有:

  HANDLE key;
  NTSTATUS key_is_invalid;
  DWORD _disposition;

公开:

  reg_key (HKEY toplev, REGSAM access, ...);
  reg_key (布尔类型 isHKLM, REGSAM access, ...);

  空 *运算符 新建 (size_t, 空 *p) {返回 p;}
  空 build_reg (HKEY key, REGSAM access, va_list av);

  布尔类型 error () {返回 key == NULL;}

  DWORD get_dword (PCWSTR, DWORD);
  NTSTATUS get_string (PCWSTR, PWCHAR, size_t, PCWSTR);

  NTSTATUS set_dword (PCWSTR, DWORD);
  NTSTATUS set_string (PCWSTR, PCWSTR);

  布尔类型 created () 常量 {返回 _disposition & REG_CREATED_NEW_KEY;}

  ~reg_key ();
};
