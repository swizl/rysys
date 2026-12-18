/* kill.cc

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include <stdio.h>
#include <stdlib.h>
#include <signal.h>
#include <string.h>
#include <time.h>
#include <errno.h>
#include <windows.h>
#include <sys/cygwin.h>
#include <rywin/version.h>
#include <getopt.h>
#include <limits.h>
#include <rywin/exit_process.h>

#ifdef __日月_musl运行库__
/* winsup strsig.cc 提供，DLL 导出；musl 头不声明。 */
extern "C" int strtosigno (const char *);
#endif

静态 字符 *prog_name;

静态 结构体 option longopts[] =
{
  {"help", no_argument, NULL, 'h' },
  {"list", optional_argument, NULL, 'l'},
  {"force", no_argument, NULL, 'f'},
  {"signal", required_argument, NULL, 's'},
  {"table", no_argument, NULL, 'L'},
  {"winpid", no_argument, NULL, 'W'},
  {"version", no_argument, NULL, 'V'},
  {NULL, 0, NULL, 0}
};

静态 字符 opts[] = "hl::fs:LWV";

静态 空 属性 ((不返回))
用法 (FILE *where = stderr)
{
  fprintf (where , ""
	"Usage: %1$s [-fW] [-signal] [-s signal] pid1 [pid2 ...]\n"
	"       %1$s -l [signal] | -L\n"
	"\n"
	"Send signals to processes\n"
	"\n"
	" -f, --force     force, using win32 interface if necessary\n"
	" -l, --list      print a list of signal names\n"
	" -L, --table     print a formatted table of signal names\n"
	" -s, --signal    send signal (use %1$s --list for a list)\n"
	" -W, --winpid    specified pids are windows PIDs, not Cygwin PIDs\n"
	"                 (use with extreme caution!)\n"
	" -h, --help      output usage information and exit\n"
	" -V, --version   output version information and exit\n"
	"\n", prog_name);
  exit (where == stderr ? 1 : 0);
}

静态 空
打印版本 ()
{
  printf ("kill (cygwin) %d.%d.%d\n"
	  "Process Signaller\n"
	  "Copyright (C) 1996 - %s Cygwin Authors\n"
	  "This is free software; see the source for copying conditions.  There is NO\n"
	  "warranty; not even for MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.\n",
	  CYGWIN_VERSION_DLL_MAJOR / 1000,
	  CYGWIN_VERSION_DLL_MAJOR % 1000,
	  CYGWIN_VERSION_DLL_MINOR,
	  strrchr (__DATE__, ' ') + 1);
  exit (0);
}

静态 常量 字符 *
取信号名 (整数 signo)
{
  静态 字符 sigbuf[32];

  如果 (signo > 0 && signo < SIGRTMIN)
    返回 sys_sigabbrev[signo];
  如果 (signo <= SIGRTMAX)
    {
      snprintf (sigbuf, 大小 sigbuf, "SIGRT%d", signo - SIGRTMIN);
      返回 sigbuf;
    }
  静态 字符 buf[大小 ("Unknown signal") + 32];
  sprintf (buf, "Unknown signal %d", signo);
  返回 buf;
}

静态 整数
解析实时信号 (常量 字符 *sig)
{
  布尔类型 neg = 假;
  字符 *endp = NULL;
  整数 signo;

  sig += 5;
  如果 (!strcmp (sig, "MIN"))
    返回 SIGRTMIN;
  如果 (!strcmp (sig, "MAX"))
    返回 SIGRTMAX;
  如果 (!strncmp (sig, "MIN+", 4))
    sig += 4;
  否则 如果 (!strncmp (sig, "MAX-", 4))
    {
      sig += 4;
      neg = 真;
    }
  signo = strtoul (sig, &endp, 10);
  如果 (!endp || *endp)
    返回 0;
  如果 (neg)
    signo = SIGRTMAX - signo;
  否则
    signo = SIGRTMIN + signo;
  如果 (signo < SIGRTMIN || signo > SIGRTMAX)
    返回 0;
  返回 signo;
}

静态 整数
取信号 (常量 字符 *in_sig)
{
  常量 字符 *sig;
  字符 buf[80];
  整数 intsig;

  如果 (strncmp (in_sig, "SIG", 3) == 0)
    sig = in_sig;
  否则
    {
      sprintf (buf, "SIG%-.20s", in_sig);
      sig = buf;
    }
  如果 (!strncmp (sig, "SIGRT", 5))
    intsig = 解析实时信号 (sig);
  否则
    intsig = strtosigno (sig) ?: atoi (in_sig);
  字符 *p;
  如果 (!intsig && (strcmp (sig, "SIG0") != 0 && (strtol (in_sig, &p, 10) != 0 || *p)))
    intsig = -1;
  返回 intsig;
}

静态 空
检查未知信号 (整数 sig, 常量 字符 *sigstr)
{
  如果 (sig < 0 || sig > NSIG)
    {
      fprintf (stderr, "%1$s: unknown signal: %2$s\n"
		       "Try `%1$s --help' for more information.\n",
	       prog_name, sigstr);
      exit (1);
    }
}

静态 空
检查信号 (常量 字符 *in_sig)
{
  整数 sig = 取信号 (in_sig);
  检查未知信号 (sig, in_sig);
  如果 (sig && atoi (in_sig) == sig)
    puts (取信号名 (sig) + 3);
  否则
    printf ("%d\n", sig);
  exit (0);
}

静态 空
列出信号 ()
{
  整数 chars = 0;

  循环 (整数 sig = 1; sig < SIGRTMIN; sig++)
    {
      chars += printf ("%s ", 取信号名 (sig) + 3);
      如果 (chars > 72)
	{
	  puts ("");
	  chars = 0;
	}
      开关 (sig)
	{
	情况 SIGABRT:
	  chars += printf ("%s ", "IOT");
	  中断;
	情况 SIGCHLD:
	  chars += printf ("%s ", "CLD");
	  中断;
	情况 SIGIO:
	  chars += printf ("%s ", "POLL");
	  中断;
	情况 SIGPWR:
	  chars += printf ("%s ", "LOST");
	  中断;
	}
      如果 (chars > 70)
	{
	  puts ("");
	  chars = 0;
	}
    }
  fputs ("RT<N> RTMIN+<N> RTMAX-<N>\n", stdout);
  exit (0);
}

静态 空
打印信号表 ()
{
  整数 chars = 0;

  循环 (整数 sig = 1; sig < SIGRTMIN; sig++)
    {
      chars += printf ("%2d %-7s ", sig, 取信号名 (sig) + 3);
      如果 (chars > 70)
	{
	  puts ("");
	  chars = 0;
	}
      开关 (sig)
	{
	情况 SIGABRT:
	  chars += printf ("%2d %-7s ", sig, "IOT");
	  中断;
	情况 SIGCHLD:
	  chars += printf ("%2d %-7s ", sig, "CLD");
	  中断;
	情况 SIGIO:
	  chars += printf ("%2d %-7s ", sig, "POLL");
	  中断;
	情况 SIGPWR:
	  chars += printf ("%2d %-7s ", sig, "LOST");
	  中断;
	}
      如果 (chars > 70)
	{
	  puts ("");
	  chars = 0;
	}
    }
  fputs ("32 RTMIN   64 RTMAX\n", stdout);
  exit (0);
}

静态 空
取调试权限 (空)
{
  HANDLE tok;
  LUID luid;
  TOKEN_PRIVILEGES tkp;

  如果 (!OpenProcessToken (GetCurrentProcess (),
			 TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &tok))
    返回;

  如果 (!LookupPrivilegeValue (NULL, SE_DEBUG_NAME, &luid))
    {
      CloseHandle (tok);
      返回;
    }

  tkp.PrivilegeCount = 1;
  tkp.Privileges[0].Luid = luid;
  tkp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;

  AdjustTokenPrivileges (tok, FALSE, &tkp, 大小 tkp, NULL, NULL);

  CloseHandle (tok);
}

静态 空
强制终止 (pid_t pid, DWORD winpid, 整数 sig, 整数 wait)
{
  DWORD dwpid;

  /* try to acquire SeDebugPrivilege */
  取调试权限();

  如果 (!winpid)
    {
      external_pinfo *p = (external_pinfo *)
			  rywin_internal (CW_GETPINFO_FULL, pid);
      如果 (!p)
	{
	  fprintf (stderr, "%s: %d: No such process\n", prog_name, pid);
	  返回;
	}
      dwpid = p->dwProcessId;
    }
  否则
    /* pid is used for printing only after this point */
    pid = dwpid = winpid;

  HANDLE h = OpenProcess (PROCESS_TERMINATE, FALSE, dwpid);
  如果 (!h)
    {
      如果 (!wait || GetLastError () != ERROR_INVALID_PARAMETER)
	fprintf (stderr, "%s: couldn't open pid %u\n",
		 prog_name, (无符号 整数) dwpid);
      返回;
    }
  如果 (!wait || WaitForSingleObject (h, 200) != WAIT_OBJECT_0)
    {
      HANDLE cur = GetCurrentProcess (), h2;
      /* duplicate handle with access rights required for exit_process_tree() */
      如果 (DuplicateHandle (cur, h, cur, &h2, PROCESS_CREATE_THREAD |
			      PROCESS_QUERY_INFORMATION |
			      PROCESS_VM_OPERATION |
			      PROCESS_VM_WRITE | PROCESS_VM_READ |
			      PROCESS_TERMINATE, FALSE, 0))
      {
        CloseHandle(h);
        h = h2;
      }
      exit_process_tree (h, 128 + sig);
    }
  CloseHandle (h);
}

整数
main (整数 argc, 字符 **argv)
{
  整数 sig = SIGTERM;
  整数 force = 0;
  整数 winpids = 0;
  整数 ret = 0;
  字符 *gotasig = NULL;

  prog_name = program_invocation_short_name;

  如果 (argc == 1)
    用法 ();

  opterr = 0;

  字符 *p;

  循环 (;;)
    {
      整数 ch;
      字符 **av = argv + optind;
      如果 ((ch = getopt_long (argc, argv, opts, longopts, NULL)) == EOF)
	中断;
      开关 (ch)
	{
	情况 's':
	  gotasig = optarg;
	  sig = 取信号 (gotasig);
	  中断;
	情况 'l':
	  如果 (!optarg)
	    {
	      optarg = argv[optind];
	      如果 (optarg)
		{
		  optind++;
		  optreset = 1;
		}
	    }
	  如果 (argv[optind])
	    用法 ();
	  如果 (optarg)
	    检查信号 (optarg);
	  否则
	    列出信号 ();
	  中断;
	情况 'L':
	  打印信号表 ();
	  中断;
	情况 'f':
	  force = 1;
	  中断;
	情况 'W':
	  winpids = 1;
	  中断;
	情况 'h':
	  用法 (stdout);
	  中断;
	情况 'V':
	  打印版本 ();
	  中断;
	情况 '?':
	  如果 (gotasig) /* this is a negative pid, go ahead */
	    {
	      --optind;
	      跳转 out;
	    }
	  optreset = 1;
	  optind = 1 + av - argv;
	  gotasig = *av + 1;
	  sig = 取信号 (gotasig);
	  中断;
	默认:
	  用法 ();
	  中断;
	}
    }

out:
  检查未知信号 (sig, gotasig);

  argv += optind;
  如果 (*argv == 0)
    {
      fprintf (stderr, "%s: not enough arguments\n", prog_name);
      返回 1;
    }
  循环 (长整型 长整型 整数 pid = 0; *argv != NULL; argv++)
    {
      DWORD dwpid = 0;

      pid = strtoll (*argv, &p, 10);
      /* INT_MIN <= pid <= INT_MAX.  -f only takes positive pids. */
      如果 (*p != '\0' || pid < (force ? 1 : INT_MIN) || pid > INT_MAX)
	{
	  fprintf (stderr, "%s: illegal pid: %s\n", prog_name, *argv);
	  ret = 1;
	  继续;
	}
      如果 (winpids)
	{
	  dwpid = pid;
	  pid = (pid_t) rywin_internal (CW_WINPID_TO_CYGWIN_PID, dwpid);
	}
      如果 (kill ((pid_t) pid, sig) == 0)
	{
	  如果 (force)
	    强制终止 ((pid_t) pid, dwpid, sig, 1);
	}
      否则 如果 (force)
	强制终止 ((pid_t) pid, dwpid, sig, 0);
      否则
	{
	  字符 buf[1000];
	  sprintf (buf, "%s: %lld", prog_name, dwpid ?: pid);
	  perror (buf);
	  ret = 1;
	}
    }
  返回 ret;
}

