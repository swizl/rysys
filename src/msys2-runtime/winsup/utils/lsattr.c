/* lsattr.c

   Written by Corinna Vinschen <vinschen@redhat.com>

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include <stdio.h>
#include <stdlib.h>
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

整数 Ropt, aopt, dopt, lopt, nopt;

结构体 option longopts[] = {
  { "recursive", no_argument, NULL, 'R' },
  { "version", no_argument, NULL, 'V' },
  { "all", no_argument, NULL, 'a' },
  { "directory", no_argument, NULL, 'd' },
  { "help", no_argument, NULL, 'h' },
  { "long", no_argument, NULL, 'l' },
  { "no-headers", no_argument, NULL, 'n' },
  { NULL, no_argument, NULL, 0}
};

常量 字符 *opts = "+RVadhln";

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
  { FS_REPARSE_FL,	'r',	"Reparse" },
  { FS_COMPR_FL,	'c',	"Compressed" },
  { FS_OFFLINE_FL,	'o',	"Offline" },
  { FS_NOTINDEXED_FL,	'n',	"Notindexed" },
  { FS_ENCRYPT_FL,	'e',	"Encrypted" },
  { FS_PINNED_FL,	'p',	"Pinned" },
  { FS_UNPINNED_FL,	'u',	"Unpinned" },
  { FS_CASESENS_FL,	'C',	"Casesensitive" },
  { 0,			'\0',	NULL },
};

空
打印长格式 (常量 字符 *path, uint64_t flags)
{
  整数 i;
  整数 first = 1;

  printf("%-28s ", path);
  循环 (i = 0; supp_flag[i].flagval; ++i)
    如果 (flags & supp_flag[i].flagval)
      {
	如果 (!first)
	  fputs (", ", stdout);
	first = 0;
	fputs (supp_flag[i].str, stdout);
      }
  如果 (first)
    fputs ("---", stdout);
  fputc ('\n', stdout);
}

空
打印短格式 (常量 字符 *path, uint64_t flags)
{
  整数 i;

  循环 (i = 0; supp_flag[i].flagval; ++i)
    fputc ((flags & supp_flag[i].flagval) ? supp_flag[i].chr : '-', stdout);
  printf(" %s\n", path);
}

整数
列属性 (常量 字符 *path)
{
  整数 fd;
  uint64_t flags;

  fd = open (path, O_RDONLY);
  如果 (fd < 0)
    {
      fprintf (stderr, "%s: %s while trying to open %s\n",
	       program_invocation_short_name, strerror (errno),
	       path);
      返回 1;
    }
  如果 (ioctl (fd, FS_IOC_GETFLAGS, &flags))
    {
      close (fd);
      fprintf (stderr, "%s: %s while trying to fetch flags from %s\n",
	       program_invocation_short_name, strerror (errno),
	       path);
      返回 1;
    }
  close (fd);
  如果 (lopt)
    打印长格式 (path, flags);
  否则
    打印短格式 (path, flags);
  返回 0;
}

整数
列目录属性 (常量 字符 *path)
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

      stpcpy (comp, de->d_name);
      如果 (lstat (subpath, &st) != 0)
	fprintf (stderr, "%s: %s while trying to stat %s\n",
		 program_invocation_short_name, strerror (errno),
		 subpath);
      否则 如果 (de->d_name[0] != '.' || aopt)
	{
	  如果 (S_ISREG (st.st_mode) || S_ISDIR (st.st_mode))
	    列属性 (subpath);
	  如果 (S_ISDIR (st.st_mode) && Ropt
	      && strcmp (de->d_name, ".") != 0
		  && strcmp (de->d_name, "..") != 0)
	    {
	      如果 (!nopt)
		printf ("\n%s:\n", path);
	      列目录属性 (subpath);
	      如果 (!nopt)
		fputc ('\n', stdout);
	    }
	}
    }
  free (subpath);
  返回 0;
}

静态 空
打印版本 ()
{
  printf ("%s (cygwin) %d.%d.%d\n"
	  "Get POSIX ACL information\n"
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
  fprintf (stream, "Usage: %s [-RVadhln] [file]...\n",
	   program_invocation_short_name);
  如果 (stream == stderr)
    fprintf (stream, "Try '%s --help' for more information\n",
	     program_invocation_short_name);
  如果 (stream == stdout)
    fprintf (stream, "\n"
      "List file attributes\n"
      "\n"
      "  -R, --recursive     recursively list attributes of directories and their \n"
      "                      contents\n"
      "  -V, --version       display the program version\n"
      "  -a, --all           list all files in directories, including files that\n"
      "                      start with '.'\n"
      "  -d, --directory     list directories like other files, rather than listing\n"
      "                      their contents.\n"
      "  -l, --long          print options using long names instead of single\n"
      "                      character abbreviations\n"
      "  -n, --no-headers    don't print directory headers when recursing\n"
      "  -h, --help          this help text\n"
      "\n"
      "Supported attributes:\n"
      "\n"
      "  'r', 'Readonly':      file is read-only, directory is system-marked\n"
      "  'h', 'Hidden':        file or directory is hidden\n"
      "  's', 'System':        file or directory that the operating system uses\n"
      "  'a', 'Archive':       file or directory has the archive marker set\n"
      "  't', 'Temporary':     file is being used for temporary storage\n"
      "  'S', 'Sparse':        file is sparse\n"
      "  'r', 'Reparse':       file or directory that has a reparse point\n"
      "  'c', 'Compressed':    file or directory is compressed\n"
      "  'o', 'Offline':       the data of a file is moved to offline storage\n"
      "  'n', 'Notindexed':    file or directory is not to be indexed by the\n"
      "                        content indexing service\n"
      "  'e', 'Encrypted':     file is encrypted\n"
      "  'p', 'Pinned':        file is pinned\n"
      "  'u', 'Unpinned':      file is unpinned\n"
      "  'C', 'Casesensitive': directory is handled case sensitive\n"
      "                        (Windows 10 1803 or later, local NTFS only,\n"
      "                         WSL must be installed)\n");
  exit (stream == stdout ? 0 : 1);
}

整数
main (整数 argc, 字符 **argv)
{
  整数 c, ret = 0;

  opterr = 0;
  当 ((c = getopt_long (argc, argv, opts, longopts, NULL)) != EOF)
    {
      开关 (c)
	{
	情况 'R':
	  Ropt = 1;
	  中断;
	情况 'V':
	  打印版本 ();
	  返回 0;
	情况 'a':
	  aopt = 1;
	  中断;
	情况 'd':
	  dopt = 1;
	  中断;
	情况 'l':
	  lopt = 1;
	  中断;
	情况 'n':
	  nopt = 1;
	  中断;
	情况 'h':
	默认:
	  用法 (c == 'h' ? stdout : stderr);
	  中断;
	}
    }
  如果 (optind > argc - 1)
    列目录属性 (".");
  否则 循环 (; optind < argc; ++optind)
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
      否则 如果 (S_ISDIR (st.st_mode) && !dopt)
	{
	  如果 (列目录属性 (argv[optind]))
	    ret = 1;
	}
      否则 如果 (列属性 (argv[optind]))
	ret = 1;
    }
  返回 ret;
}
