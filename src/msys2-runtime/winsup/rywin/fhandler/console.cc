/* fhandler_console.cc

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include "miscfuncs.h"
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include <ctype.h>
#include <sys/param.h>
#include <sys/cygwin.h>
#include <rywin/kd.h>
#include <unistd.h>
#include "cygerrno.h"
#include "security.h"
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#include "sigproc.h"
#include "pinfo.h"
#include "shared_info.h"
#include "cygtls.h"
#include "tls_pbuf.h"
#include "registry.h"
#include <asm/socket.h>
#include "sync.h"
#include "child_info.h"
#include "cygwait.h"
#include "winf.h"
#include "psapi.h"

/* Don't make this bigger than NT_MAX_PATH as long as the temporary buffer
   is allocated using tmp_pathbuf!!! */
#define CONVERT_LIMIT NT_MAX_PATH

#define ALT_PRESSED (LEFT_ALT_PRESSED | RIGHT_ALT_PRESSED)
#define CTRL_PRESSED (LEFT_CTRL_PRESSED | RIGHT_CTRL_PRESSED)

#define con (shared_console_info[unit]->con)
#define srTop (con.b.srWindow.Top + con.scroll_region.Top)
#define srBottom ((con.scroll_region.Bottom < 0) ? \
		  con.b.srWindow.Bottom : \
		  con.b.srWindow.Top + con.scroll_region.Bottom)
#define con_is_legacy (shared_console_info[unit] && con.is_legacy)

静态 HANDLE NO_COPY shared_info_mutex;
静态 整数 NO_COPY shared_info_state[MAX_CONS_DEV];

#define CONS_THREAD_SYNC "cygcons.thread_sync"
静态 布尔类型 NO_COPY master_thread_started = 假;

常量 无符号 fhandler_console::MAX_WRITE_CHARS = 16384;

fhandler_console::console_state NO_COPY
  *fhandler_console::shared_console_info[MAX_CONS_DEV + 1];

静态 布尔类型 NO_COPY inside_pcon_checked = 假;
静态 布尔类型 NO_COPY inside_pcon = 假;
静态 整数 NO_COPY parent_pty;
静态 HANDLE NO_COPY parent_pty_input_mutex = NULL;

布尔类型 NO_COPY fhandler_console::invisible_console;

/* con_ra is shared in the same process.
   Only one console can exist in a process, therefore, static is suitable. */
静态 结构体 fhandler_base::rabuf_t con_ra;
静态 布尔类型 input_ready;

/* Write pending buffer for ESC sequence handling
   in xterm compatible mode */
静态 宽字符 last_char;

DWORD
fhandler_console::attach_console (DWORD owner, 布尔类型 *err)
{
  DWORD resume_pid = (DWORD) -1;
  如果 (!process_alive (owner))
    返回 resume_pid;
  DWORD attached =
    get_console_process_id (owner, 真, 假, 假);
  如果 (!attached)
    {
      resume_pid =
	get_console_process_id (GetCurrentProcessId (), 假, 假, 假);
      FreeConsole ();
      BOOL r = AttachConsole (owner);
      如果 (!r)
	{
	  如果 (resume_pid)
	    AttachConsole (resume_pid);
	  如果 (err)
	    *err = 真;
	  返回 (DWORD) -1;
	}
    }
  返回 resume_pid;
}

空
fhandler_console::detach_console (DWORD resume_pid, DWORD owner)
{
  如果 (resume_pid == (DWORD) -1)
    返回;
  如果 (resume_pid)
    {
      FreeConsole ();
      AttachConsole (resume_pid);
    }
  否则 如果 (GetCurrentProcessId () != owner)
    FreeConsole ();
}

DWORD
fhandler_console::get_owner ()
{
  返回 con.owner;
}

/* simple helper class to accumulate output in a buffer
   and send that to the console on request: */
静态 类 write_pending_buffer
{
私有:
  静态 常量 size_t WPBUF_LEN = 256u;
  字符 buf[WPBUF_LEN];
  size_t ixput;
公开:
  空 init ()
  {
    empty ();
  }
  内联 空 put (HANDLE output_handle, DWORD owner, 字符 x)
  {
    如果 (ixput == WPBUF_LEN)
      send (output_handle, owner);
    buf[ixput++] = x;
  }
  内联 空 empty () { ixput = 0u; }
  内联 空 send (HANDLE output_handle, DWORD owner)
  {
    如果 (!output_handle)
      {
	empty ();
	返回;
      }
    mbtowc_p f_mbtowc =
      (__MBTOWC == __ascii_mbtowc) ? __utf8_mbtowc : __MBTOWC;
    宽字符 bufw[WPBUF_LEN];
    DWORD len = 0;
    mbstate_t ps;
    memset (&ps, 0, 大小 (ps));
    字符 *p = buf;
    当 (ixput)
      {
	整数 bytes = f_mbtowc (_REENT, bufw + len, p, ixput, &ps);
	如果 (bytes < 0)
	  {
	    如果 ((size_t) ps.__count < ixput)
	      { /* Discard one byte and retry. */
		p++;
		ixput--;
		memset (&ps, 0, 大小 (ps));
		继续;
	      }
	    /* Halfway through the multibyte char. */
	    memmove (buf, p, ixput);
	    中断;
	  }
	否则
	  {
	    len++;
	    p += bytes;
	    ixput -= bytes;
	  }
      }
    acquire_attach_mutex (mutex_timeout);
    DWORD resume_pid = fhandler_console::attach_console (owner);
    WriteConsoleW (output_handle, bufw, len, NULL, 0);
    fhandler_console::detach_console (resume_pid, owner);
    release_attach_mutex ();
  }
} wpbuf;

空
fhandler_console::wpbuf_put (字符 c)
{
  wpbuf.put (get_output_handle (), con.owner, c);
}

空
fhandler_console::wpbuf_send ()
{
  wpbuf.send (get_output_handle (), con.owner);
}

静态 空
鸣响 ()
{
  常量 WCHAR ding[] = L"\\media\\ding.wav";
  reg_key r (HKEY_CURRENT_USER, KEY_ALL_ACCESS, L"AppEvents", L"Schemes",
	     L"Apps", L".Default", L".Default", L".Current", NULL);
  如果 (r.created ())
    {
      tmp_pathbuf tp;

      PWCHAR ding_path = tp.w_get ();
      wcpcpy (wcpcpy (ding_path, windows_directory), ding);
      r.set_string (L"", ding_path);
    }
  MessageBeep (MB_OK);
}

fhandler_console::console_state *
fhandler_console::open_shared_console (HWND hw, HANDLE& h, 布尔类型& created)
{
  宽字符 namebuf[(大小 "XXXXXXXXXXXXXXXXXX-consNNNNNNNNNN")];
  __small_swprintf (namebuf, L"%S-cons%p", &cygheap->installation_key, hw);

  shared_locations m = created ? SH_SHARED_CONSOLE : SH_JUSTOPEN;
  console_state *res = (console_state *)
    open_shared (namebuf, 0, h, 大小 (console_state), m, created);
  如果 (m == SH_SHARED_CONSOLE)
    cygheap->shared_regions.console_shared_addr = res;
  返回 res;
}

fhandler_console::console_unit::console_unit (整数 n0, HANDLE *input_mutex) :
  n (-1)
{
  字符 buf[MAX_PATH];
  循环 (整数 i = max(0, n0); i < MAX_CONS_DEV; i++)
    {
      shared_name (buf, "cygcons.input.mutex", i);
      SetLastError (ERROR_SUCCESS);
      HANDLE input_mutex0 = CreateMutex (&sec_none, FALSE, buf);
      DWORD err = GetLastError ();
      如果 (err == ERROR_ALREADY_EXISTS || err == ERROR_ACCESS_DENIED)
	{
	  如果 (n0 >= 0)
	    n = i;
	}
      否则 如果 (n0 == CONS_SCAN_UNUSED)
	{
	  n = i;
	  如果 (input_mutex)
	    *input_mutex = input_mutex0;
	  中断;
	}
      如果 (input_mutex0)
	CloseHandle (input_mutex0);
      如果 (n0 >= 0)
	中断;
    }
  如果 (n0 == CONS_SCAN_UNUSED && n < 0)
    {
      __small_sprintf (buf, "console device allocation failure - "
		       "too many consoles in use, max consoles is %d",
		       MAX_CONS_DEV);
      api_fatal (buf);
    }
}

fhandler_console::console_unit::运算符 console_state * () 常量
{
  如果 (n < 0 || n >= MAX_CONS_DEV)
    返回 NULL;
  HANDLE h = NULL;
  fhandler_console::console_state *cs;
  HWND hw = cygwin_shared->cons_hwnd[n];
  如果 ((cs = fhandler_console::open_shared_console (hw, h)))
    CloseHandle (h);
  返回 cs;
}

静态 DWORD
cons_master_thread (VOID *arg)
{
  fhandler_console *fh = (fhandler_console *) arg;
  tty *ttyp = (tty *) fh->tc ();
  fhandler_console::handle_set_t handle_set;
  fh->get_duplicated_handle_set (&handle_set);
  HANDLE thread_sync_event;
  如果 (DuplicateHandle (GetCurrentProcess (), fh->thread_sync_event,
		       GetCurrentProcess (), &thread_sync_event,
		       0, FALSE, DUPLICATE_SAME_ACCESS))
    {
      SetEvent (thread_sync_event);
      master_thread_started = 真;
      /* Do not touch class members after here because the class instance
	 may have been destroyed. */
      fhandler_console::cons_master_thread (&handle_set, ttyp);
      fhandler_console::close_handle_set (&handle_set);
      SetEvent (thread_sync_event);
      CloseHandle (thread_sync_event);
      master_thread_started = 假;
    }
  否则
    debug_printf ("cons_master_thread not started because thread_sync_event "
		  "could not be duplicated %08x", GetLastError ());
  返回 0;
}

/* Compare two INPUT_RECORD sequences */
静态 内联 布尔类型
输入记录相等 (常量 INPUT_RECORD *a, 常量 INPUT_RECORD *b, DWORD n)
{
  循环 (DWORD i = 0; i < n; i++)
    {
      如果 (a[i].EventType != b[i].EventType)
	返回 假;
      否则 如果 (a[i].EventType == KEY_EVENT)
	{ /* wVirtualKeyCode, wVirtualScanCode and dwControlKeyState
	     of the readback key event may be different from that of
	     written event. Therefore they are ignored. */
	  常量 KEY_EVENT_RECORD *ak = &a[i].Event.KeyEvent;
	  常量 KEY_EVENT_RECORD *bk = &b[i].Event.KeyEvent;
	  WCHAR c1 = ak->uChar.UnicodeChar;
	  WCHAR c2 = bk->uChar.UnicodeChar;
	  如果 (inside_pcon)
	    {
	      /* Workaround for pseudo console in Windows 11 */
	      如果 (c1 == 8) /* Ctrl-H */
		c1 = 127; /* Backspace */
	      如果 (c2 == 8) /* Ctrl-H */
		c2 = 127; /* Backspace */
	    }
	  /* On Windows 11, conhost normalizes wRepeatCount from 0 to 1
	     on readback. Treat them as equivalent for comparison. */
	  WORD r1 = ak->wRepeatCount;
	  WORD r2 = bk->wRepeatCount;
	  如果 (r1 == 0)
	    r1 = 1;
	  如果 (r2 == 0)
	    r2 = 1;
	  如果 (ak->bKeyDown != bk->bKeyDown
	      || c1 != c2
	      || r1 != r2)
	    返回 假;
	}
      否则 如果 (a[i].EventType == MOUSE_EVENT)
	{
	  常量 MOUSE_EVENT_RECORD *am = &a[i].Event.MouseEvent;
	  常量 MOUSE_EVENT_RECORD *bm = &b[i].Event.MouseEvent;
	  如果 (am->dwMousePosition.X != bm->dwMousePosition.X
	      || am->dwMousePosition.Y != bm->dwMousePosition.Y
	      || am->dwButtonState != bm->dwButtonState
	      || am->dwControlKeyState != bm->dwControlKeyState
	      || am->dwEventFlags != bm->dwEventFlags)
	    返回 假;
	}
      否则 如果 (a[i].EventType == WINDOW_BUFFER_SIZE_EVENT)
	{
	  常量 WINDOW_BUFFER_SIZE_RECORD
	    *aw = &a[i].Event.WindowBufferSizeEvent;
	  常量 WINDOW_BUFFER_SIZE_RECORD
	    *bw = &b[i].Event.WindowBufferSizeEvent;
	  如果 (aw->dwSize.X != bw->dwSize.X
	      || aw->dwSize.Y != bw->dwSize.Y)
	    返回 假;
	}
      否则 如果 (a[i].EventType == MENU_EVENT)
	{
	  常量 MENU_EVENT_RECORD *am = &a[i].Event.MenuEvent;
	  常量 MENU_EVENT_RECORD *bm = &b[i].Event.MenuEvent;
	  如果 (am->dwCommandId != bm->dwCommandId)
	    返回 假;
	}
      否则 如果 (a[i].EventType == FOCUS_EVENT)
	{
	  常量 FOCUS_EVENT_RECORD *af = &a[i].Event.FocusEvent;
	  常量 FOCUS_EVENT_RECORD *bf = &b[i].Event.FocusEvent;
	  如果 (af->bSetFocus != bf->bSetFocus)
	    返回 假;
	}
    }
  返回 真;
}

/* This thread processes signals derived from input messages.
   Without this thread, those signals can be handled only when
   the process calls read() or select(). This thread reads input
   records, processes signals and removes corresponding record.
   The other input records are kept back for read() or select(). */
空
fhandler_console::cons_master_thread (handle_set_t *p, tty *ttyp)
{
  常量 _minor_t unit = p->unit;
  常量 整数 additional_space = 128; /* Possible max number of incoming events
				       during the process. Additional space
				       should be left for writeback fix. */
  DWORD inrec_size = INREC_SIZE + additional_space;
  INPUT_RECORD *input_rec =
    (INPUT_RECORD *) malloc (inrec_size * 大小 (INPUT_RECORD));
  INPUT_RECORD *input_tmp =
    (INPUT_RECORD *) malloc (inrec_size * 大小 (INPUT_RECORD));

  如果 (!input_rec || !input_tmp)
    { /* Cannot continue */
      free (input_rec);
      free (input_tmp);
      返回;
    }

  结构体 m
  {
    内联 静态 size_t bytes (size_t n)
      {
	返回 大小 (INPUT_RECORD) * n;
      }
  };
  termios &ti = ttyp->ti;
  当 (con.owner == GetCurrentProcessId ())
    {
      DWORD total_read, n, i;

      如果 (con.disable_master_thread)
	{
	  con.master_thread_suspended = 真;
	  cygwait (40);
	  继续;
	}
      如果 (con.need_win32_input_mode_fix)
	{
	  con.master_thread_suspended = 假;
	  cygwait (40);
	  继续;
	}

      acquire_attach_mutex (mutex_timeout);
      GetNumberOfConsoleInputEvents (p->input_handle, &total_read);
      release_attach_mutex ();
      如果 (total_read > INREC_SIZE)
	{
	  cygwait (40);
	  acquire_attach_mutex (mutex_timeout);
	  GetNumberOfConsoleInputEvents (p->input_handle, &n);
	  release_attach_mutex ();
	  如果 (n < total_read)
	    {
	      /* read() seems to be called. Process special keys
		 in process_input_message (). */
	      con.master_thread_suspended = 真;
	      继续;
	    }
	  total_read = n;
	}
      con.master_thread_suspended = 假;
      如果 (total_read + additional_space > inrec_size)
	{
	  DWORD new_inrec_size = total_read + additional_space;
	  INPUT_RECORD *new_input_rec = (INPUT_RECORD *)
	    realloc (input_rec, m::bytes (new_inrec_size));
	  如果 (new_input_rec)
	    input_rec = new_input_rec;
	  INPUT_RECORD *new_input_tmp = (INPUT_RECORD *)
	    realloc (input_tmp, m::bytes (new_inrec_size));
	  如果 (new_input_tmp)
	    input_tmp = new_input_tmp;
	  如果 (new_input_rec && new_input_tmp)
	    inrec_size = new_inrec_size;
	}

      WaitForSingleObject (p->input_mutex, mutex_timeout);
      /* Ensure accessing input record is not disabled. */
      如果 (con.disable_master_thread)
	{
	  ReleaseMutex (p->input_mutex);
	  继续;
	}
      total_read = 0;
      如果 (inside_pcon && parent_pty_input_mutex)
	WaitForSingleObject (parent_pty_input_mutex, mutex_timeout);
      开关 (cygwait (p->input_handle, (DWORD) 0))
	{
	情况 WAIT_OBJECT_0:
	  acquire_attach_mutex (mutex_timeout);
	  total_read = 0;
	  当 (cygwait (p->input_handle, (DWORD) 0) == WAIT_OBJECT_0
		 && total_read < inrec_size)
	    {
	      DWORD len;
	      ReadConsoleInputW (p->input_handle, input_rec + total_read,
				 min (inrec_size - total_read, inrec_size),
				 &len);
	      total_read += len;
	    }
	  release_attach_mutex ();
	  中断;
	情况 WAIT_TIMEOUT:
	  con.num_processed = 0;
	情况 WAIT_SIGNALED:
	情况 WAIT_CANCELED:
	  中断;
	默认: /* Error */
	  free (input_rec);
	  free (input_tmp);
	  如果 (inside_pcon && parent_pty_input_mutex)
	    ReleaseMutex (parent_pty_input_mutex);
	  ReleaseMutex (p->input_mutex);
	  返回;
	}
      /* If ENABLE_VIRTUAL_TERMINAL_INPUT is not set, changing
	 window height does not generate WINDOW_BUFFER_SIZE_EVENT.
	 Therefore, check windows size every time here. */
      如果 (!wincap.has_con_24bit_colors () || con_is_legacy)
	{
	  SHORT y = con.dwWinSize.Y;
	  SHORT x = con.dwWinSize.X;
	  con.fillin (p->output_handle);
	  如果 (y != con.dwWinSize.Y || x != con.dwWinSize.X)
	    {
	      con.scroll_region.Top = 0;
	      con.scroll_region.Bottom = -1;
	      ttyp->kill_pgrp (SIGWINCH);
	    }
	}
      循环 (i = con.num_processed; i < total_read; i++)
	{
	  宽字符 wc;
	  字符 c;
	  布尔类型 processed = 假;
	  开关 (input_rec[i].EventType)
	    {
	    情况 KEY_EVENT:
	      如果 (!input_rec[i].Event.KeyEvent.bKeyDown)
		继续;
	      wc = input_rec[i].Event.KeyEvent.uChar.UnicodeChar;
	      如果 (!wc || (wint_t) wc >= 0x80)
		继续;
	      c = (字符) wc;
	      开关 (process_sigs (c, ttyp, NULL))
		{
		情况 signalled:
		情况 not_signalled_but_done:
		情况 done_with_debugger:
		  processed = 真;
		  ttyp->output_stopped = 假;
		  如果 (ti.c_lflag & NOFLSH)
		    跳转 remove_record;
		  con.num_processed = 0;
		  跳转 skip_writeback;
		默认: /* not signalled */
		  中断;
		}
	      processed = process_stop_start (c, ttyp);
	      中断;
	    情况 WINDOW_BUFFER_SIZE_EVENT:
	      SHORT y = con.dwWinSize.Y;
	      SHORT x = con.dwWinSize.X;
	      con.fillin (p->output_handle);
	      如果 (y != con.dwWinSize.Y || x != con.dwWinSize.X)
		{
		  con.scroll_region.Top = 0;
		  con.scroll_region.Bottom = -1;
		  如果 (wincap.has_con_24bit_colors () && !con_is_legacy
		      && wincap.has_con_broken_tabs ())
		    fix_tab_position (p->output_handle, con.owner);
		  ttyp->kill_pgrp (SIGWINCH);
		}
	      processed = 真;
	      中断;
	    }
remove_record:
	  如果 (processed)
	    { /* Remove corresponding record. */
	      如果 (total_read > i + 1)
		memmove (input_rec + i, input_rec + i + 1,
			 m::bytes (total_read - i - 1));
	      total_read--;
	      i--;
	    }
	}
      con.num_processed = total_read;
      如果 (total_read)
	{
	  做
	    {
	      /* Writeback input records other than interrupt. */
	      acquire_attach_mutex (mutex_timeout);
	      n = 0;
	      当 (n < total_read)
		{
		  DWORD len;
		  WriteConsoleInputW (p->input_handle, input_rec + n,
				      min (total_read - n, inrec_size), &len);
		  n += len;
		}
	      release_attach_mutex ();

	      acquire_attach_mutex (mutex_timeout);
	      GetNumberOfConsoleInputEvents (p->input_handle, &n);
	      release_attach_mutex ();
	      如果 (n + additional_space > inrec_size)
		{
		  DWORD new_inrec_size = n + additional_space;
		  INPUT_RECORD *new_input_rec = (INPUT_RECORD *)
		    realloc (input_rec, m::bytes (new_inrec_size));
		  如果 (new_input_rec)
		    input_rec = new_input_rec;
		  INPUT_RECORD *new_input_tmp = (INPUT_RECORD *)
		    realloc (input_tmp, m::bytes (new_inrec_size));
		  如果 (new_input_tmp)
		    input_tmp = new_input_tmp;
		  如果 (new_input_rec && new_input_tmp)
		    inrec_size = new_inrec_size;
		}

	      /* Check if writeback was successfull. */
	      acquire_attach_mutex (mutex_timeout);
	      PeekConsoleInputW (p->input_handle, input_tmp, inrec_size, &n);
	      release_attach_mutex ();
	      如果 (n < min (total_read, inrec_size))
		中断; /* Someone has read input without acquiring
			  input_mutex. ConEmu cygwin-connector? */
	      如果 (输入记录相等 (input_rec, input_tmp,
			    min (total_read, inrec_size)))
		中断; /* OK */
	      /* Try to fix */
	      acquire_attach_mutex (mutex_timeout);
	      n = 0;
	      当 (cygwait (p->input_handle, (DWORD) 0) == WAIT_OBJECT_0
		     && n < inrec_size)
		{
		  DWORD len;
		  ReadConsoleInputW (p->input_handle, input_tmp + n,
				     min (inrec_size - n, inrec_size), &len);
		  n += len;
		}
	      release_attach_mutex ();
	      布尔类型 fixed = 假;
	      循环 (DWORD ofs = n - total_read; ofs > 0; ofs--)
		{
		  如果 (输入记录相等 (input_rec, input_tmp + ofs, total_read))
		    {
		      memcpy (input_rec + total_read, input_tmp,
			      m::bytes (ofs));
		      memcpy (input_rec + total_read + ofs,
			      input_tmp + total_read + ofs,
			      m::bytes (n - ofs - total_read));
		      fixed = 真;
		      中断;
		    }
		}
	      如果 (!fixed)
		{
		  循环 (DWORD i = 0, j = 0; j < n; j++)
		    如果 (i == total_read
			|| !输入记录相等 (input_rec + i, input_tmp + j, 1))
		      {
			如果 (total_read + j - i >= n)
			  { /* Something is wrong. Giving up. */
			    acquire_attach_mutex (mutex_timeout);
			    DWORD l = 0;
			    当 (l < n)
			      {
				DWORD len;
				WriteConsoleInputW (p->input_handle,
						    input_tmp + l,
						    min (n - l, inrec_size),
						    &len);
				l += len;
			      }
			    release_attach_mutex ();
			    跳转 skip_writeback;
			  }
			input_rec[total_read + j - i] = input_tmp[j];
		      }
		    否则
		      i++;
		}
	      total_read = n;
	    }
	  当 (真);
	}
skip_writeback:
      如果 (inside_pcon && parent_pty_input_mutex)
	ReleaseMutex (parent_pty_input_mutex);
      ReleaseMutex (p->input_mutex);
      cygwait (40);
    }
  free (input_rec);
  free (input_tmp);
}

布尔类型
fhandler_console::set_unit ()
{
  布尔类型 created = 假;
  fh_devices devset;
  lock_ttys here;
  HWND me;
  fh_devices this_unit = dev ();
  布尔类型 generic_console =
    this_unit == FH_CONSOLE || this_unit == FH_CONIN || this_unit == FH_CONOUT;
  如果 (!generic_console && this_unit != FH_TTY)
    unit = get_minor ();
  否则 如果 (myself->ctty != CTTY_UNINITIALIZED)
    unit = device::minor (myself->ctty);

  如果 (!shared_info_mutex)
    shared_info_mutex = CreateMutex (&sec_none_nih, FALSE, NULL);

  WaitForSingleObject (shared_info_mutex, INFINITE);

  如果 (shared_console_info[unit])
    ; /* Do nothing */
  否则 如果 (generic_console
	   && myself->ctty != CTTY_UNINITIALIZED && !iscons_dev (myself->ctty))
    devset = FH_ERROR;
  否则
    {
      如果 (!generic_console && (dev_t) myself->ctty != get_device ())
	{
	  shared_console_info[unit] = console_unit (unit);
	  shared_info_state[unit]++;
	}
      如果 (generic_console || !shared_console_info[unit])
	{
	  me = GetConsoleWindow ();
	  如果 (!me)
	    devset = FH_ERROR;
	  否则
	    {
	      created = 真;
	      fhandler_console::console_state *cs =
		open_shared_console (me, cygheap->console_h, created);
	      shared_info_state[unit]++;
	      ProtectHandleINH (cygheap->console_h);
	      如果 (created)
		{
		  unit = console_unit (CONS_SCAN_UNUSED, &input_mutex);
		  cygwin_shared->cons_hwnd[unit] = me;
		  cs->tty_min_state.setntty (DEV_CONS_MAJOR, unit);
		}
	      否则
		unit = device::minor (cs->tty_min_state.ntty);
	      shared_console_info[unit] = cs;
	      如果 (created)
		con.owner = GetCurrentProcessId ();
	    }
	}
    }
  ReleaseMutex (shared_info_mutex);

  如果 (shared_console_info[unit])
    {
      devset = (fh_devices) shared_console_info[unit]->tty_min_state.getntty ();
      _tc = &(shared_console_info[unit]->tty_min_state);
    }

  dev ().parse (devset);
  如果 (devset != FH_ERROR)
    pc.file_attributes (FILE_ATTRIBUTE_NORMAL);
  否则
    {
      _tc = NULL;
      set_handle (NULL);
      set_output_handle (NULL);
      created = 假;
    }
  返回 created;
}

/* Allocate and initialize the shared record for the current console. */
空
fhandler_console::setup ()
{
  如果 (set_unit ())
    {
      con.scroll_region.Bottom = -1;
      con.dwLastCursorPosition.X = -1;
      con.dwLastCursorPosition.Y = -1;
      con.dwLastMousePosition.X = -1;
      con.dwLastMousePosition.Y = -1;
      con.savex = con.savey = -1;
      con.screen_alternated = 假;
      con.dwLastButtonState = 0;	/* none pressed */
      con.last_button_code = 3;	/* released */
      con.underline_color = FOREGROUND_GREEN | FOREGROUND_BLUE;
      con.dim_color = FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE;
      con.meta_mask = LEFT_ALT_PRESSED;
      /* Set the mask that determines if an input keystroke is modified by
	 META.  We set this based on the keyboard layout language loaded
	 for the current thread.  The left <ALT> key always generates
	 META, but the right <ALT> key only generates META if we are using
	 an English keyboard because many "international" keyboards
	 replace common shell symbols ('[', '{', etc.) with accented
	 language-specific characters (umlaut, accent grave, etc.).  On
	 these keyboards right <ALT> (called AltGr) is used to produce the
	 shell symbols and should not be interpreted as META. */
      如果 (PRIMARYLANGID (LOWORD (GetKeyboardLayout (0))) == LANG_ENGLISH)
	con.meta_mask |= RIGHT_ALT_PRESSED;
      con.set_default_attr ();
      con.backspace_keycode = CERASE;
      con.cons_rapoi = NULL;
      shared_console_info[unit]->tty_min_state.is_console = 真;
      con.cursor_key_app_mode = 假;
      con.disable_master_thread = 真;
      con.master_thread_suspended = 假;
      con.num_processed = 0;
      con.curr_input_mode = tty::restore;
      con.curr_output_mode = tty::restore;
      con.need_win32_input_mode_fix = 假;
      con.is_processed_input = 假;
    }
}

字符 *&
fhandler_console::rabuf ()
{
  返回 con_ra.rabuf;
}

size_t &
fhandler_console::ralen ()
{
  返回 con_ra.ralen;
}

size_t &
fhandler_console::raixget ()
{
  返回 con_ra.raixget;
}

size_t &
fhandler_console::raixput ()
{
  返回 con_ra.raixput;
}

size_t &
fhandler_console::rabuflen ()
{
  返回 con_ra.rabuflen;
}

静态 DWORD prev_input_mode_backup;
静态 DWORD prev_output_mode_backup;

/* Even under cons_mode_mutex, only need_win32_input_mode_fix can be
   modified by another thread. This function sets or clears the
   ENABLE_PROCESSED_INPUT flag to reflect the current value of
   need_win32_input_mode_fix. */
空
fhandler_console::fix_input_mode_if_necessary ()
{
  WaitForSingleObject (cons_mode_mutex, mutex_timeout);
  如果 (con.curr_input_mode != tty::cygwin)
    {
      ReleaseMutex (cons_mode_mutex);
      返回;
    }
  布尔类型 need_processed_input =
    con.master_thread_suspended || con.disable_master_thread
    || con.need_win32_input_mode_fix || master_thread_unavailable (unit);
  如果 (need_processed_input == con.is_processed_input)
    {
      ReleaseMutex (cons_mode_mutex);
      返回;
    }
  WaitForSingleObject (input_mutex, mutex_timeout);
  acquire_attach_mutex (mutex_timeout);
  DWORD resume_pid = attach_console (con.owner);
  DWORD flags;
  GetConsoleMode (get_handle (), &flags);
  如果 (need_processed_input)
    flags |= ENABLE_PROCESSED_INPUT;
  否则
    flags &= ~ENABLE_PROCESSED_INPUT;
  如果 (need_processed_input)
    con.is_processed_input = 真;
  SetConsoleMode (get_handle (), flags);
  如果 (!need_processed_input)
    con.is_processed_input = 假;
  detach_console (resume_pid, con.owner);
  release_attach_mutex ();
  ReleaseMutex (input_mutex);
  ReleaseMutex (cons_mode_mutex);
}

/* The function set_{in,out}put_mode() should be static so that they
   can be called even after the fhandler_console instance is deleted. */
空
fhandler_console::set_input_mode (tty::cons_mode m, 常量 termios *t,
				  常量 handle_set_t *p)
{
  常量 _minor_t unit = p->unit;
  DWORD oflags;
  布尔类型 need_processed_input = 假;
  WaitForSingleObject (p->input_mutex, mutex_timeout);
  acquire_attach_mutex (mutex_timeout);
  DWORD resume_pid = attach_console (con.owner);
  GetConsoleMode (p->input_handle, &oflags);
  DWORD flags = oflags
    & (ENABLE_EXTENDED_FLAGS | ENABLE_INSERT_MODE | ENABLE_QUICK_EDIT_MODE);
  开关 (m)
    {
    情况 tty::restore:
      flags = con.prev_input_mode;
      con.prev_input_mode = prev_input_mode_backup;
      中断;
    情况 tty::cygwin:
      flags |= ENABLE_WINDOW_INPUT;
      need_processed_input =
	con.master_thread_suspended || con.disable_master_thread
	|| con.need_win32_input_mode_fix || master_thread_unavailable (unit);
      如果 (need_processed_input)
	flags |= ENABLE_PROCESSED_INPUT;
      如果 (wincap.has_con_24bit_colors () && !con_is_legacy)
	flags |= ENABLE_VIRTUAL_TERMINAL_INPUT;
      否则
	flags |= ENABLE_MOUSE_INPUT;
      中断;
    情况 tty::native:
      如果 (t->c_lflag & ECHO)
	flags |= ENABLE_ECHO_INPUT;
      如果 (t->c_lflag & ICANON)
	flags |= ENABLE_LINE_INPUT;
      如果 (flags & ENABLE_ECHO_INPUT && !(flags & ENABLE_LINE_INPUT))
	/* This is illegal, so turn off the echo here, and fake it
	   when we read the characters */
	flags &= ~ENABLE_ECHO_INPUT;
      如果 (t->c_lflag & ISIG)
	flags |= ENABLE_PROCESSED_INPUT;
      中断;
    }
  con.curr_input_mode = m;
  如果 (flags & ENABLE_PROCESSED_INPUT)
    con.is_processed_input = 真;
  SetConsoleMode (p->input_handle, flags);
  如果 (!(flags & ENABLE_PROCESSED_INPUT))
    con.is_processed_input = 假;
  如果 (!(oflags & ENABLE_VIRTUAL_TERMINAL_INPUT)
      && (flags & ENABLE_VIRTUAL_TERMINAL_INPUT)
      && con.cursor_key_app_mode)
    { /* Restore DECCKM */
      set_output_mode (tty::cygwin, t, p);
      WriteConsoleW (p->output_handle, L"\033[?1h", 5, NULL, 0);
    }
  detach_console (resume_pid, con.owner);
  release_attach_mutex ();
  ReleaseMutex (p->input_mutex);
}

空
fhandler_console::set_output_mode (tty::cons_mode m, 常量 termios *t,
				   常量 handle_set_t *p)
{
  常量 _minor_t unit = p->unit;
  DWORD flags = ENABLE_PROCESSED_OUTPUT | ENABLE_WRAP_AT_EOL_OUTPUT;
  如果 (con.orig_virtual_terminal_processing_mode)
    flags |= ENABLE_VIRTUAL_TERMINAL_PROCESSING;
  WaitForSingleObject (p->output_mutex, mutex_timeout);
  开关 (m)
    {
    情况 tty::restore:
      flags = con.prev_output_mode;
      con.prev_output_mode = prev_output_mode_backup;
      中断;
    情况 tty::cygwin:
      如果 (wincap.has_con_24bit_colors () && !con_is_legacy)
	flags |= ENABLE_VIRTUAL_TERMINAL_PROCESSING;
      fallthrough;
    情况 tty::native:
      如果 (wincap.has_con_24bit_colors () && !con_is_legacy
	  && (!(t->c_oflag & OPOST) || !(t->c_oflag & ONLCR)))
	flags |= DISABLE_NEWLINE_AUTO_RETURN;
      中断;
    }
  con.curr_output_mode = m;
  acquire_attach_mutex (mutex_timeout);
  DWORD resume_pid = attach_console (con.owner);
  SetConsoleMode (p->output_handle, flags);
  detach_console (resume_pid, con.owner);
  release_attach_mutex ();
  ReleaseMutex (p->output_mutex);
}

空
fhandler_console::setup_for_non_cygwin_app ()
{
  /* Setting-up console mode for non-cygwin app. */
  /* If conmode is set to tty::native for non-cygwin apps
     in background, tty settings of the shell is reflected
     to the console mode of the app. So, do not change the
     console mode. */
  如果 (get_ttyp ()->getpgid () == myself->pgid)
    {
      WaitForSingleObject (cons_mode_mutex, mutex_timeout);
      set_disable_master_thread (真, 这个);
      set_input_mode (tty::native, &tc ()->ti, get_handle_set ());
      set_output_mode (tty::native, &tc ()->ti, get_handle_set ());
      ReleaseMutex (cons_mode_mutex);
    }
}

/* Return values
   0: not exist
   1: exist
  -1: error */
整数
fhandler_console::active_non_cygwin_apps_exist (pid_t pgid)
{
  tmp_pathbuf tp;
  DWORD *list = (DWORD *) tp.c_get ();
  常量 DWORD buf_size = NT_MAX_PATH / 大小 (DWORD);

  DWORD buf_size1 = 1;
  DWORD num;
  /* The buffer of too large size does not seem to be expected by new condrv.
     https://github.com/microsoft/terminal/issues/18264#issuecomment-2515448548
     Use the minimum buffer size in the loop. */
  当 ((num = GetConsoleProcessList (list, buf_size1)) > buf_size1)
    {
      如果 (num > buf_size)
	返回 -1;
      buf_size1 = num;
    }
  如果 (num == 0)
    返回 -1;

  /* Last one is the oldest. */
  /* https://github.com/microsoft/terminal/issues/95 */
  /* Assuming that newer processes are more likely to be non-cygwin. */
  循环 (DWORD i = 0; i < num; i++)
    {
      DWORD my_pid = myself->exec_dwProcessId ? : myself->dwProcessId;
      如果 (list[i] == my_pid)
	继续;
      pid_t pid = cygwin_pid (list[i]);
      如果 (pid == 0)
	继续;
      pinfo p (pid);
      如果 (!!p && p->pgid == pgid && ISSTATE (p, PID_NOTCYGWIN))
	返回 1;
    }
  返回 0;
}

空
fhandler_console::cleanup_for_non_cygwin_app (handle_set_t *p)
{
  常量 _minor_t unit = p->unit;
  pid_t pgid = shared_console_info[unit] ?
    shared_console_info[unit]->tty_min_state.getpgid () : 0;

  WaitForSingleObject (p->cons_mode_mutex, mutex_timeout);
  tty::cons_mode conmode = cons_mode_on_close (p);
  如果 (con.curr_input_mode == conmode && con.curr_output_mode == conmode
      && con.disable_master_thread == (con.owner == GetCurrentProcessId ()))
    {
      ReleaseMutex (p->cons_mode_mutex);
      返回;
    }
  开关 (active_non_cygwin_apps_exist (pgid))
    {
    情况 -1: /* Error */
      /* In case of an error, do not perform the cleanup, since the
	 cygwin app has a chnce to restore console mode in bg_check()
	 called from read()/write(). So give a priority to non-cygwin
	 apps here that may exist. */
      system_printf ("Checking for existence of non-cygwin app failed.");
      如果 (con.owner == GetCurrentProcessId ())
	/* This process is supposed to be the last non-cygwin process */
	中断;
      fallthrough;
    情况 1: /* Exist */
      ReleaseMutex (p->cons_mode_mutex);
      返回;
    情况 0: /* Not exist */
    默认:
      中断;
    }

  termios dummy = {0, };
  termios *ti = shared_console_info[unit] ?
    &(shared_console_info[unit]->tty_min_state.ti) : &dummy;
  /* Cleaning-up console mode for non-cygwin app. */
  set_disable_master_thread (con.owner == GetCurrentProcessId ());
  /* conmode can be tty::restore when non-cygwin app is
     exec'ed from login shell. */
  如果 (con.curr_output_mode != conmode)
    set_output_mode (conmode, ti, p);
  如果 (con.curr_input_mode != conmode)
    set_input_mode (conmode, ti, p);
  ReleaseMutex (p->cons_mode_mutex);
}

/* Return the tty structure associated with a given tty number.  If the
   tty number is < 0, just return a dummy record. */
tty_min *
tty_list::get_cttyp ()
{
  dev_t n = myself->ctty;
  常量 _minor_t unit = device::minor (n);
  如果 (iscons_dev (n))
    返回 fhandler_console::shared_console_info[unit] ?
      &fhandler_console::shared_console_info[unit]->tty_min_state : NULL;
  否则 如果 (istty_slave_dev (n))
    返回 &ttys[unit];
  否则
    返回 NULL;
}

空
fhandler_console::setup_io_mutex (空)
{
  字符 buf[MAX_PATH];
  DWORD res;

  res = WAIT_FAILED;
  如果 (!input_mutex || WAIT_FAILED == (res = acquire_input_mutex (0)))
    {
      shared_name (buf, "cygcons.input.mutex", get_minor ());
      input_mutex = OpenMutex (MAXIMUM_ALLOWED, TRUE, buf);
      如果 (!input_mutex)
	input_mutex = CreateMutex (&sec_none, FALSE, buf);
      如果 (!input_mutex)
	{
	  __seterrno ();
	  返回;
	}
    }
  如果 (res == WAIT_OBJECT_0)
    release_input_mutex ();

  res = WAIT_FAILED;
  如果 (!output_mutex || WAIT_FAILED == (res = acquire_output_mutex (0)))
    {
      shared_name (buf, "cygcons.output.mutex", get_minor ());
      output_mutex = OpenMutex (MAXIMUM_ALLOWED, TRUE, buf);
      如果 (!output_mutex)
	output_mutex = CreateMutex (&sec_none, FALSE, buf);
      如果 (!output_mutex)
	{
	  __seterrno ();
	  返回;
	}
    }
  如果 (res == WAIT_OBJECT_0)
    release_output_mutex ();

  shared_name (buf, "cygcons.cons_mode.mutex", get_minor ());
  如果 (!cons_mode_mutex)
    cons_mode_mutex = CreateMutex (&sec_none, FALSE, buf);

  外部 HANDLE attach_mutex;
  如果 (!attach_mutex)
    attach_mutex = CreateMutex (&sec_none_nih, FALSE, NULL);
}

内联 DWORD
dev_console::con_to_str (字符 *d, 整数 dlen, WCHAR w)
{
  返回 sys_wcstombs (d, dlen, &w, 1);
}

内联 UINT
dev_console::get_console_cp ()
{
  /* The alternate charset is always 437, just as in the Linux console. */
  返回 alternate_charset_active ? 437 : 0;
}

内联 DWORD
dev_console::str_to_con (mbtowc_p f_mbtowc, PWCHAR d, 常量 字符 *s, DWORD sz)
{
  返回 _sys_mbstowcs (f_mbtowc, d, CONVERT_LIMIT, s, sz);
}

布尔类型
fhandler_console::set_raw_win32_keyboard_mode (布尔类型 new_mode)
{
  布尔类型 old_mode = con.raw_win32_keyboard_mode;
  con.raw_win32_keyboard_mode = new_mode;
  syscall_printf ("raw keyboard mode %sabled",
		  con.raw_win32_keyboard_mode ? "en" : "dis");
  返回 old_mode;
};

空
fhandler_console::set_cursor_maybe ()
{
  con.fillin (get_output_handle ());
  /* Nothing to do for xterm compatible mode. */
  如果 (wincap.has_con_24bit_colors () && !con_is_legacy)
    返回;
  如果 (con.dwLastCursorPosition.X != con.b.dwCursorPosition.X ||
      con.dwLastCursorPosition.Y != con.b.dwCursorPosition.Y)
    {
      acquire_attach_mutex (mutex_timeout);
      DWORD resume_pid = attach_console (con.owner);
      SetConsoleCursorPosition (get_output_handle (), con.b.dwCursorPosition);
      detach_console (resume_pid, con.owner);
      release_attach_mutex ();
      con.dwLastCursorPosition = con.b.dwCursorPosition;
    }
}

/* Workaround for a bug of windows xterm compatible mode. */
/* The horizontal tab positions are broken after resize. */
空
fhandler_console::fix_tab_position (HANDLE h, DWORD owner)
{
  /* Re-setting ENABLE_VIRTUAL_TERMINAL_PROCESSING
     fixes the tab position. */
  DWORD mode;
  acquire_attach_mutex (mutex_timeout);
  DWORD resume_pid = attach_console (owner);
  GetConsoleMode (h, &mode);
  SetConsoleMode (h, mode & ~ENABLE_VIRTUAL_TERMINAL_PROCESSING);
  SetConsoleMode (h, mode);
  detach_console (resume_pid, owner);
  release_attach_mutex ();
}

布尔类型
fhandler_console::send_winch_maybe ()
{
  SHORT y = con.dwWinSize.Y;
  SHORT x = con.dwWinSize.X;
  con.fillin (get_output_handle ());

  如果 (y != con.dwWinSize.Y || x != con.dwWinSize.X)
    {
      con.scroll_region.Top = 0;
      con.scroll_region.Bottom = -1;
      如果 (wincap.has_con_24bit_colors () && !con_is_legacy
	  && wincap.has_con_broken_tabs ())
	fix_tab_position (get_output_handle (), con.owner);
      /* longjmp() may be called in the signal handler like less,
	 so release input_mutex temporarily before kill_pgrp(). */
      release_input_mutex ();
      get_ttyp ()->kill_pgrp (SIGWINCH);
      acquire_input_mutex (mutex_timeout);
      返回 真;
    }
  返回 假;
}

/* Check whether a mouse event is to be reported as an escape sequence */
布尔类型
fhandler_console::mouse_aware (MOUSE_EVENT_RECORD& mouse_event)
{
  如果 (!con.use_mouse)
    返回 0;

  /* Adjust mouse position by window scroll buffer offset
     and remember adjusted position in state for use by read() */
  CONSOLE_SCREEN_BUFFER_INFO now;
  acquire_attach_mutex (mutex_timeout);
  DWORD resume_pid = attach_console (con.owner);
  BOOL r = GetConsoleScreenBufferInfo (get_output_handle (), &now);
  detach_console (resume_pid, con.owner);
  release_attach_mutex ();
  如果 (!r)
    /* Cannot adjust position by window scroll buffer offset */
    返回 0;

  con.dwMousePosition.X = mouse_event.dwMousePosition.X - now.srWindow.Left;
  con.dwMousePosition.Y = mouse_event.dwMousePosition.Y - now.srWindow.Top;

  返回 ((mouse_event.dwEventFlags == 0
	   || mouse_event.dwEventFlags == DOUBLE_CLICK)
	  && mouse_event.dwButtonState != con.dwLastButtonState)
	 || mouse_event.dwEventFlags == MOUSE_WHEELED
	 || (mouse_event.dwEventFlags == MOUSE_MOVED
	     && (con.dwMousePosition.X != con.dwLastMousePosition.X
		 || con.dwMousePosition.Y != con.dwLastMousePosition.Y)
	     && ((con.use_mouse >= 2 && mouse_event.dwButtonState)
		 || con.use_mouse >= 3));
}

bg_check_types
fhandler_console::bg_check (整数 sig, 布尔类型 dontsignal)
{
  /* Setting-up console mode for cygwin app. This is necessary if the
     cygwin app and other non-cygwin apps are started simultaneously
     in the same process group. */
  WaitForSingleObject (cons_mode_mutex, mutex_timeout);
  如果 (sig == SIGTTIN && con.curr_input_mode != tty::cygwin)
    {
      set_disable_master_thread (假, 这个);
      set_input_mode (tty::cygwin, &tc ()->ti, get_handle_set ());
    }
  如果 (sig == SIGTTOU && con.curr_output_mode != tty::cygwin)
    set_output_mode (tty::cygwin, &tc ()->ti, get_handle_set ());
  ReleaseMutex (cons_mode_mutex);

  返回 fhandler_termios::bg_check (sig, dontsignal);
}

空
fhandler_console::read (空 *pv, size_t& buflen)
{
  termios_printf ("read(%p,%d)", pv, buflen);

  push_process_state process_state (PID_TTYIN);

  size_t copied_chars = 0;

  DWORD timeout = is_nonblocking () ? 0 :
    (get_ttyp ()->ti.c_lflag & ICANON ? INFINITE :
     (get_ttyp ()->ti.c_cc[VMIN] == 0 ? 0 :
      (get_ttyp ()->ti.c_cc[VTIME]*100 ? : INFINITE)));

read_more:
  当 (!::input_ready && !get_cons_readahead_valid ())
    {
      整数 bgres;
      如果 ((bgres = bg_check (SIGTTIN)) <= bg_eof)
	{
	  buflen = bgres;
	  返回;
	}

      set_cursor_maybe (); /* to make cursor appear on the screen immediately */
wait_retry:
      开关 (cygwait (get_handle (), timeout))
	{
	情况 WAIT_OBJECT_0:
	  中断;
	情况 WAIT_SIGNALED:
	  跳转 sig_exit;
	情况 WAIT_CANCELED:
	  process_state.pop ();
	  pthread::static_cancel_self ();
	  /*NOTREACHED*/
	情况 WAIT_TIMEOUT:
	  如果 (copied_chars)
	    {
	      fix_input_mode_if_necessary (); /* for win32_input_mode */
	      buflen = copied_chars;
	      返回;
	    }
	  set_sig_errno (EAGAIN);
	  buflen = (size_t) -1;
	  返回;
	默认:
	  如果 (GetLastError () == ERROR_INVALID_HANDLE)
	    { /* Confirm the handle is still valid */
	      DWORD mode;
	      acquire_attach_mutex (mutex_timeout);
	      DWORD resume_pid = attach_console (con.owner);
	      BOOL res = GetConsoleMode (get_handle (), &mode);
	      detach_console (resume_pid, con.owner);
	      release_attach_mutex ();
	      如果 (res)
		跳转 wait_retry;
	    }
	  __seterrno ();
	  跳转 err;
	}

#define buf ((char *) pv)

      整数 ret;
      acquire_input_mutex (mutex_timeout);
      ret = process_input_message (buflen - copied_chars);
      开关 (ret)
	{
	情况 input_error:
	  release_input_mutex ();
	  /* errno is already set in process_input_message() */
	  跳转 err;
	情况 input_processing:
	  release_input_mutex ();
	  fix_input_mode_if_necessary (); /* for win32_input_mode */
	  继续;
	情况 input_ok: /* input ready */
	  中断;
	情况 input_signalled: /* signalled */
	情况 input_winch:
	  release_input_mutex ();
	  fix_input_mode_if_necessary (); /* for win32_input_mode */
	  如果 (global_sigs[get_ttyp ()->last_sig].sa_flags & SA_RESTART)
	    继续;
	  跳转 sig_exit;
	情况 input_empty:
	  /* Reaches here when the input buffer is empty even though
	     the input handle is signalled. */
	  release_input_mutex ();
	  如果 (is_nonblocking ())
	    {
	      如果 (copied_chars)
		{
		  fix_input_mode_if_necessary (); /* for win32_input_mode */
		  buflen = copied_chars;
		  返回;
		}
	      set_sig_errno (EAGAIN);
	      buflen = (size_t) -1;
	      返回;
	    }
	  cygwait (40);
	  继续;
	默认:
	  /* Should not come here */
	  release_input_mutex ();
	  __seterrno ();
	  跳转 err;
	}
    }

  /* Check console read-ahead buffer filled from terminal requests */
  当 (con.cons_rapoi && *con.cons_rapoi && buflen > copied_chars)
    buf[copied_chars++] = *con.cons_rapoi++;

  copied_chars +=
    get_readahead_into_buffer (buf + copied_chars, buflen - copied_chars);

  如果 (!con_ra.ralen)
    ::input_ready = 假;
  release_input_mutex ();

  fix_input_mode_if_necessary (); /* for win32_input_mode */

  如果 (buflen > copied_chars && !(get_ttyp ()->ti.c_lflag & ICANON)
      && copied_chars < get_ttyp ()->ti.c_cc[VMIN])
    跳转 read_more;

#undef buf

  buflen = copied_chars;
  返回;

err:
  buflen = (size_t) -1;
  返回;

sig_exit:
  set_sig_errno (EINTR);
  buflen = (size_t) -1;
}

fhandler_console::input_states
fhandler_console::process_input_message (size_t len)
{
  字符 tmp[60];

  如果 (!shared_console_info[unit])
    返回 input_error;

  termios *ti = &(get_ttyp ()->ti);

  fhandler_console::input_states stat = input_processing;
  DWORD total_read, i;
  INPUT_RECORD input_rec[INREC_SIZE];

  acquire_attach_mutex (mutex_timeout);
  DWORD resume_pid = attach_console (con.owner);
  BOOL r =
    PeekConsoleInputW (get_handle (), input_rec, INREC_SIZE, &total_read);
  DWORD error = GetLastError ();
  detach_console (resume_pid, con.owner);
  release_attach_mutex ();
  如果 (!r)
    {
      __seterrno_from_win_error (error);
      termios_printf ("PeekConsoleInput failed, %E");
      返回 input_error;
    }

  /* len == 0 if called from select.cc:peek_console() */
  /* This code is reached only when being passed the input_ready check,
     however, the check was done outside input_mutex. Therefore, another
     thread may set input_ready after the check. Check it again here. */
  如果 (::input_ready && (len == 0 || (get_ttyp ()->ti.c_lflag & ICANON)))
    返回 input_ok;

  如果 (total_read == 0)
    返回 input_empty;

  循环 (i = 0; i < total_read; i ++)
    {
      DWORD nread = 1;
      常量 字符 *toadd = NULL;

      常量 WCHAR &unicode_char =
	input_rec[i].Event.KeyEvent.uChar.UnicodeChar;
      常量 DWORD &ctrl_key_state =
	input_rec[i].Event.KeyEvent.dwControlKeyState;

      /* check the event that occurred */
      开关 (input_rec[i].EventType)
	{
	情况 KEY_EVENT:

	  con.nModifiers = 0;

#ifdef DEBUGGING
	  /* allow manual switching to/from raw mode via ctrl-alt-scrolllock */
	  如果 (input_rec[i].Event.KeyEvent.bKeyDown
	      && input_rec[i].Event.KeyEvent.wVirtualKeyCode == VK_SCROLL
	      && (ctrl_key_state & (LEFT_ALT_PRESSED | LEFT_CTRL_PRESSED))
	      == (LEFT_ALT_PRESSED | LEFT_CTRL_PRESSED))
	    {
	      set_raw_win32_keyboard_mode (!con.raw_win32_keyboard_mode);
	      继续;
	    }
#endif

	  如果 (con.raw_win32_keyboard_mode)
	    {
	      __small_sprintf (tmp, "\033{%u;%u;%u;%u;%u;%luK",
			       input_rec[i].Event.KeyEvent.bKeyDown,
			       input_rec[i].Event.KeyEvent.wRepeatCount,
			       input_rec[i].Event.KeyEvent.wVirtualKeyCode,
			       input_rec[i].Event.KeyEvent.wVirtualScanCode,
			       input_rec[i].Event.KeyEvent.uChar.UnicodeChar,
			       input_rec[i].Event.KeyEvent.dwControlKeyState);
	      toadd = tmp;
	      nread = strlen (toadd);
	      中断;
	    }

	  /* Ignore key up events, except for Alt+Numpad events. */
	  如果 (!input_rec[i].Event.KeyEvent.bKeyDown &&
	      !is_alt_numpad_event (&input_rec[i]))
	    继续;
	  /* Ignore Alt+Numpad keys.  They are eventually handled below after
	     releasing the Alt key. */
	  如果 (input_rec[i].Event.KeyEvent.bKeyDown
	      && is_alt_numpad_key (&input_rec[i]))
	    继续;

	  如果 (ctrl_key_state & SHIFT_PRESSED)
	    con.nModifiers |= 1;
	  如果 (ctrl_key_state & RIGHT_ALT_PRESSED)
	    con.nModifiers |= 2;
	  如果 (ctrl_key_state & CTRL_PRESSED)
	    con.nModifiers |= 4;
	  如果 (ctrl_key_state & LEFT_ALT_PRESSED)
	    con.nModifiers |= 8;

	  /* Allow Backspace to emit ^? and escape sequences. */
	  如果 (input_rec[i].Event.KeyEvent.wVirtualKeyCode == VK_BACK)
	    {
	      字符 c = con.backspace_keycode;
	      nread = 0;
	      如果 (ctrl_key_state & ALT_PRESSED)
		{
		  如果 (con.metabit)
		    c |= 0x80;
		  否则
		    tmp[nread++] = '\e';
		}
	      tmp[nread++] = c;
	      tmp[nread] = 0;
	      toadd = tmp;
	    }
	  /* Allow Ctrl-Space to emit ^@ */
	  否则 如果 (input_rec[i].Event.KeyEvent.wVirtualKeyCode
		   == ((wincap.has_con_24bit_colors () && !con_is_legacy) ?
		       '2' : VK_SPACE)
		   && (ctrl_key_state & CTRL_PRESSED)
		   && !(ctrl_key_state & ALT_PRESSED))
	    toadd = "";
	  否则 如果 (unicode_char == 0
		   /* arrow/function keys */
		   || (input_rec[i].Event.KeyEvent.dwControlKeyState
		       & ENHANCED_KEY))
	    {
	      toadd = get_nonascii_key (input_rec[i], tmp);
	      如果 (!toadd)
		{
		  con.nModifiers = 0;
		  继续;
		}
	      nread = strlen (toadd);
	    }
	  否则
	    {
	      WCHAR second = 0;
	      DWORD second_pos = i;
	      如果 (unicode_char >= 0xd800 && unicode_char <= 0xdbff)
		循环 (DWORD j = i + 1; j < total_read; j++)
		  {
		    /* Do not check bKeyDown. bKeyDown is 0 for surrogate
		       pair in legacy console */
		    如果 (input_rec[j].EventType == KEY_EVENT &&
			input_rec[j].Event.KeyEvent.uChar.UnicodeChar)
		      {
			second = input_rec[j].Event.KeyEvent.uChar.UnicodeChar;
			second_pos = j;
			中断;
		      }
		  }

	      如果 (second < 0xdc00 || second > 0xdfff)
		{
		  nread = con.con_to_str (tmp + 1, 59, unicode_char);
		}
	      否则
		{
		  /* handle surrogate pairs */
		  WCHAR pair[2] = { unicode_char, second };
		  nread = sys_wcstombs (tmp + 1, 59, pair, 2);
		  i = second_pos;
		}

	      /* Determine if the keystroke is modified by META.  The tricky
		 part is to distinguish whether the right Alt key should be
		 recognized as Alt, or as AltGr. */
	      布尔类型 meta =
		/* Alt but not AltGr (= left ctrl + right alt)? */
		(ctrl_key_state & ALT_PRESSED) != 0
		&& ((ctrl_key_state & CTRL_PRESSED) == 0
		    /* but also allow Alt-AltGr: */
		    || (ctrl_key_state & ALT_PRESSED) == ALT_PRESSED
		    || (unicode_char <= 0x1f || unicode_char == 0x7f));
	      如果 (!meta)
		{
		  /* Determine if the character is in the current multibyte
		     charset.  The test is easy.  If the multibyte sequence
		     is > 1 and the first byte is ASCII CAN, the character
		     has been translated into the ASCII CAN + UTF-8 replacement
		     sequence.  If so, just ignore the keypress.
		     FIXME: Is there a better solution? */
		  如果 (nread > 1 && tmp[1] == 0x18)
		    鸣响 ();
		  否则
		    toadd = tmp + 1;
		}
	      否则 如果 (con.metabit)
		{
		  tmp[1] |= 0x80;
		  toadd = tmp + 1;
		}
	      否则
		{
		  tmp[0] = '\033';
		  tmp[1] = cyg_tolower (tmp[1]);
		  toadd = tmp;
		  nread++;
		  con.nModifiers &= ~4;
		}
	    }
	  中断;

	情况 MOUSE_EVENT:
	  send_winch_maybe ();
	    {
	      MOUSE_EVENT_RECORD& mouse_event = input_rec[i].Event.MouseEvent;
	      /* As a unique guard for mouse report generation,
		 call mouse_aware() which is common with select(), so the result
		 of select() and the actual read() will be consistent on the
		 issue of whether input (i.e. a mouse escape sequence) will
		 be available or not */
	      如果 (mouse_aware (mouse_event))
		{
		  /* Note: Reported mouse position was already retrieved by
		     mouse_aware() and adjusted by window scroll buffer offset */

		  /* Treat the double-click event like a regular button press */
		  如果 (mouse_event.dwEventFlags == DOUBLE_CLICK)
		    {
		      syscall_printf ("mouse: double-click -> click");
		      mouse_event.dwEventFlags = 0;
		    }

		  /* This code assumes Windows never reports multiple button
		     events at the same time. */
		  整数 b = 0;
		  字符 sz[32];
		  字符 mode6_term = 'M';

		  如果 (mouse_event.dwEventFlags == MOUSE_WHEELED)
		    {
		      如果 (mouse_event.dwButtonState & 0xFF800000)
			{
			  b = 0x41;
			  strcpy (sz, "wheel down");
			}
		      否则
			{
			  b = 0x40;
			  strcpy (sz, "wheel up");
			}
		    }
		  否则
		    {
		      /* Ignore unimportant mouse buttons */
		      mouse_event.dwButtonState &= 0x7;

		      如果 (mouse_event.dwEventFlags == MOUSE_MOVED)
			{
			  b = con.last_button_code;
			}
		      否则 如果 (mouse_event.dwButtonState < con.dwLastButtonState
			       && !con.ext_mouse_mode6)
			{
			  b = 3;
			  strcpy (sz, "btn up");
			}
		      否则 如果 ((mouse_event.dwButtonState & 1)
			       != (con.dwLastButtonState & 1))
			{
			  b = 0;
			  strcpy (sz, "btn1 down");
			}
		      否则 如果 ((mouse_event.dwButtonState & 2)
			       != (con.dwLastButtonState & 2))
			{
			  b = 2;
			  strcpy (sz, "btn2 down");
			}
		      否则 如果 ((mouse_event.dwButtonState & 4)
			       != (con.dwLastButtonState & 4))
			{
			  b = 1;
			  strcpy (sz, "btn3 down");
			}

		      如果 (con.ext_mouse_mode6 /* distinguish release */
			  && mouse_event.dwButtonState < con.dwLastButtonState)
			mode6_term = 'm';

		      con.last_button_code = b;

		      如果 (mouse_event.dwEventFlags == MOUSE_MOVED)
			{
			  b += 32;
			  strcpy (sz, "move");
			}
		      否则
			{
			  /* Remember the modified button state */
			  con.dwLastButtonState = mouse_event.dwButtonState;
			}
		    }

		  /* Remember mouse position */
		  con.dwLastMousePosition.X = con.dwMousePosition.X;
		  con.dwLastMousePosition.Y = con.dwMousePosition.Y;

		  /* Remember the modifiers */
		  con.nModifiers = 0;
		  如果 (mouse_event.dwControlKeyState & SHIFT_PRESSED)
		    con.nModifiers |= 0x4;
		  如果 (mouse_event.dwControlKeyState & ALT_PRESSED)
		    con.nModifiers |= 0x8;
		  如果 (mouse_event.dwControlKeyState & CTRL_PRESSED)
		    con.nModifiers |= 0x10;

		  /* Indicate the modifiers */
		  b |= con.nModifiers;

		  /* We can now create the code. */
		  如果 (con.ext_mouse_mode6)
		    {
		      __small_sprintf (tmp, "\033[<%d;%d;%d%c", b,
				       con.dwMousePosition.X + 1,
				       con.dwMousePosition.Y + 1,
				       mode6_term);
		      nread = strlen (tmp);
		    }
		  否则 如果 (con.ext_mouse_mode15)
		    {
		      __small_sprintf (tmp, "\033[%d;%d;%dM", b + 32,
				       con.dwMousePosition.X + 1,
				       con.dwMousePosition.Y + 1);
		      nread = strlen (tmp);
		    }
		  否则 如果 (con.ext_mouse_mode5)
		    {
		      无符号 整数 xcode = con.dwMousePosition.X + ' ' + 1;
		      无符号 整数 ycode = con.dwMousePosition.Y + ' ' + 1;

		      __small_sprintf (tmp, "\033[M%c", b + ' ');
		      nread = 4;
		      /* the neat nested encoding function of mintty
			 does not compile in g++, so let's unfold it: */
		      如果 (xcode < 0x80)
			tmp [nread++] = xcode;
		      否则 如果 (xcode < 0x800)
			{
			  tmp [nread++] = 0xC0 + (xcode >> 6);
			  tmp [nread++] = 0x80 + (xcode & 0x3F);
			}
		      否则
			tmp [nread++] = 0;
		      如果 (ycode < 0x80)
			tmp [nread++] = ycode;
		      否则 如果 (ycode < 0x800)
			{
			  tmp [nread++] = 0xC0 + (ycode >> 6);
			  tmp [nread++] = 0x80 + (ycode & 0x3F);
			}
		      否则
			tmp [nread++] = 0;
		    }
		  否则
		    {
		      无符号 整数 xcode = con.dwMousePosition.X + ' ' + 1;
		      无符号 整数 ycode = con.dwMousePosition.Y + ' ' + 1;
		      如果 (xcode >= 256)
			xcode = 0;
		      如果 (ycode >= 256)
			ycode = 0;
		      __small_sprintf (tmp, "\033[M%c%c%c", b + ' ',
				       xcode, ycode);
		      nread = 6;	/* tmp may contain NUL bytes */
		    }
		  syscall_printf ("mouse: %s at (%d,%d)", sz,
				  con.dwMousePosition.X,
				  con.dwMousePosition.Y);

		  toadd = tmp;
		}
	    }
	  中断;

	情况 FOCUS_EVENT:
	  如果 (con.use_focus)
	    {
	      如果 (input_rec[i].Event.FocusEvent.bSetFocus)
		__small_sprintf (tmp, "\033[I");
	      否则
		__small_sprintf (tmp, "\033[O");

	      toadd = tmp;
	      nread = 3;
	    }
	  中断;

	情况 WINDOW_BUFFER_SIZE_EVENT:
	  如果 (send_winch_maybe ())
	    {
	      stat = input_winch;
	      跳转 out;
	    }
	  /* fall through */
	默认:
	  继续;
	}

      num_input_events_processed = i + 1;
      如果 (toadd)
	{
	  ssize_t ret;
	  line_edit_status res = line_edit (toadd, nread, *ti, &ret);
	  如果 (res == line_edit_signalled)
	    {
	      stat = input_signalled;
	      跳转 out;
	    }
	  否则 如果 (res == line_edit_input_done)
	    {
	      ::input_ready = 真;
	      stat = input_ok;
	      如果 (ti->c_lflag & ICANON)
		跳转 out;
	    }
	}
      /* len == 0 if called from select.cc:peek_console() */
      如果 (::input_ready && (len == 0 || con_ra.ralen >= len))
	跳转 out;
    }
out:
  /* Discard processed record. */
  DWORD discard_len = min (total_read, i + 1);
  /* If input is signalled, do not discard input here because
     discard_key_events() is already called from line_edit(). */
  如果 (stat == input_signalled)
    discard_len = 0;
  如果 (discard_len)
    discard_key_events (discard_len);
  返回 stat;
}

空
fhandler_console::discard_key_events (size_t n)
{
  DWORD discarded = 0;
  如果 (n == 0)
    {
      n = num_input_events_processed;
      num_input_events_processed = 0;
    }
  INPUT_RECORD input_rec[INREC_SIZE];
  DWORD n1 = min (INREC_SIZE, n);
  acquire_attach_mutex (mutex_timeout);
  DWORD resume_pid = attach_console (con.owner);
  当 (n)
    {
      如果 (!ReadConsoleInputW (get_handle (), input_rec, n1, &n1) || !n1)
	中断;
      n -= n1;
      discarded += n1;
      n1 = min (INREC_SIZE, n);
    }
  detach_console (resume_pid, con.owner);
  release_attach_mutex ();
  con.num_processed -= min (con.num_processed, discarded);
}

布尔类型
dev_console::fillin (HANDLE h)
{
  acquire_attach_mutex (mutex_timeout);
  DWORD resume_pid = fhandler_console::attach_console (owner);
  布尔类型 ret = GetConsoleScreenBufferInfo (h, &b);
  fhandler_console::detach_console (resume_pid, owner);
  release_attach_mutex ();

  如果 (ret)
    {
      dwWinSize.Y = 1 + b.srWindow.Bottom - b.srWindow.Top;
      dwWinSize.X = 1 + b.srWindow.Right - b.srWindow.Left;
      如果 (b.dwCursorPosition.Y > dwEnd.Y
	  || (b.dwCursorPosition.Y >= dwEnd.Y
	      && b.dwCursorPosition.X > dwEnd.X))
	dwEnd = b.dwCursorPosition;
    }
  否则
    {
      memset (&b, 0, 大小 (b));
      dwWinSize.Y = 25;
      dwWinSize.X = 80;
      b.srWindow.Bottom = 24;
      b.srWindow.Right = 79;
    }

  返回 ret;
}

空
dev_console::scroll_buffer (HANDLE h, 整数 x1, 整数 y1, 整数 x2, 整数 y2,
			    整数 xn, 整数 yn)
{
/* Scroll the screen context.
   x1, y1 - ul corner
   x2, y2 - dr corner
   xn, yn - new ul corner
   Negative values represents current screen dimensions
*/
  SMALL_RECT sr1, sr2;
  CHAR_INFO fill;
  COORD dest;
  fill.Char.UnicodeChar = L' ';
  fill.Attributes = current_win32_attr;

  fillin (h);
  sr1.Left = x1 >= 0 ? x1 : dwWinSize.X - 1;
  sr1.Top = y1 >= 0 ? y1 : b.srWindow.Bottom;
  sr1.Right = x2 >= 0 ? x2 : dwWinSize.X - 1;
  sr1.Bottom = y2 >= 0 ? y2 : b.srWindow.Bottom;
  sr2.Top = b.srWindow.Top + scroll_region.Top;
  sr2.Left = 0;
  sr2.Bottom = (scroll_region.Bottom < 0) ?
    b.srWindow.Bottom : b.srWindow.Top + scroll_region.Bottom;
  sr2.Right = dwWinSize.X - 1;
  如果 (sr1.Bottom > sr2.Bottom && sr1.Top <= sr2.Bottom)
    sr1.Bottom = sr2.Bottom;
  dest.X = xn >= 0 ? xn : dwWinSize.X - 1;
  dest.Y = yn >= 0 ? yn : b.srWindow.Bottom;
  acquire_attach_mutex (mutex_timeout);
  DWORD resume_pid = fhandler_console::attach_console (owner);
  ScrollConsoleScreenBufferW (h, &sr1, &sr2, dest, &fill);
  fhandler_console::detach_console (resume_pid, owner);
  release_attach_mutex ();
}

内联 空
fhandler_console::scroll_buffer (整数 x1, 整数 y1, 整数 x2, 整数 y2,
				 整数 xn, 整数 yn)
{
  con.scroll_buffer (get_output_handle (), x1, y1, x2, y2, xn, yn);
}

内联 空
fhandler_console::scroll_buffer_screen (整数 x1, 整数 y1, 整数 x2, 整数 y2,
					整数 xn, 整数 yn)
{
  如果 (y1 >= 0)
    y1 += con.b.srWindow.Top;
  如果 (y2 >= 0)
    y2 += con.b.srWindow.Top;
  如果 (yn >= 0)
    yn += con.b.srWindow.Top;
  con.scroll_buffer (get_output_handle (), x1, y1, x2, y2, xn, yn);
}

整数
fhandler_console::dup (fhandler_base *child, 整数 flags)
{
  /* See comments in fhandler_pty_slave::dup */
  如果 (myself->ctty != CTTY_RELEASED)
    myself->set_ctty (这个, flags);
  返回 0;
}

静态 空 挂接ConEmu连接器();

整数
fhandler_console::open (整数 flags, mode_t)
{
  HANDLE h;

  如果 (dev () == FH_ERROR)
    {
      set_errno (EPERM);	/* constructor found an error */
      返回 0;
    }

  tcinit (假);

  set_handle (NULL);
  set_output_handle (NULL);

  setup_io_mutex ();
  acquire_output_mutex (mutex_timeout);

  如果 (!process_alive (con.owner))
    con.owner = GetCurrentProcessId ();

  /* Open the input handle as handle_ */
  布尔类型 err = 假;
  DWORD resume_pid = attach_console (con.owner, &err);
  如果 (err)
    {
      release_output_mutex ();
      set_errno (EACCES);
      返回 0;
    }
  h = CreateFileW (L"CONIN$", GENERIC_READ | GENERIC_WRITE,
		  FILE_SHARE_READ | FILE_SHARE_WRITE, &sec_none,
		  OPEN_EXISTING, 0, 0);
  detach_console (resume_pid, con.owner);

  如果 (h == INVALID_HANDLE_VALUE)
    {
      release_output_mutex ();
      __seterrno ();
      返回 0;
    }
  set_handle (h);
  handle_set.input_handle = h;

  resume_pid = attach_console (con.owner, &err);
  如果 (err)
    {
      release_output_mutex ();
      set_errno (EACCES);
      返回 0;
    }
  h = CreateFileW (L"CONOUT$", GENERIC_READ | GENERIC_WRITE,
		  FILE_SHARE_READ | FILE_SHARE_WRITE, &sec_none,
		  OPEN_EXISTING, 0, 0);
  detach_console (resume_pid, con.owner);

  如果 (h == INVALID_HANDLE_VALUE)
    {
      release_output_mutex ();
      __seterrno ();
      返回 0;
    }
  set_output_handle (h);
  handle_set.output_handle = h;
  release_output_mutex ();

  如果 (con.owner == GetCurrentProcessId ())
    {
      GetConsoleMode (get_handle (), &con.prev_input_mode);
      GetConsoleMode (get_output_handle (), &con.prev_output_mode);
    }

  wpbuf.init ();

  handle_set.input_mutex = input_mutex;
  handle_set.output_mutex = output_mutex;

  handle_set.unit = unit;

  如果 (con.fillin (get_output_handle ()))
    {
      con.current_win32_attr = con.b.wAttributes;
      如果 (!con.default_color)
	con.default_color = con.b.wAttributes;
      con.set_default_attr ();
    }

  set_open_status ();

  如果 (GetCurrentProcessId () == con.owner && wincap.has_con_24bit_colors ())
    {
      布尔类型 is_legacy = 假;
      DWORD dwMode;
      /* Check xterm compatible mode in output */
      acquire_attach_mutex (mutex_timeout);
      DWORD resume_pid = attach_console (con.owner);
      GetConsoleMode (get_output_handle (), &dwMode);
      con.orig_virtual_terminal_processing_mode =
	!!(dwMode & ENABLE_VIRTUAL_TERMINAL_PROCESSING);
      如果 (!SetConsoleMode (get_output_handle (),
			   dwMode | ENABLE_VIRTUAL_TERMINAL_PROCESSING))
	is_legacy = 真;
      SetConsoleMode (get_output_handle (), dwMode);
      /* Check xterm compatible mode in input */
      GetConsoleMode (get_handle (), &dwMode);
      如果 (!SetConsoleMode (get_handle (),
			   dwMode | ENABLE_VIRTUAL_TERMINAL_INPUT))
	is_legacy = 真;
      SetConsoleMode (get_handle (), dwMode);
      detach_console (resume_pid, con.owner);
      release_attach_mutex ();
      con.is_legacy = is_legacy;
      外部 整数 sawTERM;
      如果 (con_is_legacy && !sawTERM)
	setenv ("TERM", "cygwin", 1);
    }


  /* Another process may hold cons_mode_mutex while waiting for the
     master thread to acknowledge a state change. */
  如果 (GetCurrentProcessId () == con.owner)
    {
      如果 (GetModuleHandle ("ConEmuHk64.dll"))
	挂接ConEmu连接器 ();
      字符 name[MAX_PATH];
      shared_name (name, CONS_THREAD_SYNC, get_minor ());
      thread_sync_event = CreateEvent(NULL, FALSE, FALSE, name);
      如果 (thread_sync_event)
	{
	  新建 cygthread (::cons_master_thread, 这个, "consm");
	  WaitForSingleObject (thread_sync_event, INFINITE);
	  CloseHandle (thread_sync_event);
	}
      否则
	debug_printf ("Failed to create thread_sync_event %08x",
		      GetLastError ());
    }

  WaitForSingleObject (cons_mode_mutex, mutex_timeout);
  /* close() restores both modes even when stdio is redirected. */
  prev_input_mode_backup = con.prev_input_mode;
  prev_output_mode_backup = con.prev_output_mode;

  HANDLE h_in = GetStdHandle (STD_INPUT_HANDLE);
  HANDLE h_out = GetStdHandle (STD_OUTPUT_HANDLE);
  HANDLE h_err = GetStdHandle (STD_ERROR_HANDLE);

  DWORD dummy;
  布尔类型 in_is_console = GetConsoleMode (h_in, &dummy);
  布尔类型 out_is_console =
    GetConsoleMode (h_out, &dummy) || GetConsoleMode (h_err, &dummy);
  如果 (in_is_console)
    CloseHandle (h_in);

  如果 (in_is_console && con.curr_input_mode != tty::cygwin)
    {
      GetConsoleMode (get_handle (), &con.prev_input_mode);
      set_input_mode (tty::cygwin, &get_ttyp ()->ti, &handle_set);
    }
  如果 (out_is_console && con.curr_output_mode != tty::cygwin)
    {
      GetConsoleMode (get_output_handle (), &con.prev_output_mode);
      set_output_mode (tty::cygwin, &get_ttyp ()->ti, &handle_set);
    }
  ReleaseMutex (cons_mode_mutex);

  debug_printf ("opened conin$ %p, conout$ %p", get_handle (),
		get_output_handle ());

  返回 1;
}

空
fhandler_console::setup_pcon_hand_over ()
{
  /* Prepare for pcon hand over */
  如果 (!inside_pcon_checked)
    循环 (整数 i = 0; i < NTTYS; i++)
      {
	如果 (!cygwin_shared->tty[i]->pcon_activated)
	  继续;
	DWORD owner = cygwin_shared->tty[i]->nat_pipe_owner_pid;
	如果 (get_console_process_id (owner, 真, 假, 假, 假))
	  {
	    inside_pcon = 真;
	    parent_pty = i;
	    parent_pty_input_mutex =
	      cygwin_shared->tty[i]->open_input_mutex (MAXIMUM_ALLOWED);
	    中断;
	  }
      }
  inside_pcon_checked = 真;
}

空
fhandler_console::pcon_hand_over_proc (空)
{
  如果 (!inside_pcon)
    返回;
  tty *ttyp = cygwin_shared->tty[parent_pty];
  字符 buf[MAX_PATH];
  shared_name (buf, PIPE_SW_MUTEX, parent_pty);
  HANDLE mtx = OpenMutex (MAXIMUM_ALLOWED, FALSE, buf);
  DWORD res = WaitForSingleObject (mtx, INFINITE);
  如果 (res == WAIT_OBJECT_0 || res == WAIT_ABANDONED)
    {
      DWORD owner = ttyp->nat_pipe_owner_pid;
      如果 (owner == GetCurrentProcessId ()
	  || owner == (myself->exec_dwProcessId ?: myself->dwProcessId))
	fhandler_pty_slave::close_pseudoconsole (ttyp, 0);
    }
  否则
    system_printf("Acquiring pcon_ho_mutex failed.");
  ReleaseMutex (mtx);
  ForceCloseHandle (parent_pty_input_mutex);
}

布尔类型
fhandler_console::open_setup (整数 flags)
{
  set_flags ((flags & ~O_TEXT) | O_BINARY);
  如果 (myself->set_ctty (这个, flags) && !myself->cygstarted)
    {
      init_console_handler (真);
      setup_pcon_hand_over ();

      /* Initialize handle_set */
      handle_set.input_handle = get_handle ();
      handle_set.output_handle = get_output_handle ();
      handle_set.input_mutex = input_mutex;
      handle_set.output_mutex = output_mutex;
      handle_set.cons_mode_mutex = cons_mode_mutex;
      handle_set.unit = unit;
    }
  返回 fhandler_base::open_setup (flags);
}

空
fhandler_console::post_open_setup (整数 fd)
{
  /* Setting-up console mode for cygwin app started from non-cygwin app. */
  WaitForSingleObject (cons_mode_mutex, mutex_timeout);
  如果 (fd == 0)
    {
      set_disable_master_thread (假, 这个);
      set_input_mode (tty::cygwin, &get_ttyp ()->ti, &handle_set);
    }
  否则 如果 (fd == 1 || fd == 2)
    set_output_mode (tty::cygwin, &get_ttyp ()->ti, &handle_set);
  ReleaseMutex (cons_mode_mutex);

  fhandler_base::post_open_setup (fd);
}

整数
fhandler_console::close (整数 flag)
{
  debug_printf ("closing: %p, %p", get_handle (), get_output_handle ());

  如果 (shared_console_info[unit] && (dev_t) myself->ctty == get_device ()
      && cons_mode_on_close (&handle_set) == tty::restore)
    {
      WaitForSingleObject (cons_mode_mutex, mutex_timeout);
      set_disable_master_thread (真, 这个);
      如果 (con.curr_output_mode != tty::restore)
	set_output_mode (tty::restore, &get_ttyp ()->ti, &handle_set);
      如果 (con.curr_input_mode != tty::restore)
	set_input_mode (tty::restore, &get_ttyp ()->ti, &handle_set);
      ReleaseMutex (cons_mode_mutex);
    }

  acquire_output_mutex (mutex_timeout);

  如果 (shared_console_info[unit] && con.owner == GetCurrentProcessId ())
    {
      如果 (master_thread_started)
	{
	  字符 name[MAX_PATH];
	  shared_name (name, CONS_THREAD_SYNC, get_minor ());
	  thread_sync_event = OpenEvent (MAXIMUM_ALLOWED, FALSE, name);
	  如果 (thread_sync_event)
	    {
	      con.owner = (DWORD) -1;
	      WaitForSingleObject (thread_sync_event, INFINITE);
	      CloseHandle (thread_sync_event);
	    }
	  否则
	    debug_printf ("Failed to open thread_sync_event %08x",
			  GetLastError ());
	}
      con.owner = 0;
    }

  CloseHandle (get_handle ());
  CloseHandle (get_output_handle ());

  如果 (con_ra.rabuf)
    free (con_ra.rabuf);
  memset (&con_ra, 0, 大小 (con_ra));
  ::input_ready = 假;

  如果 (!have_execed && !invisible_console
      && (!CTTY_IS_VALID (myself->ctty)
	  || get_device () == (dev_t) myself->ctty))
    {
      /* ConEmu hack. Detach from ConEmu to unhook console APIs. */
      HMODULE h = GetModuleHandle ("ConEmuHk64.dll");
      如果 (h)
	{
	  MODULEINFO mi;
	  如果 (GetModuleInformation (GetCurrentProcess (), h, &mi, 大小 (mi)))
	    {
	      BOOL (*DllMain)(HINSTANCE, DWORD, LPVOID) =
		(BOOL (*)(HINSTANCE, DWORD, LPVOID)) mi.EntryPoint;
	      DllMain (h, DLL_PROCESS_DETACH, NULL);
	    }
	}

      /* Freeing console to detach the process from the console. */
      free_console ();
    }

  release_output_mutex ();

  CloseHandle (input_mutex);
  input_mutex = NULL;
  CloseHandle (output_mutex);
  output_mutex = NULL;
  CloseHandle (cons_mode_mutex);
  cons_mode_mutex = NULL;

  pcon_hand_over_proc ();

  WaitForSingleObject (shared_info_mutex, INFINITE);
  如果 (--shared_info_state[unit] == 0 && shared_console_info[unit])
    {
      UnmapViewOfFile ((空 *) shared_console_info[unit]);
      shared_console_info[unit] = NULL;
    }
  ReleaseMutex (shared_info_mutex);

  返回 0;
}

整数
fhandler_console::ioctl (无符号 整数 cmd, 空 *arg)
{
  整数 res = fhandler_termios::ioctl (cmd, arg);
  如果 (res <= 0)
    返回 res;
  acquire_output_mutex (mutex_timeout);
  开关 (cmd)
    {
      情况 TIOCGWINSZ:
	整数 st;

	st = con.fillin (get_output_handle ());
	如果 (st)
	  {
	    /* *not* the buffer size, the actual screen size... */
	    /* based on Left Top Right Bottom of srWindow */
	    ((结构体 winsize *) arg)->ws_row = con.dwWinSize.Y;
	    ((结构体 winsize *) arg)->ws_col = con.dwWinSize.X;
	    syscall_printf ("WINSZ: (row=%d,col=%d)",
			   ((结构体 winsize *) arg)->ws_row,
			   ((结构体 winsize *) arg)->ws_col);
	    release_output_mutex ();
	    返回 0;
	  }
	否则
	  {
	    syscall_printf ("WINSZ failed");
	    __seterrno ();
	    release_output_mutex ();
	    返回 -1;
	  }
	release_output_mutex ();
	返回 0;
      情况 TIOCSWINSZ:
	release_output_mutex ();
	bg_check (SIGTTOU);
	返回 0;
      情况 KDGKBMETA:
	*(整数 *) arg = (con.metabit) ? K_METABIT : K_ESCPREFIX;
	release_output_mutex ();
	返回 0;
      情况 KDSKBMETA:
	如果 ((intptr_t) arg == K_METABIT)
	  con.metabit = TRUE;
	否则 如果 ((intptr_t) arg == K_ESCPREFIX)
	  con.metabit = FALSE;
	否则
	  {
	    set_errno (EINVAL);
	    release_output_mutex ();
	    返回 -1;
	  }
	release_output_mutex ();
	返回 0;
      情况 TIOCLINUX:
	如果 (*(无符号 字符 *) arg == 6)
	  {
	    *(无符号 字符 *) arg = (无符号 字符) con.nModifiers;
	    release_output_mutex ();
	    返回 0;
	  }
	set_errno (EINVAL);
	release_output_mutex ();
	返回 -1;
      情况 FIONREAD:
	{
	  DWORD n;
	  整数 ret = 0;
	  INPUT_RECORD inp[INREC_SIZE];
	  acquire_attach_mutex (mutex_timeout);
	  DWORD resume_pid = attach_console (con.owner);
	  BOOL r = PeekConsoleInputW (get_handle (), inp, INREC_SIZE, &n);
	  detach_console (resume_pid, con.owner);
	  release_attach_mutex ();
	  如果 (!r)
	    {
	      set_errno (EINVAL);
	      release_output_mutex ();
	      返回 -1;
	    }
	  布尔类型 saw_eol = 假;
	  循环 (DWORD i=0; i<n; i++)
	    如果 (inp[i].EventType == KEY_EVENT &&
		inp[i].Event.KeyEvent.bKeyDown &&
		inp[i].Event.KeyEvent.uChar.UnicodeChar)
	      {
		WCHAR wc = inp[i].Event.KeyEvent.uChar.UnicodeChar;
		字符 mbs[8];
		整数 len = con.con_to_str (mbs, 大小 (mbs), wc);
		如果 ((get_ttyp ()->ti.c_lflag & ICANON) &&
		    len == 1 && CCEQ (get_ttyp ()->ti.c_cc[VEOF], mbs[0]))
		  {
		    saw_eol = 真;
		    中断;
		  }
		ret += len;
		常量 字符 eols[] = {
		  '\n',
		  '\r',
		  (字符) get_ttyp ()->ti.c_cc[VEOL],
		  (字符) get_ttyp ()->ti.c_cc[VEOL2]
		};
		如果 ((get_ttyp ()->ti.c_lflag & ICANON) &&
		    len == 1 && memchr (eols, mbs[0], 大小 (eols)))
		  {
		    saw_eol = 真;
		    中断;
		  }
	      }
	  如果 ((get_ttyp ()->ti.c_lflag & ICANON) && !saw_eol)
	    *(整数 *) arg = 0;
	  否则
	    *(整数 *) arg = ret;
	  release_output_mutex ();
	  返回 0;
	}
	中断;
    }

  release_output_mutex ();
  返回 fhandler_base::ioctl (cmd, arg);
}

整数
fhandler_console::tcflush (整数 queue)
{
  整数 res = 0;
  如果 (queue == TCIFLUSH
      || queue == TCIOFLUSH)
    {
      /* tcflush() may be called inside the input_mutex,
	 however, mutex of Win32 can be acquired recursively. */
      acquire_input_mutex (mutex_timeout);
      acquire_attach_mutex (mutex_timeout);
      DWORD resume_pid = attach_console (con.owner);
      BOOL r = FlushConsoleInputBuffer (get_handle ());
      detach_console (resume_pid, con.owner);
      release_attach_mutex ();
      如果 (!r)
	{
	  __seterrno ();
	  res = -1;
	}
      con.num_processed = 0;
      eat_readahead (-1);
      ::input_ready = 假;
      con.cons_rapoi = NULL;
      release_input_mutex ();
    }
  返回 res;
}

整数
fhandler_console::tcsetattr (整数 a, 结构体 termios 常量 *t)
{
  get_ttyp ()->ti = *t;
  WaitForSingleObject (cons_mode_mutex, mutex_timeout);
  如果 (con.curr_input_mode == tty::cygwin)
    set_input_mode (tty::cygwin, t, &handle_set);
  如果 (con.curr_output_mode == tty::cygwin)
    set_output_mode (tty::cygwin, t, &handle_set);
  ReleaseMutex (cons_mode_mutex);
  返回 0;
}

整数
fhandler_console::tcgetattr (结构体 termios *t)
{
  *t = get_ttyp ()->ti;
  t->c_cflag |= CS8;
  返回 0;
}

fhandler_console::fhandler_console (fh_devices devunit) :
  fhandler_termios (), thread_sync_event (NULL),
  input_mutex (NULL), output_mutex (NULL), unit (MAX_CONS_DEV),
  num_input_events_processed (0)
{
  dev_referred_via = (dev_t) devunit;
  如果 (devunit > 0)
    dev ().parse (devunit);
  setup ();
  trunc_buf.len = 0;
}

空
dev_console::set_color (HANDLE h)
{
  WORD win_fg = fg;
  WORD win_bg = bg;
  如果 (reverse)
    {
      WORD save_fg = win_fg;
      win_fg = (win_bg & BACKGROUND_RED   ? FOREGROUND_RED   : 0) |
	       (win_bg & BACKGROUND_GREEN ? FOREGROUND_GREEN : 0) |
	       (win_bg & BACKGROUND_BLUE  ? FOREGROUND_BLUE  : 0) |
	       (win_bg & BACKGROUND_INTENSITY ? FOREGROUND_INTENSITY : 0);
      win_bg = (save_fg & FOREGROUND_RED   ? BACKGROUND_RED   : 0) |
	       (save_fg & FOREGROUND_GREEN ? BACKGROUND_GREEN : 0) |
	       (save_fg & FOREGROUND_BLUE  ? BACKGROUND_BLUE  : 0) |
	       (save_fg & FOREGROUND_INTENSITY ? BACKGROUND_INTENSITY : 0);
    }

  /* apply attributes */
  如果 (underline)
    win_fg = underline_color;
  /* emulate blink with bright background */
  如果 (blink)
    win_bg |= BACKGROUND_INTENSITY;
  如果 (intensity == INTENSITY_INVISIBLE)
    win_fg = win_bg;
  否则 如果 (intensity != INTENSITY_BOLD)
    /* nothing to do */;
    /* apply foreground intensity only in non-reverse mode! */
  否则 如果 (reverse)
    win_bg |= BACKGROUND_INTENSITY;
  否则
    win_fg |= FOREGROUND_INTENSITY;

  current_win32_attr = win_fg | win_bg;
  如果 (h)
    {
      acquire_attach_mutex (mutex_timeout);
      DWORD resume_pid = fhandler_console::attach_console (owner);
      SetConsoleTextAttribute (h, current_win32_attr);
      fhandler_console::detach_console (resume_pid, owner);
      release_attach_mutex ();
    }
}

#define FOREGROUND_ATTR_MASK (FOREGROUND_RED | FOREGROUND_GREEN | \
			      FOREGROUND_BLUE | FOREGROUND_INTENSITY)
#define BACKGROUND_ATTR_MASK (BACKGROUND_RED | BACKGROUND_GREEN | \
			      BACKGROUND_BLUE | BACKGROUND_INTENSITY)
空
dev_console::set_default_attr ()
{
  blink = underline = reverse = 假;
  intensity = INTENSITY_NORMAL;
  fg = default_color & FOREGROUND_ATTR_MASK;
  bg = default_color & BACKGROUND_ATTR_MASK;
  set_color (NULL);
}

整数
dev_console::set_cl_x (cltype x)
{
  如果 (x == cl_disp_beg || x == cl_buf_beg)
    返回 0;
  如果 (x == cl_disp_end)
    返回 dwWinSize.X - 1;
  如果 (x == cl_buf_end)
    返回 b.dwSize.X - 1;
  返回 b.dwCursorPosition.X;
}

整数
dev_console::set_cl_y (cltype y)
{
  如果 (y == cl_buf_beg)
    返回 0;
  如果 (y == cl_disp_beg)
    返回 b.srWindow.Top;
  如果 (y == cl_disp_end)
    返回 b.srWindow.Bottom;
  如果 (y == cl_buf_end)
    返回 b.dwSize.Y - 1;
  返回 b.dwCursorPosition.Y;
}

布尔类型
dev_console::scroll_window (HANDLE h, 整数 x1, 整数 y1, 整数 x2, 整数 y2)
{
  如果 (save_buf || x1 != 0 || x2 != dwWinSize.X - 1 || y1 != b.srWindow.Top
      || y2 != b.srWindow.Bottom || b.dwSize.Y <= dwWinSize.Y)
    返回 假;

  SMALL_RECT sr;
  整数 toscroll = dwEnd.Y - b.srWindow.Top + 1;
  sr.Left = sr.Right = dwEnd.X = 0;

  acquire_attach_mutex (mutex_timeout);
  DWORD resume_pid = fhandler_console::attach_console (owner);
  如果 (b.srWindow.Bottom + toscroll >= b.dwSize.Y)
    {
      /* So we're at the end of the buffer and scrolling the console window
	 would move us beyond the buffer.  What we do here is to scroll the
	 console buffer upward by just as much so that the current last line
	 becomes the last line just prior to the first window line.  That
	 keeps the end of the console buffer intact, as desired. */
      SMALL_RECT br;
      COORD dest;
      CHAR_INFO fill;

      br.Left = 0;
      br.Top = (b.srWindow.Bottom - b.srWindow.Top) + 1
	       - (b.dwSize.Y - dwEnd.Y - 1);
      br.Right = b.dwSize.X - 1;
      br.Bottom = b.dwSize.Y - 1;
      dest.X = dest.Y = 0;
      fill.Char.UnicodeChar = L' ';
      fill.Attributes = current_win32_attr;
      ScrollConsoleScreenBufferW (h, &br, NULL, dest, &fill);
      /* Since we're moving the console buffer under the console window
	 we only have to move the console window if the user scrolled the
	 window upwards.  The number of lines is the distance to the
	 buffer bottom. */
      toscroll = b.dwSize.Y - b.srWindow.Bottom - 1;
      /* Fix dwEnd to reflect the new cursor line.  Take the above scrolling
	 into account and subtract 1 to account for the increment below. */
      dwEnd.Y = b.dwCursorPosition.Y + toscroll - 1;
    }
  如果 (toscroll)
    {
      /* FIXME: For some reason SetConsoleWindowInfo does not correctly
	 set the scrollbars.  Calling SetConsoleCursorPosition here is
	 just a workaround which doesn't cover all cases.  In some scenarios
	 the scrollbars are still off by one console window size. */

      /* The reminder of the console buffer is big enough to simply move
         the console window.  We have to set the cursor first, otherwise
	 the scroll bars will not be corrected.  */
      SetConsoleCursorPosition (h, dwEnd);
      /* If the user scolled manually, setting the cursor position might scroll
         the console window so that the cursor is not at the top.  Correct
	 the action by moving the window down again so the cursor is one line
	 above the new window position. */
      GetConsoleScreenBufferInfo (h, &b);
      如果 (b.dwCursorPosition.Y >= b.srWindow.Top)
	toscroll = b.dwCursorPosition.Y - b.srWindow.Top + 1;
      /* Move the window accordingly. */
      sr.Top = sr.Bottom = toscroll;
      SetConsoleWindowInfo (h, FALSE, &sr);
    }
  /* Eventually set cursor to new end position at the top of the window. */
  dwEnd.Y++;
  SetConsoleCursorPosition (h, dwEnd);
  fhandler_console::detach_console (resume_pid, owner);
  release_attach_mutex ();
  /* Fix up console buffer info. */
  fillin (h);
  返回 真;
}

/*
 * Clear the screen context from x1/y1 to x2/y2 cell.
 * Negative values represents current screen dimensions
 */
空
fhandler_console::clear_screen (cltype xc1, cltype yc1, cltype xc2, cltype yc2)
{
  HANDLE h = get_output_handle ();
  SHORT oldEndY = con.dwEnd.Y;

  con.fillin (h);

  整数 x1 = con.set_cl_x (xc1);
  整数 y1 = con.set_cl_y (yc1);
  整数 x2 = con.set_cl_x (xc2);
  整数 y2 = con.set_cl_y (yc2);

  /* Make correction for the following situation:  The console buffer
     is only partially used and the user scrolled down into the as yet
     unused area so far that the cursor is outside the window buffer. */
  如果 (oldEndY < con.dwEnd.Y && oldEndY < con.b.srWindow.Top)
    {
      con.dwEnd.Y = con.b.dwCursorPosition.Y = oldEndY;
      y1 = con.b.srWindow.Top;
    }

  /* Detect special case - scroll the screen if we have a buffer in order to
     preserve the buffer. */
  如果 (!con.scroll_window (h, x1, y1, x2, y2))
    con.clear_screen (h, x1, y1, x2, y2);
}

空
dev_console::clear_screen (HANDLE h, 整数 x1, 整数 y1, 整数 x2, 整数 y2)
{
  COORD tlc;
  DWORD done;
  整数 num;

  num = abs (y1 - y2) * b.dwSize.X + abs (x1 - x2) + 1;

  如果 ((y2 * b.dwSize.X + x2) > (y1 * b.dwSize.X + x1))
    {
      tlc.X = x1;
      tlc.Y = y1;
    }
  否则
    {
      tlc.X = x2;
      tlc.Y = y2;
    }
  acquire_attach_mutex (mutex_timeout);
  DWORD resume_pid = fhandler_console::attach_console (owner);
  FillConsoleOutputCharacterW (h, L' ', num, tlc, &done);
  FillConsoleOutputAttribute (h, current_win32_attr, num, tlc, &done);
  fhandler_console::detach_console (resume_pid, owner);
  release_attach_mutex ();
}

空
fhandler_console::cursor_set (布尔类型 rel_to_top, 整数 x, 整数 y)
{
  COORD pos;

  con.fillin (get_output_handle ());
#if 0
  /* Setting y to the current b.srWindow.Bottom here is the reason that the window
     isn't scrolled back to the current cursor position like it's done in
     any other terminal.  Rather, the curser is forced to the bottom of the
     currently scrolled region.  This breaks the console buffer content if
     output is generated while the user had the window scrolled back.  This
     behaviour is very old, it has no matching ChangeLog entry.
     Just disable for now but keep the code in for future reference. */
  如果 (y > con.b.srWindow.Bottom)
    y = con.b.srWindow.Bottom;
  否则
#endif
  如果 (y < 0)
    y = 0;
  否则 如果 (rel_to_top)
    y += con.b.srWindow.Top;

  如果 (x > con.dwWinSize.X)
    x = con.dwWinSize.X - 1;
  否则 如果 (x < 0)
    x = 0;

  pos.X = x;
  pos.Y = y;
  acquire_attach_mutex (mutex_timeout);
  DWORD resume_pid = attach_console (con.owner);
  SetConsoleCursorPosition (get_output_handle (), pos);
  detach_console (resume_pid, con.owner);
  release_attach_mutex ();
}

空
fhandler_console::cursor_rel (整数 x, 整数 y)
{
  con.fillin (get_output_handle ());
  x += con.b.dwCursorPosition.X;
  y += con.b.dwCursorPosition.Y;
  cursor_set (假, x, y);
}

空
fhandler_console::cursor_get (整数 *x, 整数 *y)
{
  con.fillin (get_output_handle ());
  *y = con.b.dwCursorPosition.Y;
  *x = con.b.dwCursorPosition.X;
}

/* VT100 line drawing graphics mode maps `abcdefghijklmnopqrstuvwxyz{|}~ to
   graphical characters */
静态 常量 宽字符 __vt100_conv[31] = {
	0x25C6, /* Black Diamond */
	0x2592, /* Medium Shade */
	0x2409, /* Symbol for Horizontal Tabulation */
	0x240C, /* Symbol for Form Feed */
	0x240D, /* Symbol for Carriage Return */
	0x240A, /* Symbol for Line Feed */
	0x00B0, /* Degree Sign */
	0x00B1, /* Plus-Minus Sign */
	0x2424, /* Symbol for Newline */
	0x240B, /* Symbol for Vertical Tabulation */
	0x2518, /* Box Drawings Light Up And Left */
	0x2510, /* Box Drawings Light Down And Left */
	0x250C, /* Box Drawings Light Down And Right */
	0x2514, /* Box Drawings Light Up And Right */
	0x253C, /* Box Drawings Light Vertical And Horizontal */
	0x23BA, /* Horizontal Scan Line-1 */
	0x23BB, /* Horizontal Scan Line-3 */
	0x2500, /* Box Drawings Light Horizontal */
	0x23BC, /* Horizontal Scan Line-7 */
	0x23BD, /* Horizontal Scan Line-9 */
	0x251C, /* Box Drawings Light Vertical And Right */
	0x2524, /* Box Drawings Light Vertical And Left */
	0x2534, /* Box Drawings Light Up And Horizontal */
	0x252C, /* Box Drawings Light Down And Horizontal */
	0x2502, /* Box Drawings Light Vertical */
	0x2264, /* Less-Than Or Equal To */
	0x2265, /* Greater-Than Or Equal To */
	0x03C0, /* Greek Small Letter Pi */
	0x2260, /* Not Equal To */
	0x00A3, /* Pound Sign */
	0x00B7, /* Middle Dot */
};

内联 布尔类型
fhandler_console::write_console (PWCHAR buf, DWORD len, DWORD& done)
{
  如果 (con.iso_2022_G1
	? con.vt100_graphics_mode_G1
	: con.vt100_graphics_mode_G0)
    循环 (DWORD i = 0; i < len; i ++)
      如果 (buf[i] >= (无符号 字符) '`' && buf[i] <= (无符号 字符) '~')
	buf[i] = __vt100_conv[buf[i] - (无符号 字符) '`'];

  如果 (len > 0)
    last_char = buf[len-1];

  当 (len > 0)
    {
      DWORD nbytes = len > MAX_WRITE_CHARS ? MAX_WRITE_CHARS : len;
      acquire_attach_mutex (mutex_timeout);
      DWORD resume_pid = attach_console (con.owner);
      BOOL r = WriteConsoleW (get_output_handle (), buf, nbytes, &done, 0);
      detach_console (resume_pid, con.owner);
      release_attach_mutex ();
      如果 (!r)
	{
	  __seterrno ();
	  返回 假;
	}
      len -= done;
      buf += done;
    }
  返回 真;
}

/* The following three functions were adapted (i.e., mildly modified) from
   http://stackoverflow.com/questions/14699043/replacement-to-systemcolor */

/* Split a rectangular region into two smaller rectangles based on the
   largest dimension. */
静态 空
区域拆分 (PCHAR_INFO& buf, COORD& bufsiz, SMALL_RECT& region,
	      PCHAR_INFO& buf_b, COORD& bufsiz_b, SMALL_RECT& region_b)
{
  region_b = region;
  bufsiz_b = bufsiz;

  SHORT half = (1 + region.Bottom - region.Top) / 2;
  region_b.Top += half;
  region.Bottom = (bufsiz.Y = region_b.Top) - 1;
  buf_b = buf + (half * (1 + region.Right));
  bufsiz_b.Y = region_b.Bottom - region_b.Top;
}

/* Utility function to figure out the distance between two points. */
静态 SHORT
差值 (SHORT first, SHORT second)
{
  返回 (second >= first) ? (second - first + 1) : 0;
}

/* Subdivide the ReadConsoleInput operation into smaller and smaller chunks as
   needed until it succeeds in reading the entire screen buffer. */
静态 BOOL
读控制台输出包装 (HANDLE h, PCHAR_INFO buf, COORD bufsiz,
			  SMALL_RECT region)
{
  COORD coord = {};
  SHORT width = 差值 (region.Left, region.Right);
  SHORT height = 差值 (region.Top, region.Bottom);

  如果 ((width == 0) || (height == 0))
    返回 TRUE;

  BOOL success = ReadConsoleOutputW (h, buf, bufsiz, coord, &region);
  如果 (success)
    /* it worked */;
  否则 如果 (GetLastError () == ERROR_NOT_ENOUGH_MEMORY && (width * height) > 1)
    {
      PCHAR_INFO buf_b;
      COORD bufsiz_b;
      SMALL_RECT region_b;
      区域拆分 (buf, bufsiz, region, buf_b, bufsiz_b, region_b);
      success = 读控制台输出包装 (h, buf, bufsiz, region)
		&& 读控制台输出包装 (h, buf_b, bufsiz_b, region_b);
    }
  返回 success;
}

空
dev_console::save_restore (HANDLE h, 字符 c)
{
  如果 (c == 'h') /* save */
    {
      fillin (h);
      save_bufsize.X = b.dwSize.X;
      如果 ((save_bufsize.Y = dwEnd.Y + 1) > b.dwSize.Y)
	save_bufsize.X = b.dwSize.Y;

      如果 (save_buf)
	cfree (save_buf);
      size_t screen_size = 大小 (CHAR_INFO) * save_bufsize.X * save_bufsize.Y;
      save_buf = (PCHAR_INFO) cmalloc_abort (HEAP_1_BUF, screen_size);

      save_cursor = b.dwCursorPosition;	/* Remember where we were. */
      save_top = b.srWindow.Top;

      SMALL_RECT now = {};		/* Read the whole buffer */
      now.Bottom = save_bufsize.Y - 1;
      now.Right = save_bufsize.X - 1;
      acquire_attach_mutex (mutex_timeout);
      DWORD resume_pid = fhandler_console::attach_console (owner);
      如果 (!读控制台输出包装 (h, save_buf, save_bufsize, now))
	debug_printf ("ReadConsoleOutputWrapper(h, ...) failed during save, %E");
      fhandler_console::detach_console (resume_pid, owner);
      release_attach_mutex ();

      /* Position at top of buffer */
      COORD cob = {};
      acquire_attach_mutex (mutex_timeout);
      resume_pid = fhandler_console::attach_console (owner);
      如果 (!SetConsoleCursorPosition (h, cob))
	debug_printf ("SetConsoleCursorInfo(%p, ...) failed during save, %E", h);
      fhandler_console::detach_console (resume_pid, owner);
      release_attach_mutex ();

      /* Clear entire buffer */
      clear_screen (h, 0, 0, now.Right, now.Bottom);
      b.dwCursorPosition.X = b.dwCursorPosition.Y = dwEnd.X = dwEnd.Y = 0;
    }
  否则 如果 (save_buf)
    {
      COORD cob = {};
      SMALL_RECT now = {};
      now.Bottom = save_bufsize.Y - 1;
      now.Right = save_bufsize.X - 1;
      /* Restore whole buffer */
      clear_screen (h, 0, 0, b.dwSize.X - 1, b.dwSize.Y - 1);
      acquire_attach_mutex (mutex_timeout);
      DWORD resume_pid = fhandler_console::attach_console (owner);
      BOOL res = WriteConsoleOutputW (h, save_buf, save_bufsize, cob, &now);
      fhandler_console::detach_console (resume_pid, owner);
      release_attach_mutex ();
      如果 (!res)
	debug_printf ("WriteConsoleOutputW failed, %E");

      cfree (save_buf);
      save_buf = NULL;

      cob.X = 0;
      cob.Y = save_top;
      /* CGF: NOOP?  Doesn't seem to position screen as expected */
      /* Temporarily position at top of screen */
      acquire_attach_mutex (mutex_timeout);
      resume_pid = fhandler_console::attach_console (owner);
      如果 (!SetConsoleCursorPosition (h, cob))
	debug_printf ("SetConsoleCursorInfo(%p, cob) failed during restore, %E", h);
      /* Position where we were previously */
      如果 (!SetConsoleCursorPosition (h, save_cursor))
	debug_printf ("SetConsoleCursorInfo(%p, save_cursor) failed during restore, %E", h);
      fhandler_console::detach_console (resume_pid, owner);
      release_attach_mutex ();
      /* Get back correct version of buffer information */
      dwEnd.X = dwEnd.Y = 0;
      fillin (h);
    }
}

#define BAK 1
#define ESC 2
#define NOR 0
#define IGN 4
#if 1
#define ERR 5
#else
#define ERR NOR
#endif
#define DWN 6
#define BEL 7
#define TAB 8 /* We should't let the console deal with these */
#define CR 13
#define LF 10
#define SO 14
#define SI 15

静态 常量 字符 base_chars[256] =
{
/*00 01 02 03 04 05 06 07 */ IGN, ERR, ERR, NOR, NOR, NOR, NOR, BEL,
/*08 09 0A 0B 0C 0D 0E 0F */ BAK, TAB, DWN, ERR, ERR, CR,  SO,  SI,
/*10 11 12 13 14 15 16 17 */ NOR, NOR, ERR, ERR, ERR, ERR, ERR, ERR,
/*18 19 1A 1B 1C 1D 1E 1F */ NOR, NOR, ERR, ESC, ERR, ERR, ERR, ERR,
/*   !  "  #  $  %  &  '  */ NOR, NOR, NOR, NOR, NOR, NOR, NOR, NOR,
/*(  )  *  +  ,  -  .  /  */ NOR, NOR, NOR, NOR, NOR, NOR, NOR, NOR,
/*0  1  2  3  4  5  6  7  */ NOR, NOR, NOR, NOR, NOR, NOR, NOR, NOR,
/*8  9  :  ;  <  =  >  ?  */ NOR, NOR, NOR, NOR, NOR, NOR, NOR, NOR,
/*@  A  B  C  D  E  F  G  */ NOR, NOR, NOR, NOR, NOR, NOR, NOR, NOR,
/*H  I  J  K  L  M  N  O  */ NOR, NOR, NOR, NOR, NOR, NOR, NOR, NOR,
/*P  Q  R  S  T  U  V  W  */ NOR, NOR, NOR, NOR, NOR, NOR, NOR, NOR,
/*X  Y  Z  [  \  ]  ^  _  */ NOR, NOR, NOR, NOR, NOR, NOR, NOR, NOR,
/*`  a  b  c  d  e  f  g  */ NOR, NOR, NOR, NOR, NOR, NOR, NOR, NOR,
/*h  i  j  k  l  m  n  o  */ NOR, NOR, NOR, NOR, NOR, NOR, NOR, NOR,
/*p  q  r  s  t  u  v  w  */ NOR, NOR, NOR, NOR, NOR, NOR, NOR, NOR,
/*x  y  z  {  |  }  ~  7F */ NOR, NOR, NOR, NOR, NOR, NOR, NOR, NOR,
/*80 81 82 83 84 85 86 87 */ NOR, NOR, NOR, NOR, NOR, NOR, NOR, NOR,
/*88 89 8A 8B 8C 8D 8E 8F */ NOR, NOR, NOR, NOR, NOR, NOR, NOR, NOR,
/*90 91 92 93 94 95 96 97 */ NOR, NOR, NOR, NOR, NOR, NOR, NOR, NOR,
/*98 99 9A 9B 9C 9D 9E 9F */ NOR, NOR, NOR, NOR, NOR, NOR, NOR, NOR,
/*A0 A1 A2 A3 A4 A5 A6 A7 */ NOR, NOR, NOR, NOR, NOR, NOR, NOR, NOR,
/*A8 A9 AA AB AC AD AE AF */ NOR, NOR, NOR, NOR, NOR, NOR, NOR, NOR,
/*B0 B1 B2 B3 B4 B5 B6 B7 */ NOR, NOR, NOR, NOR, NOR, NOR, NOR, NOR,
/*B8 B9 BA BB BC BD BE BF */ NOR, NOR, NOR, NOR, NOR, NOR, NOR, NOR,
/*C0 C1 C2 C3 C4 C5 C6 C7 */ NOR, NOR, NOR, NOR, NOR, NOR, NOR, NOR,
/*C8 C9 CA CB CC CD CE CF */ NOR, NOR, NOR, NOR, NOR, NOR, NOR, NOR,
/*D0 D1 D2 D3 D4 D5 D6 D7 */ NOR, NOR, NOR, NOR, NOR, NOR, NOR, NOR,
/*D8 D9 DA DB DC DD DE DF */ NOR, NOR, NOR, NOR, NOR, NOR, NOR, NOR,
/*E0 E1 E2 E3 E4 E5 E6 E7 */ NOR, NOR, NOR, NOR, NOR, NOR, NOR, NOR,
/*E8 E9 EA EB EC ED EE EF */ NOR, NOR, NOR, NOR, NOR, NOR, NOR, NOR,
/*F0 F1 F2 F3 F4 F5 F6 F7 */ NOR, NOR, NOR, NOR, NOR, NOR, NOR, NOR,
/*F8 F9 FA FB FC FD FE FF */ NOR, NOR, NOR, NOR, NOR, NOR, NOR, NOR };

静态 常量 字符 table256[256] =
{
   0, 4, 2, 6, 1, 5, 3, 7, 8,12,10,14, 9,13,11,15,
   0, 1, 1, 1, 9, 9, 2, 3, 3, 3, 3, 9, 2, 3, 3, 3,
   3,11, 2, 3, 3, 3,11,11,10, 3, 3,11,11,11,10,10,
  11,11,11,11, 4, 5, 5, 5, 5, 9, 6, 8, 8, 8, 8, 9,
   6, 8, 8, 8, 8, 7, 6, 8, 8, 8, 7, 7, 6, 8, 8, 7,
   7,11,10,10, 7, 7,11,11, 4, 5, 5, 5, 5,13, 6, 8,
   8, 8, 8, 7, 6, 8, 8, 8, 7, 7, 6, 8, 8, 7, 7, 7,
   6, 8, 7, 7, 7, 7,14, 7, 7, 7, 7, 7, 4, 5, 5, 5,
  13,13, 6, 8, 8, 8, 7, 7, 6, 8, 8, 7, 7, 7, 6, 8,
   7, 7, 7, 7,14, 7, 7, 7, 7, 7,14, 7, 7, 7, 7,15,
  12, 5, 5,13,13,13, 6, 8, 8, 7, 7,13, 6, 8, 7, 7,
   7, 7,14, 7, 7, 7, 7, 7,14, 7, 7, 7, 7,15,14,14,
   7, 7,15,15,12,12,13,13,13,13,12,12, 7, 7,13,13,
  14, 7, 7, 7, 7, 7,14, 7, 7, 7, 7,15,14,14, 7, 7,
  15,15,14,14, 7,15,15,15, 0, 0, 0, 0, 0, 0, 8, 8,
   8, 8, 8, 8, 8, 8, 8, 8, 7, 7, 7, 7, 7, 7,15,15
};

空
fhandler_console::char_command (字符 c)
{
  整数 x, y, n;
  字符 buf[40];
  宽字符 bufw[40];
  整数 r, g, b;

  如果 (wincap.has_con_24bit_colors () && !con_is_legacy)
    {
      /* For xterm compatible mode */
      开关 (c)
	{
#if 0 /* These sequences, which are supported by real xterm, are
	 not supported by xterm compatible mode. Therefore they
	 were implemented once. However, these are not declared
	 in terminfo of xterm-256color, therefore, 做 not appear
	 to be necessary. */
	情况 '`': /* HPA */
	  如果 (con.args[0] == 0)
	    con.args[0] = 1;
	  cursor_get (&x, &y);
	  cursor_set (假, con.args[0]-1, y);
	  中断;
	情况 'a': /* HPR */
	  如果 (con.args[0] == 0)
	    con.args[0] = 1;
	  cursor_rel (con.args[0], 0);
	  中断;
	情况 'e': /* VPR */
	  如果 (con.args[0] == 0)
	    con.args[0] = 1;
	  cursor_rel (0, con.args[0]);
	  中断;
#endif
	情况 'b': /* REP */
	  wpbuf_put (c);
	  如果 (wincap.has_con_esc_rep ())
	    /* Just send the sequence */
	    wpbuf_send ();
	  否则 如果 (last_char && last_char != L'\n')
	    {
	      acquire_attach_mutex (mutex_timeout);
	      DWORD resume_pid = attach_console (con.owner);
	      循环 (整数 i = 0; i < con.args[0]; i++)
		WriteConsoleW (get_output_handle (), &last_char, 1, 0, 0);
	      detach_console (resume_pid, con.owner);
	      release_attach_mutex ();
	    }
	  中断;
	情况 'r': /* DECSTBM */
	  con.scroll_region.Top = con.args[0] ? con.args[0] - 1 : 0;
	  con.scroll_region.Bottom = con.args[1] ? con.args[1] - 1 : -1;
	  wpbuf_put (c);
	  /* Just send the sequence */
	  wpbuf_send ();
	  中断;
	情况 'L': /* IL */
	  如果 (wincap.has_con_broken_il_dl ())
	    {
	      /* Use "CSI Ps T" instead */
	      cursor_get (&x, &y);
	      如果 (y < srTop || y > srBottom)
		中断;
	      如果 (y == con.b.srWindow.Bottom)
		{
		  acquire_attach_mutex (mutex_timeout);
		  DWORD resume_pid = attach_console (con.owner);
		  WriteConsoleW (get_output_handle (), L"\033[2K", 4, 0, 0);
		  detach_console (resume_pid, con.owner);
		  release_attach_mutex ();
		  中断;
		}
	      acquire_attach_mutex (mutex_timeout);
	      DWORD resume_pid = attach_console (con.owner);
	      如果 (y == con.b.srWindow.Top
		  && srBottom == con.b.srWindow.Bottom)
		{
		  /* Erase scroll down area */
		  n = con.args[0] ? : 1;
		  __small_swprintf (bufw, L"\033[%d;1H\033[J\033[%d;%dH",
				    srBottom - (n-1) - con.b.srWindow.Top + 1,
				    y + 1 - con.b.srWindow.Top, x + 1);
		  WriteConsoleW (get_output_handle (),
				 bufw, wcslen (bufw), 0, 0);
		}
	      __small_swprintf (bufw, L"\033[%d;%dr",
				y + 1 - con.b.srWindow.Top,
				srBottom + 1 - con.b.srWindow.Top);
	      WriteConsoleW (get_output_handle (), bufw, wcslen (bufw), 0, 0);
	      wpbuf_put ('T');
	      wpbuf_send ();
	      __small_swprintf (bufw, L"\033[%d;%dr",
				srTop + 1 - con.b.srWindow.Top,
				srBottom + 1 - con.b.srWindow.Top);
	      WriteConsoleW (get_output_handle (), bufw, wcslen (bufw), 0, 0);
	      __small_swprintf (bufw, L"\033[%d;%dH",
				y + 1 - con.b.srWindow.Top, x + 1);
	      WriteConsoleW (get_output_handle (), bufw, wcslen (bufw), 0, 0);
	      detach_console (resume_pid, con.owner);
	      release_attach_mutex ();
	    }
	  否则
	    {
	      wpbuf_put (c);
	      /* Just send the sequence */
	      wpbuf_send ();
	    }
	  中断;
	情况 'M': /* DL */
	  如果 (wincap.has_con_broken_il_dl ())
	    {
	      /* Use "CSI Ps S" instead */
	      cursor_get (&x, &y);
	      如果 (y < srTop || y > srBottom)
		中断;
	      如果 (y == con.b.srWindow.Bottom)
		{
		  acquire_attach_mutex (mutex_timeout);
		  DWORD resume_pid = attach_console (con.owner);
		  WriteConsoleW (get_output_handle (), L"\033[2K", 4, 0, 0);
		  detach_console (resume_pid, con.owner);
		  release_attach_mutex ();
		  中断;
		}
	      __small_swprintf (bufw, L"\033[%d;%dr",
				y + 1 - con.b.srWindow.Top,
				srBottom + 1 - con.b.srWindow.Top);
	      acquire_attach_mutex (mutex_timeout);
	      DWORD resume_pid = attach_console (con.owner);
	      WriteConsoleW (get_output_handle (), bufw, wcslen (bufw), 0, 0);
	      wpbuf_put ('S');
	      wpbuf_send ();
	      __small_swprintf (bufw, L"\033[%d;%dr",
				srTop + 1 - con.b.srWindow.Top,
				srBottom + 1 - con.b.srWindow.Top);
	      WriteConsoleW (get_output_handle (), bufw, wcslen (bufw), 0, 0);
	      __small_swprintf (bufw, L"\033[%d;%dH",
				y + 1 - con.b.srWindow.Top, x + 1);
	      WriteConsoleW (get_output_handle (), bufw, wcslen (bufw), 0, 0);
	      detach_console (resume_pid, con.owner);
	      release_attach_mutex ();
	    }
	  否则
	    {
	      wpbuf_put (c);
	      /* Just send the sequence */
	      wpbuf_send ();
	    }
	  中断;
	情况 'J': /* ED */
	  wpbuf_put (c);
	  如果 (con.args[0] == 3 && con.savey >= 0)
	    {
	      con.fillin (get_output_handle ());
	      con.savey -= con.b.srWindow.Top;
	    }
	  如果 (con.args[0] == 3 && wincap.has_con_broken_csi3j ())
	    { /* Workaround for broken CSI3J in Win10 1809 */
	      CONSOLE_SCREEN_BUFFER_INFO sbi;
	      acquire_attach_mutex (mutex_timeout);
	      DWORD resume_pid = attach_console (con.owner);
	      GetConsoleScreenBufferInfo (get_output_handle (), &sbi);
	      SMALL_RECT r = {0, sbi.srWindow.Top,
		(SHORT) (sbi.dwSize.X - 1), (SHORT) (sbi.dwSize.Y - 1)};
	      CHAR_INFO f = {' ', sbi.wAttributes};
	      COORD d = {0, 0};
	      ScrollConsoleScreenBufferA (get_output_handle (),
					  &r, NULL, d, &f);
	      SetConsoleCursorPosition (get_output_handle (), d);
	      d = sbi.dwCursorPosition;
	      d.Y -= sbi.srWindow.Top;
	      SetConsoleCursorPosition (get_output_handle (), d);
	      detach_console (resume_pid, con.owner);
	      release_attach_mutex ();
	    }
	  否则
	    /* Just send the sequence */
	    wpbuf_send ();
	  中断;
	情况 'h': /* DECSET */
	情况 'l': /* DECRST */
	  wpbuf_put (c);
	  /* Just send the sequence */
	  wpbuf_send ();
	  如果 (con.saw_question_mark)
	    {
	      布尔类型 need_fix_tab_position = 假;
	      循环 (整数 i = 0; i < con.nargs; i++)
		{
		  如果 (con.args[i] == 1049)
		    {
		      con.screen_alternated = (c == 'h');
		      need_fix_tab_position = wincap.has_con_broken_tabs ();
		    }
		  如果 (con.args[i] == 1) /* DECCKM */
		    con.cursor_key_app_mode = (c == 'h');
		  如果 (con.args[i] == 9001) /* win32-input-mode (https://github.com/microsoft/terminal/blob/main/doc/specs/%234999%20-%20Improved%20keyboard%20handling%20in%20Conpty.md) */
		    con.need_win32_input_mode_fix = (c == 'h');
		}
	      /* Call fix_tab_position() if screen has been alternated. */
	      如果 (need_fix_tab_position)
		fix_tab_position (get_output_handle (), con.owner);
	    }
	  中断;
	情况 'p':
	  如果 (con.saw_exclamation_mark) /* DECSTR Soft reset */
	    {
	      con.scroll_region.Top = 0;
	      con.scroll_region.Bottom = -1;
	      con.savex = con.savey = -1;
	      con.cursor_key_app_mode = 假;
	    }
	  wpbuf_put (c);
	  /* Just send the sequence */
	  wpbuf_send ();
	  中断;
	情况 'm':
	  如果 (con.saw_greater_than_sign)
	    中断; /* Ignore unsupported CSI > Pm m */
	  /* Text attribute settings */
	  wpbuf_put (c);
	  /* Just send the sequence */
	  wpbuf_send ();
	  中断;
	默认:
	  /* Other escape sequences */
	  wpbuf_put (c);
	  /* Just send the sequence */
	  wpbuf_send ();
	  中断;
	}
      返回;
    }

  /* For legacy cygwin treminal */
  开关 (c)
    {
    情况 'm':   /* Set Graphics Rendition */
       循环 (整数 i = 0; i < con.nargs; i++)
	 开关 (con.args[i])
	   {
	     情况 0:    /* normal color */
	       con.set_default_attr ();
	       中断;
	     情况 1:    /* bold */
	       con.intensity = INTENSITY_BOLD;
	       中断;
	     情况 2:	/* dim */
	       con.intensity = INTENSITY_DIM;
	       中断;
	     情况 4:	/* underlined */
	       con.underline = 1;
	       中断;
	     情况 5:    /* blink mode */
	       con.blink = 真;
	       中断;
	     情况 7:    /* reverse */
	       con.reverse = 真;
	       中断;
	     情况 8:    /* invisible */
	       con.intensity = INTENSITY_INVISIBLE;
	       中断;
	     情况 10:   /* end alternate charset */
	       con.alternate_charset_active = 假;
	       中断;
	     情况 11:   /* start alternate charset */
	       con.alternate_charset_active = 真;
	       中断;
	     情况 22:
	     情况 28:
	       con.intensity = INTENSITY_NORMAL;
	       中断;
	     情况 24:
	       con.underline = 假;
	       中断;
	     情况 25:
	       con.blink = 假;
	       中断;
	     情况 27:
	       con.reverse = 假;
	       中断;
	     情况 30:		/* BLACK foreground */
	       con.fg = 0;
	       中断;
	     情况 31:		/* RED foreground */
	       con.fg = FOREGROUND_RED;
	       中断;
	     情况 32:		/* GREEN foreground */
	       con.fg = FOREGROUND_GREEN;
	       中断;
	     情况 33:		/* YELLOW foreground */
	       con.fg = FOREGROUND_RED | FOREGROUND_GREEN;
	       中断;
	     情况 34:		/* BLUE foreground */
	       con.fg = FOREGROUND_BLUE;
	       中断;
	     情况 35:		/* MAGENTA foreground */
	       con.fg = FOREGROUND_RED | FOREGROUND_BLUE;
	       中断;
	     情况 36:		/* CYAN foreground */
	       con.fg = FOREGROUND_BLUE | FOREGROUND_GREEN;
	       中断;
	     情况 37:		/* WHITE foreg */
	       con.fg = FOREGROUND_BLUE | FOREGROUND_GREEN | FOREGROUND_RED;
	       中断;
	     情况 38:
	       如果 (con.nargs < i + 2)
		 /* Sequence error (abort) */
		 中断;
	       开关 (con.args[i + 1])
		 {
		 情况 2:
		   如果 (con.nargs < i + 5)
		     /* Sequence error (abort) */
		     中断;
		   r = con.args[i + 2];
		   g = con.args[i + 3];
		   b = con.args[i + 4];
		   r = r < (95 + 1) / 2 ? 0 : r > 255 ? 5 : (r - 55 + 20) / 40;
		   g = g < (95 + 1) / 2 ? 0 : g > 255 ? 5 : (g - 55 + 20) / 40;
		   b = b < (95 + 1) / 2 ? 0 : b > 255 ? 5 : (b - 55 + 20) / 40;
		   con.fg = table256[16 + r*36 + g*6 + b];
		   i += 4;
		   中断;
		 情况 5:
		   如果 (con.nargs < i + 3)
		     /* Sequence error (abort) */
		     中断;
		   {
		     整数 idx = con.args[i + 2];
		     如果 (idx < 0)
		       idx = 0;
		     如果 (idx > 255)
		       idx = 255;
		     con.fg = table256[idx];
		     i += 2;
		   }
		   中断;
		 }
	       中断;
	     情况 39:
	       con.fg = con.default_color & FOREGROUND_ATTR_MASK;
	       中断;
	     情况 40:		/* BLACK background */
	       con.bg = 0;
	       中断;
	     情况 41:		/* RED background */
	       con.bg = BACKGROUND_RED;
	       中断;
	     情况 42:		/* GREEN background */
	       con.bg = BACKGROUND_GREEN;
	       中断;
	     情况 43:		/* YELLOW background */
	       con.bg = BACKGROUND_RED | BACKGROUND_GREEN;
	       中断;
	     情况 44:		/* BLUE background */
	       con.bg = BACKGROUND_BLUE;
	       中断;
	     情况 45:		/* MAGENTA background */
	       con.bg = BACKGROUND_RED | BACKGROUND_BLUE;
	       中断;
	     情况 46:		/* CYAN background */
	       con.bg = BACKGROUND_BLUE | BACKGROUND_GREEN;
	       中断;
	     情况 47:    /* WHITE background */
	       con.bg = BACKGROUND_BLUE | BACKGROUND_GREEN | BACKGROUND_RED;
	       中断;
	     情况 48:
	       如果 (con.nargs < i + 2)
		 /* Sequence error (abort) */
		 中断;
	       开关 (con.args[i + 1])
		 {
		 情况 2:
		   如果 (con.nargs < i + 5)
		     /* Sequence error (abort) */
		     中断;
		   r = con.args[i + 2];
		   g = con.args[i + 3];
		   b = con.args[i + 4];
		   r = r < (95 + 1) / 2 ? 0 : r > 255 ? 5 : (r - 55 + 20) / 40;
		   g = g < (95 + 1) / 2 ? 0 : g > 255 ? 5 : (g - 55 + 20) / 40;
		   b = b < (95 + 1) / 2 ? 0 : b > 255 ? 5 : (b - 55 + 20) / 40;
		   con.bg = table256[16 + r*36 + g*6 + b] << 4;
		   i += 4;
		   中断;
		 情况 5:
		   如果 (con.nargs < i + 3)
		     /* Sequence error (abort) */
		     中断;
		   {
		     整数 idx = con.args[i + 2];
		     如果 (idx < 0)
		       idx = 0;
		     如果 (idx > 255)
		       idx = 255;
		     con.bg = table256[idx] << 4;
		     i += 2;
		   }
		   中断;
		 }
	       中断;
	     情况 49:
	       con.bg = con.default_color & BACKGROUND_ATTR_MASK;
	       中断;
	   }
       con.set_color (get_output_handle ());
      中断;
    情况 'q': /* Set cursor style (DECSCUSR) */
      如果 (con.saw_space)
	{
	    CONSOLE_CURSOR_INFO console_cursor_info;
	    acquire_attach_mutex (mutex_timeout);
	    DWORD resume_pid = attach_console (con.owner);
	    GetConsoleCursorInfo (get_output_handle (), &console_cursor_info);
	    开关 (con.args[0])
	      {
		情况 0: /* blinking block */
		情况 1: /* blinking block (default) */
		情况 2: /* steady block */
		  console_cursor_info.dwSize = 100;
		  SetConsoleCursorInfo (get_output_handle (),
					&console_cursor_info);
		  中断;
		情况 3: /* blinking underline */
		情况 4: /* steady underline */
		  console_cursor_info.dwSize = 10; /* or Windows default 25? */
		  SetConsoleCursorInfo (get_output_handle (),
					&console_cursor_info);
		  中断;
		默认: /* use value as percentage */
		  console_cursor_info.dwSize = con.args[0];
		  SetConsoleCursorInfo (get_output_handle (),
					&console_cursor_info);
		  中断;
	      }
	    detach_console (resume_pid, con.owner);
	    release_attach_mutex ();
	}
      中断;
    情况 'h':
    情况 'l':
      如果 (!con.saw_question_mark)
	{
	  开关 (con.args[0])
	    {
	    情况 4:    /* Insert mode */
	      con.insert_mode = (c == 'h') ? 真 : 假;
	      syscall_printf ("insert mode %sabled",
			      con.insert_mode ? "en" : "dis");
	      中断;
	    }
	  中断;
	}
      开关 (con.args[0])
	{
	情况 25: /* Show/Hide Cursor (DECTCEM) */
	  {
	    CONSOLE_CURSOR_INFO console_cursor_info;
	    acquire_attach_mutex (mutex_timeout);
	    DWORD resume_pid = attach_console (con.owner);
	    GetConsoleCursorInfo (get_output_handle (), & console_cursor_info);
	    如果 (c == 'h')
	      console_cursor_info.bVisible = TRUE;
	    否则
	      console_cursor_info.bVisible = FALSE;
	    SetConsoleCursorInfo (get_output_handle (), & console_cursor_info);
	    detach_console (resume_pid, con.owner);
	    release_attach_mutex ();
	    中断;
	  }
	情况 47:   /* Save/Restore screen */
	  con.save_restore (get_output_handle (), c);
	  中断;

	情况 67: /* DECBKM ("DEC Backarrow Key Mode") */
	  con.backspace_keycode = (c == 'h' ? CTRL('H') : CERASE);
	  中断;

	情况 1000: /* Mouse tracking */
	  con.use_mouse = (c == 'h') ? 1 : 0;
	  中断;

	情况 1002: /* Mouse button event tracking */
	  con.use_mouse = (c == 'h') ? 2 : 0;
	  中断;

	情况 1003: /* Mouse any event tracking */
	  con.use_mouse = (c == 'h') ? 3 : 0;
	  中断;

	情况 1004: /* Focus in/out event reporting */
	  con.use_focus = (c == 'h') ? 真 : 假;
	  中断;

	情况 1005: /* Extended mouse mode */
	  con.ext_mouse_mode5 = c == 'h';
	  中断;

	情况 1006: /* SGR extended mouse mode */
	  con.ext_mouse_mode6 = c == 'h';
	  中断;

	情况 1015: /* Urxvt extended mouse mode */
	  con.ext_mouse_mode15 = c == 'h';
	  中断;

	情况 2000: /* Raw keyboard mode */
	  set_raw_win32_keyboard_mode ((c == 'h') ? 真 : 假);
	  中断;

	默认: /* Ignore */
	  syscall_printf ("unknown h/l command: %d", con.args[0]);
	  中断;
	}
      中断;
    情况 'J':
      开关 (con.args[0])
	{
	情况 0:			/* Clear to end of screen */
	  clear_screen (cl_curr_pos, cl_curr_pos, cl_disp_end, cl_disp_end);
	  中断;
	情况 1:			/* Clear from beginning of screen to cursor */
	  clear_screen (cl_disp_beg, cl_disp_beg, cl_curr_pos, cl_curr_pos);
	  中断;
	情况 2:			/* Clear screen */
	  cursor_get (&x, &y);
	  clear_screen (cl_disp_beg, cl_disp_beg, cl_disp_end, cl_disp_end);
	  cursor_set (假, x, y);
	  中断;
	默认:
	  跳转 bad_escape;
	}
      中断;

    情况 'A':
      cursor_rel (0, -(con.args[0] ?: 1));
      中断;
    情况 'B':
      cursor_rel (0, con.args[0] ?: 1);
      中断;
    情况 'C':
      cursor_rel (con.args[0] ?: 1, 0);
      中断;
    情况 'D':
      cursor_rel (-(con.args[0] ?: 1),0);
      中断;
    情况 'K':
      开关 (con.args[0])
	{
	  情况 0:		/* Clear to end of line */
	    clear_screen (cl_curr_pos, cl_curr_pos, cl_disp_end, cl_curr_pos);
	    中断;
	  情况 2:		/* Clear line */
	    clear_screen (cl_disp_beg, cl_curr_pos, cl_disp_end, cl_curr_pos);
	    中断;
	  情况 1:		/* Clear from bol to cursor */
	    clear_screen (cl_disp_beg, cl_curr_pos, cl_curr_pos, cl_curr_pos);
	    中断;
	  默认:
	    跳转 bad_escape;
	}
      中断;
    情况 'H':
    情况 'f':
      cursor_set (真, (con.args[1] ?: 1) - 1,
			(con.args[0] ?: 1) - 1);
      中断;
    情况 'G':   /* hpa - position cursor at column n - 1 */
      cursor_get (&x, &y);
      cursor_set (假, (con.args[0] ? con.args[0] - 1 : 0), y);
      中断;
    情况 'd':   /* vpa - position cursor at line n */
      cursor_get (&x, &y);
      cursor_set (真, x, (con.args[0] ? con.args[0] - 1 : 0));
      中断;
    情况 's':   /* Save cursor position */
      cursor_get (&con.savex, &con.savey);
      con.savey -= con.b.srWindow.Top;
      中断;
    情况 'u':   /* Restore cursor position */
      cursor_set (真, con.savex, con.savey);
      中断;
    情况 'I':	/* TAB */
      cursor_get (&x, &y);
      cursor_set (假, 8 * (x / 8 + 1), y);
      中断;
    情况 'L':				/* AL - insert blank lines */
      n = con.args[0] ?: 1;
      cursor_get (&x, &y);
      scroll_buffer (0, y, -1, -1, 0, y + n);
      中断;
    情况 'M':				/* DL - delete lines */
      n = con.args[0] ?: 1;
      cursor_get (&x, &y);
      scroll_buffer (0, y + n, -1, -1, 0, y);
      中断;
    情况 '@':				/* IC - insert chars */
      n = con.args[0] ?: 1;
      cursor_get (&x, &y);
      scroll_buffer (x, y, -1, y, x + n, y);
      中断;
    情况 'P':				/* DC - delete chars */
      n = con.args[0] ?: 1;
      cursor_get (&x, &y);
      scroll_buffer (x + n, y, -1, y, x, y);
      中断;
    情况 'S':				/* SF - Scroll forward */
      n = con.args[0] ?: 1;
      scroll_buffer_screen (0, n, -1, -1, 0, 0);
      中断;
    情况 'T':				/* SR - Scroll down */
      con.fillin (get_output_handle ());
      n = con.b.srWindow.Top + con.args[0] ?: 1;
      scroll_buffer_screen (0, 0, -1, -1, 0, n);
      中断;
    情况 'X':				/* ec - erase chars */
      n = con.args[0] ?: 1;
      cursor_get (&x, &y);
      scroll_buffer (x + n, y, -1, y, x, y);
      scroll_buffer (x, y, -1, y, x + n, y);
      中断;
    情况 'Z':				/* Back tab */
      cursor_get (&x, &y);
      cursor_set (假, ((8 * (x / 8 + 1)) - 8), y);
      中断;
    情况 'b':				/* Repeat char #1 #2 times */
      如果 (con.insert_mode)
	{
	  cursor_get (&x, &y);
	  scroll_buffer (x, y, -1, y, x + con.args[1], y);
	}
      当 (con.args[1]--)
	WriteFile (get_output_handle (), &con.args[0], 1, (DWORD *) &x, 0);
      中断;
    情况 'c':				/* u9 - Terminal enquire string */
      如果 (con.saw_greater_than_sign)
	/* Generate Secondary Device Attribute report, using 67 = ASCII 'C'
	   to indicate Cygwin (convention used by Rxvt, Urxvt, Screen, Mintty),
	   and cygwin version for terminal version. */
	__small_sprintf (buf, "\033[>67;%d%02d;0c",
			 CYGWIN_VERSION_DLL_MAJOR, CYGWIN_VERSION_DLL_MINOR);
      否则
	strcpy (buf, "\033[?6c");
      /* The generated report needs to be injected for read-ahead into the
	 fhandler_console object associated with standard input.
	 So puts_readahead does not work.
	 Use a common console read-ahead buffer instead. */
      acquire_input_mutex (mutex_timeout);
      con.cons_rapoi = NULL;
      strcpy (con.cons_rabuf, buf);
      con.cons_rapoi = con.cons_rabuf;
      release_input_mutex ();
      /* Wake up read() or select() by sending a message
	 which has no effect */
      PostMessageW (GetConsoleWindow (), WM_SETFOCUS, 0, 0);
      中断;
    情况 'n':
      开关 (con.args[0])
	{
	情况 6:				/* u7 - Cursor position request */
	  cursor_get (&x, &y);
	  y -= con.b.srWindow.Top;
	  /* x -= con.b.srWindow.Left;		// not available yet */
	  __small_sprintf (buf, "\033[%d;%dR", y + 1, x + 1);
	  acquire_input_mutex (mutex_timeout);
	  con.cons_rapoi = NULL;
	  strcpy (con.cons_rabuf, buf);
	  con.cons_rapoi = con.cons_rabuf;
	  release_input_mutex ();
	  /* Wake up read() or select() by sending a message
	     which has no effect */
	  PostMessageW (GetConsoleWindow (), WM_SETFOCUS, 0, 0);
	  中断;
	默认:
	  跳转 bad_escape;
	}
      中断;
    情况 'r':				/* Set Scroll region */
      con.scroll_region.Top = con.args[0] ? con.args[0] - 1 : 0;
      con.scroll_region.Bottom = con.args[1] ? con.args[1] - 1 : -1;
      cursor_set (真, 0, 0);
      中断;
    情况 'g':				/* TAB set/clear */
      中断;
    默认:
bad_escape:
      中断;
    }
}

#define NUM_REPLACEMENT_CHARS	3

静态 常量 宽字符 replacement_char[NUM_REPLACEMENT_CHARS] =
{
  0xfffd, /* REPLACEMENT CHARACTER */
  0x25a1, /* WHITE SQUARE */
  0x2592  /* MEDIUM SHADE */
};
/* nFont member is always 0 so we have to use the facename. */
静态 WCHAR cons_facename[LF_FACESIZE];
静态 WCHAR rp_char;
静态 NO_COPY HDC cdc;

静态 整数 CALLBACK
枚举过程 (常量 LOGFONTW *lf, 常量 TEXTMETRICW *tm,
	   DWORD FontType, LPARAM lParam)
{
  整数 *done = (整数 *) lParam;
  *done = 1;
  返回 0;
}

静态 空
检查字体 (HANDLE hdl, DWORD owner)
{
  CONSOLE_FONT_INFOEX cfi;
  LOGFONTW lf;

  cfi.cbSize = 大小 cfi;
  acquire_attach_mutex (mutex_timeout);
  DWORD resume_pid = fhandler_console::attach_console (owner);
  BOOL r = GetCurrentConsoleFontEx (hdl, 0, &cfi);
  fhandler_console::detach_console (resume_pid, owner);
  release_attach_mutex ();
  如果 (!r)
    返回;
  /* Switched font? */
  如果 (wcscmp (cons_facename, cfi.FaceName) == 0)
    返回;
  如果 (!cdc && !(cdc = GetDC (GetConsoleWindow ())))
    返回;
  /* Some FaceNames like DejaVu Sans Mono are sometimes returned with stray
     trailing chars.  Fix it. */
  lf.lfCharSet = DEFAULT_CHARSET;
  lf.lfPitchAndFamily = FIXED_PITCH | FF_DONTCARE;
  宽字符 *cp = wcpcpy (lf.lfFaceName, cfi.FaceName) - 1;
  整数 done = 0;
  做
    {
      EnumFontFamiliesExW (cdc, &lf, 枚举过程, (LPARAM) &done, 0);
      如果 (!done)
	*cp-- = L'\0';
    }
  当 (!done && cp >= lf.lfFaceName);
  /* What, really?  No recognizable font? */
  如果 (!done)
    {
      rp_char = L'?';
      返回;
    }
  /* Yes.  Check for the best replacement char. */
  HFONT f = CreateFontW (0, 0, 0, 0,
			 cfi.FontWeight, FALSE, FALSE, FALSE,
			 DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
			 CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
			 FIXED_PITCH | FF_DONTCARE, lf.lfFaceName);
  如果 (!f)
    返回;

  HFONT old_f = (HFONT) SelectObject(cdc, f);
  如果 (old_f)
    {
      WORD glyph_idx[NUM_REPLACEMENT_CHARS];

      如果 (GetGlyphIndicesW (cdc, replacement_char,
			    NUM_REPLACEMENT_CHARS, glyph_idx,
			    GGI_MARK_NONEXISTING_GLYPHS) != GDI_ERROR)
	{
	  整数 i;

	  循环 (i = 0; i < NUM_REPLACEMENT_CHARS; ++i)
	    如果 (glyph_idx[i] != 0xffff)
	      中断;
	  如果 (i == NUM_REPLACEMENT_CHARS)
	    i = 0;
	  rp_char = replacement_char[i];
	  /* Note that we copy the original name returned by
	     GetCurrentConsoleFontEx, even if it was broken.
	     This allows an early return, rather than to store
	     the fixed name and then having to enum font families
	     all over again. */
	  wcscpy (cons_facename, cfi.FaceName);
	}
      SelectObject (cdc, old_f);
    }
  DeleteObject (f);
}

/* This gets called when we found an invalid input character.
   Print one of the above Unicode chars as replacement char. */
内联 空
fhandler_console::write_replacement_char ()
{
  检查字体 (get_output_handle (), unit);

  DWORD done;
  acquire_attach_mutex (mutex_timeout);
  DWORD resume_pid = attach_console (con.owner);
  WriteConsoleW (get_output_handle (), &rp_char, 1, &done, 0);
  detach_console (resume_pid, con.owner);
  release_attach_mutex ();
}

常量 无符号 字符 *
fhandler_console::write_normal (常量 无符号 字符 *src,
				常量 无符号 字符 *end)
{
  /* Scan forward to see what a char which needs special treatment */
  DWORD done;
  DWORD buf_len;
  常量 无符号 字符 *found = src;
  整数 ret;
  mbstate_t ps;
  mbtowc_p f_mbtowc;

  /* The alternate charset is always 437, just as in the Linux console. */
  f_mbtowc = con.get_console_cp () ? __cp_mbtowc (437) : __MBTOWC;
  如果 (f_mbtowc == __ascii_mbtowc)
    f_mbtowc = __utf8_mbtowc;

  /* First check if we have cached lead bytes of a former try to write
     a truncated multibyte sequence.  If so, process it. */
  如果 (trunc_buf.len)
    {
      常量 无符号 字符 *nfound;
      整数 cp_len = MIN (end - src, 4 - trunc_buf.len);
      memcpy (trunc_buf.buf + trunc_buf.len, src, cp_len);
      memset (&ps, 0, 大小 ps);
      开关 (ret = f_mbtowc (_REENT, NULL, (常量 字符 *) trunc_buf.buf,
			       trunc_buf.len + cp_len, &ps))
	{
	情况 -2:
	  /* Still truncated multibyte sequence?  Keep in trunc_buf. */
	  trunc_buf.len += cp_len;
	  返回 end;
	情况 -1:
	  /* Give up, print replacement chars for trunc_buf... */
	  循环 (整数 i = 0; i < trunc_buf.len; ++i)
	    write_replacement_char ();
	  /* ... mark trunc_buf as unused... */
	  trunc_buf.len = 0;
	  /* ... and proceed. */
	  nfound = NULL;
	  中断;
	情况 0:
	  nfound = trunc_buf.buf + 1;
	  中断;
	默认:
	  nfound = trunc_buf.buf + ret;
	  中断;
	}
      /* Valid multibyte sequence?  Process. */
      如果 (nfound)
	{
	  buf_len = con.str_to_con (f_mbtowc, write_buf,
				    (常量 字符 *) trunc_buf.buf,
				    nfound - trunc_buf.buf);
	  如果 (!write_console (write_buf, buf_len, done))
	    {
	      debug_printf ("multibyte sequence write failed, handle %p",
			    get_output_handle ());
	      返回 0;
	    }
	  found = src + (nfound - trunc_buf.buf - trunc_buf.len);
	  trunc_buf.len = 0;
	  返回 found;
	}
    }

  /* Loop over src buffer as long as we have just simple characters.  Stop
     as soon as we reach the conversion limit, or if we encounter a control
     character or a truncated or invalid mutibyte sequence. */
  /* If system has 24 bit color capability, just write all control
     sequences to console since xterm compatible mode is enabled. */
  memset (&ps, 0, 大小 ps);
  当 (found < end
	 && found - src < CONVERT_LIMIT
	 && base_chars[*found] != IGN
	 && base_chars[*found] != ESC
	 && ((wincap.has_con_24bit_colors () && !con_is_legacy)
	     || base_chars[*found] == NOR))
    {
      开关 (ret = f_mbtowc (_REENT, NULL, (常量 字符 *) found,
			       end - found, &ps))
	{
	情况 -2: /* Truncated multibyte sequence.  Store for next write. */
	  trunc_buf.len = end - found;
	  memcpy (trunc_buf.buf, found, trunc_buf.len);
	  跳转 do_print;
	情况 -1: /* Invalid multibyte sequence. Handled below. */
	  跳转 do_print;
	情况 0:
	  found++;
	  中断;
	默认:
	  found += ret;
	  中断;
	}
    }

do_print:

  /* Print all the base characters out */
  如果 (found != src)
    {
      DWORD len = found - src;
      buf_len = con.str_to_con (f_mbtowc, write_buf, (常量 字符 *) src, len);
      如果 (!buf_len)
	{
	  debug_printf ("conversion error, handle %p",
			get_output_handle ());
	  __seterrno ();
	  返回 0;
	}

      如果 (con.insert_mode)
	{
	  整数 x, y;
	  cursor_get (&x, &y);
	  scroll_buffer (x, y, -1, y, x + buf_len, y);
	}

      如果 (!write_console (write_buf, buf_len, done))
	{
	  debug_printf ("write failed, handle %p", get_output_handle ());
	  返回 0;
	}
      /* Stop here if we reached the conversion limit. */
      如果 (len >= CONVERT_LIMIT)
	返回 found + trunc_buf.len;
    }
  /* If there's still something in the src buffer, but it's not a truncated
     multibyte sequence, then we stumbled over a control character or an
     invalid multibyte sequence.  Print it. */
  如果 (found < end && trunc_buf.len == 0)
    {
      整数 x, y;
      开关 (base_chars[*found])
	{
	情况 SO:	/* Shift Out: Invoke G1 character set (ISO 2022) */
	  con.iso_2022_G1 = 真;
	  中断;
	情况 SI:	/* Shift In: Invoke G0 character set (ISO 2022) */
	  con.iso_2022_G1 = 假;
	  中断;
	情况 BEL:
	  鸣响 ();
	  中断;
	情况 ESC:
	  con.state = gotesc;
	  wpbuf_put (*found);
	  中断;
	情况 DWN:
	  cursor_get (&x, &y);
	  如果 (y >= srBottom)
	    {
	      如果 (y >= con.b.srWindow.Bottom && !con.scroll_region.Top)
		{
		  acquire_attach_mutex (mutex_timeout);
		  DWORD resume_pid = attach_console (con.owner);
		  WriteConsoleW (get_output_handle (), L"\n", 1, &done, 0);
		  detach_console (resume_pid, con.owner);
		  release_attach_mutex ();
		}
	      否则
		{
		  scroll_buffer (0, srTop + 1, -1, srBottom, 0, srTop);
		  y--;
		}
	    }
	  cursor_set (假,
		      ((get_ttyp ()->ti.c_oflag & ONLCR) ? 0 : x), y + 1);
	  中断;
	情况 BAK:
	  cursor_rel (-1, 0);
	  中断;
	情况 IGN:
	 /* Up to release 3.1.3 we called cursor_rel (1, 0); to move the cursor
	    one step to the right.  However, that neither matches the terminfo
	    for the cygwin terminal, nor the one for the xterm terminal. */
	  中断;
	情况 CR:
	  cursor_get (&x, &y);
	  cursor_set (假, 0, y);
	  中断;
	情况 ERR:
	  /* Don't print chars marked as ERR chars, except for a ASCII CAN
	     sequence which is printed as singlebyte chars from the UTF
	     Basic Latin and Latin 1 Supplement plains. */
	  如果 (*found == 0x18)
	    {
	      write_replacement_char ();
	      如果 (found + 1 < end)
		{
		  ret = __utf8_mbtowc (_REENT, NULL, (常量 字符 *) found + 1,
				       end - found - 1, &ps);
		  如果 (ret != -1)
		    {
		      acquire_attach_mutex (mutex_timeout);
		      DWORD resume_pid = attach_console (con.owner);
		      当 (ret-- > 0)
			{
			  WCHAR w = *(found + 1);
			  WriteConsoleW (get_output_handle (), &w, 1, &done, 0);
			  found++;
			}
		      detach_console (resume_pid, con.owner);
		      release_attach_mutex ();
		    }
		}
	    }
	  中断;
	情况 TAB:
	  cursor_get (&x, &y);
	  cursor_set (假, 8 * (x / 8 + 1), y);
	  中断;
	情况 NOR:
	  write_replacement_char ();
	  中断;
	}
      found++;
    }
  返回 found + trunc_buf.len;
}

ssize_t
fhandler_console::write (常量 空 *vsrc, size_t len)
{
  bg_check_types bg = bg_check (SIGTTOU);
  如果 (bg <= bg_eof)
    返回 (ssize_t) bg;

  如果 (get_ttyp ()->ti.c_lflag & FLUSHO)
    返回 len; /* Discard write data */

  如果 (get_ttyp ()->output_stopped && is_nonblocking ())
    {
      set_errno (EAGAIN);
      返回 -1;
    }
  当 (get_ttyp ()->output_stopped)
    cygwait (10);

  push_process_state process_state (PID_TTYOU);

  ssize_t ret = raw_write (vsrc, len);

  fix_input_mode_if_necessary (); /* for win32_input_mode */

  syscall_printf ("%ld = fhandler_console::write(...)", len);

  返回 ret;
}

ssize_t
fhandler_console::raw_write (常量 空 *vsrc, size_t len)
{
  acquire_output_mutex (mutex_timeout);

  /* Run and check for ansi sequences */
  无符号 常量 字符 *src = (无符号 字符 *) vsrc;
  无符号 常量 字符 *end = src + len;
  /* This might look a bit far fetched, but using the TLS path buffer allows
     to allocate a big buffer without using the stack too much.  Doing it here
     in write instead of in write_normal should be faster, too. */
  tmp_pathbuf tp;
  write_buf = tp.w_get ();

  debug_printf ("%p, %ld", vsrc, len);

  当 (src < end)
    {
      paranoid_printf ("char %0c state is %d", *src, con.state);
      开关 (con.state)
	{
	情况 normal:
	  src = write_normal (src, end);
	  如果 (!src) /* write_normal failed */
	    {
	      release_output_mutex ();
	      返回 -1;
	    }
	  中断;
	情况 gotesc:
	  如果 (*src == '[')		/* CSI Control Sequence Introducer */
	    {
	      wpbuf_put (*src);
	      con.state = gotsquare;
	      memset (con.args, 0, 大小 con.args);
	      con.nargs = 0;
	      con.saw_question_mark = 假;
	      con.saw_greater_than_sign = 假;
	      con.saw_space = 假;
	      con.saw_exclamation_mark = 假;
	    }
	  否则 如果 (*src == '8')		/* DECRC Restore cursor position */
	    {
	      如果 (con.screen_alternated)
		{
		  /* For xterm mode only */
		  /* Just send the sequence */
		  wpbuf_put (*src);
		  wpbuf_send ();
		}
	      否则 如果 (con.savex >= 0 && con.savey >= 0)
		cursor_set (假, con.savex, con.savey);
	      con.state = normal;
	      wpbuf.empty();
	    }
	  否则 如果 (*src == '7')		/* DECSC Save cursor position */
	    {
	      如果 (con.screen_alternated)
		{
		  /* For xterm mode only */
		  /* Just send the sequence */
		  wpbuf_put (*src);
		  wpbuf_send ();
		}
	      否则
		cursor_get (&con.savex, &con.savey);
	      con.state = normal;
	      wpbuf.empty();
	    }
	  否则 如果 (wincap.has_con_24bit_colors () && !con_is_legacy
		   && wincap.has_con_broken_il_dl () && *src == 'M')
	    { /* Reverse Index (scroll down) */
	      整数 x, y;
	      cursor_get (&x, &y);
	      如果 (y == srTop)
		{
		  如果 (y == con.b.srWindow.Top
		      && srBottom == con.b.srWindow.Bottom)
		    {
		      /* Erase scroll down area */
		      宽字符 buf[] = L"\033[32768;1H\033[J\033[32768;32768";
		      __small_swprintf (buf, L"\033[%d;1H\033[J\033[%d;%dH",
					srBottom - con.b.srWindow.Top + 1,
					y + 1 - con.b.srWindow.Top, x + 1);
		      acquire_attach_mutex (mutex_timeout);
		      DWORD resume_pid = attach_console (con.owner);
		      WriteConsoleW (get_output_handle (),
				     buf, wcslen (buf), 0, 0);
		      detach_console (resume_pid, con.owner);
		      release_attach_mutex ();
		    }
		  /* Substitute "CSI Ps T" */
		  wpbuf_put ('[');
		  wpbuf_put ('T');
		}
	      否则
		wpbuf_put (*src);
	      wpbuf_send ();
	      con.state = normal;
	      wpbuf.empty();
	    }
	  否则 如果 (*src == ']')		/* OSC Operating System Command */
	    {
	      wpbuf_put (*src);
	      con.rarg = 0;
	      con.my_title_buf[0] = '\0';
	      con.state = gotrsquare;
	    }
	  否则 如果 (wincap.has_con_24bit_colors () && !con_is_legacy)
	    {
	      如果 (*src == 'c') /* RIS Full reset */
		{
		  con.scroll_region.Top = 0;
		  con.scroll_region.Bottom = -1;
		  con.savex = con.savey = -1;
		  con.cursor_key_app_mode = 假;
		}
	      /* ESC sequences below (e.g. OSC, etc) are left to xterm
		 emulation in xterm compatible mode, therefore, are not
		 handled and just sent them. */
	      wpbuf_put (*src);
	      /* Just send the sequence */
	      wpbuf_send ();
	      con.state = normal;
	      wpbuf.empty();
	    }
	  否则 如果 (*src == '(')		/* Designate G0 character set */
	    {
	      wpbuf_put (*src);
	      con.state = gotparen;
	    }
	  否则 如果 (*src == ')')		/* Designate G1 character set */
	    {
	      wpbuf_put (*src);
	      con.state = gotrparen;
	    }
	  否则 如果 (*src == 'M')		/* Reverse Index (scroll down) */
	    {
	      con.fillin (get_output_handle ());
	      scroll_buffer_screen (0, 0, -1, -1, 0, 1);
	      con.state = normal;
	      wpbuf.empty();
	    }
	  否则 如果 (*src == 'c')		/* RIS Full Reset */
	    {
	      con.set_default_attr ();
	      con.vt100_graphics_mode_G0 = 假;
	      con.vt100_graphics_mode_G1 = 假;
	      con.iso_2022_G1 = 假;
	      cursor_set (假, 0, 0);
	      clear_screen (cl_buf_beg, cl_buf_beg, cl_buf_end, cl_buf_end);
	      con.state = normal;
	      wpbuf.empty();
	    }
	  否则 如果 (*src == 'R')		/* ? */
	    {
	      con.state = normal;
	      wpbuf.empty();
	    }
	  否则
	    {
	      con.state = normal;
	      wpbuf.empty();
	    }
	  src++;
	  中断;
	情况 gotarg1:
	  如果 (isdigit (*src))
	    {
	      如果 (con.nargs < MAXARGS)
		con.args[con.nargs] = con.args[con.nargs] * 10 + *src - '0';
	      wpbuf_put (*src);
	      src++;
	    }
	  否则 如果 (*src == ';')
	    {
	      wpbuf_put (*src);
	      src++;
	      如果 (con.nargs < MAXARGS)
		con.nargs++;
	    }
	  否则 如果 (*src == ' ')
	    {
	      wpbuf_put (*src);
	      src++;
	      con.saw_space = 真;
	      con.state = gotcommand;
	    }
	  否则
	    con.state = gotcommand;
	  中断;
	情况 gotcommand:
	  如果 (con.nargs < MAXARGS)
	    con.nargs++;
	  如果 (*src == '%' && con.nargs == 1 && con.args[0] == 0)
	    { /* Ignore intermediate byte in CSI sequence used by vim. */
	      src++;
	      中断;
	    }
	  char_command (*src++);
	  con.state = normal;
	  wpbuf.empty();
	  中断;
	情况 gotrsquare:
	  如果 (isdigit (*src))
	    con.rarg = con.rarg * 10 + (*src - '0');
	  否则 如果 (*src == ';')
	    {
	      如果 (con.rarg == 0 || con.rarg == 2)
		con.state = gettitle;
	      否则 如果 ((con.rarg >= 4 && con.rarg <= 6)
		       || (con.rarg >=10 && con.rarg <= 19)
		       || (con.rarg >=104 && con.rarg <= 106)
		       || (con.rarg >=110 && con.rarg <= 119))
		con.state = eatpalette;
	      否则
		con.state = eattitle;
	    }
	  否则 如果 (*src == '\033')
	    con.state = endpalette;
	  否则 如果 (*src == '\007')
	    {
	      wpbuf_put (*src);
	      如果 (wincap.has_con_24bit_colors () && !con_is_legacy)
		wpbuf_send ();
	      wpbuf.empty ();
	      con.state = normal;
	      src++;
	      中断;
	    }
	  wpbuf_put (*src);
	  src++;
	  中断;
	情况 eattitle:
	情况 gettitle:
	  {
	    wpbuf_put (*src);
	    整数 n = strlen (con.my_title_buf);
	    如果 (*src < ' ')
	      {
		如果 (wincap.has_con_24bit_colors () && !con_is_legacy)
		  wpbuf_send ();
		否则 如果 (*src == '\007' && con.state == gettitle)
		  set_console_title (con.my_title_buf);
		con.state = normal;
		wpbuf.empty();
	      }
	    否则 如果 (n < TITLESIZE)
	      {
		con.my_title_buf[n++] = *src;
		con.my_title_buf[n] = '\0';
	      }
	    src++;
	    中断;
	  }
	情况 eatpalette:
	  wpbuf_put (*src);
	  如果 (*src == '?')
	    con.saw_question_mark = 真;
	  否则 如果 (*src == '\033')
	    con.state = endpalette;
	  否则 如果 (*src == '\a')
	    {
	      /* Send OSC Ps; Pt BEL other than OSC Ps; ? BEL */
	      如果 (wincap.has_con_24bit_colors () && !con_is_legacy
		  && !con.saw_question_mark)
		wpbuf_send ();
	      con.state = normal;
	      wpbuf.empty();
	    }
	  src++;
	  中断;
	情况 endpalette:
	  wpbuf_put (*src);
	  如果 (*src == '\\')
	    {
	      /* Send OSC Ps; Pt ST other than OSC Ps; ? ST */
	      如果 (wincap.has_con_24bit_colors () && !con_is_legacy
		  && !con.saw_question_mark)
		wpbuf_send ();
	      con.state = normal;
	    }
	  否则
	    /* Sequence error (abort) */
	    con.state = normal;
	  wpbuf.empty();
	  src++;
	  中断;
	情况 gotsquare:
	  如果 (*src == ';')
	    {
	      con.state = gotarg1;
	      wpbuf_put (*src);
	      如果 (con.nargs < MAXARGS)
		con.nargs++;
	      src++;
	    }
	  否则 如果 (isalpha (*src))
	    con.state = gotcommand;
	  否则 如果 (*src != '@' && !isalpha (*src) && !isdigit (*src))
	    {
	      如果 (*src == '?')
		con.saw_question_mark = 真;
	      否则 如果 (*src == '>')
		con.saw_greater_than_sign = 真;
	      否则 如果 (*src == '!')
		con.saw_exclamation_mark = 真;
	      wpbuf_put (*src);
	      /* ignore any extra chars between [ and first arg or command */
	      src++;
	    }
	  否则
	    con.state = gotarg1;
	  中断;
	情况 gotparen:	/* Designate G0 Character Set (ISO 2022) */
	  如果 (*src == '0')
	    con.vt100_graphics_mode_G0 = 真;
	  否则
	    con.vt100_graphics_mode_G0 = 假;
	  con.state = normal;
	  wpbuf.empty();
	  src++;
	  中断;
	情况 gotrparen:	/* Designate G1 Character Set (ISO 2022) */
	  如果 (*src == '0')
	    con.vt100_graphics_mode_G1 = 真;
	  否则
	    con.vt100_graphics_mode_G1 = 假;
	  con.state = normal;
	  wpbuf.empty();
	  src++;
	  中断;
	}
    }
  release_output_mutex ();

  返回 len;
}

空
fhandler_console::doecho (常量 空 *str, DWORD len)
{
  raw_write (str, len);
}

静态 常量 结构体 {
  整数 vk;
  常量 字符 *val[4];
} keytable[] = {
	       /* NORMAL */    /* SHIFT */     /* CTRL */     /* CTRL-SHIFT */
  /* Unmodified and Alt-modified keypad keys comply with linux console
     SHIFT, CTRL, CTRL-SHIFT modifiers comply with xterm modifier usage */
  {VK_NUMPAD5,	{"\033[G",	"\033[1;2G",	"\033[1;5G",	"\033[1;6G"}},
  {VK_CLEAR,	{"\033[G",	"\033[1;2G",	"\033[1;5G",	"\033[1;6G"}},
  {VK_LEFT,	{"\033[D",	"\033[1;2D",	"\033[1;5D",	"\033[1;6D"}},
  {VK_RIGHT,	{"\033[C",	"\033[1;2C",	"\033[1;5C",	"\033[1;6C"}},
  {VK_UP,	{"\033[A",	"\033[1;2A",	"\033[1;5A",	"\033[1;6A"}},
  {VK_DOWN,	{"\033[B",	"\033[1;2B",	"\033[1;5B",	"\033[1;6B"}},
  {VK_PRIOR,	{"\033[5~",	"\033[5;2~",	"\033[5;5~",	"\033[5;6~"}},
  {VK_NEXT,	{"\033[6~",	"\033[6;2~",	"\033[6;5~",	"\033[6;6~"}},
  {VK_HOME,	{"\033[1~",	"\033[1;2~",	"\033[1;5~",	"\033[1;6~"}},
  {VK_END,	{"\033[4~",	"\033[4;2~",	"\033[4;5~",	"\033[4;6~"}},
  {VK_INSERT,	{"\033[2~",	"\033[2;2~",	"\033[2;5~",	"\033[2;6~"}},
  {VK_DELETE,	{"\033[3~",	"\033[3;2~",	"\033[3;5~",	"\033[3;6~"}},
  /* F1...F12, SHIFT-F1...SHIFT-F10 comply with linux console
     F6...F12, and all modified F-keys comply with rxvt (compatible extension) */
  {VK_F1,	{"\033[[A",	"\033[23~",	"\033[11^",	"\033[23^"}},
  {VK_F2,	{"\033[[B",	"\033[24~",	"\033[12^",	"\033[24^"}},
  {VK_F3,	{"\033[[C",	"\033[25~",	"\033[13^",	"\033[25^"}},
  {VK_F4,	{"\033[[D",	"\033[26~",	"\033[14^",	"\033[26^"}},
  {VK_F5,	{"\033[[E",	"\033[28~",	"\033[15^",	"\033[28^"}},
  {VK_F6,	{"\033[17~",	"\033[29~",	"\033[17^",	"\033[29^"}},
  {VK_F7,	{"\033[18~",	"\033[31~",	"\033[18^",	"\033[31^"}},
  {VK_F8,	{"\033[19~",	"\033[32~",	"\033[19^",	"\033[32^"}},
  {VK_F9,	{"\033[20~",	"\033[33~",	"\033[20^",	"\033[33^"}},
  {VK_F10,	{"\033[21~",	"\033[34~",	"\033[21^",	"\033[34^"}},
  {VK_F11,	{"\033[23~",	"\033[23$",	"\033[23^",	"\033[23@"}},
  {VK_F12,	{"\033[24~",	"\033[24$",	"\033[24^",	"\033[24@"}},
  /* CTRL-6 complies with Windows cmd console but should be fixed */
  {'6',		{NULL,		NULL,		"\036",		NULL}},
  /* Table end marker */
  {0}
};

常量 字符 *
fhandler_console::get_nonascii_key (INPUT_RECORD& input_rec, 字符 *tmp)
{
#define NORMAL  0
#define SHIFT	1
#define CONTROL	2
/*#define CONTROLSHIFT	3*/

  整数 modifier_index = NORMAL;
  如果 (input_rec.Event.KeyEvent.dwControlKeyState & SHIFT_PRESSED)
    modifier_index = SHIFT;
  如果 (input_rec.Event.KeyEvent.dwControlKeyState & CTRL_PRESSED)
    modifier_index += CONTROL;

  循环 (整数 i = 0; keytable[i].vk; i++)
    如果 (input_rec.Event.KeyEvent.wVirtualKeyCode == keytable[i].vk)
      {
	如果 ((input_rec.Event.KeyEvent.dwControlKeyState & ALT_PRESSED)
	    && keytable[i].val[modifier_index] != NULL)
	  { /* Generic ESC prefixing if Alt is pressed */
	    tmp[0] = '\033';
	    strcpy (tmp + 1, keytable[i].val[modifier_index]);
	    返回 tmp;
	  }
	否则
	  返回 keytable[i].val[modifier_index];
      }

  如果 (input_rec.Event.KeyEvent.uChar.AsciiChar)
    {
      tmp[0] = input_rec.Event.KeyEvent.uChar.AsciiChar;
      tmp[1] = '\0';
      返回 tmp;
    }
  返回 NULL;
}

整数
fhandler_console::init (HANDLE h, DWORD a, mode_t bin, int64_t dummy)
{
  // this->fhandler_termios::init (h, mode, bin);
  /* Ensure both input and output console handles are open */
  整数 flags = 0;

  a &= GENERIC_READ | GENERIC_WRITE;
  如果 (a == GENERIC_READ)
    flags = O_RDONLY;
  如果 (a == GENERIC_WRITE)
    flags = O_WRONLY;
  如果 (a == (GENERIC_READ | GENERIC_WRITE))
    flags = O_RDWR;
  open_with_arch (flags | O_BINARY | (h ? 0 : O_NOCTTY));

  返回 !tcsetattr (0, &get_ttyp ()->ti);
}

整数
fhandler_console::igncr_enabled ()
{
  返回 get_ttyp ()->ti.c_iflag & IGNCR;
}

空
fhandler_console::set_close_on_exec (布尔类型 val)
{
  close_on_exec (val);
}

空
fhandler_console::set_console_title (字符 *title)
{
  宽字符 buf[TITLESIZE + 1];
  sys_mbstowcs (buf, TITLESIZE + 1, title);
  lock_ttys here (15000);
  acquire_attach_mutex (mutex_timeout);
  DWORD resume_pid = attach_console (con.owner);
  SetConsoleTitleW (buf);
  detach_console (resume_pid, con.owner);
  release_attach_mutex ();
  debug_printf ("title '%W'", buf);
}

静态 布尔类型 NO_COPY gdb_inferior_noncygwin = 假;

空
fhandler_console::set_console_mode_to_native ()
{
  /* Setting-up console mode for non-cygwin app started by GDB. This is
     called from hooked CreateProcess() and ContinueDebugEvent(). */
  cygheap_fdenum cfd (假);
  当 (cfd.next () >= 0)
    如果 (cfd->get_major () == DEV_CONS_MAJOR)
      {
	fhandler_console *cons = (fhandler_console *) (fhandler_base *) cfd;
	如果 (cons->get_device () == cons->tc ()->getntty ())
	  {
	    常量 fhandler_console::handle_set_t *p = cons->get_handle_set ();
	    WaitForSingleObject (p->cons_mode_mutex, mutex_timeout);
	    set_disable_master_thread (真, cons);
	    termios *cons_ti = &cons->tc ()->ti;
	    set_input_mode (tty::native, cons_ti, p);
	    set_output_mode (tty::native, cons_ti, p);
	    ReleaseMutex (p->cons_mode_mutex);
	    中断;
	  }
      }
}

#define DEF_HOOK(name) static __typeof__ (name) *name##_Orig
/* CreateProcess() is hooked for GDB etc. */
DEF_HOOK (CreateProcessA);
DEF_HOOK (CreateProcessW);
DEF_HOOK (ContinueDebugEvent);
DEF_HOOK (GetProcAddress); /* Hooked for ConEmu cygwin connector */

静态 BOOL
CreateProcessA_Hooked
     (LPCSTR n, LPSTR c, LPSECURITY_ATTRIBUTES pa, LPSECURITY_ATTRIBUTES ta,
      BOOL inh, DWORD f, LPVOID e, LPCSTR d,
      LPSTARTUPINFOA si, LPPROCESS_INFORMATION pi)
{
  如果 (f & (DEBUG_PROCESS | DEBUG_ONLY_THIS_PROCESS))
    mutex_timeout = 0; /* to avoid deadlock in GDB */
  gdb_inferior_noncygwin = !fhandler_termios::path_iscygexec_a (n, c);
  如果 (gdb_inferior_noncygwin)
    fhandler_console::set_console_mode_to_native ();
  init_console_handler (假);
  返回 CreateProcessA_Orig (n, c, pa, ta, inh, f, e, d, si, pi);
}

静态 BOOL
CreateProcessW_Hooked
     (LPCWSTR n, LPWSTR c, LPSECURITY_ATTRIBUTES pa, LPSECURITY_ATTRIBUTES ta,
      BOOL inh, DWORD f, LPVOID e, LPCWSTR d,
      LPSTARTUPINFOW si, LPPROCESS_INFORMATION pi)
{
  如果 (f & (DEBUG_PROCESS | DEBUG_ONLY_THIS_PROCESS))
    mutex_timeout = 0; /* to avoid deadlock in GDB */
  gdb_inferior_noncygwin = !fhandler_termios::path_iscygexec_w (n, c);
  如果 (gdb_inferior_noncygwin)
    fhandler_console::set_console_mode_to_native ();
  init_console_handler (假);
  返回 CreateProcessW_Orig (n, c, pa, ta, inh, f, e, d, si, pi);
}

静态 BOOL
ContinueDebugEvent_Hooked
     (DWORD p, DWORD t, DWORD s)
{
  如果 (gdb_inferior_noncygwin)
    fhandler_console::set_console_mode_to_native ();
  init_console_handler (假);
  返回 ContinueDebugEvent_Orig (p, t, s);
}

/* Hooked for ConEmu cygwin connector */
静态 FARPROC
GetProcAddress_Hooked (HMODULE h, LPCSTR n)
{
  如果 (cygheap->ctty && strcmp (n, "RequestTermConnector") == 0)
    {
      字符 buf[MAX_PATH];
      常量 _minor_t unit = cygheap->ctty->get_minor ();
      shared_name (buf, "cygcons.cons_mode.mutex", unit);
      HANDLE cons_mode_mutex = CreateMutex (&sec_none, FALSE, buf);
      WaitForSingleObject (cons_mode_mutex, mutex_timeout);
      fhandler_console::set_disable_master_thread (真);
      ReleaseMutex (cons_mode_mutex);
      CloseHandle (cons_mode_mutex);
    }
  返回 GetProcAddress_Orig (h, n);
}

空
fhandler_console::fixup_after_fork_exec (布尔类型 execing)
{
  set_unit ();
  setup_io_mutex ();
  wpbuf.init ();
  如果 (cygheap->ctty == 这个 && !get_handle () && !get_output_handle ())
    {
      close_with_arch ();
      cygheap->ctty = NULL;
      返回;
    }
  setup_pcon_hand_over ();

  如果 (!execing)
    返回;

#define DO_HOOK(module, name) \
  if (!name##_Orig) \
    { \
      void *api = hook_api (module, #name, (void *) name##_Hooked); \
      name##_Orig = (__typeof__ (name) *) api; \
      /*if (api) system_printf (#name " hooked.");*/ \
    }
  /* CreateProcess() is hooked for GDB etc. */
  DO_HOOK (NULL, CreateProcessA);
  DO_HOOK (NULL, CreateProcessW);
  DO_HOOK (NULL, ContinueDebugEvent);
}

静态 空
挂接ConEmu连接器()
{
  DO_HOOK (NULL, GetProcAddress);
}

/* Ugly workaround to create invisible console required since Windows 7.

   First try to just attach to any console which may have started this
   app.  If that works use this as our "invisible console".

   This will fail if not started from the command prompt.  In that case, start
   a dummy console application in a hidden state so that we can use its console
   as our invisible console.  This probably works everywhere but process
   creation is slow and to be avoided if possible so the window station method
   is vastly preferred.

   FIXME: This is not completely thread-safe since it creates two inheritable
   handles which are known only to this function.  If another thread starts
   a process the new process will inherit these handles.  However, since this
   function is currently only called at startup and during exec, it shouldn't
   be a big deal.  */
布尔类型
fhandler_console::create_invisible_console_workaround (布尔类型 force)
{
  /* If force is set, avoid to reattach to existing console. */
  如果 (force || !AttachConsole (-1))
    {
      布尔类型 taskbar;
      DWORD err = force ? 0 : GetLastError ();
      path_conv helper ("/bin/cygwin-console-helper.exe");
      HANDLE hello = NULL;
      HANDLE goodbye = NULL;
      /* If err == ERROR_PROC_FOUND then this method won't work.  But that's
	 ok.  The window station method should work ok when AttachConsole doesn't
	 work.

	 If the helper doesn't exist or we can't create event handles then we
	 can't use this method. */
      如果 (err == ERROR_PROC_NOT_FOUND || !helper.exists ()
	  || !(hello = CreateEvent (&sec_none, 真, 假, NULL))
	  || !(goodbye = CreateEvent (&sec_none, 真, 假, NULL)))
	{
	  AllocConsole ();	/* This is just sanity check code.  We should
				   never actually hit here unless we're running
				   in an environment which lacks the helper
				   app. */
	  taskbar = 真;
	}
      否则
	{
	  STARTUPINFOW si = {};
	  PROCESS_INFORMATION pi;
	  size_t len = helper.get_wide_win32_path_len ();
	  WCHAR cmd[len + 1];
	  WCHAR args[len + 1 + (2 * 大小 (" 0xffffffffffffffff")) + 1];
	  WCHAR title[] = L"invisible cygwin console";

	  /* Create a new hidden process.  Use the two event handles as
	     argv[1] and argv[2]. */

	  helper.get_wide_win32_path (cmd);
	  __small_swprintf (args, L"\"%W\" %p %p", cmd, hello, goodbye);

	  si.cb = 大小 (si);
	  si.dwFlags = STARTF_USESHOWWINDOW;
	  si.wShowWindow = SW_HIDE;
	  si.lpTitle = title;

	  BOOL x = CreateProcessW (cmd, args,
				   &sec_none_nih, &sec_none_nih, 真,
				   CREATE_NEW_CONSOLE, NULL, NULL, &si, &pi);
	  如果 (x)
	    {
	      CloseHandle (pi.hProcess);	/* Don't need */
	      CloseHandle (pi.hThread);		/*  these.    */
	    }
	  taskbar = 假;
	  /* Wait for subprocess to indicate that it is live.  This may not
	     actually be needed but it's hard to say since it is possible that
	     there will be no console for a brief time after the process
	     returns and there is no easy way to determine if/when this happens
	     in Windows.  So play it safe. */
	  如果 (!x || (WaitForSingleObject (hello, 10000) != WAIT_OBJECT_0)
	      || !AttachConsole (pi.dwProcessId))
	    AllocConsole ();	/* Oh well.  Watch the flash. */
	}

      如果 (!taskbar)
	/* Setting the owner of the console window to HWND_MESSAGE seems to
	   hide it from the taskbar.  Don't know if this method is faster than
	   calling ShowWindowAsync but it should guarantee no taskbar presence
	   for the hidden console. */
	SetParent (GetConsoleWindow (), HWND_MESSAGE);
      如果 (hello)
	CloseHandle (hello);
      如果 (goodbye)
	{
	  SetEvent (goodbye);	/* Tell helper process it's ok to exit. */
	  CloseHandle (goodbye);
	}
    }
  返回 invisible_console = 真;
}

空
fhandler_console::free_console ()
{
  BOOL res = FreeConsole ();
  debug_printf ("freed console, res %d", res);
  init_console_handler (假);
}

布尔类型
fhandler_console::need_invisible (布尔类型 force)
{
  BOOL b = 假;
  /* If force is set, forcibly create a new invisible console
     even if a console device already exists. */
  如果 (exists () && !force)
    invisible_console = 假;
  否则
    {
      HWINSTA h;
      /* The intent here is to allocate an "invisible" console if we have no
	 controlling tty or to reuse the existing console if we already have
	 a tty.  So, first get the old window station.  If there is no controlling
	 terminal, create a new window station and then set it as the current
	 window station.  The subsequent AllocConsole will then be allocated
	 invisibly.  But, after doing that we have to restore any existing windows
	 station or, strangely, characters will not be displayed in any windows
	 drawn on the current screen.  We only do this if we have changed to
	 a new window station and if we had an existing windows station previously.
	 We also close the previously opened window station even though AllocConsole
	 is now "using" it.  This doesn't seem to cause any problems.

	 Things to watch out for if you make changes in this code:

	 - Flashing, black consoles showing up when you start, e.g., ssh in
	   an xterm.
	 - Non-displaying of characters in rxvt or xemacs if you start a
	   process using setsid: bash -lc "setsid rxvt".  */

      h = GetProcessWindowStation ();

      USEROBJECTFLAGS oi;
      DWORD len;
      如果 (!h
	  || !GetUserObjectInformationW (h, UOI_FLAGS, &oi, 大小 (oi), &len)
	  || !(oi.dwFlags & WSF_VISIBLE))
	{
	  b = 真;
	  debug_printf ("window station is not visible");
	  AllocConsole ();
	  invisible_console = 真;
	}
      b = create_invisible_console_workaround (force);
    }

  debug_printf ("invisible_console %d", invisible_console);
  返回 b;
}

DWORD
fhandler_console::__acquire_input_mutex (常量 字符 *fn, 整数 ln, DWORD ms)
{
#ifdef DEBUGGING
  strace.prntf (_STRACE_TERMIOS, fn, "(%d): trying to get input_mutex", ln);
#endif
  DWORD res = WaitForSingleObject (input_mutex, ms);
  如果 (res != WAIT_OBJECT_0)
    strace.prntf (_STRACE_TERMIOS, fn,
		  "(%d): Failed to acquire input_mutex %08x",
		  ln, GetLastError ());
#ifdef DEBUGGING
  否则
    strace.prntf (_STRACE_TERMIOS, fn, "(%d): got input_mutex", ln);
#endif
  返回 res;
}

空
fhandler_console::__release_input_mutex (常量 字符 *fn, 整数 ln)
{
  ReleaseMutex (input_mutex);
#ifdef DEBUGGING
  strace.prntf (_STRACE_TERMIOS, fn, "(%d): release input_mutex", ln);
#endif
}

DWORD
fhandler_console::__acquire_output_mutex (常量 字符 *fn, 整数 ln, DWORD ms)
{
#ifdef DEBUGGING
  strace.prntf (_STRACE_TERMIOS, fn, "(%d): trying to get output_mutex", ln);
#endif
  DWORD res = WaitForSingleObject (output_mutex, ms);
  如果 (res != WAIT_OBJECT_0)
    strace.prntf (_STRACE_TERMIOS, fn,
		  "(%d): Failed to acquire output_mutex %08x",
		  ln, GetLastError ());
#ifdef DEBUGGING
  否则
    strace.prntf (_STRACE_TERMIOS, fn, "(%d): got output_mutex", ln);
#endif
  返回 res;
}

空
fhandler_console::__release_output_mutex (常量 字符 *fn, 整数 ln)
{
  ReleaseMutex (output_mutex);
#ifdef DEBUGGING
  strace.prntf (_STRACE_TERMIOS, fn, "(%d): release output_mutex", ln);
#endif
}

空
fhandler_console::get_duplicated_handle_set (handle_set_t *p)
{
  DuplicateHandle (GetCurrentProcess (), get_handle (),
		   GetCurrentProcess (), &p->input_handle,
		   0, FALSE, DUPLICATE_SAME_ACCESS);
  DuplicateHandle (GetCurrentProcess (), get_output_handle (),
		   GetCurrentProcess (), &p->output_handle,
		   0, FALSE, DUPLICATE_SAME_ACCESS);
  DuplicateHandle (GetCurrentProcess (), input_mutex,
		   GetCurrentProcess (), &p->input_mutex,
		   0, FALSE, DUPLICATE_SAME_ACCESS);
  DuplicateHandle (GetCurrentProcess (), output_mutex,
		   GetCurrentProcess (), &p->output_mutex,
		   0, FALSE, DUPLICATE_SAME_ACCESS);
  DuplicateHandle (GetCurrentProcess (), cons_mode_mutex,
		   GetCurrentProcess (), &p->cons_mode_mutex,
		   0, FALSE, DUPLICATE_SAME_ACCESS);
  p->unit = unit;
}

/* The function close_handle_set() should be static so that they can
   be called even after the fhandler_console instance is deleted. */
空
fhandler_console::close_handle_set (handle_set_t *p)
{
  CloseHandle (p->input_handle);
  p->input_handle = NULL;
  CloseHandle (p->output_handle);
  p->output_handle = NULL;
  CloseHandle (p->input_mutex);
  p->input_mutex = NULL;
  CloseHandle (p->output_mutex);
  p->output_mutex = NULL;
  CloseHandle (p->cons_mode_mutex);
  p->cons_mode_mutex = NULL;
}

布尔类型
fhandler_console::need_console_handler ()
{
  返回 con.is_processed_input;
}

布尔类型
fhandler_console::master_thread_unavailable (_minor_t unit)
{
  DWORD owner = con.owner;
  如果 (owner == (DWORD) -1) /* About to exit, however still alive */
    返回 假;
  如果 (owner == 0)
    返回 真;
  布尔类型 exited = 假;
  DWORD error = ERROR_SUCCESS;
  HANDLE process = OpenProcess (SYNCHRONIZE, FALSE, owner);
  如果 (process)
    {
      DWORD res = WaitForSingleObject (process, 0);
      如果 (res == WAIT_FAILED)
	error = GetLastError ();
      exited = (res == WAIT_OBJECT_0);
      CloseHandle (process);
    }
  否则
    {
      error = GetLastError ();
      exited = (error == ERROR_INVALID_PARAMETER);
    }
  如果 (error && !exited)
    system_printf ("Cannot query console owner %u, error %u", owner, error);

  返回 (exited || error) && con.owner == owner;
}

空
fhandler_console::set_disable_master_thread (布尔类型 x, fhandler_console *cons)
{
  如果 (cons == NULL)
    {
      如果 (cygheap->ctty && cygheap->ctty->get_major () == DEV_CONS_MAJOR)
	cons = (fhandler_console *) cygheap->ctty;
      否则
	返回;
    }
  常量 _minor_t unit = cons->get_minor ();
  cons->acquire_input_mutex (mutex_timeout);
  con.disable_master_thread = x;
  cons->release_input_mutex ();
  当 (con.master_thread_suspended != x)
    { /* Wait for the responce from the cons_master_thread. */
      如果 (master_thread_unavailable (unit))
	返回; /* Abort */
      Sleep (1);
    }
}

整数
fhandler_console::fstat (结构体 stat *st)
{
  /* When stat() is called, fh_alloc() in dtable.cc omits to initialize
     the console instance. Due to this, get_ttyp() returns NULL here.
     So, calling set_unit() is necessary to access getsid(). */
  如果 (!get_ttyp ())
    {
      dev_referred_via = get_device ();
      set_unit ();
    }

  fhandler_termios::fstat (st);
  st->st_mode = S_IFCHR | S_IRUSR | S_IWUSR;
  pinfo p (get_ttyp ()->getsid ());
  如果 (p)
    {
      st->st_uid = p->uid;
      st->st_gid = p->gid;
    }
  返回 0;
}

tty::cons_mode
fhandler_console::cons_mode_on_close (handle_set_t *p)
{
  整数 unit = p->unit;
  如果 (myself->ppid != 1) /* Execed from normal cygwin process. */
    返回 tty::cygwin;

  如果 (!process_alive (con.owner)) /* The Master process already died. */
    返回 tty::restore;
  如果 (con.owner == GetCurrentProcessId ()) /* Master process */
    返回 tty::restore;

  PROCESS_BASIC_INFORMATION pbi;
  NTSTATUS status =
    NtQueryInformationProcess (GetCurrentProcess (), ProcessBasicInformation,
			       &pbi, 大小 (pbi), NULL);
  如果 (NT_SUCCESS (status) && cygwin_pid (con.owner)
      && !process_alive ((DWORD) pbi.InheritedFromUniqueProcessId))
    /* Execed from normal cygwin process and the parent has been exited. */
    返回 tty::cygwin;

  返回 tty::restore; /* otherwise, restore */
}

布尔类型
fhandler_console::input_ready ()
{
  返回 ::input_ready;
}
