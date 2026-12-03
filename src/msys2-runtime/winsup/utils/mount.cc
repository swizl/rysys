/* mount.cc

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include <stdio.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <mntent.h>
#include <windows.h>
#include <sys/cygwin.h>
#include <rywin/version.h>
#include <stdlib.h>
#include <unistd.h>
#include <getopt.h>
#include <dirent.h>
#include "path.h"

#include <errno.h>

#define NT_MAX_PATH 32768

#define EXEC_FLAGS (MOUNT_EXEC | MOUNT_NOTEXEC | MOUNT_CYGWIN_EXEC)

静态 空 输出挂载条目 (空);
静态 空 显示挂载 (空);
静态 空 显示cygdrive信息 (空);
静态 空 修改cygdrive前缀 (常量 字符 *new_prefix, 整数 flags);
静态 整数 挂载已存在 (常量 字符 *posix_path, 整数 flags);

// static short create_missing_dirs = FALSE;
静态 布尔类型 force = 假;

静态 常量 字符 *progname;

静态 空
报错 (常量 字符 *path)
{
  fprintf (stderr, "%s: %s: %s\n", progname, path,
	   (errno == EMFILE) ? "Too many mount entries" : strerror (errno));
  exit (1);
}

/* FIXME: do_mount should also print a warning message if the dev arg
   is a non-existent Win32 path. */

静态 空
执行挂载 (常量 字符 *dev, 常量 字符 *where, 整数 flags)
{
  结构体 stat statbuf;
  整数 statres;

  statres = stat (where, &statbuf);

#if 0
  如果 (statres == -1)
    {
      /* FIXME: this'll fail if mount dir is missing any parent dirs */
      如果 (create_missing_dirs == TRUE)
	{
	  如果 (mkdir (where, 0755) == -1)
	    fprintf (stderr, "Warning: unable to create %s!\n", where);
	  否则
	    statres = 0; /* Pretend stat succeeded if we could mkdir. */
	}
    }
#endif

  如果 (statres == -1)
    {
      如果 (!force)
	fprintf (stderr, "%s: warning - %s does not exist.\n", progname, where);
    }
  否则 如果 (!(statbuf.st_mode & S_IFDIR))
    {
      如果 (!force)
	fprintf (stderr, "%s: warning: %s is not a directory.\n",
		 progname, where);
    }

  如果 (!force && !(flags & (EXEC_FLAGS | MOUNT_BIND)) && strlen (dev))
    {
      字符 devtmp[1 + 2 * strlen (dev)];
      strcpy (devtmp, dev);
      字符 c = strchr (devtmp, '\0')[-1];
      如果 (c == '/' || c == '\\')
	strcat (devtmp, ".");
      /* Use a curious property of Windows which allows the use of \.. even
	 on non-directory paths. */
      循环 (常量 字符 *p = dev; (p = strpbrk (p, "/\\")); p++)
	strcat (devtmp, "\\..");
      strcat (devtmp, "\\");
      如果 (GetDriveType (devtmp) == DRIVE_REMOTE)
	{
	  fprintf (stderr,
      "%s: defaulting to 'notexec' mount option for speed since native path\n"
      "%*creferences a remote share.  Use '-f' option to override.\n",
		   progname, (整数) strlen(progname) + 2, ' ');
	  flags |= MOUNT_NOTEXEC;
	}
    }

  如果 (mount (dev, where, flags))
    报错 (where);
}

静态 空
读取fstab (布尔类型 user)
{
  字符 path[PATH_MAX];
  字符 buf[65536];
  mnt_t *m = mount_table + max_mount_entry;

  strcpy (path, "/etc/fstab");
  如果 (user)
    {
      strcat (path, ".d/");
      strcat (path, getlogin ());
    }
  FILE *fh = fopen (path, "rt");
  如果 (!fh)
    返回;
  当 (fgets (buf, 65536, fh))
    {
      字符 *c = strrchr (buf, '\n');
      如果 (c)
      	*c = '\0';
      如果 (解析fstab行 (m, buf, user))
	++m;
    }
  max_mount_entry = m - mount_table;
  fclose (fh);
}

静态 空
从fstab挂载 (常量 字符 *where)
{
  force = 真;
  /* Read fstab entries. */
  读取fstab (假);
  读取fstab (真);
  /* Loop through fstab entries and see if it matches `where'.  If `where'
     is NULL, all entries match. */
  布尔类型 exists = 假;
  循环 (mnt_t *m = mount_table; m - mount_table < max_mount_entry; ++m)
    如果 (!where || !strcmp (where, m->posix))
      {
	如果 (m->flags & MOUNT_CYGDRIVE)
	  {
	    /* Get the cygdrive info */
	    字符 user[MAX_PATH];
	    字符 system[MAX_PATH];
	    字符 user_flags[MAX_PATH];
	    字符 system_flags[MAX_PATH];

	    exists = 真;
	    rywin_internal (CW_GET_CYGDRIVE_INFO, user, system, user_flags,
			     system_flags);
	    如果 ((*user && strcmp (user, m->posix) != 0)
		|| (*system && strcmp (system, m->posix) != 0))
	      如果 (mount (NULL, m->posix, m->flags))
		报错 (m->posix);
	  }
	否则
	  {
	    exists = 真;
	    /* Compare with existing mount table.  If the entry doesn't exist,
	       mount it. */
	    FILE *mt = setmntent ("/-not-used-", "r");
	    结构体 mntent *p;

	    当 ((p = getmntent (mt)) != NULL)
	      如果 (!strcmp (m->posix, p->mnt_dir))
		中断;
	    如果 (!p)
	      执行挂载 (m->native, m->posix, m->flags);
	    endmntent (mt);
	    如果 (where)
	      中断;
	  }
      }
  如果 (!exists && where)
    fprintf (stderr,
	     "%s: can't find %s in /etc/fstab or in /etc/fstab.d/$USER\n",
	     progname, where);
}

静态 结构体 option longopts[] =
{
  {"all", no_argument, NULL, 'a'},
  {"change-cygdrive-prefix", no_argument, NULL, 'c'},
  {"force", no_argument, NULL, 'f'},
  {"help", no_argument, NULL, 'h' },
  {"mount-entries", no_argument, NULL, 'm'},
  {"options", required_argument, NULL, 'o'},
  {"show-cygdrive-prefix", no_argument, NULL, 'p'},
  {"version", no_argument, NULL, 'V'},
  {NULL, 0, NULL, 0}
};

静态 字符 opts[] = "acfhmpVo:";

静态 空 属性 ((不返回))
用法 (FILE *where = stderr)
{
  字符 *options;

  fprintf (where, "Usage: %1$s [OPTION] [<win32path> <posixpath>]\n\
       %1$s -a\n\
       %1$s <posixpath>\n\
\n\
Display information about mounted filesystems, or mount a filesystem\n\
\n\
  -a, --all                     mount all filesystems mentioned in fstab\n\
  -c, --change-cygdrive-prefix  change the cygdrive path prefix to <posixpath>\n\
  -f, --force                   force mount, don't warn about missing mount\n\
				point directories\n\
  -h, --help                    output usage information and exit\n\
  -m, --mount-entries           write fstab entries to replicate mount points\n\
				and cygdrive prefixes\n\
  -o, --options X[,X...]	specify mount options\n\
  -p, --show-cygdrive-prefix    show user and/or system cygdrive path prefix\n\
  -V, --version                 output version information and exit\n\n",
  progname);
  如果 (!rywin_internal (CW_LST_MNT_OPTS, &options))
    fprintf (where, "Valid options are: %s\n\n", options);
  exit (where == stderr ? 1 : 0);
}

静态 空
打印版本 ()
{
  printf ("mount (cygwin) %d.%d.%d\n"
	  "Mount filesystem utility\n"
	  "Copyright (C) 1996 - %s Cygwin Authors\n"
	  "This is free software; see the source for copying conditions.  There is NO\n"
	  "warranty; not even for MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.\n",
	  CYGWIN_VERSION_DLL_MAJOR / 1000,
	  CYGWIN_VERSION_DLL_MAJOR % 1000,
	  CYGWIN_VERSION_DLL_MINOR,
	  strrchr (__DATE__, ' ') + 1);
}

静态 字符 *
拼接三段 (字符 *a, 常量 字符 *b, 常量 字符 *c)
{
  size_t totlen = strlen (a) + strlen (b) + strlen (c) + 1;
  a = (字符 *) realloc (a, totlen);
  返回 strcat (strcat (a, b), c);
}

整数
main (整数 argc, 字符 **argv)
{
  整数 i;
  整数 flags = 0;
  字符 *options = strdup ("");
  枚举 do_what
  {
    nada,
    saw_change_cygdrive_prefix,
    saw_show_cygdrive_prefix,
    saw_mount_commands,
    saw_mount_all,
  } do_what = nada;

  progname = program_invocation_short_name;

  如果 (argc == 1)
    {
      显示挂载 ();
      exit (0);
    }

  当 ((i = getopt_long (argc, argv, opts, longopts, NULL)) != EOF)
    开关 (i)
      {
      情况 'a':
	如果 (do_what == nada)
	  do_what = saw_mount_all;
	否则
	  用法 ();
	中断;
      情况 'c':
	如果 (do_what == nada)
	  do_what = saw_change_cygdrive_prefix;
	否则
	  用法 ();
	中断;
      情况 'f':
	force = 真;
	中断;
      情况 'h':
	用法 (stdout);
	中断;
      情况 'm':
	如果 (do_what == nada)
	  do_what = saw_mount_commands;
	否则
	  用法 ();
	中断;
      情况 'o':
	如果 (do_what == saw_mount_all)
	  用法 ();
	否则 如果 (*options)
	  options = 拼接三段 (options, ",", optarg);
	否则
	  options = strdup (optarg);
	中断;
      情况 'p':
	如果 (do_what == nada)
	  do_what = saw_show_cygdrive_prefix;
	否则
	  用法 ();
	中断;
      情况 'V':
	打印版本 ();
	返回 0;
	中断;
      默认:
	fprintf (stderr, "Try `%s --help' for more information.\n", progname);
	返回 1;
      }

  如果 (rywin_internal (CW_CVT_MNT_OPTS, &options, &flags))
    {
      fprintf (stderr, "%s: invalid option - '%s'\n", progname, options);
      exit (1);
    }

  如果 (flags & MOUNT_NOTEXEC && flags & (MOUNT_EXEC | MOUNT_CYGWIN_EXEC))
    {
      fprintf (stderr, "%s: invalid combination of executable options\n",
	       progname);
      exit (1);
    }

  rywin_internal (CW_SET_DOS_FILE_WARNING, 假);

  argc--;
  开关 (do_what)
    {
    情况 saw_change_cygdrive_prefix:
      如果 (optind != argc)
	用法 ();
      修改cygdrive前缀 (argv[optind], flags);
      中断;
    情况 saw_show_cygdrive_prefix:
      如果 (optind <= argc)
	用法 ();
      显示cygdrive信息 ();
      中断;
    情况 saw_mount_commands:
      如果 (optind <= argc)
	用法 ();
      输出挂载条目 ();
      中断;
    情况 saw_mount_all:
      如果 (optind <= argc)
	用法 ();
      从fstab挂载 (NULL);
      中断;
    默认:
      如果 (optind == argc)
	从fstab挂载 (argv[optind]);
      否则 如果 (optind != (argc - 1))
	{
	  fprintf (stderr, "%s: too many arguments\n", progname);
	  用法 ();
	}
      否则 如果 (force || !挂载已存在 (argv[optind + 1], flags))
	执行挂载 (argv[optind], argv[optind + 1], flags);
      否则
	{
	  errno = EBUSY;
	  报错 (argv[optind + 1]);
	}
    }

  /* NOTREACHED */
  返回 0;
}

静态 字符 *
转换空格 (字符 *tgt, 常量 字符 *src)
{
  字符 *tp, *spacep;
  常量 字符 *sp;

  tp = tgt;
  循环 (sp = src; (spacep = strchr (sp, ' ')); sp = spacep + 1)
    {
      tp = stpncpy (tp, sp, spacep - sp);
      tp = stpcpy (tp, "\\040");
    }
  stpcpy (tp, sp);
  返回 tgt;
}

静态 空
输出挂载条目 (空)
{
  FILE *m = setmntent ("/-not-used-", "r");
  结构体 mntent *p;
  常量 字符 *format_mnt = "%s %s %s %s 0 0\n";
  常量 字符 *format_cyg = "none %s cygdrive %s 0 0\n";

  // write fstab entries for normal mount points
  当 ((p = getmntent (m)) != NULL)
    // Only list non-cygdrives and non-automounts
    如果 (!strstr (p->mnt_opts, ",noumount") && !strstr (p->mnt_opts, ",auto"))
      {
	字符 fsname[NT_MAX_PATH], dirname[NT_MAX_PATH];
	/* Drop the "bind" option since it can't be reverted. */
	字符 *c = strstr (p->mnt_opts, ",bind");
	如果 (c)
	  memmove (c, c + 5, strlen (c + 5) + 1);
	printf (format_mnt, 转换空格 (fsname, p->mnt_fsname),
			    转换空格 (dirname, p->mnt_dir),
			    p->mnt_type, p->mnt_opts);
      }
  endmntent (m);

  // write fstab entry for cygdrive prefix
  m = setmntent ("/-not-used-", "r");
  当 ((p = getmntent (m)) != NULL)
    {
      字符 *noumount;
      如果 ((noumount = strstr (p->mnt_opts, ",noumount")))
	{
	  字符 dirname[NT_MAX_PATH];
	  字符 opts[strlen (p->mnt_opts) + 1];

	  转换空格 (dirname, p->mnt_dir);
	  // remove trailing slash
	  字符 *ls = strrchr (dirname, '/');
	  如果 (ls)
	    {
	      // last slash == leading slash?  cygdrive prefix == "/"
	      如果 (ls == dirname)
		++ls;
	      *ls = '\0';
	    }
	  *stpncpy (opts, p->mnt_opts, noumount - p->mnt_opts) = '\0';
	  printf (format_cyg, dirname, opts);
	  中断;
	}
    }
  endmntent (m);

  exit(0);
}

静态 空
显示挂载 (空)
{
  FILE *m = setmntent ("/-not-used-", "r");
  结构体 mntent *p;
  常量 字符 *format = "%s on %s type %s (%s)\n";

  // printf (format, "Device", "Directory", "Type", "Flags");
  当 ((p = getmntent (m)) != NULL)
    printf (format, p->mnt_fsname, p->mnt_dir, p->mnt_type, p->mnt_opts);
  endmntent (m);
}

/* Return 1 if mountpoint from the same registry area is already in
   mount table.  Otherwise return 0. */
静态 整数
挂载已存在 (常量 字符 *posix_path, 整数 flags)
{
  整数 found_matching = 0;

  FILE *m = setmntent ("/-not-used-", "r");
  结构体 mntent *p;

  当 ((p = getmntent (m)) != NULL)
    {
      /* if the paths match, and they're both the same type of mount. */
      如果 (strcmp (p->mnt_dir, posix_path) == 0)
	{
	  如果 (p->mnt_type[0] == 'u')
	    {
	      如果 (!(flags & MOUNT_SYSTEM)) /* both current_user */
		found_matching = 1;
	      否则
		fprintf (stderr,
			 "%s: warning: system mount point of '%s' "
			 "will always be masked by user mount.\n",
			 progname, posix_path);
	      中断;
	    }
	  否则 如果 (p->mnt_type[0] == 's')
	    {
	      如果 (flags & MOUNT_SYSTEM) /* both system */
		found_matching = 1;
	      否则
		fprintf (stderr,
			 "%s: warning: user mount point of '%s' "
			 "masks system mount.\n", progname, posix_path);
	      中断;
	    }
	  否则
	    {
	      fprintf (stderr, "%s: warning: couldn't determine mount type.\n",
		       progname);
	      中断;
	    }
	}
    }
  endmntent (m);

  返回 found_matching;
}

/* change_cygdrive_prefix: Change the cygdrive prefix */
静态 空
修改cygdrive前缀 (常量 字符 *new_prefix, 整数 flags)
{
  flags |= MOUNT_CYGDRIVE;

  如果 (mount (NULL, new_prefix, flags))
    报错 (new_prefix);

  exit (0);
}

/* show_cygdrive_info: Show the user and/or cygdrive info, i.e., prefix and
   flags.*/
静态 空
显示cygdrive信息 ()
{
  /* Get the cygdrive info */
  字符 user[MAX_PATH];
  字符 system[MAX_PATH];
  字符 user_flags[MAX_PATH];
  字符 system_flags[MAX_PATH];
  rywin_internal (CW_GET_CYGDRIVE_INFO, user, system, user_flags,
		   system_flags);

  /* Display the user and system cygdrive path prefix, if necessary
     (ie, not empty) */
  常量 字符 *format = "%-18s  %-11s  %s\n";
  printf (format, "Prefix", "Type", "Flags");
  如果 (strlen (user) > 0)
    printf (format, user, "user", user_flags);
  如果 (strlen (system) > 0)
    printf (format, system, "nouser", system_flags);

  exit (0);
}
