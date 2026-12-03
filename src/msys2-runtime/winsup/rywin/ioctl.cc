/* ioctl.cc: ioctl routines.

   Written by Doug Evans of Cygnus Support
   dje@cygnus.com

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include "cygerrno.h"
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"

外部 "C" 整数
ioctl (整数 fd, 整数 cmd, ...)
{

  cygheap_fdget cfd (fd);
  如果 (cfd < 0)
    返回 -1;

  /* check for optional mode argument */
  va_list ap;
  va_start (ap, cmd);
  字符 *argp = va_arg (ap, 字符 *);
  va_end (ap);

  debug_printf ("ioctl(fd %d, cmd %y)", fd, cmd);
  整数 res;
  如果 (cfd->get_flags () & O_PATH)
    {
      set_errno (EBADF);
      返回 -1;
    }
  /* FIXME: This stinks.  There are collisions between cmd types
     depending on whether fd is associated with a pty master or not.
     Something to fix for Cygwin2.  CGF 2006-06-04 */
  如果 (cfd->is_tty () && cfd->get_major () != DEV_PTYM_MAJOR)
    开关 (cmd)
      {
	情况 TCGETA:
	  res = tcgetattr (fd, (结构体 termios *) argp);
	  跳转 out;
	情况 TCSETA:
	  res = tcsetattr (fd, TCSANOW, (结构体 termios *) argp);
	  跳转 out;
	情况 TCSETAW:
	  res = tcsetattr (fd, TCSADRAIN, (结构体 termios *) argp);
	  跳转 out;
	情况 TCSETAF:
	  res = tcsetattr (fd, TCSAFLUSH, (结构体 termios *) argp);
	  跳转 out;
      }

  res = cfd->ioctl (cmd, argp);

out:
  syscall_printf ("%R = ioctl(%d, %y, ...)", res, fd, cmd);
  返回 res;
}
