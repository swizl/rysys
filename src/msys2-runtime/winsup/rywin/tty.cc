/* tty.cc

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include "miscfuncs.h"
#include <unistd.h>
#include <utmp.h>
#include <sys/cygwin.h>
#include "cygerrno.h"
#include "security.h"
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#include "pinfo.h"
#include "shared_info.h"

HANDLE NO_COPY tty_list::mutex = NULL;

外部 "C" 整数
getpt (空)
{
  返回 open ("/dev/ptmx", O_RDWR | O_NOCTTY);
}

外部 "C" 整数
posix_openpt (整数 oflags)
{
  返回 open ("/dev/ptmx", oflags);
}

外部 "C" 整数
grantpt (整数 fd)
{
  cygheap_fdget cfd (fd);
  返回 cfd < 0 ? -1 : 0;
}

外部 "C" 整数
unlockpt (整数 fd)
{
  cygheap_fdget cfd (fd);
  返回 cfd < 0 ? -1 : 0;
}

外部 "C" 整数
revoke (字符 *ttyname)
{
  set_errno (ENOSYS);
  返回 -1;
}

外部 "C" 整数
ttyslot (空)
{
  如果 (!CTTY_IS_VALID (myself->ctty) || iscons_dev (myself->ctty))
    返回 -1;
  返回 device::minor (myself->ctty);
}

空
tty_list::init_session ()
{
  字符 mutex_name[MAX_PATH];
  字符 *name = shared_name (mutex_name, "tty_list::mutex", 0);

  /* tty_list::mutex is used while searching for a tty slot */
  如果 (!(mutex = CreateMutex (&sec_all_nih, FALSE, name)))
    api_fatal ("can't create tty_list::mutex '%s', %E", name);
  ProtectHandle (mutex);
}

空
tty::init_session ()
{
  如果 (!myself->cygstarted && NOTSTATE (myself, PID_CYGPARENT))
    cygheap->fdtab.get_debugger_info ();
}

整数
tty_list::attach (整数 n)
{
  整数 res;
  如果 (iscons_dev (n))
    res = -1;
  否则 如果 (n != -1)
    res = connect (device::minor (n));
  否则
    res = -1;
  返回 res;
}

整数
tty_list::connect (整数 ttynum)
{
  如果 (ttynum < 0 || ttynum >= NTTYS)
    {
      termios_printf ("ttynum (%d) out of range", ttynum);
      返回 -1;
    }
  如果 (!ttys[ttynum].exists ())
    {
      termios_printf ("pty %d was not allocated", ttynum);
      set_errno (ENXIO);
      返回 -1;
    }

  返回 ttynum;
}

空
tty_list::init ()
{
  循环 (整数 i = 0; i < NTTYS; i++)
    {
      ttys[i].init ();
      ttys[i].setntty (DEV_PTYS_MAJOR, i);
    }
}

/* Search for a free tty and allocate it.
   Return tty number or -1 if error.
 */
整数
tty_list::allocate (HANDLE& r, HANDLE& w)
{
  lock_ttys here;
  整数 freetty = -1;

  tty *t = NULL;
  循环 (整数 i = 0; i < NTTYS; i++)
    如果 (ttys[i].not_allocated (r, w))
      {
	t = ttys + i;
	t->init ();
	t->setsid (0);
	freetty = i;
	中断;
      }

  如果 (freetty >= 0)
    termios_printf ("pty%d allocated", freetty);
  否则
    {
      termios_printf ("No pty allocated");
      r = w = NULL;
    }

  返回 freetty;
}

布尔类型
tty::not_allocated (HANDLE& r, HANDLE& w)
{
  /* Attempt to open the from-master side of the tty.  If it is accessible
     then it exists although we may not have privileges to actually use it. */
  字符 pipename[大小("ptyNNNN-from-master")];
  __small_sprintf (pipename, "pty%d-from-master", get_minor ());
  /* fhandler_pipe::create returns 0 when creation succeeds */
  返回 fhandler_pipe::create (&sec_none, &r, &w,
				fhandler_pty_common::pipesize, pipename,
				0) == 0;
}

布尔类型
tty::exists ()
{
  HANDLE r, w;
  布尔类型 res;
  如果 (!not_allocated (r, w))
    res = 真;

  否则
    {
      /* Handles are left open when not_allocated finds a non-open "tty" */
      CloseHandle (r);
      CloseHandle (w);
      res = 假;
    }
  debug_printf ("exists %d", res);
  返回 res;
}

布尔类型
tty::slave_alive ()
{
  HANDLE ev;
  如果 ((ev = open_inuse (READ_CONTROL)))
    CloseHandle (ev);
  返回 ev != NULL;
}

HANDLE
tty::open_mutex (常量 字符 *mutex, ACCESS_MASK access)
{
  字符 buf[MAX_PATH];
  shared_name (buf, mutex, get_minor ());
  返回 OpenMutex (access, TRUE, buf);
}

HANDLE
tty::open_inuse (ACCESS_MASK access)
{
  字符 buf[MAX_PATH];
  shared_name (buf, TTY_SLAVE_ALIVE, get_minor ());
  返回 OpenEvent (access, FALSE, buf);
}

HANDLE
tty::create_inuse (PSECURITY_ATTRIBUTES sa)
{
  HANDLE h;
  字符 buf[MAX_PATH];

  shared_name (buf, TTY_SLAVE_ALIVE, get_minor ());
  h = CreateEvent (sa, TRUE, FALSE, buf);
  termios_printf ("%s %p", buf, h);
  如果 (!h)
    termios_printf ("couldn't open inuse event %s, %E", buf);
  返回 h;
}

空
tty::init ()
{
  output_stopped = 0;
  setsid (0);
  pgid = 0;
  was_opened = 假;
  master_pid = 0;
  is_console = 假;
  column = 0;
  pcon_activated = 假;
  switch_to_nat_pipe = 假;
  nat_pipe_owner_pid = 0;
  term_code_page = 0;
  fwd_last_time = 0;
  fwd_not_empty = 假;
  pcon_start = 假;
  pcon_start_pid = 0;
  pcon_cap_checked = 假;
  has_csi6n = 假;
  need_invisible_console = 假;
  invisible_console_pid = 0;
  previous_code_page = 0;
  previous_output_code_page = 0;
  master_is_running_as_service = 假;
  req_xfer_input = 假;
  pty_input_state = to_cyg;
  last_sig = 0;
  discard_input = 假;
  stop_fwd_thread = 假;
}

HANDLE
tty::get_event (常量 字符 *fmt, PSECURITY_ATTRIBUTES sa, BOOL manual_reset)
{
  HANDLE hev;
  字符 buf[MAX_PATH];

  shared_name (buf, fmt, get_minor ());
  如果 (!sa)
    sa = &sec_all;
  如果 (!(hev = CreateEvent (sa, manual_reset, FALSE, buf)))
    {
      termios_printf ("couldn't create %s", buf);
      set_errno (ENOENT);	/* FIXME this can't be the right errno */
      返回 NULL;
    }

  termios_printf ("created event %s", buf);
  返回 hev;
}

lock_ttys::lock_ttys (DWORD howlong): release_me (真)
{
  如果 (WaitForSingleObject (tty_list::mutex, howlong) == WAIT_FAILED)
    {
      termios_printf ("WFSO for mutex %p failed, %E", tty_list::mutex);
      release_me = 假;
    }
}

空
lock_ttys::release ()
{
  ReleaseMutex (tty_list::mutex);
}

常量 字符 *
tty_min::ttyname ()
{
  device d;
  d.parse (ntty);
  返回 d.name ();
}

外部 DWORD mutex_timeout; /* defined in fhandler_termios.cc */

空
tty_min::setpgid (整数 pid)
{
  如果 (::cygheap->ctty)
    ::cygheap->ctty->setpgid_aux (pid);

  pgid = pid;
}

空
tty::wait_fwd ()
{
  /* The forwarding in pseudo console sometimes stops for
     16-32 msec even if it already has data to transfer.
     If the time without transfer exceeds 32 msec, the
     forwarding is supposed to be finished. fwd_last_time
     is reset to GetTickCount64() in pty master forwarding
     thread when the last data is transfered. */
  常量 ULONGLONG sleep_in_nat_pipe = 16;
  常量 ULONGLONG time_to_wait = sleep_in_nat_pipe * 2 + 1/* margine */;
  ULONGLONG elapsed = 0;
  当 (fwd_not_empty
	 || (elapsed = GetTickCount64 () - fwd_last_time) < time_to_wait)
    {
      整数 tw = fwd_not_empty ? 10 : (time_to_wait - elapsed);
      cygwait (tw);
    }
}

布尔类型
tty::nat_fg (pid_t pgid)
{
  /* Check if the terminal pgid matches with the pgid of the
     non-cygwin process. */
  winpids pids ((DWORD) 0);
  循环 (无符号 i = 0; i < pids.npids; i++)
    {
      _pinfo *p = pids[i];
      如果 (p->ctty == ntty
	  && (p->is_foreground_non_cygwin_process (pgid)
	      || p->is_gdb_with_foreground_non_cygwin_inferior (pgid)))
	返回 真;
    }
  如果 (pgid > MAX_PID)
    返回 真;
  返回 假;
}
