/* chattr.c

   Written by Corinna Vinschen <vinschen@redhat.com>

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <string.h>
#include <getopt.h>
#include <dirent.h>
#include <sys/stat.h>
#include <sys/ioctl.h>
#include <rywin/fs.h>
#include <rywin/version.h>

整数 Ropt, Vopt, fopt;
uint64_t add, del, set;
整数 set_used;

结构体 option longopts[] = {
  { "recursive", no_argument, NULL, 'R' },
  { "verbose", no_argument, NULL, 'V' },
  { "force", no_argument, NULL, 'f' },
  { "help", no_argument, NULL, 'H' },
  { "version", no_argument, NULL, 'v' },
  { NULL, no_argument, NULL, 0}
};

常量 字符 *opts = "+RVfHv";

结构体
{
  uint64_t	 flagval;
  字符		 chr;
  常量 字符	*str;
} supp_flag[] = {
  { FS_READONLY_FL,	'r',	"Readonly" },
  { FS_HIDDEN_FL,	'h',	"Hidden" },
  { FS_SYSTEM_FL,	's',	"System" },
  { FS_ARCHIVE_FL,	'a',	"Archive" },
  { FS_TEMP_FL,		't',	"Temporary" },
  { FS_SPARSE_FL,	'S',	"Sparse" },
  { FS_REPARSE_FL,	'r',	NULL },
  { FS_COMPR_FL,	'c',	"Compressed" },
  { FS_OFFLINE_FL,	'o',	NULL },
  { FS_NOTINDEXED_FL,	'n',	"Notindexed" },
  { FS_ENCRYPT_FL,	'e',	"Encrypted" },
  { FS_PINNED_FL,	'p',	"Pinned" },
  { FS_UNPINNED_FL,	'u',	"Unpinned" },
  { FS_CASESENS_FL,	'C',	"Casesensitive" },
  { 0,			'\0',	NULL },
};
常量 字符 *supp_list = "rhsatSrconepuC";

空
打印标志 (uint64_t flags)
{
  整数 i;

  循环 (i = 0; supp_flag[i].flagval; ++i)
    fputc ((flags & supp_flag[i].flagval) ? supp_flag[i].chr : '-', stdout);
}

整数
取标志 (常量 字符 *opt)
{
  常量 字符 *p = opt, *sl;
  uint64_t *mode;
  ptrdiff_t idx;

  开关 (*p)
    {
    情况 '+':
      mode = &add;
      中断;
    情况 '-':
      mode = &del;
      中断;
    情况 '=':
      mode = &set;
      set_used = 1;
      中断;
    默认:
      返回 1;
    }
  当 (*++p)
    {
      sl = strchr (supp_list, *p);
      如果 (!sl)
	返回 1;
      idx = sl - supp_list;
      如果 (!supp_flag[idx].str)
	返回 1;
      *mode |= supp_flag[idx].flagval;
    }
  返回 0;
}

整数
检查参数 ()
{
  整数 ret = -1;
  如果 (!set_used && !add && !del)
    fprintf (stderr, "%s: Must use at least one of =, + or -\n",
	     program_invocation_short_name);
  否则 如果 (set_used && (add | del))
    fprintf (stderr, "%s: = is incompatible with + and -\n",
	     program_invocation_short_name);
  否则 如果 ((add & del) != 0)
    fprintf (stderr, "%s: Can't both set and unset same flag.\n",
	     program_invocation_short_name);
  否则
    ret = 0;
  返回 ret;
}

整数
改属性 (常量 字符 *path)
{
  整数 fd;
  uint64_t flags, newflags;

  fd = open (path, O_RDONLY);
  如果 (fd < 0)
    {
      fprintf (stderr, "%s: %s while trying to open %s\n",
	       program_invocation_short_name, strerror (errno), path);
      返回 1;
    }
  如果 (ioctl (fd, FS_IOC_GETFLAGS, &flags))
    {
      close (fd);
      fprintf (stderr, "%s: %s while trying to fetch flags from %s\n",
	       program_invocation_short_name, strerror (errno), path);
      返回 1;
    }
  如果 (set_used)
    newflags = set;
  否则
    {
      newflags = flags;
      newflags |= add;
      newflags &= ~del;
    }
  如果 (newflags != flags)
    {
      如果 (Vopt)
	{
	  printf ("Flags of %s set as ", path);
	  打印标志 (newflags);
	  fputc ('\n', stdout);
	}
      如果 (ioctl (fd, FS_IOC_SETFLAGS, &newflags))
	{
	  close (fd);
	  fprintf (stderr, "%s: %s while trying to set flags on %s\n",
		   program_invocation_short_name, strerror (errno), path);
	  返回 1;
	}
    }
  close (fd);
  返回 0;
}

整数
改目录属性 (常量 字符 *path)
{
  DIR *dir;
  结构体 dirent *de;
  字符 *subpath = (字符 *) malloc (strlen (path) + 1 + NAME_MAX + 1);
  字符 *comp;

  dir = opendir (path);
  如果 (!dir)
    {
      free (subpath);
      返回 1;
    }
  comp = stpcpy (subpath, path);
  如果 (comp[-1] != '/')
    *comp++ = '/';
  当 ((de = readdir (dir)))
    {
      结构体 stat st;

      如果 (strcmp (de->d_name, ".") == 0 || strcmp (de->d_name, "..") == 0)
	继续;

      stpcpy (comp, de->d_name);
      如果 (lstat (subpath, &st) != 0)
	fprintf (stderr, "%s: %s while trying to stat %s\n",
		 program_invocation_short_name, strerror (errno),
		 subpath);
      否则
	{
	  如果 (S_ISREG (st.st_mode) || S_ISDIR (st.st_mode))
	    改属性 (subpath);
	  如果 (S_ISDIR (st.st_mode) && Ropt)
	    改目录属性 (subpath);
	}
    }
  free (subpath);
  返回 0;
}

静态 空
打印版本 ()
{
  printf ("%s (cygwin) %d.%d.%d\n"
	  "Change file attributes\n"
	  "Copyright (C) 2018 - %s Cygwin Authors\n"
	  "This is free software; see the source for copying conditions.  "
	  "There is NO\n"
	  "warranty; not even for MERCHANTABILITY or FITNESS FOR A "
	  "PARTICULAR PURPOSE.\n",
	  program_invocation_short_name,
	  CYGWIN_VERSION_DLL_MAJOR / 1000,
	  CYGWIN_VERSION_DLL_MAJOR % 1000,
	  CYGWIN_VERSION_DLL_MINOR,
	  strrchr (__DATE__, ' ') + 1);
}

静态 空 属性 ((不返回))
用法 (FILE *stream)
{
  fprintf (stream, "Usage: %s [-RVfHv] [+-=mode]... [file]...\n",
	   program_invocation_short_name);
  如果 (stream == stderr)
    fprintf (stream, "Try '%s --help' for more information\n",
	     program_invocation_short_name);
  如果 (stream == stdout)
    fprintf (stream, "\n"
      "Change file attributes\n"
      "\n"
      "  -R, --recursive     recursively apply the changes to directories and their\n"
      "                      contents\n"
      "  -V, --verbose       Be verbose during operation\n"
      "  -f, --force         suppress error messages\n"
      "  -H, --help          this help text\n"
      "  -v, --version       display the program version\n"
      "\n"
      "The format of 'mode' is {+-=}[acCehnprsStu]\n"
      "\n"
      "The operator '+' causes the selected attributes to be added to the\n"
      "existing attributes of the files; '-' causes them to be removed; and\n"
      "'=' causes them to be the only attributes that the files have.\n"
      "A single '=' causes all attributes to be removed.\n"
      "\n"
      "Supported attributes:\n"
      "\n"
      "  'r', 'Readonly':      file is read-only\n"
      "  'h', 'Hidden':        file or directory is hidden\n"
      "  's', 'System':        file or directory that the operating system uses\n"
      "  'a', 'Archive':       file or directory has the archive marker set\n"
      "  't', 'Temporary':     file is being used for temporary storage\n"
      "  'S', 'Sparse':        file is sparse\n"
      "  'c', 'Compressed':    file or directory is compressed\n"
      "  'n', 'Notindexed':    file or directory is not to be indexed by the\n"
      "                        content indexing service\n"
      "  'e', 'Encrypted':     file is encrypted\n"
      "  'p', 'Pinned':        file is pinned\n"
      "  'u', 'Unpinned':      file is unpinned\n"
      "  'C', 'Casesensitive': directory is handled case sensitive\n");
  exit (stream == stdout ? 0 : 1);
}

整数
main (整数 argc, 字符 **argv)
{
  整数 c, ret = 0;
  整数 lastoptind = 1;
  字符 *opt;

  opterr = 0;
  当 ((c = getopt_long (argc, argv, opts, longopts, NULL)) != EOF)
    {
      开关 (c)
	{
	情况 'R':
	  Ropt = 1;
	  中断;
	情况 'V':
	  Vopt = 1;
	  中断;
	情况 'f':
	  fopt = 1;
	  中断;
	情况 'H':
	  用法 (stdout);
	  中断;
	情况 'v':
	  打印版本 ();
	  返回 0;
	  中断;
	默认:
	  如果 (optind > lastoptind)
	    --optind;
	  跳转 next;
	}
      lastoptind = optind;
    }
next:
  当 (optind < argc)
    {
      如果 (strcmp (argv[optind], "--") == 0)
	{
	  ++optind;
	  中断;
	}
      opt = strchr ("+-=", argv[optind][0]);
      如果 (!opt)
	中断;
      如果 ((*opt != '=' && argv[optind][1] == '\0') || 取标志 (argv[optind]))
	用法 (stderr);
      ++optind;
    }
  如果 (检查参数 ())
    返回 1;
  如果 (optind > argc - 1)
    用法 (stderr);

  循环 (; optind < argc; ++optind)
    {
      结构体 stat st;

      如果 (lstat (argv[optind], &st) != 0)
	{
	  fprintf (stderr, "%s: %s while trying to stat %s\n",
		   program_invocation_short_name, strerror (errno),
		   argv[optind]);
	  ret = 1;
	}
      否则 如果 (!S_ISREG (st.st_mode) && !S_ISDIR (st.st_mode))
	{
	  fprintf (stderr, "%s: %s on %s\n",
		   program_invocation_short_name, strerror (ENOTSUP),
		   argv[optind]);
	  ret = 1;
	}
      否则
	{
	  如果 (改属性 (argv[optind]))
	    ret = 1;
	  如果 (S_ISDIR (st.st_mode) && Ropt && 改目录属性 (argv[optind]))
	    ret = 1;
	}
    }
  返回 ret;
}
