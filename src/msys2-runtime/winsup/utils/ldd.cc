/* Copyright (c) 2009, 2010, 2011, 2013  Chris Faylor

  All rights reserved.

  Redistribution and use in source and binary forms, with or without
  modification, are permitted provided that the following conditions are met:

  1. Redistributions of source code must retain the above copyright
     notice, this list of conditions and the following disclaimer.
  2. Redistributions in binary form must reproduce the above copyright
     notice, this list of conditions and the following disclaimer in the
     documentation and/or other materials provided with the distribution.

  THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDER AND CONTRIBUTORS "AS
  IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
  TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A
  PARTICULAR PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE COPYRIGHT
  OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
  SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED
  TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
  PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF
  LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING
  NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
  SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
*/

#include <errno.h>
#include <getopt.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <locale.h>
#include <sys/cygwin.h>
#include <rywin/version.h>
#include <unistd.h>
#include <libgen.h>

#include <windows.h>
#include <winternl.h>
#include <imagehlp.h>
#define PSAPI_VERSION 1
#include <psapi.h>

结构体 option longopts[] =
{
  {"help", no_argument, NULL, 'h'},
  {"verbose", no_argument, NULL, 'v'},
  {"version", no_argument, NULL, 'V'},
  {"data-relocs", no_argument, NULL, 'd'},
  {"function-relocs", no_argument, NULL, 'r'},
  {"unused", no_argument, NULL, 'u'},
  {0, no_argument, NULL, 0}
};
常量 字符 *opts = "dhruvV";

静态 整数 处理文件 (常量 宽字符 *);

静态 整数
报错 (常量 字符 *fmt, ...)
{
  va_list ap;
  va_start (ap, fmt);
  fprintf (stderr, "ldd: ");
  vfprintf (stderr, fmt, ap);
  fprintf (stderr, "\nTry `ldd --help' for more information.\n");
  exit (1);
}

静态 空 属性 ((不返回))
用法 ()
{
  printf ("Usage: %s [OPTION]... FILE...\n\
\n\
Print shared library dependencies\n\
\n\
  -h, --help              print this help and exit\n\
  -V, --version           print version information and exit\n\
  -r, --function-relocs   process data and function relocations\n\
                          (currently unimplemented)\n\
  -u, --unused            print unused direct dependencies\n\
                          (currently unimplemented)\n\
  -v, --verbose           print all information\n\
                          (currently unimplemented)\n",
	   program_invocation_short_name);
  exit (0);
}

静态 空
打印版本 ()
{
  printf ("ldd (cygwin) %d.%d.%d\n"
	  "Print shared library dependencies\n"
	  "Copyright (C) 2009 - %s Chris Faylor\n"
	  "This is free software; see the source for copying conditions.  There is NO\n"
	  "warranty; not even for MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.\n",
	  CYGWIN_VERSION_DLL_MAJOR / 1000,
	  CYGWIN_VERSION_DLL_MAJOR % 1000,
	  CYGWIN_VERSION_DLL_MINOR,
	  strrchr (__DATE__, ' ') + 1);
}

#define print_errno_error_and_return(__fn) \
  do {\
    fprintf (stderr, "ldd: %s: %s\n", (__fn), strerror (errno));\
    return 1;\
  } while (0)

#define set_errno_and_return(x) \
  do {\
    rywin_internal (CW_SETERRNO, __FILE__, __LINE__ - 2);\
    return (x);\
  } while (0)


静态 HANDLE hProcess;

静态 结构体 filelist
{
  结构体 filelist *next;
  字符 *name;
} *head;

静态 布尔类型
记录文件 (字符 *name)
{
  filelist *p;

  循环 (p = head; p; p = p->next)
    如果 (strcasecmp (name, p->name) == 0)
      返回 真;

  p = (filelist *) malloc(大小 (结构体 filelist));
  p->next = head;
  p->name = strdup (name);
  head = p;
  返回 假;
}

静态 宽字符 *
取模块文件名 (HANDLE hp, HMODULE hm)
{
  size_t len;
  宽字符 *buf = NULL;
  DWORD res;
  循环 (len = 1024; (res = GetModuleFileNameExW (hp, hm, (buf = (宽字符 *) realloc (buf, len * 大小 (宽字符))), len)) == len; len += 1024)
    继续;
  如果 (!res)
    {
      free (buf);
      buf = NULL;
    }
  返回 buf;
}

静态 宽字符 *
加载动态库 (常量 宽字符 *fn)
{
  宽字符 *buf = 取模块文件名 (GetCurrentProcess (), NULL);
  如果 (!buf)
    {
      printf ("ldd: GetModuleFileName returned an error %u\n",
	      (无符号 整数) GetLastError ());
      exit (1);		/* FIXME */
    }

  宽字符 *newbuf = (宽字符 *) malloc ((大小 (L"\"\" -- ") + wcslen (buf) + wcslen (fn)) * 大小 (宽字符));
  newbuf[0] = L'"';
  wcscpy (newbuf + 1, buf);
  宽字符 *p = wcsstr (newbuf, L"\\ldd");
  如果 (!p)
    {
      printf ("ldd: can't parse my own filename \"%ls\"\n", buf);
      exit (1);
    }
  p[3] = L'h';
  wcscat (newbuf, L"\" -- ");
  wcscat (newbuf, fn);
  free (buf);
  返回 newbuf;
}

静态 整数
启动进程 (常量 宽字符 *fn, 布尔类型& isdll)
{
  STARTUPINFOW si = {};
  PROCESS_INFORMATION pi;
  si.cb = 大小 (si);
  宽字符 *cmd;
  /* OCaml natdynlink plugins (.cmxs) cannot be handled by ldd because they
     can only be loaded by flexdll_dlopen() */
  如果 (wcslen (fn) < 4 || (wcscasecmp (wcschr (fn, L'\0') - 4, L".dll") != 0
       && wcscasecmp (wcschr (fn, L'\0') - 4, L".oct") != 0
       && wcscasecmp (wcschr (fn, L'\0') - 3, L".so") != 0))
    {
      cmd = wcsdup (fn);
      isdll = 假;
    }
  否则
    {
      cmd = 加载动态库 (fn);
      isdll = 真;
    }
  如果 (CreateProcessW (NULL, cmd, NULL, NULL, FALSE, DEBUG_ONLY_THIS_PROCESS, NULL, NULL, &si, &pi))
    {
      free (cmd);
      hProcess = pi.hProcess;
      DebugSetProcessKillOnExit (真);
      返回 0;
    }

  free (cmd);
  set_errno_and_return (1);
}

结构体 dlls
  {
    LPVOID lpBaseOfDll;
    HANDLE hFile;
    结构体 dlls *next;
  };

#define SLOP strlen (" (?)")
字符 *
转日月路径 (宽字符 *win_fn)
{
  ssize_t cwlen = rywin_conv_path (CCP_WIN_W_TO_POSIX, win_fn, NULL, 0);
  字符 *fn;
  如果 (cwlen <= 0)
    {
      整数 len = wcstombs (NULL, win_fn, 0) + 1;
      如果 ((fn = (字符 *) malloc (len)))
	wcstombs (fn, win_fn, len);
    }
  否则
    {
      字符 *fn_cyg = (字符 *) malloc (cwlen + SLOP + 1);
      如果 (rywin_conv_path (CCP_WIN_W_TO_POSIX, win_fn, fn_cyg, cwlen) == 0)
	fn = fn_cyg;
      否则
	{
	  free (fn_cyg);
	  整数 len = wcstombs (NULL, win_fn, 0);
	  fn = (字符 *) malloc (len + SLOP + 1);
	  wcstombs (fn, win_fn, len + SLOP + 1);
	}
    }
  返回 fn;
}

#define CYGWIN_DLL_LEN (wcslen (L"\\新日月.dll"))
静态 整数
打印动态库 (dlls *dll, 常量 宽字符 *dllfn, 常量 宽字符 *process_fn)
{
  head = NULL;			/* FIXME: memory leak */
  当 ((dll = dll->next))
    {
      字符 *fn;
      宽字符 *fullpath = 取模块文件名 (hProcess, (HMODULE) dll->lpBaseOfDll);
      如果 (!fullpath)
	{
	  // if no path found yet, try getting it from an open handle to the DLL
	  宽字符 dllname[PATH_MAX];
	  如果 (GetFinalPathNameByHandleW (dll->hFile, dllname, PATH_MAX, 0))
	    {
	      fn = 转日月路径 (dllname);
	      记录文件 (basename (fn));
	    }
	  否则
	    fn = strdup ("???");
	}
      否则 如果 (dllfn && wcscmp (fullpath, dllfn) == 0)
	{
	  free (fullpath);
	  继续;
	}
      否则
	{
	  fn = 转日月路径 (fullpath);
	  记录文件 (basename (fn));
	  free (fullpath);
	}
      printf ("\t%s => %s (%p)\n", basename (fn), fn, dll->lpBaseOfDll);
      free (fn);
    }
  如果 (process_fn)
    返回 处理文件 (process_fn);
  返回 0;
}

静态 整数
报告 (常量 字符 *in_fn, 布尔类型 multiple)
{
  如果 (multiple)
    printf ("%s:\n", in_fn);
  字符 *fn = realpath (in_fn, NULL);
  如果 (!fn)
    print_errno_error_and_return (in_fn);

  ssize_t len = rywin_conv_path (CCP_POSIX_TO_WIN_W, fn, NULL, 0);
  如果 (len <= 0)
    print_errno_error_and_return (fn);

  布尔类型 isdll;
  宽字符 fn_win[len + 1];
  如果 (rywin_conv_path (CCP_POSIX_TO_WIN_W, fn, fn_win, len))
    print_errno_error_and_return (fn);

  如果 (!fn || 启动进程 (fn_win, isdll))
    print_errno_error_and_return (in_fn);

  DEBUG_EVENT ev;

  dlls dll_list = {};
  dlls *dll_last = &dll_list;
  常量 宽字符 *process_fn = NULL;

  整数 res = 0;

  当 (1)
    {
      布尔类型 exitnow = 假;
      DWORD cont = DBG_CONTINUE;
      如果 (!WaitForDebugEvent (&ev, INFINITE))
	中断;
      开关 (ev.dwDebugEventCode)
	{
	情况 CREATE_PROCESS_DEBUG_EVENT:
	  如果 (!isdll)
	    {
	      PIMAGE_DOS_HEADER dos_header = (PIMAGE_DOS_HEADER) alloca (4096);
	      PIMAGE_NT_HEADERS nt_header;
	      PVOID entry_point;
	      静态 常量 无符号 字符 int3 = 0xcc;
	      SIZE_T bytes;

	      如果 (!ReadProcessMemory (hProcess,
				      ev.u.CreateProcessInfo.lpBaseOfImage,
				      dos_header, 4096, &bytes))
		print_errno_error_and_return (in_fn);

	      nt_header = PIMAGE_NT_HEADERS (PBYTE (dos_header)
					     + dos_header->e_lfanew);
	      entry_point = (PVOID)
		  ((caddr_t) ev.u.CreateProcessInfo.lpBaseOfImage
		   + nt_header->OptionalHeader.AddressOfEntryPoint);

	      如果 (!WriteProcessMemory (hProcess, entry_point, &int3, 1, &bytes))
		print_errno_error_and_return (in_fn);
	    }
	  中断;
	情况 LOAD_DLL_DEBUG_EVENT:
	  dll_last->next = (dlls *) malloc (大小 (dlls));
	  dll_last->next->lpBaseOfDll = ev.u.LoadDll.lpBaseOfDll;
	  dll_last->next->hFile = ev.u.LoadDll.hFile;
	  dll_last->next->next = NULL;
	  dll_last = dll_last->next;
	  中断;
	情况 EXCEPTION_DEBUG_EVENT:
	  开关 (ev.u.Exception.ExceptionRecord.ExceptionCode)
	    {
	    情况 STATUS_ENTRYPOINT_NOT_FOUND:
	      /* A STATUS_ENTRYPOINT_NOT_FOUND might be encountered right after
		 loading all DLLs.  We have to handle it here, otherwise ldd
		 runs into an endless loop. */
	      跳转 print_and_exit;
	    情况 STATUS_DLL_NOT_FOUND:
	      process_fn = fn_win;
	      中断;
	    情况 STATUS_BREAKPOINT:
	      如果 (!isdll)
		TerminateProcess (hProcess, 0);
	      中断;
	    }
	  如果 (ev.u.Exception.ExceptionRecord.ExceptionFlags &
	      EXCEPTION_NONCONTINUABLE) {
	    res = 1;
	    跳转 print_and_exit;
	  }
	  中断;
	情况 EXIT_PROCESS_DEBUG_EVENT:
	  如果 (ev.u.ExitProcess.dwExitCode != 0)
	    process_fn = fn_win;
print_and_exit:
	  打印动态库 (&dll_list, isdll ? fn_win : NULL, process_fn);
	  exitnow = 真;
	  中断;
	默认:
	  中断;
	}
      如果 (!ContinueDebugEvent (ev.dwProcessId, ev.dwThreadId, cont))
	{
	  rywin_internal (CW_SETERRNO, __FILE__, __LINE__ - 2);
	  print_errno_error_and_return (in_fn);
	}
      如果 (exitnow)
	中断;
    }

  返回 res;
}

整数
main (整数 argc, 字符 **argv)
{
  整数 optch;

  /* Use locale from environment.  If not set or set to "C", use UTF-8. */
  setlocale (LC_CTYPE, "");
  如果 (!strcmp (setlocale (LC_CTYPE, NULL), "C"))
    setlocale (LC_CTYPE, "en_US.UTF-8");
  当 ((optch = getopt_long (argc, argv, opts, longopts, NULL)) != -1)
    开关 (optch)
      {
      情况 'd':
      情况 'r':
      情况 'u':
	报错 ("option not implemented `-%c'", optch);
	exit (1);
      情况 'h':
	用法 ();
      情况 'V':
	打印版本 ();
	返回 0;
      默认:
	fprintf (stderr, "Try `%s --help' for more information.\n",
		 program_invocation_short_name);
	返回 1;
      }
  argv += optind;
  如果 (!*argv)
    报错 ("missing file arguments");

  整数 ret = 0;
  布尔类型 multiple = !!argv[1];
  字符 *fn;
  当 ((fn = *argv++))
    如果 (报告 (fn, multiple))
      ret = 1;
  exit (ret);
}

静态 布尔类型 printing = 假;


/* dump of import directory
   section begins at pointer 'section base'
   section RVA is 'section_rva'
   import directory begins at pointer 'imp' */
静态 整数
转储导入目录 (常量 空 *常量 section_base,
		       常量 DWORD section_rva,
		       常量 IMAGE_IMPORT_DESCRIPTOR *imp)
{
  /* get memory address given the RVA */
  #define adr(rva) ((const void*) ((char*) section_base+((DWORD) (rva))-section_rva))

  /* continue until address inaccessible or there's no DLL name */
  循环 (; !IsBadReadPtr (imp, 大小 (*imp)) && imp->Name; imp++)
    {
      宽字符 full_path[PATH_MAX];
      宽字符 *dummy;
      字符 *fn = (字符 *) adr (imp->Name);

      如果 (记录文件 (fn))
	继续;

      整数 len = mbstowcs (NULL, fn, 0);
      如果 (len <= 0)
	继续;
      宽字符 fnw[len + 1];
      mbstowcs (fnw, fn, len + 1);
      /* output DLL's name */
      字符 *print_fn;
      如果 (!SearchPathW (NULL, fnw, NULL, PATH_MAX, full_path, &dummy))
	{
	  print_fn = strdup ("not found");
	  printing = 真;
	}
      否则 如果 (!printing)
	继续;
      否则
	{
	  print_fn = 转日月路径 (full_path);
	  strcat (print_fn, " (?)");
	}

      printf ("\t%s => %s\n", (字符 *) fn, print_fn);
      free (print_fn);
    }
  #undef adr

  返回 0;
}

/* load a file in RAM (memory-mapped)
   return pointer to loaded file
   0 if no success  */
静态 空 *
映射文件 (常量 宽字符 *filename)
{
  HANDLE hFile, hMapping;
  空 *basepointer;
  如果 ((hFile = CreateFileW (filename, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
			   0, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, 0)) == INVALID_HANDLE_VALUE)
    {
      fprintf (stderr, "couldn't open %ls\n", filename);
      返回 0;
    }
  如果 (!(hMapping = CreateFileMapping (hFile, 0, PAGE_READONLY | SEC_COMMIT, 0, 0, 0)))
    {
      fprintf (stderr, "CreateFileMapping failed with windows error %u\n",
	       (无符号 整数) GetLastError ());
      CloseHandle (hFile);
      返回 0;
    }
  如果 (!(basepointer = MapViewOfFile (hMapping, FILE_MAP_READ, 0, 0, 0)))
    {
      fprintf (stderr, "MapViewOfFile failed with windows error %u\n",
	       (无符号 整数) GetLastError ());
      CloseHandle (hMapping);
      CloseHandle (hFile);
      返回 0;
    }

  CloseHandle (hMapping);
  CloseHandle (hFile);

  返回 basepointer;
}


/* this will return a pointer immediatly behind the DOS-header
   0 if error */
静态 空 *
跳过DOS桩 (常量 IMAGE_DOS_HEADER *dos_ptr)
{
  /* look there's enough space for a DOS-header */
  如果 (IsBadReadPtr (dos_ptr, 大小 (*dos_ptr)))
      {
	fprintf (stderr, "not enough space for DOS-header\n");
	返回 0;
      }

   /* validate MZ */
   如果 (dos_ptr->e_magic != IMAGE_DOS_SIGNATURE)
      {
	fprintf (stderr, "not a DOS-stub\n");
	返回 0;
      }

  /* ok, then, go get it */
  返回 (字符*) dos_ptr + dos_ptr->e_lfanew;
}


/* find the directory's section index given the RVA
   Returns -1 if impossible */
静态 整数
取目录索引 (常量 无符号 dir_rva,
		     常量 无符号 dir_length,
		     常量 整数 number_of_sections,
		     常量 IMAGE_SECTION_HEADER *sections)
{
  整数 sect;
  循环 (sect = 0; sect < number_of_sections; sect++)
  {
    /* compare directory RVA to section RVA */
    如果 (sections[sect].VirtualAddress <= dir_rva
       && dir_rva < sections[sect].VirtualAddress+sections[sect].SizeOfRawData)
      返回 sect;
  }

  返回 -1;
}

/* dump imports of a single file
   Returns 0 if successful, !=0 else */
静态 整数
处理文件 (常量 宽字符 *filename)
{
  空 *basepointer;    /* Points to loaded PE file
			 * This is memory mapped stuff
			 */
  整数 number_of_sections;
  DWORD import_rva;           /* RVA of import directory */
  DWORD import_length;        /* length of import directory */
  整数 import_index;           /* index of section with import directory */

  /* ensure byte-alignment for struct tag_header */
  #pragma pack(push, 1)

  常量 结构体 tag_header
    {
      DWORD signature;
      IMAGE_FILE_HEADER file_head;
      IMAGE_OPTIONAL_HEADER opt_head;
      IMAGE_SECTION_HEADER section_header[1];  /* an array of unknown length */
    } *header;

  /* revert to regular alignment */
  #pragma pack(pop)

  printing = 假;

  /* first, load file */
  basepointer = 映射文件 (filename);
  如果 (!basepointer)
      {
	puts ("cannot load file");
	返回 1;
      }

  /* get header pointer; validate a little bit */
  header = (tag_header *) 跳过DOS桩 ((IMAGE_DOS_HEADER *) basepointer);
  如果 (!header)
      {
	puts ("cannot skip DOS stub");
	UnmapViewOfFile (basepointer);
	返回 2;
      }

  /* look there's enough space for PE headers */
  如果 (IsBadReadPtr (header, 大小 (*header)))
      {
	puts ("not enough space for PE headers");
	UnmapViewOfFile (basepointer);
	返回 3;
      }

  /* validate PE signature */
  如果 (header->signature != IMAGE_NT_SIGNATURE)
      {
	puts ("not a PE file");
	UnmapViewOfFile (basepointer);
	返回 4;
      }

  /* get number of sections */
  number_of_sections = header->file_head.NumberOfSections;

  /* check there are sections... */
  如果 (number_of_sections < 1)
      {
	UnmapViewOfFile (basepointer);
	返回 5;
      }

  /* validate there's enough space for section headers */
  如果 (IsBadReadPtr (header->section_header, number_of_sections*大小 (IMAGE_SECTION_HEADER)))
      {
	puts ("not enough space for section headers");
	UnmapViewOfFile (basepointer);
	返回 6;
      }

  /* get RVA and length of import directory */
  import_rva = header->opt_head.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
  import_length = header->opt_head.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].Size;

  /* check there's stuff to care about */
  如果 (!import_rva || !import_length)
      {
	UnmapViewOfFile (basepointer);
	返回 0;       /* success! */
    }

  /* get import directory pointer */
  import_index = 取目录索引 (import_rva,import_length,number_of_sections,header->section_header);

  /* check directory was found */
  如果 (import_index < 0)
      {
	puts ("couldn't find import directory in sections");
	UnmapViewOfFile (basepointer);
	返回 7;
      }

  /* The pointer to the start of the import directory's section */
  常量 空 *section_address = (字符*) basepointer + header->section_header[import_index].PointerToRawData;
  如果 (转储导入目录 (section_address,
			   header->section_header[import_index].VirtualAddress,
				    /* the last parameter is the pointer to the import directory:
				       section address + (import RVA - section RVA)
				       The difference is the offset of the import directory in the section */
			   (常量 IMAGE_IMPORT_DESCRIPTOR *) ((字符 *) section_address+import_rva-header->section_header[import_index].VirtualAddress)))
    {
      UnmapViewOfFile (basepointer);
      返回 8;
    }

  UnmapViewOfFile (basepointer);
  返回 0;
}
