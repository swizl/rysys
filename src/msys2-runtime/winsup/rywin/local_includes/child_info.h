/* child_info.h: shared child info for cygwin

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include <setjmp.h>

枚举 child_info_types
{
  _CH_NADA = 0,
  _CH_EXEC = 1,
  _CH_SPAWN = 2,
  _CH_FORK = 3,
  _CH_WHOOPS = 4
};

枚举 child_status
{
  _CI_STRACED	 = 0x01,
  _CI_ISCYGWIN	 = 0x02,
  _CI_SAW_CTRL_C = 0x04,
  _CI_SILENTFAIL = 0x08
};

#define OPROC_MAGIC_MASK 0xff00ff00
#define OPROC_MAGIC_GENERIC 0xaf00f000

#define PROC_MAGIC_GENERIC 0xaf00fa64

#define EXEC_MAGIC_SIZE sizeof(child_info)

/* Change this value if you get a message indicating that it is out-of-sync. */
#define CURR_CHILD_INFO_MAGIC 0x3c5c4429U

#include "pinfo.h"
结构体 cchildren
{
  pid_t pid;
  pinfo_minimal p;
};

/* NOTE: Do not make gratuitous changes to the names or organization of the
   below class.  The layout is checksummed to determine compatibility between
   different cygwin versions. */
类 child_info
{
公开:
  DWORD msv_count;	// set to 0
  DWORD cb;		// size of this record
  DWORD intro;		// improbable string
  DWORD magic;		// magic number unique to child_info
  无符号 短整型 type;	// type of record, exec, spawn, fork
  init_cygheap *cygheap;
  空 *cygheap_max;
  无符号 字符 flag;
  整数 retry;		// number of times we've tried to start child process
  HANDLE rd_proc_pipe;
  HANDLE wr_proc_pipe;
  HANDLE subproc_ready;	// used for synchronization with parent
  HANDLE user_h;
  HANDLE parent;
  DWORD parent_winpid;
  DWORD cygheap_reserve_sz;
  无符号 fhandler_union_cb;
  DWORD exit_code;	// process exit code
  静态 整数 retry_count;// retry count;
  sigset_t sigmask;

  child_info (无符号, child_info_types, 布尔类型);
  child_info (): subproc_ready (NULL), parent (NULL) {}
  ~child_info ();
  空 refresh_cygheap () { cygheap_max = ::cygheap_max; }
  空 ready (布尔类型);
  布尔类型 sync (整数, HANDLE&, DWORD);
  DWORD proc_retry (HANDLE);
  布尔类型 isstraced () 常量 {返回 !!(flag & _CI_STRACED);}
  布尔类型 iscygwin () 常量 {返回 !!(flag & _CI_ISCYGWIN);}
  布尔类型 saw_ctrl_c () 常量 {返回 !!(flag & _CI_SAW_CTRL_C);}
  布尔类型 silentfail () 常量 {返回 !!(flag & _CI_SILENTFAIL);}
  空 prefork (布尔类型 = 假);
  空 cleanup ();
  空 postfork (pinfo& child)
  {
    ForceCloseHandle (wr_proc_pipe);
    wr_proc_pipe = NULL;
    child.set_rd_proc_pipe (rd_proc_pipe);
    rd_proc_pipe = NULL;
  }
  空 silentfail (布尔类型 f)
  {
    如果 (f)
      flag |= _CI_SILENTFAIL;
    否则
      flag &= ~_CI_SILENTFAIL;
  }
};

类 mount_info;

类 child_info_fork: 公开 child_info
{
公开:
  HANDLE forker_finished;// for synchronization with child
  jmp_buf jmp;		// where child will jump to
  空 *stackaddr;	// DeallocationStack or user-provided allocation address
			// of parent thread
  空 *stacklimit;	// StackLimit of parent thread
  空 *stackbase;	// StackBase of parent thread
  size_t guardsize;     // size of POSIX guard region or (size_t) -1 if
			// user stack
  child_info_fork ();
  空 handle_fork ();
  布尔类型 abort (常量 字符 *fmt = NULL, ...);
  空 alloc_stack ();
};

类 fhandler_base;

类 cygheap_exec_info
{
公开:
  整数 argc;
  字符 **argv;
  整数 envc;
  字符 **envp;
  HANDLE myself_pinfo;
  整数 nchildren;
  cchildren children[0];
  静态 cygheap_exec_info *alloc ();
  空 record_children ();
  空 reattach_children (HANDLE);
};

类 child_info_spawn: 公开 child_info
{
  HANDLE hExeced;
  HANDLE ev;
  HANDLE sem;
  pid_t cygpid;
公开:
  cygheap_exec_info *moreinfo;
  整数 __stdin;
  整数 __stdout;

  空 cleanup ();
  child_info_spawn () {};
  child_info_spawn (child_info_types);
  child_info_spawn (child_info_types, 布尔类型);
  空 record_children ();
  空 reattach_children ();
  空 *运算符 新建 (size_t, 空 *p) 属性 ((nothrow)) {返回 p;}
  空 set (child_info_types ci, 布尔类型 b) { 新建 (这个) child_info_spawn (ci, b);}
  空 handle_spawn ();
  空 set_sem (HANDLE _sem)
  {
    /* Don't leak semaphore handle into exec'ed process. */
    SetHandleInformation (sem = _sem, HANDLE_FLAG_INHERIT, 0);
  }
  布尔类型 set_saw_ctrl_c ()
  {
    如果 (!has_execed ())
      返回 假;
    flag |= _CI_SAW_CTRL_C;
    返回 真;
  }
  布尔类型 signal_myself_exited ()
  {
    如果 (!ev)
      返回 假;
    否则
      {
	SetEvent (ev);
	返回 真;
      }
  }
  空 wait_for_myself ();
  布尔类型 has_execed () 常量
  {
    如果 (hExeced)
      返回 真;
    如果 (type != _CH_EXEC)
      返回 假;
    返回 !!hExeced;
  }
  布尔类型 get_parent_handle ();
  布尔类型 has_execed_cygwin () 常量 { 返回 iscygwin () && has_execed (); }
  运算符 HANDLE& () {返回 hExeced;}
  整数 worker (常量 字符 *, 常量 字符 *常量 *, 常量 字符 *常量 [],
		     整数, 整数 = -1, 整数 = -1);
};

外部 child_info_spawn ch_spawn;

#define have_execed ch_spawn.has_execed ()
#define have_execed_cygwin ch_spawn.has_execed_cygwin ()

外部 "C" {
外部 child_info *child_proc_info;
外部 child_info_spawn *spawn_info 汇编 (_SYMSTR (child_proc_info));
外部 child_info_fork *fork_info 汇编 (_SYMSTR (child_proc_info));
}
