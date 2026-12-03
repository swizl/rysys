/* termios.cc: termios for WIN32.

   Written by Doug Evans and Steve Chamberlain of Cygnus Support
   dje@cygnus.com, sac@cygnus.com

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include "rywin/version.h"
#include <stdlib.h>
#include "cygerrno.h"
#include "security.h"
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#include "perprocess.h"
#include "cygtls.h"

/* tcsendbreak: POSIX 7.2.2.1 */
外部 "C" 整数
tcsendbreak (整数 fd, 整数 duration)
{
  整数 res = -1;

  cygheap_fdget cfd (fd);
  如果 (cfd < 0)
    跳转 out;

  如果 (!cfd->is_tty ())
    set_errno (ENOTTY);
  否则 如果 ((res = cfd->bg_check (-SIGTTOU)) > bg_eof)
    res = cfd->tcsendbreak (duration);

out:
  syscall_printf ("%R = tcsendbreak(%d, %d)", res, fd, duration);
  返回 res;
}

/* tcdrain: POSIX 7.2.2.1 */
外部 "C" 整数
tcdrain (整数 fd)
{
  pthread_testcancel ();

  整数 res = -1;

  termios_printf ("tcdrain");

  cygheap_fdget cfd (fd);
  如果 (cfd < 0)
    跳转 out;

  如果 (!cfd->is_tty ())
    set_errno (ENOTTY);
  否则 如果 ((res = cfd->bg_check (-SIGTTOU)) > bg_eof)
    res = cfd->tcdrain ();

out:
  syscall_printf ("%R = tcdrain(%d)", res, fd);
  返回 res;
}

/* tcflush: POSIX 7.2.2.1 */
外部 "C" 整数
tcflush (整数 fd, 整数 queue)
{
  整数 res = -1;

  cygheap_fdget cfd (fd);
  如果 (cfd < 0)
    跳转 out;

  如果 (!cfd->is_tty ())
    set_errno (ENOTTY);
  否则 如果 (queue != TCIFLUSH && queue != TCOFLUSH && queue != TCIOFLUSH)
      set_errno (EINVAL);
  否则 如果 ((res = cfd->bg_check (-SIGTTOU)) > bg_eof)
    res = cfd->tcflush (queue);

out:
  termios_printf ("%R = tcflush(%d, %d)", res, fd, queue);
  返回 res;
}

/* tcflow: POSIX 7.2.2.1 */
外部 "C" 整数
tcflow (整数 fd, 整数 action)
{
  整数 res = -1;

  cygheap_fdget cfd (fd);
  如果 (cfd < 0)
    跳转 out;

  如果 (!cfd->is_tty ())
    set_errno (ENOTTY);
  否则 如果 ((res = cfd->bg_check (-SIGTTOU)) > bg_eof)
    res = cfd->tcflow (action);

out:
  syscall_printf ("%R = tcflow(%d, %d)", res, fd, action);
  返回 res;
}

/* tcsetattr: POSIX96 7.2.1.1 */
外部 "C" 整数
tcsetattr (整数 fd, 整数 a, 常量 结构体 termios *t)
{
  整数 res;
  整数 e = get_errno ();

  当 (1)
    {
      res = -1;
      cygheap_fdget cfd (fd);
      如果 (cfd < 0)
	{
	  e = get_errno ();
	  中断;
	}

      如果 (!cfd->is_tty ())
	{
	  e = ENOTTY;
	  中断;
	}

      res = cfd->bg_check (-SIGTTOU);

      开关 (res)
	{
	情况 bg_eof:
	  e = get_errno ();
	  中断;
	情况 bg_ok:
	  如果 (cfd.isopen ())
	    res = cfd->tcsetattr (a, t);
	  e = get_errno ();
	  中断;
	情况 bg_signalled:
	  如果 (_my_tls.call_signal_handler ())
	    继续;
	  res = -1;
	  fallthrough;
	默认:
	  e = get_errno ();
	  中断;
	}
      中断;
    }

  set_errno (e);
  termios_printf ("iflag %y, oflag %y, cflag %y, lflag %y, VMIN %d, VTIME %d",
	t->c_iflag, t->c_oflag, t->c_cflag, t->c_lflag, t->c_cc[VMIN],
	t->c_cc[VTIME]);
  termios_printf ("%R = tcsetattr(%d, %d, %p)", res, fd, a, t);
  返回 res;
}

/* tcgetattr: POSIX 7.2.1.1 */
外部 "C" 整数
tcgetattr (整数 fd, 结构体 termios *t)
{
  整数 res = -1;

  cygheap_fdget cfd (fd);
  如果 (cfd < 0)
    /* saw an error */;
  否则 如果 (!cfd->is_tty ())
    set_errno (ENOTTY);
  否则
    res = cfd->tcgetattr (t);

  如果 (res)
    termios_printf ("%R = tcgetattr(%d, %p)", res, fd, t);
  否则
    termios_printf ("iflag %y, oflag %y, cflag %y, lflag %y, VMIN %d, VTIME %d",
	  t->c_iflag, t->c_oflag, t->c_cflag, t->c_lflag, t->c_cc[VMIN],
	  t->c_cc[VTIME]);

  返回 res;
}

/* tcgetpgrp: POSIX 7.2.3.1 */
外部 "C" 整数
tcgetpgrp (整数 fd)
{
  整数 res;

  cygheap_fdget cfd (fd);
  如果 (cfd < 0)
    res = -1;
  否则
    res = cfd->tcgetpgrp ();

  termios_printf ("%R = tcgetpgrp(%d)", res, fd);
  返回 res;
}

外部 "C" pid_t
tcgetsid (整数 fd)
{
  整数 res;

  cygheap_fdget cfd (fd);
  如果 (cfd < 0)
    res = -1;
  否则
    res = cfd->tcgetsid ();

  termios_printf ("%R = tcgetsid(%d)", res, fd);
  返回 res;
}

/* tcsetpgrp: POSIX 7.2.4.1 */
外部 "C" 整数
tcsetpgrp (整数 fd, pid_t pgid)
{
  整数 res = -1;

  cygheap_fdget cfd (fd);
  如果 (cfd < 0)
    /* saw an error */;
  否则 如果 (!cfd->is_tty ())
    set_errno (ENOTTY);
  否则
    res = cfd->tcsetpgrp (pgid);

  termios_printf ("%R = tcsetpgrp(%d, %d)", res, fd, pgid);
  返回 res;
}

/* NIST PCTS requires not macro-only implementation */
#undef cfgetospeed
#undef cfgetispeed
#undef cfsetospeed
#undef cfsetispeed

/* cfgetospeed: POSIX96 7.1.3.1 */
外部 "C" speed_t
cfgetospeed (常量 结构体 termios *tp)
{
  返回 tp->c_ospeed;
}

/* cfgetispeed: POSIX96 7.1.3.1 */
外部 "C" speed_t
cfgetispeed (常量 结构体 termios *tp)
{
  返回 tp->c_ispeed;
}

静态 内联 整数
setspeed (speed_t &set_speed, speed_t from_speed)
{
  整数 res;
  开关 (from_speed)
    {
    情况 B0:
    情况 B50:
    情况 B75:
    情况 B110:
    情况 B134:
    情况 B150:
    情况 B200:
    情况 B300:
    情况 B600:
    情况 B1200:
    情况 B1800:
    情况 B2400:
    情况 B4800:
    情况 B9600:
    情况 B19200:
    情况 B38400:
    情况 B57600:
    情况 B115200:
    情况 B128000:
    情况 B230400:
    情况 B256000:
    情况 B460800:
    情况 B500000:
    情况 B576000:
    情况 B921600:
    情况 B1000000:
    情况 B1152000:
    情况 B1500000:
    情况 B2000000:
    情况 B2500000:
    情况 B3000000:
      set_speed = from_speed;
      res = 0;
      中断;
    默认:
      set_errno (EINVAL);
      res = -1;
      中断;
    }
  返回 res;
}

/* cfsetospeed: POSIX96 7.1.3.1 */
外部 "C" 整数
cfsetospeed (结构体 termios *tp, speed_t speed)
{
  返回 setspeed (tp->c_ospeed, speed);
}

/* cfsetispeed: POSIX96 7.1.3.1 */
外部 "C" 整数
cfsetispeed (结构体 termios *tp, speed_t speed)
{
  返回 setspeed (tp->c_ispeed, speed);
}

结构体 speed_struct
{
  speed_t value;
  speed_t internal;
};

静态 常量 结构体 speed_struct speeds[] =
  {
    { 0, B0 },
    { 50, B50 },
    { 75, B75 },
    { 110, B110 },
    { 134, B134 },
    { 150, B150 },
    { 200, B200 },
    { 300, B300 },
    { 600, B600 },
    { 1200, B1200 },
    { 1800, B1800 },
    { 2400, B2400 },
    { 4800, B4800 },
    { 9600, B9600 },
    { 19200, B19200 },
    { 38400, B38400 },
    { 57600, B57600 },
    { 115200, B115200 },
    { 128000, B128000 },
    { 230400, B230400 },
    { 256000, B256000 },
    { 460800, B460800 },
    { 500000, B500000 },
    { 576000, B576000 },
    { 921600, B921600 },
    { 1000000, B1000000 },
    { 1152000, B1152000 },
    { 1500000, B1500000 },
    { 2000000, B2000000 },
    { 2500000, B2500000 },
    { 3000000, B3000000 },
  };

/* Given a numerical baud rate (e.g., 9600), convert it to a Bnnn
   constant (e.g., B9600). */
静态 speed_t
convert_speed (speed_t speed)
{
  循环 (size_t i = 0; i < 大小 speeds / 大小 speeds[0]; i++)
    {
      如果 (speed == speeds[i].internal)
	返回 speed;
      否则 如果 (speed == speeds[i].value)
	返回 speeds[i].internal;
    }
  返回 speed;
}

/* cfsetspeed: 4.4BSD */
/* Following Linux (undocumented), allow speed to be a numerical baud rate. */
外部 "C" 整数
cfsetspeed (结构体 termios *tp, speed_t speed)
{
  整数 res;

  speed = convert_speed (speed);
  /* errors come only from unsupported baud rates, so setspeed() would return
     identical results in both calls */
  如果 ((res = setspeed (tp->c_ospeed, speed)) == 0)
    setspeed (tp->c_ispeed, speed);
  返回 res;
}

外部 "C" 空
cfmakeraw(结构体 termios *tp)
{
  tp->c_iflag &= ~(IGNBRK | BRKINT | PARMRK | ISTRIP
		 | INLCR | IGNCR | ICRNL | IXON);
  tp->c_oflag &= ~OPOST;
  tp->c_lflag &= ~(ECHO | ECHONL | ICANON | ISIG | IEXTEN);
  tp->c_cflag &= ~(CSIZE | PARENB);
  tp->c_cflag |= CS8;
}

外部 "C" 整数
tcgetwinsize (整数 fd, 结构体 winsize *winsz)
{
  返回 ioctl (fd, TIOCGWINSZ, winsz);
}

外部 "C" 整数
tcsetwinsize (整数 fd, 常量 结构体 winsize *winsz)
{
  返回 ioctl (fd, TIOCSWINSZ, winsz);
}
