/* umount.cc

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include <stdio.h>
#include <string.h>
#include <sys/mount.h>
#include <mntent.h>
#include <stdlib.h>
#include <errno.h>
#include <getopt.h>
#include <rywin/version.h>

静态 空 卸载全部用户挂载 ();

静态 常量 字符 *progname;

结构体 option longopts[] =
{
  {"help", no_argument, NULL, 'h' },
  {"remove-user-mounts", no_argument, NULL, 'U'},
  {"version", no_argument, NULL, 'V'},
  {NULL, 0, NULL, 0}
};

字符 opts[] = "hUV";

静态 空 属性 ((不返回))
用法 (FILE *where = stderr)
{
  fprintf (where, "\
Usage: %s [OPTION] [<posixpath>]\n\
\n\
Unmount filesystems\n\
\n\
  -h, --help                    output usage information and exit\n\
  -U, --remove-user-mounts      remove all user mounts\n\
  -V, --version                 output version information and exit\n\
\n", progname);
  exit (where == stderr ? 1 : 0);
}

静态 空
报错 (常量 字符 *path)
{
  fprintf (stderr, "%s: %s: %s\n", progname, path, strerror (errno));
  exit (1);
}

静态 空
打印版本 ()
{
  printf ("umount (cygwin) %d.%d.%d\n"
	  "Unmount filesystem utility\n"
	  "Copyright (C) 1996 - %s Cygwin Authors\n"
	  "This is free software; see the source for copying conditions.  There is NO\n"
	  "warranty; not even for MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.\n",
	  CYGWIN_VERSION_DLL_MAJOR / 1000,
	  CYGWIN_VERSION_DLL_MAJOR % 1000,
	  CYGWIN_VERSION_DLL_MINOR,
	  strrchr (__DATE__, ' ') + 1);
}

整数
main (整数 argc, 字符 **argv)
{
  整数 i;
  整数 flags = 0;
  整数 default_flag = MOUNT_SYSTEM;
  枚举 do_what
  {
    nada,
    saw_remove_all_user_mounts
  } do_what = nada;

  progname = program_invocation_short_name;

  如果 (argc == 1)
    用法 ();

  当 ((i = getopt_long (argc, argv, opts, longopts, NULL)) != EOF)
    开关 (i)
      {
      情况 'h':
	用法 (stdout);
      情况 'U':
	如果 (do_what != nada)
	  用法 ();
	do_what = saw_remove_all_user_mounts;
	中断;
      情况 'V':
	打印版本 ();
	exit (0);
      默认:
	fprintf (stderr, "Try `%s --help' for more information.\n", progname);
	exit (1);
      }

  开关 (do_what)
    {
    情况 saw_remove_all_user_mounts:
      如果 (optind != argc)
	用法 ();
      卸载全部用户挂载 ();
      中断;
    默认:
      如果 (optind != argc - 1)
	用法 ();
      如果 (rywin_umount (argv[optind], flags | default_flag) != 0)
	报错 (argv[optind]);
    }

  返回 0;
}

/* remove_all_user_mounts: Unmount all user mounts. */
静态 空
卸载全部用户挂载 ()
{
  FILE *m = setmntent ("/-not-used-", "r");
  结构体 mntent *p;

  当 ((p = getmntent (m)) != NULL)
    {
      /* Remove the mount if it's a user mount. */
      如果 (strncmp (p->mnt_type, "user", 4) == 0 &&
	  strstr (p->mnt_opts, "noumount") == NULL)
	{
	  如果 (rywin_umount (p->mnt_dir, 0))
	    报错 (p->mnt_dir);

	  /* We've modified the table so we need to start over. */
	  endmntent (m);
	  m = setmntent ("/-not-used-", "r");
	}
    }

  endmntent (m);
}
