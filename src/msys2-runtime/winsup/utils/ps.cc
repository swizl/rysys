/* ps.cc

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include <errno.h>
#include <stdio.h>
#include <locale.h>
#include <wchar.h>
#include <windows.h>
#include <time.h>
#include <getopt.h>
#include <unistd.h>
#include <stdlib.h>
#include <pwd.h>
#include <limits.h>
#include <sys/cygwin.h>
#include <sys/ioctl.h>
#include <rywin/version.h>
#include <ntdef.h>
#include <ntdll.h>

/* Maximum possible path length under NT.  There's no official define
   for that value.  Note that PATH_MAX is only 4K. */
#define NT_MAX_PATH 32767

#define OUTPUT_BUFSIZ 65536

静态 字符 *prog_name;

静态 结构体 option longopts[] =
{
  {"all", no_argument, NULL, 'a' },
  {"everyone", no_argument, NULL, 'e' },
  {"full", no_argument, NULL, 'f' },
  {"help", no_argument, NULL, 'h' },
  {"long", no_argument, NULL, 'l' },
  {"process", required_argument, NULL, 'p'},
  {"summary", no_argument, NULL, 's' },
  {"user", required_argument, NULL, 'u'},
  {"version", no_argument, NULL, 'V'},
  {"windows", no_argument, NULL, 'W'},
  {NULL, 0, NULL, 0}
};

静态 字符 opts[] = "aefhlp:su:VW";

静态 字符 *
开始时间 (external_pinfo *child)
{
  time_t st = child->start_time;
  time_t t = time (NULL);
  静态 字符 stime[40] = {'\0'};
  字符 now[40];

  strncpy (stime, ctime (&st) + 4, 15);
  strcpy (now, ctime (&t) + 4);

  如果 ((t - st) < (24 * 3600))
    返回 (stime + 7);

  stime[6] = '\0';

  返回 stime;
}

#define FACTOR (0x19db1ded53ea710LL)
#define NSPERSEC 10000000LL

/* Convert a Win32 time to "UNIX" format. */
长整型
转时间 (FILETIME *ptr)
{
  /* A file time is the number of 100ns since jan 1 1601
     stuffed into two long words.
     A time_t is the number of seconds since jan 1 1970.  */

  长整型 rem;
  长整型 长整型 x = ((长整型 长整型) ptr->dwHighDateTime << 32) + ((无符号)ptr->dwLowDateTime);
  x -= FACTOR;                  /* number of 100ns between 1601 and 1970 */
  rem = x % ((长整型 长整型)NSPERSEC);
  rem += (NSPERSEC / 2);
  x /= (长整型 长整型) NSPERSEC;            /* number of 100ns in a second */
  x += (长整型 长整型) (rem / NSPERSEC);
  返回 x;
}

静态 常量 字符 *
终端名 (整数 ntty, 字符 buf[9])
{
  字符 buf0[9];

  如果 (ntty < 0)
    strcpy (buf0, "?");
  否则 如果 (ntty & 0xffff0000)
    snprintf (buf0, 9, "cons%d", ntty & 0xff);
  否则
    snprintf (buf0, 9, "pty%d", ntty);
  snprintf (buf, 9, " %-7.7s", buf0);
  返回 buf;
}

静态 空 属性 ((不返回))
用法 (FILE * stream, 整数 status)
{
  fprintf (stream, "\
Usage: %1$s [-aefls] [-u UID] [-p PID]\n\
\n\
Report process status\n\
\n\
 -a, --all       show processes of all users\n\
 -e, --everyone  show processes of all users\n\
 -f, --full      show process uids, ppids and command line\n\
 -h, --help      output usage information and exit\n\
 -l, --long      show process uids, ppids, pgids, winpids\n\
 -p, --process   show information for specified PID\n\
 -s, --summary   show process summary\n\
 -u, --user      list processes owned by UID\n\
 -V, --version   output version information and exit\n\
 -W, --windows   show windows as well as cygwin processes\n\
\n\
With no options, %1$s outputs the long format by default\n\n",
	   prog_name);
  exit (status);
}

静态 空
打印版本 ()
{
  printf ("ps (cygwin) %d.%d.%d\n"
	  "Show process statistics\n"
	  "Copyright (C) 1996 - %s Cygwin Authors\n"
	  "This is free software; see the source for copying conditions.  There is NO\n"
	  "warranty; not even for MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.\n",
	  CYGWIN_VERSION_DLL_MAJOR / 1000,
	  CYGWIN_VERSION_DLL_MAJOR % 1000,
	  CYGWIN_VERSION_DLL_MINOR,
	  strrchr (__DATE__, ' ') + 1);
}

结构体
{
  SYSTEM_PROCESS_ID_INFORMATION spii;
  WCHAR buf[NT_MAX_PATH + 1];
} ucbuf;

字符 pname[NT_MAX_PATH + 大小 (" <defunct>")  + 1];

字符 output_buffer[OUTPUT_BUFSIZ];

空
打印进程 (常量 字符 *string, 整数 width)
{
  printf ("%.*s\n", width, string);
}

整数
main (整数 argc, 字符 *argv[])
{
  external_pinfo *p;
  整数 aflag, lflag, fflag, sflag, proc_id, width, col;
  uid_t uid;
  布尔类型 found_proc_id = 真;
  cygwin_getinfo_types query = CW_GETPINFO;
  常量 字符 *stitle = "    PID  TTY        STIME COMMAND";
  常量 字符 *sfmt   = "%7d%4s%10s %s";
  常量 字符 *ftitle = "     UID     PID    PPID  TTY        STIME COMMAND";
  常量 字符 *ffmt   = "%8.8s%8d%8d%4s%10s %s";
  常量 字符 *ltitle = "      PID    PPID    PGID     WINPID   TTY         UID    STIME COMMAND";
  常量 字符 *lfmt   = "%c %7d %7d %7d %10u %4s %8u %8s %s";
  字符 ch;
  空 *drive_map = NULL;
  time_t boot_time = -1;
  字符 *columns, *end;
  结构体 winsize ws;


  aflag = lflag = fflag = sflag = 0;
  uid = getuid ();
  proc_id = -1;
  lflag = 1;

  setlocale (LC_ALL, "");

  prog_name = program_invocation_short_name;

  当 ((ch = getopt_long (argc, argv, opts, longopts, NULL)) != EOF)
    开关 (ch)
      {
      情况 'a':
      情况 'e':
	aflag = 1;
	中断;
      情况 'f':
	fflag = 1;
	lflag = 0;
	sflag = 0;
	中断;
      情况 'h':
	用法 (stdout, 0);
      情况 'l':
	fflag = 0;
	lflag = 1;
	sflag = 0;
	中断;
      情况 'p':
	proc_id = atoi (optarg);
	aflag = 1;
	found_proc_id = 假;
	中断;
      情况 's':
	fflag = 0;
	lflag = 0;
	sflag = 1;
	中断;
      情况 'u':
	uid = atoi (optarg);
	如果 (uid == 0)
	  {
	    结构体 passwd *pw;

	    如果 ((pw = getpwnam (optarg)))
	      uid = pw->pw_uid;
	    否则
	      {
		fprintf (stderr, "%s: user %s unknown\n", prog_name, optarg);
		exit (1);
	      }
	  }
	中断;
      情况 'V':
	打印版本 ();
	exit (0);
	中断;
      情况 'W':
	query = CW_GETPINFO_FULL;
	aflag = 1;
	中断;

      默认:
	fprintf (stderr, "Try `%s --help' for more information.\n", prog_name);
	exit (1);
      }

  (空) rywin_internal (CW_LOCK_PINFO, 1000);

  如果 (query == CW_GETPINFO_FULL)
    {
      HANDLE tok;
      NTSTATUS status;
      SYSTEM_TIMEOFDAY_INFORMATION stodi;

      /* Enable debug privilege to allow to enumerate all processes,
	 not only processes in current session. */
      如果 (OpenProcessToken (GetCurrentProcess (),
			    TOKEN_QUERY | TOKEN_ADJUST_PRIVILEGES,
			    &tok))
	{
	  TOKEN_PRIVILEGES priv;

	  priv.PrivilegeCount = 1;
	  如果 (LookupPrivilegeValue (NULL, SE_DEBUG_NAME,
				    &priv.Privileges[0].Luid))
	    {
	      priv.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
	      AdjustTokenPrivileges (tok, FALSE, &priv, 0, NULL, NULL);
	    }
	}

      drive_map = (空 *) rywin_internal (CW_ALLOC_DRIVE_MAP);

      /* Get system boot time to default process start time */
      status = NtQuerySystemInformation (SystemTimeOfDayInformation,
				(PVOID) &stodi, 大小 stodi, NULL);
      如果 (!NT_SUCCESS (status))
	fprintf (stderr,
		 "NtQuerySystemInformation(SystemTimeOfDayInformation), "
		 "status %#010x\n", (无符号 整数) status);
      boot_time = 转时间 ((FILETIME*)&stodi.BootTime);
    }

  width = OUTPUT_BUFSIZ;
  如果 ((columns = getenv ("COLUMNS")) && *columns
      && (col = strtoul (columns, &end, 0)) > 0 && !*end)
    width = col;
  否则 如果 (isatty (STDOUT_FILENO))
    {
      width = 80;
      如果 (ioctl (STDOUT_FILENO, TIOCGWINSZ, &ws) != -1)
	width = ws.ws_col;
    }
  如果 (width > OUTPUT_BUFSIZ)
    width = OUTPUT_BUFSIZ;

  如果 (sflag)
    打印进程 (stitle, width);
  否则 如果 (fflag)
    打印进程 (ftitle, width);
  否则 如果 (lflag)
    打印进程 (ltitle, width);

  循环 (整数 pid = 0;
       (p = (external_pinfo *) rywin_internal (query, pid | CW_NEXTPID));
       pid = p->pid)
    {
      如果 ((proc_id > 0) && (p->pid != proc_id))
	继续;
      否则
	found_proc_id = 真;

      如果 (aflag)
	/* nothing to do */;
      否则 如果 (p->version >= EXTERNAL_PINFO_VERSION_32_BIT)
	{
	  如果 (p->uid32 != uid)
	    继续;
	}
      否则 如果 (p->uid != uid)
	继续;
      字符 status = ' ';
      如果 (p->process_state & PID_STOPPED)
	status = 'S';
      否则 如果 (p->process_state & PID_TTYIN)
	status = 'I';
      否则 如果 (p->process_state & PID_TTYOU)
	status = 'O';

      如果 (p->ppid)
	{
	  字符 *s;
	  pname[0] = '\0';
	  strncat (pname, p->progname_long, NT_MAX_PATH);
	  s = strchr (pname, '\0') - 4;
	  如果 (s > pname && strcasecmp (s, ".exe") == 0)
	    *s = '\0';
	  如果 (p->process_state & PID_EXITED || (p->exitcode & ~0xffff))
	    strcat (pname, " <defunct>");
	}
      否则 如果 (query == CW_GETPINFO_FULL)
	{
	  HANDLE h;
	  NTSTATUS status;
	  宽字符 *win32path = NULL;
	  FILETIME ct, et, kt, ut;

	  ucbuf.spii.ProcessId = (PVOID) (ULONG_PTR) p->dwProcessId;
	  ucbuf.spii.ImageName.Length = 0;
	  ucbuf.spii.ImageName.MaximumLength = NT_MAX_PATH * 大小 (WCHAR);
	  ucbuf.spii.ImageName.Buffer = ucbuf.buf;
	  status = NtQuerySystemInformation (SystemProcessIdInformation,
					     &ucbuf.spii, 大小 ucbuf.spii,
					     NULL);
	  如果 (NT_SUCCESS (status))
	    {
	      如果 (ucbuf.spii.ImageName.Length)
		ucbuf.spii.ImageName.Buffer[ucbuf.spii.ImageName.Length
				      / 大小 (WCHAR)] = L'\0';
	      win32path = ucbuf.spii.ImageName.Buffer;
	    }
	  如果 (win32path)
	    {
	      /* Call CW_MAP_DRIVE_MAP to convert native NT device paths to
	         an ordinary Win32 path.  The returned pointer points into
		 the incoming buffer given as third argument. */
	      如果 (win32path[0] == L'\\')
		win32path = (宽字符 *) rywin_internal (CW_MAP_DRIVE_MAP,
							 drive_map, win32path);
	      wcstombs (pname, win32path, 大小 pname);
	    }
	  否则
	    strcpy (pname, p->dwProcessId == 4 ? "System" : "*** unknown ***");

	  h = OpenProcess (PROCESS_QUERY_LIMITED_INFORMATION, FALSE,
			   p->dwProcessId);
	  如果 (h)
	    {
	      如果 (GetProcessTimes (h, &ct, &et, &kt, &ut))
		p->start_time = 转时间 (&ct);
	      CloseHandle (h);
	    }
	  /* Default to boot time when process start time inaccessible, 0, -1 */
	  如果 (!h || 0 == p->start_time || -1 == p->start_time)
	    {
	      p->start_time = boot_time;
	    }
	}

      字符 uname[128];
      字符 ttyname[9];
      字符 *cmdline = NULL;

      如果 (fflag)
	{
	  结构体 passwd *pw;

	  如果 ((pw = getpwuid (p->version >= EXTERNAL_PINFO_VERSION_32_BIT ?
			      p->uid32 : p->uid)))
	    strcpy (uname, pw->pw_name);
	  否则
	    sprintf (uname, "%u", (无符号)
		     (p->version >= EXTERNAL_PINFO_VERSION_32_BIT ?
		      p->uid32 : p->uid));

	  cmdline = (字符 *) rywin_internal (CW_CMDLINE_ALLOC, p->pid);
	  如果 (cmdline) /* Replace \0 with spaces */
	    {
	      字符 *p = cmdline;
	      当 (p && *p)
		如果 ((p = strchr (p, '\0')))
		  *p++ = ' ';
	    }
	}

      如果 (sflag)
	{
	  snprintf (output_buffer, 大小 output_buffer, sfmt,
		    p->pid, 终端名 (p->ctty, ttyname), 开始时间 (p), pname);
	}
      否则 如果 (fflag)
	{
	  snprintf (output_buffer, 大小 output_buffer, ffmt,
		    uname, p->pid, p->ppid, 终端名 (p->ctty, ttyname),
		    开始时间 (p), cmdline ?: pname);
	  free (cmdline);
	}
      否则 如果 (lflag)
	snprintf (output_buffer, 大小 output_buffer, lfmt,
		  status, p->pid, p->ppid, p->pgid,
		  p->dwProcessId, 终端名 (p->ctty, ttyname),
		  p->version >= EXTERNAL_PINFO_VERSION_32_BIT
		  ? p->uid32 : p->uid,
		  开始时间 (p), pname);
      打印进程 (output_buffer, width);
    }
  如果 (drive_map)
    rywin_internal (CW_FREE_DRIVE_MAP, drive_map);
  (空) rywin_internal (CW_UNLOCK_PINFO);

  返回 found_proc_id ? 0 : 1;
}
