/* dtable.h: fd table definition.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#pragma once

/* Initial and increment values for cygwin's fd table */
#define NOFILE_INCR    32

#include "thread.h"
#include "sync.h"

类 suffix_info;

#define BFH_OPTS (PC_NULLEMPTY | PC_FULL | PC_POSIX)
#define FDTAB_RESERVED ((fhandler_base *) -1)
类 dtable
{
  类 dtable_fds
  {
    fhandler_base **fds;
  公开:
    内联 空 set_fhandler (整数 fd, fhandler_base *fh) {fds[fd] = fh;}
    内联 fhandler_base *运算符 [](整数 fd) 常量
    {
      fhandler_base *fh = fds[fd];
      返回 (fh == FDTAB_RESERVED) ? NULL : fh;
    }
    运算符 fhandler_base **() {返回 fds;}
    空 运算符 = (fhandler_base **ptr) {fds = ptr;}
    内联 空 reserve (整数 fd) { fds[fd] = FDTAB_RESERVED; }
    内联 空 unreserve (整数 fd)
    {
      如果 (fds[fd] == FDTAB_RESERVED)
	fds[fd] = NULL;
    }
    内联 布尔类型 reserved (整数 fd) { 返回 fds[fd] == FDTAB_RESERVED; }
  };
  dtable_fds fds;
  fhandler_base **archetypes;
  无符号 narchetypes;
  无符号 farchetype;
  静态 常量 整数 initial_archetype_size = 8;
  size_t first_fd_for_open;
  整数 cnt_need_fixup_before;
公开:
  size_t size;

  dtable () : archetypes (NULL), narchetypes (0), farchetype (0), first_fd_for_open(3), cnt_need_fixup_before(0) {}
  空 init () {first_fd_for_open = 3;}

  空 dec_need_fixup_before ()
    { 如果 (cnt_need_fixup_before > 0) --cnt_need_fixup_before; }
  空 inc_need_fixup_before ()
    { cnt_need_fixup_before++; }
  布尔类型 need_fixup_before ()
    { 返回 cnt_need_fixup_before > 0; }

  空 move_fd (整数, 整数);
  整数 vfork_child_dup ();
  空 vfork_parent_restore ();
  空 vfork_child_fixup ();
  fhandler_base *dup_worker (fhandler_base *oldfh, 整数 flags);
  整数 extend (size_t, size_t);
  空 fixup_after_fork (HANDLE);
  空 fixup_close (size_t, fhandler_base *);

  内联 整数 not_open (整数 fd)
  {
    lock ();
    整数 res = fd < 0 || fd >= (整数) size || fds[fd] == NULL;
    unlock ();
    返回 res;
  }
  整数 find_unused_handle (size_t start);
  整数 find_unused_handle () { 返回 find_unused_handle (first_fd_for_open);}
  空 release (整数 fd);
  空 init_std_file_from_handle (整数 fd, HANDLE handle);
  整数 dup3 (整数 oldfd, 整数 newfd, 整数 flags);
  空 fixup_after_exec ();
  内联 空 set_fhandler (整数 fd, fhandler_base *fh)
  {
    fds.set_fhandler (fd, fh);
  }
  内联 fhandler_base *运算符 [](整数 fd) 常量 { 返回 fds[fd]; }
  布尔类型 select_read (整数 fd, select_stuff *);
  布尔类型 select_write (整数 fd, select_stuff *);
  布尔类型 select_except (整数 fd, select_stuff *);
  运算符 fhandler_base **() {返回 fds;}
  空 stdio_init ();
  空 get_debugger_info ();
  空 set_file_pointers_for_exec ();
  fhandler_base *find_archetype (device& dev);
  fhandler_base **add_archetype ();
  空 delete_archetype (fhandler_base *);
  空 fixup_before_exec (DWORD win_proc_id);
  空 fixup_before_fork (DWORD win_proc_id);
  空 lock () {lock_process::locker.acquire ();}
  空 unlock () {lock_process::locker.release ();}
  内联 空 reserve (整数 fd) { fds.reserve (fd); }
  内联 空 unreserve (整数 fd) { fds.unreserve (fd); }
  内联 布尔类型 reserved (整数 fd) { 返回 fds.reserved (fd); }
};

fhandler_base *build_fh_dev (常量 device&, 常量 字符 * = NULL);
fhandler_base *build_fh_name (常量 字符 *, 无符号 = 0, suffix_info * = NULL);
fhandler_base *build_fh_pc (path_conv& pc);

空 dtable_init ();
空 stdio_init ();
外部 dtable fdtab;

外部 "C" 整数 getfdtabsize ();
外部 "C" 空 setfdtabsize (整数);
