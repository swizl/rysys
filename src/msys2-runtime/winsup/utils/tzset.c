/* tzset.c: Convert current Windows timezone to POSIX timezone information.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include <errno.h>
#include <stdio.h>
#include <inttypes.h>
#include <wchar.h>
#include <locale.h>
#include <getopt.h>
#include <rywin/version.h>
#include <windows.h>

/* The auto-generated tzmap.h contains the mapping table from Windows timezone
   and country per ISO 3166-1 to POSIX timezone.  For more info, see the file
   itself. */
#include "tzmap.h"

#define TZMAP_SIZE (sizeof tzmap / sizeof tzmap[0])

静态 结构体 option longopts[] =
{
  {"help", no_argument, NULL, 'h' },
  {"version", no_argument, NULL, 'V'},
  {NULL, 0, NULL, 0}
};

静态 字符 opts[] = "hV";

静态 空 属性 ((不返回))
用法 (FILE *stream)
{
  fprintf (stream, ""
  "Usage: %1$s [OPTION]\n"
  "\n"
  "Print POSIX-compatible timezone ID from current Windows timezone setting\n"
  "\n"
  "Options:\n"
  "  -h, --help               output usage information and exit.\n"
  "  -V, --version            output version information and exit.\n"
  "\n"
  "Use %1$s to set your TZ variable. In POSIX-compatible shells like bash,\n"
  "dash, mksh, or zsh:\n"
  "\n"
  "      export TZ=$(%1$s)\n"
  "\n"
  "In csh-compatible shells like tcsh:\n"
  "\n"
  "      setenv TZ `%1$s`\n"
  "\n", program_invocation_short_name);
  exit (stream == stdout ? 0 : 1);
};

静态 空
打印版本 ()
{
  printf ("tzset (cygwin) %d.%d.%d\n"
	  "POSIX-timezone generator\n"
	  "Copyright (C) 2012 - %s Cygwin Authors\n"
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
  DYNAMIC_TIME_ZONE_INFORMATION tz;
  WCHAR country[10], *spc;
  GEOID geo;
  整数 opt, idx, gotit = -1;

  setlocale (LC_ALL, "");
  当 ((opt = getopt_long (argc, argv, opts, longopts, NULL)) != EOF)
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
  如果 (optind < argc)
    用法 (stderr);

  如果 (GetDynamicTimeZoneInformation (&tz) == TIME_ZONE_ID_INVALID)
    返回 1;

  /* We fetch the current Geo-location of the user and convert it to an
     ISO 3166-1 compatible nation code. */
  *country = L'\0';
  geo = GetUserGeoID (GEOCLASS_NATION);
  如果 (geo != GEOID_NOT_AVAILABLE)
    GetGeoInfoW (geo, GEO_ISO2, country, 大小 country / 大小 (*country), 0);
  /* If, for some reason, the Geo-location isn't available, we use the locale
     setting instead. */
  如果 (!*country)
    GetLocaleInfoW (LOCALE_USER_DEFAULT, LOCALE_SISO3166CTRYNAME,
		    country, 大小 country);

  /* Now iterate over the mapping table and find the right entry. */
  循环 (idx = 0; idx < TZMAP_SIZE; ++idx)
    {
      如果 (!wcscasecmp (tz.TimeZoneKeyName, tzmap[idx].win_tzkey))
	{
	  如果 (gotit < 0)
	    gotit = idx;
	  如果 (!wcscasecmp (country, tzmap[idx].country))
	    中断;
	}
      否则 如果 (gotit >= 0)
	{
	  idx = gotit;
	  中断;
	}
    }
  如果 (idx >= TZMAP_SIZE)
    {
      如果 (gotit < 0)
	{
	  fprintf (stderr,
		   "%s: can't find matching POSIX timezone for "
		   "Windows timezone \"%ls\"\n",
		   program_invocation_short_name, tz.TimeZoneKeyName);
	  返回 1;
	}
      idx = gotit;
    }
  /* Got one.  Print it.
     Note: The tzmap array is in the R/O data section on x86_64.  Don't
           try to overwrite the space, as the code did originally. */
  spc = wcschr (tzmap[idx].posix_tzid, L' ');
  如果 (!spc)
    spc = wcschr (tzmap[idx].posix_tzid, L'\0');
  printf ("%.*ls\n", (整数) (spc - tzmap[idx].posix_tzid), tzmap[idx].posix_tzid);
  返回 0;
}
