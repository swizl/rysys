/* cygpath.cc -- convert pathnames between Windows and Unix format

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include <locale.h>
#include <stdlib.h>
#include <limits.h>
#include <getopt.h>
#include <io.h>
#include <sys/fcntl.h>
#include <sys/cygwin.h>
#include <rywin/version.h>
#include <ctype.h>
#include <wctype.h>
#include <errno.h>

#define NOCOMATTRIBUTE
#include <windows.h>
#include <userenv.h>
#include <shlobj.h>
#include <ntdef.h>
#include <ntdll.h>

#include "wide_path.h"

静态 字符 *prog_name;
静态 字符 *file_arg, *output_arg;
静态 整数 path_flag, unix_flag, windows_flag, absolute_flag, cygdrive_flag;
静态 整数 shortname_flag, longname_flag, rootlocal_flag;
静态 整数 ignore_flag, allusers_flag, output_flag;
静态 整数 mixed_flag, options_from_file_flag, mode_flag;
静态 UINT codepage;

静态 常量 字符 *format_type_arg;

静态 结构体 option long_options[] = {
  {(字符 *) "absolute", no_argument, NULL, 'a'},
  {(字符 *) "close", required_argument, NULL, 'c'},
  {(字符 *) "dos", no_argument, NULL, 'd'},
  {(字符 *) "file", required_argument, NULL, 'f'},
  {(字符 *) "help", no_argument, NULL, 'h'},
  {(字符 *) "ignore", no_argument, NULL, 'i'},
  {(字符 *) "long-name", no_argument, NULL, 'l'},
  {(字符 *) "mixed", no_argument, NULL, 'm'},
  {(字符 *) "mode", no_argument, NULL, 'M'},
  {(字符 *) "option", no_argument, NULL, 'o'},
  {(字符 *) "path", no_argument, NULL, 'p'},
  {(字符 *) "proc-cygdrive", no_argument, NULL, 'U'},
  {(字符 *) "short-name", no_argument, NULL, 's'},
  {(字符 *) "type", required_argument, NULL, 't'},
  {(字符 *) "root-local", no_argument, NULL, 'L'},
  {(字符 *) "unix", no_argument, NULL, 'u'},
  {(字符 *) "version", no_argument, NULL, 'V'},
  {(字符 *) "windows", no_argument, NULL, 'w'},
  {(字符 *) "allusers", no_argument, NULL, 'A'},
  {(字符 *) "desktop", no_argument, NULL, 'D'},
  {(字符 *) "homeroot", no_argument, NULL, 'H'},
  {(字符 *) "mydocs", no_argument, NULL, 'O'},
  {(字符 *) "smprograms", no_argument, NULL, 'P'},
  {(字符 *) "sysdir", no_argument, NULL, 'S'},
  {(字符 *) "windir", no_argument, NULL, 'W'},
  {(字符 *) "folder", required_argument, NULL, 'F'},
  {(字符 *) "codepage", required_argument, NULL, 'C'},
  {0, no_argument, 0, 0}
};

静态 字符 options[] = "ac:df:hilmMoprst:uUVwAC:DHOPSWF:";

静态 空 属性 ((不返回))
用法 (FILE * stream, 整数 status)
{
  如果 (!ignore_flag || !status)
    fprintf (stream, "\
Usage: %1$s (-d|-m|-u|-w|-t TYPE) [-f FILE] [OPTION]... NAME...\n\
       %1$s [-c HANDLE] \n\
       %1$s [-ADHOPSW] \n\
       %1$s [-F ID] \n\
\n\
Convert Unix and Windows format paths, or output system path information\n\
\n\
Output type options:\n\
\n\
  -d, --dos             print DOS (short) form of NAMEs (C:\\PROGRA~1\\)\n\
  -m, --mixed           like --windows, but with regular slashes (C:/WINNT)\n\
  -M, --mode            report on mode of file (binmode or textmode)\n\
  -u, --unix            (default) print Unix form of NAMEs (/cygdrive/c/winnt)\n\
  -w, --windows         print Windows form of NAMEs (C:\\WINNT)\n\
  -t, --type TYPE       print TYPE form: 'dos', 'mixed', 'unix', or 'windows'\n\
\n\
Path conversion options:\n\
\n\
  -a, --absolute        output absolute path\n\
  -l, --long-name       print Windows long form of NAMEs (with -w, -m only,\n\
                        don't mix with -r and -s)\n\
  -r, --root-local      print Windows path with root-local path prefix (\\\\?\\,\n\
                        with -w only, don't mix with -l and -s)\n\
  -p, --path            NAME is a PATH list (i.e., '/bin:/usr/bin')\n\
  -U, --proc-cygdrive   Emit /proc/cygdrive path instead of cygdrive prefix\n\
                        when converting Windows path to UNIX path.\n\
  -s, --short-name      print DOS (short) form of NAMEs (with -w, -m only,\n\
                        don't mix with -l and -r)\n\
  -C, --codepage CP     print DOS, Windows, or mixed pathname in Windows\n\
                        codepage CP.  CP can be a numeric codepage identifier,\n\
                        or one of the reserved words ANSI, OEM, or UTF8.\n\
                        If this option is missing, %1$s defaults to the\n\
                        character set defined by the current locale.\n\
\n\
System information:\n\
\n\
  -A, --allusers        use `All Users' instead of current user for -D, -O, -P\n\
  -D, --desktop         output `Desktop' directory and exit\n\
  -H, --homeroot        output `Profiles' directory (home root) and exit\n\
  -O, --mydocs          output `My Documents' directory and exit\n\
  -P, --smprograms      output Start Menu `Programs' directory and exit\n\
  -S, --sysdir          output system directory and exit\n\
  -W, --windir          output `Windows' directory and exit\n\
  -F, --folder ID       output special folder with numeric ID and exit\n\
", prog_name);
  如果 (ignore_flag)
    /* nothing to do */;
  否则 如果 (stream != stdout)
    fprintf(stream, "Try `%s --help' for more information.\n", prog_name);
  否则
    {
      fprintf (stream, "\
\n\
Other options:\n\
\n\
  -f, --file FILE       read FILE for input; use - to read from STDIN\n\
  -o, --option          read options from FILE as well (for use with --file)\n\
  -c, --close HANDLE    close HANDLE (for use in captured process)\n\
  -i, --ignore          ignore missing argument\n\
  -h, --help            output usage information and exit\n\
  -V, --version         output version information and exit\n\
\n");
    }
  exit (ignore_flag ? 0 : status);
}

静态 内联 BOOLEAN
分配Unicode字符串 (PUNICODE_STRING uni, ULONG size)
{
  uni->Length = 0;
  uni->MaximumLength = size / 大小 (WCHAR);
  uni->Buffer = (WCHAR *) malloc (size);
  返回 uni->Buffer != NULL;
}

静态 size_t
宽字符转多字节 (字符 *dest, 常量 宽字符 *src, size_t n)
{
  如果 (codepage)
    返回 WideCharToMultiByte (codepage, 0, src, -1, dest, n, NULL, NULL);
  否则
    返回 wcstombs (dest, src, n);
}

#define	HARDDISK_PREFIX		L"\\Device\\Harddisk"
#define	GLOBALROOT_PREFIX	"\\\\.\\GLOBALROOT"

静态 字符 *
取设备名 (字符 *path)
{
  UNICODE_STRING ntdev, tgtdev, ntdevdir;
  ANSI_STRING ans;
  OBJECT_ATTRIBUTES ntobj;
  NTSTATUS status;
  HANDLE lnk, dir;
  布尔类型 got_one = 假;
  字符 *ret = strdup (path);
  PDIRECTORY_BASIC_INFORMATION odi = (PDIRECTORY_BASIC_INFORMATION)
				     alloca (4096);
  BOOLEAN restart;
  ULONG cont;

  如果 (!strncasecmp (path, GLOBALROOT_PREFIX "\\", 大小 (GLOBALROOT_PREFIX)))
    path += 大小 (GLOBALROOT_PREFIX) - 1;
  如果 (strncasecmp (path, "\\Device\\", 8))
    返回 ret;

  如果 (!分配Unicode字符串 (&ntdev, 65534))
    返回 ret;
  如果 (!分配Unicode字符串 (&tgtdev, 65534))
    返回 ret;
  RtlInitAnsiString (&ans, path);
  RtlAnsiStringToUnicodeString (&ntdev, &ans, FALSE);

  /* First check if the given device name is a symbolic link itself.  If so,
     query it and use the new name as actual device name to search for in the
     DOS device name directory.  If not, just use the incoming device name. */
  InitializeObjectAttributes (&ntobj, &ntdev, OBJ_CASE_INSENSITIVE, NULL, NULL);
  status = NtOpenSymbolicLinkObject (&lnk, SYMBOLIC_LINK_QUERY, &ntobj);
  如果 (NT_SUCCESS (status))
    {
      status = NtQuerySymbolicLinkObject (lnk, &tgtdev, NULL);
      NtClose (lnk);
      如果 (!NT_SUCCESS (status))
	跳转 out;
      RtlCopyUnicodeString (&ntdev, &tgtdev);
    }
  否则 如果 (status != STATUS_OBJECT_TYPE_MISMATCH
	   && status != STATUS_OBJECT_PATH_SYNTAX_BAD)
    跳转 out;

  循环 (整数 i = 0; i < 2; ++i)
    {
      /* There are two DOS device directories, the local and the global dir.
	 Try both, local first. */
      RtlInitUnicodeString (&ntdevdir, i ? L"\\GLOBAL??" : L"\\??");

      /* Open the directory... */
      InitializeObjectAttributes (&ntobj, &ntdevdir, OBJ_CASE_INSENSITIVE,
				  NULL, NULL);
      status = NtOpenDirectoryObject (&dir, DIRECTORY_QUERY, &ntobj);
      如果 (!NT_SUCCESS (status))
	中断;

      /* ...and scan it. */
      循环 (restart = TRUE, cont = 0;
	   NT_SUCCESS (NtQueryDirectoryObject (dir, odi, 4096, TRUE,
					       restart, &cont, NULL));
	   restart = FALSE)
	{
	  /* For each entry check if it's a symbolic link. */
	  InitializeObjectAttributes (&ntobj, &odi->ObjectName,
				      OBJ_CASE_INSENSITIVE, dir, NULL);
	  status = NtOpenSymbolicLinkObject (&lnk, SYMBOLIC_LINK_QUERY, &ntobj);
	  如果 (!NT_SUCCESS (status))
	    继续;
	  tgtdev.Length = 0;
	  tgtdev.MaximumLength = 512;
	  /* If so, query it and compare the target of the symlink with the
	     incoming device name. */
	  status = NtQuerySymbolicLinkObject (lnk, &tgtdev, NULL);
	  NtClose (lnk);
	  如果 (!NT_SUCCESS (status))
	    继续;
	  如果 (tgtdev.Length /* There's actually a symlink pointing to an
			       empty string: \??\GLOBALROOT -> "" */
	      && RtlEqualUnicodePathPrefix (&ntdev, &tgtdev, TRUE))
	    {
	      /* If the comparison succeeds, the name of the directory entry is
		 a valid DOS device name, if prepended with "\\.\".  Return that
		 valid DOS path. */
	      宽字符 *trailing = NULL;
	      如果 (ntdev.Length > tgtdev.Length)
		trailing = ntdev.Buffer + tgtdev.Length / 大小 (WCHAR);
	      ULONG len = RtlUnicodeStringToAnsiSize (&odi->ObjectName);
	      如果 (trailing)
		len += 宽字符转多字节 (NULL, trailing, 0);
	      free (ret);
	      ret = (字符 *) malloc (len + 4);
	      strcpy (ret, "\\\\.\\");
	      ans.Length = 0;
	      ans.MaximumLength = len;
	      ans.Buffer = ret + 4;
	      RtlUnicodeStringToAnsiString (&ans, &odi->ObjectName, FALSE);
	      如果 (trailing)
		宽字符转多字节 (ans.Buffer + ans.Length, trailing,
			     ans.MaximumLength - ans.Length);
	      ans.Buffer[ans.MaximumLength - 1] = '\0';
	      got_one = 真;
	      /* Special case for local disks:  It's most feasible if the
		 DOS device name reflects the DOS drive, so we check for this
		 explicitly and only return prematurely if so. */
	      如果 (ntdev.Length < wcslen (HARDDISK_PREFIX)
		  || wcsncasecmp (ntdev.Buffer, HARDDISK_PREFIX, 8) != 0
		  || (odi->ObjectName.Length == 2 * 大小 (WCHAR)
		      && odi->ObjectName.Buffer[1] == L':'))
		{
		  如果 (trailing)
		    {
		      /* If there's a trailing path, it's a perfectly valid
			 DOS pathname without the \\.\ prefix.  Unless it's
			 longer than MAX_PATH - 1 in which case it needs
			 the \\?\ prefix. */
		      如果 ((len = strlen (ret + 4)) >= MAX_PATH)
			ret[2] = '?';
		      否则
			memmove (ret, ret + 4, strlen (ret + 4) + 1);
		    }
		  NtClose (dir);
		  跳转 out;
		}
	    }
	}
      NtClose (dir);
    }

out:
  free (tgtdev.Buffer);
  free (ntdev.Buffer);
  如果 (!got_one)
    {
      free (ret);
      ret = (字符 *) malloc (大小 (GLOBALROOT_PREFIX) + strlen (path));
      如果 (ret)
      	stpcpy (stpcpy (ret, GLOBALROOT_PREFIX), path);
    }
  返回 ret;
}

静态 字符 *
取设备路径 (字符 *path)
{
  字符 *sbuf;
  字符 *ptr;
  整数 n = 1;

  ptr = path;
  当 ((ptr = strchr (ptr, ';')))
    {
      ptr++;
      n++;
    }

  字符 *paths[n];
  DWORD acc = 0;
  整数 i;
  如果 (!n)
    返回 strdup ("");

  循环 (i = 0, ptr = path; ptr; i++)
    {
      字符 *next = ptr;
      ptr = strchr (ptr, ';');
      如果 (ptr)
	*ptr++ = 0;
      paths[i] = 取设备名 (next);
      acc += strlen (paths[i]) + 1;
    }

  sbuf = (字符 *) malloc (acc + 1);
  如果 (sbuf == NULL)
    {
      fprintf (stderr, "%s: out of memory\n", prog_name);
      exit (1);
    }

  sbuf[0] = '\0';
  循环 (i = 0; i < n; i++)
    {
      strcat (strcat (sbuf, paths[i]), ";");
      free (paths[i]);
    }

  strchr (sbuf, '\0')[-1] = '\0';
  返回 sbuf;
}

静态 字符 *
取短路径 (字符 *path)
{
  宽字符 *sbuf;
  宽字符 *sptr;
  字符 *next;
  字符 *ptr = path;
  字符 *end = strrchr (path, 0);
  DWORD acc = 0;
  DWORD len;

  当 (ptr != NULL)
    {
      next = ptr;
      ptr = strchr (ptr, ';');
      如果 (ptr)
	*ptr++ = 0;
      wide_path wpath (next);
      len = GetShortPathNameW (wpath, NULL, 0);
      如果 (!len)
	{
	  fprintf (stderr, "%s: cannot create short name of %s\n",
		   prog_name, next);
	  exit (2);
	}
      acc += len + 1;
    }
  sptr = sbuf = (宽字符 *) malloc ((acc + 1) * 大小 (宽字符));
  如果 (sbuf == NULL)
    {
      fprintf (stderr, "%s: out of memory\n", prog_name);
      exit (1);
    }
  ptr = path;
  循环 (;;)
    {
      wide_path wpath (ptr);
      len = GetShortPathNameW (wpath, sptr, acc);
      如果 (!len)
	{
	  fprintf (stderr, "%s: cannot create short name of %s\n",
		   prog_name, ptr);
	  exit (2);
	}

      ptr = strrchr (ptr, 0);
      sptr = wcsrchr (sptr, 0);
      如果 (ptr == end)
	中断;
      *sptr = L';';
      ++ptr, ++sptr;
      acc -= len + 1;
    }
  len = 宽字符转多字节 (NULL, sbuf, 0) + 1;
  ptr = (字符 *) malloc (len);
  如果 (ptr == NULL)
    {
      fprintf (stderr, "%s: out of memory\n", prog_name);
      exit (1);
    }
  宽字符转多字节 (ptr, sbuf, len);
  free (sbuf);
  返回 ptr;
}

静态 字符 *
取短名 (常量 字符 *filename)
{
  宽字符 buf[32768];
  字符 *sbuf;
  wide_path wpath (filename);
  DWORD len = GetShortPathNameW (wpath, buf, 32768);
  如果 (!len)
    {
      fprintf (stderr, "%s: cannot create short name of %s\n",
	       prog_name, filename);
      exit (2);
    }
  len = 宽字符转多字节 (NULL, buf, 0) + 1;
  sbuf = (字符 *) malloc (len);
  如果 (sbuf == NULL)
    {
      fprintf (stderr, "%s: out of memory\n", prog_name);
      exit (1);
    }
  宽字符转多字节 (sbuf, buf, len);
  返回 sbuf;
}

静态 字符 *
取长名 (常量 字符 *filename, DWORD& len)
{
  字符 *sbuf;
  宽字符 buf[32768];
  wide_path wpath (filename);

  如果 (!GetLongPathNameW (wpath, buf, 32768))
    wcscpy (buf, wpath);
  len = 宽字符转多字节 (NULL, buf, 0);
  sbuf = (字符 *) malloc (len + 1);
  如果 (!sbuf)
    {
      fprintf (stderr, "%s: out of memory\n", prog_name);
      exit (1);
    }
  宽字符转多字节 (sbuf, buf, len + 1);
  返回 sbuf;
}

静态 字符 *
取本地根路径名 (常量 字符 *filename, DWORD& len)
{
  如果 (!strncmp (filename, "\\\\?\\", 4))
    返回 strdup (filename);

  字符 *buf = (字符 *) malloc (strlen (filename) + 7);
  如果 (!buf)
    {
      fprintf (stderr, "%s: out of memory\n", prog_name);
      exit (1);
    }

  字符 *p = stpcpy (buf, "\\\\?\\");
  如果 (!strncmp (filename, "\\\\", 2))
    {
      p = stpcpy (p, "UNC");
      ++filename;
    }
  stpcpy (p, filename);
  返回 buf;
}

静态 字符 *
取长路径 (字符 *path)
{
  字符 *sbuf;
  字符 *ptr;
  整数 n = 1;

  ptr = path;
  当 ((ptr = strchr (ptr, ';')))
    {
      ptr++;
      n++;
    }

  字符 *paths[n];
  DWORD acc = 0;
  整数 i;
  如果 (!n)
    返回 strdup ("");

  循环 (i = 0, ptr = path; ptr; i++)
    {
      DWORD len;
      字符 *next = ptr;
      ptr = strchr (ptr, ';');
      如果 (ptr)
	*ptr++ = 0;
      paths[i] = 取长名 (next, len);
      acc += len + 1;
    }

  sbuf = (字符 *) malloc (acc + 1);
  如果 (sbuf == NULL)
    {
      fprintf (stderr, "%s: out of memory\n", prog_name);
      exit (1);
    }

  sbuf[0] = '\0';
  循环 (i = 0; i < n; i++)
    {
      strcat (strcat (sbuf, paths[i]), ";");
      free (paths[i]);
    }

  strchr (sbuf, '\0')[-1] = '\0';
  返回 sbuf;
}

静态 空
转换斜杠 (字符* name)
{
  当 ((name = strchr (name, '\\')) != NULL)
    {
      如果 (*name == '\\')
	*name = '/';
       name++;
   }
}

静态 布尔类型
取特殊文件夹 (PWCHAR wpath, 整数 id)
{
  LPITEMIDLIST pidl = 0;
  如果 (SHGetSpecialFolderLocation (NULL, id, &pidl) != S_OK)
    返回 假;
  如果 (!SHGetPathFromIDListW (pidl, wpath) || !wpath[0])
    返回 假;
  返回 真;
}

静态 空
执行系统文件夹 (字符 option)
{
  WCHAR wbuf[MAX_PATH];
  字符 buf[PATH_MAX];

  wbuf[0] = L'\0';
  开关 (option)
    {
    情况 'D':
      取特殊文件夹 (wbuf, allusers_flag ? CSIDL_COMMON_DESKTOPDIRECTORY
					     : CSIDL_DESKTOPDIRECTORY);
      中断;

    情况 'P':
      取特殊文件夹 (wbuf, allusers_flag ? CSIDL_COMMON_PROGRAMS
					     : CSIDL_PROGRAMS);
      中断;

    情况 'O':
      取特殊文件夹 (wbuf, allusers_flag ? CSIDL_COMMON_DOCUMENTS
					     : CSIDL_PERSONAL);
      中断;

    情况 'F':
      {
	整数 val = -1, len = -1;
	如果 (!(sscanf (output_arg, "%i%n", &val, &len) == 1
	      && len == (整数) strlen (output_arg) && val >= 0))
	  {
	    fprintf (stderr, "%s: syntax error in special folder ID %s\n",
		     prog_name, output_arg);
	    exit (1);
	  }
	取特殊文件夹 (wbuf, val);
      }
      中断;

    情况 'H':
      {
	DWORD len = MAX_PATH;
	GetProfilesDirectoryW (wbuf, &len);
      }
      中断;

    情况 'S':
      GetSystemDirectoryW (wbuf, MAX_PATH);
      中断;

    情况 'W':
      GetSystemWindowsDirectoryW (wbuf, MAX_PATH);
      中断;

    默认:
      用法 (stderr, 1);
    }

  如果 (!wbuf[0])
    {
      fprintf (stderr, "%s: failed to retrieve special folder path\n",
	       prog_name);
      返回;
    }
  否则 如果 (!windows_flag)
    {
      /* The system folders are not necessarily case-correct.  To allow
	 case-sensitivity, try to correct the case.  Note that this only
	 works for local filesystems. */
      如果 (iswalpha (wbuf[0]) && wbuf[1] == L':' && wbuf[2] == L'\\')
	{
	  OBJECT_ATTRIBUTES attr;
	  NTSTATUS status;
	  HANDLE h;
	  IO_STATUS_BLOCK io;
	  UNICODE_STRING upath;
	  常量 ULONG size = 大小 (FILE_NAME_INFORMATION)
			     + PATH_MAX * 大小 (WCHAR);
	  PFILE_NAME_INFORMATION pfni = (PFILE_NAME_INFORMATION) alloca (size);

	  /* Avoid another buffer, reuse pfni. */
	  wcpcpy (wcpcpy (pfni->FileName, L"\\??\\"), wbuf);
	  RtlInitUnicodeString (&upath, pfni->FileName);
	  InitializeObjectAttributes (&attr, &upath, OBJ_CASE_INSENSITIVE,
				      NULL, NULL);
	  status = NtOpenFile (&h, READ_CONTROL, &attr, &io,
			       FILE_SHARE_VALID_FLAGS, FILE_OPEN_REPARSE_POINT);
	  如果 (NT_SUCCESS (status))
	    {
	      status = NtQueryInformationFile (h, &io, pfni, size,
					       FileNameInformation);
	      如果 (NT_SUCCESS (status))
		{
		  pfni->FileName[pfni->FileNameLength / 大小 (WCHAR)] = L'\0';
		  wcscpy (wbuf + 2, pfni->FileName);
		}
	      NtClose (h);
	    }
	}
      如果 (rywin_conv_path (CCP_WIN_W_TO_POSIX | cygdrive_flag,
			    wbuf, buf, PATH_MAX))
	fprintf (stderr, "%s: error converting \"%ls\" - %s\n",
		 prog_name, wbuf, strerror (errno));
    }
  否则
    {
      如果 (shortname_flag)
	/* System paths are never longer than MAX_PATH.  The buffer pointers
	   in a call to GetShortPathNameW may point to the same buffer. */
	GetShortPathNameW (wbuf, wbuf, MAX_PATH);
      宽字符转多字节 (buf, wbuf, MAX_PATH);
      如果 (mixed_flag)
	转换斜杠 (buf);
    }
  printf ("%s\n", buf);
}

静态 空
报告模式 (字符 *filename)
{
  开关 (rywin_internal (CW_GET_BINMODE, filename))
    {
    情况 O_BINARY:
      printf ("%s: binary\n", filename);
      中断;
    情况 O_TEXT:
      printf ("%s: text\n", filename);
      中断;
    默认:
      fprintf (stderr, "%s: file '%s' - %s\n", prog_name,
	       filename, strerror (errno));
      中断;
    }
}

静态 空
执行路径转换 (字符 *filename)
{
  字符 *buf = NULL, *tmp;
  宽字符 *buf2 = NULL;
  DWORD len = 32768;
  ssize_t err;
  布尔类型 print_tmp = 假;
  cygwin_conv_path_t conv_func =
		      (unix_flag ? CCP_WIN_W_TO_POSIX : CCP_POSIX_TO_WIN_W)
		      | absolute_flag | cygdrive_flag;

  如果 (!filename || !filename[0])
    {
      如果 (ignore_flag)
	返回;
      fprintf (stderr, "%s: can't convert empty path\n", prog_name);
      exit (1);
    }

  buf = (字符 *) malloc (len);
  如果 (!unix_flag)
    buf2 = (宽字符 *) malloc (len * 大小 (宽字符));
  如果 (buf == NULL)
    {
      fprintf (stderr, "%s: out of memory\n", prog_name);
      exit (1);
    }

  如果 (path_flag)
    {
      如果 (unix_flag)
	{
	  wide_path wpath (filename, 假);
	  err = rywin_conv_path_list (conv_func, wpath, buf, len);
	}
      否则
	err = rywin_conv_path_list (conv_func, filename, buf2, len);
      如果 (err)
	{
	  fprintf (stderr, "%s: error converting \"%s\" - %s\n",
		   prog_name, filename, strerror (errno));
	  exit (1);
	}
      如果 (!unix_flag)
	{
	  宽字符转多字节 (buf, buf2, 32768);
	  buf = 取设备路径 (tmp = buf);
	  free (tmp);
	  如果 (shortname_flag)
	    {
	      buf = 取短路径 (tmp = buf);
	      free (tmp);
	    }
	  如果 (longname_flag)
	    {
	      buf = 取长路径 (tmp = buf);
	      free (tmp);
	    }
	  如果 (mixed_flag)
	    转换斜杠 (buf);
	}
    }
  否则
    {
      如果 (unix_flag)
	{
	  wide_path wpath (filename);
	  err = rywin_conv_path (conv_func, wpath, (空 *) buf, len);
	}
      否则
	err = rywin_conv_path (conv_func, filename, (空 *) buf2, len);
      如果 (err)
	{
	  fprintf (stderr, "%s: error converting \"%s\" - %s\n",
		   prog_name, filename, strerror (errno));
	  exit (1);
	}
      如果 (!unix_flag)
	{
	  宽字符转多字节 (buf, buf2, 32768);
	  buf = 取设备名 (tmp = buf);
	  free (tmp);
	  如果 (shortname_flag)
	    {
	      buf = 取短名 (tmp = buf);
	      free (tmp);
	    }
	  如果 (longname_flag)
	    {
	      buf = 取长名 (tmp = buf, len);
	      free (tmp);
	    }
	  如果 (rootlocal_flag)
	    {
	      buf = 取本地根路径名 (tmp = buf, len);
	      free (tmp);
	    }
	  tmp = buf;
	  如果 (!rootlocal_flag && strncmp (buf, "\\\\?\\", 4) == 0)
	    {
	      len = 0;
	      如果 (buf[5] == ':')
		len = 4;
	      否则 如果 (!strncmp (buf + 4, "UNC\\", 4))
		len = 6;
	      如果 (len && strlen (buf) < MAX_PATH + len)
		{
		  tmp += len;
		  如果 (len == 6)
		    *tmp = '\\';
		  print_tmp = 真;
		}
	    }
	  如果 (mixed_flag)
	    转换斜杠 (tmp);
	}
    }

  puts (print_tmp ? tmp : buf);
  如果 (buf2)
    free (buf2);
  如果 (buf)
    free (buf);
}

静态 空
打印版本 ()
{
  printf ("cygpath (cygwin) %d.%d.%d\n"
	  "Path Conversion Utility\n"
	  "Copyright (C) 1998 - %s Cygwin Authors\n"
	  "This is free software; see the source for copying conditions.  There is NO\n"
	  "warranty; not even for MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.\n",
	  CYGWIN_VERSION_DLL_MAJOR / 1000,
	  CYGWIN_VERSION_DLL_MAJOR % 1000,
	  CYGWIN_VERSION_DLL_MINOR,
	  strrchr (__DATE__, ' ') + 1);
}

静态 整数
处理选项 (整数 argc, 字符 **argv, 整数 from_file)
{
  整数 c, o = 0;
  path_flag = 0;
  unix_flag = 0;
  windows_flag = 0;
  shortname_flag = 0;
  longname_flag = 0;
  rootlocal_flag = 0;
  mixed_flag = 0;
  ignore_flag = 0;
  allusers_flag = 0;
  output_flag = 0;
  mode_flag = 0;
  codepage = 0;
  cygdrive_flag = 0;
  absolute_flag = CCP_RELATIVE;
  如果 (!from_file)
    options_from_file_flag = 0;
  optind = 0;
  当 ((c = getopt_long (argc, argv, options,
			   long_options, (整数 *) NULL)) != EOF)
    {
      开关 (c)
	{
	情况 'a':
	  absolute_flag = CCP_ABSOLUTE;
	  中断;

	情况 'c':
	  如果 (!optarg)
	    用法 (stderr, 1);
	  CloseHandle ((HANDLE) strtoul (optarg, NULL, 16));
	  中断;

	情况 'd':
	  windows_flag = 1;
	  shortname_flag = 1;
	  中断;

	情况 'f':
	  如果 (from_file || !optarg)
	    用法 (stderr, 1);
	  file_arg = optarg;
	  中断;

	情况 'M':
	  mode_flag = 1;
	  中断;

	情况 'o':
	  如果 (from_file)
	    用法 (stderr, 1);
	  options_from_file_flag = 1;
	  中断;

	情况 'p':
	  path_flag = 1;
	  中断;

	情况 'u':
	  unix_flag = 1;
	  中断;

	情况 'w':
	  windows_flag = 1;
	  中断;

	 情况 'm':
	  windows_flag = 1;
	  mixed_flag = 1;
	  中断;

	情况 'l':
	  longname_flag = 1;
	  中断;

	情况 's':
	  shortname_flag = 1;
	  中断;

	情况 'r':
	  rootlocal_flag = 1;
	  中断;

	情况 't':
	  如果 (!optarg)
	    用法 (stderr, 1);

	  format_type_arg = (*optarg == '=') ? (optarg + 1) : (optarg);
	  如果 (strcasecmp (format_type_arg, "dos") == 0)
	    {
	      windows_flag = 1;
	      shortname_flag = 1;
	    }
	  否则 如果 (!strcasecmp (format_type_arg, "mixed"))
	    {
	      windows_flag = 1;
	      mixed_flag = 1;
	    }
	  否则 如果 (!strcasecmp (format_type_arg, "unix"))
	    unix_flag = 1;
	  否则 如果 (!strcasecmp (format_type_arg, "windows"))
	    windows_flag = 1;
	  否则
	    用法 (stderr, 1);
	  中断;

	情况 'A':
	  allusers_flag = 1;
	  中断;

	情况 'U':
	  cygdrive_flag = CCP_PROC_CYGDRIVE;
	  中断;

	情况 'C':
	  如果 (!optarg)
	    用法 (stderr, 1);
	  如果 (!strcasecmp (optarg, "ANSI"))
	    codepage = GetACP ();
	  否则 如果 (!strcasecmp (optarg, "OEM"))
	    codepage = GetOEMCP ();
	  否则 如果 (!strcasecmp (optarg, "UTF8")
		   || !strcasecmp (optarg, "UTF-8"))
	    codepage = CP_UTF8;
	  否则
	    {
	      字符 *c;
	      codepage = (UINT) strtoul (optarg, &c, 10);
	      如果 (*c)
		用法 (stderr, 1);
	    }
	  中断;

	情况 'D':
	情况 'H':
	情况 'O':
	情况 'P':
	情况 'S':
	情况 'W':
	  ++output_flag;
	  o = c;
	  中断;

	情况 'F':
	  如果 (!optarg)
	    用法 (stderr, 1);
	  ++output_flag;
	  output_arg = optarg;
	  o = c;
	  中断;

	情况 'i':
	  ignore_flag = 1;
	  中断;

	情况 'h':
	  用法 (stdout, 0);

	情况 'V':
	  打印版本 ();
	  exit (0);

	默认:
	  fprintf (stderr, "Try `%s --help' for more information.\n",
		   prog_name);
	  exit (1);
	}
    }

  /* If none of the "important" flags are set, -u is default. */
  如果 (!unix_flag && !windows_flag && !mode_flag
      && (!from_file ? !options_from_file_flag : 1))
    unix_flag = 1;

  /* Only one of ... */
  如果 (unix_flag + windows_flag + mode_flag > 1
      + (!from_file ? options_from_file_flag : 0))
    用法 (stderr, 1);

  /* options_from_file_flag requires a file. */
  如果 (!from_file && options_from_file_flag && !file_arg)
    用法 (stderr, 1);

  /* longname, shortname and root-local don't play well together. */
  如果 (longname_flag + shortname_flag + rootlocal_flag > 1)
    用法 (stderr, 1);

  /* longname, shortname and root-local only make sense with Windows paths. */
  如果 ((longname_flag || shortname_flag || rootlocal_flag) && !windows_flag)
    用法 (stderr, 1);

  /* root-local with mixed mode doesn't make sense. */
  如果 (rootlocal_flag && mixed_flag)
    用法 (stderr, 1);

  返回 o;
}

静态 空
执行操作 (整数 argc, 字符 **argv, 整数 opt)
{
  如果 (output_flag)
    {
      如果 (argv[optind])
	用法 (stderr, 1);

      执行系统文件夹 (opt);
    }
  否则
    {
      如果 (optind > argc - 1)
	用法 (stderr, 1);

      循环 (整数 i = optind; argv[i]; i++)
	如果 (mode_flag)
	  报告模式 (argv[i]);
	否则
	  执行路径转换 (argv[i]);
    }
}

整数
main (整数 argc, 字符 **argv)
{
  整数 o;

  setlocale (LC_CTYPE, "");
  prog_name = program_invocation_short_name;

  o = 处理选项 (argc, argv, 0);

  如果 (!file_arg)
    执行操作 (argc, argv, o);
  否则
    {
      FILE *fp;
      字符 buf[PATH_MAX * 2 + 1];

      如果 (argv[optind])
	用法 (stderr, 1);

      如果 (strcmp (file_arg, "-"))
	{
	  如果 (!(fp = fopen (file_arg, "rt")))
	    {
	      perror ("cygpath");
	      exit (1);
	    }
	}
      否则
	{
	  fp = stdin;
	  setmode (0, O_TEXT);
	}
      setbuf (stdout, NULL);

      当 (fgets (buf, 大小 (buf), fp))
	{
	  整数 ac = 0;
	  字符 *av[4] = { NULL, NULL, NULL, NULL };
	  字符 *p = strchr (buf, '\n');
	  如果 (p)
	    *p = '\0';
	  p = buf;
	  av[ac++] = prog_name;
	  av[ac++] = p;
	  如果 (options_from_file_flag && *p == '-')
	    {
	      当 (*p && !isspace (*p))
		++p;
	      如果 (*p)
		{
		  *p++ = '\0';
		  当 (*p && isspace (*p))
		    ++p;
		  av[ac++] = p;
		}
	      o = 处理选项 (ac, av, 1);
	    }
	  否则
	    {
	      output_flag = 0;
	      optind = 1;
	    }
	  执行操作 (ac, av, o);
	}
    }
  exit (0);
}
