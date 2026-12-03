/* mkgroup.c:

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
#include <grp.h>
#include <sys/fcntl.h>
#include <sys/cygwin.h>
#include <rywin/version.h>
#include <windows.h>
#include <lm.h>
#include <wininet.h>
#include <iptypes.h>
#include <ntsecapi.h>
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
_打印Win错误 (DWORD code, 整数 line)
{
  字符 buf[4096];

  如果 (FormatMessage (FORMAT_MESSAGE_FROM_SYSTEM
      | FORMAT_MESSAGE_IGNORE_INSERTS,
      NULL,
      code,
      MAKELANGID (LANG_NEUTRAL, SUBLANG_DEFAULT),
      (LPTSTR) buf, 大小 (buf), NULL))
    fprintf (stderr, "mkgroup (%d): [%" PRIu32 "] %s",
	     line, (无符号 整数) code, buf);
  否则
    fprintf (stderr, "mkgroup (%d): error %" PRIu32 ,
	     line, (无符号 整数) code);
}

静态 字符 *
SID转文本 (PSID psid)
{
  静态 字符 s[512];
  字符 t[32];
  DWORD i;

  strcpy (s, "S-1-");
  sprintf(t, "%u", GetSidIdentifierAuthority (psid)->Value[5]);
  strcat (s, t);
  循环 (i = 0; i < *GetSidSubAuthorityCount (psid); ++i)
    {
      sprintf(t, "-%" PRIu32 , (无符号 整数) *GetSidSubAuthority (psid, i));
      strcat (s, t);
    }
  返回 s;
}

类型定义 结构体 {
  BYTE  Revision;
  BYTE  SubAuthorityCount;
  SID_IDENTIFIER_AUTHORITY IdentifierAuthority;
  DWORD SubAuthority[8];
} DBGSID, *PDBGSID;

#define MAX_BUILTIN_SIDS 100	/* Should be enough for the forseable future. */
DBGSID builtin_sid_list[MAX_BUILTIN_SIDS];
DWORD builtin_sid_cnt;

类型定义 结构体 {
  PSID psid;
  整数 buffer[10];
} sidbuf;

静态 sidbuf curr_pgrp;
静态 BOOL got_curr_pgrp = FALSE;

静态 空
获取当前主组SID ()
{
  DWORD len;
  HANDLE ptok;

  如果 (!OpenProcessToken (GetCurrentProcess (), TOKEN_QUERY, &ptok)
      || !GetTokenInformation (ptok, TokenPrimaryGroup, &curr_pgrp,
			       大小 curr_pgrp, &len)
      || !CloseHandle (ptok))
    {
      print_win_error (GetLastError ());
      返回;
    }
}

静态 空
枚举UNIX组 (domlist_t *mach, 常量 字符 *sep, DWORD id_offset,
		  字符 *unix_grp_list)
{
  WCHAR machine[INTERNET_MAX_HOST_NAME_LENGTH + 1];
  SID_IDENTIFIER_AUTHORITY auth = { { 0, 0, 0, 0, 0, 22 } };
  字符 *gstr, *grp_list;
  WCHAR grp[GNLEN + 大小 ("Unix Group\\") + 1];
  WCHAR dom[MAX_DOMAIN_NAME_LEN + 1];
  DWORD glen, dlen, sidlen;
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

  如果 (!AllocateAndInitializeSid (&auth, 2, 2, 0, 0, 0, 0, 0, 0, 0,
				 &numeric_psid))
    返回;

  如果 (!(grp_list = strdup (unix_grp_list)))
    {
      FreeSid (numeric_psid);
      返回;
    }

  循环 (gstr = strtok (grp_list, ","); gstr; gstr = strtok (NULL, ","))
    {
      如果 (!isdigit ((无符号 字符) gstr[0]) && gstr[0] != '-')
	{
	  PWCHAR p = wcpcpy (grp, L"Unix Group\\");
	  ret = mbstowcs (p, gstr, GNLEN + 1);
	  如果 (ret < 1 || ret >= GNLEN + 1)
	    {
	      fprintf (stderr, "%s: Invalid group name '%s'.  Skipping...\n",
		       program_invocation_short_name, gstr);
	      继续;
	    }
	  psid = (PSID) psid_buffer;
	  sidlen = SECURITY_MAX_SID_SIZE;
	  dlen = MAX_DOMAIN_NAME_LEN + 1;
	  如果 (LookupAccountNameW (machine, grp, psid, &sidlen,
				  dom, &dlen, &acc_type))
	    printf ("%s%s%ls:%s:%" PRIu32 ":\n",
		    "Unix_Group",
		    sep,
		    p,
		    SID转文本 (psid),
		    (无符号 整数) (id_offset +
		    *GetSidSubAuthority (psid,
					 *GetSidSubAuthorityCount(psid) - 1)));
	}
      否则
	{
	  DWORD start, stop;
	  字符 *p = gstr;
	  如果 (*p == '-')
	    start = 0;
	  否则
	    start = strtol (p, &p, 10);
	  如果 (!*p)
	    stop = start;
	  否则 如果 (*p++ != '-' || !isdigit ((无符号 字符) *p)
		   || (stop = strtol (p, &p, 10)) < start || *p)
	    {
	      fprintf (stderr, "%s: Malformed unix group list entry '%s'.  "
			       "Skipping...\n",
			       program_invocation_short_name, gstr);
	      继续;
	    }
	  循环 (; start <= stop; ++ start)
	    {
	      psid = numeric_psid;
	      *GetSidSubAuthority (psid, *GetSidSubAuthorityCount(psid) - 1)
	      = start;
	      glen = GNLEN + 1;
	      dlen = MAX_DOMAIN_NAME_LEN + 1;
	      如果 (LookupAccountSidW (machine, psid, grp, &glen,
				     dom, &dlen, &acc_type)
		  && !iswdigit (grp[0]))
		printf ("%s%s%ls:%s:%" PRIu32 ":\n",
			"Unix_Group",
			sep,
			grp,
			SID转文本 (psid),
			(无符号 整数) (id_offset + start));
	    }
	}
    }

  free (grp_list);
  FreeSid (numeric_psid);
}

静态 整数
枚举本地组 (domlist_t *mach, 常量 字符 *sep,
		   DWORD id_offset, 字符 *disp_groupname, 整数 print_builtin,
		   整数 print_current)
{
  WCHAR machine[INTERNET_MAX_HOST_NAME_LENGTH + 1];
  LOCALGROUP_INFO_0 *buffer;
  DWORD entriesread = 0;
  DWORD totalentries = 0;
  DWORD_PTR resume_handle = 0;
  WCHAR gname[GNLEN + 1];
  DWORD rc;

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

      如果 (disp_groupname)
	{
	  mbstowcs (gname, disp_groupname, GNLEN + 1);
	  rc = NetLocalGroupGetInfo (machine, gname, 0, (空 *) &buffer);
	  如果 (rc == ERROR_SUCCESS)
	    entriesread = 1;
	  /* Allow further searching for the group and avoid annoying
	     error messages just because the group is not a local group or
	     the group hasn't been found. */
	  否则 如果 (rc == ERROR_NO_SUCH_ALIAS || rc == NERR_GroupNotFound)
	    返回 0;
	}
      否则
	rc = NetLocalGroupEnum (machine, 0, (空 *) &buffer,
				MAX_PREFERRED_LENGTH, &entriesread,
				&totalentries, &resume_handle);
      开关 (rc)
	{
	情况 ERROR_ACCESS_DENIED:
	  print_win_error (rc);
	  返回 1;

	情况 ERROR_MORE_DATA:
	情况 ERROR_SUCCESS:
	  中断;

	默认:
	  print_win_error (rc);
	  返回 1;
	}

      循环 (i = 0; i < entriesread; i++)
	{
	  WCHAR domain_name[MAX_DOMAIN_NAME_LEN + 1];
	  DWORD domname_len = MAX_DOMAIN_NAME_LEN + 1;
	  字符 psid_buffer[SECURITY_MAX_SID_SIZE];
	  PSID psid = (PSID) psid_buffer;
	  DWORD sid_length = SECURITY_MAX_SID_SIZE;
	  DWORD gid;
	  SID_NAME_USE acc_type;
	  PDBGSID pdsid;
	  BOOL is_builtin = FALSE;

	  如果 (!LookupAccountNameW (machine, buffer[i].lgrpi0_name, psid,
				   &sid_length, domain_name, &domname_len,
				   &acc_type))
	    {
	      print_win_error (GetLastError ());
	      fprintf (stderr, " (%ls)\n", buffer[i].lgrpi0_name);
	      继续;
	    }
	  否则 如果 (acc_type == SidTypeDomain)
	    {
	      WCHAR domname[MAX_DOMAIN_NAME_LEN + GNLEN + 2];
	      PWCHAR p;

	      p = wcpcpy (domname, domain_name);
	      p = wcpcpy (p, L"\\");
	      p = wcpncpy (p, buffer[i].lgrpi0_name, GNLEN);
	      *p = L'\0';
	      sid_length = SECURITY_MAX_SID_SIZE;
	      domname_len = MAX_DOMAIN_NAME_LEN + 1;
	      如果 (!LookupAccountNameW (machine, domname,
				       psid, &sid_length,
				       domain_name, &domname_len,
				       &acc_type))
		{
		  print_win_error (GetLastError ());
		  fprintf(stderr, " (%ls)\n", domname);
		  继续;
		}
	    }

	  /* Store all local SIDs with prefix "S-1-5-32-" and check if it
	     has been printed already.  This allows to get all builtin
	     groups exactly once and not once per domain. */
	  pdsid = (PDBGSID) psid;
	  如果 (pdsid->IdentifierAuthority.Value[5] == sid_nt_auth.Value[5]
	      && pdsid->SubAuthority[0] == SECURITY_BUILTIN_DOMAIN_RID)
	    {
	      整数 b;

	      如果 (!print_builtin)
		跳转 skip_group;
	      is_builtin = TRUE;
	      如果 (builtin_sid_cnt)
		循环 (b = 0; b < builtin_sid_cnt; b++)
		  如果 (EqualSid (&builtin_sid_list[b], psid))
		    跳转 skip_group;
	      如果 (builtin_sid_cnt < MAX_BUILTIN_SIDS)
		CopySid (大小 (DBGSID), &builtin_sid_list[builtin_sid_cnt++],
			 psid);
	    }
	  如果 (!print_current)
	    /* fall through */;
	  否则 如果 (EqualSid (curr_pgrp.psid, psid))
	    got_curr_pgrp = TRUE;

	  gid = *GetSidSubAuthority (psid, *GetSidSubAuthorityCount(psid) - 1);
	  printf ("%ls%s%ls:%s:%" PRIu32 ":\n",
		  mach->with_dom && !is_builtin ? domain_name : L"",
		  mach->with_dom && !is_builtin ? sep : "",
		  buffer[i].lgrpi0_name,
		  SID转文本 (psid),
		  (无符号 整数) (gid + (is_builtin ? 0 : id_offset)));
skip_group:
	  ;
	}

      NetApiBufferFree (buffer);

    }
  当 (rc == ERROR_MORE_DATA);

  /* Return 1 if the single group we're looking for has been found here to
     avoid calling enum_groups for the same group, thus avoiding a spurious
     error message "group name could not be found" in enum_groups. */
  返回 disp_groupname && entriesread ? 1 : 0;
}

静态 空
枚举组 (domlist_t *mach, 常量 字符 *sep, DWORD id_offset,
	     字符 *disp_groupname, 整数 print_current)
{
  WCHAR machine[INTERNET_MAX_HOST_NAME_LENGTH + 1];
  GROUP_INFO_2 *buffer;
  DWORD entriesread = 0;
  DWORD totalentries = 0;
  DWORD_PTR resume_handle = 0;
  WCHAR gname[GNLEN + 1];
  DWORD rc;

  整数 ret = mbstowcs (machine, mach->str, INTERNET_MAX_HOST_NAME_LENGTH + 1);
  如果 (ret < 1 || ret >= INTERNET_MAX_HOST_NAME_LENGTH + 1)
    {
      fprintf (stderr, "%s: Invalid machine name '%s'.  Skipping...\n",
	       program_invocation_short_name, mach->str);
      返回;
    }

  做
    {
      DWORD i;

      如果 (disp_groupname != NULL)
	{
	  mbstowcs (gname, disp_groupname, GNLEN + 1);
	  rc = NetGroupGetInfo (machine, (LPWSTR) & gname, 2, (空 *) &buffer);
	  entriesread=1;
	  /* Avoid annoying error messages just because the group hasn't been
	     found. */
	  如果 (rc == NERR_GroupNotFound)
	    返回;
	}
      否则
	rc = NetGroupEnum (machine, 2, (空 *) & buffer, MAX_PREFERRED_LENGTH,
			   &entriesread, &totalentries, &resume_handle);
      开关 (rc)
	{
	情况 ERROR_ACCESS_DENIED:
	  print_win_error (rc);
	  返回;

	情况 ERROR_MORE_DATA:
	情况 ERROR_SUCCESS:
	  中断;

	默认:
	  print_win_error (rc);
	  返回;
	}

      循环 (i = 0; i < entriesread; i++)
	{
	  WCHAR domain_name[MAX_DOMAIN_NAME_LEN + 1];
	  DWORD domname_len = MAX_DOMAIN_NAME_LEN + 1;
	  字符 psid_buffer[SECURITY_MAX_SID_SIZE];
	  PSID psid = (PSID) psid_buffer;
	  DWORD sid_length = SECURITY_MAX_SID_SIZE;
	  SID_NAME_USE acc_type;

	  整数 gid = buffer[i].grpi2_group_id;
	  如果 (!LookupAccountNameW (machine, buffer[i].grpi2_name,
				   psid, &sid_length,
				   domain_name, &domname_len,
				   &acc_type))
	    {
	      print_win_error (GetLastError ());
	      fprintf(stderr, " (%ls)\n", buffer[i].grpi2_name);
	      继续;
	    }
	  否则 如果 (acc_type == SidTypeDomain)
	    {
	      WCHAR domname[MAX_DOMAIN_NAME_LEN + GNLEN + 2];
	      PWCHAR p;

	      p = wcpcpy (domname, machine);
	      p = wcpcpy (p, L"\\");
	      p = wcpncpy (p, buffer[i].grpi2_name, GNLEN);
	      *p = L'\0';
	      sid_length = SECURITY_MAX_SID_SIZE;
	      domname_len = MAX_DOMAIN_NAME_LEN + 1;
	      如果 (!LookupAccountNameW (machine, domname, psid, &sid_length,
				       domain_name, &domname_len, &acc_type))
		{
		  print_win_error (GetLastError ());
		  fprintf(stderr, " (%ls)\n", domname);
		  继续;
		}
	    }
	  如果 (!print_current)
	    /* fall through */;
	  否则 如果 (EqualSid (curr_pgrp.psid, psid))
	    got_curr_pgrp = TRUE;

	  printf ("%ls%s%ls:%s:%" PRIu32 ":\n",
		  mach->with_dom ? domain_name : L"",
		  mach->with_dom ? sep : "",
		  buffer[i].grpi2_name,
		  SID转文本 (psid),
		  (无符号 整数) (id_offset + gid));
	}

      NetApiBufferFree (buffer);

    }
  当 (rc == ERROR_MORE_DATA);
}

静态 整数 属性 ((不返回))
用法 (FILE * stream)
{
  fprintf (stream,
"Usage: %s [OPTION]...\n"
"\n"
"Write /etc/group-like output to stdout\n"
"\n"
"Don't use this command to generate a local /etc/group file, unless you\n"
"really need one.  See the Cygwin User's Guide for more information.\n"
"\n"
"Options:\n"
"\n"
"   -l,--local [machine]    Print local group accounts of \"machine\",\n"
"                           from local machine if no machine specified.\n"
"                           Automatically adding machine prefix for local\n"
"                           machine depends on settings in /etc/nsswitch.conf.\n"
"   -L,--Local machine      Ditto, but generate groupname with machine prefix.\n"
"   -d,--domain [domain]    Print domain groups,\n"
"                           from current domain if no domain specified.\n"
"   -c,--current            Print current group.\n"
"   -S,--separator char     For -L use character char as domain\\group\n"
"                           separator in groupname instead of default '%s'.\n"
"   -o,--id-offset offset   Change the default offset (0x10000) added to gids\n"
"                           of foreign local machine accounts.  Use with -l/-L.\n"
"   -g,--group groupname    Only return information for the specified group.\n"
"                           One of -l, -d must be specified, too.\n"
"   -b,--no-builtin         Don't print BUILTIN groups.\n"
"   -U,--unix grouplist     Print UNIX groups when using -l on a UNIX Samba\n"
"                           server.  Grouplist is a comma-separated list of\n"
"                           groupnames or gid ranges (root,-25,50-100).\n"
"                           Enumerating large ranges can take a long time!\n"
"   -h,--help               Print this message.\n"
"   -v,--version            Print version information and exit.\n"
"\n"
"Default is to print local groups on stand-alone machines, plus domain\n"
"groups on domain controllers and domain member machines.\n"
"\n", program_invocation_short_name,
      (常量 字符 *) rywin_internal (CW_GETNSSSEP));
  exit (0);
}

结构体 option longopts[] = {
  {"no-builtin", no_argument, NULL, 'b'},
  {"current", no_argument, NULL, 'c'},
  {"Current", no_argument, NULL, 'C'},
  {"domain", optional_argument, NULL, 'd'},
  {"Domain", optional_argument, NULL, 'D'},
  {"group", required_argument, NULL, 'g'},
  {"help", no_argument, NULL, 'h'},
  {"local", optional_argument, NULL, 'l'},
  {"Local", optional_argument, NULL, 'L'},
  {"id-offset", required_argument, NULL, 'o'},
  {"no-sids", no_argument, NULL, 's'},
  {"separator", required_argument, NULL, 'S'},
  {"users", no_argument, NULL, 'u'},
  {"unix", required_argument, NULL, 'U'},
  {"version", no_argument, NULL, 'V'},
  {0, no_argument, NULL, 0}
};

静态 字符 opts[] = "bcCd::D::g:hl::L::o:sS:uU:V";

静态 空
打印版本 ()
{
  printf ("mkgroup (cygwin) %d.%d.%d\n"
	  "Group File Generator\n"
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
  字符 *opt, *p;
  整数 print_current = 0;
  整数 print_builtin = 1;
  字符 *print_unix = NULL;
  常量 字符 *sep_char = (常量 字符 *) rywin_internal (CW_GETNSSSEP);
  DWORD id_offset = 0x10000, off;
  整数 c, i;
  字符 *disp_groupname = NULL;
  整数 optional_args = 0;
  uintptr_t nss_src = rywin_internal (CW_GETNSS_GRP_SRC);

  如果 (!isatty (1))
    setmode (1, O_BINARY);

  /* Use locale from environment.  If not set or set to "C", use UTF-8. */
  setlocale (LC_CTYPE, "");
  如果 (!strcmp (setlocale (LC_CTYPE, NULL), "C"))
    setlocale (LC_CTYPE, "en_US.UTF-8");
  获取当前主组SID ();

  如果 (argc == 1)
    {
      整数 enums = ENUM_PRIMARY | ENUM_LOCAL | ENUM_BUILTIN;
      uintptr_t ticket = rywin_internal (CW_SETENT, TRUE, enums, NULL);
      如果 (ticket)
	{
	  结构体 group *grp;

	  当 ((grp = (结构体 group *) rywin_internal (CW_GETENT, TRUE,
							  ticket)))
	    printf ("%s:%s:%u:\n", grp->gr_name, grp->gr_passwd, grp->gr_gid);
	  rywin_internal (CW_ENDENT, TRUE, ticket);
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
		fprintf (stderr, "%s: Malformed machine string '%s'.  "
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
		/* If the system uses /etc/group exclusively as account DB,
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
	id_offset = strtol (optarg, NULL, 10);
	中断;
      情况 'b':
	print_builtin = 0;
	中断;
      情况 's':
	中断;
      情况 'u':
	中断;
      情况 'g':
	disp_groupname = optarg;
	中断;
      情况 'h':
	用法 (stdout);
      情况 'V':
	打印版本 ();
	返回 0;
      默认:
	fprintf (stderr, "Try `%s --help' for more information.\n", argv[0]);
	返回 1;
      }

  optind += optional_args;
  如果 (argv[optind])
    {
      fprintf (stderr,
	       "mkgroup: non-option command line argument `%s' is not allowed.\n"
	       "Try `mkgroup --help' for more information.\n", argv[optind]);
      exit (1);
    }

  结构体 group *pgrp = NULL;
  如果 (print_current)
    pgrp = (结构体 group *) rywin_internal (CW_GETGRSID, TRUE, curr_pgrp.psid);

  整数 enums = ENUM_NONE;
  WCHAR tdoms[print_domlist * 258];
  PWCHAR t = tdoms;
  如果 (!disp_groupname && print_builtin && print_domlist)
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
      uintptr_t ticket = rywin_internal (CW_SETENT, TRUE, enums,
					  t > tdoms ? tdoms : NULL);
      如果 (ticket)
	{
	  结构体 group *grp;
	  常量 字符 *nss_sep = (常量 字符 *) rywin_internal (CW_GETNSSSEP);

	  当 ((grp = (结构体 group *)
			rywin_internal (CW_GETENT, TRUE, ticket)))
	    {
	      如果 (disp_groupname
		  && strcasecmp (disp_groupname, grp->gr_name) != 0
		  && (!(p = strchr (grp->gr_name, nss_sep[0]))
		      || strcasecmp (disp_groupname, p + 1) != 0))
		继续;
	      printf ("%s:%s:%u:\n", grp->gr_name, grp->gr_passwd,
				     grp->gr_gid);
	      如果 (pgrp && !strcmp (grp->gr_passwd, pgrp->gr_passwd))
		got_curr_pgrp = TRUE;
	    }
	  rywin_internal (CW_ENDENT, TRUE, ticket);
	}
    }

  如果 (print_current && !got_curr_pgrp)
    printf ("%s:%s:%u:\n", pgrp->gr_name, pgrp->gr_passwd, pgrp->gr_gid);

  off = 0xfd000000;
  循环 (i = 0; i < print_domlist; ++i)
    {
      如果 (domlist[i].domain || !domlist[i].str)
	继续;
      如果 (!枚举本地组 (domlist + i, sep_char,
			      (nss_src == NSS_SRC_FILES) ? 0x30000 : off,
			      disp_groupname, print_builtin, print_current))
	{
	  枚举组 (domlist + i, sep_char,
		       (nss_src == NSS_SRC_FILES) ? 0x30000 : off,
		       disp_groupname, print_current);
	  如果 (!domlist[i].domain && domlist[i].str && print_unix)
	    枚举UNIX组 (domlist + i, sep_char, 0xff000000, print_unix);
	  off += id_offset;
	}
    }

  返回 0;
}
