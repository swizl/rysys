/* select.h

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef _SELECT_H_
#define _SELECT_H_

结构体 fh_select_data_serial
{
  DWORD event;
  OVERLAPPED ov;

  fh_select_data_serial () : event (0) { memset (&ov, 0, 大小 ov); }
};

结构体 select_record
{
  整数 fd;
  HANDLE h;
  fhandler_base *fh;
  _cygtls *tls;
  整数 thread_errno;
  布尔类型 windows_handle;
  布尔类型 read_ready, write_ready, except_ready;
  布尔类型 read_selected, write_selected, except_selected;
  布尔类型 except_on_write;
  整数 (*startup) (select_record *, 类 select_stuff *);
  整数 (*peek) (select_record *, 布尔类型);
  整数 (*verify) (select_record *, fd_set *, fd_set *, fd_set *);
  空 (*cleanup) (select_record *, 类 select_stuff *);
  结构体 select_record *next;
  /* If an fhandler type needs per-fhandler, per-select data, this union
     is the place to add it.  First candidate: fhandler_serial. */
  联合体
  {
    fh_select_data_serial *fh_data_serial;
    空 *fh_data_union; /* type-agnostic placeholder for constructor */
  };
  空 set_select_errno () {__seterrno (); thread_errno = errno;}
  整数 saw_error () {返回 thread_errno;}
  select_record (整数): next (NULL) {}
  select_record () :
    fd (0), h (NULL), fh (NULL), tls (&_my_tls), thread_errno (0),
    windows_handle (假), read_ready (假), write_ready (假),
    except_ready (假), read_selected (假), write_selected (假),
    except_selected (假), except_on_write (假),
    startup (NULL), peek (NULL), verify (NULL), cleanup (NULL),
    next (NULL), fh_data_union (NULL) {}
#ifdef DEBUGGING
  空 dump_select_record ();
#endif
};

结构体 select_info
{
  cygthread *thread;
  布尔类型 stop_thread;
  HANDLE bye;
  select_record *start;
  select_info (): thread (NULL), stop_thread (0), start (NULL) {}
};

结构体 select_console_info: 公开 select_info
{
  select_console_info (): select_info () {}
};

结构体 select_pipe_info: 公开 select_info
{
  select_pipe_info (): select_info () {}
};

结构体 select_fifo_info: 公开 select_info
{
  select_fifo_info (): select_info () {}
};

结构体 select_socket_info: 公开 select_info
{
  整数 num_w4;
  LONG *ser_num;
  HANDLE *w4;
  select_socket_info (): select_info (), num_w4 (0), ser_num (0), w4 (NULL) {}
};

结构体 select_dsp_info: 公开 select_info
{
  select_dsp_info (): select_info () {}
};

类 select_stuff
{
公开:
  枚举 wait_states
  {
    select_signalled = -3,
    select_error = -1,
    select_ok = 0,
    select_set_zero = 1
  };

  ~select_stuff ();
  布尔类型 return_on_signal;
  布尔类型 always_ready, windows_used;
  select_record start;

  /* If an fhandler type needs a singleton per-select datastructure for all
     its objects in the descriptor lists, here's the place to be.  This is
     mainly used to maintain a single thread for all fhandlers of a single
     type in the descriptor lists. */
  select_console_info *device_specific_console;
  select_pipe_info *device_specific_pipe;
  select_pipe_info *device_specific_ptys;
  select_fifo_info *device_specific_fifo;
  select_socket_info *device_specific_socket;
  select_dsp_info *device_specific_dsp;

  布尔类型 test_and_set (整数, fd_set *, fd_set *, fd_set *);
  整数 poll (fd_set *, fd_set *, fd_set *);
  wait_states wait (fd_set *, fd_set *, fd_set *, LONGLONG);
  空 cleanup ();
  空 destroy ();

  select_stuff (): return_on_signal (假), always_ready (假),
		   windows_used (假), start (),
		   device_specific_console (NULL),
		   device_specific_pipe (NULL),
		   device_specific_ptys (NULL),
		   device_specific_fifo (NULL),
		   device_specific_socket (NULL),
		   device_specific_dsp (NULL)
		   {}
};

外部 "C" 整数 cygwin_select (整数 , fd_set *, fd_set *, fd_set *,
			      结构体 timeval *to);

ssize_t pipe_data_available (整数, fhandler_base *, HANDLE, 整数);

#define PDA_READ	0x00
#define PDA_WRITE	0x01
#define PDA_ERROR	-1
#define PDA_UNKNOWN	-2
#define PDA_NOERROR(x)	(x >= 0)

#endif /* _SELECT_H_ */
