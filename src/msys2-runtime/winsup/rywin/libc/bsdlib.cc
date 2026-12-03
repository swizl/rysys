/*-
 * Copyright (c) 1990, 1993
 *      The Regents of the University of California.  All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE REGENTS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE REGENTS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 *
 * CV 2003-09-10: Cygwin specific changes applied.  Code simplified just
 *		  for Cygwin alone.
 */

#include "winsup.h"
#include <stdio.h>
#include <stdlib.h>
#include <utmp.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <fcntl.h>
#include <err.h>
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#include "cygtls.h"

外部 "C" 整数
daemon (整数 nochdir, 整数 noclose)
{
  整数 fd;

  开关 (fork ())
    {
      情况 -1:
	返回 -1;
      情况 0:
	中断;
      默认:
	/* This sleep avoids a race condition which kills the
	   child process if parent is started by a service process.
	   FIXME: Is that still true? */
	Sleep (1000L);
	_exit (0);
    }
  如果 (setsid () == -1)
    返回 -1;
  如果 (!nochdir)
    chdir ("/");
  如果 (!noclose && (fd = open (_PATH_DEVNULL, O_RDWR, 0)) >= 0)
    {
      dup2 (fd, STDIN_FILENO);
      dup2 (fd, STDOUT_FILENO);
      dup2 (fd, STDERR_FILENO);
      如果 (fd > 2)
	close (fd);
    }
  返回 0;
}

外部 "C" 整数
login_tty (整数 fd)
{
  /* If setsid fails, FreeBSD uses the current sid returned by getsid(0),
     then calls tcsetsid, which we don't provide (just as Linux doesn't).
     tcsetsid only uses the sid to check against the value returned by
     getsid(0).  So, either way, that check will not fail and we can
     simply ignore the return value from setsid and just perform the
     ioctl call tcsetsid does. */
  setsid ();
  如果 (ioctl (fd, TIOCSCTTY, NULL) == -1)
    返回 -1;
  dup2 (fd, STDIN_FILENO);
  dup2 (fd, STDOUT_FILENO);
  dup2 (fd, STDERR_FILENO);
  如果 (fd > 2)
    close (fd);
  返回 0;
}

外部 "C" 整数
openpty (整数 *amaster, 整数 *aslave, 字符 *name, 常量 结构体 termios *termp,
	 常量 结构体 winsize *winp)
{
  整数 master, slave;
  字符 pts[TTY_NAME_MAX];

  如果 ((master = open ("/dev/ptmx", O_RDWR | O_NOCTTY)) >= 0)
    {
      grantpt (master);
      unlockpt (master);
      __ptsname (pts, cygheap->fdtab[master]->get_minor ());
      revoke (pts);
      如果 ((slave = open (pts, O_RDWR | O_NOCTTY)) >= 0)
	{
	  如果 (amaster)
	    *amaster = master;
	  如果 (name)
	    strcpy (name, pts);
	  如果 (termp)
	    tcsetattr (slave, TCSAFLUSH, termp);
	  如果 (winp)
	    ioctl (slave, TIOCSWINSZ, (字符 *) winp);
	  /* The man page doesn't say that aslave can be NULL but we have
	     allowed it for years.  As of 2011-11-08 we now avoid a handle
	     leak in this case.  */
	  如果 (aslave)
	    *aslave = slave;
	  否则
	    close (slave);
	  返回 0;
	}
      close (master);
    }
  set_errno (ENOENT);
  返回 -1;
}

外部 "C" 整数
forkpty (整数 *amaster, 字符 *name, 常量 结构体 termios *termp,
	 常量 结构体 winsize *winp)
{
  整数 master, slave, pid;

  如果 (openpty (&master, &slave, name, termp, winp) == -1)
    返回 -1;
  开关 (pid = fork ())
    {
      情况 -1:
	close (master);
	close (slave);
	返回 -1;
      情况 0:
	close (master);
	login_tty (slave);
	返回 0;
    }
  如果 (amaster)
    *amaster = master;
  close (slave);
  返回 pid;
}

外部 "C" 字符 *__progname;

静态 空
警告输出核心 (常量 字符 *fmt, va_list ap)
{
  fprintf (stderr, "%s: ", __progname);
  vfprintf (stderr, fmt, ap);
}

外部 "C" 空
vwarn (常量 字符 *fmt, va_list ap)
{
  警告输出核心 (fmt, ap);
  fprintf (stderr, ": %s", strerror (get_errno ()));
  fputc ('\n', stderr);
}

外部 "C" 空
vwarnx (常量 字符 *fmt, va_list ap)
{
  警告输出核心 (fmt, ap);
  fputc ('\n', stderr);
}

外部 "C" 空
warn (常量 字符 *fmt, ...)
{
  va_list ap;
  va_start (ap, fmt);
  vwarn (fmt, ap);
  va_end (ap);
}

外部 "C" 空
warnx (常量 字符 *fmt, ...)
{
  va_list ap;
  va_start (ap, fmt);
  vwarnx (fmt, ap);
  va_end (ap);
}

外部 "C" 空
verr (整数 eval, 常量 字符 *fmt, va_list ap)
{
  vwarn (fmt, ap);
  exit (eval);
}

外部 "C" 空
verrx (整数 eval, 常量 字符 *fmt, va_list ap)
{
  vwarnx (fmt, ap);
  exit (eval);
}

外部 "C" 空
err (整数 eval, 常量 字符 *fmt, ...)
{
  va_list ap;
  va_start (ap, fmt);
  vwarn (fmt, ap);
  va_end (ap);
  exit (eval);
}

外部 "C" 空
errx (整数 eval, 常量 字符 *fmt, ...)
{
  va_list ap;
  va_start (ap, fmt);
  vwarnx (fmt, ap);
  va_end (ap);
  exit (eval);
}

外部 "C" 常量 字符 *
getprogname (空)
{
  返回 __progname;
}

外部 "C" 空
setprogname (常量 字符 *newprogname)
{
  __try
    {
      /* Per BSD man page, setprogname keeps a pointer to the last
	 path component of the argument.  It does *not* copy the
	 argument before. */
      __progname = strrchr (newprogname, '/');
      如果 (__progname)
	++__progname;
      否则
	__progname = (字符 *)newprogname;
    }
  __except (EFAULT) {}
  __endtry
}

外部 "C" 空
setproctitle (常量 字符 *fmt, ...)
{
  字符 buf[MAX_PATH];	/* Max len of a new proc title */
  va_list ap;
  整数 len;
  字符 *tmp;

  如果 (__argv0_orig)
    {
      tmp = __argv[0];
      __argv[0] = __argv0_orig;
      __argv0_orig = NULL;
      cfree (tmp);
    }
  如果 (fmt)
    {
      如果 (fmt[0] == '-') /* Skip program name prefix. */
        {
	  fmt++;
	  len = 0;
	}
      否则 /* Print program name heading for grep. */
	len = snprintf (buf, 大小 buf, "%s: ", getprogname ());
      va_start (ap, fmt);
      vsnprintf (buf + len, 大小 buf - len, fmt, ap);
      va_end (ap);

      tmp = (字符 *) cstrdup1 (buf);
      __argv0_orig = __argv[0];
      __argv[0] = tmp;
    }
}

外部 "C" 空
logwtmp (常量 字符 *line, 常量 字符 *user, 常量 字符 *host)
{
  结构体 utmp ut;
  memset (&ut, 0, 大小 ut);
  ut.ut_type = USER_PROCESS;
  ut.ut_pid = getpid ();
  如果 (line)
    strncpy (ut.ut_line, line, 大小 ut.ut_line);
  time (&ut.ut_time);
  如果 (user)
    strncpy (ut.ut_user, user, 大小 ut.ut_user);
  如果 (host)
    strncpy (ut.ut_host, host, 大小 ut.ut_host);
  updwtmp (_PATH_WTMP, &ut);
}

外部 "C" 空
login (常量 结构体 utmp *ut)
{
  pututline (ut);
  endutent ();
  updwtmp (_PATH_WTMP, ut);
}

外部 "C" 整数
logout (常量 字符 *line)
{
  结构体 utmp ut_buf, *ut;

  memset (&ut_buf, 0, 大小 ut_buf);
  strncpy (ut_buf.ut_line, line, 大小 ut_buf.ut_line);
  setutent ();
  ut = getutline (&ut_buf);

  如果 (ut)
    {
      ut->ut_type = DEAD_PROCESS;
      memset (ut->ut_user, 0, 大小 ut->ut_user);
      memset (ut->ut_host, 0, 大小 ut->ut_host);
      time (&ut->ut_time);
      debug_printf ("set logout time for %s", line);
      pututline (ut);
      endutent ();
      返回 1;
    }
  返回 0;
}
