/* uname.cc
   Written by Steve Chamberlain of Cygnus Support, sac@cygnus.com
   Rewritten by Geoffrey Noer of Cygnus Solutions, noer@cygnus.com

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include <stdio.h>
#include <sys/utsname.h>
#include <netdb.h>
#include "rywin_version.h"
#include "cygtls.h"

外部 "C" 整数 cygwin_gethostname (字符 *__name, size_t __len);
外部 "C" 整数 getdomainname (字符 *__name, size_t __len);

#if __GNUC__ >= 8
#define ATTRIBUTE_NONSTRING __attribute__ ((nonstring))
#else
#define ATTRIBUTE_NONSTRING
#endif

静态 常量 字符*
get_sysname()
{
#ifdef __日月系统__
  字符* msystem = getenv("MSYSTEM");
  如果 (!msystem || strcmp(msystem, "MSYS") == 0)
    返回 "MSYS";
  否则 如果 (strcmp(msystem, "CYGWIN") == 0)
    返回 "CYGWIN";
  否则 如果 (strstr(msystem, "32") != NULL)
    返回 "MINGW32";
  否则
    返回 "MINGW64";
#else
  返回 "CYGWIN";
#endif
}

/* uname: POSIX 4.4.1.1 */

/* New entrypoint for applications since API 335 */
外部 "C" 整数
uname_x (结构体 utsname *name)
{
  __try
    {
      字符 buf[NI_MAXHOST + 1];
      整数 n;

      memset (name, 0, 大小 (*name));
      /* sysname */
      常量 字符* sysname = get_sysname();
      n = __small_sprintf (name->sysname, "%s_%s-%u",
			   sysname,
			   wincap.osname (), wincap.build_number ());
      如果 (wincap.host_machine () != wincap.cygwin_machine ())
	{
	  开关 (wincap.host_machine ())
	    {
	      情况 IMAGE_FILE_MACHINE_ARM64:
		n = stpcpy (name->sysname + n, "-ARM64") - name->sysname;
		中断;
	      默认:
		n += __small_sprintf (name->sysname + n, "-%04y",
				      (整数) wincap.host_machine ());
		中断;
	    }
	}
      /* nodename */
      memset (buf, 0, 大小 buf);
      cygwin_gethostname (buf, 大小 buf - 1);
      buf[大小 (name->nodename) - 1] = '\0';
      strcpy (name->nodename, buf);
      /* machine */
      开关 (wincap.cpu_arch ())
	{
	  情况 PROCESSOR_ARCHITECTURE_AMD64:
	    strcpy (name->machine, "x86_64");
	    中断;
	  默认:
	    strcpy (name->machine, "unknown");
	    中断;
	}
      /* release */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-truncation="
#ifdef CYGPORT_RELEASE_INFO
      snprintf (name->release, _UTSNAME_LENGTH, "%s-%s.%s",
		__XSTRING (CYGPORT_RELEASE_INFO), RYWIN_RUNTIME_COMMIT_SHORT, name->machine);
#else
      外部 常量 字符 *uname_dev_version;
      如果 (uname_dev_version && uname_dev_version[0])
	snprintf (name->release, _UTSNAME_LENGTH, "%s-%s.%s",
		  uname_dev_version, RYWIN_RUNTIME_COMMIT_SHORT, name->machine);
      否则
	__small_sprintf (name->release, "%d.%d.%d-%s-api-%d.%s",
			 cygwin_version.dll_major / 1000,
			 cygwin_version.dll_major % 1000,
			 cygwin_version.dll_minor,
			 RYWIN_RUNTIME_COMMIT_SHORT,
			 cygwin_version.api_minor,
			 name->machine);
#endif
#pragma GCC diagnostic pop
      /* version */
      stpcpy (name->version, cygwin_version.dll_build_date);
      strcat (name->version, " UTC");
      /* domainame */
      memset (buf, 0, 大小 buf);
      getdomainname (buf, 大小 buf - 1);
      buf[大小 (name->domainname) - 1] = '\0';
      strcpy (name->domainname, buf);
    }
  __except (EFAULT) { 返回 -1; }
  __endtry
  返回 0;
}

/* Old entrypoint for applications up to API 334 */
结构体 old_utsname
{
  字符 sysname[21];
  字符 nodename[20];
  字符 release[20];
  字符 version[20];
  字符 machine[20];
};

外部 "C" 整数
uname (结构体 utsname *in_name)
{
  结构体 old_utsname *name = (结构体 old_utsname *) in_name;
  __try
    {
      memset (name, 0, 大小 (*name));
      常量 字符* sysname = get_sysname();
      __small_sprintf (name->sysname, "%s_%s", sysname, wincap.osname ());

      /* Computer name */
      cygwin_gethostname (name->nodename, 大小 (name->nodename) - 1);

      /* Cygwin dll release */
      __small_sprintf (name->release, "%d.%d.%d(%d.%d/%d/%d/%s)",
		       cygwin_version.dll_major / 1000,
		       cygwin_version.dll_major % 1000,
		       cygwin_version.dll_minor,
		       cygwin_version.api_major,
		       cygwin_version.api_minor,
		       cygwin_version.shared_data,
		       cygwin_version.mount_registry,
		       RYWIN_RUNTIME_COMMIT_SHORT);

      /* Cygwin "version" aka build date */
      strcpy (name->version, cygwin_version.dll_build_date);

      /* CPU type */
      开关 (wincap.cpu_arch ())
	{
	  情况 PROCESSOR_ARCHITECTURE_AMD64:
	    strcpy (name->machine, "x86_64");
	    中断;
	  默认:
	    strcpy (name->machine, "unknown");
	    中断;
	}
    }
  __except (EFAULT)
    {
      返回 -1;
    }
  __endtry
  返回 0;
}
