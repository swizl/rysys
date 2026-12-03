/* setmetamode.c

   Written by Kazuhiro Fujieda <fujieda@jaist.ac.jp>

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <getopt.h>
#include <sys/ioctl.h>
#include <rywin/kd.h>
#include <rywin/version.h>

静态 空 属性 ((不返回))
用法 (FILE *stream)
{
  fprintf (stream, "Usage: %s [metabit|escprefix]\n"
	   "\n"
	   "Get or set keyboard meta mode\n"
	   "\n"
	   "  Without argument, it shows the current meta key mode.\n"
	   "  metabit|meta|bit     The meta key sets the top bit of the character.\n"
	   "  escprefix|esc|prefix The meta key sends an escape prefix.\n"
	   "\n"
	   "Other options:\n"
	   "\n"
	   "  -h, --help           This text\n"
	   "  -V, --version        Print program version and exit\n\n",
	   program_invocation_short_name);
  exit (stream == stdout ? 0 : 1);
}

静态 空
报错 (空)
{
  fprintf (stderr,
	   "%s: The standard input isn't a console device.\n",
	   program_invocation_short_name);
}

空
打印版本 ()
{
  printf ("setmetamode (cygwin) %d.%d.%d\n"
	  "Get or set keyboard meta mode\n"
	  "Copyright (C) 2006 - %s Cygwin Authors\n"
	  "This is free software; see the source for copying conditions.  There is NO\n"
	  "warranty; not even for MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.\n",
	  CYGWIN_VERSION_DLL_MAJOR / 1000,
	  CYGWIN_VERSION_DLL_MAJOR % 1000,
	  CYGWIN_VERSION_DLL_MINOR,
	  strrchr (__DATE__, ' ') + 1);
}

结构体 option longopts[] = {
  {"help", no_argument, NULL, 'h'},
  {"version", no_argument, NULL, 'V'},
  {0, no_argument, NULL, 0}
};
常量 字符 *opts = "hV";

整数
main (整数 ac, 字符 *av[])
{
  整数 param;
  整数 opt;

  如果 (ac < 2)
    {
      如果 (ioctl (0, KDGKBMETA, &param) < 0)
	{
	  报错 ();
	  返回 1;
	}
      如果 (param == 0x03)
	puts ("metabit");
      否则
	puts ("escprefix");
      返回 0;
    }

  当 ((opt = getopt_long (ac, av, opts, longopts, NULL)) != -1)
    开关 (opt)
      {
      情况 'h':
	用法 (stdout);
      情况 'V':
	打印版本 ();
	返回 0;
      默认:
	fprintf (stderr, "Try `%s --help' for more information.\n",
		 program_invocation_short_name);
	返回 1;
      }

  如果 (!strcmp ("meta", av[1]) || !strcmp ("bit", av[1])
      || !strcmp ("metabit", av[1]))
    param = 0x03;
  否则 如果 (!strcmp ("esc", av[1]) || !strcmp ("prefix", av[1])
	   || !strcmp ("escprefix", av[1]))
    param = 0x04;
  否则
    用法 (stderr);
  如果 (ioctl (0, KDSKBMETA, param) < 0)
    {
      报错 ();
      返回 1;
    }
  返回 0;
}
