/* winsup.h: main Cygwin header file.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "config.h"

/* 必须先于 newlib_compat.h：compat 会间接包含 <sys/types.h>，而
   sys/_pthreadtypes.h 依据 __日月内部__ + __cplusplus 选择 C++ 类型。 */
#define __日月内部__

#ifdef __日月_musl运行库__
#include "newlib_compat.h"
#endif

/* Use "static NO_COPY_RO" instead of "static const", if the datastructure
   should be R/O, but without the "const" qualifier.  Typically this is only
   required if the static datastructure is "const" in reality, but the Windows
   function is defined with a R/W type as argument.  Unfortunately this is
   often the case.  However, make sure to try "const" first, and use
   "NO_COPY_RO" as seldom as possible.  */
#define NO_COPY_RO 属性((nocommon)) 属性((section(".rdata_cygwin_nocopy")))
#define NO_COPY 属性((nocommon)) 属性((section(".data_cygwin_nocopy")))
#define NO_COPY_INIT 属性((section(".data_cygwin_nocopy")))

#ifdef __cplusplus
#define EXPORT_ALIAS(sym,symalias) 外部 "C" __typeof (sym) symalias 属性 ((alias(#sym)));
#else
#define EXPORT_ALIAS(sym,symalias) __typeof (sym) symalias 属性 ((alias(#sym)));
#endif

#define fallthrough	属性((__fallthrough__))

#define _WIN32_WINNT 0x0a00
#define WINVER 0x0a00
#define NTDDI_VERSION WDK_NTDDI_VERSION

#define _NO_W32_PSEUDO_MODIFIERS

/* Newlib's guarding functions more diligently based on their origin, starting
   since 2013.  To be sure to get everything and the kitchen sink, we have to
   define _GNU_SOURCE. */
#define _GNU_SOURCE 1

#include <sys/types.h>
#include <sys/strace.h>
#include <sys/smallprint.h>

/* Declarations for functions used in C and C++ code. */
#ifdef __cplusplus
外部 "C" {
#endif
结构体 hostent *cygwin_gethostbyname (常量 字符 *name);
/* Don't enforce definition of in_addr_t. */
uint32_t cygwin_inet_addr (常量 字符 *cp);
#ifdef __cplusplus
}
#endif

/* Note that MAX_PATH is defined in the windows headers */
/* There is also PATH_MAX and MAXPATHLEN.
   PATH_MAX is from Posix and does include the trailing NUL.
   MAXPATHLEN is from Unix.

   Thou shalt *not* use CYG_MAX_PATH anymore.  Use NT_MAX_PATH or
   dynamic allocation instead when accessing real files.  Use
   MAX_PATH in case you need a convenient small buffer when creating
   names for synchronization objects or named pipes. */
#define CYG_MAX_PATH (MAX_PATH)

/* There's no define for the maximum path length the NT kernel can handle.
   That's why we define our own to use in path length test and for path
   buffer sizes.  As MAX_PATH and PATH_MAX, this is defined including the
   trailing 0.  Internal buffers and internal path routines should use
   NT_MAX_PATH.  PATH_MAX as defined in limits.h is the maximum length of
   application provided path strings we handle. */
#define NT_MAX_PATH 32768

/* This definition allows to define wide char strings using macros as
   parameters.  See the definition of __CONCAT in newlib's sys/cdefs.h
   and accompanying comment. */
#define __WIDE(a) L ## a
#define _WIDE(a) __WIDE(a)

#include "winlean.h"

#ifdef __cplusplus

#include "wincap.h"

外部 常量 无符号 字符 case_folded_lower[];
#define cyg_tolower(c) ((字符) case_folded_lower[(无符号 字符)(c)])
外部 常量 无符号 字符 case_folded_upper[];
#define cyg_toupper(c) ((字符) case_folded_upper[(无符号 字符)(c)])

#define cfree newlib_cfree_dont_use

/* Used as type by sys_wcstombs_alloc and sys_mbstowcs_alloc.  For a
   description see there. */
#define HEAP_NOTHEAP -1

/* Used to check if Cygwin DLL is dynamically loaded. */

外部 整数 cygserver_running;

#define _MT_SAFE	// DELETEME someday

#define TITLESIZE 1024

#include "debug.h"

#include <wchar.h>

/**************************** Convenience ******************************/

/* Used to define status flag accessor methods */
#define IMPLEMENT_STATUS_FLAG(type,flag) \
  type flag (type val) { 返回 (type) (status.flag = (val)); } \
  type flag () 常量 { 返回 (type) status.flag; }

/* Used when treating / and \ as equivalent. */
#define iswdirsep(ch) \
    ({ \
	WCHAR __c = (ch); \
	((__c) == L'/' || (__c) == L'\\'); \
    })

#define isdirsep(ch) \
    ({ \
	字符 __c = (ch); \
	((__c) == '/' || (__c) == '\\'); \
    })

/* Convert a signal to a signal mask */
#define SIGTOMASK(sig)	((sigset_t) 1 << ((sig) - 1))

#define set_api_fatal_return(n) 做 {外部 整数 __api_fatal_exit_val; __api_fatal_exit_val = (n);} 当 (0)

#undef issep
#define issep(ch) (strchr (" \t\n\r", (ch)) != NULL)

/* Treats "X:" as absolute path.
   FIXME: We should drop the notion that "X:" is a valid absolute path.
   Only "X:/" and "X:\\" should be (see isabspath_strict below).  The
   problem is to find out if we have code depending on this behaviour. */
#define isabspath(p) \
  (isdirsep (*(p)) || (isalpha (*(p)) && (p)[1] == ':' && (!(p)[2] || isdirsep ((p)[2]))))

/* Treats "X:/" and "X:\\" as absolute paths, but not "X:" */
#define isabspath_strict(p) \
  (isdirsep (*(p)) || (isalpha (*(p)) && (p)[1] == ':' && isdirsep ((p)[2])))

/******************** Initialization/Termination **********************/

类 per_process;
/* cygwin .dll initialization */
空 dll_crt0 (per_process *) __asm__ (_SYMSTR (dll_crt0__FP11per_process));
外部 "C" 空 _dll_crt0 ();
空 dll_crt0_1 (空 *);
空 dll_dllcrt0_1 (空 *);

/* dynamically loaded dll initialization */
外部 "C" PVOID dll_dllcrt0 (HMODULE, per_process *);

外部 "C" 空 _pei386_runtime_relocator (per_process *);

空 do_exit (整数) 属性 ((noreturn));

/* libstdc++ malloc operator wrapper support.  */
外部 结构体 per_process_cxx_malloc default_cygwin_cxx_malloc;

#define ILLEGAL_SEEK ((off_t)-1)

/* Convert LARGE_INTEGER into long long */
#define get_ll(pl)  (((长整型 长整型) (pl).HighPart << 32) | (pl).LowPart)

/* various events */
空 events_init ();

整数 chmod_device (类 path_conv& pc, mode_t mode);
空 close_all_files (布尔类型 = 假);

/* debug_on_trap support. see exceptions.cc:try_to_debug() */
外部 "C" 空 error_start_init (常量 字符*);
外部 "C" 空 dumper_init (空);
外部 "C" 整数 try_to_debug ();
外部 "C" 空 api_fatal_debug ();

空 ld_preload ();
空 fixup_hooks_after_fork ();
常量 字符 *find_first_notloaded_dll (类 path_conv &);

/**************************** Miscellaneous ******************************/

空 set_std_handle (整数);
整数 stat_dev (DWORD, 整数, 无符号 长整型, 结构体 stat *);

ino_t hash_path_name (ino_t hash, PUNICODE_STRING name);
ino_t hash_path_name (ino_t hash, PCWSTR name);
ino_t hash_path_name (ino_t hash, 常量 字符 *name);
空 nofinalslash (常量 字符 *src, 字符 *dst);

空 *hook_or_detect_cygwin (常量 字符 *, 常量 空 *, WORD&, HANDLE h = NULL);
空 *hook_api (常量 字符 *mname, 常量 字符 *name, 常量 空 *fn);

/* Time related */
空 totimeval (结构体 timeval *, PLARGE_INTEGER, 整数, 整数);
time_t to_time_t (PLARGE_INTEGER);
空 to_timestruc_t (PLARGE_INTEGER, timestruc_t *);
空 time_as_timestruc_t (timestruc_t *);
空 timeval_to_filetime (常量 结构体 timeval *, PLARGE_INTEGER);
空 timespec_to_filetime (常量 结构体 timespec *, PLARGE_INTEGER);
布尔类型 timeval_to_ms (常量 结构体 timeval *, DWORD &);

/* Console related */
空 init_console_handler (布尔类型);

外部 布尔类型 wsock_started;

/* Printf type functions */
外部 "C" 空 vapi_fatal (常量 字符 *, va_list ap) 属性 ((noreturn));
外部 "C" 空 api_fatal (常量 字符 *, ...) 属性 ((noreturn));
整数 __small_swprintf (PWCHAR dst, 常量 WCHAR *fmt, ...);
整数 __small_vswprintf (PWCHAR dst, 常量 WCHAR *fmt, va_list ap);
空 multiple_cygwin_problem (常量 字符 *, uintptr_t, uintptr_t);

布尔类型 child_copy (HANDLE, 布尔类型, 布尔类型, ...);

类 path_conv;

整数 stat_worker (path_conv &pc, 结构体 stat *buf);

NTSTATUS unlink_nt (path_conv &pc, 布尔类型 sharable);

ino_t readdir_get_ino (常量 字符 *path, 布尔类型 dot_dot);

/* mmap functions. */
枚举 mmap_region_status
  {
    MMAP_NONE,
    MMAP_RAISE_SIGBUS,
    MMAP_NORESERVE_COMMITED
  };
mmap_region_status mmap_is_attached_or_noreserve (空 *addr, size_t len);

外部 内联 布尔类型 flush_file_buffers (HANDLE h)
{
  返回 (GetFileType (h) != FILE_TYPE_PIPE) ? FlushFileBuffers (h) : 真;
}
#define FlushFileBuffers flush_file_buffers

/* Make sure that regular ExitThread is never called */
#define ExitThread exit_thread

/*************************** Unsorted ******************************/

#define WM_ASYNCIO	0x8000		// WM_APP


#define STD_RBITS (S_IRUSR | S_IRGRP | S_IROTH)
#define STD_WBITS (S_IWUSR)
#define STD_XBITS (S_IXUSR | S_IXGRP | S_IXOTH)
#define NO_W ~(S_IWUSR | S_IWGRP | S_IWOTH)
#define NO_R ~(S_IRUSR | S_IRGRP | S_IROTH)
#define NO_X ~(S_IXUSR | S_IXGRP | S_IXOTH)

外部 "C" 字符 __data_start__, __data_end__, __bss_start__, __bss_end__;
外部 "C" 空 (*__CTOR_LIST__) (空);
外部 "C" 空 (*__DTOR_LIST__) (空);

#ifdef NEEDED
/* This was inexplicably needed after updating a toolchain.
   The need disappeared when updating further but I'm keeping
   it around temporarily in case the issue crops up again.
   This manifests as SEGVs in one of the Interlocked functions below
   in kernel32.dll.  */
#define InterlockedDecrement _InterlockedDecrement
#define InterlockedExchange _InterlockedExchange
#define InterlockedIncrement _InterlockedIncrement
#endif /*NEEDED*/

#ifndef NO_GLOBALS_H
#define _RDATA	/* See globals.h */
#include "globals.h"

外部 内联 空 clear_procimptoken ()
{
  如果 (hProcImpToken)
    {
      HANDLE old_procimp = hProcImpToken;
      hProcImpToken = NULL;
      CloseHandle (old_procimp);
    }
}
#endif /*NO_GLOBALS_H*/
#endif /* defined __cplusplus */
