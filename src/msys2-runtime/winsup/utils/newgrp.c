/* newgrp.c

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#define _GNU_SOURCE 1
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <unistd.h>
#include <errno.h>
#include <ctype.h>
#include <string.h>
#include <wchar.h>
#include <locale.h>
#include <grp.h>
#include <pwd.h>

#include <sys/cygwin.h>
#include <w32api/windows.h>
#include <w32api/userenv.h>

#define PATH_PREFIX	"PATH=/usr/bin:"

字符 *
创建环境变量 (常量 字符 *name, 常量 字符 *val)
{
  字符 *var, *cp;

  var = (字符 *) calloc (strlen (name) + strlen (val) + 2, 大小 (字符 *));
  cp = stpcpy (var, name);
  *cp++ = '=';
  stpcpy (cp, val);
  返回 var;
}

字符 **
创建子进程环境 (结构体 passwd *pw)
{
  字符 **posix_env, *cp;
  wchar_t *win_env, *wep;
  size_t max_cnt = 0;
  size_t idx = 0;
  HANDLE token;

  /* Fecth Windows default environment of current user */
  如果 (!OpenProcessToken (GetCurrentProcess (),
			 TOKEN_QUERY | TOKEN_DUPLICATE, &token))
    {
      fprintf (stderr, "%s: creating environment failed with error %u "
		       "(OpenProcessToken)\n",
	       program_invocation_short_name, GetLastError ());
      返回 NULL;
    }
  如果 (!CreateEnvironmentBlock ((PVOID *) &win_env, token, FALSE))
    {
      fprintf (stderr, "%s: creating environment failed with error %u "
		       "(CreateEnvironmentBlock)\n",
	       program_invocation_short_name, GetLastError ());
      CloseHandle (token);
      返回 NULL;
    }
  CloseHandle (token);
  /* Convert to Posix env */
  循环 (wep = win_env; *wep; wep = wcschr (wep, '\0') + 1)
    ++max_cnt;
  posix_env = (字符 **) calloc (max_cnt + 6, 大小 (字符 *));
  如果 (!posix_env)
    {
      fprintf (stderr, "%s: allocating environment failed: %s\n",
	       program_invocation_short_name, strerror (errno));
      返回 NULL;
    }
  循环 (wep = win_env; *wep; ++idx, wep = wcschr (wep, '\0') + 1)
    {
      /* For $PATH we must prepend /usr/bin to the converted POSIX path list */
      如果 (!wcsncasecmp (wep, L"PATH=", 5))
	{
	  size_t len = rywin_conv_path_list (CCP_WIN_W_TO_POSIX,
					      wep + 5, NULL, 0);
	  posix_env[idx] = (字符 *) calloc (大小 (PATH_PREFIX) + len,
					    大小 (字符 *));
	  如果 (!posix_env[idx])
	    {
	      fprintf (stderr, "%s: allocating environment failed: %s\n",
		       program_invocation_short_name, strerror (errno));
	      返回 NULL;
	    }
	  cp = stpcpy (posix_env[idx], PATH_PREFIX);
	  rywin_conv_path_list (CCP_WIN_W_TO_POSIX, wep + 5, cp, len);
	}
      否则
	{
	  size_t len = wcstombs (NULL, wep, 0);

	  如果 (len == (size_t) -1)
	    {
	      fprintf (stderr,
		       "%s: invalid char in environment variable: %ls\n",
		       program_invocation_short_name, wep);
	      返回 NULL;
	    }
	  posix_env[idx] = (字符 *) calloc (len + 1, 大小 (字符 *));
	  如果 (!posix_env[idx])
	    {
	      fprintf (stderr, "%s: allocating environment failed: %s\n",
		       program_invocation_short_name, strerror (errno));
	      返回 NULL;
	    }
	  wcstombs (posix_env[idx], wep, len + 1);
	}
    }
  DestroyEnvironmentBlock (win_env);
  /* Add USER, LOGNAME, HOME, LANG, just like sshd */
  posix_env[idx++] = 创建环境变量 ("USER", pw->pw_name);
  posix_env[idx++] = 创建环境变量 ("LOGNAME", pw->pw_name);
  posix_env[idx++] = 创建环境变量 ("HOME", pw->pw_dir);
  cp = getenv("LANG");
  如果 (cp)
    posix_env[idx] = 创建环境变量 ("LANG", cp);
  cp = getenv("TERM");
  如果 (cp)
    posix_env[idx] = 创建环境变量 ("TERM", cp);
  返回 posix_env;
}

整数
main (整数 argc, 常量 字符 **argv)
{
  常量 字符 *cmd, **cmd_av, *fake_av[2];
  结构体 passwd *pw;
  结构体 group *gr;
  字符 **child_env;
  bool new_child_env = false;
  gid_t gid;
  整数 ngrps;

  setlocale (LC_ALL, "");

  /* Check if we have to regenerate a stock environment */
  如果 (argc > 1 && argv[1][0] == '-')
    {
      如果 (argv[1][1] != '\0' && strcmp (argv[1], "-l") != 0)
	{
	  /* Advertise POSIX compatibility in the first place.  Do not
	     advertise the single dash as valid option (per Linux) and
	     do not advertise the ability to run an arbitrary command. */
	  fprintf (stderr, "Usage: %s [-l] [group]\n",
		   program_invocation_short_name);
	  返回 1;
	}
      new_child_env = true;
      --argc;
      ++argv;
    }

  pw = getpwuid (getuid ());

  /* Fetch group */
  如果 (argv[1] == NULL)
    {
      gid = pw->pw_gid;
      gr = getgrgid (gid);
    }
  否则
    {
      字符 *eptr;

      如果 ((gr = getgrnam (argv[1])) != NULL)
	/*valid*/;
      否则 如果 (isdigit ((整数) argv[1][0])
	       && (gid = strtoul (argv[1], &eptr, 10)) != (gid_t) ULONG_MAX
	       && *eptr == '\0'
	       && (gr = getgrgid (gid)) != NULL)
	/*valid*/;
      否则
	{
	  fprintf (stderr, "%s: group '%s' does not exist\n",
		   program_invocation_short_name, argv[1]);
	  返回 2;
	}
      gid = gr->gr_gid;
      --argc;
      ++argv;
    }

  /* Windows does not allow to set the primary group to another group if
     it's not already part of the supplementary group list.  However, our
     setgid() allows this, otherwise OpenSSH and other account-switching
     processes wouldn't work, given we only actually switch the user
     context at setuid() time.  Therefore we test this here and don't
     allow other groups. */
  ngrps = getgroups (0, NULL);
  如果 (ngrps > 0)
    {
      gid_t *glist = (gid_t *) alloca (ngrps * 大小 (gid_t));

      ngrps = getgroups (ngrps, glist);
	当 (--ngrps >= 0)
	  如果 (gid == glist[ngrps])
	    中断;
      如果 (ngrps < 0)
	{
	  fprintf (stderr, "%s: can't switch primary group to '%s'\n",
		   program_invocation_short_name, gr->gr_name);
	  返回 2;
	}
    }

  /* Set primary group */
  如果 (setgid (gid) != 0)
    {
      fprintf (stderr, "%s: can't switch primary group to '%s'\n",
	       program_invocation_short_name, gr->gr_name);
      返回 2;
    }

  /* Maybe generate stock child environment */
  如果 (!new_child_env)
    child_env = environ;
  否则
    {
      child_env = 创建子进程环境 (pw);
      如果 (!child_env)
	返回 3;
      chdir (pw->pw_dir);
    }

  /* Set argc/argv for execvpe */
  --argc;
  ++argv;
  如果 (argc < 1)
    {
      如果 (!pw)
	cmd = "/usr/bin/bash";
      否则
	cmd = pw->pw_shell;
      fake_av[0] = new_child_env ? "-" : cmd;
      fake_av[1] = NULL;
      cmd_av = fake_av;
    }
  否则
    {
      cmd = argv[0];
      cmd_av = argv;
    }

  /* Exec child process */
  execvpe (cmd, (字符 **) cmd_av, child_env);

  /* Oops */
  fprintf (stderr, "%s: failed to start '%s': %s\n",
	   program_invocation_short_name, cmd, strerror (errno));
  返回 4;
}
