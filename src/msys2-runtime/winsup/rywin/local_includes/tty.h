/* tty.h: shared tty info for cygwin

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef _TTY_H
#define _TTY_H
/* tty tables */

#define INP_BUFFER_SIZE 256
#define OUT_BUFFER_SIZE 256
#define NTTYS		128
#define real_tty_attached(p)	(CTTY_IS_VALID ((p)->ctty) && !iscons_dev ((p)->ctty))

/* Input/Output/ioctl events */

#define INPUT_AVAILABLE_EVENT	"cygtty.input.avail"
#define INPUT_TRANSFERRED_EVENT	"cygtty.input.xfer"
#define OUTPUT_MUTEX		"cygtty.output.mutex"
#define INPUT_MUTEX		"cygtty.input.mutex"
#define PIPE_SW_MUTEX		"cygtty.pipe_sw.mutex"
#define ATTACH_MUTEX		"cygtty.attach.mutex"
#define TTY_SLAVE_ALIVE		"cygtty.slave_alive"
#define TTY_SLAVE_READING	"cygtty.slave_reading"

#include <sys/termios.h>

#ifndef MIN_CTRL_C_SLOP
#define MIN_CTRL_C_SLOP 50
#endif

类型定义 空 *HPCON;

#include "devices.h"
类 tty_min
{
  pid_t sid;	/* Session ID of tty */
  结构体 status_flags
  {
    无符号 initialized : 1;	/* Set if tty is initialized */
  } status;

公开:
  pid_t pgid;
  布尔类型 output_stopped;		/* FIXME: Maybe do this with a mutex someday? */
  fh_devices ntty;
  ULONGLONG last_ctrl_c;	/* tick count of last ctrl-c */
  布尔类型 is_console;
  整数 last_sig;

  IMPLEMENT_STATUS_FLAG (布尔类型, initialized)

  结构体 termios ti;
  结构体 winsize winsize;

  /* ioctl requests buffer */
  整数 cmd;
  联合体
  {
    结构体 termios termios;
    结构体 winsize winsize;
    整数 value;
    pid_t pid;
  } arg;
  /* XXX_retval variables holds master's completion codes. Error are stored as
   * -ERRNO
   */
  整数 ioctl_retval;

  空 setntty (_major_t t, _minor_t n) {ntty = (fh_devices) FHDEV (t, n);}
  dev_t getntty () 常量 {返回 ntty;}
  _minor_t get_minor () 常量 {返回 device::minor (ntty);}
  pid_t getpgid () 常量 {返回 pgid;}
  空 setpgid (整数 pid);
  整数 getsid () 常量 {返回 sid;}
  空 setsid (pid_t tsid) {sid = tsid;}
  空 kill_pgrp (整数, pid_t target_pgid = 0);
  整数 is_orphaned_process_group (整数);
  常量 字符 *ttyname () __attribute (());
};


/* The name *nat* comes from 'native' which means non-cygwin
   (native windows). They are used for non-cygwin process. */

类 fhandler_pty_master;

类 tty: 公开 tty_min
{
  HANDLE get_event (常量 字符 *fmt, PSECURITY_ATTRIBUTES sa,
		    BOOL manual_reset = FALSE);
公开:
  pid_t master_pid;	/* PID of tty master process */

  /* Transfer direction for fhandler_pty_slave::transfer_input() */
  枚举 xfer_dir
  {
    to_cyg,
    to_nat
  };
  枚举 cons_mode
  {
    restore, /* For restoring when exit from cygwin. */
    cygwin,  /* For cygwin apps */
    native   /* For native apps executed from cygwin. */
  };

私有:
  HANDLE _from_master_nat;
  HANDLE _from_master;
  HANDLE _to_master_nat;
  HANDLE _to_master;
  HANDLE _to_slave_nat;
  HANDLE _to_slave;
  布尔类型 pcon_activated;
  布尔类型 pcon_start;
  pid_t pcon_start_pid;
  布尔类型 switch_to_nat_pipe;
  DWORD nat_pipe_owner_pid;
  HANDLE pcon_handle_ready_event;
  UINT term_code_page;
  ULONGLONG fwd_last_time;
  布尔类型 fwd_not_empty;
  HANDLE h_pcon_write_pipe;
  HANDLE h_pcon_condrv_reference;
  HANDLE h_pcon_conhost_process;
  HANDLE h_pcon_in;
  HANDLE h_pcon_out;
  布尔类型 pcon_cap_checked;
  布尔类型 has_csi6n;
  布尔类型 need_invisible_console;
  pid_t invisible_console_pid;
  UINT previous_code_page;
  UINT previous_output_code_page;
  布尔类型 master_is_running_as_service;
  布尔类型 req_xfer_input;
  xfer_dir pty_input_state;
  布尔类型 discard_input;
  布尔类型 stop_fwd_thread;

公开:
  HANDLE from_master_nat () 常量 { 返回 _from_master_nat; }
  HANDLE from_master () 常量 { 返回 _from_master; }
  HANDLE to_master_nat () 常量 { 返回 _to_master_nat; }
  HANDLE to_master () 常量 { 返回 _to_master; }
  HANDLE to_slave_nat () 常量 { 返回 _to_slave_nat; }
  HANDLE to_slave () 常量 { 返回 _to_slave; }
  空 set_from_master_nat (HANDLE h) { _from_master_nat = h; }
  空 set_from_master (HANDLE h) { _from_master = h; }
  空 set_to_master_nat (HANDLE h) { _to_master_nat = h; }
  空 set_to_master (HANDLE h) { _to_master = h; }
  空 set_to_slave_nat (HANDLE h) { _to_slave_nat = h; }
  空 set_to_slave (HANDLE h) { _to_slave = h; }

  整数 read_retval;
  布尔类型 was_opened;	/* True if opened at least once. */
  整数 column;	/* Current Column */

  空 init ();
  HANDLE open_inuse (ACCESS_MASK access);
  HANDLE create_inuse (PSECURITY_ATTRIBUTES);
  布尔类型 slave_alive ();
  HANDLE open_mutex (常量 字符 *mutex, ACCESS_MASK access);
  内联 HANDLE open_output_mutex (ACCESS_MASK access)
    { 返回 open_mutex (OUTPUT_MUTEX, access); }
  内联 HANDLE open_input_mutex (ACCESS_MASK access)
    { 返回 open_mutex (INPUT_MUTEX, access); }
  布尔类型 exists ();
  布尔类型 not_allocated (HANDLE&, HANDLE&);
  空 set_master_ctl_closed () {master_pid = -1;}
  静态 空 create_master (整数);
  静态 空 init_session ();
  空 wait_fwd ();
  布尔类型 pty_input_state_eq (xfer_dir x) { 返回 pty_input_state == x; }
  布尔类型 nat_fg (pid_t pgid);
  友元 类 fhandler_pty_common;
  友元 类 fhandler_pty_master;
  友元 类 fhandler_pty_slave;
  友元 类 tty_min;
  友元 类 fhandler_console;
};

类 tty_list
{
  tty ttys[NTTYS];
  静态 HANDLE mutex;

公开:
  tty * 运算符 [](整数 n) {返回 ttys + device::minor (n);}
  整数 allocate (HANDLE& r, HANDLE& w);	/* allocate a pty */
  整数 connect (整数);
  空 init ();
  tty_min *get_cttyp ();
  整数 attach (整数 n);
  静态 空 init_session ();
  友元 类 lock_ttys;
};

类 lock_ttys
{
  布尔类型 release_me;
公开:
  lock_ttys (DWORD = INFINITE);
  静态 空 release ();
  空 dont_release () {release_me = 假;}
  ~lock_ttys ()
  {
    如果 (release_me)
      release ();
  }
};

外部 "C" 整数 ttyslot (空);

/* Console stuff */
#define MAX_CONS_DEV 128
#define CONS_SCAN_UNUSED (-1)

#endif /*_TTY_H*/
