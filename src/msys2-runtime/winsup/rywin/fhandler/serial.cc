/* fhandler_serial.cc


This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include <unistd.h>
#include <sys/param.h>
#include "cygerrno.h"
#include "security.h"
#include "path.h"
#include "fhandler.h"
#include "sigproc.h"
#include "pinfo.h"
#include <asm/socket.h>
#include <devioctl.h>
#include <ntddser.h>
#include "cygwait.h"

/**********************************************************************/
/* fhandler_serial */

fhandler_serial::fhandler_serial ()
  : fhandler_base (), vmin_ (0), vtime_ (0), pgrp_ (myself->pgid)
{
  need_fork_fixup (真);
}

空
fhandler_serial::raw_read (空 *ptr, size_t& ulen)
{
  OVERLAPPED ov = { 0 };
  DWORD io_err;
  COMSTAT st;
  DWORD bytes_to_read, read_bytes;
  ssize_t tot = 0;

  如果 (ulen > SSIZE_MAX)
    ulen = SSIZE_MAX;
  如果 (ulen == 0)
    返回;

  /* If MIN > 0 in blocking mode, we have to read at least VMIN chars,
     otherwise we're in polling mode and there's no minimum chars. */
  ssize_t minchars = (!is_nonblocking () && vmin_) ? MIN (vmin_, ulen) : 0;

  debug_printf ("ulen %ld, vmin_ %u, vtime_ %u", ulen, vmin_, vtime_);

  ov.hEvent = CreateEvent (&sec_none_nih, TRUE, FALSE, NULL);

  做
    {
      /* First check if chars are already in the inbound queue. */
      如果 (!ClearCommError (get_handle (), &io_err, &st))
	跳转 err;
      /* FIXME: In case of I/O error, do we really want to bail out or is it
		better just trying to pull through? */
      如果 (io_err)
	{
	  termios_printf ("error detected %x", io_err);
	  SetLastError (ERROR_IO_DEVICE);
	  跳转 err;
	}
      /* ReadFile only handles up to DWORD bytes. */
      bytes_to_read = MIN (ulen, UINT32_MAX);
      如果 (is_nonblocking ())
	{
	  /* In O_NONBLOCK mode we just care for the number of chars already
	     in the inbound queue. */
	  如果 (!st.cbInQue)
	    中断;
	  bytes_to_read = MIN (st.cbInQue, bytes_to_read);
	}
      否则
	{
	  /* If the number of chars in the inbound queue is sufficent
	     (minchars defines the minimum), set bytes_to_read accordingly
	     and don't wait. */
	  如果 (st.cbInQue && (ssize_t) st.cbInQue >= minchars)
	    bytes_to_read = MIN (st.cbInQue, bytes_to_read);
	}

      ResetEvent (ov.hEvent);
      如果 (!ReadFile (get_handle (), ptr, bytes_to_read, &read_bytes, &ov))
	{
	  如果 (GetLastError () != ERROR_IO_PENDING)
	    跳转 err;
	  如果 (is_nonblocking ())
	    {
	      CancelIo (get_handle ());
	      如果 (!GetOverlappedResult (get_handle (), &ov, &read_bytes,
					TRUE))
		跳转 err;
	    }
	  否则
	    {
	      开关 (cygwait (ov.hEvent))
		{
		默认: /* Handle an error case from cygwait basically like
			    a cancel condition and see if we got "something" */
		  CancelIo (get_handle ());
		  fallthrough;
		情况 WAIT_OBJECT_0:
		  如果 (!GetOverlappedResult (get_handle (), &ov, &read_bytes,
					    TRUE))
		    跳转 err;
		  debug_printf ("got %u bytes from ReadFile", read_bytes);
		  中断;
		情况 WAIT_SIGNALED:
		  CancelIo (get_handle ());
		  如果 (!GetOverlappedResult (get_handle (), &ov, &read_bytes,
					    TRUE))
		    跳转 err;
		  /* Only if no bytes read, return with EINTR. */
		  如果 (!tot && !read_bytes)
		    {
		      tot = -1;
		      set_sig_errno (EINTR);
		      debug_printf ("signal received, set EINTR");
		    }
		  否则
		    debug_printf ("signal received but ignored");
		  跳转 out;
		情况 WAIT_CANCELED:
		  CancelIo (get_handle ());
		  GetOverlappedResult (get_handle (), &ov, &read_bytes, TRUE);
		  debug_printf ("thread canceled");
		  pthread::static_cancel_self ();
		  /*NOTREACHED*/
		}
	    }
	}
      tot += read_bytes;
      ptr = (空 *) ((caddr_t) ptr + read_bytes);
      ulen -= read_bytes;
      minchars -= read_bytes;
      debug_printf ("vtime_ %u, vmin_ %u, read_bytes %u, tot %D",
		    vtime_, vmin_, read_bytes, tot);
      继续;

    err:
      debug_printf ("err %E");
      如果 (GetLastError () != ERROR_OPERATION_ABORTED)
	{
	  如果 (tot == 0)
	    {
	      tot = -1;
	      __seterrno ();
	    }
	  中断;
	}
    }
  /* ALL of these are required to loop:

     Still room in user space buffer
     AND still a minchars requirement (implies blocking mode)
     AND vtime_ is not set. */
  当 (ulen > 0 && minchars > 0 && vtime_ == 0);

out:
  CloseHandle (ov.hEvent);
  ulen = (size_t) tot;
  如果 (is_nonblocking () && ulen == 0)
    {
      ulen = (size_t) -1;
      set_errno (EAGAIN);
    }
}

/* Cover function to WriteFile to provide Posix interface and semantics
   (as much as possible).  */
ssize_t
fhandler_serial::raw_write (常量 空 *ptr, size_t len)
{
  DWORD bytes_written;
  OVERLAPPED write_status;

  memset (&write_status, 0, 大小 (write_status));
  write_status.hEvent = CreateEvent (&sec_none_nih, TRUE, FALSE, NULL);
  ProtectHandle (write_status.hEvent);

  循环 (;;)
    {
      如果 (WriteFile (get_handle (), ptr, len, &bytes_written, &write_status))
	中断;

      开关 (GetLastError ())
	{
	情况 ERROR_OPERATION_ABORTED:
	  DWORD ev;
	  如果 (!ClearCommError (get_handle (), &ev, NULL))
	    跳转 err;
	  如果 (ev)
	    termios_printf ("error detected %x", ev);
	  继续;
	情况 ERROR_IO_PENDING:
	  中断;
	默认:
	  跳转 err;
	}

      如果 (!is_nonblocking ())
	{
	  开关 (cygwait (write_status.hEvent))
	    {
	    情况 WAIT_OBJECT_0:
	      中断;
	    情况 WAIT_SIGNALED:
	      PurgeComm (get_handle (), PURGE_TXABORT);
	      set_sig_errno (EINTR);
	      ForceCloseHandle (write_status.hEvent);
	      返回 -1;
	    情况 WAIT_CANCELED:
	      PurgeComm (get_handle (), PURGE_TXABORT);
	      pthread::static_cancel_self ();
	      /*NOTREACHED*/
	    默认:
	      跳转 err;
	    }
	}
      如果 (!GetOverlappedResult (get_handle (), &write_status, &bytes_written, TRUE))
	跳转 err;

      中断;
    }

  ForceCloseHandle (write_status.hEvent);

  返回 bytes_written;

err:
  __seterrno ();
  ForceCloseHandle (write_status.hEvent);
  返回 -1;
}

整数
fhandler_serial::init (HANDLE f, DWORD flags, mode_t bin, int64_t dummy)
{
  返回 open (flags, bin & (O_BINARY | O_TEXT));
}

整数
fhandler_serial::open (整数 flags, mode_t mode)
{
  整数 res;
  COMMTIMEOUTS to;

  syscall_printf ("fhandler_serial::open (%s, %y, 0%o)",
		  get_name (), flags, mode);

  如果 (!fhandler_base::open (flags, mode))
    返回 0;

  res = 1;

  SetCommMask (get_handle (), EV_RXCHAR);

  memset (&to, 0, 大小 (to));
  SetCommTimeouts (get_handle (), &to);

  /* Reset serial port to known state of 9600-8-1-no flow control
     on open for better behavior under Win 95.

     FIXME:  This should only be done when explicitly opening the com
     port.  It should not be reset if an fd is inherited.
     Using program_invocation_short_name in this way, to determine how far
     along in the initialization we are, is really a terrible kludge and
     should be fixed ASAP.
  */
  如果 (reset_com && program_invocation_short_name)
    {
      DCB state;
      GetCommState (get_handle (), &state);
      syscall_printf ("setting initial state on %s (reset_com %d)",
		      get_name (), reset_com);
      state.BaudRate = CBR_9600;
      state.ByteSize = 8;
      state.StopBits = ONESTOPBIT;
      state.Parity = NOPARITY; /* FIXME: correct default? */
      state.fBinary = TRUE; /* binary xfer */
      state.EofChar = 0; /* no end-of-data in binary mode */
      state.fNull = FALSE; /* don't discard nulls in binary mode */
      state.fParity = FALSE; /* ignore parity errors */
      state.fErrorChar = FALSE;
      state.fTXContinueOnXoff = TRUE; /* separate TX and RX flow control */
      state.fOutX = FALSE; /* disable transmission flow control */
      state.fInX = FALSE; /* disable reception flow control */
      state.XonChar = 0x11;
      state.XoffChar = 0x13;
      state.fOutxDsrFlow = FALSE; /* disable DSR flow control */
      state.fRtsControl = RTS_CONTROL_ENABLE; /* ignore lead control except
						  DTR */
      state.fOutxCtsFlow = FALSE; /* disable output flow control */
      state.fDtrControl = DTR_CONTROL_ENABLE; /* assert DTR */
      state.fDsrSensitivity = FALSE; /* don't assert DSR */
      state.fAbortOnError = TRUE;
      如果 (!SetCommState (get_handle (), &state))
	system_printf ("couldn't set initial state for %s, %E", get_name ());
    }

  SetCommMask (get_handle (), EV_RXCHAR);
  set_open_status ();
  syscall_printf ("%p = fhandler_serial::open (%s, %y, 0%o)",
		  res, get_name (), flags, mode);
  返回 res;
}

/* tcsendbreak: POSIX 7.2.2.1 */
/* Break for 250-500 milliseconds if duration == 0 */
/* Otherwise, units for duration are undefined */
整数
fhandler_serial::tcsendbreak (整数 duration)
{
  无符号 整数 sleeptime = 300000;

  如果 (duration > 0)
    sleeptime *= duration;

  如果 (SetCommBreak (get_handle ()) == 0)
    返回 -1;

  /* FIXME: need to send zero bits during duration */
  usleep (sleeptime);

  如果 (ClearCommBreak (get_handle ()) == 0)
    返回 -1;

  syscall_printf ("0 = fhandler_serial:tcsendbreak (%d)", duration);

  返回 0;
}

/* tcdrain: POSIX 7.2.2.1 */
整数
fhandler_serial::tcdrain ()
{
  如果 (FlushFileBuffers (get_handle ()) == 0)
    返回 -1;

  返回 0;
}

/* tcflow: POSIX 7.2.2.1 */
整数
fhandler_serial::tcflow (整数 action)
{
  DWORD win32action = 0;
  DCB dcb;
  字符 xchar;

  termios_printf ("action %d", action);

  开关 (action)
    {
    情况 TCOOFF:
      win32action = SETXOFF;
      中断;
    情况 TCOON:
      win32action = SETXON;
      中断;
    情况 TCION:
    情况 TCIOFF:
      如果 (GetCommState (get_handle (), &dcb) == 0)
	返回 -1;
      如果 (action == TCION)
	xchar = (dcb.XonChar ? dcb.XonChar : 0x11);
      否则
	xchar = (dcb.XoffChar ? dcb.XoffChar : 0x13);
      如果 (TransmitCommChar (get_handle (), xchar) == 0)
	返回 -1;
      返回 0;
      中断;
    默认:
      返回 -1;
      中断;
    }

  如果 (EscapeCommFunction (get_handle (), win32action) == 0)
    返回 -1;

  返回 0;
}


/* switch_modem_lines: set or clear RTS and/or DTR */
整数
fhandler_serial::switch_modem_lines (整数 set, 整数 clr)
{
  如果 ((set & (TIOCM_RTS | TIOCM_DTR)) || (clr & (TIOCM_RTS | TIOCM_DTR)))
    {
      DCB dcb;

      memset(&dcb,0,大小(dcb));
      dcb.DCBlength = 大小(dcb);

      如果 (!GetCommState(get_handle(), &dcb))
        {
          __seterrno ();
          返回 -1;
        }

      如果 (set & TIOCM_RTS)
        dcb.fRtsControl = RTS_CONTROL_ENABLE;
      否则
      如果 (clr & TIOCM_RTS)
        dcb.fRtsControl = RTS_CONTROL_DISABLE;

      如果 (set & TIOCM_DTR)
        dcb.fDtrControl = DTR_CONTROL_ENABLE;
      否则
      如果 (clr & TIOCM_DTR)
        dcb.fDtrControl = DTR_CONTROL_DISABLE;

      如果 (!SetCommState(get_handle(), &dcb))
        {
          __seterrno ();
          返回 -1;
        }
    }

  返回 0;
}

/* ioctl: */
整数
fhandler_serial::ioctl (无符号 整数 cmd, 空 *buf)
{
  整数 res = 0;

# define ibuf ((int) (intptr_t) buf)
# define ipbuf (*(int *) buf)

  DWORD ev;
  COMSTAT st;
  如果 (!ClearCommError (get_handle (), &ev, &st))
    {
      __seterrno ();
      res = -1;
    }
  否则
    开关 (cmd)
      {
      情况 TCFLSH:
	res = tcflush (ibuf);
	中断;
      情况 TIOCMGET:
	DWORD modem_lines;
	如果 (!GetCommModemStatus (get_handle (), &modem_lines))
	  {
	    __seterrno ();
	    res = -1;
	  }
	否则
	  {
	    ipbuf = 0;
	    如果 (modem_lines & MS_CTS_ON)
	      ipbuf |= TIOCM_CTS;
	    如果 (modem_lines & MS_DSR_ON)
	      ipbuf |= TIOCM_DSR;
	    如果 (modem_lines & MS_RING_ON)
	      ipbuf |= TIOCM_RI;
	    如果 (modem_lines & MS_RLSD_ON)
	      ipbuf |= TIOCM_CD;

	    DWORD cb;
	    DWORD mcr;
	    如果 (!DeviceIoControl (get_handle (), IOCTL_SERIAL_GET_DTRRTS,
				  NULL, 0, &mcr, 4, &cb, 0) || cb != 4)
	      ipbuf |= rts | dtr;
	    否则
	      {
		如果 (mcr & 2)
		  ipbuf |= TIOCM_RTS;
		如果 (mcr & 1)
		  ipbuf |= TIOCM_DTR;
	      }
	  }
	中断;
      情况 TIOCMSET:
	如果 (switch_modem_lines (ipbuf, ~ipbuf))
	  res = -1;
	中断;
      情况 TIOCMBIS:
	如果 (switch_modem_lines (ipbuf, 0))
	  res = -1;
	中断;
      情况 TIOCMBIC:
	如果 (switch_modem_lines (0, ipbuf))
	  res = -1;
	中断;
      情况 TIOCCBRK:
	如果 (ClearCommBreak (get_handle ()) == 0)
	  {
	    __seterrno ();
	    res = -1;
	  }
	中断;
      情况 TIOCSBRK:
	如果 (SetCommBreak (get_handle ()) == 0)
	  {
	    __seterrno ();
	    res = -1;
	  }
	中断;
     情况 TIOCINQ:
       ipbuf = st.cbInQue;
       中断;
     情况 TIOCGWINSZ:
       ((结构体 winsize *) buf)->ws_row = 0;
       ((结构体 winsize *) buf)->ws_col = 0;
       中断;
     情况 FIONREAD:
       set_errno (ENOTSUP);
       res = -1;
       中断;
     默认:
       res = fhandler_base::ioctl (cmd, buf);
       中断;
     }

  termios_printf ("%d = ioctl(%x, %p)", res, cmd, buf);
# undef ibuf
# undef ipbuf
  返回 res;
}

/* tcflush: POSIX 7.2.2.1 */
整数
fhandler_serial::tcflush (整数 queue)
{
  DWORD flags;

  开关 (queue)
    {
    情况 TCOFLUSH:
      flags = PURGE_TXABORT | PURGE_TXCLEAR;
      中断;
    情况 TCIFLUSH:
      flags = PURGE_RXABORT | PURGE_RXCLEAR;
      中断;
    情况 TCIOFLUSH:
      flags = PURGE_TXABORT | PURGE_TXCLEAR | PURGE_RXABORT | PURGE_RXCLEAR;
      中断;
    默认:
      termios_printf ("Invalid tcflush queue %d", queue);
      set_errno (EINVAL);
      返回 -1;
    }

  如果 (!PurgeComm (get_handle (), flags))
    {
      __seterrno ();
      返回 -1;
    }

  返回 0;
}

/* tcsetattr: POSIX 7.2.1.1 */
整数
fhandler_serial::tcsetattr (整数 action, 常量 结构体 termios *t)
{
  /* Possible actions:
    TCSANOW:   immediately change attributes.
    TCSADRAIN: flush output, then change attributes.
    TCSAFLUSH: flush output and discard input, then change attributes.
  */

  布尔类型 dropDTR = 假;
  COMMTIMEOUTS to;
  DCB ostate, state;
  整数 tmpDtr, tmpRts, res;
  res = tmpDtr = tmpRts = 0;

  termios_printf ("action %d", action);
  如果 ((action == TCSADRAIN) || (action == TCSAFLUSH))
    {
      FlushFileBuffers (get_handle ());
      termios_printf ("flushed file buffers");
    }
  如果 (action == TCSAFLUSH)
    PurgeComm (get_handle (), (PURGE_RXABORT | PURGE_RXCLEAR));

  /* get default/last comm state */
  如果 (!GetCommState (get_handle (), &ostate))
    返回 -1;

  state = ostate;

  /* -------------- Set baud rate ------------------ */
  /* FIXME: WIN32 also has 14400, 56000, 128000, and 256000.
     Unix also has 230400. */

  开关 (t->c_ospeed)
    {
    情况 B0:
      /* Drop DTR - but leave DCB-resident bitrate as-is since
	 0 is an invalid bitrate in Win32 */
      dropDTR = 真;
      中断;
    情况 B110:
      state.BaudRate = CBR_110;
      中断;
    情况 B300:
      state.BaudRate = CBR_300;
      中断;
    情况 B600:
      state.BaudRate = CBR_600;
      中断;
    情况 B1200:
      state.BaudRate = CBR_1200;
      中断;
    情况 B2400:
      state.BaudRate = CBR_2400;
      中断;
    情况 B4800:
      state.BaudRate = CBR_4800;
      中断;
    情况 B9600:
      state.BaudRate = CBR_9600;
      中断;
    情况 B19200:
      state.BaudRate = CBR_19200;
      中断;
    情况 B38400:
      state.BaudRate = CBR_38400;
      中断;
    情况 B57600:
      state.BaudRate = CBR_57600;
      中断;
    情况 B115200:
      state.BaudRate = CBR_115200;
      中断;
    情况 B128000:
      state.BaudRate = CBR_128000;
      中断;
    情况 B230400:
      state.BaudRate = 230400 /* CBR_230400 - not defined */;
      中断;
    情况 B256000:
      state.BaudRate = CBR_256000;
      中断;
    情况 B460800:
      state.BaudRate = 460800 /* CBR_460800 - not defined */;
      中断;
    情况 B500000:
      state.BaudRate = 500000 /* CBR_500000 - not defined */;
      中断;
    情况 B576000:
      state.BaudRate = 576000 /* CBR_576000 - not defined */;
      中断;
    情况 B921600:
      state.BaudRate = 921600 /* CBR_921600 - not defined */;
      中断;
    情况 B1000000:
      state.BaudRate = 1000000 /* CBR_1000000 - not defined */;
      中断;
    情况 B1152000:
      state.BaudRate = 1152000 /* CBR_1152000 - not defined */;
      中断;
    情况 B1500000:
      state.BaudRate = 1500000 /* CBR_1500000 - not defined */;
      中断;
    情况 B2000000:
      state.BaudRate = 2000000 /* CBR_2000000 - not defined */;
      中断;
    情况 B2500000:
      state.BaudRate = 2500000 /* CBR_2500000 - not defined */;
      中断;
    情况 B3000000:
      state.BaudRate = 3000000 /* CBR_3000000 - not defined */;
      中断;
    默认:
      /* Unsupported baud rate! */
      termios_printf ("Invalid t->c_ospeed %u", t->c_ospeed);
      set_errno (EINVAL);
      返回 -1;
    }

  /* -------------- Set byte size ------------------ */

  开关 (t->c_cflag & CSIZE)
    {
    情况 CS5:
      state.ByteSize = 5;
      中断;
    情况 CS6:
      state.ByteSize = 6;
      中断;
    情况 CS7:
      state.ByteSize = 7;
      中断;
    情况 CS8:
      state.ByteSize = 8;
      中断;
    默认:
      /* Unsupported byte size! */
      termios_printf ("Invalid t->c_cflag byte size %u",
		      t->c_cflag & CSIZE);
      set_errno (EINVAL);
      返回 -1;
    }

  /* -------------- Set stop bits ------------------ */

  如果 (t->c_cflag & CSTOPB)
    state.StopBits = TWOSTOPBITS;
  否则
    state.StopBits = ONESTOPBIT;

  /* -------------- Set parity ------------------ */

  如果 (t->c_cflag & PARENB)
    {
      如果(t->c_cflag & CMSPAR)
        state.Parity = (t->c_cflag & PARODD) ? MARKPARITY : SPACEPARITY;
      否则
        state.Parity = (t->c_cflag & PARODD) ? ODDPARITY : EVENPARITY;
    }
  否则
    state.Parity = NOPARITY;

  state.fBinary = TRUE;     /* Binary transfer */
  state.EofChar = 0;	    /* No end-of-data in binary mode */
  state.fNull = FALSE;      /* Don't discard nulls in binary mode */

  /* -------------- Parity errors ------------------ */
  /* fParity combines the function of INPCK and NOT IGNPAR */

  如果 ((t->c_iflag & INPCK) && !(t->c_iflag & IGNPAR))
    state.fParity = TRUE;   /* detect parity errors */
  否则
    state.fParity = FALSE;  /* ignore parity errors */

  /* Only present in Win32, Unix has no equivalent */
  state.fErrorChar = FALSE;
  state.ErrorChar = 0;

  /* -------------- Set software flow control ------------------ */
  /* Set fTXContinueOnXoff to FALSE.  This prevents the triggering of a
     premature XON when the remote device interprets a received character
     as XON (same as IXANY on the remote side).  Otherwise, a TRUE
     value separates the TX and RX functions. */

  state.fTXContinueOnXoff = TRUE;     /* separate TX and RX flow control */

  /* Transmission flow control */
  如果 (t->c_iflag & IXON)
    state.fOutX = TRUE;   /* enable */
  否则
    state.fOutX = FALSE;  /* disable */

  /* Reception flow control */
  如果 (t->c_iflag & IXOFF)
    state.fInX = TRUE;    /* enable */
  否则
    state.fInX = FALSE;   /* disable */

  /* XoffLim and XonLim are left at default values */

  state.XonChar = (t->c_cc[VSTART] ? t->c_cc[VSTART] : 0x11);
  state.XoffChar = (t->c_cc[VSTOP] ? t->c_cc[VSTOP] : 0x13);

  /* -------------- Set hardware flow control ------------------ */

  /* Disable DSR flow control */
  state.fOutxDsrFlow = FALSE;

  /* Some old flavors of Unix automatically enabled hardware flow
     control when software flow control was not enabled.  Since newer
     Unices tend to require explicit setting of hardware flow-control,
     this is what we do. */

  /* RTS/CTS flow control */
  如果 (t->c_cflag & CRTSCTS)
    {							/* enable */
      state.fOutxCtsFlow = TRUE;
      state.fRtsControl = RTS_CONTROL_HANDSHAKE;
    }
  否则
    {							/* disable */
      state.fRtsControl = RTS_CONTROL_ENABLE;
      state.fOutxCtsFlow = FALSE;
      tmpRts = TIOCM_RTS;
    }

  如果 (t->c_cflag & CRTSXOFF)
    state.fRtsControl = RTS_CONTROL_HANDSHAKE;

  /* -------------- DTR ------------------ */
  /* Assert DTR on device open */

  state.fDtrControl = DTR_CONTROL_ENABLE;

  /* -------------- DSR ------------------ */
  /* Assert DSR at the device? */

  如果 (t->c_cflag & CLOCAL)
    state.fDsrSensitivity = FALSE;  /* no */
  否则
    state.fDsrSensitivity = TRUE;   /* yes */

  /* -------------- Error handling ------------------ */
  /* Since read/write operations terminate upon error, we
     will use ClearCommError() to resume. */

  state.fAbortOnError = TRUE;

  如果 ((memcmp (&ostate, &state, 大小 (state)) != 0)
      && !SetCommState (get_handle (), &state))
    {
      /* SetCommState() failed, usually due to invalid DCB param.
	 Keep track of this so we can set errno to EINVAL later
	 and return failure */
      termios_printf ("SetCommState() failed, %E");
      __seterrno ();
      res = -1;
    }

  rbinary ((t->c_iflag & IGNCR) ? 假 : 真);
  wbinary ((t->c_oflag & ONLCR) ? 假 : 真);

  如果 (dropDTR)
    {
      EscapeCommFunction (get_handle (), CLRDTR);
      tmpDtr = 0;
    }
  否则
    {
      /* FIXME: Sometimes when CLRDTR is set, setting
      state.fDtrControl = DTR_CONTROL_ENABLE will fail.  This
      is a problem since a program might want to change some
      parameters while DTR is still down. */

      EscapeCommFunction (get_handle (), SETDTR);
      tmpDtr = TIOCM_DTR;
    }

  rts = tmpRts;
  dtr = tmpDtr;

  /* The following documentation on was taken from "Linux Serial Programming
  HOWTO".  It explains how MIN (t->c_cc[VMIN] || vmin_) and TIME
  (t->c_cc[VTIME] || vtime_) is to be used.

  In non-canonical input processing mode, input is not assembled into
  lines and input processing (erase, kill, delete, etc.) does not
  occur. Two parameters control the behavior of this mode: c_cc[VTIME]
  sets the character timer, and c_cc[VMIN] sets the minimum number of
  characters to receive before satisfying the read.

  If MIN > 0 and TIME = 0, MIN sets the number of characters to receive
  before the read is satisfied. As TIME is zero, the timer is not used.

  If MIN = 0 and TIME > 0, TIME serves as a timeout value. The read will
  be satisfied if a single character is read, or TIME is exceeded (t =
  TIME *0.1 s). If TIME is exceeded, no character will be returned.

  If MIN > 0 and TIME > 0, TIME serves as an inter-character timer. The
  read will be satisfied if MIN characters are received, or the time
  between two characters exceeds TIME. The timer is restarted every time
  a character is received and only becomes active after the first
  character has been received.

  If MIN = 0 and TIME = 0, read will be satisfied immediately. The
  number of characters currently available, or the number of characters
  requested will be returned. According to Antonino (see contributions),
  you could issue a fcntl(fd, F_SETFL, FNDELAY); before reading to get
  the same result.
  */

  如果 (t->c_lflag & ICANON)
    {
      vmin_ = 0;
      vtime_ = 0;
    }
  否则
    {
      vtime_ = t->c_cc[VTIME];
      vmin_ = t->c_cc[VMIN];
    }

  debug_printf ("vtime %u, vmin %u", vtime_, vmin_);

  memset (&to, 0, 大小 (to));

  如果 ((vmin_ > 0) && (vtime_ == 0))
    {
      /* Returns immediately with whatever is in buffer on a ReadFile();
	 or blocks if nothing found.  We will keep calling ReadFile(); until
	 vmin_ characters are read */
      to.ReadIntervalTimeout = to.ReadTotalTimeoutMultiplier = MAXDWORD;
      to.ReadTotalTimeoutConstant = MAXDWORD - 1;
    }
  否则 如果 ((vmin_ == 0) && (vtime_ > 0))
    {
      /* set timeoout constant appropriately and we will only try to
	 read one character in ReadFile() */
      to.ReadTotalTimeoutConstant = vtime_ * 100;
      to.ReadIntervalTimeout = to.ReadTotalTimeoutMultiplier = MAXDWORD;
    }
  否则 如果 ((vmin_ > 0) && (vtime_ > 0))
    {
      /* time applies to the interval time for this case */
      to.ReadIntervalTimeout = vtime_ * 100;
    }
  否则 如果 ((vmin_ == 0) && (vtime_ == 0))
    {
      /* returns immediately with whatever is in buffer as per
	 Time-Outs docs in Win32 SDK API docs */
      to.ReadIntervalTimeout = MAXDWORD;
    }

  debug_printf ("ReadTotalTimeoutConstant %u, ReadIntervalTimeout %u, "
		"ReadTotalTimeoutMultiplier %u", to.ReadTotalTimeoutConstant,
		to.ReadIntervalTimeout, to.ReadTotalTimeoutMultiplier);

  如果 (!SetCommTimeouts(get_handle (), &to))
    {
      /* SetCommTimeouts() failed. Keep track of this so we
	 can set errno to EINVAL later and return failure */
      termios_printf ("SetCommTimeouts() failed, %E");
      __seterrno ();
      res = -1;
    }

  返回 res;
}

/* tcgetattr: POSIX 7.2.1.1 */
整数
fhandler_serial::tcgetattr (结构体 termios *t)
{
  DCB state;

  /* Get current Win32 comm state */
  如果 (GetCommState (get_handle (), &state) == 0)
    返回 -1;

  /* for safety */
  memset (t, 0, 大小 (*t));

  t->c_cflag = 0;
  /* -------------- Baud rate ------------------ */
  开关 (state.BaudRate)
    {
    情况 CBR_110:
	t->c_ospeed = t->c_ispeed = B110;
	中断;
    情况 CBR_300:
	t->c_ospeed = t->c_ispeed = B300;
	中断;
    情况 CBR_600:
	t->c_ospeed = t->c_ispeed = B600;
	中断;
    情况 CBR_1200:
	t->c_ospeed = t->c_ispeed = B1200;
	中断;
    情况 CBR_2400:
	t->c_ospeed = t->c_ispeed = B2400;
	中断;
    情况 CBR_4800:
	t->c_ospeed = t->c_ispeed = B4800;
	中断;
    情况 CBR_9600:
	t->c_ospeed = t->c_ispeed = B9600;
	中断;
    情况 CBR_19200:
	t->c_ospeed = t->c_ispeed = B19200;
	中断;
    情况 CBR_38400:
	t->c_ospeed = t->c_ispeed = B38400;
	中断;
    情况 CBR_57600:
	t->c_ospeed = t->c_ispeed = B57600;
	中断;
    情况 CBR_115200:
	t->c_ospeed = t->c_ispeed = B115200;
	中断;
    情况 CBR_128000:
	t->c_ospeed = t->c_ispeed = B128000;
	中断;
    情况 230400: /* CBR_230400 - not defined */
	t->c_ospeed = t->c_ispeed = B230400;
	中断;
    情况 CBR_256000:
	t->c_ospeed = t->c_ispeed = B256000;
	中断;
    情况 460800: /* CBR_460000 - not defined */
	t->c_ospeed = t->c_ispeed = B460800;
	中断;
    情况 500000: /* CBR_500000 - not defined */
	t->c_ospeed = t->c_ispeed = B500000;
	中断;
    情况 576000: /* CBR_576000 - not defined */
	t->c_ospeed = t->c_ispeed = B576000;
	中断;
    情况 921600: /* CBR_921600 - not defined */
	t->c_ospeed = t->c_ispeed = B921600;
	中断;
    情况 1000000: /* CBR_1000000 - not defined */
	t->c_ospeed = t->c_ispeed = B1000000;
	中断;
    情况 1152000: /* CBR_1152000 - not defined */
	t->c_ospeed = t->c_ispeed = B1152000;
	中断;
    情况 1500000: /* CBR_1500000 - not defined */
	t->c_ospeed = t->c_ispeed = B1500000;
	中断;
    情况 2000000: /* CBR_2000000 - not defined */
	t->c_ospeed = t->c_ispeed = B2000000;
	中断;
    情况 2500000: /* CBR_2500000 - not defined */
	t->c_ospeed = t->c_ispeed = B2500000;
	中断;
    情况 3000000: /* CBR_3000000 - not defined */
	t->c_ospeed = t->c_ispeed = B3000000;
	中断;
    默认:
	/* Unsupported baud rate! */
	termios_printf ("Invalid baud rate %u", state.BaudRate);
	set_errno (EINVAL);
	返回 -1;
    }

  /* -------------- Byte size ------------------ */

  开关 (state.ByteSize)
    {
    情况 5:
      t->c_cflag |= CS5;
      中断;
    情况 6:
      t->c_cflag |= CS6;
      中断;
    情况 7:
      t->c_cflag |= CS7;
      中断;
    情况 8:
      t->c_cflag |= CS8;
      中断;
    默认:
      /* Unsupported byte size! */
      termios_printf ("Invalid byte size %u", state.ByteSize);
      set_errno (EINVAL);
      返回 -1;
    }

  /* -------------- Stop bits ------------------ */

  如果 (state.StopBits == TWOSTOPBITS)
    t->c_cflag |= CSTOPB;

  /* -------------- Parity ------------------ */

  如果 (state.Parity == ODDPARITY)
    t->c_cflag |= (PARENB | PARODD);
  如果 (state.Parity == EVENPARITY)
    t->c_cflag |= PARENB;
  如果 (state.Parity == MARKPARITY)
    t->c_cflag |= (PARENB | PARODD | CMSPAR);
  如果 (state.Parity == SPACEPARITY)
    t->c_cflag |= (PARENB | CMSPAR);

  /* -------------- Parity errors ------------------ */

  /* fParity combines the function of INPCK and NOT IGNPAR */
  如果 (state.fParity)
    t->c_iflag |= INPCK;
  否则
    t->c_iflag |= IGNPAR;	/* not necessarily! */

  /* -------------- Software flow control ------------------ */

  /* transmission flow control */
  如果 (state.fOutX)
    t->c_iflag |= IXON;

  /* reception flow control */
  如果 (state.fInX)
    t->c_iflag |= IXOFF;

  t->c_cc[VSTART] = (state.XonChar ? state.XonChar : 0x11);
  t->c_cc[VSTOP] = (state.XoffChar ? state.XoffChar : 0x13);

  /* -------------- Hardware flow control ------------------ */
  /* Some old flavors of Unix automatically enabled hardware flow
     control when software flow control was not enabled.  Since newer
     Unices tend to require explicit setting of hardware flow-control,
     this is what we do. */

  /* Input flow-control */
  如果 ((state.fRtsControl == RTS_CONTROL_HANDSHAKE) && state.fOutxCtsFlow)
    t->c_cflag |= CRTSCTS;
  如果 (state.fRtsControl == RTS_CONTROL_HANDSHAKE)
    t->c_cflag |= CRTSXOFF;

  /* -------------- CLOCAL --------------- */
  /* DSR is only lead toggled only by CLOCAL.  Check it to see if
     CLOCAL was called. */
  /* FIXME: If tcsetattr() hasn't been called previously, this may
     give a false CLOCAL. */

  如果 (!state.fDsrSensitivity)
    t->c_cflag |= CLOCAL;

  /* FIXME: need to handle IGNCR */
#if 0
  如果 (!rbinary ())
    t->c_iflag |= IGNCR;
#endif

  如果 (!wbinary ())
    t->c_oflag |= ONLCR;

  t->c_cc[VTIME] = vtime_;
  t->c_cc[VMIN] = vmin_;

  debug_printf ("vmin_ %u, vtime_ %u", vmin_, vtime_);

  返回 0;
}
