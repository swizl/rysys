/* dcrt0.cc -- essentially the main() for the Cygwin dll

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include "create_posix_thread.h"
#include <unistd.h>
#include <stdlib.h>
#include "glob.h"
#include <ctype.h>
#include <locale.h>
#include <sys/param.h>
#include "environ.h"
#include "sigproc.h"
#include "pinfo.h"
#include "cygerrno.h"
#define NEED_VFORK
#include "perprocess.h"
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#include "child_info_magic.h"
#include "cygtls.h"
#include "shared_info.h"
#include "rywin_version.h"
#include "dll_init.h"
#include "cygmalloc.h"
#include "heap.h"
#include "tls_pbuf.h"
#include "exception.h"
#include "cygxdr.h"
#include <fenv.h>
#include "ntdll.h"

#define MAX_AT_FILE_LEVEL 10

#define PREMAIN_LEN (大小 (user_data->premain) / 大小 (user_data->premain[0]))

外部 "C" 空 cygwin_exit (整数) 属性 ((noreturn));
外部 "C" 空 __sinit (_reent *);

静态 整数 NO_COPY envc;
静态 字符 NO_COPY **envp;

布尔类型 NO_COPY jit_debug;

静态 空
执行全局析构 ()
{
  空 (**pfunc) () = user_data->dtors;
  如果 (pfunc)
    {
      user_data->dtors = NULL;
      当 (*++pfunc)
	(*pfunc) ();
    }
}

静态 空
执行全局构造 (空 (**in_pfunc)(), 整数 force)
{
  如果 (!force && __in_forkee == FORKING)
    返回;		// inherit constructed stuff from parent pid

  /* Run ctors backwards, so skip the first entry and find how many
     there are, then run them. */

  空 (**pfunc) () = in_pfunc;

  当 (*++pfunc)
    ;
  当 (--pfunc > in_pfunc)
    (*pfunc) ();
}

/*
 * Replaces @file in the command line with the contents of the file.
 * There may be multiple @file's in a single command line
 * A \@file is replaced with @file so that echo \@foo would print
 * @foo and not the contents of foo.
 */
静态 布尔类型
插入文件 (字符 *name, 字符 *&cmd)
{
  HANDLE f;
  DWORD size;
  tmp_pathbuf tp;

  PWCHAR wname = tp.w_get ();
  sys_mbstowcs (wname, NT_MAX_PATH, name + 1);
  f = CreateFileW (wname,
		   GENERIC_READ,		/* open for reading	*/
		   FILE_SHARE_VALID_FLAGS,      /* share for reading	*/
		   &sec_none_nih,		/* default security	*/
		   OPEN_EXISTING,		/* existing file only	*/
		   FILE_ATTRIBUTE_NORMAL,	/* normal file		*/
		   NULL);			/* no attr. template	*/

  如果 (f == INVALID_HANDLE_VALUE)
    {
      debug_printf ("couldn't open file '%s', %E", name);
      返回 假;
    }

  /* This only supports files up to about 4 billion bytes in
     size.  I am making the bold assumption that this is big
     enough for this feature */
  size = GetFileSize (f, NULL);
  如果 (size == 0xFFFFFFFF)
    {
      CloseHandle (f);
      debug_printf ("couldn't get file size for '%s', %E", name);
      返回 假;
    }

  整数 new_size = strlen (cmd) + size + 2;
  字符 *tmp = (字符 *) malloc (new_size);
  如果 (!tmp)
    {
      CloseHandle (f);
      debug_printf ("malloc failed, %E");
      返回 假;
    }

  /* realloc passed as it should */
  DWORD rf_read;
  BOOL rf_result;
  rf_result = ReadFile (f, tmp, size, &rf_read, NULL);
  CloseHandle (f);
  如果 (!rf_result || (rf_read != size))
    {
      free (tmp);
      debug_printf ("ReadFile failed, %E");
      返回 假;
    }

  tmp[size++] = ' ';
  strcpy (tmp + size, cmd);
  cmd = tmp;
  返回 真;
}

静态 内联 整数
是否引号 (字符 c)
{
  字符 ch = c;
  返回 ch == '"' || ch == '\'';
}

/* Step over a run of characters delimited by quotes */
静态 /*__inline*/ 字符 *
引号处理 (字符 *cmd, 整数 winshell, 整数 glob)
{
  字符 *p;
  字符 quote = *cmd;

  如果 (!winshell || !glob)
    {
      字符 *p;
      strcpy (cmd, cmd + 1);
      如果 (*(p = strchrnul (cmd, quote)))
	strcpy (p, p + 1);
      返回 p;
    }

  常量 字符 *s = quote == '\'' ? "'" : "\\\"";
  /* This must have been run from a Windows shell and globbing is enabled,
     so preserve quotes for globify to play with later. */
  当 (*cmd && *++cmd)
    如果 ((p = strpbrk (cmd, s)) == NULL)
      {
	cmd = strchr (cmd, '\0');	// no closing quote
	中断;
      }
    否则 如果 (*p == '\\')
      cmd = ++p;
    否则 如果 (quote == '"' && p[1] == '"')
      {
	*p = '\\';
	cmd = ++p;			// a quoted quote
      }
    否则
      {
	cmd = p + 1;		// point to after end
	中断;
      }
  返回 cmd;
}

/* Perform a glob on word if it contains wildcard characters.
   Also quote every character between quotes to force glob to
   treat the characters literally. */

/* Either X:[...] or \\server\[...] */
#define is_dos_path(s) (isdrive(s) \
			|| ((s)[0] == '\\' \
			    && (s)[1] == '\\' \
			    && isalpha ((s)[2]) \
			    && strchr ((s) + 3, '\\')))

静态 整数
通配化 (字符 *word, 字符 **&argv, 整数 &argc, 整数 &argvlen)
{
  如果 (*word != '~' && strpbrk (word, "?*[\"\'(){}") == NULL)
    返回 0;

  整数 n = 0;
  字符 *p, *s;
  整数 dos_spec = is_dos_path (word);
  如果 (!dos_spec && 是否引号 (*word) && word[1] && word[2])
    dos_spec = is_dos_path (word + 1);

  /* We'll need more space if there are quoting characters in
     word.  If that is the case, doubling the size of the
     string should provide more than enough space. */
  如果 (strpbrk (word, "'\""))
    n = strlen (word);
  字符 pattern[strlen (word) + ((dos_spec + 1) * n) + 1];

  /* Fill pattern with characters from word, quoting any
     characters found within quotes. */
  循环 (p = pattern, s = word; *s != '\000'; s++, p++)
    如果 (!是否引号 (*s))
      {
	如果 (dos_spec && *s == '\\')
	  *p++ = '\\';
	*p = *s;
      }
    否则
      {
	字符 quote = *s;
	当 (*++s && *s != quote)
	  {
	    mbstate_t mbs = { 0 };
	    /* This used to be:
	    if (dos_spec || *s != '\\')
	      // nothing
	    else if (s[1] == quote || s[1] == '\\')
	      s++;
	    With commit message:
	       dcrt0.cc (globify): Don't use \ quoting when apparently quoting a DOS path
	       spec, even within a quoted string.
	    But that breaks the "literal quotes" part of '"C:/test.exe SOME_VAR=\"literal quotes\""'
	    giving:    'C:/test.exe SOME_VAR=\literal quotes\' (with \'s between each character)
	    instead of 'C:/test.exe SOME_VAR="literal quotes"' (with \'s between each character)
	    */
	    如果 (*s == '\\' && (s[1] == quote || s[1] == '\\'))
	      s++;
	    *p++ = '\\';
	    size_t cnt = isascii (*s) ? 1 : mbrtowi (NULL, s, MB_CUR_MAX, &mbs);
	    如果 (cnt <= 1 || cnt == (size_t)-1)
	      *p++ = *s;
	    否则
	      {
		--s;
		当 (cnt-- > 0)
		  *p++ = *++s;
	      }
	  }
	如果 (*s == quote)
	  p--;
	如果 (*s == '\0')
	    中断;
      }

  *p = '\0';

  glob_t gl;
  gl.gl_offs = 0;

  /* Attempt to match the argument.  Return just word (minus quoting) if no match. */
  如果 (glob (pattern, GLOB_TILDE | GLOB_NOCHECK | GLOB_BRACE | GLOB_QUOTE, NULL, &gl) || !gl.gl_pathc)
    返回 0;

  /* Allocate enough space in argv for the matched filenames. */
  n = argc;
  如果 ((argc += gl.gl_pathc) > argvlen)
    {
      argvlen = argc + 10;
      argv = (字符 **) realloc (argv, (1 + argvlen) * 大小 (argv[0]));
    }

  /* Copy the matched filenames to argv. */
  字符 **gv = gl.gl_pathv;
  字符 **av = argv + n;
  当 (*gv)
    {
      debug_printf ("argv[%d] = '%s'", n++, *gv);
      *av++ = *gv++;
    }

  /* Clean up after glob. */
  free (gl.gl_pathv);
  返回 1;
}

/* Build argv, argc from string passed from Windows.  */

静态 空
构造参数 (字符 *cmd, 字符 **&argv, 整数 &argc, 整数 winshell, 整数 glob)
{
  整数 argvlen = 0;
  整数 nesting = 0;		// monitor "nesting" from insert_file

  argc = 0;
  argvlen = 0;
  argv = NULL;

  debug_printf ("cmd = '%s', winshell = %d, glob = %d", cmd, winshell, glob);

  /* Scan command line until there is nothing left. */
  当 (*cmd)
    {
      /* Ignore spaces */
      如果 (issep (*cmd))
	{
	  cmd++;
	  继续;
	}

      /* Found the beginning of an argument. */
      字符 *word = cmd;
      字符 *sawquote = NULL;
      当 (*cmd)
	{
	  如果 (*cmd != '"' && (!winshell || *cmd != '\''))
	    cmd++;		// Skip over this character
	  否则
	    /* Skip over characters until the closing quote */
	    {
	      sawquote = cmd;
	      /* Handle quoting.  Only strip off quotes if the parent is
		 a Cygwin process, or if the word starts with a '@'.
		 In this case, the insert_file function needs an unquoted
		 DOS filename and globbing isn't performed anyway. */
	      cmd = 引号处理 (cmd, winshell && argc > 0 && *word != '@', glob);
	    }
	  如果 (issep (*cmd))	// End of argument if space
	    中断;
	}
      如果 (*cmd)
	*cmd++ = '\0';		// Terminate `word'

      /* Possibly look for @file construction assuming that this isn't
	 the very first argument and the @ wasn't quoted */
      如果 (argc && sawquote != word && *word == '@')
	{
	  如果 (++nesting > MAX_AT_FILE_LEVEL)
	    api_fatal ("Too many levels of nesting for %s", word);
	  如果 (插入文件 (word, cmd))
	      继续;			// There's new stuff in cmd now
	}

      /* See if we need to allocate more space for argv */
      如果 (argc >= argvlen)
	{
	  argvlen = argc + 10;
	  argv = (字符 **) realloc (argv, (1 + argvlen) * 大小 (argv[0]));
	}

      /* Add word to argv file after (optional) wildcard expansion. */
      如果 (!glob || !argc || !通配化 (word, argv, argc, argvlen))
	{
	  debug_printf ("argv[%d] = '%s'", argc, word);
	  argv[argc++] = word;
	}
    }

  如果 (argv)
    argv[argc] = NULL;

  debug_printf ("argc %d", argc);
}

/* sanity and sync check */
空
check_sanity_and_sync (per_process *p)
{
  /* Sanity check to make sure developers didn't change the per_process    */
  /* struct without updating SIZEOF_PER_PROCESS [it makes them think twice */
  /* about changing it].						   */
  如果 (大小 (per_process) != SIZEOF_PER_PROCESS)
    api_fatal ("per_process sanity check failed");

  /* magic_biscuit must be SIZEOF_PER_PROCESS.  */
  如果 (p->magic_biscuit != SIZEOF_PER_PROCESS)
    api_fatal ("Incompatible cygwin .dll -- incompatible per_process info %u != %u",
	       p->magic_biscuit, SIZEOF_PER_PROCESS);

  /* Complain if incompatible API changes made */
  如果 (p->api_major > cygwin_version.api_major)
    api_fatal ("cygwin DLL and APP are out of sync -- API version mismatch %u > %u",
	       p->api_major, cygwin_version.api_major);
}

child_info NO_COPY *child_proc_info;

/* Extend the stack prior to fork longjmp. */
空
child_info_fork::alloc_stack ()
{
  PTEB teb = NtCurrentTeb ();
  如果 (teb->Tib.StackBase != stackbase)
    {
      空 *stack_ptr;
      size_t stacksize;

      /* If guardsize is -1, we have been started from a pthread with an
	 application-provided stack, and the stack has just to be used as is. */
      如果 (guardsize == (size_t) -1)
	返回;
      /* Reserve entire stack. */
      stacksize = (PBYTE) stackbase - (PBYTE) stackaddr;
      如果 (!VirtualAlloc (stackaddr, stacksize, MEM_RESERVE, PAGE_NOACCESS))
	{
	  api_fatal ("fork: can't reserve memory for parent stack "
		     "%p - %p, (child has %p - %p), %E",
		     stackaddr, stackbase, teb->DeallocationStack,
		     teb->Tib.StackBase);
	}
      /* Commit the area commited in parent. */
      stacksize = (PBYTE) stackbase - (PBYTE) stacklimit;
      stack_ptr = VirtualAlloc (stacklimit, stacksize, MEM_COMMIT,
				PAGE_READWRITE);
      如果 (!stack_ptr)
	api_fatal ("can't commit memory for stack %p(%ly), %E",
		   stacklimit, stacksize);
      /* Set up guardpages. */
      ULONG real_guardsize = guardsize
			     ? roundup2 (guardsize, wincap.page_size ())
			     : wincap.def_guard_page_size ();
      如果 (stack_ptr > stackaddr)
	{
	  stack_ptr = (空 *) ((PBYTE) stack_ptr - real_guardsize);
	  如果 (!VirtualAlloc (stack_ptr, real_guardsize, MEM_COMMIT,
			     PAGE_READWRITE | PAGE_GUARD))
	    api_fatal ("fork: couldn't allocate new stack guard page %p, %E",
		       stack_ptr);
	}
      /* Set thread stack guarantee matching the guardsize.
	 Note that the guardsize is one page bigger than the guarantee. */
      如果 (real_guardsize > wincap.def_guard_page_size ())
	{
	  real_guardsize -= wincap.page_size ();
	  SetThreadStackGuarantee (&real_guardsize);
	}
    }
  否则
    {
      /* Fork has been called from main thread.  Simply commit the region
	 of the stack commited in the parent but not yet commited in the
	 child and create new guardpages. */
      如果 (NtCurrentTeb ()->Tib.StackLimit > stacklimit)
	{
	  SIZE_T commitsize = (PBYTE) NtCurrentTeb ()->Tib.StackLimit
			      - (PBYTE) stacklimit;
	  如果 (!VirtualAlloc (stacklimit, commitsize, MEM_COMMIT, PAGE_READWRITE))
	    api_fatal ("can't commit child memory for stack %p(%ly), %E",
		       stacklimit, commitsize);
	  PVOID guardpage = (PBYTE) stacklimit - wincap.def_guard_page_size ();
	  如果 (!VirtualAlloc (guardpage, wincap.def_guard_page_size (),
			     MEM_COMMIT, PAGE_READWRITE | PAGE_GUARD))
	    api_fatal ("fork: couldn't allocate new stack guard page %p, %E",
		       guardpage);
	  NtCurrentTeb ()->Tib.StackLimit = stacklimit;
	}
      /* This only affects forked children of a process started from a native
	 64 bit process, but it doesn't hurt to do it unconditionally.  Fix
	 StackBase in the child to be the same as in the parent, so that the
	 computation of _my_tls is correct. */
      teb->Tib.StackBase = (PVOID) stackbase;
    }
}

外部 "C" 空
break_here ()
{
  静态 整数 NO_COPY sent_break;
  如果 (!sent_break++)
    DebugBreak ();
  debug_printf ("break here");
}

静态 空
初始环境 ()
{
  如果 (GetEnvironmentVariableA ("CYGWIN_TESTING", NULL, 0))
    _cygwin_testing = 1;

#ifdef DEBUGGING
  字符 buf[PATH_MAX];
  如果 (GetEnvironmentVariableA ("CYGWIN_DEBUG", buf, 大小 (buf) - 1))
    {
      字符 buf1[PATH_MAX];
      GetModuleFileName (NULL, buf1, PATH_MAX);
      字符 *p = strpbrk (buf, ":=");
      如果 (!p)
	p = (字符 *) "gdb.exe -nw";
      否则
	*p++ = '\0';
      如果 (strcasestr (buf1, buf))
	{
	  外部 PWCHAR debugger_command;

	  debugger_command = (PWCHAR) HeapAlloc (GetProcessHeap (), 0,
						 (2 * NT_MAX_PATH + 20)
						 * 大小 (WCHAR));
	  如果 (!debugger_command)
	    返回;
	  error_start_init (p);
	  jit_debug = 真;
	  try_to_debug ();
	  console_printf ("*** Sending Break.  gdb may issue spurious SIGTRAP message.\n");
	  break_here ();
	}
    }
#endif
}

child_info *
get_cygwin_startup_info ()
{
  STARTUPINFO si;

  GetStartupInfo (&si);
  child_info *res = (child_info *) si.lpReserved2;

  如果 (si.cbReserved2 < EXEC_MAGIC_SIZE || !res
      || res->intro != PROC_MAGIC_GENERIC || res->magic != (CHILD_INFO_MAGIC ^ RYWIN_RUNTIME_COMMIT_HEX))
    {
      strace.activate (假);
      res = NULL;
    }
  否则
    {
      如果 ((res->intro & OPROC_MAGIC_MASK) == OPROC_MAGIC_GENERIC)
	multiple_cygwin_problem ("proc intro", res->intro, 0);

      无符号 should_be_cb = 0;
      开关 (res->type)
	{
	  情况 _CH_FORK:
	    __in_forkee = FORKING;
	    should_be_cb = 大小 (child_info_fork);
	    fallthrough;
	  情况 _CH_SPAWN:
	  情况 _CH_EXEC:
	    如果 (!should_be_cb)
	      should_be_cb = 大小 (child_info_spawn);
	    如果 (should_be_cb != res->cb)
	      multiple_cygwin_problem ("proc size", res->cb, should_be_cb);
	    否则 如果 (大小 (fhandler_union) != res->fhandler_union_cb)
	      multiple_cygwin_problem ("fhandler size", res->fhandler_union_cb,
				       大小 (fhandler_union));
	    如果 (res->isstraced ())
	      {
		当 (!being_debugged ())
		  yield ();
		strace.activate (res->type == _CH_FORK);
	      }
	    中断;
	  默认:
	    system_printf ("unknown exec type %u", res->type);
	    fallthrough;
	  情况 _CH_WHOOPS:
	    res = NULL;
	    中断;
	}
    }

  返回 res;
}

#define dll_data_start &__data_start__
#define dll_data_end &__data_end__
#define dll_bss_start &__bss_start__
#define dll_bss_end &__bss_end__

空
child_info_fork::handle_fork ()
{
  cygheap_fixup_in_child (假);
  memory_init ();
  myself.thisproc (NULL);
  /* The fork child never runs pinfo_init, so mirror its preserve () here.
     Otherwise ~pinfo () at exit () releases myself's shared pinfo view and
     do_exit () dereferences NULL when writing myself->stopsig. */
  myself.preserve ();
  myself->uid = cygheap->user.real_uid;
  myself->gid = cygheap->user.real_gid;

  child_copy (parent, 假, silentfail (),
	      "dll data", dll_data_start, dll_data_end,
	      "dll bss", dll_bss_start, dll_bss_end,
	      "user heap", cygheap->user_heap.base, cygheap->user_heap.ptr,
	      NULL);

  /* If my_wr_proc_pipe != NULL then it's a leftover handle from a previously
     forked process.  Close it now or suffer confusion with the parent of our
     parent.  */
  如果 (my_wr_proc_pipe)
    ForceCloseHandle1 (my_wr_proc_pipe, wr_proc_pipe);

  /* Setup our write end of the process pipe.  Clear the one in the structure.
     The destructor should never be called for this but, it can't hurt to be
     safe. */
  my_wr_proc_pipe = wr_proc_pipe;
  rd_proc_pipe = wr_proc_pipe = NULL;
  /* Do the relocations here.  These will actually likely be overwritten by the
     below child_copy but we do them here in case there is a read-only section
     which does not get copied by fork. */
  _pei386_runtime_relocator (user_data);

  /* step 2 now that the dll has its heap filled in, we can fill in the
     user's data and bss since user_data is now filled out. */
  child_copy (parent, 假, silentfail (),
	      "data", user_data->data_start, user_data->data_end,
	      "bss", user_data->bss_start, user_data->bss_end,
	      NULL);

  如果 (fixup_mmaps_after_fork (parent))
    api_fatal ("recreate_mmaps_after_fork_failed");

  /* We need to occupy the address space for dynamically loaded dlls
     before we allocate any dynamic object, or we may end up with
     error "address space needed by <dll> is already occupied"
     for no good reason (seen with some relocated dll). */
  dlls.reserve_space ();
}

布尔类型
child_info_spawn::get_parent_handle ()
{
  parent = OpenProcess (PROCESS_VM_READ, FALSE, parent_winpid);
  返回 !!parent;
}

空
child_info_spawn::handle_spawn ()
{
  外部 空 fixup_lockf_after_exec (布尔类型);
  HANDLE h = INVALID_HANDLE_VALUE;
  如果 (!dynamically_loaded || get_parent_handle ())
      {
	cygheap_fixup_in_child (真);
	memory_init ();
	/* The constructors above already allocated mmap records on the fresh
	   cygheap; cygheap_fixup_in_child just replaced that heap with the
	   parent's copy and recycled our record blocks, leaving stale lists
	   behind which can later turn into a cycle.  Drop them. */
	fixup_mmaps_after_exec ();
      }

  cygheap->pid = cygpid;

  /* Spawned process sets h to INVALID_HANDLE_VALUE to notify
     pinfo::thisproc not to create another pid. */
  如果 (!moreinfo->myself_pinfo ||
      !DuplicateHandle (GetCurrentProcess (), moreinfo->myself_pinfo,
			GetCurrentProcess (), &h, 0,
			FALSE, DUPLICATE_SAME_ACCESS | DUPLICATE_CLOSE_SOURCE))
    h = (type == _CH_SPAWN) ? INVALID_HANDLE_VALUE : NULL;

  /* Setup our write end of the process pipe.  Clear the one in the structure.
     The destructor should never be called for this but, it can't hurt to be
     safe. */
  my_wr_proc_pipe = wr_proc_pipe;
  rd_proc_pipe = wr_proc_pipe = NULL;

  myself.thisproc (h);
  __argc = moreinfo->argc;
  __argv = moreinfo->argv;
  envp = moreinfo->envp;
  envc = moreinfo->envc;
  如果 (!dynamically_loaded)
    cygheap->fdtab.fixup_after_exec ();
  如果 (__stdin >= 0)
    cygheap->fdtab.move_fd (__stdin, 0);
  如果 (__stdout >= 0)
    cygheap->fdtab.move_fd (__stdout, 1);
  cygheap->user.groups.clear_supp ();

  /* If we're execing we may have "inherited" a list of children forked by the
     previous process executing under this pid.  Reattach them here so that we
     can wait for them.  */
  如果 (type == _CH_EXEC)
    reattach_children ();

  ready (真);

  如果 (child_proc_info->parent)
    {
      /* We no longer need this handle so close it.  Need to do
	 this after debug_fixup_after_fork_exec or DEBUGGING handling of
	 handles might get confused. */
      CloseHandle (child_proc_info->parent);
      child_proc_info->parent = NULL;
    }

  signal_fixup_after_exec ();
  fixup_lockf_after_exec (type == _CH_EXEC);
}

/* Retrieve and store system directory for later use.  Note that the
   directory is stored with a trailing backslash! */
静态 空
初始化系统目录 ()
{
  如果 (!windows_system_directory_length)
    {
      windows_system_directory_length =
	    GetSystemDirectoryW (windows_system_directory, MAX_PATH);
      如果 (windows_system_directory_length == 0)
	api_fatal ("can't find windows system directory");
      windows_system_directory[windows_system_directory_length++] = L'\\';
      windows_system_directory[windows_system_directory_length] = L'\0';
      /* We need the Windows dir with NT prefix in path.cc.  Note that we
	 don't append a backslash, because we need the dir without backslash
	 for the environment. */
      wcpcpy (windows_directory_buf, L"\\??\\");
      windows_directory_length =
	    GetSystemWindowsDirectoryW (windows_directory, MAX_PATH - 4);
      RtlInitCountedUnicodeString (&windows_directory_path,
	    windows_directory_buf,
	    (windows_directory_length + 4) * 大小 (WCHAR));
    }
}

空
dll_crt0_0 ()
{
  wincap.init ();
  GetModuleFileNameW (NULL, global_progname, NT_MAX_PATH);
  child_proc_info = get_cygwin_startup_info ();
  初始化系统目录 ();
  初始环境 ();

  SetErrorMode (SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);

  lock_process::init ();
  user_data->impure_ptr = _impure_ptr;
  user_data->impure_ptr_ptr = &_impure_ptr;

  DuplicateHandle (GetCurrentProcess (), GetCurrentThread (),
		   GetCurrentProcess (), &hMainThread,
		   0, 假, DUPLICATE_SAME_ACCESS);

  NtOpenProcessToken (NtCurrentProcess (), MAXIMUM_ALLOWED, &hProcToken);
  set_cygwin_privileges (hProcToken);

  device::init ();
  /* Ctors may allocate: atexit -> pthread_mutex::init -> calloc -> mmap ->
     cmalloc, so the cygheap allocator has to be ready beforehand. */
  cygheap_init ();
  执行全局构造 (&__CTOR_LIST__, 1);
  cygthread::init ();

  如果 (!child_proc_info)
    {
      setup_cygheap ();
      memory_init ();
    }
  否则
    {
      cygwin_user_h = child_proc_info->user_h;
      开关 (child_proc_info->type)
	{
	情况 _CH_FORK:
	  fork_info->handle_fork ();
	  中断;
	情况 _CH_SPAWN:
	情况 _CH_EXEC:
	  spawn_info->handle_spawn ();
	  中断;
	}
    }

  user_data->threadinterface->Init ();

  _main_tls = &_my_tls;

  /* Initialize signal processing here, early, in the hopes that the creation
     of a thread early in the process will cause more predictability in memory
     layout for the main thread. */
  如果 (!dynamically_loaded)
    sigproc_init ();

  /* See comment preceeding myfault_altstack_handler in exception.cc. */
  AddVectoredContinueHandler (0, myfault_altstack_handler);

  debug_printf ("finished dll_crt0_0 initialization");
}

静态 内联 空
主线程静态初始化 ()
{
  __sinit (_impure_ptr);
  /* At this point, _impure_ptr == _GLOBAL_REENT is
     initialized, but _REENT == _my_tls.local_clib doesn't know about it.
     It has been copied over from _GLOBAL_REENT in _cygtls::init_thread
     *before* the initialization took place.

     As soon as the main thread calls a stdio function, this would be
     rectified.  But if another thread calls a stdio function on
     stdin/out/err before the main thread does, all the required
     initialization of stdin/out/err will be done, but _REENT->__cleanup
     is *still* NULL.  This in turn will result in a call to __sinit in the
     wrong spot.  The input or output buffer will be NULLed and nothing is
     read or written in the first stdio function call in the main thread.

     To fix this issue we set __cleanup to _cygtls::cleanup_early here. */
  _REENT_CLEANUP(_REENT) = _cygtls::cleanup_early;
}

/* Take over from libc's crt0.o and start the application. Note the
   various special cases when Cygwin DLL is being runtime loaded (as
   opposed to being link-time loaded by Cygwin apps) from a non
   cygwin app via LoadLibrary.  */
#ifdef __日月_musl运行库__
/* libc/musl_stdio_bridge.c：把 musl stdio 的文件 syscall 接到 winsup
   fhandler（/proc、/dev、pty 与 fd 语义一致）。 */
外部 "C" 空 ry_musl_install_file_bridge ();
#endif

空
dll_crt0_1 (空 *)
{
  外部 空 initial_setlocale ();

  _my_tls.incyg = _my_tls.incyg + 1;
  /* Inherit "parent" exec'ed process sigmask */
  如果 (spawn_info && __in_forkee != FORKING)
    _my_tls.sigmask = spawn_info->sigmask;

  如果 (dynamically_loaded)
    sigproc_init ();

  /* Call this before accessing any files. */
  RtlSetProcessPlaceholderCompatibilityMode (PHCM_EXPOSE_PLACEHOLDERS);

  check_sanity_and_sync (user_data);

  /* Initialize malloc and then call user_shared_initialize since it relies
     on a functioning malloc and it's possible that the user's program may
     have overridden malloc.  We only know about that at this stage,
     unfortunately. */
  malloc_init ();
  user_shared->initialize ();

#ifdef CYGHEAP_DEBUG
  整数 i = 0;
  常量 整数 n = 2 * 1024 * 1024;
  当 (i--)
    {
      空 *p = cmalloc (HEAP_STR, n);
      如果 (p)
	small_printf ("cmalloc returns %p\n", cmalloc (HEAP_STR, n));
      否则
	{
	  small_printf ("total allocated %y\n", (i - 1) * n);
	  中断;
	}
    }
#endif

  ProtectHandle (hMainThread);

  cygheap->cwd.init ();

  /* Initialize pthread mainthread when not forked and it is safe to call new,
     otherwise it is reinitalized in fixup_after_fork */
  如果 (__in_forkee != FORKING)
    {
      pthread::init_mainthread ();
      _pei386_runtime_relocator (user_data);
    }

#ifdef DEBUGGING
  strace.microseconds ();
#endif

  cygbench ("pre-forkee");
  如果 (__in_forkee == FORKING)
    {
      /* Make sure to restore the TEB's stack info.  If guardsize is -1 the
	 stack has been provided by the application and must not be deallocated
	 automagically when the thread exits.

	 NOTE: Don't do anything that involves the stack until you've completed
	 this step. */
      PTEB teb = NtCurrentTeb ();
      teb->Tib.StackBase = (PVOID) fork_info->stackbase;
      teb->Tib.StackLimit = (PVOID) fork_info->stacklimit;
      teb->DeallocationStack = (fork_info->guardsize == (size_t) -1)
			       ? NULL
			       : (PVOID) fork_info->stackaddr;

      /* Not resetting _my_tls.incyg here because presumably fork will overwrite
	 it with the value of the forker and all will be good.   */
      longjmp (fork_info->jmp, 真);
    }

  主线程静态初始化 ();

#ifdef DEBUGGING
  {
  外部 空 fork_init ();
  fork_init ();
  }
#endif
  pinfo_init (envp, envc);
  strace.dll_info ();

  /* Allocate cygheap->fdtab */
  dtable_init ();

  /* Set internal locale to the environment settings. */
  initial_setlocale ();

  uinfo_init ();	/* initialize user info */

  /* Connect to tty. */
  tty::init_session ();

  如果 (!__argc)
    {
      PWCHAR wline = GetCommandLineW ();
      size_t size = sys_wcstombs_no_path (NULL, 0, wline) + 1;
      字符 *line = (字符 *) alloca (size);
      sys_wcstombs_no_path (line, size, wline);

      /* Scan the command line and build argv.  Expand wildcards if not
	 called from another cygwin process. */
      构造参数 (line, __argv, __argc,
		  NOTSTATE (myself, PID_CYGPARENT),
		  NOTSTATE (myself, PID_CYGPARENT) && allow_glob);

      /* Convert argv[0] to posix rules if it's currently blatantly
	 win32 style. */
      如果 ((strchr (__argv[0], ':')) || (strchr (__argv[0], '\\')))
	{
	  字符 *new_argv0 = (字符 *) malloc (NT_MAX_PATH);
	  rywin_conv_path (CCP_WIN_A_TO_POSIX | CCP_RELATIVE, __argv[0],
			    new_argv0, NT_MAX_PATH);
	  __argv[0] = (字符 *) realloc (new_argv0, strlen (new_argv0) + 1);
	}
    }

  __argc_safe = __argc;
  如果 (user_data->premain[0])
    循环 (无符号 整数 i = 0; i < PREMAIN_LEN / 2; i++)
      user_data->premain[i] (__argc, __argv, user_data);

  /* Set up standard fds in file descriptor table. */
  cygheap->fdtab.stdio_init ();

#ifdef __日月_musl运行库__
  /* musl stdio 的文件 syscall（open/read/write/lseek/close/dup/pipe…）
     从这里起改走 winsup fhandler，保证 /proc、/dev、pty 与 fd 语义一致。 */
  ry_musl_install_file_bridge ();
#endif

  /* Set up program_invocation_name and program_invocation_short_name.
     __progname is an export alias for program_invocation_short_name. */
  program_invocation_name = __argv[0];
  如果 (__argv[0] && (program_invocation_short_name = strrchr (__argv[0], '/')))
    ++program_invocation_short_name;
  否则
    program_invocation_short_name = __argv[0];
  如果 (program_invocation_short_name)
    {
      字符 *cp = strchr (program_invocation_short_name, '\0') - 4;
      如果 (cp > program_invocation_short_name && ascii_strcasematch (cp, ".exe"))
	*cp = '\0';
    }
  SetThreadName (GetCurrentThreadId (), program_invocation_short_name);

  (空) xdr_set_vprintf (&cygxdr_vwarnx);
  cygwin_finished_initializing = 真;
  /* Call init of loaded dlls. */
  dlls.init ();

  /* Execute any specified "premain" functions */
  如果 (user_data->premain[PREMAIN_LEN / 2])
    循环 (无符号 整数 i = PREMAIN_LEN / 2; i < PREMAIN_LEN; i++)
      user_data->premain[i] (__argc, __argv, user_data);

  set_errno (0);

  如果 (dynamically_loaded)
    {
      _setlocale_r (_REENT, LC_CTYPE, "C");
      返回;
    }

  /* Disable case-insensitive globbing */
  ignore_case_with_glob = 假;

  cygbench (__progname);

  ld_preload ();
  /* Per POSIX set the default application locale back to "C". */
  _setlocale_r (_REENT, LC_CTYPE, "C");

  如果 (!user_data->main)
    {
      /* Handle any signals which may have arrived */
      _my_tls.call_signal_handler ();
      _my_tls.incyg = _my_tls.incyg - 1;	/* Not in Cygwin anymore */
    }
  否则
    {
      /* Create a copy of Cygwin's version of __argv so that, if the user makes
	 a change to an element of argv[] it does not affect Cygwin's argv.
	 Changing the contents of what argv[n] points to will still affect
	 Cygwin.  This is similar (but not exactly like) Linux.

	 We used to allocate newargv on the stack, but all the rest of the
	 argument and environment handling does not depend on the stack,
	 as it does on Linux.  In fact, everything is stored by the parent
	 in the cygheap, so the only reason this may fail is if we're out
	 of resources in a big way.  If this malloc fails, we could either
	 fail the entire process execution, or we could proceed with the
	 original argv and potentially affect output of /proc/self/cmdline.
	 We opt for the latter here because it's the lesser evil. */
      字符 **newargv = (字符 **) malloc ((__argc + 1) * 大小 (字符 *));
      如果 (newargv)
	memcpy (newargv, __argv, (__argc + 1) * 大小 (字符 *));
      否则
	newargv = __argv;
      /* Handle any signals which may have arrived */
      sig_dispatch_pending (假);
      _my_tls.call_signal_handler ();
      _my_tls.incyg = _my_tls.incyg - 1;	/* Not in Cygwin anymore */
      cygwin_exit (user_data->main (__argc, newargv, environ));
    }
  __asm__ ("				\n\
	.global _cygwin_exit_return	\n\
	.global __cygwin_exit_return	\n\
_cygwin_exit_return:			\n\
__cygwin_exit_return:			\n\
		nop			\n\
");
}

外部 "C" 空
_dll_crt0 ()
{
  /* Starting with Windows 10 rel 1511, the main stack of an application is
     not reproducible if a 64 bit process has been started from a 32 bit
     process.  Given that we have enough virtual address space on 64 bit
     anyway, we now always move the main thread stack to the stack area
     reserved for pthread stacks.  This allows a reproducible stack space
     under our own control and avoids collision with the OS. */
  如果 (!dynamically_loaded)
    {
      如果 (__in_forkee != FORKING)
	{
	  /* Must be static since it's referenced after the stack and frame
	     pointer registers have been changed. */
	  静态 PVOID allocationbase;
	  PVOID stackaddr = create_new_main_thread_stack (allocationbase);
	  如果 (stackaddr)
	    {
#ifdef __x86_64__
	      /* Set stack pointer to new address.  Set frame pointer to
	         stack pointer and subtract 32 bytes for shadow space. */
	      __asm__ ("\n\
		       movq %[ADDR], %%rsp \n\
		       movq  %%rsp, %%rbp  \n\
		       subq  $32,%%rsp     \n"
		       : : [ADDR] "r" (stackaddr));
#else
#error unimplemented for this target
#endif
	      /* We're on the new stack now.  Free up space taken by the former
		 main thread stack and set DeallocationStack correctly. */
	      VirtualFree (NtCurrentTeb ()->DeallocationStack, 0, MEM_RELEASE);
	      NtCurrentTeb ()->DeallocationStack = allocationbase;
	    }
	}
      否则
	fork_info->alloc_stack ();
    }

  fesetenv (FE_DFL_ENV);
  _main_tls = &_my_tls;
  _main_tls->call ((DWORD (*) (空 *, 空 *)) dll_crt0_1, NULL);
}

空
dll_crt0 (per_process *uptr)
{
  /* Set the local copy of the pointer into the user space. */
  如果 (__in_forkee != FORKING && uptr && uptr != user_data)
    {
      memcpy (user_data, uptr, per_process_overwrite);
      *(user_data->impure_ptr_ptr) = _GLOBAL_REENT;
    }
  _dll_crt0 ();
}

/* This must be called by anyone who uses LoadLibrary to load cygwin1.dll.
   You must have __CYGTLS_PADSIZE__ bytes reserved at the bottom of the stack
   calling this function, and that storage must not be overwritten until you
   unload cygwin1.dll, as it is used for _my_tls.  It is best to load
   cygwin1.dll before spawning any additional threads in your process.

   See winsup/testsuite/cygload for an example of how to use cygwin1.dll
   from MSVC and non-cygwin MinGW applications.  */
外部 "C" 空
#ifdef __日月系统__
msys_dll_init ()
#else
cygwin_dll_init ()
#endif
{
  静态 整数 _fmode;

  user_data->magic_biscuit = 大小 (per_process);
  user_data->fmode_ptr = &_fmode;
  _dll_crt0 ();
}

外部 "C" 空
__main (空)
{
  /* Ordering is critical here.  DLL ctors have already been
     run as they were being loaded, so we should stack the
     queued call to DLL dtors now.  */
  atexit (dll_global_dtors);
  执行全局构造 (user_data->ctors, 假);
  /* Now we have run global ctors, register their dtors.

     At exit, global dtors will run first, so the app can still
     use shared library functions while terminating; then the
     DLLs will be destroyed; finally newlib will shut down stdio
     and terminate itself.  */
  atexit (执行全局析构);
  sig_dispatch_pending (真);
}

空
do_exit (整数 status)
{
  syscall_printf ("do_exit (%d), exit_state %d", status, exit_state);

  lock_process until_exit (真);

  如果 (exit_state < ES_EVENTS_TERMINATE)
    exit_state = ES_EVENTS_TERMINATE;

  如果 (exit_state < ES_SIGNAL)
    {
      exit_state = ES_SIGNAL;
      signal (SIGCHLD, SIG_IGN);
      signal (SIGHUP, SIG_IGN);
      signal (SIGINT, SIG_IGN);
      signal (SIGQUIT, SIG_IGN);
    }

  如果 (exit_state < ES_CLOSEALL)
    {
      exit_state = ES_CLOSEALL;
      close_all_files ();
    }

  UINT n = (UINT) status;
  如果 (exit_state < ES_THREADTERM)
    {
      exit_state = ES_THREADTERM;
      cygthread::terminate ();
    }

  myself->stopsig = 0;

  如果 (exit_state < ES_HUP_PGRP)
    {
      exit_state = ES_HUP_PGRP;
      /* Kill orphaned children on group leader exit */
      如果 (myself->has_pgid_children && myself->pid == myself->pgid)
	{
	  siginfo_t si = {0};
	  si.si_signo = -SIGHUP;
	  si.si_code = SI_KERNEL;
	  sigproc_printf ("%u == pgrp %u, send SIG{HUP,CONT} to stopped children",
			  myself->pid, myself->pgid);
	  kill_pgrp (myself->pgid, si);
	}
    }

  如果 (exit_state < ES_HUP_SID)
    {
      exit_state = ES_HUP_SID;
      /* Kill the foreground process group on session leader exit */
      如果 (getpgrp () > 0 && myself->pid == myself->sid && real_tty_attached (myself))
	{
	  tty *tp = cygwin_shared->tty[myself->ctty];
	  sigproc_printf ("%u == sid %u, send SIGHUP to children",
			  myself->pid, myself->sid);

	/* CGF FIXME: This can't be right. */
	  如果 (tp->getsid () == myself->sid)
	    tp->kill_pgrp (SIGHUP);
	}

    }

  myself.exit (n);
}

/* When introducing support for -fuse-cxa-atexit with Cygwin 1.7.32 and
   GCC 4.8.3-3, we defined __dso_value as &ImageBase.  This supposedly allowed
   a reproducible value which could also be easily evaluated in cygwin_atexit.
   However, when building C++ applications with -fuse-cxa-atexit, G++ creates
   calls to __cxa_atexit using the *address* of __dso_handle as DSO handle.

   So what we do here is this:  A call to __cxa_atexit from the application
   actually calls cygwin__cxa_atexit.  From dso_handle (which is either
   &__dso_handle, or __dso_handle == ImageBase or NULL) we fetch the dll
   structure of the DLL.  Then use dll::handle == ImageBase as the actual DSO
   handle value in calls to __cxa_atexit and __cxa_finalize.
   Thus, __cxa_atexit becomes entirely independent of the incoming value of
   dso_handle, as long as it's *some* pointer into the DSO's address space. */
外部 "C" 整数
cygwin__cxa_atexit (空 (*fn)(空 *), 空 *obj, 空 *dso_handle)
{
  dll *d = dso_handle ? dlls.find (dso_handle) : NULL;
  返回 __cxa_atexit (fn, obj, d ? d->handle : NULL);
}

/* This function is only called for applications built with Cygwin versions
   up to API 0.279.  Starting with API 0.280 (Cygwin 1.7.33/1.8.6-2), atexit
   is a statically linked function inside of libcygwin.a.  The reason is that
   the old method to fetch the caller return address is unreliable given GCCs
   ability to perform tail call elimination.  For the details, see the below
   comment.  The atexit replacement is defined in libcygwin.a to allow reliable
   access to the correct DSO handle. */
外部 "C" 整数
cygwin_atexit (空 (*fn) (空))
{
  整数 res;

  dll *d = dlls.find ((空 *) _my_tls.retaddr ());
  /* x86_64 DLLs created with GCC 4.8.3-3 register __gcc_deregister_frame
     as atexit function using a call to atexit, rather than __cxa_atexit.
     Due to GCC's tail call optimizing, cygwin_atexit doesn't get the correct
     return address on the stack.  As a result it fails to get the HMODULE of
     the caller and thus calls atexit rather than __cxa_atexit.  Then, if the
     module gets dlclosed, __cxa_finalize (called from dll_list::detach) can't
     remove __gcc_deregister_frame from the atexit function chain.  So at
     process exit, __call_exitprocs calls __gcc_deregister_frame while the
     module is already unloaded and the __gcc_deregister_frame function not
     available ==> SEGV.

     This also occurs for other functions.

     Workaround: If dlls.find fails, try to find the dll entry of the DLL
     containing fn.  If that works, proceed by calling __cxa_atexit, otherwise
     call atexit.

     This *should* be sufficiently safe.  Ultimately, new applications will
     use the statically linked atexit function though, as outlined above. */
  如果 (!d)
    d = dlls.find ((空 *) fn);
  res = d ? __cxa_atexit ((空 (*) (空 *)) fn, NULL, d->handle) : atexit (fn);
  返回 res;
}

外部 "C" 空
cygwin_exit (整数 n)
{
  exit_state = ES_EXIT_STARTING;
  exit (n);
}

外部 "C" 空
_exit (整数 n)
{
  do_exit (((DWORD) n & 0xff) << 8);
}

外部 "C" 空 rywin_stackdump ();

外部 "C" 空
vapi_fatal (常量 字符 *fmt, va_list ap)
{
  字符 buf[4096];
  整数 n = __small_sprintf (buf, "%P: *** fatal error %s- ",
				(__in_forkee == FORKING)
				? "in forked process " : "");
  __small_vsprintf (buf + n, fmt, ap);
  va_end (ap);
  strace.prntf (_STRACE_SYSTEM, NULL, "%s", buf);
  api_fatal_debug();
  myself.exit (__api_fatal_exit_val);
}

外部 "C" 空
api_fatal (常量 字符 *fmt, ...)
{
  va_list ap;

  va_start (ap, fmt);
  vapi_fatal (fmt, ap);
}

空
multiple_cygwin_problem (常量 字符 *what, uintptr_t magic_version, uintptr_t version)
{
  如果 (_cygwin_testing && (strstr (what, "proc")))
    {
      child_proc_info->type = _CH_WHOOPS;
      返回;
    }

  如果 (GetEnvironmentVariableA ("CYGWIN_MISMATCH_OK", NULL, 0))
    返回;

  如果 (CYGWIN_VERSION_MAGIC_VERSION (magic_version) == version)
    system_printf ("%s magic number mismatch detected - %p/%ly", what, magic_version, version);
  否则
    api_fatal ("%s mismatch detected - %ly/%ly.\n\
This problem is probably due to using incompatible versions of the cygwin DLL.\n\
Search for cygwin1.dll using the Windows Start->Find/Search facility\n\
and delete all but the most recent version.  The most recent version *should*\n\
reside in x:\\cygwin\\bin, where 'x' is the drive on which you have\n\
installed the cygwin distribution.  Rebooting is also suggested if you\n\
are unable to find another cygwin DLL.",
	       what, magic_version, version);
}

#ifdef DEBUGGING
空
cygbench (常量 字符 *s)
{
  如果 (GetEnvironmentVariableA ("CYGWIN_BENCH", NULL, 0))
    small_printf ("%05u ***** %s : %10d\n", GetCurrentProcessId (), s, strace.microseconds ());
}
#endif
