/* pinfo.h: process table info

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#pragma once

#include <sys/resource.h>
#include "thread.h"

联合体 commune_result
{
  结构体 {
    字符 *s;
    size_t n;
  };
  结构体 {
    sigset_t pnd;
    sigset_t blk;
    sigset_t ign;
  };
};

枚举 picom
{
  PICOM_EXTRASTR = 0x80000000,
  PICOM_CMDLINE = 1,
  PICOM_CWD = 2,
  PICOM_ROOT = 3,
  PICOM_FDS = 4,
  PICOM_FD = 5,
  PICOM_PIPE_FHANDLER = 6,
  PICOM_FILE_PATHCONV = 7,
  PICOM_ENVIRON = 8,
  PICOM_SIGINFO = 9
};

#define EXITCODE_SET		0x8000000
#define EXITCODE_NOSET		0x4000000
#define EXITCODE_RETRY		0x2000000
#define EXITCODE_OK		0x1000000
#define EXITCODE_FORK_FAILED	0x0800000

类 fhandler_pipe;

pid_t create_cygwin_pid ();
pid_t cygwin_pid (DWORD);

类 _pinfo
{
公开:
  /* Cygwin pid */
  pid_t pid;

  /* Various flags indicating the state of the process.  See PID_
     constants in <sys/cygwin.h>. */
  易变 DWORD process_state;

  pid_t ppid;		/* Parent process id.  */

  DWORD exitcode;	/* set when process exits */

  /* > 0 if started by a cygwin process */
  DWORD cygstarted;

  /* dwProcessId contains the processid used for sending signals.  It
    will be reset in a child process when it is capable of receiving
    signals.  */
  DWORD dwProcessId;

  /* Used to spawn a child for fork(), among other things.  The other
     members of _pinfo take only a bit over 200 bytes.  So cut off a
     couple of bytes from progname to allow the _pinfo structure not
     to exceed 64K.  Otherwise it blocks another 64K block of VM for
     the process.  */
  WCHAR progname[NT_MAX_PATH - 512];

  /* User information.
     The information is derived from the GetUserName system call,
     with the name looked up in /etc/passwd and assigned a default value
     if not found.  This data resides in the shared data area (allowing
     tasks to store whatever they want here) so it's for informational
     purposes only. */
  uid_t uid;	/* User ID */
  gid_t gid;	/* Group ID */
  pid_t pgid;	/* Process group ID */
  pid_t sid;	/* Session ID */
  整数 ctty;	/* Control tty */
  布尔类型 has_pgid_children;/* True if we've forked or spawned children with our GID. */

  /* Resources used by process. */
  长整型 start_time;
  结构体 rusage rusage_self;
  结构体 rusage rusage_children;

  整数 nice;          /* nice value for SCHED_OTHER and SCHED_BATCH. */
  整数 sched_policy;  /* SCHED_OTHER/BATCH/IDLE/FIFO/RR */
  布尔类型 sched_reset_on_fork;  /* true if SCHED_RESET_ON_FORK flag was set. */

  /* Non-zero if process was stopped by a signal. */
  字符 stopsig;

  内联 空 set_has_pgid_children ()
  {
    如果 (pgid == pid)
      has_pgid_children = 1;
  }

  内联 空 set_has_pgid_children (布尔类型 val) {has_pgid_children = val;}

  commune_result commune_request (__uint32_t, ...);
  布尔类型 alive ();
  fhandler_pipe *pipe_fhandler (int64_t, size_t &);
  空 *file_pathconv (整数, uint32_t, size_t &);
  字符 *fd (整数 fd, size_t &);
  字符 *fds (size_t &);
  字符 *root (size_t &);
  字符 *cwd (size_t &);
  字符 *cmdline (size_t &);
  字符 *environ (size_t &);
  字符 *win_heap_info (size_t &);
  整数 siginfo (sigset_t &, sigset_t &, sigset_t &);
  布尔类型 set_ctty (类 fhandler_termios *, 整数);
  布尔类型 alert_parent (字符);
  整数 kill (siginfo_t&);
  布尔类型 exists ();
  常量 字符 *_ctty (字符 *);

  /* "Special" here means a non-cygwin process or a process whose parent
     is not a cygwin process */
  内联 布尔类型 is_foreground_special_process (pid_t tty_pgid)
  {
    如果 (pgid != tty_pgid) /* The process is background */
      返回 假;
    如果 (!(process_state & PID_CYGPARENT))
      返回 真;
    返回 !!(process_state & PID_NOTCYGWIN);
  }
  内联 布尔类型 is_foreground_non_cygwin_process (pid_t tty_pgid)
  {
    如果 (pgid != tty_pgid)
      返回 假;
    返回 !!(process_state & PID_NOTCYGWIN);
  }
  内联 布尔类型 is_gdb_with_foreground_non_cygwin_inferior (pid_t tty_pgid)
  {
    如果 (pgid == tty_pgid) /* GDB is the foreground process */
      返回 假;
    如果 (wpid_debuggee_maybe == 0)
      返回 假;
    /* Below is true for GDB with non-cygwin inferior */
    返回 !cygwin_pid (wpid_debuggee_maybe);
  }
  内联 布尔类型 is_cygwin_inferior_being_debugged ()
  {
    如果 (cygstarted)
      返回 假;
    如果 (process_state & PID_NOTCYGWIN)
      返回 假;
    返回 !!(process_state & PID_DEBUGGED);
  }

  /* signals */
  HANDLE sendsig;
  HANDLE exec_sendsig;
  DWORD exec_dwProcessId;

  DWORD wpid_debuggee_maybe;
公开:
  友元 类 pinfo_minimal;
};

DWORD commune_process (空 *);

枚举 parent_alerter
{
  __ALERT_REPARENT = 111,		// arbitrary non-signal value
  __ALERT_ALIVE   =  112
};

类 pinfo_minimal
{
  HANDLE h;
公开:
  HANDLE hProcess;
  HANDLE rd_proc_pipe;
  pinfo_minimal (): h (NULL), hProcess (NULL), rd_proc_pipe (NULL) {}
  空 set_rd_proc_pipe (HANDLE& h) {rd_proc_pipe = h;}
  空 set_inheritance (布尔类型);
  友元 类 pinfo;
};

类 pinfo: 公开 pinfo_minimal
{
  布尔类型 destroy;
  HANDLE winpid_hdl;
  _pinfo *procinfo;
公开:
  布尔类型 waiter_ready;
  类 cygthread *wait_thread;

  空 init (pid_t, DWORD, HANDLE);
  显式 pinfo (_pinfo *x = NULL)
  : pinfo_minimal (), destroy (假), winpid_hdl (NULL), procinfo (x),
    waiter_ready (假), wait_thread (NULL) {}
  pinfo (pid_t n, DWORD flag = 0)
  : pinfo_minimal (), destroy (假), winpid_hdl (NULL), procinfo (NULL),
    waiter_ready (假), wait_thread (NULL)
  {
    init (n, flag, NULL);
  }
  pinfo (HANDLE, pinfo_minimal&, pid_t);
  空 thisproc (HANDLE);
  空 create_winpid_symlink ();
  内联 空 _pinfo_release ();
  空 release ();
  布尔类型 wait ();
  ~pinfo ()
  {
    如果 (destroy && procinfo)
      release ();
  }
  空 exit (DWORD n) 属性 ((noreturn, ));
  空 maybe_set_exit_code_from_windows ();
  空 set_exit_code (DWORD n);
  _pinfo *运算符 -> () 常量 {返回 procinfo;}
  布尔类型 运算符 == (常量 pinfo &x) 常量 {返回 x.procinfo == procinfo;}
  _pinfo *运算符 * () 常量 {返回 procinfo;}
  运算符 _pinfo * () 常量 {返回 procinfo;}
  整数 运算符 !() 常量 {返回 !procinfo;}
  空 preserve () { destroy = 假; }
  空 allow_remove () { destroy = 真; }
#ifndef SIG_BAD_MASK		// kludge to ensure that sigproc.h included
  // int attach () {system_printf ("attach is not here"); return 0;}
  // int remember (bool) {system_printf ("remember is not here"); return 0;}
#else
  整数 attach ()
  {
    整数 res = proc_subproc (PROC_ATTACH_CHILD, (uintptr_t) 这个);
    destroy = res ? 假 : 真;
    返回 res;
  }
  整数 remember ()
  {
    整数 res = proc_subproc (PROC_ADD_CHILD, (uintptr_t) 这个);
    destroy = res ? 假 : 真;
    返回 res;
  }
#endif
  HANDLE shared_handle () {返回 h;}
  HANDLE shared_winpid_handle () {返回 winpid_hdl;}
  空 set_acl ();
  友元 类 _pinfo;
  友元 类 winpids;
私有:
  DWORD status_exit (DWORD);
};

#define MAX_PID 4194304

#define ISSTATE(p, f)	(!!((p)->process_state & f))
#define NOTSTATE(p, f)	(!((p)->process_state & f))

类 winpids
{
  布尔类型 make_copy;
  DWORD npidlist;
  DWORD *pidlist;
  pinfo *pinfolist;
  DWORD pinfo_access;		// access type for pinfo open
  DWORD enum_processes (布尔类型 winpid);
  DWORD enum_init (布尔类型 winpid);
  空 add (DWORD& nelem, 布尔类型, DWORD pid);
公开:
  DWORD npids;
  内联 空 reset () { release (); npids = 0;}
  空 set (布尔类型 winpid);
  winpids (): make_copy (真) {}
  winpids (DWORD acc): make_copy (假), npidlist (0), pidlist (NULL),
		       pinfolist (NULL), pinfo_access (acc), npids (0)
  {
    set (0);
  }
  内联 DWORD& winpid (整数 i) 常量 {返回 pidlist[i];}
  内联 _pinfo *运算符 [] (整数 i) 常量 {返回 (_pinfo *) pinfolist[i];}
  ~winpids ();
  空 release ();
};

空 pinfo_init (字符 **, 整数);
外部 pinfo myself;

/* Helper class to allow convenient setting and unsetting a process_state
   flag in myself.  This is used in certain fhandler read/write methods
   to set the PID_TTYIN/PID_TTYOU flags in myself->process_state. */
类 push_process_state
{
私有:
  整数 flag;
公开:
  push_process_state (整数 add_flag)
  {
    flag = add_flag;
    InterlockedOr ((LONG *) &myself->process_state, flag);
  }
  空 pop () { InterlockedAnd ((LONG *) &myself->process_state, ~(flag)); }
  ~push_process_state () { pop (); }
};

#define _P_VFORK 0
#define _P_SYSTEM 512
/* Add this flag in calls to child_info_spawn::worker if the calling function
   is one of 'p' type functions: execlp, execvp, spawnlp, spawnvp.  Per POSIX,
   only these p-type functions fall back to call /bin/sh if the file is not a
   binary.  The setting of _P_PATH_TYPE_EXEC is used as a bool value in
   av::fixup to decide if the file should be evaluated as a script, or if
   ENOEXEC should be returned. */
#define _P_PATH_TYPE_EXEC	0x1000

/* Helper macro to mask actual mode and drop additional flags defined above. */
#define _P_MODE(x)		((x) & 0xfff)

#define __ctty() _ctty ((char *) alloca (sizeof ("ctty /dev/tty") + 20))
#define myctty() myself->__ctty ()

/* For mmaps across fork(). */
整数 fixup_mmaps_after_fork (HANDLE parent);
/* For mmaps across spawn/exec (cygheap replaced by parent's copy). */
空 fixup_mmaps_after_exec ();
/* for shm areas across fork (). */
整数 fixup_shms_after_fork ();

空 fill_rusage (结构体 rusage *, HANDLE);
空 add_rusage (结构体 rusage *, 结构体 rusage *);
