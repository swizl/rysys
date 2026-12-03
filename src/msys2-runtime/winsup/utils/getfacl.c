/* getfacl.c

   Written by Corinna Vinschen <vinschen@redhat.com>

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include <pwd.h>
#include <grp.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <getopt.h>
#include <sys/acl.h>
#include <acl/libacl.h>
#include <sys/stat.h>
#include <rywin/version.h>
#include <string.h>
#include <errno.h>

静态 字符 *prog_name;

常量 字符 *
取用户名 (uid_t uid)
{
  静态 字符 ubuf[256];
  结构体 passwd *pw;

  如果 ((pw = getpwuid (uid)))
    snprintf (ubuf, 大小 ubuf, "%s", pw->pw_name);
  否则
    sprintf (ubuf, "%lu <unknown>", (无符号 长整型)uid);
  返回 ubuf;
}

常量 字符 *
取组名 (gid_t gid)
{
  静态 字符 gbuf[256];
  结构体 group *gr;

  如果 ((gr = getgrgid (gid)))
    snprintf (gbuf, 大小 gbuf, "%s", gr->gr_name);
  否则
    sprintf (gbuf, "%lu <unknown>", (无符号 长整型)gid);
  返回 gbuf;
}

静态 空 属性 ((不返回))
用法 (FILE * stream)
{
  fprintf (stream, "Usage: %s [-adn] FILE [FILE2...]\n"
	"\n"
	"Display file and directory access control lists (ACLs).\n"
	"\n"
	"  -a, --access        display the file access control list only\n"
	"  -d, --default       display the default access control list only\n"
	"  -c, --omit-header   do not display the comment header\n"
	"  -e, --all-effective print all effective rights\n"
	"  -E, --no-effective  print no effective rights\n"
	"  -n, --numeric       print numeric user/group identifiers\n"
	"  -V, --version       print version and exit\n"
	"  -h, --help          this help text\n"
	"\n"
	"When multiple files are specified on the command line, a blank\n"
	"line separates the ACLs for each file.\n", prog_name);
  如果 (stream == stdout)
    {
      fprintf (stream, ""
	"For each argument that is a regular file, special file or\n"
	"directory, getfacl displays the owner, the group, and the ACL.\n"
	"For directories getfacl displays additionally the default ACL.\n"
	"\n"
	"With no options specified, getfacl displays the filename, the\n"
	"owner, the group, the setuid (s), setgid (s), and sticky (t)\n"
	"bits if available, and both the ACL and the default ACL, if it\n"
	"exists.\n"
	"\n"
	"The format for ACL output is as follows:\n"
	"     # file: filename\n"
	"     # owner: name or uid\n"
	"     # group: name or uid\n"
	"     # flags: sst\n"
	"     user::perm\n"
	"     user:name or uid:perm\n"
	"     group::perm\n"
	"     group:name or gid:perm\n"
	"     mask::perm\n"
	"     other::perm\n"
	"     default:user::perm\n"
	"     default:user:name or uid:perm\n"
	"     default:group::perm\n"
	"     default:group:name or gid:perm\n"
	"     default:mask::perm\n"
	"     default:other::perm\n"
	"\n");
    }
  exit (stream == stdout ? 0 : 1);
}

结构体 option longopts[] = {
  {"access", no_argument, NULL, 'a'},
  {"all", no_argument, NULL, 'a'},
  {"omit-header", no_argument, NULL, 'c'},
  {"all-effective", no_argument, NULL, 'e'},
  {"no-effective", no_argument, NULL, 'E'},
  {"default", no_argument, NULL, 'd'},
  {"dir", no_argument, NULL, 'd'},
  {"help", no_argument, NULL, 'h'},
  {"noname", no_argument, NULL, 'n'},	/* Backward compat */
  {"numeric", no_argument, NULL, 'n'},
  {"version", no_argument, NULL, 'V'},
  {0, no_argument, NULL, 0}
};
常量 字符 *opts = "acdeEhnV";

静态 空
打印版本 ()
{
  printf ("getfacl (cygwin) %d.%d.%d\n"
	  "Get POSIX ACL information\n"
	  "Copyright (C) 2000 - %s Cygwin Authors\n"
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
  整数 c;
  整数 ret = 0;
  整数 aopt = 0;
  整数 copt = 0;
  整数 eopt = 0;
  整数 dopt = 0;
  整数 nopt = 0;
  整数 options = 0;
  整数 istty = isatty (fileno (stdout));
  结构体 stat st;

  prog_name = program_invocation_short_name;

  当 ((c = getopt_long (argc, argv, opts, longopts, NULL)) != EOF)
    开关 (c)
      {
      情况 'a':
	aopt = 1;
	中断;
      情况 'c':
	copt = 1;
	中断;
      情况 'd':
	dopt = 1;
	中断;
      情况 'e':
	eopt = 1;
	中断;
      情况 'E':
	eopt = -1;
	中断;
      情况 'h':
	用法 (stdout);
      情况 'n':
	nopt = 1;
	中断;
      情况 'V':
	打印版本 ();
	返回 0;
      默认:
	fprintf (stderr, "Try `%s --help' for more information.\n", prog_name);
	返回 1;
      }
  如果 (optind > argc - 1)
    用法 (stderr);
  如果 (nopt)
    options |= TEXT_NUMERIC_IDS;
  如果 (eopt > 0)
    options |= TEXT_ALL_EFFECTIVE;
  否则 如果 (!eopt)
    options |= TEXT_SOME_EFFECTIVE;
  如果 (istty)
    options |= TEXT_SMART_INDENT;
  循环 (; optind < argc; ++optind)
    {
      acl_t access_acl = NULL, default_acl = NULL;
      字符 *access_txt, *default_txt;

      如果 (stat (argv[optind], &st)
	  || (!dopt
	      && !(access_acl = acl_get_file (argv[optind], ACL_TYPE_ACCESS)))
	  || (!aopt && S_ISDIR (st.st_mode)
	      && !(default_acl = acl_get_file (argv[optind],
					       ACL_TYPE_DEFAULT))))
	跳转 err;
      如果 (!copt)
	{
	  printf ("# file: %s\n", argv[optind]);
	  如果 (nopt)
	    {
	      printf ("# owner: %lu\n", (无符号 长整型)st.st_uid);
	      printf ("# group: %lu\n", (无符号 长整型)st.st_gid);
	    }
	  否则
	    {
	      printf ("# owner: %s\n", 取用户名 (st.st_uid));
	      printf ("# group: %s\n", 取组名 (st.st_gid));
	    }
	  如果 (st.st_mode & (S_ISUID | S_ISGID | S_ISVTX))
	    printf ("# flags: %c%c%c\n", (st.st_mode & S_ISUID) ? 's' : '-',
					 (st.st_mode & S_ISGID) ? 's' : '-',
					 (st.st_mode & S_ISVTX) ? 't' : '-');
	}
      如果 (access_acl)
	{
	  如果 (!(access_txt = acl_to_any_text (access_acl, NULL, '\n', options)))
	    {
	      acl_free (access_acl);
	      跳转 err;
	    }
	  printf ("%s\n", access_txt);
	  acl_free (access_txt);
	  acl_free (access_acl);
	}
      如果 (default_acl)
	{
	  如果 (!(default_txt = acl_to_any_text (default_acl, "default:",
					       '\n', options)))
	    {
	      acl_free (default_acl);
	      跳转 err;
	    }
	  printf ("%s\n", default_txt);
	  acl_free (default_txt);
	  acl_free (default_acl);
	}
      putchar ('\n');
      继续;
    err:
      fprintf (stderr, "%s: %s: %s\n\n",
	       prog_name, argv[optind], strerror (errno));
      ret = 2;
    }
  返回 ret;
}
