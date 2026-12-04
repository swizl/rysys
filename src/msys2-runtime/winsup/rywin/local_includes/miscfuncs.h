/* miscfuncs.h: Internal functions not having a better home

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef _MISCFUNCS_H
#define _MISCFUNCS_H

#include <dinput.h>

#define likely(X) __builtin_expect (!!(X), 1)
#define unlikely(X) __builtin_expect (!!(X), 0)

/* Check for Alt+Numpad keys in a console input record.  These are used to
   enter codepoints not available in the current keyboard layout  For details
   see http://www.fileformat.info/tip/microsoft/enter_unicode.htm */
静态 内联 布尔类型
is_alt_numpad_key (PINPUT_RECORD pirec)
{
  /* Remove lock key state from ControlKeyState.  Do not remove enhanced key
     state since it helps to distinguish between cursor (EK) and numpad keys
     (non-EK). */
  DWORD ctrl_state = pirec->Event.KeyEvent.dwControlKeyState
		     & ~(CAPSLOCK_ON | NUMLOCK_ON | SCROLLLOCK_ON);

  返回 pirec->Event.KeyEvent.uChar.UnicodeChar == 0
	 && ctrl_state == LEFT_ALT_PRESSED
	 && pirec->Event.KeyEvent.wVirtualScanCode >= DIK_NUMPAD7
	 && pirec->Event.KeyEvent.wVirtualScanCode <= DIK_NUMPAD0
	 && pirec->Event.KeyEvent.wVirtualScanCode != DIK_SUBTRACT;
}

/* Event for left Alt, with a non-zero character, comes from Alt+Numpad
   key sequence. e.g. <left-alt> 233 => &eacute;  This is typically handled
   as the key up event after releasing the Alt key. */
静态 内联 布尔类型
is_alt_numpad_event (PINPUT_RECORD pirec)
{
  返回 pirec->Event.KeyEvent.uChar.UnicodeChar != 0
	 && pirec->Event.KeyEvent.wVirtualKeyCode == VK_MENU
	 && pirec->Event.KeyEvent.wVirtualScanCode == 0x38;
}

整数 winprio_to_nice (DWORD prio, 布尔类型 batch = 假);
DWORD nice_to_winprio (整数 &nice, 布尔类型 batch = 假);
整数 winprio_to_schedprio (DWORD prio);
DWORD schedprio_to_winprio (整数 schedprio);
布尔类型 set_and_check_winprio (HANDLE proc, DWORD prio, 布尔类型 set = 真);

布尔类型 create_pipe (PHANDLE, PHANDLE, LPSECURITY_ATTRIBUTES, DWORD);

BOOL CreatePipeOverlapped (PHANDLE read_handle, PHANDLE write_handle,
			   LPSECURITY_ATTRIBUTES sa);
BOOL ReadPipeOverlapped (HANDLE h, PVOID buf, DWORD len,
			 LPDWORD ret_len, DWORD timeout);
BOOL WritePipeOverlapped (HANDLE h, LPCVOID buf, DWORD len,
			  LPDWORD ret_len, DWORD timeout);

/* class for per-line reading using native functions.  The caller provides
   the file as an POBJECT_ATTRIBUTES, and the buffer space. */
类 NT_readline
{
  HANDLE fh;
  PCHAR buf;
  PCHAR got;
  PCHAR end;
  ULONG buflen;
  ULONG len;
  ULONG line;
公开:
  NT_readline () : fh (NULL) {}
  布尔类型 init (POBJECT_ATTRIBUTES attr, 字符 *buf, ULONG buflen);
  PCHAR gets ();
  空 close () { 如果 (fh) NtClose (fh); fh = NULL; }
  ~NT_readline () { close (); }
};

外部 "C" 空 yield ();

空 backslashify (常量 字符 *, 字符 *, 布尔类型);
空 slashify (常量 字符 *, 字符 *, 布尔类型);
#define isslash(c) ((c) == '/')

size_t string_split_delimited (字符 * string, 字符 delimiter);

外部 空 transform_chars (PWCHAR, PWCHAR);
外部 内联 空
transform_chars (PUNICODE_STRING upath, USHORT start_idx)
{
  transform_chars (upath->Buffer + start_idx,
		   upath->Buffer + upath->Length / 大小 (WCHAR) - 1);
}

PWCHAR transform_chars_af_unix (PWCHAR, 常量 字符 *, __socklen_t);

/* Get handle count of an object. */
ULONG get_obj_handle_count (HANDLE h);

ssize_t check_iovec (常量 结构体 iovec *, 整数, 布尔类型);
#define check_iovec_for_read(a, b) check_iovec ((a), (b), false)
#define check_iovec_for_write(a, b) check_iovec ((a), (b), true)

空 SetThreadName (DWORD dwThreadID, 常量 字符* threadName);

WORD __get_cpus_per_group (空);
WORD __get_group_count (空);

#endif /*_MISCFUNCS_H*/
