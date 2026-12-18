/* passwd.c: Changing passwords and managing account information

   Written by Corinna Vinschen <corinna.vinschen@cityweb.de>

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include <windows.h>
#include <wininet.h>
#include <lmaccess.h>
#include <lmerr.h>
#include <lmcons.h>
#include <lmapibuf.h>
#include <dsgetdc.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <inttypes.h>
#include <getopt.h>
#include <pwd.h>
#include <sys/cygwin.h>
#include <rywin/version.h>
#include <sys/types.h>
#include <time.h>
#include <errno.h>

#ifdef __日月_musl运行库__
/* newlib <pwd.h> 的扩展常量；musl 头没有。 */
#ifndef _PASSWORD_LEN
#define _PASSWORD_LEN 128
#endif
#endif
#include <locale.h>
#include <wchar.h>

#define USER_PRIV_ADMIN		 2

静态 字符 *prog_name;

静态 结构体 option longopts[] =
{
  {"cannot-change", no_argument, NULL, 'c'},
  {"can-change", no_argument, NULL, 'C'},
  {"logonserver", required_argument, NULL, 'd'},
  {"never-expires", no_argument, NULL, 'e'},
  {"expires", no_argument, NULL, 'E'},
  {"help", no_argument, NULL, 'h' },
  {"inactive", required_argument, NULL, 'i'},
  {"lock", no_argument, NULL, 'l'},
  {"minage", required_argument, NULL, 'n'},
  {"pwd-not-required", no_argument, NULL, 'p'},
  {"pwd-required", no_argument, NULL, 'P'},
  {"unlock", no_argument, NULL, 'u'},
  {"version", no_argument, NULL, 'V'},
  {"maxage", required_argument, NULL, 'x'},
  {"length", required_argument, NULL, 'L'},
  {"status", no_argument, NULL, 'S'},
  { "reg-store-pwd", no_argument, NULL, 'R'},
  {NULL, 0, NULL, 0}
};

静态 字符 opts[] = "cCd:eEhi:ln:pPuvVx:L:SR";

整数
报错 (整数 with_name, 常量 字符 *fmt, ...)
{
  va_list ap;

  如果 (with_name)
    fprintf(stderr, "%s: ", prog_name);
  va_start (ap, fmt);
  vfprintf (stderr, fmt, ap);
  va_end (ap);
  fprintf(stderr, "\n");
  返回 1;
}

整数
处理返回码 (整数 ret, 常量 字符 *user)
{
  开关 (ret)
    {
    情况 NERR_Success:
      返回 0;

    情况 ERROR_ACCESS_DENIED:
      如果 (!user)
	报错 (0, "You may not change password expiry information.");
      否则
	报错 (0, "You may not change the password for %s.", user);
      中断;

    情况 NERR_PasswordTooShort:
      报错 (0, "Bad password: Too short.");
      中断;

    情况 NERR_UserNotFound:
      报错 (1, "unknown user %s", user);
      中断;

    情况 ERROR_INVALID_PASSWORD:
    情况 NERR_BadPassword:
      报错 (0, "Incorrect password for %s.", user);
      报错 (0, "The password for %s is unchanged.", user);
      中断;

    默认:
      报错 (1, "unrecoverable error %d", ret);
      中断;
    }
  返回 1;
}

PUSER_INFO_3
取用户信息 (字符 *user, 整数 print_win_name, LPWSTR *server, LPWSTR domain)
{
  字符 usr_buf[UNLEN + 1];
  WCHAR name[UNLEN + 1];
  DWORD ret;
  PUSER_INFO_3 ui;
  结构体 passwd *pw;
  字符 dom[INTERNET_MAX_HOST_NAME_LENGTH + 1];

  /* Get the Win32 username and a suitable server. */
  pw = getpwnam (user);
  如果 (!pw)
    {
      处理返回码 (NERR_UserNotFound, user);
      返回 NULL;
    }

  rywin_internal (CW_EXTRACT_DOMAIN_AND_USER, pw, dom, usr_buf);
  /* Hack to avoid problem with LookupAccountSid after impersonation
     using the simple NtCreateToken method. */
  如果 (strcasecmp (pw->pw_name, usr_buf) && strcasecmp (usr_buf, "SYSTEM"))
    {
      user = usr_buf;
      如果 (print_win_name)
	printf ("Windows username : %s\n", user);
    }
  mbstowcs (name, user, UNLEN + 1);
  mbstowcs (domain, dom, INTERNET_MAX_HOST_NAME_LENGTH + 1);
  如果 (!*server)
    {
      PDOMAIN_CONTROLLER_INFOW dci;
      WCHAR machine[INTERNET_MAX_HOST_NAME_LENGTH + 1];
      DWORD mlen = INTERNET_MAX_HOST_NAME_LENGTH + 1;

      /* If the machine name is not the same as the user's domain name we're
	 in a domain.  Fetch the DC via DsGetDcName.  Otherwise, just stick
	 to a NULL servername, since that's the same as using the local
	 machine. */
      如果 ((!GetComputerNameExW (ComputerNameNetBIOS, machine, &mlen)
	   || wcscasecmp (domain, machine) != 0)
	  && !DsGetDcNameW (NULL, domain, NULL, NULL, DS_IS_FLAT_NAME, &dci))
	*server = dci->DomainControllerName;
    }

  ret = NetUserGetInfo (*server, name, 3, (空 *) &ui);
  返回 处理返回码 (ret, user) ? NULL : ui;
}

整数
改密码 (常量 字符 *user, PCWSTR domain, PCWSTR name, 常量 字符 *oldpwd,
	  常量 字符 *pwd, 整数 justcheck, PCWSTR server)
{
  WCHAR oldpass[512], pass[512];
  DWORD ret;

  mbstowcs (pass, pwd, 512);
  如果 (!oldpwd)
    {
      USER_INFO_1003 ui;

      ui.usri1003_password = pass;
      ret = NetUserSetInfo (server, name, 1003, (LPBYTE) &ui, NULL);
    }
  否则
    {
      mbstowcs (oldpass, oldpwd, 512);
      /* NetUserChangePassword has changed between W7 and W8.1.  For some
	 reason it doesn't accept the usual "\\server" servername anymore,
	 rather you have to use the domain name as server parameter, otherwise
	 you suffer an error 1265, ERROR_DOWNGRADE_DETECTED. */
      ret = NetUserChangePassword (domain, name, oldpass, pass);
    }
  如果 (justcheck && ret != ERROR_INVALID_PASSWORD)
    返回 0;
  如果 (!处理返回码 (ret, user) && !justcheck)
    报错 (0, "Password changed.");
  返回 ret;
}

空
打印密码信息 (PUSER_INFO_3 ui, PCWSTR server)
{
  time_t t = time (NULL) - ui->usri3_password_age;
  整数 ret;
  PUSER_MODALS_INFO_0 mi;

  printf ("Account disabled           : %s",
	(ui->usri3_flags & UF_ACCOUNTDISABLE) ? "yes\n" : "no\n");
  printf ("Password not required      : %s",
	(ui->usri3_flags & UF_PASSWD_NOTREQD) ? "yes\n" : "no\n");
  printf ("User can't change password : %s",
	(ui->usri3_flags & UF_PASSWD_CANT_CHANGE) ? "yes\n" : "no\n");
  printf ("Password never expires     : %s",
	(ui->usri3_flags & UF_DONT_EXPIRE_PASSWD) ? "yes\n" : "no\n");
  printf ("Password expired           : %s",
	(ui->usri3_password_expired) ? "yes\n" : "no\n");
  printf ("Latest password change     : %s", ctime(&t));
  ret = NetUserModalsGet (server, 0, (空 *) &mi);
  如果 (!ret)
    {
      如果 (mi->usrmod0_max_passwd_age == TIMEQ_FOREVER)
	mi->usrmod0_max_passwd_age = 0;
      如果 (mi->usrmod0_min_passwd_age == TIMEQ_FOREVER)
	mi->usrmod0_min_passwd_age = 0;
      如果 (mi->usrmod0_force_logoff == TIMEQ_FOREVER)
	mi->usrmod0_force_logoff = 0;
      如果 (ui->usri3_priv == USER_PRIV_ADMIN)
	mi->usrmod0_min_passwd_len = 0;
      printf ("\nSystem password settings:\n");
      printf ("Max. password age %" PRIu32 " days\n",
	      (无符号 整数) (mi->usrmod0_max_passwd_age / ONE_DAY));
      printf ("Min. password age %" PRIu32 " days\n",
	      (无符号 整数) (mi->usrmod0_min_passwd_age / ONE_DAY));
      printf ("Force logout after %" PRIu32 " days\n",
	      (无符号 整数) (mi->usrmod0_force_logoff / ONE_DAY));
      printf ("Min. password length: %" PRIu32 "\n",
	      (无符号 整数) mi->usrmod0_min_passwd_len);
    }
}

整数
设密码策略 (整数 xarg, 整数 narg, 整数 iarg, 整数 Larg, PCWSTR server)
{
  整数 ret;
  PUSER_MODALS_INFO_0 mi;

  ret = NetUserModalsGet (server, 0, (空 *) &mi);
  如果 (!ret)
    {
      如果 (xarg == 0)
	mi->usrmod0_max_passwd_age = TIMEQ_FOREVER;
      否则 如果 (xarg > 0)
	mi->usrmod0_max_passwd_age = xarg * ONE_DAY;

      如果 (narg == 0)
	{
	  mi->usrmod0_min_passwd_age = TIMEQ_FOREVER;
	  mi->usrmod0_password_hist_len = 0;
	}
      否则 如果 (narg > 0)
	mi->usrmod0_min_passwd_age = narg * ONE_DAY;

      如果 (iarg == 0)
	mi->usrmod0_force_logoff = TIMEQ_FOREVER;
      否则 如果 (iarg > 0)
	mi->usrmod0_force_logoff = iarg * ONE_DAY;

      如果 (Larg >= 0)
	mi->usrmod0_min_passwd_len = Larg;

      ret = NetUserModalsSet (server, 0, (LPBYTE) mi, NULL);
      NetApiBufferFree (mi);
    }
  返回 处理返回码 (ret, NULL);
}

静态 空  属性 ((不返回))
用法 (FILE * stream, 整数 status)
{
  fprintf (stream, ""
  "Usage: %s [OPTION] [USER]\n"
  "\n"
  "Change USER's password or password attributes.\n"
  "\n"
  "User operations:\n"
  "  -l, --lock               lock USER's account.\n"
  "  -u, --unlock             unlock USER's account.\n"
  "  -c, --cannot-change      USER can't change password.\n"
  "  -C, --can-change         USER can change password.\n"
  "  -e, --never-expires      USER's password never expires.\n"
  "  -E, --expires            USER's password expires according to system's\n"
  "                           password aging rule.\n"
  "  -p, --pwd-not-required   no password required for USER.\n"
  "  -P, --pwd-required       password is required for USER.\n"
  "  -R, --reg-store-pwd      enter password to store it in the registry for\n"
  "                           later usage by services to be able to switch\n"
  "                           to this user context with network credentials.\n"
  "\n"
  "System operations:\n"
  "  -i, --inactive NUM       set NUM of days before inactive accounts are disabled\n"
  "                           (inactive accounts are those with expired passwords).\n"
  "  -n, --minage MINDAYS     set system minimum password age to MINDAYS days.\n"
  "  -x, --maxage MAXDAYS     set system maximum password age to MAXDAYS days.\n"
  "  -L, --length LEN         set system minimum password length to LEN.\n"
  "\n"
  "Other options:\n"
  "  -d, --logonserver SERVER connect to SERVER (e.g. domain controller).\n"
  "                           Usually not required.\n"
  "  -S, --status             display password status for USER (locked, expired,\n"
  "                           etc.) plus global system password settings.\n"
  "  -h, --help               output usage information and exit.\n"
  "  -V, --version            output version information and exit.\n"
  "\n"
  "If no option is given, change USER's password.  If no user name is given,\n"
  "operate on current user.  System operations must not be mixed with user\n"
  "operations.  Don't specify a USER when triggering a system operation.\n"
  "\n"
  "Don't specify a user or any other option together with the -R option.\n"
  "Non-Admin users can only store their password if cygserver is running\n"
  "as service under the SYSTEM account.\n"
  "Note that storing even obfuscated passwords in the registry is not overly\n"
  "secure.  Use this feature only if the machine is adequately locked down.\n"
  "Don't use this feature if you don't need network access within a remote\n"
  "session.  You can delete your stored password by using `passwd -R' and\n"
  "specifying an empty password.\n\n", prog_name);
  exit (status);
}

静态 整数
调用者是管理员 ()
{
  静态 整数 is_admin = -1;
  HANDLE token;
  DWORD size;
  PTOKEN_GROUPS grps;
  SID_IDENTIFIER_AUTHORITY nt_auth = {SECURITY_NT_AUTHORITY};
  PSID admin_grp;
  DWORD i;

  如果 (is_admin == -1)
    {
      is_admin = 0;
      如果 (OpenProcessToken (GetCurrentProcess (), TOKEN_READ, &token))
	{
	  GetTokenInformation (token, TokenGroups, NULL, 0, &size);
	  grps = (PTOKEN_GROUPS) alloca (size);
	  如果 (!GetTokenInformation(token, TokenGroups, grps, size, &size)
	      || !AllocateAndInitializeSid (&nt_auth, 2,
					    SECURITY_BUILTIN_DOMAIN_RID,
					    DOMAIN_ALIAS_RID_ADMINS,
					    0, 0, 0, 0, 0, 0, &admin_grp))
	    is_admin = 0;
	  否则
	    {
	      循环 (i = 0; i < grps->GroupCount; ++i)
		如果 (EqualSid (admin_grp, grps->Groups[i].Sid)
		    && (grps->Groups[i].Attributes
			& (SE_GROUP_ENABLED | SE_GROUP_USE_FOR_DENY_ONLY))
		       == SE_GROUP_ENABLED)
		  {
		    is_admin = 1;
		    中断;
		  }
	      FreeSid (admin_grp);
	    }
	  CloseHandle (token);
	}
    }
  返回 is_admin;
}

静态 空
打印版本 ()
{
  printf ("passwd (cygwin) %d.%d.%d\n"
	  "Password Utility\n"
	  "Copyright (C) 1999 - %s Cygwin Authors\n"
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
  字符 *logonserver;
  字符 user[UNLEN + 1];
  WCHAR domain[INTERNET_MAX_HOST_NAME_LENGTH + 1];
  字符 oldpwd[_PASSWORD_LEN + 1], newpwd[_PASSWORD_LEN + 1];
  整数 ret = 0;
  整数 cnt = 0;
  整数 opt;
  整数 Larg = -1;
  整数 xarg = -1;
  整数 narg = -1;
  整数 iarg = -1;
  整数 lopt = 0;
  整数 uopt = 0;
  整数 copt = 0;
  整数 Copt = 0;
  整数 eopt = 0;
  整数 Eopt = 0;
  整数 popt = 0;
  整数 Popt = 0;
  整数 Sopt = 0;
  整数 Ropt = 0;
  PUSER_INFO_3 ui;
  整数 myself = 0;
  LPWSTR server = NULL;

  prog_name = program_invocation_short_name;

  /* Use locale from environment.  If not set or set to "C", use UTF-8. */
  setlocale (LC_CTYPE, "");
  如果 (!strcmp (setlocale (LC_CTYPE, NULL), "C"))
    setlocale (LC_CTYPE, "en_US.UTF-8");
  当 ((opt = getopt_long (argc, argv, opts, longopts, NULL)) != EOF)
    开关 (opt)
      {
      情况 'h':
	用法 (stdout, 0);
	中断;

      情况 'i':
	如果 (lopt || uopt || copt || Copt || eopt || Eopt || popt || Popt || Sopt || Ropt)
	  用法 (stderr, 1);
	如果 ((iarg = atoi (optarg)) < 0 || iarg > 999)
	  返回 报错 (1, "Force logout time must be between 0 and 999.");
	中断;

      情况 'l':
	如果 (xarg >= 0 || narg >= 0 || iarg >= 0 || Larg >= 0 || uopt || Sopt || Ropt)
	  用法 (stderr, 1);
	lopt = 1;
	中断;

      情况 'n':
	如果 (lopt || uopt || copt || Copt || eopt || Eopt || popt || Popt || Sopt || Ropt)
	  用法 (stderr, 1);
	如果 ((narg = atoi (optarg)) < 0 || narg > 999)
	  返回 报错 (1, "Minimum password age must be between 0 and 999.");
	如果 (xarg >= 0 && narg > xarg)
	  返回 报错 (1, "Minimum password age must be less than "
			    "maximum password age.");
	中断;

      情况 'u':
	如果 (xarg >= 0 || narg >= 0 || iarg >= 0 || Larg >= 0 || lopt || Sopt || Ropt)
	  用法 (stderr, 1);
	uopt = 1;
	中断;

      情况 'c':
	如果 (xarg >= 0 || narg >= 0 || iarg >= 0 || Larg >= 0 || Sopt || Ropt)
	  用法 (stderr, 1);
	copt = 1;
	中断;

      情况 'C':
	如果 (xarg >= 0 || narg >= 0 || iarg >= 0 || Larg >= 0 || Sopt || Ropt)
	  用法 (stderr, 1);
	Copt = 1;
	中断;

      情况 'd':
	{
	  如果 (Ropt)
	    用法 (stderr, 1);
	  字符 *tmpbuf = alloca (strlen (optarg) + 3);
	  tmpbuf[0] = '\0';
	  如果 (*optarg != '\\')
	    strcpy (tmpbuf, "\\\\");
	  strcat (tmpbuf, optarg);
	  size_t len = mbstowcs (NULL, tmpbuf, 0);
	  如果 (len > 0 && len != (size_t) -1)
	    mbstowcs (server = alloca ((len + 1) * 大小 (wchar_t)),
		      tmpbuf, len + 1);
	}
	中断;

      情况 'e':
	如果 (xarg >= 0 || narg >= 0 || iarg >= 0 || Larg >= 0 || Sopt || Ropt)
	  用法 (stderr, 1);
	eopt = 1;
	中断;

      情况 'E':
	如果 (xarg >= 0 || narg >= 0 || iarg >= 0 || Larg >= 0 || Sopt || Ropt)
	  用法 (stderr, 1);
	Eopt = 1;
	中断;

      情况 'p':
	如果 (xarg >= 0 || narg >= 0 || iarg >= 0 || Larg >= 0 || Sopt || Ropt)
	  用法 (stderr, 1);
	popt = 1;
	中断;

      情况 'P':
	如果 (xarg >= 0 || narg >= 0 || iarg >= 0 || Larg >= 0 || Sopt || Ropt)
	  用法 (stderr, 1);
	Popt = 1;
	中断;

      情况 'V':
      情况 'v':		/* Keep this option for historical reasons,
			   but don't advertize it. */
	打印版本 ();
	exit (0);
	中断;

      情况 'x':
	如果 (lopt || uopt || copt || Copt || eopt || Eopt || popt || Popt || Sopt || Ropt)
	  用法 (stderr, 1);
	如果 ((xarg = atoi (optarg)) < 0 || xarg > 999)
	  返回 报错 (1, "Maximum password age must be between 0 and 999.");
	如果 (narg >= 0 && xarg < narg)
	  返回 报错 (1, "Maximum password age must be greater than "
			    "minimum password age.");
	中断;

      情况 'L':
	如果 (lopt || uopt || copt || Copt || eopt || Eopt || popt || Popt || Sopt || Ropt)
	  用法 (stderr, 1);
	如果 ((Larg = atoi (optarg)) < 0 || Larg > LM20_PWLEN)
	  返回 报错 (1, "Minimum password length must be between "
			    "0 and %d.", LM20_PWLEN);
	中断;

      情况 'S':
	如果 (xarg >= 0 || narg >= 0 || iarg >= 0 || Larg >= 0 || lopt || uopt
	    || copt || Copt || eopt || Eopt || popt || Popt || Ropt)
	  用法 (stderr, 1);
	Sopt = 1;
	中断;

      情况 'R':
	如果 (xarg >= 0 || narg >= 0 || iarg >= 0 || Larg >= 0 || lopt || uopt
	    || copt || Copt || eopt || Eopt || popt || Popt || Sopt
	    || server)
	  用法 (stderr, 1);
	Ropt = 1;
	中断;

      默认:
	fprintf (stderr, "Try `%s --help' for more information.\n", prog_name);
	返回 1;
      }

  如果 (Ropt)
    {
      常量 字符 *username = NULL;
      如果 (optind < argc)
	{
	  username = argv[optind++];
	  如果 (!strcmp (username, getlogin ()))
	    username = NULL;
	  否则 如果 (!调用者是管理员 ())
	    返回 报错 (0, "You may not change the password for %s.",
			   username);

	  如果 (optind < argc)
	    用法 (stderr, 1);
	}
      字符 *text1 = (字符 *) alloca ((username ? strlen (username) + 2 : 4)
				     + 大小 ("Enter  current password: "));
      字符 *text2 = (字符 *) alloca ((username ? strlen (username) + 2 : 4)
				     + 大小 ("Re-enter  current password: "));
      sprintf (text1, "Enter %s%s current password: ",
	       username ?: "your", username ? "'s" : "");
      sprintf (text2, "Re-enter %s%s current password: ",
	       username ?: "your", username ? "'s" : "");
      printf (
"This functionality stores a password in the registry for usage by services\n"
"which need to change the user context and require network access.  Typical\n"
"applications are interactive remote logons using sshd, cron task, etc.\n"
"This password will always tried first when any privileged application is\n"
"about to switch the user context.\n\n"
"Note that storing even obfuscated passwords in the registry is not overly\n"
"secure.  Use this feature only if the machine is adequately locked down.\n"
"Don't use this feature if you don't need network access within a remote\n"
"session.\n\n"
"You can delete the stored password by specifying an empty password.\n\n");
      strcpy (newpwd, getpass (text1));
      如果 (strcmp (newpwd, getpass (text2)))
	报错 (0, "Password is not identical.");
      否则 如果 (rywin_internal (CW_SET_PRIV_KEY, newpwd, username))
	返回 报错 (0, "Storing password failed: %s", strerror (errno));
      返回 0;
    }

  如果 (Larg >= 0 || xarg >= 0 || narg >= 0 || iarg >= 0)
    {
      如果 (optind < argc)
	用法 (stderr, 1);
      返回 设密码策略 (xarg, narg, iarg, Larg, server);
    }

  user[0] = '\0';
  strncat (user, optind >= argc ? getlogin () : argv[optind], UNLEN);

  /* Changing password for calling user?  Use logonserver for user as well. */
  如果 (!server && optind >= argc)
    {
      myself = 1;
      如果 ((logonserver = getenv ("LOGONSERVER")))
	{
	  size_t len = mbstowcs (NULL, logonserver, 0);
	  如果 (len > 0 && len != (size_t) -1)
	    mbstowcs (server = alloca ((len + 1) * 大小 (wchar_t)),
		      logonserver, len + 1);
	}
    }

  ui = 取用户信息 (user, 1, &server, domain);
  如果 (!ui)
    返回 1;

  如果 (lopt || uopt || copt || Copt || eopt || Eopt || popt || Popt || Sopt)
    {
      USER_INFO_1008 uif;

      uif.usri1008_flags = ui->usri3_flags;
      如果 (lopt)
	{
	  如果 (ui->usri3_priv == USER_PRIV_ADMIN)
	    返回 报错 (0, "Locking an admin account is disallowed.");
	  uif.usri1008_flags |= UF_ACCOUNTDISABLE;
	}
      如果 (uopt)
	uif.usri1008_flags &= ~UF_ACCOUNTDISABLE;
      如果 (copt)
	uif.usri1008_flags |= UF_PASSWD_CANT_CHANGE;
      如果 (Copt)
	uif.usri1008_flags &= ~UF_PASSWD_CANT_CHANGE;
      如果 (eopt)
	uif.usri1008_flags |= UF_DONT_EXPIRE_PASSWD;
      如果 (Eopt)
	uif.usri1008_flags &= ~UF_DONT_EXPIRE_PASSWD;
      如果 (popt)
	uif.usri1008_flags |= UF_PASSWD_NOTREQD;
      如果 (Popt)
	uif.usri1008_flags &= ~UF_PASSWD_NOTREQD;

      如果 (lopt || uopt || copt || Copt || eopt || Eopt || popt || Popt)
	{
	  ret = NetUserSetInfo (server, ui->usri3_name, 1008, (LPBYTE) &uif,
				NULL);
	  返回 处理返回码 (ret, NULL);
	}
      // Sopt
      打印密码信息 (ui, server);
      返回 0;
    }

  如果 (!调用者是管理员 () && !myself)
    返回 报错 (0, "You may not change the password for %s.", user);

  oldpwd[0] = '\0';
  如果 (!调用者是管理员 ())
    {
      strcpy (oldpwd, getpass ("Old password: "));
      如果 (改密码 (user, domain, ui->usri3_name, oldpwd, oldpwd, 1, server))
	返回 1;
    }

  做
    {
      strcpy (newpwd, getpass ("New password: "));
      如果 (strcmp (newpwd, getpass ("Re-enter new password: ")))
	报错 (0, "Password is not identical.");
      否则 如果 (!改密码 (user, domain, ui->usri3_name,
			  *oldpwd ? oldpwd : NULL, newpwd, 0, server))
	ret = 1;
      如果 (!ret && cnt < 2)
	报错 (0, "Try again.");
    }
  当 (!ret && ++cnt < 3);
  返回 !ret;
}
