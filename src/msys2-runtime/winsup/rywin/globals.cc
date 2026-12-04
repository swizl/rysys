/* globals.cc - Define global variables here.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#define NO_GLOBALS_H
#include "winsup.h"
#include "cygtls.h"
#include "perprocess.h"
#include "thread.h"
#include <malloc.h>
#include <rywin/version.h>

HANDLE NO_COPY hMainThread;
HANDLE NO_COPY hProcToken;
HANDLE NO_COPY hProcImpToken;
HANDLE my_wr_proc_pipe;
HMODULE NO_COPY cygwin_hmodule;
HMODULE NO_COPY hntdll;
LONG NO_COPY sigExeced;
WCHAR windows_system_directory[MAX_PATH];
UINT windows_system_directory_length;
WCHAR windows_directory_buf[MAX_PATH];
PWCHAR windows_directory = windows_directory_buf + 4;
UINT windows_directory_length;
UNICODE_STRING windows_directory_path;
WCHAR global_progname[NT_MAX_PATH];

/* program exit the program */

枚举 exit_states
{
  ES_NOT_EXITING = 0,
  ES_EXIT_STARTING,
  ES_SIGNAL_EXIT,
  ES_PROCESS_LOCKED,
  ES_EVENTS_TERMINATE,
  ES_SIGNAL,
  ES_CLOSEALL,
  ES_THREADTERM,
  ES_HUP_PGRP,
  ES_HUP_SID,
  ES_TTY_TERMINATE,
  ES_FINAL
};

/* The type of symlink to create.  The value is set depending on the
   "winsymlinks" setting of the CYGWIN environment variable. */
枚举 winsym_t
{
  WSYM_default = 0,
  WSYM_lnk,
  WSYM_native,
  WSYM_nativestrict,
  WSYM_nfs,
  WSYM_sysfile,
  WSYM_deepcopy
};

exit_states NO_COPY exit_state;

/* Set in init.cc.  Used to check if Cygwin DLL is dynamically loaded. */
整数 NO_COPY dynamically_loaded;

/* Some CYGWIN environment variable variables. */
布尔类型 allow_glob = 真;
布尔类型 ignore_case_with_glob;
布尔类型 pipe_byte = 真; /* Default to byte mode so that C# programs work. */
布尔类型 reset_com;
布尔类型 wincmdln = 真;
winsym_t allow_winsymlinks = WSYM_deepcopy;
布尔类型 disable_pcon;
布尔类型 winjitdebug = 假;
布尔类型 nativeinnerlinks = 真;

/* Taken from BSD libc:
   This variable is zero until a process has created a pthread.  It is used
   to avoid calling locking functions in libc when they are not required.
   Note that this is moderately dangerous.  Do not rely on it if the public
   API is also used from a non-pthread thread like the signal thread. */
整数 NO_COPY __isthreaded = 0;

整数 __argc_safe;
整数 __argc;
字符 **__argv;
/* Set via setproctitle */
字符 *__argv0_orig;

_cygtls NO_COPY *_main_tls /* !globals.h */;

布尔类型 NO_COPY cygwin_finished_initializing;

布尔类型 NO_COPY _cygwin_testing;

字符 NO_COPY almost_null[1];

外部 "C" {

  /* Heavily-used const UNICODE_STRINGs are defined here once.  The idea is a
     speed improvement by not having to initialize a UNICODE_STRING every time
     we make a string comparison.  The _RDATA trick allows defining the strings
     as const (so we get a SEGV if some code erroneously tries to overwrite
     them), while declaring them as non-const in the auto-generated globals.h.
     The strings are usually used in NT functions which don't take const
     arguments.  We avoid a lot of extra casts here...
     Note:  The "extern" is required, otherwise either the variables are dropped
            entirely, or C++ name mangling is applied despite the extern "C"
	    bracket, depending on the compiler version */
#ifndef _RDATA
#  define _RDATA const
#endif

#define _ROU(_s) \
	  { Length: sizeof (_s) - sizeof (WCHAR), \
	    MaximumLength: sizeof (_s), \
	    Buffer: (PWSTR) (_s) }
  外部 UNICODE_STRING _RDATA ro_u_empty = _ROU (L"");
  外部 UNICODE_STRING _RDATA ro_u_lnk = _ROU (L".lnk");
  外部 UNICODE_STRING _RDATA ro_u_exe = _ROU (L".exe");
  外部 UNICODE_STRING _RDATA ro_u_scr = _ROU (L".scr");
  外部 UNICODE_STRING _RDATA ro_u_sys = _ROU (L".sys");
  外部 UNICODE_STRING _RDATA ro_u_proc = _ROU (L"proc");
  外部 UNICODE_STRING _RDATA ro_u_dev = _ROU (L"dev");
  外部 UNICODE_STRING _RDATA ro_u_natp = _ROU (L"\\??\\");
  外部 UNICODE_STRING _RDATA ro_u_uncp = _ROU (L"\\??\\UNC\\");
  外部 UNICODE_STRING _RDATA ro_u_mtx = _ROU (L"mtx");
  外部 UNICODE_STRING _RDATA ro_u_csc = _ROU (L"CSC-CACHE");
  外部 UNICODE_STRING _RDATA ro_u_fat = _ROU (L"FAT");
  外部 UNICODE_STRING _RDATA ro_u_exfat = _ROU (L"exFAT");
  外部 UNICODE_STRING _RDATA ro_u_mvfs = _ROU (L"MVFS");
  外部 UNICODE_STRING _RDATA ro_u_nfs = _ROU (L"NFS");
  外部 UNICODE_STRING _RDATA ro_u_ntfs = _ROU (L"NTFS");
  /* No typo!  It's actually "SF", not "FS", and the trailing NUL is counted
     in the reply from the filesystem. */
  外部 UNICODE_STRING _RDATA ro_u_prlfs = _ROU (L"PrlSF\0");
  外部 UNICODE_STRING _RDATA ro_u_refs = _ROU (L"ReFS");
  外部 UNICODE_STRING _RDATA ro_u_udf = _ROU (L"UDF");
  外部 UNICODE_STRING _RDATA ro_u_unixfs = _ROU (L"UNIXFS");
  外部 UNICODE_STRING _RDATA ro_u_nwfs = _ROU (L"NWFS");
  外部 UNICODE_STRING _RDATA ro_u_ncfsd = _ROU (L"NcFsd");
  外部 UNICODE_STRING _RDATA ro_u_afs = _ROU (L"AFSRDRFsd");
  外部 UNICODE_STRING _RDATA ro_u_volume = _ROU (L"\\??\\Volume{");
  外部 UNICODE_STRING _RDATA ro_u_pipedir = _ROU (L"\\\\?\\PIPE\\");
  外部 UNICODE_STRING _RDATA ro_u_globalroot = _ROU (L"\\\\.\\GLOBALROOT");
  外部 UNICODE_STRING _RDATA ro_u_null = _ROU (L"\\Device\\Null");
  外部 UNICODE_STRING _RDATA ro_u_natdir = _ROU (L"Directory");
  外部 UNICODE_STRING _RDATA ro_u_natsyml = _ROU (L"SymbolicLink");
  外部 UNICODE_STRING _RDATA ro_u_natdev = _ROU (L"Device");
  外部 UNICODE_STRING _RDATA ro_u_npfs = _ROU (L"\\Device\\NamedPipe\\");
  外部 UNICODE_STRING _RDATA ro_u_mq_suffix = _ROU (L":mqueue");
  #undef _ROU

  字符 **environ;
  /* __progname used in getopt error message is an alias of
     program_invocation_short_name. */
  字符 *program_invocation_short_name;
  字符 *program_invocation_name;
  静态 MTinterface _mtinterf;
  结构体 per_process __cygwin_user_data =
  {/* initial_sp */ 0, /* magic_biscuit */ 0,
   /* dll_major */ CYGWIN_VERSION_DLL_MAJOR,
   /* dll_major */ CYGWIN_VERSION_DLL_MINOR,
   /* impure_ptr_ptr */ NULL,
   /* malloc */ malloc, /* free */ free,
   /* realloc */ realloc,
   /* fmode_ptr */ NULL, /* main */ NULL, /* ctors */ NULL,
   /* dtors */ NULL, /* data_start */ NULL, /* data_end */ NULL,
   /* bss_start */ NULL, /* bss_end */ NULL,
   /* calloc */ calloc,
   /* premain */ {NULL, NULL, NULL, NULL},
   /* run_ctors_p */ 0,
   /* unused */ {},
   /* cxx_malloc */ &default_cygwin_cxx_malloc,
   /* hmodule */ NULL,
   /* api_major */ 0,
   /* api_minor */ 0,
   /* unused2 */ {},
   /* posix_memalign */ posix_memalign,
   /* pseudo_reloc_start */ NULL,
   /* pseudo_reloc_end */ NULL,
   /* image_base */ NULL,
   /* threadinterface */ &_mtinterf,
   /* impure_ptr */ _GLOBAL_REENT,
  };
  整数 _check_for_executable = 真;

  /* This was a bool initially, just indicating if we're in the forked
     child during fork(2).  However, we need an indicator accessible from
     plain C we can ask if we're in a forked child even after fork(2)
     finished.  Therefore redefined how we use this variable. */
  枚举 {
    NOT_FORKED	= 0,
    FORKING	= 1,
    FORKED	= 2
  };
  整数 NO_COPY __in_forkee;
};

整数 NO_COPY __api_fatal_exit_val = 1;

EXPORT_ALIAS (program_invocation_short_name, __progname)
