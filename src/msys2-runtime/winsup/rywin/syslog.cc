/* syslog.cc

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#define  __INSIDE_CYGWIN_NET__
#define USE_SYS_TYPES_FD_SET
#include "winsup.h"
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <stdlib.h>
#include <stdio.h>
#include <syslog.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/un.h>
#include "cygerrno.h"
#include "security.h"
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#include "cygtls.h"
#include "tls_pbuf.h"

#ifdef __日月系统__
#define CYGWIN_LOG_NAME L"MSYS"
#else
#define CYGWIN_LOG_NAME L"Cygwin"
#endif

静态 结构体
{
  宽字符 *process_ident;
  整数 process_logopt;
  整数 process_facility;
  整数 process_logmask;
} syslog_globals = { NULL, 0, 0, LOG_UPTO (LOG_DEBUG) };

/* openlog: save the passed args. Don't open the system log or /dev/log yet.  */
外部 "C" 空
openlog (常量 字符 *ident, 整数 logopt, 整数 facility)
{
    宽字符 *new_ident = NULL;

    debug_printf ("openlog called with (%s, %d, %d)",
		  ident ? ident : "<NULL>", logopt, facility);

    如果 (ident)
      {
	sys_mbstowcs_alloc (&new_ident, HEAP_NOTHEAP, ident);
	如果 (!new_ident)
	    debug_printf ("failed to allocate memory for "
			  "syslog_globals.process_ident");
	否则
	  {
	    宽字符 *old_ident = syslog_globals.process_ident;
	    syslog_globals.process_ident = new_ident;
	    如果 (old_ident)
	      free (old_ident);
	  }
      }
    syslog_globals.process_logopt = logopt;
    syslog_globals.process_facility = facility;
}

/* setlogmask: set the log priority mask and return previous mask.
   If maskpri is zero, just return previous. */
整数
setlogmask (整数 maskpri)
{
  如果 (maskpri == 0)
    返回 syslog_globals.process_logmask;

  整数 old_mask = syslog_globals.process_logmask;
  syslog_globals.process_logmask = maskpri;

  返回 old_mask;
}

/* Private class used to handle formatting of syslog message
   It is named pass_handler because it does a two-pass handling of log
   strings.  The first pass counts the length of the string, and the second
   one builds the string. */

类 pass_handler
{
  私有:
    FILE *fp_;
    字符 *message_;
    整数 total_len_;

    空 shutdown ();

    /* Explicitly disallow copies */
    pass_handler (常量 pass_handler &);
    pass_handler & 运算符 = (常量 pass_handler &);

  公开:
    pass_handler ();
    ~pass_handler ();

    整数 initialize (整数);

    整数 print (常量 字符 *,...);
    整数 print_va (常量 字符 *, va_list);
    字符 *get_message () 常量 { 返回 message_; }
    空 set_message (字符 *s) { message_ = s; *message_ = '\0'; }
};

pass_handler::pass_handler () : fp_ (0), message_ (0), total_len_ (0)
{
  ;
}

pass_handler::~pass_handler ()
{
  shutdown ();
}

空
pass_handler::shutdown ()
{
  如果 (fp_ != NULL)
    {
      fclose (fp_);
      fp_ = 0;
    }
}

整数
pass_handler::initialize (整数 pass_number)
{
    shutdown ();
    如果 (pass_number)
      返回 total_len_ + 1;

    fp_ = fopen ("/dev/null", "wb");
    setbuf (fp_, NULL);
    如果 (fp_ == NULL)
      {
	debug_printf ("failed to open /dev/null");
	返回 -1;
      }
    total_len_ = 0;
    返回 0;
}

整数
pass_handler::print (常量 字符 *fmt, ...)
{
    va_list ap;
    va_start (ap, fmt);
    整数 ret = print_va (fmt, ap);
    va_end (ap);
    返回 ret;
}

整数
pass_handler::print_va (常量 字符 *fmt, va_list list)
{
    如果 (fp_ != NULL)
      {
	整数 len = vfprintf (fp_, fmt, list);
	如果 (len < 0)
	  返回 -1;
	total_len_ += len;
	返回 0;
      }
    否则 如果 (message_ != NULL)
      {
	字符 *printpos = &message_[strlen (message_)];
	vsprintf (printpos, fmt, list);
	返回 0;
      }
    debug_printf ("FAILURE ! fp_ and message_ both 0!! ");
    返回 -1;
}

静态 NO_COPY muto try_connect_guard;
静态 枚举 {
  not_inited,
  inited_failed,
  inited_dgram,
  inited_stream
} syslogd_inited;
静态 整数 syslogd_sock = -1;
外部 "C" 整数 cygwin_socket (整数, 整数, 整数);
外部 "C" 整数 cygwin_connect (整数, 常量 结构体 sockaddr *, 整数);
外部 整数 get_inet_addr_local (常量 结构体 sockaddr *, 整数,
			  结构体 sockaddr_storage *, 整数 *,
			  整数 * = NULL, 整数 * = NULL);

静态 空
connect_syslogd ()
{
  整数 fd;
  结构体 sockaddr_un sun;
  结构体 sockaddr_storage sst;
  整数 len, type;

  如果 (syslogd_inited != not_inited && syslogd_sock >= 0)
    close (syslogd_sock);
  syslogd_inited = inited_failed;
  syslogd_sock = -1;
  sun.sun_family = AF_LOCAL;
  strncpy (sun.sun_path, _PATH_LOG, 大小 sun.sun_path);
  如果 (get_inet_addr_local ((结构体 sockaddr *) &sun, 大小 sun,
			   &sst, &len, &type))
    返回;
  如果 ((fd = cygwin_socket (AF_LOCAL, type | SOCK_CLOEXEC, 0)) < 0)
    返回;
  如果 (cygwin_connect (fd, (结构体 sockaddr *) &sun, 大小 sun) == 0)
    {
      如果 (type == SOCK_DGRAM)
	{
	  /*
	   * FIXME
	   *
	   * As soon as AF_LOCAL sockets are using pipes, this code has to
	   * got away.
	   */

	  /* connect on a dgram socket always succeeds.  We still don't know
	     if syslogd is actually listening. */
	  tmp_pathbuf tp;
	  PMIB_UDPTABLE tab = (PMIB_UDPTABLE) tp.w_get ();
	  DWORD size = 65536;
	  布尔类型 found = 假;
	  结构体 sockaddr_in *sa = (结构体 sockaddr_in *) &sst;

	  如果 (GetUdpTable (tab, &size, FALSE) == NO_ERROR)
	    {
	      循环 (DWORD i = 0; i < tab->dwNumEntries; ++i)
		如果 (tab->table[i].dwLocalAddr == sa->sin_addr.s_addr
		    && tab->table[i].dwLocalPort == sa->sin_port)
		  {
		    found = 真;
		    中断;
		  }
	      如果 (!found)
		{
		  /* No syslogd is listening. */
		  close (fd);
		  返回;
		}
	    }
	}
      syslogd_inited = type == SOCK_DGRAM ? inited_dgram : inited_stream;
    }
  否则
    {
      close (fd);
      返回;
    }
  syslogd_sock = fd;
  debug_printf ("found /dev/log, fd = %d, type = %s",
		fd, syslogd_inited == inited_stream ? "STREAM" : "DGRAM");
  返回;
}

静态 整数
try_connect_syslogd (整数 priority, 常量 字符 *msg, size_t len)
{
  ssize_t ret = -1;

  try_connect_guard.init ("try_connect_guard")->acquire ();
  如果 (syslogd_inited == not_inited)
    connect_syslogd ();
  如果 (syslogd_inited != inited_failed)
    {
      字符 pribuf[16];
      sprintf (pribuf, "<%d>", priority);
      结构体 iovec iv[2] =
      {
	{ pribuf, strlen (pribuf) },
	{ (字符 *) msg, len }
      };

      ret = writev (syslogd_sock, iv, 2);
      /* If the syslog daemon has been restarted and /dev/log was
	 a stream socket, the connection is broken.  In this case,
	 try to reopen the socket and try again. */
      如果 (ret < 0 && syslogd_inited == inited_stream)
	{
	  connect_syslogd ();
	  如果 (syslogd_sock >= 0)
	    ret = writev (syslogd_sock, iv, 2);
	}
      /* If write fails and LOG_CONS is set, return failure to vsyslog so
	 it falls back to the usual logging method for this OS. */
      如果 (ret >= 0 || !(syslog_globals.process_logopt & LOG_CONS))
	ret = syslogd_sock;
    }
  try_connect_guard.release ();
  返回 ret;
}

/* syslog: creates the log message and writes to /dev/log, or to the
   NT system log if /dev/log isn't available.

   FIXME. WinNT system log messages don't look pretty, but in order to
   fix this we have to embed resources in the code and tell the NT
   registry where we are, blech (what happens if we move ?).  We could,
   however, add the resources in Cygwin and always point to that. */

外部 "C" 空
vsyslog (整数 priority, 常量 字符 *message, va_list ap)
{
  debug_printf ("%y %s", priority, message);
  /* If the priority fails the current mask, reject */
  如果 ((LOG_MASK (LOG_PRI (priority)) & syslog_globals.process_logmask) == 0)
    {
      debug_printf ("failing message %y due to priority mask %y",
		    priority, syslog_globals.process_logmask);
      返回;
    }

  /* Set default facility to LOG_USER if not yet set via openlog. */
  如果 (!syslog_globals.process_facility)
    syslog_globals.process_facility = LOG_USER;

  /* Add default facility if not in the given priority. */
  如果 (!(priority & LOG_FACMASK))
    priority |= syslog_globals.process_facility;

  /* Translate %m in the message to error text */
  字符 *errtext = strerror (get_errno ());
  整数 errlen = strlen (errtext);
  整数 numfound = 0;

  循环 (常量 字符 *cp = message; *cp; cp++)
    如果 (*cp == '%' && cp[1] == 'm')
      numfound++;

  字符 *newmessage = (字符 *) alloca (strlen (message) +
				      (errlen * numfound) + 1);

  如果 (newmessage == NULL)
    {
      debug_printf ("failed to allocate newmessage");
      返回;
    }

  字符 *dst = newmessage;
  循环 (常量 字符 *cp2 = message; *cp2; cp2++)
    如果 (*cp2 == '%' && cp2[1] == 'm')
      {
	cp2++;
	strcpy (dst, errtext);
	当 (*dst)
	  dst++;
      }
    否则
      *dst++ = *cp2;

  *dst = '\0';
  message = newmessage;

  /* Work out the priority type - we ignore the facility for now.. */
  WORD eventType;
  开关 (LOG_PRI (priority))
    {
    情况 LOG_EMERG:
    情况 LOG_ALERT:
    情况 LOG_CRIT:
    情况 LOG_ERR:
      eventType = EVENTLOG_ERROR_TYPE;
      中断;
    情况 LOG_WARNING:
      eventType = EVENTLOG_WARNING_TYPE;
      中断;
    情况 LOG_NOTICE:
    情况 LOG_INFO:
    情况 LOG_DEBUG:
      eventType = EVENTLOG_INFORMATION_TYPE;
      中断;
    默认:
      eventType = EVENTLOG_ERROR_TYPE;
      中断;
    }

  /* We need to know how long the buffer needs to be.
     The only legal way I can see of doing this is to
     do a vfprintf to /dev/null, and count the bytes
     output, then do it again to a malloc'ed string. This
     is ugly, slow, but prevents core dumps :-).
   */
  pass_handler pass;
  循环 (整数 pass_number = 0; pass_number < 2; ++pass_number)
    {
      整数 n = pass.initialize (pass_number);
      如果 (n == -1)
	返回;
      否则 如果 (n > 0)
	pass.set_message ((字符 *) alloca (n));

      /* Deal with ident_string */
      如果 (syslog_globals.process_ident != NULL)
	{
	  如果 (pass.print ("%ls: ", syslog_globals.process_ident) == -1)
	    返回;
	}
      如果 (syslog_globals.process_logopt & LOG_PID)
	{
	  如果 (pass.print ("PID %u: ", getpid ()) == -1)
	    返回;
	}

      /* Print out the variable part */
      如果 (pass.print_va (message, ap) == -1)
	返回;

    }
  字符 *total_msg = pass.get_message ();
  size_t len = strlen (total_msg);
  如果 (len != 0 && (total_msg[len - 1] == '\n'))
    total_msg[--len] = '\0';

  如果 (syslog_globals.process_logopt & LOG_PERROR)
    {
      write (STDERR_FILENO, total_msg, len);
      write (STDERR_FILENO, "\n", 1);
    }

  整数 fd;
  如果 ((fd = try_connect_syslogd (priority, total_msg, len + 1)) < 0)
    {
      /* If syslogd isn't present, open the event log and send the message */
      HANDLE hEventSrc;

      hEventSrc = RegisterEventSourceW (NULL, syslog_globals.process_ident
					      ?: CYGWIN_LOG_NAME);
      如果 (!hEventSrc)
	debug_printf ("RegisterEventSourceW, %E");
      否则
	{
	  宽字符 *msg_strings[1];
	  tmp_pathbuf tp;
	  msg_strings[0] = tp.w_get ();
	  sys_mbstowcs (msg_strings[0], NT_MAX_PATH, total_msg);
	  如果 (!ReportEventW (hEventSrc, eventType, 0, 0, cygheap->user.sid (),
			     1, 0, (常量 宽字符 **) msg_strings, NULL))
	    debug_printf ("ReportEventW, %E");
	  DeregisterEventSource (hEventSrc);
	}
    }
}

外部 "C" 空
syslog (整数 priority, 常量 字符 *message, ...)
{
  va_list ap;
  va_start (ap, message);
  vsyslog (priority, message, ap);
  va_end (ap);
}

外部 "C" 空
closelog (空)
{
  try_connect_guard.init ("try_connect_guard")->acquire ();
  如果 (syslogd_inited != not_inited && syslogd_sock >= 0)
    {
      close (syslogd_sock);
      syslogd_sock = -1;
      syslogd_inited = not_inited;
    }
  try_connect_guard.release ();
}
