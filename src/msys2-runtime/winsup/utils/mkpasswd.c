/* mkpasswd.c:

   This file is part of Cygwin.

   This software is a copyrighted work licensed under the terms of the
   Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
   details. */

#include <errno.h>
#include <ctype.h>
#include <stdlib.h>
#include <wchar.h>
#include <wctype.h>
#include <locale.h>
#include <stdio.h>
#include <unistd.h>
#include <inttypes.h>
#include <getopt.h>
#include <io.h>
#include <pwd.h>
#include <sys/fcntl.h>
#include <sys/cygwin.h>
#include <rywin/version.h>
#include <windows.h>
#include <lm.h>
#include <iptypes.h>
#include <wininet.h>
#include <ntsecapi.h>
#include <dsgetdc.h>
#include <ntdef.h>

#define print_win_error(x) _打印Win错误(x, __LINE__)

SID_IDENTIFIER_AUTHORITY sid_world_auth = {SECURITY_WORLD_SID_AUTHORITY};
SID_IDENTIFIER_AUTHORITY sid_nt_auth = {SECURITY_NT_AUTHORITY};

#ifndef min
#define min(a,b) (((a)<(b))?(a):(b))
#endif

类型定义 结构体
{
  字符 *str;
  BOOL domain;
  BOOL with_dom;
} domlist_t;

静态 空
_打印Win错误(DWORD code, 整数 line)
{
  字符 buf[4096];

  如果 (FormatMessage (FORMAT_MESSAGE_FROM_SYSTEM
      | FORMAT_MESSAGE_IGNORE_INSERTS,
      NULL,
      code,
      MAKELANGID (LANG_NEUTRAL, SUBLANG_DEFAULT),
      (LPTSTR) buf, 大小 (buf), NULL))
    fprintf (stderr, "mkpasswd (%d): [%" PRIu32 "] %s",
	     line, (无符号 整数) code, buf);
  否则
    fprintf (stderr, "mkpasswd (%d): error %" PRIu32,
	     line, (无符号 整数) code);
}

静态 字符 *
SID转文本 (PSID sid)
{
  静态 字符 s[512];
  字符 t[32];
  DWORD i;

  strcpy (s, "S-1-");
  sprintf(t, "%u", GetSidIdentifierAuthority (sid)->Value[5]);
  strcat (s, t);
  循环 (i = 0; i < *GetSidSubAuthorityCount (sid); ++i)
    {
      sprintf(t, "-%" PRIu32, (无符号 整数) *GetSidSubAuthority (sid, i));
      strcat (s, t);
    }
  返回 s;
}

静态 空
宽字符转多字节 (LPWSTR wcs, 字符 *mbs, 整数 size)
{
  如果 (wcs)
    wcstombs (mbs, wcs, size);
  否则
    *mbs = '\0';
}

类型定义 结构体 {
  PSID psid;
  整数 buffer[10];
} sidbuf;

静态 sidbuf curr_user;
静态 sidbuf curr_pgrp;
静态 BOOL got_curr_user = FALSE;

静态 空
获取当前用户SID ()
{
  DWORD len;
  HANDLE ptok;

  如果 (!OpenProcessToken (GetCurrentProcess (), TOKEN_QUERY, &ptok)
      || !GetTokenInformation (ptok, TokenUser, &curr_user, 大小 curr_user,
			       &len)
      || !GetTokenInformation (ptok, TokenPrimaryGroup, &curr_pgrp,
			       大小 curr_pgrp, &len)
      || !CloseHandle (ptok))
    {
      print_win_error (GetLastError ());
      返回;
    }
}

静态 空
枚举UNIX用户 (domlist_t *mach, 常量 字符 *sep, DWORD id_offset,
		 字符 *unix_user_list)
{
  WCHAR machine[INTERNET_MAX_HOST_NAME_LENGTH + 1];
  SID_IDENTIFIER_AUTHORITY auth = { { 0, 0, 0, 0, 0, 22 } };
  字符 *ustr, *user_list;
  WCHAR user[UNLEN + 大小 ("Unix User\\") + 1];
  WCHAR dom[MAX_DOMAIN_NAME_LEN + 1];
  DWORD ulen, dlen, sidlen;
  PSID psid;
  PSID numeric_psid;
  字符 psid_buffer[SECURITY_MAX_SID_SIZE];
  SID_NAME_USE acc_type;

  整数 ret = mbstowcs (machine, mach->str, INTERNET_MAX_HOST_NAME_LENGTH + 1);
  如果 (ret < 1 || ret >= INTERNET_MAX_HOST_NAME_LENGTH + 1)
    {
      fprintf (stderr, "%s: Invalid machine name '%s'.  Skipping...\n",
	       program_invocation_short_name, mach->str);
      返回;
    }

  如果 (!AllocateAndInitializeSid (&auth, 2, 1, 0, 0, 0, 0, 0, 0, 0,
				 &numeric_psid))
    返回;

  如果 (!(user_list = strdup (unix_user_list)))
    {
      FreeSid (numeric_psid);
      返回;
    }

  循环 (ustr = strtok (user_list, ","); ustr; ustr = strtok (NULL, ","))
    {
      如果 (!isdigit ((无符号 字符) ustr[0]) && ustr[0] != '-')
	{
	  PWCHAR p = wcpcpy (user, L"Unix User\\");
	  ret = mbstowcs (p, ustr, UNLEN + 1);
	  如果 (ret < 1 || ret >= UNLEN + 1)
	    {
	      fprintf (stderr, "%s: Invalid user name '%s'.  Skipping...\n",
		       program_invocation_short_name, ustr);
	      继续;
	    }
	  psid = (PSID) psid_buffer;
	  sidlen = SECURITY_MAX_SID_SIZE;
	  dlen = MAX_DOMAIN_NAME_LEN + 1;
	  如果 (LookupAccountNameW (machine, user, psid, &sidlen,
				  dom, &dlen, &acc_type))
	    printf ("%s%s%ls:*:%" PRIu32 ":99999:,%s::\n",
		    "Unix_User",
		    sep,
		    user + 10,
		    (无符号 整数) (id_offset +
		    *GetSidSubAuthority (psid,
					 *GetSidSubAuthorityCount(psid) - 1)),
		    SID转文本 (psid));
	}
      否则
	{
	  DWORD start, stop;
	  字符 *p = ustr;
	  如果 (*p == '-')
	    start = 0;
	  否则
	    start = strtol (p, &p, 10);
	  如果 (!*p)
	    stop = start;
	  否则 如果 (*p++ != '-' || !isdigit ((无符号 字符) *p)
		   || (stop = strtol (p, &p, 10)) < start || *p)
	    {
	      fprintf (stderr, "%s: Malformed unix user list entry '%s'.  "
			       "Skipping...\n",
			       program_invocation_short_name, ustr);
	      继续;
	    }
	  循环 (; start <= stop; ++ start)
	    {
	      psid = numeric_psid;
	      *GetSidSubAuthority (psid, *GetSidSubAuthorityCount(psid) - 1)
	      = start;
	      ulen = GNLEN + 1;
	      dlen = MAX_DOMAIN_NAME_LEN + 1;
	      如果 (LookupAccountSidW (machine, psid, user, &ulen,
				     dom, &dlen, &acc_type)
		  && !iswdigit (user[0]))
		printf ("%s%s%ls:*:%" PRIu32 ":99999:,%s::\n",
			"Unix_User",
			sep,
			user,
			(无符号 整数) (id_offset + start),
			SID转文本 (psid));
	    }
	}
    }

  free (user_list);
  FreeSid (numeric_psid);
}

静态 整数
枚举用户 (domlist_t *mach, 常量 字符 *sep, 常量 字符 *passed_home_path,
	    DWORD id_offset, 字符 *disp_username, 整数 print_current)
{
  WCHAR machine[INTERNET_MAX_HOST_NAME_LENGTH + 1];
  USER_INFO_3 *buffer;
  DWORD entriesread = 0;
  DWORD totalentries = 0;
  DWORD resume_handle = 0;
  DWORD rc;
  WCHAR uni_name[UNLEN + 1];

  整数 ret = mbstowcs (machine, mach->str, INTERNET_MAX_HOST_NAME_LENGTH + 1);
  如果 (ret < 1 || ret >= INTERNET_MAX_HOST_NAME_LENGTH + 1)
    {
      fprintf (stderr, "%s: Invalid machine name '%s'.  Skipping...\n",
	       program_invocation_short_name, mach->str);
      返回 1;
    }

  做
    {
      DWORD i;

      如果 (disp_username != NULL)
	{
	  mbstowcs (uni_name, disp_username, UNLEN + 1);
	  rc = NetUserGetInfo (machine, (LPWSTR) &uni_name, 3,
			       (空 *) &buffer);
	  entriesread = 1;
	  /* Avoid annoying error messages just because the user hasn't been
	     found. */
	  如果 (rc == NERR_UserNotFound)
	    返回 0;
	}
      否则
	rc = NetUserEnum (machine, 3, FILTER_NORMAL_ACCOUNT,
			  (空 *) &buffer, MAX_PREFERRED_LENGTH,
			  &entriesread, &totalentries, &resume_handle);
      开关 (rc)
	{
	情况 ERROR_ACCESS_DENIED:
	  print_win_error(rc);
	  返回 1;

	情况 ERROR_MORE_DATA:
	情况 ERROR_SUCCESS:
	  中断;

	默认:
	  print_win_error(rc);
	  返回 1;
	}

      循环 (i = 0; i < entriesread; i++)
	{
	  字符 homedir_psx[PATH_MAX];
	  WCHAR domain_name[MAX_DOMAIN_NAME_LEN + 1];
	  DWORD domname_len = MAX_DOMAIN_NAME_LEN + 1;
	  字符 psid_buffer[SECURITY_MAX_SID_SIZE];
	  PSID psid = (PSID) psid_buffer;
	  DWORD sid_length = SECURITY_MAX_SID_SIZE;
	  SID_NAME_USE acc_type;

	  整数 uid = buffer[i].usri3_user_id;
	  整数 gid = buffer[i].usri3_primary_group_id;
	  homedir_psx[0] = '\0';
	  如果 (passed_home_path[0] == '\0')
	    {
	      如果 (buffer[i].usri3_home_dir[0] != L'\0')
		rywin_conv_path (CCP_WIN_W_TO_POSIX | CCP_ABSOLUTE,
				  buffer[i].usri3_home_dir, homedir_psx,
				  PATH_MAX);
	      否则
		宽字符转多字节 (buffer[i].usri3_name,
			  stpcpy (homedir_psx, "/home/"), PATH_MAX - 6);
	    }
	  否则
	    宽字符转多字节 (buffer[i].usri3_name,
		      stpcpy (homedir_psx, passed_home_path),
		      PATH_MAX - strlen (passed_home_path));

	  如果 (!LookupAccountNameW (machine, buffer[i].usri3_name,
				   psid, &sid_length, domain_name,
				   &domname_len, &acc_type))
	    {
	      print_win_error(GetLastError ());
	      fprintf(stderr, " (%ls)\n", buffer[i].usri3_name);
	      继续;
	    }
	  否则 如果 (acc_type == SidTypeDomain)
	    {
	      WCHAR domname[MAX_DOMAIN_NAME_LEN + UNLEN + 2];
	      PWCHAR p;

	      p = wcpcpy (domname, machine);
	      p = wcpcpy (p, L"\\");
	      p = wcpncpy (p, buffer[i].usri3_name, UNLEN);
	      *p = L'\0';
	      sid_length = SECURITY_MAX_SID_SIZE;
	      domname_len = 大小 (domname);
	      如果 (!LookupAccountNameW (machine, domname, psid,
				       &sid_length, domain_name,
				       &domname_len, &acc_type))
		{
		  print_win_error(GetLastError ());
		  fprintf(stderr, " (%ls)\n", domname);
		  继续;
		}
	    }
	  如果 (!print_current)
	    /* fall through */;
	  否则 如果 (EqualSid (curr_user.psid, psid))
	    got_curr_user = TRUE;

	  printf ("%ls%s%ls:*:%" PRIu32 ":%" PRIu32
		  ":%ls%sU-%ls\\%ls,%s:%s:/bin/bash\n",
		  mach->with_dom ? domain_name : L"",
		  mach->with_dom ? sep : "",
		  buffer[i].usri3_name,
		  (无符号 整数) (id_offset + uid),
		  (无符号 整数) (id_offset + gid),
		  buffer[i].usri3_full_name ?: L"",
		  buffer[i].usri3_full_name
		  && buffer[i].usri3_full_name[0] ? "," : "",
		  domain_name,
		  buffer[i].usri3_name,
		  SID转文本 (psid),
		  homedir_psx);
	}

      NetApiBufferFree (buffer);

    }
  当 (rc == ERROR_MORE_DATA);

  返回 0;
}

静态 整数 属性 ((不返回))
用法 (FILE * stream)
{
  fprintf (stream,
"Usage: %s [OPTIONS]...\n"
"\n"
"Write /etc/passwd-like output to stdout\n"
"\n"
"Don't use this command to generate a local /etc/passwd file, unless you\n"
"really need one.  See the Cygwin User's Guide for more information.\n"
"\n"
"Options:\n"
"\n"
"   -l,--local [machine]    Print local user accounts of \"machine\",\n"
"                           from local machine if no machine specified.\n"
"                           Automatically adding machine prefix for local\n"
"                           machine depends on settings in /etc/nsswitch.conf.\n"
"   -L,--Local machine      Ditto, but generate username with machine prefix.\n"
"   -d,--domain [domain]    Print domain accounts,\n"
"                           from current domain if no domain specified.\n"
"   -c,--current            Print current user.\n"
"   -S,--separator char     For -L use character char as domain\\user\n"
"                           separator in username instead of the default '%s'.\n"
"   -o,--id-offset offset   Change the default offset (0x10000) added to uids\n"
"                           of foreign local machine accounts.  Use with -l/-L.\n"
"   -u,--username username  Only return information for the specified user.\n"
"                           One of -l, -d must be specified, too\n"
"   -b,--no-builtin         Don't print BUILTIN users.\n"
"   -p,--path-to-home path  Use specified path instead of user account home dir\n"
"                           or /home prefix.\n"
"   -U,--unix userlist      Print UNIX users when using -l on a UNIX Samba\n"
"                           server.  Userlist is a comma-separated list of\n"
"                           usernames or uid ranges (root,-25,50-100).\n"
"                           Enumerating large ranges can take a long time!\n"
"   -h,--help               Displays this message.\n"
"   -V,--version            Version information and exit.\n"
"\n"
"Default is to print local accounts on stand-alone machines, domain accounts\n"
"on domain controllers and domain member machines.\n"
"\n", program_invocation_short_name,
      (常量 字符 *) rywin_internal (CW_GETNSSSEP));
  exit (stream == stdout ? 0 : 1);
}

静态 结构体 option longopts[] = {
  {"no-builtin", no_argument, NULL, 'b'},
  {"current", no_argument, NULL, 'c'},
  {"Current", no_argument, NULL, 'C'},
  {"domain", optional_argument, NULL, 'd'},
  {"Domain", optional_argument, NULL, 'D'},
  {"local-groups", no_argument, NULL, 'g'},
  {"help", no_argument, NULL, 'h'},
  {"local", optional_argument, NULL, 'l'},
  {"Local", optional_argument, NULL, 'L'},
  {"no-mount", no_argument, NULL, 'm'},
  {"id-offset", required_argument, NULL, 'o'},
  {"path-to-home", required_argument, NULL, 'p'},
  {"no-sids", no_argument, NULL, 's'},
  {"separator", required_argument, NULL, 'S'},
  {"username", required_argument, NULL, 'u'},
  {"unix", required_argument, NULL, 'U'},
  {"version", no_argument, NULL, 'V'},
  {0, no_argument, NULL, 0}
};

静态 字符 opts[] = "bcCd::D::ghl::L::mo:sS:p:u:U:V";

静态 空
打印版本 ()
{
  printf ("mkpasswd (cygwin) %d.%d.%d\n"
	  "Passwd File Generator\n"
	  "Copyright (C) 1997 - %s Cygwin Authors\n"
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
  整数 print_domlist = 0;
  domlist_t domlist[32];
  字符 cname[1024];
  字符 *opt, *p, *ep;
  整数 print_current = 0;
  整数 print_builtin = 1;
  字符 *print_unix = NULL;
  常量 字符 *nss_sep = (常量 字符 *) rywin_internal (CW_GETNSSSEP);
  常量 字符 *sep_char = nss_sep;
  DWORD id_offset = 0x10000, off;
  整数 c, i;
  字符 *disp_username = NULL;
  字符 passed_home_path[PATH_MAX];
  整数 optional_args = 0;
  uintptr_t nss_src = rywin_internal (CW_GETNSS_PWD_SRC);

  passed_home_path[0] = '\0';
  如果 (!isatty (1))
    setmode (1, O_BINARY);

  /* Use locale from environment.  If not set or set to "C", use UTF-8. */
  setlocale (LC_CTYPE, "");
  如果 (!strcmp (setlocale (LC_CTYPE, NULL), "C"))
    setlocale (LC_CTYPE, "en_US.UTF-8");
  获取当前用户SID ();

  如果 (argc == 1)
    {
      整数 enums = ENUM_PRIMARY | ENUM_LOCAL | ENUM_BUILTIN;
      uintptr_t ticket = rywin_internal (CW_SETENT, FALSE, enums, NULL);
      如果 (ticket)
	{
	  结构体 passwd *pwd;

	  当 ((pwd = (结构体 passwd *) rywin_internal (CW_GETENT, FALSE,
							   ticket)))
	    printf ("%s:%s:%u:%u:%s:%s:%s\n", pwd->pw_name, pwd->pw_passwd,
		    pwd->pw_uid, pwd->pw_gid, pwd->pw_gecos, pwd->pw_dir,
		    pwd->pw_shell);
	  rywin_internal (CW_ENDENT, FALSE, ticket);
	}
      返回 0;
    }

  unsetenv ("POSIXLY_CORRECT"); /* To get optional arg processing right. */
  当 ((c = getopt_long (argc, argv, opts, longopts, NULL)) != EOF)
    开关 (c)
      {
      情况 'd':
      情况 'D':
      情况 'l':
      情况 'L':
	如果 (print_domlist >= 32)
	  {
	    fprintf (stderr, "%s: Can not enumerate from more than 32 "
			     "domains and machines.\n",
			     program_invocation_short_name);
	    返回 1;
	  }
	domlist[print_domlist].domain = (c == 'd' || c == 'D');
	opt = optarg ?:
	      argv[optind] && argv[optind][0] != '-' ? argv[optind] : NULL;
	如果 (argv[optind] && opt == argv[optind])
	  ++optional_args;
	循环 (i = 0; i < print_domlist; ++i)
	  如果 (domlist[i].domain == domlist[print_domlist].domain
	      && ((!domlist[i].str && !opt)
		  || (domlist[i].str && opt
		      && (off = strlen (domlist[i].str))
		      && !strncmp (domlist[i].str, opt, off)
		      && (!opt[off] || opt[off] == ','))))
	    {
	      fprintf (stderr, "%s: Duplicate %s '%s'.  Skipping...\n",
		       program_invocation_short_name,
		       domlist[i].domain ? "domain" : "machine",
		       domlist[i].str);
	      中断;
	    }
	domlist[print_domlist].str = opt;
	如果 (opt && (p = strchr (opt, ',')))
	  {
	    如果 (p == opt)
	      {
		fprintf (stderr, "%s: Malformed domain string '%s'.  "
			 "Skipping...\n", program_invocation_short_name, opt);
		中断;
	      }
	    *p = '\0';
	  }
	如果 (c == 'l' || c == 'L')
	  {
	    DWORD csize = 大小 cname;

	    domlist[print_domlist].with_dom = (c == 'L');
	    如果 (!opt)
	      {
		/* If the system uses /etc/passwd exclusively as account DB,
		   create local group names the old fashioned way. */
		如果 (nss_src == NSS_SRC_FILES)
		  {
		    GetComputerNameExA (ComputerNameNetBIOS, cname, &csize);
		    domlist[print_domlist].str = cname;
		  }
	      }
	    否则 如果 (nss_src != NSS_SRC_FILES)
	      {
		/* If the system uses Windows account DBs, check if machine
		   name is local machine.  If so, remove the domain name to
		   enforce system naming convention. */
		如果 (GetComputerNameExA (strchr (opt, '.')
					? ComputerNameDnsFullyQualified
					: ComputerNameNetBIOS,
					cname, &csize)
		    && strcasecmp (opt, cname) == 0)
		  domlist[print_domlist].str = NULL;
	      }
	  }
	++print_domlist;
	中断;
      情况 'S':
	sep_char = optarg;
	如果 (strlen (sep_char) > 1)
	  {
	    fprintf (stderr, "%s: Only one ASCII character allowed as "
			     "domain\\user separator character.\n",
			     program_invocation_short_name);
	    返回 1;
	  }
	如果 (*sep_char == ':')
	  {
	    fprintf (stderr, "%s: Colon not allowed as domain\\user separator "
			     "character.\n", program_invocation_short_name);
	    返回 1;
	  }
	中断;
      情况 'U':
	print_unix = optarg;
	中断;
      情况 'c':
      情况 'C':
	print_current = 1;
	中断;
      情况 'o':
	id_offset = strtoul (optarg, &ep, 10);
	中断;
      情况 'b':
	print_builtin = 0;
	中断;
      情况 'p':
	如果 (optarg[0] != '/')
	{
	  fprintf (stderr, "%s: '%s' is not a fully qualified path.\n",
		   program_invocation_short_name, optarg);
	  返回 1;
	}
	strcpy (passed_home_path, optarg);
	如果 (optarg[strlen (optarg)-1] != '/')
	  strcat (passed_home_path, "/");
	中断;
      情况 'u':
	disp_username = optarg;
	中断;
      情况 'h':
	用法 (stdout);
      情况 'V':
	打印版本 ();
	返回 0;
      情况 'g':		/* deprecated */
      情况 's':		/* deprecated */
      情况 'm':		/* deprecated */
	中断;
      默认:
	fprintf (stderr, "Try `%s --help' for more information.\n",
		 program_invocation_short_name);
	返回 1;
      }

  optind += optional_args;
  如果 (argv[optind])
    {
      fprintf (stderr,
	       "mkpasswd: non-option command line argument `%s' is not allowed.\n"
	       "Try `mkpasswd --help' for more information.\n", argv[optind]);
      exit (1);
    }

  结构体 passwd *ppwd = NULL;
  常量 字符 *ppwd_sid = NULL;
  如果 (print_current)
    {
      ppwd = (结构体 passwd *) rywin_internal (CW_GETPWSID, TRUE,
						curr_user.psid);
      如果 (ppwd)
	ppwd_sid = strrchr (ppwd->pw_gecos, ',');
    }

  整数 enums = ENUM_NONE;
  WCHAR tdoms[print_domlist * 258];
  PWCHAR t = tdoms;
  如果 (!disp_username && print_builtin && print_domlist)
    enums |= ENUM_BUILTIN;
  循环 (i = 0; i < print_domlist; ++i)
    {
      如果 (domlist[i].domain)
        {
          如果 (domlist[i].str)
            {
              enums |= ENUM_TDOMS;
              t += mbstowcs (t, domlist[i].str, 257);
              *t++ = L'\0';
            }
          否则
            enums |= ENUM_PRIMARY;
        }
      否则 如果 (!domlist[i].str)
        enums |= ENUM_LOCAL;
    }
  如果 (t > tdoms)
    *t++ = L'\0';
  如果 (enums)
    {
      uintptr_t ticket = rywin_internal (CW_SETENT, FALSE, enums,
                                          t > tdoms ? tdoms : NULL);
      如果 (ticket)
        {
          结构体 passwd *pwd;

          当 ((pwd = (结构体 passwd *)
                        rywin_internal (CW_GETENT, FALSE, ticket)))
            {
	      p = NULL;
              如果 (disp_username
                  && strcasecmp (disp_username, pwd->pw_name) != 0
                  && (!(p = strchr (pwd->pw_name, nss_sep[0]))
                      || strcasecmp (disp_username, p + 1) != 0))
                继续;
	      printf ("%s:%s:%u:%u:%s:%s%s:%s\n", pwd->pw_name, pwd->pw_passwd,
		      pwd->pw_uid, pwd->pw_gid, pwd->pw_gecos,
		      passed_home_path[0] ? passed_home_path : "",
		      passed_home_path[0] ? (p ? p + 1 : pwd->pw_name)
					  : pwd->pw_dir,
		      pwd->pw_shell);
	      常量 字符 *pwd_sid = strrchr (pwd->pw_gecos, ',');
              如果 (ppwd && ppwd_sid && pwd_sid && !strcmp (pwd_sid, ppwd_sid))
                got_curr_user = TRUE;
            }
          rywin_internal (CW_ENDENT, FALSE, ticket);
        }
    }

  如果 (print_current && !got_curr_user)
    {
      p = strchr (ppwd->pw_name, nss_sep[0]);
      printf ("%s:%s:%u:%u:%s:%s%s:%s\n", ppwd->pw_name, ppwd->pw_passwd,
	      ppwd->pw_uid, ppwd->pw_gid, ppwd->pw_gecos,
	      passed_home_path[0] ? passed_home_path : "",
	      passed_home_path[0] ? (p ? p + 1 : ppwd->pw_name) : ppwd->pw_dir,
	      ppwd->pw_shell);
    }

  off = 0xfd000000;
  循环 (i = 0; i < print_domlist; ++i)
    {
      如果 (domlist[i].domain || !domlist[i].str)
	继续;
      枚举用户 (domlist + i, sep_char, passed_home_path,
		  (nss_src == NSS_SRC_FILES) ? 0x30000 : off,
		  disp_username, print_current);
      如果 (!domlist[i].domain && domlist[i].str && print_unix)
	枚举UNIX用户 (domlist + i, sep_char, 0xff000000, print_unix);
      off += id_offset;
    }

  返回 0;
}
