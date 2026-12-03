/* fhandler_tty.cc

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include <stdlib.h>
#include <sys/param.h>
#include <rywin/acl.h>
#include <rywin/kd.h>
#include "cygerrno.h"
#include "security.h"
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "sigproc.h"
#include "pinfo.h"
#include "ntdll.h"
#include "cygheap.h"
#include "shared_info.h"
#include "cygthread.h"
#include "child_info.h"
#include <asm/socket.h>
#include "cygwait.h"
#include "registry.h"
#include "tls_pbuf.h"
#include "winf.h"

#ifndef PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE
#define PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE 0x00020016
#endif /* PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE */

外部 "C" 整数 sscanf (常量 字符 *, 常量 字符 *, ...);

#define close_maybe(h) \
  do { \
    if (h && h != INVALID_HANDLE_VALUE) \
      CloseHandle (h); \
  } while (0)

/* pty master control pipe messages */
枚举 pipe_request_cmd {
  GET_HANDLES,
  FLUSH_INPUT,
  QUIT
};

结构体 pipe_request {
  pipe_request_cmd cmd;
  DWORD pid;
};

/* The name *nat* comes from 'native' which means non-cygwin
   (native windows). They are used for non-cygwin process. */
结构体 pipe_reply {
  HANDLE from_master_nat;
  HANDLE from_master;
  HANDLE to_master_nat;
  HANDLE to_master;
  HANDLE to_slave_nat;
  HANDLE to_slave;
  DWORD error;
};

HANDLE NO_COPY attach_mutex;

DWORD acquire_attach_mutex (DWORD t)
{
  如果 (!attach_mutex)
    返回 WAIT_OBJECT_0;
  返回 WaitForSingleObject (attach_mutex, t);
}

空 release_attach_mutex (空)
{
  如果 (!attach_mutex)
    返回;
  ReleaseMutex (attach_mutex);
}

静态 布尔类型 isHybrid; /* Set true if the active pipe is set to nat pipe
			 owned by myself even though the current process
			 is a cygwin process. */
静态 HANDLE h_gdb_inferior; /* Handle of GDB inferior process. */

静态 空
set_switch_to_nat_pipe (HANDLE *in, HANDLE *out, HANDLE *err)
{
  cygheap_fdenum cfd (假);
  整数 fd;
  fhandler_base *replace_in = NULL, *replace_out = NULL, *replace_err = NULL;
  fhandler_pty_slave *ptys = NULL;
  当 ((fd = cfd.next ()) >= 0)
    {
      如果 (*in == cfd->get_handle () ||
	  (fd == 0 && *in == GetStdHandle (STD_INPUT_HANDLE)))
	replace_in = (fhandler_base *) cfd;
      如果 (*out == cfd->get_output_handle () ||
	  (fd == 1 && *out == GetStdHandle (STD_OUTPUT_HANDLE)))
	replace_out = (fhandler_base *) cfd;
      如果 (*err == cfd->get_output_handle () ||
	  (fd == 2 && *err == GetStdHandle (STD_ERROR_HANDLE)))
	replace_err = (fhandler_base *) cfd;
      如果 (cfd->get_device () == (dev_t) myself->ctty)
	{
	  fhandler_base *fh = cfd;
	  如果 (*in == fh->get_handle ()
	      || *out == fh->get_output_handle ()
	      || *err == fh->get_output_handle ())
	    ptys = (fhandler_pty_slave *) fh;
	}
    }
  如果 (ptys)
    ptys->set_switch_to_nat_pipe ();
  如果 (replace_in)
    *in = replace_in->get_handle_nat ();
  如果 (replace_out)
    *out = replace_out->get_output_handle_nat ();
  如果 (replace_err)
    *err = replace_err->get_output_handle_nat ();
}

/* Determine if the given path is cygwin binary. */
静态 布尔类型
路径是否cygexec (LPCSTR na, LPSTR ca, LPCWSTR nw, LPWSTR cw)
{
  path_conv path;
  tmp_pathbuf tp;
  字符 *prog =tp.c_get ();
  如果 (na)
    {
      __small_sprintf (prog, "%s", na);
      find_exec (prog, path);
    }
  否则 如果 (nw)
    {
      __small_sprintf (prog, "%W", nw);
      find_exec (prog, path);
    }
  否则
    {
      如果 (ca)
	__small_sprintf (prog, "%s", ca);
      否则 如果 (cw)
	__small_sprintf (prog, "%W", cw);
      否则
	返回 真;
      字符 *p = prog;
      字符 *p1;
      做
	如果 ((p1 = strchr (p, ' ')) || (p1 = p + strlen (p)))
	  {
	    p = p1;
	    如果 (*p == ' ')
	      {
		*p = '\0';
		find_exec (prog, path);
		*p = ' ';
		p ++;
	      }
	    否则 如果 (*p == '\0')
	      find_exec (prog, path);
	  }
      当 (!path.exists() && *p);
    }
  常量 字符 *argv[] = {"", NULL}; /* Dummy */
  av av1;
  av1.setup ("", path, "", 1, argv, 假);
  返回 path.iscygexec ();
}

布尔类型
fhandler_termios::path_iscygexec_a (LPCSTR n, LPSTR c)
{
  返回 路径是否cygexec (n, c, NULL, NULL);
}

布尔类型
fhandler_termios::path_iscygexec_w (LPCWSTR n, LPWSTR c)
{
  返回 路径是否cygexec (NULL, NULL, n, c);
}

静态 布尔类型 atexit_func_registered = 假;
静态 布尔类型 debug_process = 假;

静态 空
atexit_func (空)
{
  如果 (isHybrid)
    {
      cygheap_fdenum cfd (假);
      当 (cfd.next () >= 0)
	如果 (cfd->get_device () == (dev_t) myself->ctty)
	  {
	    DWORD force_switch_to = 0;
	    如果 (WaitForSingleObject (h_gdb_inferior, 0) == WAIT_TIMEOUT
		&& !debug_process)
	      force_switch_to = GetProcessId (h_gdb_inferior);
	    fhandler_base *fh = cfd;
	    fhandler_pty_slave *ptys = (fhandler_pty_slave *) fh;
	    tty *ttyp = (tty *) ptys->tc ();
	    布尔类型 stdin_is_ptys =
		GetStdHandle (STD_INPUT_HANDLE) == ptys->get_handle ();
	    fhandler_pty_slave::handle_set_t handles =
	      {
		ptys->get_handle_nat (),
		ptys->get_input_available_event (),
		ptys->input_transferred_to_cyg,
		ptys->input_mutex,
		ptys->pipe_sw_mutex
	      };
	    fhandler_pty_slave::cleanup_for_non_cygwin_app (&handles, ttyp,
							    stdin_is_ptys,
							    force_switch_to);
	    中断;
	  }
      CloseHandle (h_gdb_inferior);
      myself->wpid_debuggee_maybe = 0;
    }
}

#define DEF_HOOK(name) static __typeof__ (name) *name##_Orig
/* CreateProcess() is hooked for GDB etc. */
DEF_HOOK (CreateProcessA);
DEF_HOOK (CreateProcessW);

静态 BOOL
CreateProcessA_Hooked
     (LPCSTR n, LPSTR c, LPSECURITY_ATTRIBUTES pa, LPSECURITY_ATTRIBUTES ta,
      BOOL inh, DWORD f, LPVOID e, LPCSTR d,
      LPSTARTUPINFOA si, LPPROCESS_INFORMATION pi)
{
  STARTUPINFOEXA siex = {0, };
  如果 (si->cb == 大小 (STARTUPINFOEXA))
    siex = *(STARTUPINFOEXA *)si;
  否则
    siex.StartupInfo = *si;
  STARTUPINFOA *siov = &siex.StartupInfo;
  如果 (!(si->dwFlags & STARTF_USESTDHANDLES))
    {
      siov->dwFlags |= STARTF_USESTDHANDLES;
      siov->hStdInput = GetStdHandle (STD_INPUT_HANDLE);
      siov->hStdOutput = GetStdHandle (STD_OUTPUT_HANDLE);
      siov->hStdError = GetStdHandle (STD_ERROR_HANDLE);
    }
  布尔类型 path_iscygexec = fhandler_termios::path_iscygexec_a (n, c);
  如果 (!path_iscygexec)
    set_switch_to_nat_pipe (&siov->hStdInput, &siov->hStdOutput,
			    &siov->hStdError);
  BOOL ret = CreateProcessA_Orig (n, c, pa, ta, inh, f, e, d, siov, pi);
  h_gdb_inferior = pi->hProcess;
  DuplicateHandle (GetCurrentProcess (), h_gdb_inferior,
		   GetCurrentProcess (), &h_gdb_inferior,
		   0, 0, DUPLICATE_SAME_ACCESS);
  myself->wpid_debuggee_maybe = pi->dwProcessId;
  debug_process = !!(f & (DEBUG_PROCESS | DEBUG_ONLY_THIS_PROCESS));
  如果 (debug_process)
    mutex_timeout = 0; /* to avoid deadlock in GDB */
  如果 (!atexit_func_registered && !path_iscygexec)
    {
      atexit (atexit_func);
      atexit_func_registered = 真;
    }
  返回 ret;
}

静态 BOOL
CreateProcessW_Hooked
     (LPCWSTR n, LPWSTR c, LPSECURITY_ATTRIBUTES pa, LPSECURITY_ATTRIBUTES ta,
      BOOL inh, DWORD f, LPVOID e, LPCWSTR d,
      LPSTARTUPINFOW si, LPPROCESS_INFORMATION pi)
{
  STARTUPINFOEXW siex = {0, };
  如果 (si->cb == 大小 (STARTUPINFOEXW))
    siex = *(STARTUPINFOEXW *)si;
  否则
    siex.StartupInfo = *si;
  STARTUPINFOW *siov = &siex.StartupInfo;
  如果 (!(si->dwFlags & STARTF_USESTDHANDLES))
    {
      siov->dwFlags |= STARTF_USESTDHANDLES;
      siov->hStdInput = GetStdHandle (STD_INPUT_HANDLE);
      siov->hStdOutput = GetStdHandle (STD_OUTPUT_HANDLE);
      siov->hStdError = GetStdHandle (STD_ERROR_HANDLE);
    }
  布尔类型 path_iscygexec = fhandler_termios::path_iscygexec_w (n, c);
  如果 (!path_iscygexec)
    set_switch_to_nat_pipe (&siov->hStdInput, &siov->hStdOutput,
			    &siov->hStdError);
  BOOL ret = CreateProcessW_Orig (n, c, pa, ta, inh, f, e, d, siov, pi);
  h_gdb_inferior = pi->hProcess;
  DuplicateHandle (GetCurrentProcess (), h_gdb_inferior,
		   GetCurrentProcess (), &h_gdb_inferior,
		   0, 0, DUPLICATE_SAME_ACCESS);
  myself->wpid_debuggee_maybe = pi->dwProcessId;
  debug_process = !!(f & (DEBUG_PROCESS | DEBUG_ONLY_THIS_PROCESS));
  如果 (debug_process)
    mutex_timeout = 0; /* to avoid deadlock in GDB */
  如果 (!atexit_func_registered && !path_iscygexec)
    {
      atexit (atexit_func);
      atexit_func_registered = 真;
    }
  返回 ret;
}

静态 空
转换多字节字符串 (UINT cp_to, 字符 *ptr_to, size_t *len_to,
		UINT cp_from, 常量 字符 *ptr_from, size_t len_from,
		mbstate_t *mbp)
{
  tmp_pathbuf tp;
  宽字符 *wbuf = tp.w_get ();
  整数 wlen = 0;
  字符 *tmpbuf = tp.c_get ();
  memcpy (tmpbuf, mbp->__value.__wchb, mbp->__count);
  如果 (mbp->__count + len_from > NT_MAX_PATH)
    len_from = NT_MAX_PATH - mbp->__count;
  memcpy (tmpbuf + mbp->__count, ptr_from, len_from);
  整数 total_len = mbp->__count + len_from;
  mbp->__count = 0;
  整数 mblen = 0;
  循环 (常量 字符 *p = tmpbuf; p < tmpbuf + total_len; p += mblen)
    /* Max bytes in multibyte char supported is 4. */
    循环 (mblen = 1; mblen <= 4; mblen ++)
      {
	/* Try conversion */
	整数 l = MultiByteToWideChar (cp_from, MB_ERR_INVALID_CHARS,
				     p, mblen,
				     wbuf + wlen, NT_MAX_PATH - wlen);
	如果 (l)
	  { /* Conversion Success */
	    wlen += l;
	    中断;
	  }
	否则 如果 (mblen == 4)
	  { /* Conversion Fail */
	    l = MultiByteToWideChar (cp_from, 0, p, 1,
				     wbuf + wlen, NT_MAX_PATH - wlen);
	    wlen += l;
	    mblen = 1;
	    中断;
	  }
	否则 如果 (p + mblen == tmpbuf + total_len)
	  { /* Multibyte char incomplete */
	    memcpy (mbp->__value.__wchb, p, mblen);
	    mbp->__count = mblen;
	    中断;
	  }
	/* Retry conversion with extended length */
      }
  *len_to = WideCharToMultiByte (cp_to, 0, wbuf, wlen,
				 ptr_to, *len_to, NULL, NULL);
}

静态 布尔类型
bytes_available (DWORD& n, HANDLE h)
{
  DWORD navail, nleft;
  navail = nleft = 0;
  布尔类型 succeeded = PeekNamedPipe (h, NULL, 0, NULL, &navail, &nleft);
  如果 (succeeded)
    /* nleft should always be the right choice unless something has written 0
       bytes to the pipe.  In that pathological case we return the actual number
       of bytes available in the pipe. See cgf-000008 for more details.  */
    n = nleft ?: navail;
  否则
    {
      termios_printf ("PeekNamedPipe(%p) failed, %E", h);
      n = 0;
    }
  debug_only_printf ("n %u, nleft %u, navail %u", n, nleft, navail);
  返回 succeeded;
}

布尔类型
fhandler_pty_common::bytes_available (DWORD &n)
{
  返回 ::bytes_available (n, get_handle ());
}

#ifdef DEBUGGING
静态 类 mutex_stack
{
公开:
  常量 字符 *fn;
  整数 ln;
  常量 字符 *tname;
} ostack[100];

静态 整数 osi;
#endif /*DEBUGGING*/

空
fhandler_pty_master::flush_to_slave ()
{
  WaitForSingleObject (input_mutex, mutex_timeout);
  如果 (get_readahead_valid () && !(get_ttyp ()->ti.c_lflag & ICANON))
    accept_input ();
  ReleaseMutex (input_mutex);
}

空
fhandler_pty_master::discard_input ()
{
  DWORD bytes_in_pipe;
  字符 buf[1024];
  DWORD n;

  WaitForSingleObject (input_mutex, mutex_timeout);
  当 (::bytes_available (bytes_in_pipe, from_master) && bytes_in_pipe)
    ReadFile (from_master, buf, 大小(buf), &n, NULL);
  ResetEvent (input_available_event);
  如果 (!get_ttyp ()->pcon_activated)
    当 (::bytes_available (bytes_in_pipe, from_master_nat) && bytes_in_pipe)
      ReadFile (from_master_nat, buf, 大小(buf), &n, NULL);
  get_ttyp ()->discard_input = 真;
  ReleaseMutex (input_mutex);
}

DWORD
fhandler_pty_common::__acquire_output_mutex (常量 字符 *fn, 整数 ln,
					     DWORD ms)
{
  如果 (strace.active ())
    strace.prntf (_STRACE_TERMIOS, fn, "(%d): pty output_mutex (%p): waiting %d ms", ln, output_mutex, ms);
  DWORD res = WaitForSingleObject (output_mutex, ms);
  如果 (res == WAIT_OBJECT_0)
    {
#ifndef DEBUGGING
      如果 (strace.active ())
	strace.prntf (_STRACE_TERMIOS, fn, "(%d): pty output_mutex: acquired", ln, res);
#else
      ostack[osi].fn = fn;
      ostack[osi].ln = ln;
      ostack[osi].tname = mythreadname ();
      termios_printf ("acquired for %s:%d, osi %d", fn, ln, osi);
      osi++;
#endif
    }
  返回 res;
}

空
fhandler_pty_common::__release_output_mutex (常量 字符 *fn, 整数 ln)
{
  如果 (ReleaseMutex (output_mutex))
    {
#ifndef DEBUGGING
      如果 (strace.active ())
	strace.prntf (_STRACE_TERMIOS, fn, "(%d): pty output_mutex(%p) released", ln, output_mutex);
#else
      如果 (osi > 0)
	osi--;
      termios_printf ("released(%p) at %s:%d, osi %d", output_mutex, fn, ln, osi);
      termios_printf ("  for %s:%d (%s)", ostack[osi].fn, ostack[osi].ln, ostack[osi].tname);
      ostack[osi].ln = -ln;
#endif
    }
#ifdef DEBUGGING
  否则 如果 (osi > 0)
    {
      system_printf ("couldn't release output mutex but we seem to own it, %E");
      try_to_debug ();
    }
#endif
}

/* Process pty input. */

空
fhandler_pty_master::doecho (常量 空 *str, DWORD len)
{
  ssize_t towrite = len;
  如果 (!process_opost_output (echo_w, str, towrite, 真,
			     get_ttyp (), is_nonblocking ()))
    termios_printf ("Write to echo pipe failed, %E");
}

整数
fhandler_pty_master::accept_input ()
{
  DWORD bytes_left;
  整数 ret = 1;

  字符 *p = rabuf () + raixget ();
  bytes_left = eat_readahead (-1);

  HANDLE write_to = get_output_handle ();
  tmp_pathbuf tp;
  如果 (get_ttyp ()->pty_input_state == tty::to_nat)
    {
      /* This code is reached if non-cygwin app is foreground and
	 pseudo console is not enabled. */
      write_to = to_slave_nat; /* write to nat pipe rather than cyg pipe. */

      /* Charset conversion for non-cygwin apps. */
      UINT cp_to;
      pinfo pinfo_target = pinfo (get_ttyp ()->invisible_console_pid);
      DWORD target_pid = 0;
      如果 (pinfo_target)
	target_pid = pinfo_target->dwProcessId;
      如果 (target_pid)
	{
	  /* Slave attaches to a different console than master.
	     Therefore reattach here. */
	  DWORD resume_pid = attach_console_temporarily (target_pid);
	  cp_to = GetConsoleCP ();
	  resume_from_temporarily_attach (resume_pid);
	}
      否则
	cp_to = GetConsoleCP ();

      如果 (get_ttyp ()->term_code_page != cp_to)
	{
	  静态 mbstate_t mbp;
	  字符 *mbbuf = tp.c_get ();
	  size_t nlen = NT_MAX_PATH;
	  转换多字节字符串 (cp_to, mbbuf, &nlen,
			  get_ttyp ()->term_code_page, p, bytes_left, &mbp);
	  p = mbbuf;
	  bytes_left = nlen;
	}

      字符 *p0 = p;
      如果 (get_ttyp ()->pcon_activated)
	当 ((p0 = (字符 *) memchr (p0, '\n', bytes_left - (p0 - p))))
	  *p0 = '\r';
      否则
	当 ((p0 = (字符 *) memchr (p0, '\r', bytes_left - (p0 - p))))
	  *p0 = '\n';
    }

  如果 (!bytes_left)
    {
      termios_printf ("sending EOF to slave");
      get_ttyp ()->read_retval = 0;
    }
  否则
    {
      BOOL rc = TRUE;
      DWORD written = 0;

      paranoid_printf ("about to write %u chars to slave", bytes_left);
      /* Write line by line for transfer input. */
      字符 *p0 = p;
      字符 *p_cr = (字符 *) memchr (p0, '\r', bytes_left - (p0 - p));
      字符 *p_lf = (字符 *) memchr (p0, '\n', bytes_left - (p0 - p));
      DWORD n;
      当 (p_cr || p_lf)
	{
	  字符 *p1 =
	    p_cr ?  (p_lf ? ((p_cr + 1 == p_lf)
			     ?  p_lf : min(p_cr, p_lf)) : p_cr) : p_lf;
	  n = p1 - p0 + 1;
	  rc = WriteFile (write_to, p0, n, &n, NULL);
	  如果 (rc)
	    written += n;
	  p0 = p1 + 1;
	  p_cr = (字符 *) memchr (p0, '\r', bytes_left - (p0 - p));
	  p_lf = (字符 *) memchr (p0, '\n', bytes_left - (p0 - p));
	}
      如果 (rc && (n = bytes_left - (p0 - p)))
	{
	  rc = WriteFile (write_to, p0, n, &n, NULL);
	  如果 (rc)
	    written += n;
	}
      如果 (!rc && written == 0)
	{
	  debug_printf ("error writing to pipe %p %E", write_to);
	  get_ttyp ()->read_retval = -1;
	  puts_readahead (p, bytes_left);
	  ret = -1;
	}
      否则
	{
	  get_ttyp ()->read_retval = 1;
	  p += written;
	  bytes_left -= written;
	  如果 (bytes_left > 0)
	    {
	      debug_printf ("to_slave pipe is full");
	      puts_readahead (p, bytes_left);
	      ret = 0;
	    }
	}
    }

  如果 (write_to == get_output_handle ())
    SetEvent (input_available_event); /* Set input_available_event only when
					 the data is written to cyg pipe. */
  返回 ret;
}

布尔类型
fhandler_pty_master::hit_eof ()
{
  如果 (get_ttyp ()->was_opened && !get_ttyp ()->slave_alive ())
    {
      /* We have the only remaining open handle to this pty, and
	 the slave pty has been opened at least once.  We treat
	 this as EOF.  */
      termios_printf ("all other handles closed");
      返回 1;
    }
  返回 0;
}

/* Process pty output requests */

整数
fhandler_pty_master::process_slave_output (字符 *buf, size_t len, 整数 pktmode_on)
{
  size_t rlen;
  字符 outbuf[OUT_BUFFER_SIZE];
  DWORD n;
  DWORD echo_cnt;
  整数 rc = 0;

  flush_to_slave ();

  如果 (len == 0)
    跳转 out;

  循环 (;;)
    {
      n = echo_cnt = 0;
      循环 (;;)
	{
	  /* Check echo pipe first. */
	  如果 (::bytes_available (echo_cnt, echo_r) && echo_cnt > 0)
	    中断;
	  如果 (!bytes_available (n))
	    跳转 err;
	  如果 (n)
	    中断;
	  如果 (hit_eof ())
	    {
	      set_errno (EIO);
	      rc = -1;
	      跳转 out;
	    }
	  /* tclush can finish here. */
	  如果 (!buf)
	    跳转 out;

	  如果 (is_nonblocking ())
	    {
	      set_errno (EAGAIN);
	      rc = -1;
	      跳转 out;
	    }
	  pthread_testcancel ();
	  如果 (cygwait (NULL, 10, cw_sig_eintr) == WAIT_SIGNALED
	      && !_my_tls.call_signal_handler ())
	    {
	      set_errno (EINTR);
	      rc = -1;
	      跳转 out;
	    }
	  flush_to_slave ();
	}

      /* Set RLEN to the number of bytes to read from the pipe.  */
      rlen = len;

      字符 *optr;
      optr = buf;
      如果 (pktmode_on && buf)
	{
	  *optr++ = TIOCPKT_DATA;
	  rlen -= 1;
	}

      如果 (rlen == 0)
	{
	  rc = optr - buf;
	  跳转 out;
	}

      如果 (rlen > 大小 outbuf)
	rlen = 大小 outbuf;

      /* If echo pipe has data (something has been typed or pasted), prefer
         it over slave output. */
      如果 (echo_cnt > 0)
	{
	  如果 (!ReadFile (echo_r, outbuf, rlen, &n, NULL))
	    {
	      termios_printf ("ReadFile on echo pipe failed, %E");
	      跳转 err;
	    }
	}
      否则 如果 (!ReadFile (get_handle (), outbuf, rlen, &n, NULL))
	{
	  termios_printf ("ReadFile failed, %E");
	  跳转 err;
	}

      termios_printf ("bytes read %u", n);

      如果 (!buf || (get_ttyp ()->ti.c_lflag & FLUSHO))
	继续; /* Discard read data */

      memcpy (optr, outbuf, n);
      optr += n;
      rc = optr - buf;
      中断;

    err:
      如果 (GetLastError () == ERROR_BROKEN_PIPE)
	rc = 0;
      否则
	{
	  __seterrno ();
	  rc = -1;
	}
      中断;
    }

out:
  termios_printf ("returning %d", rc);
  返回 rc;
}

/* pty slave stuff */

fhandler_pty_slave::fhandler_pty_slave (整数 unit, dev_t via)
  : fhandler_pty_common (), inuse (NULL), output_handle_nat (NULL),
  io_handle_nat (NULL), slave_reading (NULL), num_reader (0)
{
  dev_referred_via = via;
  如果 (unit >= 0)
    dev ().parse (DEV_PTYS_MAJOR, unit);
}

整数
fhandler_pty_slave::open (整数 flags, mode_t)
{
  HANDLE pty_owner;
  HANDLE from_master_nat_local, from_master_local;
  HANDLE to_master_nat_local, to_master_local;
  HANDLE *handles[] =
  {
    &from_master_nat_local, &input_available_event, &input_mutex, &inuse,
    &output_mutex, &to_master_nat_local, &pty_owner, &to_master_local,
    &from_master_local, &pipe_sw_mutex, &input_transferred_to_cyg,
    NULL
  };

  循环 (HANDLE **h = handles; *h; h++)
    **h = NULL;

  _tc = cygwin_shared->tty[get_minor ()];

  tcinit (假);

  cygwin_shared->tty.attach (get_minor ());

  /* Create synchronisation events */
  字符 buf[MAX_PATH];

  常量 字符 *errmsg = NULL;

  如果 (!(output_mutex = get_ttyp ()->open_output_mutex (MAXIMUM_ALLOWED)))
    {
      errmsg = "open output mutex failed, %E";
      跳转 err;
    }
  如果 (!(input_mutex = get_ttyp ()->open_input_mutex (MAXIMUM_ALLOWED)))
    {
      errmsg = "open input mutex failed, %E";
      跳转 err;
    }
  如果 (!(pipe_sw_mutex
	= get_ttyp ()->open_mutex (PIPE_SW_MUTEX, MAXIMUM_ALLOWED)))
    {
      errmsg = "open pipe switch mutex failed, %E";
      跳转 err;
    }
  如果 (!(attach_mutex
	= get_ttyp ()->open_mutex (ATTACH_MUTEX, MAXIMUM_ALLOWED)))
    {
      errmsg = "open attach mutex failed, %E";
      跳转 err;
    }
  shared_name (buf, INPUT_AVAILABLE_EVENT, get_minor ());
  如果 (!(input_available_event = OpenEvent (MAXIMUM_ALLOWED, TRUE, buf)))
    {
      errmsg = "open input event failed, %E";
      跳转 err;
    }
  shared_name (buf, INPUT_TRANSFERRED_EVENT, get_minor ());
  如果 (!(input_transferred_to_cyg = OpenEvent (MAXIMUM_ALLOWED, TRUE, buf)))
    {
      errmsg = "open input transferred event failed, %E";
      跳转 err;
    }

  /* FIXME: Needs a method to eliminate tty races */
  {
    /* Create security attribute.  Default permissions are 0620. */
    security_descriptor sd;
    sd.malloc (大小 (SECURITY_DESCRIPTOR));
    RtlCreateSecurityDescriptor (sd, SECURITY_DESCRIPTOR_REVISION);
    SECURITY_ATTRIBUTES sa = { 大小 (SECURITY_ATTRIBUTES), NULL, TRUE };
    如果 (!create_object_sd_from_attribute (myself->uid, myself->gid,
					  S_IFCHR | S_IRUSR | S_IWUSR | S_IWGRP,
					  sd))
      sa.lpSecurityDescriptor = (PSECURITY_DESCRIPTOR) sd;
    acquire_output_mutex (mutex_timeout);
    inuse = get_ttyp ()->create_inuse (&sa);
    get_ttyp ()->was_opened = 真;
    release_output_mutex ();
  }

  如果 (!get_ttyp ()->from_master_nat () || !get_ttyp ()->from_master ()
      || !get_ttyp ()->to_master_nat () || !get_ttyp ()->to_master ())
    {
      errmsg = "pty handles have been closed";
      set_errno (EACCES);
      跳转 err_no_errno;
    }

  /* Three case for duplicating the pipe handles:
     - Either we're the master.  In this case, just duplicate the handles.
     - Or, we have the right to open the master process for handle duplication.
       In this case, just duplicate the handles.
     - Or, we have to ask the master process itself.  In this case, send our
       pid to the master process and check the reply.  The reply contains
       either the handles, or an error code which tells us why we didn't
       get the handles. */
  如果 (myself->pid == get_ttyp ()->master_pid)
    {
      /* This is the most common case, just calling openpty. */
      termios_printf ("dup handles within myself.");
      pty_owner = GetCurrentProcess ();
    }
  否则
    {
      pinfo p (get_ttyp ()->master_pid);
      如果 (!p)
	termios_printf ("*** couldn't find pty master");
      否则
	{
	  pty_owner = OpenProcess (PROCESS_DUP_HANDLE, FALSE, p->dwProcessId);
	  如果 (pty_owner)
	    termios_printf ("dup handles directly since I'm the owner");
	}
    }
  如果 (pty_owner)
    {
      如果 (!DuplicateHandle (pty_owner, get_ttyp ()->from_master_nat (),
			    GetCurrentProcess (),
			    &from_master_nat_local, 0, TRUE,
			    DUPLICATE_SAME_ACCESS))
	{
	  termios_printf ("can't duplicate input from %u/%p, %E",
			  get_ttyp ()->master_pid,
			  get_ttyp ()->from_master_nat ());
	  __seterrno ();
	  跳转 err_no_msg;
	}
      如果 (!DuplicateHandle (pty_owner, get_ttyp ()->from_master (),
			    GetCurrentProcess (),
			    &from_master_local, 0, TRUE,
			    DUPLICATE_SAME_ACCESS))
	{
	  termios_printf ("can't duplicate input from %u/%p, %E",
			  get_ttyp ()->master_pid,
			  get_ttyp ()->from_master ());
	  __seterrno ();
	  跳转 err_no_msg;
	}
      如果 (!DuplicateHandle (pty_owner, get_ttyp ()->to_master_nat (),
			  GetCurrentProcess (),
			  &to_master_nat_local, 0, TRUE,
			  DUPLICATE_SAME_ACCESS))
	{
	  errmsg = "can't duplicate output, %E";
	  跳转 err;
	}
      如果 (!DuplicateHandle (pty_owner, get_ttyp ()->to_master (),
			    GetCurrentProcess (),
			    &to_master_local, 0, TRUE,
			    DUPLICATE_SAME_ACCESS))
	{
	  errmsg = "can't duplicate output for cygwin, %E";
	  跳转 err;
	}
      如果 (pty_owner != GetCurrentProcess ())
	CloseHandle (pty_owner);
    }
  否则
    {
      pipe_request req = { GET_HANDLES, GetCurrentProcessId () };
      pipe_reply repl;
      DWORD len;

#ifdef __日月系统__
      __small_sprintf (buf, "\\\\.\\pipe\\msys-%S-pty%d-master-ctl",
#else
      __small_sprintf (buf, "\\\\.\\pipe\\cygwin-%S-pty%d-master-ctl",
#endif
		       &cygheap->installation_key, get_minor ());
      termios_printf ("dup handles via master control pipe %s", buf);
      如果 (!CallNamedPipe (buf, &req, 大小 req, &repl, 大小 repl,
			  &len, 500))
	{
	  errmsg = "can't call master, %E";
	  跳转 err;
	}
      CloseHandle (repl.to_slave_nat); /* not used. */
      CloseHandle (repl.to_slave); /* not used. */
      from_master_nat_local = repl.from_master_nat;
      from_master_local = repl.from_master;
      to_master_nat_local = repl.to_master_nat;
      to_master_local = repl.to_master;
      如果 (!from_master_nat_local || !from_master_local
	  || !to_master_nat_local || !to_master_local)
	{
	  SetLastError (repl.error);
	  errmsg = "error duplicating pipes, %E";
	  跳转 err;
	}
    }
  VerifyHandle (from_master_nat_local);
  VerifyHandle (from_master_local);
  VerifyHandle (to_master_nat_local);
  VerifyHandle (to_master_local);

  termios_printf ("duplicated from_master_nat %p->%p from pty_owner",
		  get_ttyp ()->from_master_nat (), from_master_nat_local);
  termios_printf ("duplicated from_master %p->%p from pty_owner",
		  get_ttyp ()->from_master (), from_master_local);
  termios_printf ("duplicated to_master_nat %p->%p from pty_owner",
		  get_ttyp ()->to_master_nat (), to_master_nat_local);
  termios_printf ("duplicated to_master %p->%p from pty_owner",
		  get_ttyp ()->to_master (), to_master_local);

  set_handle_nat (from_master_nat_local);
  set_handle (from_master_local);
  set_output_handle_nat (to_master_nat_local);
  set_output_handle (to_master_local);

  如果 (_major (myself->ctty) == DEV_CONS_MAJOR
      && !(!pinfo (myself->ppid) && GetModuleHandle ("ConEmuHk64.dll")))
    /* This process is supposed to be a master process which is
       running on console. Invisible console will be created in
       primary slave process to prevent overriding code page
       of root console by setup_locale(). */
    /* ... except for ConEmu cygwin-connector in which this
       code does not work as expected because it calls Win32
       API directly rather than cygwin read()/write(). Due to
       this behaviour, protection based on attach_mutex does
       not take effect. */
    get_ttyp ()->need_invisible_console = 真;
  否则 如果 (_major (myself->ctty) != DEV_CONS_MAJOR
	   && (!get_ttyp ()->invisible_console_pid
	       || !pinfo (get_ttyp ()->invisible_console_pid)))
    /* Create a new invisible console for each pty to isolate
       CTRL_C_EVENTs between ptys. */
    get_ttyp ()->need_invisible_console = 真;
  否则
    {
      acquire_attach_mutex (mutex_timeout);
      fhandler_console::need_invisible ();
      release_attach_mutex ();
    }

  set_open_status ();
  返回 1;

err:
  如果 (GetLastError () == ERROR_FILE_NOT_FOUND)
    set_errno (ENXIO);
  否则
    __seterrno ();
err_no_errno:
  termios_printf (errmsg);
err_no_msg:
  循环 (HANDLE **h = handles; *h; h++)
    如果 (**h && **h != INVALID_HANDLE_VALUE)
      CloseHandle (**h);
  返回 0;
}

布尔类型
fhandler_pty_slave::open_setup (整数 flags)
{
  set_flags ((flags & ~O_TEXT) | O_BINARY);
  myself->set_ctty (这个, flags);
  report_tty_counts (这个, "opened", "");
  返回 fhandler_base::open_setup (flags);
}

空
fhandler_pty_slave::cleanup ()
{
  fhandler_pty_slave *arch = (fhandler_pty_slave *) archetype ? : 这个;
  当 (arch->num_reader)
    mask_switch_to_nat_pipe (假, 假);

  /* This used to always call fhandler_pty_common::close when we were execing
     but that caused multiple closes of the handles associated with this pty.
     Since close_all_files is not called until after the cygwin process has
     synced or before a non-cygwin process has exited, it should be safe to
     just close this normally.  cgf 2006-05-20 */
  report_tty_counts (这个, "closed", "");
  fhandler_base::cleanup ();
}

整数
fhandler_pty_slave::close (整数 flag)
{
  termios_printf ("closing last open %s handle", ttyname ());
  如果 (inuse && !CloseHandle (inuse))
    termios_printf ("CloseHandle (inuse), %E");
  如果 (!ForceCloseHandle (input_available_event))
    termios_printf ("CloseHandle (input_available_event<%p>), %E", input_available_event);
  如果 (!ForceCloseHandle (input_transferred_to_cyg))
    termios_printf ("CloseHandle (input_transferred_to_cyg<%p>), %E", input_transferred_to_cyg);
  如果 (!ForceCloseHandle (get_output_handle_nat ()))
    termios_printf ("CloseHandle (get_output_handle_nat ()<%p>), %E",
	get_output_handle_nat ());
  如果 (!ForceCloseHandle (get_handle_nat ()))
    termios_printf ("CloseHandle (get_handle_nat ()<%p>), %E",
	get_handle_nat ());
  fhandler_pty_common::close ();
  如果 (!ForceCloseHandle (output_mutex))
    termios_printf ("CloseHandle (output_mutex<%p>), %E", output_mutex);
  如果 (!get_ttyp ()->invisible_console_pid && myself->ctty == CTTY_RELEASED)
    FreeConsole();
  如果 (get_ttyp ()->invisible_console_pid
      && !pinfo (get_ttyp ()->invisible_console_pid))
    get_ttyp ()->invisible_console_pid = 0;
  返回 0;
}

整数
fhandler_pty_slave::init (HANDLE h, DWORD a, mode_t, int64_t dummy)
{
  整数 flags = 0;

  a &= GENERIC_READ | GENERIC_WRITE;
  如果 (a == GENERIC_READ)
    flags = O_RDONLY;
  如果 (a == GENERIC_WRITE)
    flags = O_WRONLY;
  如果 (a == (GENERIC_READ | GENERIC_WRITE))
    flags = O_RDWR;

  整数 ret = open_with_arch (flags);

  如果 (ret && !cygwin_finished_initializing && !being_debugged ())
    {
      /* This only occurs when called from dtable::init_std_file_from_handle
	 We have been started from a non-Cygwin process.  So we should become
	 pty process group leader.
	 TODO: Investigate how SIGTTIN should be handled with pure-windows
	 programs. */
      pinfo p (tc ()->getpgid ());
      /* We should only grab this when the process group owner for this
	 pty is a non-cygwin process or we've been started directly
	 from a non-Cygwin process with no Cygwin ancestry.  */
      如果 (!p || ISSTATE (p, PID_NOTCYGWIN))
	{
	  termios_printf ("Setting process group leader to %d since %W(%d) is not a cygwin process",
			  myself->pgid, p->progname, p->pid);
	  tc ()->setpgid (myself->pgid);
	}
    }

  如果 (h != INVALID_HANDLE_VALUE)
    CloseHandle (h);	/* Reopened by open */

  返回 ret;
}

空
fhandler_pty_slave::post_open_setup (整数 fd)
{
  如果 (fd == 0 && get_ttyp ()->pcon_activated)
    fixup_input_state_for_cygwin_app ();
}

空
fhandler_pty_slave::set_switch_to_nat_pipe (空)
{
  如果 (!isHybrid)
    {
      isHybrid = 真;
      setup_locale ();
      布尔类型 stdin_is_ptys = GetStdHandle (STD_INPUT_HANDLE) == get_handle ();
      setup_for_non_cygwin_app (假, NULL, stdin_is_ptys);
    }
}

内联 静态 布尔类型
nat_pipe_owner_self (DWORD pid)
{
  如果 (pid == GetCurrentProcessId ())
    返回 真;
  返回 (pid == (myself->exec_dwProcessId ?: myself->dwProcessId));
}

/* This function is called from some pty slave functions. The purpose
   of this function is cleaning up the nat pipe state which is marked
   as active but actually not used anymore. This is needed only when
   non-cygwin process is not terminated cleanly. */
空
fhandler_pty_slave::reset_switch_to_nat_pipe (空)
{
  如果 (h_gdb_inferior)
    {
      如果 (WaitForSingleObject (h_gdb_inferior, 0) == WAIT_TIMEOUT)
	{
	  如果 (isHybrid)
	    get_ttyp ()->wait_fwd ();
	}
      否则
	{
	  CloseHandle (h_gdb_inferior);
	  h_gdb_inferior = NULL;
	  myself->wpid_debuggee_maybe = 0;
	  mutex_timeout = INFINITE;
	  如果 (isHybrid)
	    {
	      fixup_input_state_for_cygwin_app ();
	      如果 (get_ttyp ()->master_is_running_as_service
		  && get_ttyp ()->pcon_activated)
		/* If the master is running as service, re-attaching to
		   the console of the parent process will fail.
		   Therefore, never close pseudo console here. */
		返回;
	      布尔类型 need_restore_handles = get_ttyp ()->pcon_activated;
	      WaitForSingleObject (pipe_sw_mutex, INFINITE);
	      如果 (get_ttyp ()->pcon_activated)
		close_pseudoconsole (get_ttyp ());
	      否则
		hand_over_only (get_ttyp ());
	      ReleaseMutex (pipe_sw_mutex);

	      HANDLE input_handle_nat, output_handle_nat;
	      如果 (need_restore_handles)
		{
		  pinfo p (get_ttyp ()->master_pid);
		  HANDLE pty_owner =
		    OpenProcess (PROCESS_DUP_HANDLE, FALSE, p->dwProcessId);
		  如果 (pty_owner)
		    {
		      DuplicateHandle (pty_owner,
				       get_ttyp ()->from_master_nat (),
				       GetCurrentProcess (),
				       &input_handle_nat,
				       0, TRUE, DUPLICATE_SAME_ACCESS);
		      DuplicateHandle (pty_owner,
				       get_ttyp ()->to_master_nat (),
				       GetCurrentProcess (),
				       &output_handle_nat,
				       0, TRUE, DUPLICATE_SAME_ACCESS);
		      CloseHandle (pty_owner);
		    }
		  否则
		    {
		      字符 pipe[MAX_PATH];
		      __small_sprintf (pipe,
#ifdef __日月系统__
			       "\\\\.\\pipe\\msys-%S-pty%d-master-ctl",
#else
			       "\\\\.\\pipe\\cygwin-%S-pty%d-master-ctl",
#endif
			       &cygheap->installation_key, get_minor ());
		      pipe_request req = { GET_HANDLES, GetCurrentProcessId () };
		      pipe_reply repl;
		      DWORD len;
		      如果 (!CallNamedPipe (pipe, &req, 大小 req,
					  &repl, 大小 repl, &len, 500))
			返回; /* What can we do? */
		      CloseHandle (repl.from_master); /* not used. */
		      CloseHandle (repl.to_master); /* not used. */
		      CloseHandle (repl.to_slave_nat); /* not used. */
		      CloseHandle (repl.to_slave); /* not used. */
		      input_handle_nat = repl.from_master_nat;
		      output_handle_nat = repl.to_master_nat;
		    }

		  /* Restore nat handles in all pty slave instances */
		  replace_nat_handles (input_handle_nat, output_handle_nat);
		}
	      myself->exec_dwProcessId = 0;
	      isHybrid = 假;
	    }
	}
    }
  如果 (isHybrid)
    返回;
  如果 (get_ttyp ()->pcon_start) /* Pseudo console initialization is on going */
    返回;
  DWORD wait_ret = WaitForSingleObject (pipe_sw_mutex, mutex_timeout);
  如果 (wait_ret == WAIT_TIMEOUT)
    返回;
  如果 (!nat_pipe_owner_self (get_ttyp ()->nat_pipe_owner_pid)
      && process_alive (get_ttyp ()->nat_pipe_owner_pid))
    {
      /* There is a process which owns nat pipe. */
      ReleaseMutex (pipe_sw_mutex);
      返回;
    }
  /* Clean up nat pipe state */
  get_ttyp ()->pty_input_state = tty::to_cyg;
  get_ttyp ()->nat_pipe_owner_pid = 0;
  get_ttyp ()->switch_to_nat_pipe = 假;
  get_ttyp ()->pcon_activated = 假;
  ReleaseMutex (pipe_sw_mutex);
}

ssize_t
fhandler_pty_slave::write (常量 空 *ptr, size_t len)
{
  ssize_t towrite = len;

  bg_check_types bg = bg_check (SIGTTOU);
  如果 (bg <= bg_eof)
    返回 (ssize_t) bg;

  termios_printf ("pty%d, write(%p, %lu)", get_minor (), ptr, len);

  push_process_state process_state (PID_TTYOU);

  acquire_output_mutex (mutex_timeout);
  如果 (!process_opost_output (get_output_handle (), ptr, towrite, 假,
			     get_ttyp (), is_nonblocking ()))
    {
      DWORD err = GetLastError ();
      termios_printf ("WriteFile failed, %E");
      开关 (err)
	{
	情况 ERROR_NO_DATA:
	  err = ERROR_IO_DEVICE;
	  fallthrough;
	默认:
	  __seterrno_from_win_error (err);
	}
      towrite = -1;
    }
  release_output_mutex ();

  返回 towrite;
}

/* This function is called from some slave pty reading functions
   to switch active pipe to cygwin pipe (not nat pipe) temporarily
   even though there is another process which owns nat pipe. This
   is needed if cygwin process reads input while another non-cygwin
   process is running at the same time.
   (e.g. Something like "cat | non-cygwin-app") */
空
fhandler_pty_slave::mask_switch_to_nat_pipe (布尔类型 mask, 布尔类型 xfer)
{
  /* This input_mutex guard works as expected only because every
     caller of transfer_input() holds input_mutex. This is a non-
     local precondition. */
  WaitForSingleObject (input_mutex, mutex_timeout);
  字符 name[MAX_PATH];
  shared_name (name, TTY_SLAVE_READING, get_minor ());
  HANDLE masked = OpenEvent (READ_CONTROL, FALSE, name);
  CloseHandle (masked);

  fhandler_pty_slave *arch = (fhandler_pty_slave *) archetype ? : 这个;
  如果 (mask)
    {
      如果 (InterlockedIncrement (&arch->num_reader) == 1)
	arch->slave_reading = CreateEvent (&sec_none_nih, TRUE, FALSE, name);
    }
  否则 如果 (InterlockedDecrement (&arch->num_reader) == 0)
    CloseHandle (arch->slave_reading);

  如果 (!!masked != mask && xfer && get_ttyp ()->switch_to_nat_pipe)
    {
      如果 (mask && get_ttyp ()->pty_input_state_eq (tty::to_nat))
	{
	  acquire_attach_mutex (mutex_timeout);
	  transfer_input (tty::to_cyg, get_handle_nat (), get_ttyp (),
			  input_available_event, input_transferred_to_cyg);
	  release_attach_mutex ();
	}
      否则 如果 (!mask && get_ttyp ()->pty_input_state_eq (tty::to_cyg))
	{
	  acquire_attach_mutex (mutex_timeout);
	  transfer_input (tty::to_nat, get_handle (), get_ttyp (),
			  input_available_event, input_transferred_to_cyg);
	  release_attach_mutex ();
	}
    }
  ReleaseMutex (input_mutex);
}

/* Return true when the non-cygwin app is reading the input. */
布尔类型
fhandler_pty_common::to_be_read_from_nat_pipe (空)
{
  /* If the slave is in setup_pseudoconsole(), pipe_sw_mutex cannot
     be acquired because the slave has it. In this case pcon_start
     will be asserted. During pcon_start, other input than response
     to CSI6n should be go to cyg-pipe. So, wait for pcon_start and
     return false. */
  当 (WaitForSingleObject (pipe_sw_mutex, 0) == WAIT_TIMEOUT)
    如果 (get_ttyp ()->pcon_start || get_ttyp ()->pcon_start_pid)
      返回 假;
    否则
      yield ();

  布尔类型 ret = 假;
  如果 (!get_ttyp ()->switch_to_nat_pipe)
    跳转 out;

  {
    字符 name[MAX_PATH];
    shared_name (name, TTY_SLAVE_READING, get_minor ());
    HANDLE masked = OpenEvent (READ_CONTROL, FALSE, name);
    CloseHandle (masked);

    如果 (masked) /* The foreground process is cygwin process */
      跳转 out;
  }

  ret = 真; /* !pcon_start && switch_to_nat_pipe && !masked */

out:
  ReleaseMutex (pipe_sw_mutex);
  返回 ret;
}

空
fhandler_pty_slave::read (空 *ptr, size_t& len)
{
  ssize_t totalread = 0;
  整数 vmin = 0;
  整数 vtime = 0;	/* Initialized to prevent -Wuninitialized warning */
  size_t readlen;
  DWORD bytes_in_pipe;
  字符 buf[INP_BUFFER_SIZE];
  DWORD time_to_wait;
  字符 *ptr0 = (字符 *) ptr;

  bg_check_types bg = bg_check (SIGTTIN);
  如果 (bg <= bg_eof)
    {
      len = (size_t) bg;
      返回;
    }

  termios_printf ("read(%p, %lu) handle %p", ptr, len, get_handle ());

  push_process_state process_state (PID_TTYIN);

  如果 (ptr) /* Indicating not tcflush(). */
    mask_switch_to_nat_pipe (真, 真);

  如果 (is_nonblocking () || !ptr) /* Indicating tcflush(). */
    time_to_wait = 0;
  否则 如果 ((get_ttyp ()->ti.c_lflag & ICANON))
    time_to_wait = INFINITE;
  否则
    {
      vmin = get_ttyp ()->ti.c_cc[VMIN];
      如果 (vmin > INP_BUFFER_SIZE)
	vmin = INP_BUFFER_SIZE;
      vtime = get_ttyp ()->ti.c_cc[VTIME];
      如果 (vmin < 0)
	vmin = 0;
      如果 (vtime < 0)
	vtime = 0;
      如果 (!vmin && !vtime)
	time_to_wait = 0;
      否则
	time_to_wait = !vtime ? INFINITE : 100 * vtime;
    }

wait_retry:
  当 (len)
    {
      开关 (cygwait (input_available_event, time_to_wait))
	{
	情况 WAIT_OBJECT_0:
	  中断;
	情况 WAIT_SIGNALED:
	  如果 (totalread > 0)
	    跳转 out;
	  termios_printf ("wait catched signal");
	  set_sig_errno (EINTR);
	  totalread = -1;
	  跳转 out;
	情况 WAIT_CANCELED:
	  process_state.pop ();
	  pthread::static_cancel_self ();
	  /*NOTREACHED*/
	情况 WAIT_TIMEOUT:
	  termios_printf ("wait timed out, time_to_wait %u", time_to_wait);
	  /* No error condition when called from tcflush. */
	  如果 (!totalread && ptr)
	    {
	      set_sig_errno (EAGAIN);
	      totalread = -1;
	    }
	  跳转 out;
	默认:
	  termios_printf ("wait for input event failed, %E");
	  如果 (!totalread)
	    {
	      __seterrno ();
	      totalread = -1;
	    }
	  跳转 out;
	}
      /* Now that we know that input is available we have to grab the
	 input mutex. */
      开关 (cygwait (input_mutex, 1000))
	{
	情况 WAIT_OBJECT_0:
	情况 WAIT_ABANDONED_0:
	  中断;
	情况 WAIT_SIGNALED:
	  如果 (totalread > 0)
	    跳转 out;
	  termios_printf ("wait for mutex caught signal");
	  set_sig_errno (EINTR);
	  totalread = -1;
	  跳转 out;
	情况 WAIT_CANCELED:
	  process_state.pop ();
	  pthread::static_cancel_self ();
	  /*NOTREACHED*/
	情况 WAIT_TIMEOUT:
	  termios_printf ("failed to acquire input mutex after input event "
			  "arrived");
	  /* If we have a timeout, we can simply handle this failure to
	     grab the mutex as an EAGAIN situation.  Otherwise, if this
	     is an infinitely blocking read, restart the loop. */
	  如果 (time_to_wait != INFINITE)
	    {
	      如果 (!totalread)
		{
		  set_sig_errno (EAGAIN);
		  totalread = -1;
		}
	      跳转 out;
	    }
	  继续;
	默认:
	  termios_printf ("wait for input mutex failed, %E");
	  如果 (!totalread)
	    {
	      __seterrno ();
	      totalread = -1;
	    }
	  跳转 out;
	}
      如果 (!IsEventSignalled (input_available_event))
	{ /* Maybe another thread has processed input. */
	  ReleaseMutex (input_mutex);
	  跳转 wait_retry;
	}

      如果 (!bytes_available (bytes_in_pipe))
	{
	  ReleaseMutex (input_mutex);
	  set_errno (EIO);
	  totalread = -1;
	  跳转 out;
	}

      如果 (ptr && !bytes_in_pipe && !vmin && !time_to_wait)
	{
	  ReleaseMutex (input_mutex);
	  mask_switch_to_nat_pipe (假, 假);
	  len = (size_t) bytes_in_pipe;
	  返回;
	}

      readlen = bytes_in_pipe ? MIN (len, 大小 (buf)) : 0;
      如果 (get_ttyp ()->ti.c_lflag & ICANON && ptr)
	readlen = MIN (bytes_in_pipe, readlen);

#if 0
      /* Why on earth is the read length reduced to vmin, even if more bytes
	 are available *and* len is bigger *and* the local buf is big enough?
	 Disable this code for now, it looks like a remnant of old. */
      如果 (ptr && vmin && readlen > (无符号) vmin)
	readlen = vmin;
#endif

      DWORD n = 0;
      如果 (readlen)
	{
	  termios_printf ("reading %lu bytes (vtime %d)", readlen, vtime);
	  如果 (!ReadFile (get_handle (), buf, readlen, &n, NULL))
	    {
	      termios_printf ("read failed, %E");
	      ReleaseMutex (input_mutex);
	      set_errno (EIO);
	      totalread = -1;
	      跳转 out;
	    }
	  否则
	    {
	      /* MSDN states that 5th prameter can be used to determine total
		 number of bytes in pipe, but for some reason this number doesn't
		 change after successful read. So we have to peek into the pipe
		 again to see if input is still available */
	      如果 (!bytes_available (bytes_in_pipe))
		{
		  ReleaseMutex (input_mutex);
		  set_errno (EIO);
		  totalread = -1;
		  跳转 out;
		}
	      如果 (n)
		{
		  如果 (!(!ptr && len == UINT_MAX)) /* not tcflush() */
		    len -= n;
		  totalread += n;
		  如果 (ptr)
		    {
		      memcpy (ptr, buf, n);
		      ptr = (字符 *) ptr + n;
		    }
		}
	    }
	}

      如果 (!bytes_in_pipe)
	ResetEvent (input_available_event);

      ReleaseMutex (input_mutex);

      如果 (!ptr)
	{
	  如果 (!bytes_in_pipe)
	    中断;
	  继续;
	}

      如果 (get_ttyp ()->read_retval < 0)	// read error
	{
	  set_errno (-get_ttyp ()->read_retval);
	  totalread = -1;
	  中断;
	}
      如果 (get_ttyp ()->read_retval == 0)	//EOF
	{
	  termios_printf ("saw EOF");
	  中断;
	}
      如果 (get_ttyp ()->ti.c_lflag & ICANON || is_nonblocking ())
	中断;
      如果 (vmin && totalread >= vmin)
	中断;

      /* vmin == 0 && vtime == 0:
       *   we've already read all input, if any, so return immediately
       * vmin == 0 && vtime > 0:
       *   we've waited for input 10*vtime ms in WFSO(input_available_event),
       *   no matter whether any input arrived, we shouldn't wait any longer,
       *   so return immediately
       * vmin > 0 && vtime == 0:
       *   here, totalread < vmin, so continue waiting until more data
       *   arrive
       * vmin > 0 && vtime > 0:
       *   similar to the previous here, totalread < vmin, and timer
       *   hadn't expired -- WFSO(input_available_event) != WAIT_TIMEOUT,
       *   so "restart timer" and wait until more data arrive
       */

      如果 (vmin == 0)
	中断;
    }
out:
  termios_printf ("%d = read(%p, %lu)", totalread, ptr, len);
  len = (size_t) totalread;
  如果 (ptr0)
    { /* Not tcflush() */
      布尔类型 saw_eol = totalread > 0 && strchr ("\r\n", ptr0[totalread -1]);
      mask_switch_to_nat_pipe (假, saw_eol || len == 0);
    }
}

整数
fhandler_pty_slave::dup (fhandler_base *child, 整数 flags)
{
  /* This code was added in Oct 2001 for some undisclosed reason.
     However, setting the controlling tty on a dup causes rxvt to
     hang when the parent does a dup since the controlling pgid changes.
     Specifically testing for CTTY_RELEASED (ctty has been setsid'ed)
     works around this problem.  However, it's difficult to see scenarios
     in which you have a dup'able fd, no controlling tty, and not having
     run setsid.  So, we might want to consider getting rid of the
     set_ctty in tty-like dup methods entirely at some point */
  如果 (myself->ctty != CTTY_RELEASED)
    myself->set_ctty (这个, flags);
  report_tty_counts (child, "duped slave", "");
  返回 0;
}

整数
fhandler_pty_master::dup (fhandler_base *child, 整数)
{
  report_tty_counts (child, "duped master", "");
  返回 0;
}

整数
fhandler_pty_slave::tcgetattr (结构体 termios *t)
{
  *t = get_ttyp ()->ti;

  /* Workaround for rlwrap */
  cygheap_fdenum cfd (假);
  当 (cfd.next () >= 0)
    如果 (cfd->get_major () == DEV_PTYM_MAJOR
	&& cfd->get_minor () == get_minor ())
      {
	如果 (get_ttyp ()->pcon_start)
	  t->c_lflag &= ~(ICANON | ECHO);
	如果 (get_ttyp ()->pcon_activated)
	  t->c_iflag &= ~ICRNL;
	中断;
      }
  返回 0;
}

整数
fhandler_pty_slave::tcsetattr (整数, 常量 结构体 termios *t)
{
  acquire_output_mutex (mutex_timeout);
  get_ttyp ()->ti = *t;
  release_output_mutex ();
  返回 0;
}

整数
fhandler_pty_slave::tcflush (整数 queue)
{
  整数 ret = 0;

  termios_printf ("tcflush(%d) handle %p", queue, get_handle ());

  如果 (queue == TCIFLUSH || queue == TCIOFLUSH)
    {
      字符 pipe[MAX_PATH];
#ifdef __日月系统__
      __small_sprintf (pipe,
		       "\\\\.\\pipe\\msys-%S-pty%d-master-ctl",
		       &cygheap->installation_key, get_minor ());
#else
      __small_sprintf (pipe,
		       "\\\\.\\pipe\\cygwin-%S-pty%d-master-ctl",
		       &cygheap->installation_key, get_minor ());
#endif
      pipe_request req = { FLUSH_INPUT, GetCurrentProcessId () };
      pipe_reply repl;
      DWORD n;
      CallNamedPipe (pipe, &req, 大小 req, &repl, 大小 repl, &n, 500);
      size_t len = UINT_MAX;
      read (NULL, len);
      ret = ((整数) len) >= 0 ? 0 : -1;
    }
  如果 (queue == TCOFLUSH || queue == TCIOFLUSH)
    {
      /* do nothing for now. */
    }

  termios_printf ("%d=tcflush(%d)", ret, queue);
  返回 ret;
}

整数
fhandler_pty_slave::ioctl (无符号 整数 cmd, 空 *arg)
{
  termios_printf ("ioctl (%x)", cmd);
  整数 res = fhandler_termios::ioctl (cmd, arg);
  如果 (res <= 0)
    返回 res;

  如果 (myself->pgid && get_ttyp ()->getpgid () != myself->pgid
      && (无符号) myself->ctty == FHDEV (DEV_PTYS_MAJOR, get_minor ())
      && (get_ttyp ()->ti.c_lflag & TOSTOP))
    {
      /* background process */
      termios_printf ("bg ioctl pgid %d, tpgid %d, %s", myself->pgid,
		      get_ttyp ()->getpgid (), myctty ());
      raise (SIGTTOU);
    }

  整数 retval;
  开关 (cmd)
    {
    情况 TIOCGWINSZ:
    情况 TIOCSWINSZ:
      中断;
    情况 TIOCGPGRP:
      {
	pid_t pid = 这个->tcgetpgrp ();
	如果 (pid < 0)
	  retval = -1;
	否则
	  {
	    *((pid_t *) arg) = pid;
	    retval = 0;
	  }
      }
      跳转 out;
    情况 TIOCSPGRP:
      retval = 这个->tcsetpgrp ((pid_t) (intptr_t) arg);
      跳转 out;
    情况 FIONREAD:
      {
	DWORD n;
	如果 (!bytes_available (n))
	  {
	    set_errno (EINVAL);
	    retval = -1;
	  }
	否则
	  {
	    *(整数 *) arg = (整数) n;
	    retval = 0;
	  }
      }
      跳转 out;
    默认:
      返回 fhandler_base::ioctl (cmd, arg);
    }

  acquire_output_mutex (mutex_timeout);

  get_ttyp ()->cmd = cmd;
  get_ttyp ()->ioctl_retval = 0;
  开关 (cmd)
    {
    情况 TIOCGWINSZ:
      get_ttyp ()->arg.winsize = get_ttyp ()->winsize;
      *(结构体 winsize *) arg = get_ttyp ()->arg.winsize;
      get_ttyp ()->winsize = get_ttyp ()->arg.winsize;
      中断;
    情况 TIOCSWINSZ:
      如果 (get_ttyp ()->winsize.ws_row != ((结构体 winsize *) arg)->ws_row
	  || get_ttyp ()->winsize.ws_col != ((结构体 winsize *) arg)->ws_col
	  || get_ttyp ()->winsize.ws_ypixel != ((结构体 winsize *) arg)->ws_ypixel
	  || get_ttyp ()->winsize.ws_xpixel != ((结构体 winsize *) arg)->ws_xpixel
	 )
	{
	  如果 (get_ttyp ()->pcon_activated && get_ttyp ()->nat_pipe_owner_pid)
	    resize_pseudo_console ((结构体 winsize *) arg);
	  get_ttyp ()->arg.winsize = *(结构体 winsize *) arg;
	  get_ttyp ()->winsize = *(结构体 winsize *) arg;
	  get_ttyp ()->kill_pgrp (SIGWINCH);
	}
      中断;
    }

  release_output_mutex ();
  retval = get_ttyp ()->ioctl_retval;
  如果 (retval < 0)
    {
      set_errno (-retval);
      retval = -1;
    }

out:
  termios_printf ("%d = ioctl(%x)", retval, cmd);
  返回 retval;
}

整数
fhandler_pty_slave::fstat (结构体 stat *st)
{
  fhandler_termios::fstat (st);

  布尔类型 to_close = 假;
  如果 (!input_available_event)
    {
      字符 buf[MAX_PATH];
      shared_name (buf, INPUT_AVAILABLE_EVENT, get_minor ());
      input_available_event = OpenEvent (READ_CONTROL, TRUE, buf);
      如果 (input_available_event)
	to_close = 真;
    }
  st->st_mode = S_IFCHR;
  如果 (!input_available_event
      || get_object_attribute (input_available_event, &st->st_uid, &st->st_gid,
			       st->st_mode))
    {
      /* If we can't access the ACL, or if the tty doesn't actually exist,
	 then fake uid and gid to strict, system-like values. */
      st->st_mode = S_IFCHR | S_IRUSR | S_IWUSR;
      st->st_uid = 18;
      st->st_gid = 544;
    }
  如果 (to_close)
    CloseHandle (input_available_event);
  返回 0;
}

整数
fhandler_pty_slave::facl (整数 cmd, 整数 nentries, aclent_t *aclbufp)
{
  整数 res = -1;
  布尔类型 to_close = 假;
  security_descriptor sd;
  mode_t attr = S_IFCHR;

  开关 (cmd)
    {
      情况 SETACL:
	如果 (!aclsort (nentries, 0, aclbufp))
	  set_errno (ENOTSUP);
	中断;
      情况 GETACL:
	如果 (!aclbufp)
	  {
	    set_errno (EFAULT);
	    中断;
	  }
	fallthrough;
      情况 GETACLCNT:
	如果 (!input_available_event)
	  {
	    字符 buf[MAX_PATH];
	    shared_name (buf, INPUT_AVAILABLE_EVENT, get_minor ());
	    input_available_event = OpenEvent (READ_CONTROL, TRUE, buf);
	    如果 (input_available_event)
	      to_close = 真;
	  }
	如果 (!input_available_event
	    || get_object_sd (input_available_event, sd))
	  {
	    res = get_posix_access (NULL, attr, NULL, NULL, aclbufp, nentries);
	    如果 (aclbufp && res == MIN_ACL_ENTRIES)
	      {
		aclbufp[0].a_perm = S_IROTH | S_IWOTH;
		aclbufp[0].a_id = 18;
		aclbufp[1].a_id = 544;
	      }
	    中断;
	  }
	如果 (cmd == GETACL)
	  res = get_posix_access (sd, attr, NULL, NULL, aclbufp, nentries);
	否则
	  res = get_posix_access (sd, attr, NULL, NULL, NULL, 0);
	中断;
      默认:
	set_errno (EINVAL);
	中断;
    }
  如果 (to_close)
    CloseHandle (input_available_event);
  返回 res;
}

/* Helper function for fchmod and fchown, which just opens all handles
   and signals success via bool return. */
布尔类型
fhandler_pty_slave::fch_open_handles (布尔类型 chown)
{
  字符 buf[MAX_PATH];
  DWORD write_access = WRITE_DAC | (chown ? WRITE_OWNER : 0);

  _tc = cygwin_shared->tty[get_minor ()];
  shared_name (buf, INPUT_AVAILABLE_EVENT, get_minor ());
  input_available_event = OpenEvent (READ_CONTROL | write_access,
				     TRUE, buf);
  shared_name (buf, INPUT_TRANSFERRED_EVENT, get_minor ());
  input_transferred_to_cyg = OpenEvent (READ_CONTROL | write_access,
					TRUE, buf);
  output_mutex = get_ttyp ()->open_output_mutex (write_access);
  input_mutex = get_ttyp ()->open_input_mutex (write_access);
  pipe_sw_mutex = get_ttyp ()->open_mutex (PIPE_SW_MUTEX, write_access);
  inuse = get_ttyp ()->open_inuse (write_access);
  如果 (!input_available_event || !output_mutex || !input_mutex || !inuse
      || !input_transferred_to_cyg)
    {
      __seterrno ();
      返回 假;
    }
  返回 真;
}

/* Helper function for fchmod and fchown, which sets the new security
   descriptor on all objects representing the pty. */
整数
fhandler_pty_slave::fch_set_sd (security_descriptor &sd, 布尔类型 chown)
{
  security_descriptor sd_old;

  get_object_sd (input_available_event, sd_old);
  如果 (!set_object_sd (input_available_event, sd, chown)
      && !set_object_sd (input_transferred_to_cyg, sd, chown)
      && !set_object_sd (output_mutex, sd, chown)
      && !set_object_sd (input_mutex, sd, chown)
      && !set_object_sd (inuse, sd, chown))
    返回 0;
  set_object_sd (input_available_event, sd_old, chown);
  set_object_sd (input_transferred_to_cyg, sd_old, chown);
  set_object_sd (output_mutex, sd_old, chown);
  set_object_sd (input_mutex, sd_old, chown);
  set_object_sd (inuse, sd_old, chown);
  返回 -1;
}

/* Helper function for fchmod and fchown, which closes all object handles in
   the pty. */
空
fhandler_pty_slave::fch_close_handles ()
{
  close_maybe (input_available_event);
  close_maybe (input_transferred_to_cyg);
  close_maybe (output_mutex);
  close_maybe (input_mutex);
  close_maybe (inuse);
}

整数
fhandler_pty_slave::fchmod (mode_t mode)
{
  整数 ret = -1;
  布尔类型 to_close = 假;
  security_descriptor sd;
  uid_t uid;
  gid_t gid;
  mode_t orig_mode = S_IFCHR;

  如果 (!input_available_event)
    {
      to_close = 真;
      如果 (!fch_open_handles (假))
	跳转 errout;
    }
  sd.malloc (大小 (SECURITY_DESCRIPTOR));
  RtlCreateSecurityDescriptor (sd, SECURITY_DESCRIPTOR_REVISION);
  如果 (!get_object_attribute (input_available_event, &uid, &gid, orig_mode)
      && !create_object_sd_from_attribute (uid, gid, S_IFCHR | mode, sd))
    ret = fch_set_sd (sd, 假);
errout:
  如果 (to_close)
    fch_close_handles ();
  返回 ret;
}

整数
fhandler_pty_slave::fchown (uid_t uid, gid_t gid)
{
  整数 ret = -1;
  布尔类型 to_close = 假;
  security_descriptor sd;
  uid_t o_uid;
  gid_t o_gid;
  mode_t mode = S_IFCHR;

  如果 (uid == ILLEGAL_UID && gid == ILLEGAL_GID)
    返回 0;
  如果 (!input_available_event)
    {
      to_close = 真;
      如果 (!fch_open_handles (真))
	跳转 errout;
    }
  sd.malloc (大小 (SECURITY_DESCRIPTOR));
  RtlCreateSecurityDescriptor (sd, SECURITY_DESCRIPTOR_REVISION);
  如果 (!get_object_attribute (input_available_event, &o_uid, &o_gid, mode))
    {
      如果 (uid == ILLEGAL_UID)
	uid = o_uid;
      如果 (gid == ILLEGAL_GID)
	gid = o_gid;
      如果 (uid == o_uid && gid == o_gid)
	ret = 0;
      否则 如果 (!create_object_sd_from_attribute (uid, gid, mode, sd))
	ret = fch_set_sd (sd, 真);
    }
errout:
  如果 (to_close)
    fch_close_handles ();
  返回 ret;
}

/*******************************************************
 fhandler_pty_master
*/
fhandler_pty_master::fhandler_pty_master (整数 unit, dev_t via)
  : fhandler_pty_common (), pktmode (0), master_ctl (NULL),
    master_thread (NULL), from_master_nat (NULL), to_master_nat (NULL),
    from_slave_nat (NULL), to_slave_nat (NULL), echo_r (NULL), echo_w (NULL),
    dwProcessId (0), to_master (NULL), from_master (NULL),
    master_fwd_thread (NULL), h_pcon_in_dupped (NULL),
    nat_pipe_owner_pid_dupped (0)
{
  dev_referred_via = via;
  如果 (unit >= 0)
    dev ().parse (DEV_PTYM_MAJOR, unit);
  set_name ("/dev/ptmx");
}

整数
fhandler_pty_master::open (整数 flags, mode_t)
{
  如果 (!setup ())
    {
      set_errno (EMFILE);
      返回 0;
    }
  set_open_status ();
  dwProcessId = GetCurrentProcessId ();
  返回 1;
}

布尔类型
fhandler_pty_master::open_setup (整数 flags)
{
  set_flags ((flags & ~O_TEXT) | O_BINARY);
  字符 buf[大小 ("opened pty master for ptyNNNNNNNNNNN")];
  __small_sprintf (buf, "opened pty master for pty%d", get_minor ());
  report_tty_counts (这个, buf, "");
  返回 fhandler_base::open_setup (flags);
}

off_t
fhandler_pty_common::lseek (off_t, 整数)
{
  set_errno (ESPIPE);
  返回 -1;
}

整数
fhandler_pty_common::close (整数 flag)
{
  termios_printf ("pty%d <%p,%p> closing",
		  get_minor (), get_handle (), get_output_handle ());
  如果 (!ForceCloseHandle (input_mutex))
    termios_printf ("CloseHandle (input_mutex<%p>), %E", input_mutex);
  如果 (!ForceCloseHandle (pipe_sw_mutex))
    termios_printf ("CloseHandle (pipe_sw_mutex<%p>), %E", pipe_sw_mutex);
  如果 (!ForceCloseHandle1 (get_handle (), from_pty))
    termios_printf ("CloseHandle (get_handle ()<%p>), %E", get_handle ());
  如果 (!ForceCloseHandle1 (get_output_handle (), to_pty))
    termios_printf ("CloseHandle (get_output_handle ()<%p>), %E",
		    get_output_handle ());

  返回 0;
}

静态 内联 HANDLE
从进程取句柄 (DWORD pid, HANDLE h, 布尔类型 inh = 假)
{
  HANDLE ret = NULL;
  HANDLE owner = OpenProcess (PROCESS_DUP_HANDLE, FALSE, pid);
  如果 (owner)
    {
      如果 (!DuplicateHandle (owner, h, GetCurrentProcess (), &ret, 0, inh,
			    DUPLICATE_SAME_ACCESS))
	termios_printf ("DuplicateHandle() %p from process %d (%E)", h, pid);
      CloseHandle (owner);
    }
  否则
    termios_printf ("OpenProcess (%d) failed (%E).", pid);
  返回 ret;
}

空
fhandler_pty_common::resize_pseudo_console (结构体 winsize *ws)
{
  COORD size;
  size.X = ws->ws_col;
  size.Y = ws->ws_row;
  HPCON_INTERNAL hpcon_local;
  hpcon_local.hWritePipe =
    从进程取句柄 (get_ttyp ()->nat_pipe_owner_pid,
			     get_ttyp ()->h_pcon_write_pipe);
  如果 (hpcon_local.hWritePipe == NULL)
    返回;
  acquire_attach_mutex (mutex_timeout);
  ResizePseudoConsole ((HPCON) &hpcon_local, size);
  release_attach_mutex ();
  CloseHandle (hpcon_local.hWritePipe);
}

空
fhandler_pty_master::cleanup ()
{
  report_tty_counts (这个, "closing master", "");
  如果 (archetype)
    from_master_nat = from_master =
      to_master_nat = to_master = from_slave_nat = to_slave_nat = NULL;
  fhandler_base::cleanup ();
}

整数
fhandler_pty_master::close (整数 flag)
{
  OBJECT_BASIC_INFORMATION obi;
  NTSTATUS status;

  termios_printf ("closing from_master_nat(%p)/from_master(%p)/to_master_nat(%p)/to_master(%p) since we own them(%u)",
		  from_master_nat, from_master,
		  to_master_nat, to_master, dwProcessId);
  如果 (cygwin_finished_initializing)
    {
      如果 (master_ctl && get_ttyp ()->master_pid == myself->pid)
	{
	  字符 buf[MAX_PATH];
	  pipe_request req = { QUIT, GetCurrentProcessId () };
	  pipe_reply repl;
	  DWORD len;

#ifdef __日月系统__
	  __small_sprintf (buf, "\\\\.\\pipe\\msys-%S-pty%d-master-ctl",
#else
	  __small_sprintf (buf, "\\\\.\\pipe\\cygwin-%S-pty%d-master-ctl",
#endif
			   &cygheap->installation_key, get_minor ());
	  acquire_output_mutex (mutex_timeout);
	  如果 (master_ctl)
	    {
	      CallNamedPipe (buf, &req, 大小 req, &repl, 大小 repl, &len,
			     500);
	      CloseHandle (master_ctl);
	      master_thread->detach ();
	      get_ttyp ()->set_master_ctl_closed ();
	      master_ctl = NULL;
	    }
	  release_output_mutex ();
	  get_ttyp ()->stop_fwd_thread = 真;
	  WriteFile (to_master_nat, "", 0, &len, NULL);
	  master_fwd_thread->detach ();
	  如果 (helper_goodbye)
	    {
	      SetEvent (helper_goodbye);
	      WaitForSingleObject (helper_h_process, INFINITE);
	      CloseHandle (helper_h_process);
	      CloseHandle (helper_goodbye);
	      helper_h_process = 0;
	      helper_goodbye = NULL;
	    }
	}
    }

  /* Check if the last master handle has been closed.  If so, set
     input_available_event to wake up potentially waiting slaves. */
  acquire_output_mutex (mutex_timeout);
  status = NtQueryObject (get_output_handle (), ObjectBasicInformation,
			  &obi, 大小 obi, NULL);
  fhandler_pty_common::close ();
  release_output_mutex ();
  如果 (!ForceCloseHandle (output_mutex))
    termios_printf ("CloseHandle (output_mutex<%p>), %E", output_mutex);
  如果 (!NT_SUCCESS (status))
    debug_printf ("NtQueryObject: %y", status);
  否则 如果 (obi.HandleCount == 1)
    {
      termios_printf ("Closing last master of pty%d", get_minor ());
      如果 (get_ttyp ()->getsid () > 0)
	kill (get_ttyp ()->getsid (), SIGHUP);
      SetEvent (input_available_event);
    }

  如果 (!ForceCloseHandle (from_master_nat))
    termios_printf ("error closing from_master_nat %p, %E", from_master_nat);
  如果 (!ForceCloseHandle (to_master_nat))
    termios_printf ("error closing to_master_nat %p, %E", to_master_nat);
  from_master_nat = to_master_nat = NULL;
  如果 (!ForceCloseHandle (from_slave_nat))
    termios_printf ("error closing from_slave_nat %p, %E", from_slave_nat);
  from_slave_nat = NULL;
  如果 (!ForceCloseHandle (to_master))
    termios_printf ("error closing to_master %p, %E", to_master);
  to_master = NULL;
  ForceCloseHandle (echo_r);
  ForceCloseHandle (echo_w);
  echo_r = echo_w = NULL;
  如果 (to_slave_nat)
    ForceCloseHandle (to_slave_nat);
  to_slave_nat = NULL;

  如果 (have_execed || get_ttyp ()->master_pid != myself->pid)
    termios_printf ("not clearing: %d, master_pid %d",
		    have_execed, get_ttyp ()->master_pid);
  如果 (!ForceCloseHandle (input_available_event))
    termios_printf ("CloseHandle (input_available_event<%p>), %E",
		    input_available_event);
  如果 (!ForceCloseHandle (input_transferred_to_cyg))
    termios_printf ("CloseHandle (input_transferred_to_cyg<%p>), %E",
		    input_transferred_to_cyg);

  /* The from_master must be closed last so that the same pty is not
     allocated before cleaning up the other corresponding instances. */
  如果 (!ForceCloseHandle (from_master))
    termios_printf ("error closing from_master %p, %E", from_master);
  from_master = NULL;

  如果 (h_pcon_in_dupped)
    ForceCloseHandle (h_pcon_in_dupped);
  h_pcon_in_dupped = NULL;

  返回 0;
}

line_edit_status
fhandler_pty_master::line_edit_maybe (常量 字符 *ptr, size_t len,
				      termios &ti, ssize_t *n)
{
  DWORD m;
  如果 (get_ttyp ()->req_xfer_input
      && get_ttyp ()->pty_input_state_eq (tty::to_nat))
    {
      WriteFile (to_slave_nat, ptr, len, &m, NULL);
      *n = (ssize_t) m;
      返回 line_edit_ok;
    }
  否则
    返回 line_edit (ptr, len, ti, n);
}

ssize_t
fhandler_pty_master::write (常量 空 *ptr, size_t len)
{
  size_t orig_len = len;

  ssize_t ret;
  字符 *p = (字符 *) ptr;
  termios &ti = tc ()->ti;

  bg_check_types bg = bg_check (SIGTTOU);
  如果 (bg <= bg_eof)
    返回 (ssize_t) bg;

  push_process_state process_state (PID_TTYOU);

  get_ttyp ()->discard_input = 假;

  /* This input transfer is needed when cygwin-app which is started from
     non-cygwin app is terminated while pseudo console is disabled. */
  如果 (!get_ttyp ()->pcon_activated && !get_ttyp ()->pcon_start
      && to_be_read_from_nat_pipe ())
    {
      WaitForSingleObject (input_mutex, mutex_timeout);
      如果 (get_ttyp ()->nat_fg (get_ttyp ()->getpgid ())
	  && get_ttyp ()->pty_input_state == tty::to_cyg)
	{
	  acquire_attach_mutex (mutex_timeout);
	  fhandler_pty_slave::transfer_input (tty::to_nat, from_master,
					      get_ttyp (),
					      input_available_event,
					      input_transferred_to_cyg);
	  release_attach_mutex ();
	}
      ReleaseMutex (input_mutex);
    }

  如果 (get_ttyp ()->pcon_start)
    { /* Reaches here when pseudo console initialization is on going. */
      /* Pseudo condole support uses "CSI6n" to get cursor position.
	 If the reply for "CSI6n" is divided into multiple writes,
	 pseudo console sometimes does not recognize it.  Therefore,
	 put them together into wpbuf and write all at once. */
      静态 常量 整数 wpbuf_len = strlen ("\033[32768;32868R");
      静态 字符 wpbuf[wpbuf_len];
      静态 整数 ixput = 0;
      静态 整数 state = 0;
      静态 DWORD wp_tid = 0;

      DWORD n;
      WaitForSingleObject (input_mutex, mutex_timeout);
      len = 0;
      循环 (size_t i = 0; i < orig_len; i++)
	{
	  如果 (p[i] == '\033')
	    {
	      如果 (ixput)
		line_edit_maybe (wpbuf, ixput, ti, &ret);
	      ixput = 0;
	      state = 1;
	      wp_tid = _my_tls.thread_id;
	    }
	  如果 (state == 1 && wp_tid == _my_tls.thread_id)
	    {
	      如果 (ixput < wpbuf_len)
		wpbuf[ixput++] = p[i];
	      否则
		{
		  如果 (!get_ttyp ()->req_xfer_input)
		    WriteFile (to_slave_nat, wpbuf, ixput, &n, NULL);
		  ixput = 0;
		  wpbuf[ixput++] = p[i];
		}
	    }
	  否则
	    line_edit_maybe (p + i, 1, ti, &ret);
	  len = orig_len - i - 1;
	  ptr = p + i + 1;
	  如果 (state == 1 && wp_tid == _my_tls.thread_id && p[i] == 'R')
	    state = 2;
	  如果 (state == 2)
	    {
	      /* req_xfer_input is true if "ESC[6n" was sent just for
		 triggering transfer_input() in master. In this case,
		 the response sequence should not be written. */
	      如果 (!get_ttyp ()->req_xfer_input)
		WriteFile (to_slave_nat, wpbuf, ixput, &n, NULL);
	      ixput = 0;
	      state = 0;
	      wp_tid = 0;
	      get_ttyp ()->pcon_start = 假;
	      中断;
	    }
	}
      ReleaseMutex (input_mutex);

      如果 (!get_ttyp ()->pcon_start)
	{ /* Pseudo console initialization has been done in above code. */
	  WaitForSingleObject (input_mutex, mutex_timeout);
	  pinfo pp (get_ttyp ()->pcon_start_pid);
	  如果 (get_ttyp ()->switch_to_nat_pipe
	      && pp && pp->pgid == get_ttyp ()->getpgid ()
	      && get_ttyp ()->pty_input_state_eq (tty::to_cyg))
	    {
	      如果 (!get_ttyp ()->req_xfer_input)
		{
		  HANDLE pcon_handle_ready_event =
		    get_ttyp ()->pcon_handle_ready_event;
		  pcon_handle_ready_event =
		    从进程取句柄 (get_ttyp ()->nat_pipe_owner_pid,
					     pcon_handle_ready_event);
		  如果 (pcon_handle_ready_event)
		    {
		      cygwait (pcon_handle_ready_event, INFINITE);
		      ResetEvent (pcon_handle_ready_event);
		      CloseHandle (pcon_handle_ready_event);
		    }
		}

	      /* This accept_input() call is needed in order to transfer input
		 which is not accepted yet to non-cygwin pipe. */
	      如果 (get_readahead_valid ())
		accept_input ();
	      acquire_attach_mutex (mutex_timeout);
	      fhandler_pty_slave::transfer_input (tty::to_nat, from_master,
						  get_ttyp (),
						  input_available_event,
						  input_transferred_to_cyg);
	      release_attach_mutex ();
	    }
	  get_ttyp ()->req_xfer_input = 假;
	  ReleaseMutex (input_mutex);
	  get_ttyp ()->pcon_start_pid = 0;
	}
      如果 (len == 0)
	返回 orig_len;
    }

  /* Write terminal input to to_slave_nat pipe instead of output_handle
     if current application is native console application. */
  WaitForSingleObject (input_mutex, mutex_timeout);
  如果 (get_ttyp ()->pcon_activated
      && get_ttyp ()->pty_input_state == tty::to_nat)
    { /* Reaches here when non-cygwin app is foreground and pseudo console
	 is activated. */
      tmp_pathbuf tp;
      字符 *buf = tp.c_get ();
      size_t nlen = len;
      如果 (get_ttyp ()->term_code_page != CP_UTF8)
	{
	  静态 mbstate_t mbp;
	  nlen = NT_MAX_PATH;
	  转换多字节字符串 (CP_UTF8, buf, &nlen,
			  get_ttyp ()->term_code_page, (常量 字符 *) ptr, len,
			  &mbp);
	}
      否则
	memcpy (buf, ptr, nlen);

      如果 (get_ttyp ()->nat_pipe_owner_pid != nat_pipe_owner_pid_dupped)
	{
	  如果 (!nat_pipe_owner_self (get_ttyp ()->nat_pipe_owner_pid))
	    {
	      如果 (h_pcon_in_dupped)
		ForceCloseHandle (h_pcon_in_dupped);
	      h_pcon_in_dupped =
		从进程取句柄 (get_ttyp ()->nat_pipe_owner_pid,
					 get_ttyp ()->h_pcon_in);
	      如果 (h_pcon_in_dupped)
		nat_pipe_owner_pid_dupped = get_ttyp ()->nat_pipe_owner_pid;
	      否则
		nat_pipe_owner_pid_dupped = 0;
	    }
	  否则
	    {
	      h_pcon_in_dupped = get_ttyp ()->h_pcon_in;
	      nat_pipe_owner_pid_dupped = get_ttyp ()->nat_pipe_owner_pid;
	    }
	}

      /* Retrieve console mode */
      DWORD cons_mode = ENABLE_VIRTUAL_TERMINAL_INPUT;
      如果 (h_pcon_in_dupped && memchr (buf, '\010' /* Ctrl-H */, nlen))
	{
	  如果 (!nat_pipe_owner_self (nat_pipe_owner_pid_dupped))
	    {
	      DWORD resume_pid =
		attach_console_temporarily (nat_pipe_owner_pid_dupped);
	      GetConsoleMode (h_pcon_in_dupped, &cons_mode);
	      resume_from_temporarily_attach (resume_pid);
	    }
	  否则
	    GetConsoleMode (h_pcon_in_dupped, &cons_mode);
	}

      len = nlen;
      循环 (size_t i = 0, j = 0; i < len; i++)
	{
	  process_sig_state r = process_sigs (buf[i], get_ttyp (), 这个);
	  如果 (r != done_with_debugger)
	    {
	      字符 c = buf[i];
	      /* Workaround for pseudo console in Windows 11 */
	      如果 (!(cons_mode & ENABLE_VIRTUAL_TERMINAL_INPUT))
		/* Undesired backspace conversion in pseudo console does
		   not happen if ENABLE_VIRTUAL_TERMINAL_INPUT is set. */
		如果 (c == '\010') /* Ctrl-H */
		  c = '\177';  /* Backspace */
	      buf[j++] = c;
	    }
	  否则
	    nlen--;
	}

      DWORD n;
      如果 (nlen)
	WriteFile (to_slave_nat, buf, nlen, &n, NULL);
      ReleaseMutex (input_mutex);

      返回 orig_len;
    }

  /* The code path reaches here when pseudo console is not activated
     or cygwin process is foreground even though pseudo console is
     activated. */
  line_edit_status status = line_edit (p, len, ti, &ret);
  ReleaseMutex (input_mutex);

  如果 (status > line_edit_signalled && status != line_edit_pipe_full)
    返回 -1;
  返回 orig_len - len + ret;
}

空
fhandler_pty_master::read (空 *ptr, size_t& len)
{
  bg_check_types bg = bg_check (SIGTTIN);
  如果 (bg <= bg_eof)
    {
      len = (size_t) bg;
      返回;
    }
  push_process_state process_state (PID_TTYIN);
  len = (size_t) process_slave_output ((字符 *) ptr, len, pktmode);
}

整数
fhandler_pty_master::tcgetattr (结构体 termios *t)
{
  *t = cygwin_shared->tty[get_minor ()]->ti;
  /* Workaround for rlwrap v0.40 or later */
  如果 (get_ttyp ()->pcon_start)
    t->c_lflag &= ~(ICANON | ECHO);
  如果 (get_ttyp ()->pcon_activated)
    t->c_iflag &= ~ICRNL;
  返回 0;
}

整数
fhandler_pty_master::tcsetattr (整数, 常量 结构体 termios *t)
{
  cygwin_shared->tty[get_minor ()]->ti = *t;
  返回 0;
}

整数
fhandler_pty_master::tcflush (整数 queue)
{
  整数 ret = 0;

  termios_printf ("tcflush(%d) handle %p", queue, get_handle ());

  如果 (queue == TCIFLUSH || queue == TCIOFLUSH)
    ret = process_slave_output (NULL, OUT_BUFFER_SIZE, 0);
  如果 (queue == TCOFLUSH || queue == TCIOFLUSH)
    {
      /* do nothing for now. */
    }

  termios_printf ("%d=tcflush(%d)", ret, queue);
  返回 ret;
}

整数
fhandler_pty_master::ioctl (无符号 整数 cmd, 空 *arg)
{
  整数 res = fhandler_termios::ioctl (cmd, arg);
  如果 (res <= 0)
    返回 res;

  开关 (cmd)
    {
    情况 TIOCPKT:
      pktmode = *(整数 *) arg;
      中断;
    情况 TIOCGWINSZ:
      *(结构体 winsize *) arg = get_ttyp ()->winsize;
      中断;
    情况 TIOCSWINSZ:
      如果 (get_ttyp ()->winsize.ws_row != ((结构体 winsize *) arg)->ws_row
	  || get_ttyp ()->winsize.ws_col != ((结构体 winsize *) arg)->ws_col
	  || get_ttyp ()->winsize.ws_ypixel != ((结构体 winsize *) arg)->ws_ypixel
	  || get_ttyp ()->winsize.ws_xpixel != ((结构体 winsize *) arg)->ws_xpixel
	 )
	{
	  如果 (get_ttyp ()->pcon_activated && get_ttyp ()->nat_pipe_owner_pid)
	    resize_pseudo_console ((结构体 winsize *) arg);
	  get_ttyp ()->winsize = *(结构体 winsize *) arg;
	  get_ttyp ()->kill_pgrp (SIGWINCH);
	}
      中断;
    情况 TIOCGPGRP:
      *((pid_t *) arg) = 这个->tcgetpgrp ();
      中断;
    情况 TIOCSPGRP:
      返回 这个->tcsetpgrp ((pid_t) (intptr_t) arg);
    情况 FIONREAD:
      {
	DWORD n;
	如果 (!bytes_available (n))
	  {
	    set_errno (EINVAL);
	    返回 -1;
	  }
	*(整数 *) arg = (整数) n;
      }
      中断;
    默认:
      返回 fhandler_base::ioctl (cmd, arg);
    }
  返回 0;
}

整数
fhandler_pty_master::ptsname_r (字符 *buf, size_t buflen)
{
  字符 tmpbuf[TTY_NAME_MAX];

  __ptsname (tmpbuf, get_minor ());
  如果 (buflen <= strlen (tmpbuf))
    {
      set_errno (ERANGE);
      返回 ERANGE;
    }
  strcpy (buf, tmpbuf);
  返回 0;
}

空
fhandler_pty_common::set_close_on_exec (布尔类型 val)
{
  // Cygwin processes will handle this specially on exec.
  close_on_exec (val);
}

空
fhandler_pty_slave::setup_locale (空)
{
  外部 UINT __eval_codepage_from_internal_charset ();

  如果 (!get_ttyp ()->term_code_page)
    {
      get_ttyp ()->term_code_page = __eval_codepage_from_internal_charset ();
      acquire_attach_mutex (mutex_timeout);
      SetConsoleCP (get_ttyp ()->term_code_page);
      SetConsoleOutputCP (get_ttyp ()->term_code_page);
      release_attach_mutex ();
    }
}

bg_check_types
fhandler_pty_slave::bg_check (整数 sig, 布尔类型 dontsignal)
{
  reset_switch_to_nat_pipe ();
  返回 fhandler_termios::bg_check (sig, dontsignal);
}

空
fhandler_pty_slave::fixup_after_fork (HANDLE parent)
{
  create_invisible_console ();
  /* attach_mutex is initialized not only in the fork() case, but also in
     the exec() case, since fixup_after_exec() calls fixup_after_fork(). */
  attach_mutex = get_ttyp ()->open_mutex (ATTACH_MUTEX, MAXIMUM_ALLOWED);

  // fork_fixup (parent, inuse, "inuse");
  // fhandler_pty_common::fixup_after_fork (parent);
  report_tty_counts (这个, "inherited", "");
}

空
fhandler_pty_slave::fixup_after_exec ()
{
  如果 (!close_on_exec ())
    {
      fixup_after_fork (NULL);	/* No parent handle required. */
      如果 (get_ttyp ()->pcon_activated)
	fixup_input_state_for_cygwin_app ();
    }

  /* Hook Console API */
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
}

/* This thread function handles the master control pipe.  It waits for a
   client to connect.  Then it checks if the client process has permissions
   to access the tty handles.  If so, it opens the client process and
   duplicates the handles into that process.  If that fails, it sends a reply
   with at least one handle set to NULL and an error code.  Last but not
   least, the client is disconnected and the thread waits for the next client.

   A special case is when the master side of the tty is about to be closed.
   The client side is the fhandler_pty_master::close function and it sends
   a PID -1 in that case.  A check is performed that the request to leave
   really comes from the master process itself.

   Since there's always only one pipe instance, there's a chance that clients
   have to wait to connect to the master control pipe.  Therefore the client
   calls to CallNamedPipe should have a big enough timeout value.  For now this
   is 500ms.  Hope that's enough. */

/* The function pty_master_thread() should be static because the instance
   is deleted if the master is dup()'ed and the original is closed. In
   this case, dup()'ed instance still exists, therefore, master thread
   is also still alive even though the instance has been deleted. As a
   result, accesing member variables in this function causes access
   violation. */

DWORD
fhandler_pty_master::pty_master_thread (常量 master_thread_param_t *p)
{
  布尔类型 exit = 假;
  GENERIC_MAPPING map = { EVENT_QUERY_STATE, EVENT_MODIFY_STATE, 0,
			  EVENT_QUERY_STATE | EVENT_MODIFY_STATE };
  pipe_request req;
  DWORD len;
  security_descriptor sd;
  HANDLE token;
  PRIVILEGE_SET ps;
  DWORD pid;
  NTSTATUS status;

  termios_printf ("Entered");
  当 (!exit && (ConnectNamedPipe (p->master_ctl, NULL)
		   || GetLastError () == ERROR_PIPE_CONNECTED))
    {
      pipe_reply repl = { NULL, NULL, NULL, NULL, NULL, NULL, 0 };
      布尔类型 deimp = 假;
      NTSTATUS allow = STATUS_ACCESS_DENIED;
      ACCESS_MASK access = EVENT_MODIFY_STATE;
      HANDLE client = NULL;

      如果 (!ReadFile (p->master_ctl, &req, 大小 req, &len, NULL))
	{
	  termios_printf ("ReadFile, %E");
	  跳转 reply;
	}
      如果 (!GetNamedPipeClientProcessId (p->master_ctl, &pid))
	pid = req.pid;
      如果 (get_object_sd (p->input_available_event, sd))
	{
	  termios_printf ("get_object_sd, %E");
	  跳转 reply;
	}
      cygheap->user.deimpersonate ();
      deimp = 真;
      如果 (!ImpersonateNamedPipeClient (p->master_ctl))
	{
	  termios_printf ("ImpersonateNamedPipeClient, %E");
	  跳转 reply;
	}
      status = NtOpenThreadToken (GetCurrentThread (), TOKEN_QUERY, TRUE,
				  &token);
      如果 (!NT_SUCCESS (status))
	{
	  termios_printf ("NtOpenThreadToken, %y", status);
	  SetLastError (RtlNtStatusToDosError (status));
	  跳转 reply;
	}
      len = 大小 ps;
      status = NtAccessCheck (sd, token, access, &map, &ps, &len, &access,
			      &allow);
      NtClose (token);
      如果 (!NT_SUCCESS (status))
	{
	  termios_printf ("NtAccessCheck, %y", status);
	  SetLastError (RtlNtStatusToDosError (status));
	  跳转 reply;
	}
      如果 (!RevertToSelf ())
	{
	  termios_printf ("RevertToSelf, %E");
	  跳转 reply;
	}
      如果 (req.cmd == QUIT) /* Request to finish thread. */
	{
	  /* Check if the requesting process is the master process itself. */
	  如果 (pid == GetCurrentProcessId ())
	    exit = 真;
	  跳转 reply;
	}
      如果 (req.cmd == FLUSH_INPUT)
	{
	  p->master->eat_readahead (-1);
	  跳转 reply;
	}
      如果 (NT_SUCCESS (allow))
	{
	  client = OpenProcess (PROCESS_DUP_HANDLE, FALSE, pid);
	  如果 (!client)
	    {
	      termios_printf ("OpenProcess, %E");
	      跳转 reply;
	    }
	  如果 (!DuplicateHandle (GetCurrentProcess (), p->from_master_nat,
			       client, &repl.from_master_nat,
			       0, TRUE, DUPLICATE_SAME_ACCESS))
	    {
	      termios_printf ("DuplicateHandle (from_master_nat), %E");
	      跳转 reply;
	    }
	  如果 (!DuplicateHandle (GetCurrentProcess (), p->from_master,
			       client, &repl.from_master,
			       0, TRUE, DUPLICATE_SAME_ACCESS))
	    {
	      termios_printf ("DuplicateHandle (from_master), %E");
	      跳转 reply;
	    }
	  如果 (!DuplicateHandle (GetCurrentProcess (), p->to_master_nat,
				client, &repl.to_master_nat,
				0, TRUE, DUPLICATE_SAME_ACCESS))
	    {
	      termios_printf ("DuplicateHandle (to_master_nat), %E");
	      跳转 reply;
	    }
	  如果 (!DuplicateHandle (GetCurrentProcess (), p->to_master,
				client, &repl.to_master,
				0, TRUE, DUPLICATE_SAME_ACCESS))
	    {
	      termios_printf ("DuplicateHandle (to_master), %E");
	      跳转 reply;
	    }
	  如果 (!DuplicateHandle (GetCurrentProcess (), p->to_slave_nat,
				client, &repl.to_slave_nat,
				0, TRUE, DUPLICATE_SAME_ACCESS))
	    {
	      termios_printf ("DuplicateHandle (to_slave_nat), %E");
	      跳转 reply;
	    }
	  如果 (!DuplicateHandle (GetCurrentProcess (), p->to_slave,
				client, &repl.to_slave,
				0, TRUE, DUPLICATE_SAME_ACCESS))
	    {
	      termios_printf ("DuplicateHandle (to_slave), %E");
	      跳转 reply;
	    }
	}
reply:
      repl.error = GetLastError ();
      如果 (client)
	CloseHandle (client);
      如果 (deimp)
	cygheap->user.reimpersonate ();
      sd.free ();
      termios_printf ("Reply: from %p, to %p, error %u",
		      repl.from_master_nat, repl.to_master_nat, repl.error );
      如果 (!WriteFile (p->master_ctl, &repl, 大小 repl, &len, NULL))
	termios_printf ("WriteFile, %E");
      如果 (!DisconnectNamedPipe (p->master_ctl))
	termios_printf ("DisconnectNamedPipe, %E");
    }
  termios_printf ("Leaving");
  返回 0;
}

空
fhandler_pty_master::apply_line_edit_to_transferred_input ()
{
  /* cyg pipe is fhandler_pty_common::pipesize (128K) depth, so memory
     allocated by w_get() (128K) is enough here. */
  tmp_pathbuf tp;
  字符 *buf = (字符 *) tp.w_get ();
  DWORD n;
  ReadFile (from_master, buf, NT_MAX_PATH * 2, &n, NULL);
  字符 *p = buf;
  当 (n)
    {
      ssize_t ret;
      line_edit (p, n, get_ttyp ()->ti, &ret);
      n -= ret;
      p += ret;
    }
}

静态 DWORD
pty_master_thread (VOID *arg)
{
  fhandler_pty_master::master_thread_param_t p;
  ((fhandler_pty_master *) arg)->get_master_thread_param (&p);
  返回 fhandler_pty_master::pty_master_thread (&p);
}

/* The function pty_master_fwd_thread() should be static because the
   instance is deleted if the master is dup()'ed and the original is
   closed. In this case, dup()'ed instance still exists, therefore,
   master forwarding thread is also still alive even though the instance
   has been deleted. As a result, accesing member variables in this
   function causes access violation. */

DWORD
fhandler_pty_master::pty_master_fwd_thread (常量 master_fwd_thread_param_t *p)
{
  DWORD rlen;
  tmp_pathbuf tp;
  字符 *outbuf = tp.c_get ();
  字符 *mbbuf = tp.c_get ();
  静态 mbstate_t mbp;
  OVERLAPPED ov = {0, };
  ov.hEvent = CreateEvent(NULL, TRUE, FALSE, NULL);
  HANDLE w[2] = {ov.hEvent, p->input_transferred_to_cyg};

  termios_printf ("Started.");
  循环 (;;)
    {
      p->ttyp->fwd_last_time = GetTickCount64 ();
      如果 (!ReadFile (p->from_slave_nat, outbuf, NT_MAX_PATH, NULL, &ov)
	  && GetLastError () != ERROR_IO_PENDING)
	{
	  termios_printf ("ReadFile for forwarding failed, %E");
	  中断;
	}
wait_event:
      开关 (WaitForMultipleObjects (2, w, FALSE, INFINITE))
	{
	情况 WAIT_OBJECT_0:
	  GetOverlappedResult (p->from_slave_nat, &ov, &rlen, FALSE);
	  ResetEvent (ov.hEvent);
	  中断;
	情况 WAIT_OBJECT_0 + 1:
	  p->master->apply_line_edit_to_transferred_input ();
	  ResetEvent (p->input_transferred_to_cyg);
	  跳转 wait_event;
	默认:
	  /* Not expected to happen */
	  debug_printf ("WaitForMultipleObjects() returns unexpectedly.");
	  Sleep (10);
	  跳转 wait_event;
	}
      如果 (p->ttyp->stop_fwd_thread)
	中断;
      ssize_t wlen = rlen;
      字符 *ptr = outbuf;
      如果 (p->ttyp->pcon_activated)
	{
	  /* Avoid setting window title to "cygwin-console-helper.exe" */
	  整数 state = 0;
	  整数 start_at = 0;
	  循环 (DWORD i=0; i<rlen; i++)
	    如果 (state == 0 && outbuf[i] == '\033')
	      {
		start_at = i;
		state = 1;
		继续;
	      }
	    否则 如果 ((state == 1 && outbuf[i] == ']') ||
		     (state == 2 && outbuf[i] == '0') ||
		     (state == 3 && outbuf[i] == ';') ||
		     (state == 4 && outbuf[i] == '\033'))
	      {
		state ++;
		继续;
	      }
	    否则 如果 ((state == 4 && outbuf[i] == '\a')
		     || (state == 5 && outbuf[i] == '\\'))
	      {
		常量 字符 *helper_str = "\\bin\\cygwin-console-helper.exe";
		如果 (memmem (&outbuf[start_at], i + 1 - start_at,
			    helper_str, strlen (helper_str)))
		  {
		    memmove (&outbuf[start_at], &outbuf[i+1], rlen-i-1);
		    rlen = wlen = start_at + rlen - i - 1;
		    i = start_at - 1;
		  }
		state = 0;
		继续;
	      }
	    否则 如果 (state == 4)
	      继续;
	    否则 如果 (outbuf[i] == '\033')
	      {
		start_at = i;
		state = 1;
		继续;
	      }
	    否则
	      {
		state = 0;
		继续;
	      }

	  /* Remove CSI > Pm m */
	  state = 0;
	  循环 (DWORD i = 0; i < rlen; i++)
	    如果 (outbuf[i] == '\033')
	      {
		start_at = i;
		state = 1;
		继续;
	      }
	    否则 如果 ((state == 1 && outbuf[i] == '[')
		     || (state == 2 && outbuf[i] == '>'))
	      {
		state ++;
		继续;
	      }
	    否则 如果 (state == 3 && (isdigit (outbuf[i]) || outbuf[i] == ';'))
	      继续;
	    否则 如果 (state == 3 && outbuf[i] == 'm')
	      {
		memmove (&outbuf[start_at], &outbuf[i+1], rlen-i-1);
		rlen = wlen = start_at + rlen - i - 1;
		state = 0;
		i = start_at - 1;
		继续;
	      }
	    否则
	      state = 0;

	  /* Remove CSI ? 9001 h/l (win32-input-mode) */
	  /* Remove CSI ? 1004 h/l (focus report) */
	  整数 arg = 0;
	  state = 0;
	  循环 (DWORD i = 0; i < rlen; i++)
	    如果 (outbuf[i] == '\033')
	      {
		start_at = i;
		state = 1;
		继续;
	      }
	    否则 如果 ((state == 1 && outbuf[i] == '[')
		     || (state == 2 && outbuf[i] == '?'))
	      {
		state ++;
		继续;
	      }
	    否则 如果 (state == 3 && isdigit (outbuf[i]))
	      arg = arg * 10 + (outbuf[i] - '0');
	    否则 如果 (state == 3 && outbuf[i] == ';')
	      arg = 0;
	    否则 如果 (state == 3 && (arg == 9001 || arg == 1004)
		     && (outbuf[i] == 'h' || outbuf[i] == 'l'))
	      {
		memmove (&outbuf[start_at], &outbuf[i+1], rlen-i-1);
		rlen = wlen = start_at + rlen - i - 1;
		state = 0;
		i = start_at - 1;
		继续;
	      }
	    否则
	      state = 0;

	  /* Remove OSC Ps ; ? BEL/ST */
	  state = 0;
	  循环 (DWORD i = 0; i < rlen; i++)
	    如果 (state == 0 && outbuf[i] == '\033')
	      {
		start_at = i;
		state = 1;
		继续;
	      }
	    否则 如果 ((state == 1 && outbuf[i] == ']')
		     || (state == 2 && outbuf[i] == ';')
		     || (state == 3 && outbuf[i] == '?')
		     || (state == 4 && outbuf[i] == '\033'))
	      {
		state ++;
		继续;
	      }
	    否则 如果 (state == 2 && isdigit (outbuf[i]))
	      继续;
	    否则 如果 ((state == 4 && outbuf[i] == '\a')
		     || (state == 5 && outbuf[i] == '\\'))
	      {
		memmove (&outbuf[start_at], &outbuf[i+1], rlen-i-1);
		rlen = wlen = start_at + rlen - i - 1;
		state = 0;
		i = start_at - 1;
		继续;
	      }
	    否则 如果 (outbuf[i] == '\033')
	      {
		start_at = i;
		state = 1;
		继续;
	      }
	    否则
	      state = 0;

	  /* Workaround for rlwrap in Win11. rlwrap treats text between
	     NLs as a line, however, pseudo console in Win11 somtimes
	     omits NL before "CSIm;nH". This does not happen in Win10. */
	  如果 (wincap.has_pcon_omit_nl_before_cursor_move ())
	    {
	      state = 0;
	      循环 (DWORD i = 0; i < rlen; i++)
		如果 (state == 0 && outbuf[i] == '\033')
		  {
		    start_at = i;
		    state++;
		    继续;
		  }
		否则 如果 (state == 1 && outbuf[i] == '[')
		  {
		    state++;
		    继续;
		  }
		否则 如果 (state == 2
			 && (isdigit (outbuf[i]) || outbuf[i] == ';'))
		  继续;
		否则 如果 (state == 2 && outbuf[i] == 'H')
		  {
		    /* Add omitted CR NL before "CSIm;nH". However, when the
		       cusor is on the bottom-most line, adding NL might cause
		       unexpected scrolling. To avoid this, add "CSI H" before
		       CR NL. */
		    常量 字符 *ins = "\033[H\r\n";
		    常量 整数 ins_len = strlen (ins);
		    如果 (rlen + ins_len <= NT_MAX_PATH)
		      {
			memmove (&outbuf[start_at + ins_len],
				 &outbuf[start_at], rlen - start_at);
			memcpy (&outbuf[start_at], ins, ins_len);
			rlen += ins_len;
			i += ins_len;
		      }
		    state = 0;
		    继续;
		  }
		否则
		  state = 0;
	    }

	  如果 (p->ttyp->term_code_page != CP_UTF8)
	    {
	      size_t nlen = NT_MAX_PATH;
	      转换多字节字符串 (p->ttyp->term_code_page, mbbuf, &nlen,
			      CP_UTF8, ptr, wlen, &mbp);

	      ptr = mbbuf;
	      wlen = rlen = nlen;
	    }

	  /* OPOST processing was already done in pseudo console,
	     so just write it to to_master. */
	  DWORD written;
	  当 (rlen>0)
	    {
	      如果 (!WriteFile (p->to_master, ptr, wlen, &written, NULL))
		{
		  termios_printf ("WriteFile for forwarding failed, %E");
		  中断;
		}
	      ptr += written;
	      wlen = (rlen -= written);
	    }
	  继续;
	}

      UINT cp_from;
      pinfo pinfo_target = pinfo (p->ttyp->invisible_console_pid);
      DWORD target_pid = 0;
      如果 (pinfo_target)
	target_pid = pinfo_target->dwProcessId;
      如果 (target_pid)
	{
	  /* Slave attaches to a different console than master.
	     Therefore reattach here. */
	  DWORD resume_pid =
	    attach_console_temporarily (target_pid);
	  cp_from = GetConsoleOutputCP ();
	  resume_from_temporarily_attach (resume_pid);
	}
      否则
	cp_from = GetConsoleOutputCP ();

      如果 (p->ttyp->term_code_page != cp_from)
	{
	  size_t nlen = NT_MAX_PATH;
	  转换多字节字符串 (p->ttyp->term_code_page, mbbuf, &nlen,
			  cp_from, ptr, wlen, &mbp);

	  ptr = mbbuf;
	  wlen = rlen = nlen;
	}

      WaitForSingleObject (p->output_mutex, mutex_timeout);
      当 (rlen>0)
	{
	  如果 (!process_opost_output (p->to_master, ptr, wlen,
				     真 /* disable output_stopped */,
				     p->ttyp, 假))
	    {
	      termios_printf ("WriteFile for forwarding failed, %E");
	      中断;
	    }
	  ptr += wlen;
	  wlen = (rlen -= wlen);
	}
      ReleaseMutex (p->output_mutex);
    }
  返回 0;
}

静态 DWORD
pty_master_fwd_thread (VOID *arg)
{
  fhandler_pty_master::master_fwd_thread_param_t p;
  ((fhandler_pty_master *) arg)->get_master_fwd_thread_param (&p);
  返回 fhandler_pty_master::pty_master_fwd_thread (&p);
}

内联 静态 布尔类型
is_running_as_service (空)
{
  返回 check_token_membership (well_known_service_sid)
    || cygheap->user.saved_sid () == well_known_system_sid;
}

布尔类型
fhandler_pty_master::setup ()
{
  整数 res;
  security_descriptor sd;
  SECURITY_ATTRIBUTES sa = { 大小 (SECURITY_ATTRIBUTES), NULL, TRUE };

  /* Find an unallocated pty to use. */
  /* Create a pipe for cygwin app (master to slave) simultaneously. */
  整数 unit = cygwin_shared->tty.allocate (from_master, get_output_handle ());
  如果 (unit < 0)
    返回 假;

  ProtectHandle1 (get_output_handle (), to_pty);

  tty& t = *cygwin_shared->tty[unit];
  _tc = (tty_min *) &t;

  tcinit (真);		/* Set termios information.  Force initialization. */

  常量 字符 *errstr = NULL;
  DWORD pipe_mode = PIPE_NOWAIT;

  如果 (!SetNamedPipeHandleState (get_output_handle (), &pipe_mode, NULL, NULL))
    termios_printf ("can't set output_handle(%p) to non-blocking mode",
		    get_output_handle ());

  /* Pipe for non-cygwin apps (slave to master) */
  字符 pipename[大小 ("ptyNNNN-from-master-nat")];
  __small_sprintf (pipename, "pty%d-to-master-nat", unit);
  res = fhandler_pipe::create (&sec_none, &from_slave_nat, &to_master_nat,
			       fhandler_pty_common::pipesize, pipename,
			       FILE_FLAG_OVERLAPPED);
  如果 (res)
    {
      errstr = "output pipe for non-cygwin apps";
      跳转 err;
    }

  /* Pipe for cygwin apps (slave to master) */
  __small_sprintf (pipename, "pty%d-to-master", unit);
  res = fhandler_pipe::create (&sec_none, &get_handle (), &to_master,
			       fhandler_pty_common::pipesize, pipename, 0);
  如果 (res)
    {
      errstr = "output pipe";
      跳转 err;
    }

  /* Pipe for non-cygwin apps (master to slave) */
  __small_sprintf (pipename, "pty%d-from-master-nat", unit);
  /* FILE_FLAG_OVERLAPPED is specified here in order to prevent
     PeekNamedPipe() from blocking in transfer_input().
     Accordig to the official document, in order to access the handle
     opened with FILE_FLAG_OVERLAPPED, it is mandatory to pass the
     OVERLAPP structure, but in fact, it seems that the access will
     fallback to the blocking access if it is not specified. */
  res = fhandler_pipe::create (&sec_none, &from_master_nat, &to_slave_nat,
			       fhandler_pty_common::pipesize, pipename,
			       FILE_FLAG_OVERLAPPED);
  如果 (res)
    {
      errstr = "input pipe";
      跳转 err;
    }

  ProtectHandle1 (get_handle (), from_pty);

  __small_sprintf (pipename, "pty%d-echoloop", unit);
  res = fhandler_pipe::create (&sec_none, &echo_r, &echo_w,
			       fhandler_pty_common::pipesize, pipename, 0);
  如果 (res)
    {
      errstr = "echo pipe";
      跳转 err;
    }

  /* Create security attribute.  Default permissions are 0620. */
  sd.malloc (大小 (SECURITY_DESCRIPTOR));
  RtlCreateSecurityDescriptor (sd, SECURITY_DESCRIPTOR_REVISION);
  如果 (!create_object_sd_from_attribute (myself->uid, myself->gid,
					S_IFCHR | S_IRUSR | S_IWUSR | S_IWGRP,
					sd))
    sa.lpSecurityDescriptor = (PSECURITY_DESCRIPTOR) sd;

  /* Carefully check that the input_available_event didn't already exist.
     This is a measure to make sure that the event security descriptor
     isn't occupied by a malicious process.  We must make sure that the
     event's security descriptor is what we expect it to be. */
  如果 (!(input_available_event = t.get_event (errstr = INPUT_AVAILABLE_EVENT,
					     &sa, TRUE))
      || GetLastError () == ERROR_ALREADY_EXISTS)
    跳转 err;
  如果 (!(input_transferred_to_cyg = t.get_event (errstr = INPUT_TRANSFERRED_EVENT,
						&sa, TRUE))
      || GetLastError () == ERROR_ALREADY_EXISTS)
    跳转 err;

  字符 buf[MAX_PATH];
  errstr = shared_name (buf, OUTPUT_MUTEX, unit);
  如果 (!(output_mutex = CreateMutex (&sa, FALSE, buf)))
    跳转 err;

  errstr = shared_name (buf, INPUT_MUTEX, unit);
  如果 (!(input_mutex = CreateMutex (&sa, FALSE, buf)))
    跳转 err;

  errstr = shared_name (buf, PIPE_SW_MUTEX, unit);
  如果 (!(pipe_sw_mutex = CreateMutex (&sa, FALSE, buf)))
    跳转 err;

  errstr = shared_name (buf, ATTACH_MUTEX, unit);
  如果 (!(attach_mutex = CreateMutex (&sa, FALSE, buf)))
    跳转 err;

  /* Create master control pipe which allows the master to duplicate
     the pty pipe handles to processes which deserve it. */
#ifdef __日月系统__
  __small_sprintf (buf, "\\\\.\\pipe\\msys-%S-pty%d-master-ctl",
#else
  __small_sprintf (buf, "\\\\.\\pipe\\cygwin-%S-pty%d-master-ctl",
#endif
		   &cygheap->installation_key, unit);
  master_ctl = CreateNamedPipe (buf, PIPE_ACCESS_DUPLEX
				     | FILE_FLAG_FIRST_PIPE_INSTANCE,
				PIPE_WAIT | PIPE_TYPE_MESSAGE
				| PIPE_READMODE_MESSAGE
				| PIPE_REJECT_REMOTE_CLIENTS,
				1, 4096, 4096, 0, &sec_all_nih);
  如果 (master_ctl == INVALID_HANDLE_VALUE)
    {
      errstr = "pty master control pipe";
      跳转 err;
    }

  thread_param_copied_event = CreateEvent(NULL, FALSE, FALSE, NULL);
  master_thread = 新建 cygthread (::pty_master_thread, 这个, "ptym");
  如果 (!master_thread)
    {
      errstr = "pty master control thread";
      跳转 err;
    }
  WaitForSingleObject (thread_param_copied_event, INFINITE);

  master_fwd_thread = 新建 cygthread (::pty_master_fwd_thread, 这个, "ptymf");
  如果 (!master_fwd_thread)
    {
      errstr = "pty master forwarding thread";
      跳转 err;
    }
  WaitForSingleObject (thread_param_copied_event, INFINITE);
  CloseHandle (thread_param_copied_event);

  t.set_from_master_nat (from_master_nat);
  t.set_from_master (from_master);
  t.set_to_master_nat (to_master_nat);
  t.set_to_master (to_master);
  t.set_to_slave_nat (to_slave_nat);
  t.set_to_slave (get_output_handle ());
  t.winsize.ws_col = 80;
  t.winsize.ws_row = 25;
  t.master_pid = myself->pid;

  dev ().parse (DEV_PTYM_MAJOR, unit);

  t.master_is_running_as_service = is_running_as_service ();

  termios_printf ("this %p, pty%d opened - from_pty <%p,%p>, to_pty %p",
	这个, unit, from_slave_nat, get_handle (),
	get_output_handle ());
  返回 真;

err:
  __seterrno ();
  close_maybe (from_slave_nat);
  close_maybe (to_slave_nat);
  close_maybe (get_handle ());
  close_maybe (get_output_handle ());
  close_maybe (input_available_event);
  close_maybe (input_transferred_to_cyg);
  close_maybe (output_mutex);
  close_maybe (input_mutex);
  close_maybe (from_master_nat);
  close_maybe (to_master_nat);
  close_maybe (to_master);
  close_maybe (echo_r);
  close_maybe (echo_w);
  close_maybe (master_ctl);
  /* The from_master must be closed last so that the same pty is not
     allocated before cleaning up the other corresponding instances. */
  close_maybe (from_master);
  termios_printf ("pty%d open failed - failed to create %s", unit, errstr);
  返回 假;
}

空
fhandler_pty_master::fixup_after_fork (HANDLE parent)
{
  DWORD wpid = GetCurrentProcessId ();
  fhandler_pty_master *arch = (fhandler_pty_master *) archetype;
  如果 (arch->dwProcessId != wpid)
    {
      tty& t = *get_ttyp ();
      如果 (myself->pid == t.master_pid)
	{
	  t.set_from_master_nat (arch->from_master_nat);
	  t.set_from_master (arch->from_master);
	  t.set_to_master_nat (arch->to_master_nat);
	  t.set_to_master (arch->to_master);
	}
      arch->dwProcessId = wpid;
    }
  from_master_nat = arch->from_master_nat;
  from_master = arch->from_master;
  to_master_nat = arch->to_master_nat;
  to_master = arch->to_master;
#if 0 /* Not sure if this is necessary. */
  from_slave_nat = arch->from_slave_nat;
  to_slave_nat = arch->to_slave_nat;
#endif
  h_pcon_in_dupped = NULL;
  nat_pipe_owner_pid_dupped = 0;
  report_tty_counts (这个, "inherited master", "");
}

空
fhandler_pty_master::fixup_after_exec ()
{
  如果 (!close_on_exec ())
    fixup_after_fork (spawn_info->parent);
  否则
    from_master_nat = from_master = to_master_nat = to_master =
      from_slave_nat = to_slave_nat = NULL;
}

BOOL
fhandler_pty_common::process_opost_output (HANDLE h, 常量 空 *ptr,
					   ssize_t& len, 布尔类型 is_echo,
					   tty *ttyp, 布尔类型 is_nonblocking)
{
  ssize_t towrite = len;
  BOOL res = TRUE;
  如果 (ttyp->ti.c_lflag & FLUSHO)
    返回 res; /* Discard write data */
  当 (towrite)
    {
      ssize_t space = towrite;
      如果 (!is_echo)
	{
	  IO_STATUS_BLOCK iosb = {{0}, 0};
	  FILE_PIPE_LOCAL_INFORMATION fpli = {0};
	  NTSTATUS status;

	  status = NtQueryInformationFile (h, &iosb, &fpli, 大小 (fpli),
					   FilePipeLocalInformation);
	  如果 (!NT_SUCCESS (status))
	    {
	      如果 (towrite < len)
		中断;
	      len = -1;
	      返回 FALSE;
	    }
	  如果 (ttyp->output_stopped && is_nonblocking)
	    {
	      如果 (towrite < len)
		中断;
	      否则
		{
		  set_errno (EAGAIN);
		  len = -1;
		  返回 TRUE;
		}
	    }
	  如果 (ttyp->output_stopped || fpli.WriteQuotaAvailable == 0)
	    {
	      cygwait (1);
	      继续;
	    }
	  space = fpli.WriteQuotaAvailable;
	}

      如果 (!(ttyp->ti.c_oflag & OPOST))	// raw output mode
	{
	  DWORD n = MIN (OUT_BUFFER_SIZE, towrite);
	  n = MIN (n, space);
	  res = WriteFile (h, ptr, n, &n, NULL);
	  如果 (!res)
	    中断;
	  ptr = (字符 *) ptr + n;
	  towrite -= n;
	}
      否则					// post-process output
	{
	  字符 outbuf[OUT_BUFFER_SIZE + 1];
	  字符 *buf = (字符 *)ptr;
	  DWORD n = 0;
	  ssize_t rc = 0;
	  当 (n < OUT_BUFFER_SIZE && n < space && rc < towrite)
	    {
	      开关 (buf[rc])
		{
		情况 '\r':
		  如果 ((ttyp->ti.c_oflag & ONOCR)
		      && ttyp->column == 0)
		    {
		      rc++;
		      继续;
		    }
		  如果 (ttyp->ti.c_oflag & OCRNL)
		    {
		      outbuf[n++] = '\n';
		      rc++;
		    }
		  否则
		    {
		      outbuf[n++] = buf[rc++];
		      ttyp->column = 0;
		    }
		  中断;
		情况 '\n':
		  如果 (ttyp->ti.c_oflag & ONLCR)
		    {
		      outbuf[n++] = '\r';
		      ttyp->column = 0;
		    }
		  如果 (ttyp->ti.c_oflag & ONLRET)
		    ttyp->column = 0;
		  outbuf[n++] = buf[rc++];
		  中断;
		默认:
		  outbuf[n++] = buf[rc++];
		  ttyp->column++;
		  中断;
		}
	    }
	  res = WriteFile (h, outbuf, n, &n, NULL);
	  如果 (!res)
	    中断;
	  ptr = (字符 *) ptr + rc;
	  towrite -= rc;
	}
    }
  len -= towrite;
  返回 res;
}

  /* Pseudo console supprot is realized using a tricky technic.
     PTY need the pseudo console handles, however, they cannot
     be retrieved by normal procedure. Therefore, run a helper
     process in a pseudo console and get them from the helper.
     Slave process will attach to the pseudo console in the
     helper process using AttachConsole(). */
布尔类型
fhandler_pty_slave::setup_pseudoconsole ()
{
  /* If the legacy console mode is enabled, pseudo console seems
     not to work as expected. To determine console mode, registry
     key ForceV2 in HKEY_CURRENT_USER\Console is checked. */
  reg_key reg (HKEY_CURRENT_USER, KEY_READ, L"Console", NULL);
  如果 (reg.error ())
    返回 假;
  如果 (reg.get_dword (L"ForceV2", 1) == 0)
    {
      termios_printf ("Pseudo console is disabled "
		      "because the legacy console mode is enabled.");
      返回 假;
    }

  /* Set switch_to_nat_pipe regardless whether stdin is the pty or not
     so that the non-cygwin app can work when it opens CONIN$. */
  布尔类型 switch_to_nat_pipe_orig = get_ttyp ()->switch_to_nat_pipe;
  get_ttyp ()->switch_to_nat_pipe = 真;

  HANDLE hpConIn, hpConOut;
  如果 (get_ttyp ()->pcon_activated)
    { /* The pseudo console is already activated. */
      如果 (GetStdHandle (STD_INPUT_HANDLE) == get_handle ())
	{ /* Send CSI6n just for requesting transfer input. */
	  DWORD n;
	  WaitForSingleObject (input_mutex, mutex_timeout);
	  get_ttyp ()->req_xfer_input = 真; /* indicates that this "ESC[6n"
						 is just for transfer input */
	  get_ttyp ()->pcon_start = 真;
	  get_ttyp ()->pcon_start_pid = myself->pid;
	  WriteFile (get_output_handle (), "\033[6n", 4, &n, NULL);
	  ReleaseMutex (input_mutex);
	  当 (get_ttyp ()->pcon_start_pid)
	    /* wait for completion of transfer_input() in master::write(). */
	    Sleep (1);
	}
      /* Attach to the pseudo console which already exits. */
      HANDLE pcon_owner = OpenProcess (PROCESS_DUP_HANDLE, FALSE,
				       get_ttyp ()->nat_pipe_owner_pid);
      如果 (pcon_owner == NULL)
	返回 假;
      DuplicateHandle (pcon_owner, get_ttyp ()->h_pcon_in,
		       GetCurrentProcess (), &hpConIn,
		       0, TRUE, DUPLICATE_SAME_ACCESS);
      DuplicateHandle (pcon_owner, get_ttyp ()->h_pcon_out,
		       GetCurrentProcess (), &hpConOut,
		       0, TRUE, DUPLICATE_SAME_ACCESS);
      CloseHandle (pcon_owner);
      acquire_attach_mutex (mutex_timeout);
      FreeConsole ();
      AttachConsole (get_ttyp ()->nat_pipe_owner_pid);
      init_console_handler (假);
      release_attach_mutex ();
      跳转 skip_create;
    }

  STARTUPINFOEXW si;
  PROCESS_INFORMATION pi;
  HANDLE hello, goodbye;
  HANDLE hr, hw;
  HPCON hpcon;

  做
    { /* Create new pseudo console */
      COORD size = {
	(SHORT) get_ttyp ()->winsize.ws_col,
	(SHORT) get_ttyp ()->winsize.ws_row
      };
      常量 DWORD inherit_cursor = 1;
      hpcon = NULL;
      SetLastError (ERROR_SUCCESS);
      HRESULT res = CreatePseudoConsole (size, get_handle_nat (),
					 get_output_handle_nat (),
					 inherit_cursor, &hpcon);
      如果 (res != S_OK || GetLastError () == ERROR_PROC_NOT_FOUND)
	{
	  如果 (res != S_OK)
	    system_printf ("CreatePseudoConsole() failed. %08x %08x\n",
			   GetLastError (), res);
	  跳转 fallback;
	}

      SIZE_T bytesRequired;
      InitializeProcThreadAttributeList (NULL, 2, 0, &bytesRequired);
      ZeroMemory (&si, 大小 (si));
      si.StartupInfo.cb = 大小 (STARTUPINFOEXW);
      si.lpAttributeList = (PPROC_THREAD_ATTRIBUTE_LIST)
	HeapAlloc (GetProcessHeap (), 0, bytesRequired);
      如果 (si.lpAttributeList == NULL)
	跳转 cleanup_pseudo_console;
      如果 (!InitializeProcThreadAttributeList (si.lpAttributeList,
					      2, 0, &bytesRequired))
	跳转 cleanup_heap;
      如果 (!UpdateProcThreadAttribute (si.lpAttributeList,
				      0,
				      PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE,
				      hpcon, 大小 (hpcon), NULL, NULL))

	跳转 cleanup_proc_thread_attr;

      hello = CreateEvent (&sec_none, 真, 假, NULL);
      goodbye = CreateEvent (&sec_none, 真, 假, NULL);
      CreatePipe (&hr, &hw, &sec_none, 0);

      HANDLE handles_to_inherit[] = {hello, goodbye, hw};
      如果 (!UpdateProcThreadAttribute (si.lpAttributeList,
				      0,
				      PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
				      handles_to_inherit,
				      大小 (handles_to_inherit),
				      NULL, NULL))
	跳转 cleanup_event_and_pipes;

      /* Execute helper process */
      WCHAR cmd[MAX_PATH];
      path_conv helper ("/bin/cygwin-console-helper.exe");
      size_t len = helper.get_wide_win32_path_len ();
      helper.get_wide_win32_path (cmd);
      __small_swprintf (cmd + len, L" %p %p %p", hello, goodbye, hw);
      si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
      si.StartupInfo.hStdInput = NULL;
      si.StartupInfo.hStdOutput = NULL;
      si.StartupInfo.hStdError = NULL;

      get_ttyp ()->pcon_handle_ready_event =
	CreateEvent (&sec_none_nih, TRUE, FALSE, NULL);
      get_ttyp ()->pcon_activated = 真;
      get_ttyp ()->pcon_start = 真;
      get_ttyp ()->pcon_start_pid = myself->pid;
      如果 (!CreateProcessW (NULL, cmd, &sec_none, &sec_none,
			   TRUE, EXTENDED_STARTUPINFO_PRESENT,
			   NULL, NULL, &si.StartupInfo, &pi))
	跳转 cleanup_event_and_pipes;

      循环 (;;)
	{
	  DWORD wait_result = WaitForSingleObject (hello, 500);
	  如果 (wait_result == WAIT_OBJECT_0)
	    中断;
	  如果 (wait_result != WAIT_TIMEOUT)
	    跳转 cleanup_helper_with_hello;
	  DWORD exit_code;
	  如果 (!GetExitCodeProcess (pi.hProcess, &exit_code))
	    跳转 cleanup_helper_with_hello;
	  如果 (exit_code == STILL_ACTIVE)
	    继续;
	  如果 (exit_code != 0 ||
	      WaitForSingleObject (hello, 500) != WAIT_OBJECT_0)
	    跳转 cleanup_helper_with_hello;
	  中断;
	}
      CloseHandle (hello);
      CloseHandle (pi.hThread);

      /* Duplicate pseudo console handles */
      DWORD rlen;
      字符 buf[64];
      如果 (!ReadFile (hr, buf, 大小 (buf), &rlen, NULL))
	跳转 cleanup_helper_process;
      buf[rlen] = '\0';
      sscanf (buf, "StdHandles=%p,%p", &hpConIn, &hpConOut);
      如果 (!DuplicateHandle (pi.hProcess, hpConIn,
			    GetCurrentProcess (), &hpConIn, 0,
			    TRUE, DUPLICATE_SAME_ACCESS))
	跳转 cleanup_helper_process;
      如果 (!DuplicateHandle (pi.hProcess, hpConOut,
			    GetCurrentProcess (), &hpConOut, 0,
			    TRUE, DUPLICATE_SAME_ACCESS))
	跳转 cleanup_pcon_in;

      CloseHandle (hr);
      CloseHandle (hw);
      DeleteProcThreadAttributeList (si.lpAttributeList);
      HeapFree (GetProcessHeap (), 0, si.lpAttributeList);

      /* Attach to pseudo console */
      acquire_attach_mutex (mutex_timeout);
      FreeConsole ();
      AttachConsole (pi.dwProcessId);
      init_console_handler (假);
      release_attach_mutex ();

      /* Terminate helper process */
      SetEvent (goodbye);
      WaitForSingleObject (pi.hProcess, INFINITE);
      CloseHandle (goodbye);
      CloseHandle (pi.hProcess);
    }
  当 (假);

skip_create:
  /* Fixup handles in all PTY-slave instances */
  replace_nat_handles (hpConIn, hpConOut);

  如果 (!process_alive (get_ttyp ()->nat_pipe_owner_pid))
    get_ttyp ()->nat_pipe_owner_pid =
      myself->exec_dwProcessId ? : myself->dwProcessId;

  如果 (hpcon && nat_pipe_owner_self (get_ttyp ()->nat_pipe_owner_pid))
    {
      HPCON_INTERNAL *hp = (HPCON_INTERNAL *) hpcon;
      get_ttyp ()->h_pcon_write_pipe = hp->hWritePipe;
      get_ttyp ()->h_pcon_condrv_reference = hp->hConDrvReference;
      get_ttyp ()->h_pcon_conhost_process = hp->hConHostProcess;
      DuplicateHandle (GetCurrentProcess (), hpConIn,
		       GetCurrentProcess (), &get_ttyp ()->h_pcon_in,
		       0, TRUE, DUPLICATE_SAME_ACCESS);
      DuplicateHandle (GetCurrentProcess (), hpConOut,
		       GetCurrentProcess (), &get_ttyp ()->h_pcon_out,
		       0, TRUE, DUPLICATE_SAME_ACCESS);
      /* Discard the pseudo console handler container here.
	 Reconstruct it temporary when it is needed. */
      HeapFree (GetProcessHeap (), 0, hp);
      SetEvent (get_ttyp ()->pcon_handle_ready_event);
    }

  acquire_attach_mutex (mutex_timeout);
  如果 (get_ttyp ()->previous_code_page)
    SetConsoleCP (get_ttyp ()->previous_code_page);
  如果 (get_ttyp ()->previous_output_code_page)
    SetConsoleOutputCP (get_ttyp ()->previous_output_code_page);

  如果 (get_ttyp ()->getpgid () == myself->pgid)
    {
      termios &t = get_ttyp ()->ti;
      DWORD mode;
      /* Set input mode */
      GetConsoleMode (hpConIn, &mode);
      mode &= ~(ENABLE_ECHO_INPUT | ENABLE_LINE_INPUT | ENABLE_PROCESSED_INPUT);
      如果 (t.c_lflag & ECHO)
	mode |= ENABLE_ECHO_INPUT;
      如果 (t.c_lflag & ICANON)
	mode |= ENABLE_LINE_INPUT;
      如果 (mode & ENABLE_ECHO_INPUT && !(mode & ENABLE_LINE_INPUT))
	/* This is illegal, so turn off the echo here, and fake it
	   when we read the characters */
	mode &= ~ENABLE_ECHO_INPUT;
      如果 (t.c_lflag & ISIG)
	mode |= ENABLE_PROCESSED_INPUT;
      SetConsoleMode (hpConIn, mode);
      /* Set output mode */
      GetConsoleMode (hpConOut, &mode);
      mode &= ~DISABLE_NEWLINE_AUTO_RETURN;
      如果 (!(t.c_oflag & OPOST) || !(t.c_oflag & ONLCR))
	mode |= DISABLE_NEWLINE_AUTO_RETURN;
      SetConsoleMode (hpConOut, mode);
    }
  release_attach_mutex ();

  返回 真;

cleanup_helper_with_hello:
  CloseHandle (hello);
  CloseHandle (pi.hThread);
  跳转 cleanup_helper_process;
cleanup_pcon_in:
  CloseHandle (hpConIn);
cleanup_helper_process:
  SetEvent (goodbye);
  WaitForSingleObject (pi.hProcess, INFINITE);
  CloseHandle (pi.hProcess);
  跳转 skip_close_hello;
cleanup_event_and_pipes:
  CloseHandle (hello);
skip_close_hello:
  get_ttyp ()->pcon_start = 假;
  get_ttyp ()->pcon_start_pid = 0;
  get_ttyp ()->pcon_activated = 假;
  CloseHandle (goodbye);
  CloseHandle (hr);
  CloseHandle (hw);
cleanup_proc_thread_attr:
  DeleteProcThreadAttributeList (si.lpAttributeList);
cleanup_heap:
  HeapFree (GetProcessHeap (), 0, si.lpAttributeList);
cleanup_pseudo_console:
  如果 (hpcon)
    {
      HPCON_INTERNAL *hp = (HPCON_INTERNAL *) hpcon;
      HANDLE tmp = hp->hConHostProcess;
      ClosePseudoConsole (hpcon);
      CloseHandle (tmp);
    }
fallback:
  get_ttyp ()->switch_to_nat_pipe = switch_to_nat_pipe_orig;
  返回 假;
}

/* Find a process to which the ownership of nat pipe should be handed over */
DWORD
fhandler_pty_slave::get_winpid_to_hand_over (tty *ttyp,
					     DWORD force_switch_to)
{
  DWORD switch_to = 0;
  如果 (force_switch_to)
    {
      switch_to = force_switch_to;
      ttyp->setpgid (force_switch_to + MAX_PID);
    }
  否则 如果 (nat_pipe_owner_self (ttyp->nat_pipe_owner_pid))
    {
      /* Search another native process which attaches to the same console */
      DWORD current_pid = myself->exec_dwProcessId ?: myself->dwProcessId;
      如果 (ttyp->nat_pipe_owner_pid == GetCurrentProcessId ())
	current_pid = GetCurrentProcessId ();
      acquire_attach_mutex (mutex_timeout);
      switch_to = get_console_process_id (current_pid,
					  假, 真, 真, 真);
      如果 (!switch_to)
	switch_to = get_console_process_id (current_pid,
					    假, 真, 假, 真);
      如果 (!switch_to && ttyp->pcon_activated)
	switch_to = get_console_process_id (current_pid,
					    假, 假, 假, 假);
      release_attach_mutex ();
    }
  返回 switch_to;
}

空
fhandler_pty_slave::hand_over_only (tty *ttyp, DWORD force_switch_to)
{
  如果 (nat_pipe_owner_self (ttyp->nat_pipe_owner_pid))
    {
      DWORD switch_to = get_winpid_to_hand_over (ttyp, force_switch_to);
      如果 (switch_to)
	/* The process switch_to takes over the ownership of the nat pipe. */
	ttyp->nat_pipe_owner_pid = switch_to;
      否则
	{
	  /* Abandon the ownership of the nat pipe */
	  ttyp->nat_pipe_owner_pid = 0;
	  ttyp->switch_to_nat_pipe = 假;
	}
    }
}

/* The function close_pseudoconsole() should be static so that it can
   be called even after the fhandler_pty_slave instance is deleted. */
空
fhandler_pty_slave::close_pseudoconsole (tty *ttyp, DWORD force_switch_to)
{
  acquire_attach_mutex (mutex_timeout);
  ttyp->previous_code_page = GetConsoleCP ();
  ttyp->previous_output_code_page = GetConsoleOutputCP ();
  release_attach_mutex ();
  如果 (nat_pipe_owner_self (ttyp->nat_pipe_owner_pid))
    { /* I am owner of the nat pipe. */
      DWORD switch_to = get_winpid_to_hand_over (ttyp, force_switch_to);
      如果 (switch_to)
	{
	  /* Change pseudo console owner to another process (switch_to). */
	  HANDLE new_owner =
	    OpenProcess (PROCESS_DUP_HANDLE, FALSE, switch_to);
	  HANDLE new_write_pipe = NULL;
	  HANDLE new_condrv_reference = NULL;
	  HANDLE new_conhost_process = NULL;
	  HANDLE new_pcon_in = NULL, new_pcon_out = NULL;
	  DuplicateHandle (GetCurrentProcess (),
			   ttyp->h_pcon_write_pipe,
			   new_owner, &new_write_pipe,
			   0, FALSE, DUPLICATE_SAME_ACCESS);
	  DuplicateHandle (GetCurrentProcess (),
			   ttyp->h_pcon_condrv_reference,
			   new_owner, &new_condrv_reference,
			   0, FALSE, DUPLICATE_SAME_ACCESS);
	  DuplicateHandle (GetCurrentProcess (),
			   ttyp->h_pcon_conhost_process,
			   new_owner, &new_conhost_process,
			   0, FALSE, DUPLICATE_SAME_ACCESS);
	  DuplicateHandle (GetCurrentProcess (), ttyp->h_pcon_in,
			   new_owner, &new_pcon_in,
			   0, TRUE, DUPLICATE_SAME_ACCESS);
	  DuplicateHandle (GetCurrentProcess (), ttyp->h_pcon_out,
			   new_owner, &new_pcon_out,
			   0, TRUE, DUPLICATE_SAME_ACCESS);
	  CloseHandle (new_owner);
	  CloseHandle (ttyp->h_pcon_write_pipe);
	  CloseHandle (ttyp->h_pcon_condrv_reference);
	  CloseHandle (ttyp->h_pcon_conhost_process);
	  CloseHandle (ttyp->h_pcon_in);
	  CloseHandle (ttyp->h_pcon_out);
	  ttyp->nat_pipe_owner_pid = switch_to;
	  ttyp->h_pcon_write_pipe = new_write_pipe;
	  ttyp->h_pcon_condrv_reference = new_condrv_reference;
	  ttyp->h_pcon_conhost_process = new_conhost_process;
	  ttyp->h_pcon_in = new_pcon_in;
	  ttyp->h_pcon_out = new_pcon_out;
	  acquire_attach_mutex (mutex_timeout);
	  FreeConsole ();
	  pinfo p (myself->ppid);
	  如果 (!p || !AttachConsole (p->dwProcessId))
	    AttachConsole (ATTACH_PARENT_PROCESS);
	  init_console_handler (假);
	  release_attach_mutex ();
	}
      否则
	{ /* Close pseudo console and abandon the ownership of the nat pipe. */
	  acquire_attach_mutex (mutex_timeout);
	  FreeConsole ();
	  pinfo p (myself->ppid);
	  如果 (!p || !AttachConsole (p->dwProcessId))
	    AttachConsole (ATTACH_PARENT_PROCESS);
	  init_console_handler (假);
	  release_attach_mutex ();
	  /* Reconstruct pseudo console handler container here for close */
	  HPCON_INTERNAL *hp =
	    (HPCON_INTERNAL *) HeapAlloc (GetProcessHeap (), 0,
					  大小 (HPCON_INTERNAL));
	  hp->hWritePipe = ttyp->h_pcon_write_pipe;
	  hp->hConDrvReference = ttyp->h_pcon_condrv_reference;
	  hp->hConHostProcess = ttyp->h_pcon_conhost_process;
	  /* HeapFree() will be called in ClosePseudoConsole() */
	  ClosePseudoConsole ((HPCON) hp);
	  CloseHandle (ttyp->h_pcon_conhost_process);
	  ttyp->pcon_activated = 假;
	  ttyp->switch_to_nat_pipe = 假;
	  ttyp->nat_pipe_owner_pid = 0;
	  ttyp->pcon_start = 假;
	  ttyp->pcon_start_pid = 0;
	}
      如果 (ttyp->pcon_handle_ready_event)
	{
	  CloseHandle (ttyp->pcon_handle_ready_event);
	  ttyp->pcon_handle_ready_event = NULL;
	}
    }
  否则
    { /* Just detach from the pseudo console if I am not owner. */
      acquire_attach_mutex (mutex_timeout);
      FreeConsole ();
      pinfo p (myself->ppid);
      如果 (!p || !AttachConsole (p->dwProcessId))
	AttachConsole (ATTACH_PARENT_PROCESS);
      init_console_handler (假);
      release_attach_mutex ();
    }
}

静态 布尔类型
含ANSI转义序列 (常量 WCHAR *env)
{
  /* Retrieve TERM name */
  常量 字符 *term = NULL;
  字符 term_str[260];
  如果 (env)
    {
    循环 (常量 WCHAR *p = env; *p != L'\0'; p += wcslen (p) + 1)
      如果 (swscanf (p, L"TERM=%236s", term_str) == 1)
	{
	  term = term_str;
	  中断;
	}
    }
  否则
    term = getenv ("TERM");

  如果 (!term)
    返回 假;

  /* If cursor_home is not "\033[H", terminal is not supposed to
     support ANSI escape sequences. */
  字符 tinfo[260];
  __small_sprintf (tinfo, "/usr/share/terminfo/%02x/%s", term[0], term);
  path_conv path (tinfo);
  WCHAR wtinfo[260];
  path.get_wide_win32_path (wtinfo);
  HANDLE h;
  h = CreateFileW (wtinfo, GENERIC_READ, FILE_SHARE_READ,
		   NULL, OPEN_EXISTING, 0, NULL);
  如果 (h == NULL)
    返回 假;
  字符 terminfo[4096];
  DWORD n;
  ReadFile (h, terminfo, 大小 (terminfo), &n, 0);
  CloseHandle (h);

  整数 num_size = 2;
  如果 (*(int16_t *)terminfo == 01036 /* MAGIC2 */)
    num_size = 4;
  常量 整数 name_pos = 12; /* Position of terminal name */
  常量 整数 name_size = *(int16_t *) (terminfo + 2);
  常量 整数 bool_count = *(int16_t *) (terminfo + 4);
  常量 整数 num_count = *(int16_t *) (terminfo + 6);
  常量 整数 str_count = *(int16_t *) (terminfo + 8);
  常量 整数 str_size = *(int16_t *) (terminfo + 10);
  常量 整数 cursor_home = 12; /* cursor_home entry index */
  如果 (cursor_home >= str_count)
    返回 假;
  整数 str_idx_pos = name_pos + name_size + bool_count + num_size * num_count;
  如果 (str_idx_pos & 1)
    str_idx_pos ++;
  常量 int16_t *str_idx = (int16_t *) (terminfo + str_idx_pos);
  常量 字符 *str_table = (常量 字符 *) (str_idx + str_count);
  如果 (str_idx + cursor_home >= (int16_t *) (terminfo + n))
    返回 假;
  如果 (str_idx[cursor_home] == -1)
    返回 假;
  常量 字符 *cursor_home_str = str_table + str_idx[cursor_home];
  如果 (cursor_home_str >= str_table + str_size)
    返回 假;
  如果 (cursor_home_str >= terminfo + n)
    返回 假;
  如果 (strcmp (cursor_home_str, "\033[H") != 0)
    返回 假;
  返回 真;
}

布尔类型
fhandler_pty_slave::term_has_pcon_cap (常量 WCHAR *env)
{
  如果 (get_ttyp ()->pcon_cap_checked)
    返回 get_ttyp ()->has_csi6n;

  DWORD n;
  字符 buf[1024];
  字符 *p;
  整数 len;
  整数 wait_cnt = 0;

  /* Check if terminal has ANSI escape sequence. */
  如果 (!含ANSI转义序列 (env))
    跳转 maybe_dumb;

  /* Check if terminal has CSI6n */
  WaitForSingleObject (input_mutex, mutex_timeout);
  /* Set pcon_activated and pcon_start so that the response
     will sent to io_handle_nat rather than io_handle. */
  get_ttyp ()->pcon_activated = 真;
  /* pcon_start will be cleared in master write() when CSI6n is responded. */
  get_ttyp ()->pcon_start = 真;
  WriteFile (get_output_handle (), "\033[6n", 4, &n, NULL);
  ReleaseMutex (input_mutex);
  p = buf;
  len = 大小 (buf) - 1;
  做
    {
      如果 (::bytes_available (n, get_handle_nat ()) && n)
	{
	  ReadFile (get_handle_nat (), p, len, &n, NULL);
	  p += n;
	  len -= n;
	  *p = '\0';
	  字符 *p1 = strrchr (buf, '\033');
	  整数 x, y;
	  字符 c;
	  如果 (p1 == NULL || sscanf (p1, "\033[%d;%d%c", &y, &x, &c) != 3
	      || c != 'R')
	    继续;
	  wait_cnt = 0;
	  中断;
	}
      否则 如果 (++wait_cnt > 100) /* Timeout */
	跳转 not_has_csi6n;
      否则
	Sleep (1);
    }
  当 (len);
  get_ttyp ()->pcon_activated = 假;
  get_ttyp ()->nat_pipe_owner_pid = 0;
  如果 (len == 0)
    跳转 not_has_csi6n;

  get_ttyp ()->has_csi6n = 真;
  get_ttyp ()->pcon_cap_checked = 真;

  返回 真;

not_has_csi6n:
  WaitForSingleObject (input_mutex, mutex_timeout);
  /* If CSI6n is not responded, pcon_start is not cleared
     in master write(). Therefore, clear it here manually. */
  get_ttyp ()->pcon_start = 假;
  get_ttyp ()->pcon_activated = 假;
  ReleaseMutex (input_mutex);
maybe_dumb:
  get_ttyp ()->pcon_cap_checked = 真;
  返回 假;
}

空
fhandler_pty_slave::create_invisible_console ()
{
  如果 (get_ttyp ()->need_invisible_console)
    {
      /* Detach from console device and create new invisible console. */
      acquire_attach_mutex (mutex_timeout);
      FreeConsole();
      fhandler_console::need_invisible (真);
      init_console_handler (假);
      release_attach_mutex ();
      get_ttyp ()->need_invisible_console = 假;
      get_ttyp ()->invisible_console_pid = myself->pid;
    }
  如果 (get_ttyp ()->invisible_console_pid
      && !pinfo (get_ttyp ()->invisible_console_pid))
    /* If primary slave process does not exist anymore,
       this process becomes the primary. */
    get_ttyp ()->invisible_console_pid = myself->pid;
}

空
fhandler_pty_master::get_master_thread_param (master_thread_param_t *p)
{
  p->from_master_nat = from_master_nat;
  p->from_master = from_master;
  p->to_master_nat = to_master_nat;
  p->to_master = to_master;
  p->to_slave_nat = to_slave_nat;
  p->to_slave = get_output_handle ();
  p->master_ctl = master_ctl;
  p->input_available_event = input_available_event;
  p->master = 这个;
  SetEvent (thread_param_copied_event);
}

空
fhandler_pty_master::get_master_fwd_thread_param (master_fwd_thread_param_t *p)
{
  p->to_master = to_master;
  p->from_slave_nat = from_slave_nat;
  p->output_mutex = output_mutex;
  p->ttyp = get_ttyp ();
  p->input_transferred_to_cyg = input_transferred_to_cyg;
  p->master = 这个;
  SetEvent (thread_param_copied_event);
}

#define ALT_PRESSED (LEFT_ALT_PRESSED | RIGHT_ALT_PRESSED)
#define CTRL_PRESSED (LEFT_CTRL_PRESSED | RIGHT_CTRL_PRESSED)
空
fhandler_pty_slave::transfer_input (tty::xfer_dir dir, HANDLE from, tty *ttyp,
				    HANDLE input_available_event,
				    HANDLE input_transferred_to_cyg)
{
  如果 (dir == tty::to_nat)
    {
      字符 name[MAX_PATH];
      shared_name (name, TTY_SLAVE_READING, ttyp->get_minor ());
      HANDLE masked = OpenEvent (READ_CONTROL, FALSE, name);
      CloseHandle (masked);
      如果 (masked)
	/* Cygwin process is reading cyg-pipe.
	   Do not transfer input to nat-pipe. */
	返回;
    }

  HANDLE to;
  如果 (dir == tty::to_nat)
    to = ttyp->to_slave_nat ();
  否则
    to = ttyp->to_slave ();

  pinfo p (ttyp->master_pid);
  如果 (p)
    to = 从进程取句柄 (p->dwProcessId, to, 真);
  如果 (to == NULL)
    {
      字符 pipe[MAX_PATH];
      __small_sprintf (pipe,
#ifdef __日月系统__
		       "\\\\.\\pipe\\msys-%S-pty%d-master-ctl",
#else
		       "\\\\.\\pipe\\cygwin-%S-pty%d-master-ctl",
#endif
		       &cygheap->installation_key, ttyp->get_minor ());
      pipe_request req = { GET_HANDLES, GetCurrentProcessId () };
      pipe_reply repl;
      DWORD len;
      如果 (!CallNamedPipe (pipe, &req, 大小 req,
			  &repl, 大小 repl, &len, 500))
	返回; /* What can we do? */
      CloseHandle (repl.from_master_nat); /* not used. */
      CloseHandle (repl.from_master); /* not used. */
      CloseHandle (repl.to_master_nat); /* not used. */
      CloseHandle (repl.to_master); /* not used. */
      如果 (dir == tty::to_nat)
	{
	  CloseHandle (repl.to_slave); /* not used. */
	  to = repl.to_slave_nat;
	}
      否则
	{
	  CloseHandle (repl.to_slave_nat); /* not used. */
	  to = repl.to_slave;
	}
    }

  UINT cp_from = 0, cp_to = 0;

  HANDLE h_pcon_in = NULL;
  DWORD con_mode = 0;
  如果 (ttyp->pcon_activated && dir == tty::to_nat)
    {
      /* Escape sequences such as the cursor position report ("CSI m;n R")
	 are undesirably converted into an Fn3 key by pseudo console.
	 To privent this unintended conversion, temporarily enable
	 ENABLE_VIRTUAL_TERMINAL_INPUT flag. */
      h_pcon_in =
	从进程取句柄 (ttyp->nat_pipe_owner_pid, ttyp->h_pcon_in);
      如果 (h_pcon_in)
	{
	  DWORD target_pid = ttyp->nat_pipe_owner_pid;
	  DWORD resume_pid = attach_console_temporarily (target_pid);
	  GetConsoleMode (h_pcon_in, &con_mode);
	  SetConsoleMode (h_pcon_in, con_mode | ENABLE_VIRTUAL_TERMINAL_INPUT);
	  resume_from_temporarily_attach (resume_pid);
	}
    }

  如果 (dir == tty::to_nat)
    {
      cp_from = ttyp->term_code_page;
      如果 (ttyp->pcon_activated)
	cp_to = CP_UTF8;
      否则
	cp_to = GetConsoleCP ();
    }
  否则
    {
      cp_from = GetConsoleCP ();
      cp_to = ttyp->term_code_page;
    }

  tmp_pathbuf tp;
  字符 *buf = tp.c_get ();

  布尔类型 transfered = 假;

  如果 (dir == tty::to_cyg && ttyp->pcon_activated)
    { /* from handle is console handle */
      /* Reaches here for nat->cyg case with pcon activated. */
      INPUT_RECORD r[INREC_SIZE];
      DWORD n;
      当 (PeekConsoleInputA (from, r, INREC_SIZE, &n) && n)
	{
	  ReadConsoleInputA (from, r, n, &n);
	  如果 (ttyp->discard_input)
	    继续;
	  整数 len = 0;
	  字符 *ptr = buf;
	  循环 (DWORD i = 0; i < n; i++)
	    如果 (r[i].EventType == KEY_EVENT && r[i].Event.KeyEvent.bKeyDown)
	      {
		DWORD ctrl_key_state = r[i].Event.KeyEvent.dwControlKeyState;
		如果 (r[i].Event.KeyEvent.uChar.AsciiChar == '\010' /* Ctrl-H */
		    && !(ctrl_key_state & ALT_PRESSED))
		  /* Workaround for pseudo console in Windows 11 */
		  r[i].Event.KeyEvent.uChar.AsciiChar = '\177'; /* Backspace */
		如果 (r[i].Event.KeyEvent.uChar.AsciiChar)
		  {
		    如果 ((ctrl_key_state & ALT_PRESSED)
			&& r[i].Event.KeyEvent.uChar.AsciiChar <= 0x7f)
		      buf[len++] = '\033'; /* Meta */
		    buf[len++] = r[i].Event.KeyEvent.uChar.AsciiChar;
		  }
		/* Allow Ctrl-Space to emit ^@ */
		否则 如果 (r[i].Event.KeyEvent.wVirtualKeyCode == '2'
			 && (ctrl_key_state & CTRL_PRESSED)
			 && !(ctrl_key_state & ALT_PRESSED))
		  buf[len++] = '\0';
		否则
		  { /* arrow/function keys */
		    /* FIXME: The current code generates cygwin terminal
		       sequence rather than xterm sequence. */
		    字符 tmp[16];
		    常量 字符 *add =
		      fhandler_console::get_nonascii_key (r[i], tmp);
		    如果 (add)
		      {
			strcpy (buf + len, add);
			len += strlen (add);
		      }
		  }
	      }
	  如果 (cp_to != cp_from)
	    {
	      静态 mbstate_t mbp;
	      字符 *mbbuf = tp.c_get ();
	      size_t nlen = NT_MAX_PATH;
	      转换多字节字符串 (cp_to, mbbuf, &nlen, cp_from, buf, len, &mbp);
	      ptr = mbbuf;
	      len = nlen;
	    }
	  如果 (len && WriteFile (to, ptr, len, &n, NULL) && n)
	    transfered = 真;;
	}
    }
  否则
    { /* Reaches here when both cyg->nat and nat->cyg cases with
	 pcon not activated or cyg->nat case with pcon activated. */
      DWORD bytes_in_pipe;
      当 (::bytes_available (bytes_in_pipe, from) && bytes_in_pipe)
	{
	  DWORD n = MIN (bytes_in_pipe, NT_MAX_PATH);
	  ReadFile (from, buf, n, &n, NULL);
	  如果 (ttyp->discard_input)
	    继续;
	  字符 *ptr = buf;
	  如果 (dir == tty::to_nat)
	    {
	      字符 *p = buf;
	      如果 (ttyp->pcon_activated)
		当 ((p = (字符 *) memchr (p, '\n', n - (p - buf))))
		  *p = '\r';
	      否则
		当 ((p = (字符 *) memchr (p, '\r', n - (p - buf))))
		  *p = '\n';
	    }
	  如果 (cp_to != cp_from)
	    {
	      静态 mbstate_t mbp;
	      字符 *mbbuf = tp.c_get ();
	      size_t nlen = NT_MAX_PATH;
	      转换多字节字符串 (cp_to, mbbuf, &nlen, cp_from, buf, n, &mbp);
	      ptr = mbbuf;
	      n = nlen;
	    }
	  如果 (n && WriteFile (to, ptr, n, &n, NULL) && n)
	    transfered = 真;;
	}
    }
  CloseHandle (to);

  如果 (h_pcon_in)
    {
      DWORD target_pid = ttyp->nat_pipe_owner_pid;
      DWORD resume_pid = attach_console_temporarily (target_pid);
      SetConsoleMode (h_pcon_in, con_mode);
      resume_from_temporarily_attach (resume_pid);
      CloseHandle (h_pcon_in);
    }

  ttyp->pty_input_state = dir;
  /* Fix input_available_event which indicates availability in cyg pipe. */
  如果 (dir == tty::to_nat) /* all data is transfered to nat pipe,
			     so no data available in cyg pipe. */
    ResetEvent (input_available_event);
  否则 如果 (transfered) /* There is data transfered to cyg pipe. */
    {
      SetEvent (input_transferred_to_cyg);
      /* Wait for line_edit() to be applied to the data in the cyg pipe.
	 Holding input mutex while waiting here is necessary to
	 prevent mixing transferred input and new master::write() input. */
      当 (IsEventSignalled (input_transferred_to_cyg))
	yield ();
    }
  ttyp->discard_input = 假;
}

空
fhandler_pty_slave::cleanup_before_exit ()
{
  如果 (myself->process_state & PID_NOTCYGWIN)
    get_ttyp ()->wait_fwd ();
}

空
fhandler_pty_slave::get_duplicated_handle_set (handle_set_t *p)
{
  DuplicateHandle (GetCurrentProcess (), get_handle_nat (),
		   GetCurrentProcess (), &p->from_master_nat,
		   0, 0, DUPLICATE_SAME_ACCESS);
  DuplicateHandle (GetCurrentProcess (), input_available_event,
		   GetCurrentProcess (), &p->input_available_event,
		   0, 0, DUPLICATE_SAME_ACCESS);
  DuplicateHandle (GetCurrentProcess (), input_transferred_to_cyg,
		   GetCurrentProcess (), &p->input_transferred_to_cyg,
		   0, 0, DUPLICATE_SAME_ACCESS);
  DuplicateHandle (GetCurrentProcess (), input_mutex,
		   GetCurrentProcess (), &p->input_mutex,
		   0, 0, DUPLICATE_SAME_ACCESS);
  DuplicateHandle (GetCurrentProcess (), pipe_sw_mutex,
		   GetCurrentProcess (), &p->pipe_sw_mutex,
		   0, 0, DUPLICATE_SAME_ACCESS);
}

空
fhandler_pty_slave::close_handle_set (handle_set_t *p)
{
  CloseHandle (p->from_master_nat);
  p->from_master_nat = NULL;
  CloseHandle (p->input_available_event);
  p->input_available_event = NULL;
  CloseHandle (p->input_transferred_to_cyg);
  p->input_transferred_to_cyg = NULL;
  CloseHandle (p->input_mutex);
  p->input_mutex = NULL;
  CloseHandle (p->pipe_sw_mutex);
  p->pipe_sw_mutex = NULL;
}

空
fhandler_pty_slave::setup_for_non_cygwin_app (布尔类型 nopcon,
					      常量 WCHAR *envblock,
					      布尔类型 stdin_is_ptys)
{
  WaitForSingleObject (pipe_sw_mutex, INFINITE);
  如果 (disable_pcon || !term_has_pcon_cap (envblock))
    nopcon = 真;
  /* Setting switch_to_nat_pipe is necessary even if pseudo console
     will not be activated. */
  fhandler_base *fh = ::cygheap->fdtab[0];
  如果 (fh && fh->get_major () == DEV_PTYS_MAJOR)
    {
      fhandler_pty_slave *ptys = (fhandler_pty_slave *) fh;
      ptys->get_ttyp ()->switch_to_nat_pipe = 真;
      如果 (!process_alive (ptys->get_ttyp ()->nat_pipe_owner_pid))
	/* In normal case where the current process is the stub process for
	   non-cygwin app, set owner to exec_dwProcessId (which is the PID
	   of the stub process itself). In gdb case, since gdb itself
	   should be the owner, the owner pid must be set to dwProcessId. */
	ptys->get_ttyp ()->nat_pipe_owner_pid =
	  myself->exec_dwProcessId ? : myself->dwProcessId;
    }
  布尔类型 pcon_enabled = 假;
  如果 (!nopcon)
    pcon_enabled = setup_pseudoconsole ();
  ReleaseMutex (pipe_sw_mutex);
  /* For pcon enabled case, transfer_input() is called in master::write() */
  WaitForSingleObject (input_mutex, mutex_timeout);
  如果 (!pcon_enabled && get_ttyp ()->getpgid () == myself->pgid
      && stdin_is_ptys && get_ttyp ()->pty_input_state_eq (tty::to_cyg))
    {
      acquire_attach_mutex (mutex_timeout);
      transfer_input (tty::to_nat, get_handle (), get_ttyp (),
		      input_available_event, input_transferred_to_cyg);
      release_attach_mutex ();
    }
  ReleaseMutex (input_mutex);
}

空
fhandler_pty_slave::cleanup_for_non_cygwin_app (handle_set_t *p, tty *ttyp,
						布尔类型 stdin_is_ptys,
						DWORD force_switch_to)
{
  ttyp->wait_fwd ();
  WaitForSingleObject (p->pipe_sw_mutex, INFINITE);
  WaitForSingleObject (p->input_mutex, mutex_timeout);
  如果 (nat_pipe_owner_self (ttyp->nat_pipe_owner_pid))
    {
      DWORD switch_to = get_winpid_to_hand_over (ttyp, force_switch_to);
      如果 ((!switch_to && (ttyp->pcon_activated || stdin_is_ptys))
	  && ttyp->pty_input_state_eq (tty::to_nat))
	{
	  acquire_attach_mutex (mutex_timeout);
	  transfer_input (tty::to_cyg, p->from_master_nat, ttyp,
			  p->input_available_event,
			  p->input_transferred_to_cyg);
	  release_attach_mutex ();
	}
    }
  ReleaseMutex (p->input_mutex);
  如果 (ttyp->pcon_activated)
    close_pseudoconsole (ttyp, force_switch_to);
  否则
    hand_over_only (ttyp, force_switch_to);
  ReleaseMutex (p->pipe_sw_mutex);
}

空
fhandler_pty_slave::setpgid_aux (pid_t pid)
{
  reset_switch_to_nat_pipe ();

  WaitForSingleObject (pipe_sw_mutex, INFINITE);
  WaitForSingleObject (input_mutex, mutex_timeout);
  布尔类型 was_nat_fg = get_ttyp ()->nat_fg (tc ()->pgid);
  布尔类型 nat_fg = get_ttyp ()->nat_fg (pid);
  如果 (!was_nat_fg && nat_fg && get_ttyp ()->switch_to_nat_pipe
      && get_ttyp ()->pty_input_state_eq (tty::to_cyg))
    {
      acquire_attach_mutex (mutex_timeout);
      transfer_input (tty::to_nat, get_handle (), get_ttyp (),
		      input_available_event, input_transferred_to_cyg);
      release_attach_mutex ();
    }
  否则 如果 (was_nat_fg && !nat_fg && get_ttyp ()->switch_to_nat_pipe
	   && get_ttyp ()->pty_input_state_eq (tty::to_nat))
    {
      布尔类型 attach_restore = 假;
      HANDLE from = get_handle_nat ();
      DWORD resume_pid = 0;
      如果 (get_ttyp ()->pcon_activated && get_ttyp ()->nat_pipe_owner_pid
	  && !get_console_process_id (get_ttyp ()->nat_pipe_owner_pid, 真))
	{
	  from = 从进程取句柄 (get_ttyp ()->nat_pipe_owner_pid,
					  get_ttyp ()->h_pcon_in, 真);
	  DWORD target_pid = get_ttyp ()->nat_pipe_owner_pid;
	  resume_pid = attach_console_temporarily (target_pid);
	  attach_restore = 真;
	}
      否则
	acquire_attach_mutex (mutex_timeout);
      transfer_input (tty::to_cyg, from, get_ttyp (), input_available_event,
		      input_transferred_to_cyg);
      如果 (attach_restore)
	resume_from_temporarily_attach (resume_pid);
      否则
	release_attach_mutex ();
    }
  ReleaseMutex (input_mutex);
  ReleaseMutex (pipe_sw_mutex);
}

布尔类型
fhandler_pty_master::need_send_ctrl_c_event ()
{
  /* If pseudo console is activated, sending CTRL_C_EVENT to non-cygwin
     apps will be done in pseudo console, therefore, sending it in
     fhandler_pty_master::write() duplicates that event for non-cygwin
     apps. So return false if pseudo console is activated. */
  返回 !(get_ttyp ()->pcon_activated
	   && get_ttyp ()->pty_input_state == tty::to_nat);
}

空
fhandler_pty_slave::release_ownership_of_nat_pipe (tty *ttyp,
						   fhandler_termios *fh)
{
  如果 (fh->get_major () == DEV_PTYM_MAJOR
      && nat_pipe_owner_self (ttyp->nat_pipe_owner_pid))
    {
      fhandler_pty_master *ptym = (fhandler_pty_master *) fh;
      WaitForSingleObject (ptym->pipe_sw_mutex, INFINITE);
      如果 (ttyp->pcon_activated)
	/* Do not acquire/release_attach_mutex() here because
	   it has done in fhandler_termios::process_sigs(). */
	close_pseudoconsole (ttyp);
      否则
	hand_over_only (ttyp);
      ReleaseMutex (ptym->pipe_sw_mutex);
    }
}

DWORD
fhandler_pty_common::attach_console_temporarily (DWORD target_pid)
{
  DWORD resume_pid = 0;
  acquire_attach_mutex (mutex_timeout);
  如果 (target_pid == GetCurrentProcessId ())
    返回 target_pid;
  pinfo pinfo_resume (myself->ppid);
  如果 (pinfo_resume)
    resume_pid = pinfo_resume->dwProcessId;
  如果 (!resume_pid)
    resume_pid = get_console_process_id (myself->dwProcessId, 假);
  布尔类型 console_exists = fhandler_console::exists ();
  如果 (!console_exists || resume_pid)
    {
      FreeConsole ();
      AttachConsole (target_pid);
      init_console_handler (假);
    }
  返回 console_exists ? resume_pid : (DWORD) -1;
}

空
fhandler_pty_common::resume_from_temporarily_attach (DWORD resume_pid)
{
  如果 (resume_pid == GetCurrentProcessId ())
    {
      release_attach_mutex ();
      返回;
    }
  布尔类型 console_exists = (resume_pid != (DWORD) -1);
  如果 (!console_exists || resume_pid)
    {
      FreeConsole ();
      如果 (console_exists)
	如果 (!resume_pid || !AttachConsole (resume_pid))
	  AttachConsole (ATTACH_PARENT_PROCESS);
      init_console_handler (假);
    }
  release_attach_mutex ();
}

空
fhandler_pty_slave::replace_nat_handles (HANDLE new_input, HANDLE new_output)
{
  HANDLE orig_input_handle_nat = get_handle_nat();
  HANDLE orig_output_handle_nat = get_output_handle_nat();
  cygheap_fdenum cfd (假);
  当 (cfd.next () >= 0)
    如果 (cfd->get_device () == get_device ())
      {
	fhandler_base *fh = cfd;
	fhandler_pty_slave *ptys = (fhandler_pty_slave *) fh;
	如果 (ptys->get_handle_nat () == orig_input_handle_nat)
	  ptys->set_handle_nat (new_input);
	如果 (ptys->get_output_handle_nat () == orig_output_handle_nat)
	  ptys->set_output_handle_nat (new_output);
      }
  如果 (cygheap->ctty->get_device () == get_device ())
    {
      fhandler_pty_slave *ptys = (fhandler_pty_slave *) cygheap->ctty;
      如果 (ptys->get_handle_nat () == orig_input_handle_nat)
	ptys->set_handle_nat (new_input);
      如果 (ptys->get_output_handle_nat () == orig_output_handle_nat)
	ptys->set_output_handle_nat (new_output);
    }
  CloseHandle (orig_input_handle_nat);
  CloseHandle (orig_output_handle_nat);
}

空
fhandler_pty_slave::fixup_input_state_for_cygwin_app ()
{
  DWORD wait = WaitForSingleObject (input_mutex, mutex_timeout);
  如果 (wait != WAIT_OBJECT_0 && wait != WAIT_ABANDONED_0)
    {
      termios_printf ("input fixup mutex wait returned %u", wait);
      返回;
    }
  如果 (get_ttyp ()->getpgid () == myself->pgid
      && GetStdHandle (STD_INPUT_HANDLE) == get_handle ()
      && get_ttyp ()->pty_input_state_eq (tty::to_nat))
    {
      wait = acquire_attach_mutex (mutex_timeout);
      如果 (wait == WAIT_OBJECT_0 || wait == WAIT_ABANDONED_0)
	{
	  transfer_input (tty::to_cyg, get_handle_nat (), get_ttyp (),
			  input_available_event, input_transferred_to_cyg);
	  release_attach_mutex ();
	}
      否则
	termios_printf ("input fixup attach wait returned %u", wait);
    }
  ReleaseMutex (input_mutex);
}
