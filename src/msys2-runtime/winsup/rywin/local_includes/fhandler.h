/* fhandler.h

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#pragma once
#include "pinfo.h"

#include "tty.h"
#include "mqueue_types.h"
#include <rywin/_socketflags.h>
#include <rywin/_ucred.h>
#include <sys/un.h>
#include <sys/param.h>

/* It appears that 64K is the block size used for buffered I/O on NT.
   Using this blocksize in read/write calls in the application results
   in a much better performance than using smaller values. */
#define PREFERRED_IO_BLKSIZE ((blksize_t) 65536)

/* It also appears that this may be the only acceptable block size for
   atomic writes to a pipe.  It is a shame that we have to make this
   so small.  http://cygwin.com/ml/cygwin/2011-03/msg00541.html  */
#define DEFAULT_PIPEBUFSIZE PREFERRED_IO_BLKSIZE

/* Used for fhandler_pipe::create.  Use an available flag which will
   never be used in Cygwin for this function. */
#define PIPE_ADD_PID	FILE_FLAG_FIRST_PIPE_INSTANCE

#define O_TMPFILE_FILE_ATTRS (FILE_ATTRIBUTE_TEMPORARY | FILE_ATTRIBUTE_HIDDEN)

/* Buffer size for ReadConsoleInput() and PeekConsoleInput(). */
/* Per MSDN, max size of buffer required is below 64K. */
/* (65536 / sizeof (INPUT_RECORD)) is 3276, however,
   ERROR_NOT_ENOUGH_MEMORY occurs in win7 if this value is used. */
#define INREC_SIZE 2048

/* Helper function to allow checking if some offset in a file is so far
   beyond EOF, that at least one sparse chunk fits into the span. */
内联 布尔类型
span_sparse_chunk (off_t new_pos, off_t old_eof)
{
  返回 roundup2 (old_eof, FILE_SPARSE_GRANULARITY) + FILE_SPARSE_GRANULARITY
	 <= rounddown (new_pos, FILE_SPARSE_GRANULARITY);
}

外部 常量 字符 *windows_device_names[];
外部 结构体 __cygwin_perfile *perfile_table;
#define __fmode (*(user_data->fmode_ptr))
外部 常量 字符 dev_disk[];
外部 常量 size_t dev_disk_len;
外部 常量 字符 proc[];
外部 常量 size_t proc_len;
外部 常量 字符 procsys[];
外部 常量 size_t procsys_len;

类 select_record;
类 select_stuff;
类 fhandler_disk_file;
类 inode_t;
类型定义 结构体 __DIR DIR;
结构体 dirent;
结构体 iovec;
结构体 acl;
结构体 __acl_t;

枚举 dirent_states
{
  dirent_ok		= 0x0000,
  dirent_saw_dot	= 0x0001,
  dirent_saw_dot_dot	= 0x0002,
  dirent_saw_eof	= 0x0004,
  dirent_isroot		= 0x0008,
  dirent_set_d_ino	= 0x0010,
  dirent_get_d_ino	= 0x0020,
  dirent_nfs_d_ino	= 0x0040,

  /* Global flags which must not be deleted on rewinddir or seekdir. */
  dirent_info_mask	= 0x0078
};

枚举 bind_state
{
  unbound = 0,
  bind_pending = 1,
  bound = 2
};

枚举 conn_state
{
  unconnected = 0,
  connect_pending = 1,
  connected = 2,
  listener = 3,
  connect_failed = 4	/* FIXME: Do we really need this?  It's basically
				  the same thing as unconnected. */
};

枚举 line_edit_status
{
  line_edit_ok = 0,
  line_edit_input_done = 1,
  line_edit_signalled = 2,
  line_edit_error = 3,
  line_edit_pipe_full = 4
};

枚举 bg_check_types
{
  bg_error = -1,
  bg_eof = 0,
  bg_ok = 1,
  bg_signalled = 2
};

枚举 query_state {
  no_query = 0,
  query_read_control = 1,
  query_read_attributes = 2,
  query_write_control = 3,
  query_write_dac = 4,
  query_write_attributes = 5
};

枚举 del_lock_called_from {
  on_close,
  after_fork,
  after_exec
};

枚举 virtual_ftype_t {
  virt_none	 = 0x0000,	/* Invalid, Error */
  virt_file	 = 0x0001,	/* Regular file */
  virt_symlink	 = 0x0002,	/* Symlink */
  virt_pipe	 = 0x0003,	/* Pipe */
  virt_socket	 = 0x0004,	/* Socket */
  virt_chr	 = 0x0005,	/* Character special */
  virt_blk	 = 0x0006,	/* Block special */
  virt_fdsymlink = 0x0007,	/* Fd symlink (e.g. /proc/<PID>/fd/0) */
  virt_fsfile	 = 0x0008,	/* FS-based file via /proc/sys */
  virt_dir_type	 = 0x1000,
  virt_directory = 0x1001,	/* Directory */
  virt_rootdir	 = 0x1002,	/* Root directory of virtual FS */
  virt_fsdir	 = 0x1003,	/* FS-based directory via /proc/sys */
};

静态 内联 布尔类型
virt_ftype_isfile (virtual_ftype_t _f)
{
  返回 _f != virt_none && !(_f & virt_dir_type);
}

静态 内联 布尔类型
virt_ftype_isdir (virtual_ftype_t _f)
{
  返回 _f & virt_dir_type;
}

类 fhandler_base
{
  友元 类 dtable;
  友元 空 close_all_files (布尔类型);

  结构体 status_flags
  {
    无符号 rbinary		: 1; /* binary read mode */
    无符号 rbinset		: 1; /* binary read mode explicitly set */
    无符号 wbinary		: 1; /* binary write mode */
    无符号 wbinset		: 1; /* binary write mode explicitly set */
    无符号 nohandle		: 1; /* No handle associated with fhandler. */
    无符号 did_lseek		: 1; /* set when lseek is called as a flag that
					_write should check if we've moved
					beyond EOF, zero filling or making
					file sparse if so. */
    无符号 query_open		: 3; /* open file without requesting either
					read or write access */
    无符号 close_on_exec      : 1; /* close-on-exec */
    无符号 need_fork_fixup    : 1; /* Set if need to fixup after fork. */
    无符号 mandatory_locking	: 1; /* Windows mandatory locking */

   公开:
    status_flags () :
      rbinary (0), rbinset (0), wbinary (0), wbinset (0), nohandle (0),
      did_lseek (0), query_open (no_query), close_on_exec (0),
      need_fork_fixup (0), mandatory_locking (0)
      {}
  } status, open_status;

 私有:
  ACCESS_MASK access;
  ULONG options;

  HANDLE io_handle;

  ino_t ino;	/* file ID or hashed filename, depends on FS. */
  LONG _refcnt;
 公开:
  结构体 rabuf_t
  {
    字符 *rabuf;		/* used for crlf conversion in text files */
    size_t ralen;
    size_t raixget;
    size_t raixput;
    size_t rabuflen;
  };

 保护:
  /* File open flags from open () and fcntl () calls */
  整数 openflags;

  结构体 rabuf_t ra;

  /* Used for posix_getdents () */
  DIR *_getdents_dir;

  /* Used for advisory file locking.  See flock.cc.  */
  int64_t unique_id;
  空 del_my_locks (del_lock_called_from);
  空 set_ino (ino_t i) { ino = i; }

  HANDLE read_state;
  HANDLE select_sem;

 公开:
  LONG inc_refcnt () {返回 InterlockedIncrement (&_refcnt);}
  LONG dec_refcnt () {返回 InterlockedDecrement (&_refcnt);}
  类 fhandler_base *archetype;
  整数 usecount;

  path_conv pc;

  虚函数 布尔类型 use_archetype () 常量 {返回 假;}
  虚函数 空 set_name (path_conv &pc);
  虚函数 空 set_name (常量 字符 *s)
  {
    pc.set_posix (s);
    pc.set_path (s);
  }
  整数 error () 常量 {返回 pc.error;}
  空 set_error (整数 error) {pc.error = error;}
  布尔类型 exists () 常量 {返回 pc.exists ();}
  整数 pc_binmode () 常量 {返回 pc.binmode ();}
  device& dev () {返回 pc.dev;}
  运算符 DWORD& () {返回 (DWORD&) pc;}
  fhandler_base ();
  虚函数 ~fhandler_base ();

  /* Non-virtual simple accessor functions. */
  空 set_handle (HANDLE x) { io_handle = x; }

  dev_t& get_device () { 返回 dev (); }
  _major_t get_major () { 返回 dev ().get_major (); }
  _minor_t get_minor () { 返回 dev ().get_minor (); }

  ACCESS_MASK get_access () 常量 { 返回 access; }
  空 set_access (ACCESS_MASK x) { access = x; }

  ULONG get_options () 常量 { 返回 options; }
  空 set_options (ULONG x) { options = x; }

  整数 get_flags () { 返回 openflags; }
  空 set_flags (整数 x, 整数 supplied_bin = 0);

  布尔类型 is_nonblocking ();
  空 set_nonblocking (整数);

  布尔类型 wbinary () 常量 { 返回 status.wbinset ? status.wbinary : 1; }
  布尔类型 rbinary () 常量 { 返回 status.rbinset ? status.rbinary : 1; }

  空 wbinary (布尔类型 b) {status.wbinary = b; status.wbinset = 1;}
  空 rbinary (布尔类型 b) {status.rbinary = b; status.rbinset = 1;}

  空 set_open_status () {open_status = status;}
  空 reset_to_open_binmode ()
  {
    set_flags ((get_flags () & ~(O_TEXT | O_BINARY))
	       | (((open_status.wbinset ? open_status.wbinary : 1)
		   || (open_status.rbinset ? open_status.rbinary : 1))
		   ? O_BINARY : O_TEXT));
  }

  IMPLEMENT_STATUS_FLAG (布尔类型, wbinset)
  IMPLEMENT_STATUS_FLAG (布尔类型, rbinset)
  IMPLEMENT_STATUS_FLAG (布尔类型, nohandle)
  IMPLEMENT_STATUS_FLAG (布尔类型, did_lseek)
  IMPLEMENT_STATUS_FLAG (query_state, query_open)
  IMPLEMENT_STATUS_FLAG (布尔类型, close_on_exec)
  IMPLEMENT_STATUS_FLAG (布尔类型, need_fork_fixup)
  IMPLEMENT_STATUS_FLAG (布尔类型, mandatory_locking)

  整数 get_default_fmode (整数 flags);

  虚函数 空 set_close_on_exec (布尔类型 val);

  LPSECURITY_ATTRIBUTES get_inheritance (布尔类型 all = 0)
  {
    如果 (all)
      返回 close_on_exec () ? &sec_all_nih : &sec_all;
    否则
      返回 close_on_exec () ? &sec_none_nih : &sec_none;
  }

  虚函数 整数 fixup_before_fork_exec (DWORD) { 返回 0; }
  虚函数 空 fixup_after_fork (HANDLE);
  虚函数 空 fixup_after_exec ();
  空 create_read_state (LONG n)
  {
    read_state = CreateSemaphore (&sec_none_nih, 0, n, NULL);
    ProtectHandle (read_state);
  }

  空 signal_read_state (LONG n)
  {
    ReleaseSemaphore (read_state, n, NULL);
  }

  虚函数 字符 *&rabuf () { 返回 ra.rabuf; };
  虚函数 size_t &ralen () { 返回 ra.ralen; };
  虚函数 size_t &raixget () { 返回 ra.raixget; };
  虚函数 size_t &raixput () { 返回 ra.raixput; };
  虚函数 size_t &rabuflen () { 返回 ra.rabuflen; };

  布尔类型 get_readahead_valid () { 返回 raixget () < ralen (); }
  整数 puts_readahead (常量 字符 *s, size_t len = (size_t) -1);
  整数 put_readahead (字符 value);

  整数 get_readahead ();
  整数 peek_readahead (整数 queryput = 0);

  空 set_readahead_valid (整数 val, 整数 ch = -1);

  整数 get_readahead_into_buffer (字符 *buf, size_t buflen);

  布尔类型 has_acls () 常量 { 返回 pc.has_acls (); }

  布尔类型 isremote () { 返回 pc.isremote (); }

  布尔类型 has_attribute (DWORD x) 常量 {返回 pc.has_attribute (x);}
  常量 字符 *get_name () 常量 { 返回 pc.get_posix (); }
  常量 字符 *get_win32_name () { 返回 pc.get_win32 (); }
  虚函数 dev_t get_dev () { 返回 get_device (); }
  /* Use get_plain_ino if the caller needs to avoid hashing if ino is 0. */
  ino_t get_plain_ino () { 返回 ino; }
  ino_t get_ino () { 返回 ino ?: ino = hash_path_name (0, pc.get_nt_native_path ()); }
  int64_t get_unique_id () 常量 { 返回 unique_id; }
  /* Returns name used for /proc/<pid>/fd in buf. */
  虚函数 字符 *get_proc_fd_name (字符 *buf);

  虚函数 空 set_no_inheritance (HANDLE &, 布尔类型);

  /* fixup fd possibly non-inherited handles after fork */
  布尔类型 fork_fixup (HANDLE, HANDLE &, 常量 字符 *);
  虚函数 布尔类型 need_fixup_before () 常量 {返回 假;}

  整数 open_with_arch (整数, mode_t = 0);
  整数 open_null (整数 flags);
  虚函数 整数 open (整数, mode_t);
  虚函数 fhandler_base *fd_reopen (整数, mode_t);
  虚函数 布尔类型 open_setup (整数 flags);
  虚函数 空 post_open_setup (整数 fd) {}
  空 set_unique_id (int64_t u) { unique_id = u; }
  空 set_unique_id () { NtAllocateLocallyUniqueId ((PLUID) &unique_id); }

  整数 close_with_arch (整数 flag = -1);
  虚函数 整数 close (整数 flag = -1);
  虚函数 空 cleanup ();
  整数 _archetype_usecount (常量 字符 *fn, 整数 ln, 整数 n)
  {
    如果 (!archetype)
      返回 0;
    archetype->usecount += n;
    如果 (strace.active ())
      strace.prntf (_STRACE_ALL, fn, "line %d:  %s<%p> usecount + %d = %d", ln, get_name (), archetype, n, archetype->usecount);
    返回 archetype->usecount;
  }

  整数 open_fs (整数, mode_t = 0);
# define archetype_usecount(n) _archetype_usecount (__PRETTY_FUNCTION__, __LINE__, (n))
  整数 close_fs () { 返回 fhandler_base::close (); }
  虚函数 整数 fstat (结构体 stat *buf);
  空 stat_fixup (结构体 stat *buf);
  整数 fstat_fs (结构体 stat *buf);
私有:
  整数 fstat_helper (结构体 stat *buf);
  整数 fstat_by_nfs_ea (结构体 stat *buf);
  整数 fstat_by_handle (结构体 stat *buf);
  整数 fstat_by_name (结构体 stat *buf);
公开:
  虚函数 整数 fstatvfs (结构体 statvfs *buf);
  整数 fstatvfs_by_handle (HANDLE h, 结构体 statvfs *buf);
  整数 utimens_fs (常量 结构体 timespec *);
  虚函数 整数 fchmod (mode_t mode);
  虚函数 整数 fchown (uid_t uid, gid_t gid);
  虚函数 整数 facl (整数, 整数, 结构体 acl *);
  虚函数 结构体 __acl_t *acl_get (uint32_t);
  虚函数 整数 acl_set (结构体 __acl_t *, uint32_t);
  虚函数 ssize_t fgetxattr (常量 字符 *, 空 *, size_t);
  虚函数 整数 fsetxattr (常量 字符 *, 常量 空 *, size_t, 整数);
  虚函数 整数 fadvise (off_t, off_t, 整数);
  虚函数 整数 fallocate (整数, off_t, off_t);
  虚函数 整数 link (常量 字符 *);
  虚函数 整数 utimens (常量 结构体 timespec *);
  虚函数 整数 fsync ();
  虚函数 整数 ioctl (无符号 整数 cmd, 空 *);
  虚函数 整数 fcntl (整数 cmd, intptr_t);
  虚函数 字符 常量 *ttyname () { 返回 get_name (); }
  虚函数 空 read (空 *ptr, size_t& len);
  虚函数 ssize_t write (常量 空 *ptr, size_t len);
  虚函数 ssize_t readv (常量 结构体 iovec *, 整数 iovcnt, ssize_t tot = -1);
  虚函数 ssize_t writev (常量 结构体 iovec *, 整数 iovcnt, ssize_t tot = -1);
  虚函数 ssize_t pread (空 *, size_t, off_t, 空 *aio = NULL);
  虚函数 ssize_t pwrite (空 *, size_t, off_t, 空 *aio = NULL);
  虚函数 off_t lseek (off_t offset, 整数 whence);
  虚函数 整数 lock (整数, 结构体 flock *);
  虚函数 整数 mand_lock (整数, 结构体 flock *);
  虚函数 整数 dup (fhandler_base *child, 整数 flags);
  虚函数 整数 fpathconf (整数);

  /* Get a handle to the named pipe file system directory.  Used by
     fhandler_pipe, fhandler_fifo, and fhandler_socket_unix. */
  静态 NTSTATUS npfs_handle (HANDLE &);

  虚函数 HANDLE mmap (caddr_t *addr, size_t len, 整数 prot,
		       整数 flags, off_t off);
  虚函数 整数 munmap (HANDLE h, caddr_t addr, size_t len);
  虚函数 整数 msync (HANDLE h, caddr_t addr, size_t len, 整数 flags);
  虚函数 布尔类型 fixup_mmap_after_fork (HANDLE h, 整数 prot, 整数 flags,
				      off_t offset, SIZE_T size,
				      空 *address);

  空 *运算符 新建 (size_t, 空 *p) 属性 ((nothrow)) {返回 p;}

  虚函数 整数 init (HANDLE, DWORD, mode_t, int64_t = 0);

  虚函数 整数 tcflush (整数);
  虚函数 整数 tcsendbreak (整数);
  虚函数 整数 tcdrain ();
  虚函数 整数 tcflow (整数);
  虚函数 整数 tcsetattr (整数 a, 常量 结构体 termios *t);
  虚函数 整数 tcgetattr (结构体 termios *t);
  虚函数 整数 tcsetpgrp (常量 pid_t pid);
  虚函数 整数 tcgetpgrp ();
  虚函数 pid_t tcgetsid ();
  虚函数 布尔类型 is_tty () 常量 { 返回 假; }
  虚函数 布尔类型 ispipe () 常量 { 返回 假; }
  虚函数 pid_t get_popen_pid () 常量 {返回 0;}
  虚函数 布尔类型 isfifo () 常量 { 返回 假; }
  虚函数 整数 ptsname_r (字符 *, size_t);
  虚函数 类 fhandler_socket *is_socket () { 返回 NULL; }
  虚函数 类 fhandler_socket_wsock *is_wsock_socket () { 返回 NULL; }
  虚函数 类 fhandler_console *is_console () { 返回 0; }
  虚函数 类 fhandler_signalfd *is_signalfd () { 返回 NULL; }
  虚函数 类 fhandler_timerfd *is_timerfd () { 返回 NULL; }
  虚函数 类 fhandler_mqueue *is_mqueue () { 返回 NULL; }
  虚函数 整数 is_windows () {返回 0; }

  虚函数 空 raw_read (空 *ptr, size_t& ulen);
  虚函数 ssize_t raw_write (常量 空 *ptr, size_t ulen);

  /* Virtual accessor functions to hide the fact
     that some fd's have two handles. */
  虚函数 HANDLE& get_handle () { 返回 io_handle; }
  虚函数 HANDLE& get_handle_nat () { 返回 io_handle; }
  虚函数 HANDLE& get_output_handle () { 返回 io_handle; }
  虚函数 HANDLE& get_output_handle_nat () { 返回 io_handle; }
  虚函数 HANDLE get_stat_handle () { 返回 pc.handle () ?: io_handle; }
  虚函数 HANDLE get_echo_handle () 常量 { 返回 NULL; }
  虚函数 布尔类型 hit_eof () {返回 假;}
  虚函数 select_record *select_read (select_stuff *);
  虚函数 select_record *select_write (select_stuff *);
  虚函数 select_record *select_except (select_stuff *);
  虚函数 常量 字符 *get_native_name ()
  {
    返回 dev ().native ();
  }
  虚函数 bg_check_types bg_check (整数, 布尔类型 = 假) {返回 bg_ok;}
  虚函数 空 clear_readahead ()
  {
    raixput () = raixget () = ralen () = rabuflen () = 0;
    rabuf () = NULL;
  }
  空 运算符 删除 (空 *p) {cfree (p);}
  虚函数 空 set_eof () {}
  虚函数 整数 mkdir (mode_t mode);
  虚函数 整数 rmdir ();
  虚函数 DIR *opendir (整数 fd);
  虚函数 整数 readdir (DIR *, dirent *);
  虚函数 长整型 telldir (DIR *);
  虚函数 空 seekdir (DIR *, 长整型);
  虚函数 空 rewinddir (DIR *);
  虚函数 整数 closedir (DIR *);
  布尔类型 is_fs_special () {返回 pc.is_fs_special ();}
  布尔类型 issymlink () {返回 pc.issymlink ();}
  布尔类型 device_access_denied (整数);
  整数 fhaccess (整数 flags, 布尔类型);

  fhandler_base (空 *) {}

 保护:
  空 _copy_from_reset_helper ()
  {
    ra.rabuf = NULL;
    ra.ralen = 0;
    ra.raixget = 0;
    ra.raixput = 0;
    ra.rabuflen = 0;
    _refcnt = 0;
  }

 公开:
  虚函数 空 copy_from (fhandler_base *x)
  {
    pc.free_strings ();
    *这个 = *重新解释转换<fhandler_base *> (x);
    _copy_from_reset_helper ();
  }

  虚函数 fhandler_base *clone (cygheap_types malloc_type = HEAP_FHANDLER)
  {
    空 *ptr = (空 *) ccalloc (malloc_type, 1, 大小 (fhandler_base));
    fhandler_base *fh = 新建 (ptr) fhandler_base (ptr);
    fh->copy_from (这个);
    返回 fh;
  }

  HANDLE get_select_sem () { 返回 select_sem; }

  DIR *getdents_dir () 常量 { 返回 _getdents_dir; }
  DIR *getdents_dir (DIR *_nd) { 返回 _getdents_dir = _nd; }
  空 clear_getdents ()
  {
    如果 (getdents_dir ())
      {
	fdclosedir (getdents_dir ());
	getdents_dir (NULL);
      }
  }
};

结构体 wsa_event
{
  LONG serial_number;
  长整型 events;
  整数  connect_errorcode;
  pid_t owner;
};

类 fhandler_socket: 公开 fhandler_base
{
 私有:
   /* permission fake following Linux rules */
   uid_t uid;
   uid_t gid;
   mode_t mode;

 保护:
  整数 addr_family;
  整数 type;
  内联 整数 get_socket_flags ()
  {
    整数 ret = 0;
    如果 (is_nonblocking ())
      ret |= SOCK_NONBLOCK;
    如果 (close_on_exec ())
      ret |= SOCK_CLOEXEC;
    返回 ret;
  }

 保护:
  整数	    _rmem;
  整数	    _wmem;
 公开:
  整数 &rmem () { 返回 _rmem; }
  整数 &wmem () { 返回 _wmem; }
  空 rmem (整数 nrmem) { _rmem = nrmem; }
  空 wmem (整数 nwmem) { _wmem = nwmem; }

 保护:
  DWORD _rcvtimeo; /* msecs */
  DWORD _sndtimeo; /* msecs */
 公开:
  DWORD &rcvtimeo () { 返回 _rcvtimeo; }
  DWORD &sndtimeo () { 返回 _sndtimeo; }

 公开:
  fhandler_socket ();
  ~fhandler_socket ();
  fhandler_socket *is_socket () { 返回 这个; }

  字符 *get_proc_fd_name (字符 *buf);

  虚函数 整数 socket (整数 af, 整数 type, 整数 protocol, 整数 flags) = 0;
  虚函数 整数 socketpair (整数 af, 整数 type, 整数 protocol, 整数 flags,
			  fhandler_socket *fh_out) = 0;
  虚函数 整数 bind (常量 结构体 sockaddr *name, 整数 namelen) = 0;
  虚函数 整数 listen (整数 backlog) = 0;
  虚函数 整数 accept4 (结构体 sockaddr *peer, 整数 *len, 整数 flags) = 0;
  虚函数 整数 connect (常量 结构体 sockaddr *name, 整数 namelen) = 0;
  虚函数 整数 getsockname (结构体 sockaddr *name, 整数 *namelen) = 0;
  虚函数 整数 getpeername (结构体 sockaddr *name, 整数 *namelen) = 0;
  虚函数 整数 shutdown (整数 how) = 0;
  虚函数 整数 close (整数 flag = -1) = 0;
  虚函数 整数 getpeereid (pid_t *pid, uid_t *euid, gid_t *egid);
  虚函数 ssize_t recvfrom (空 *ptr, size_t len, 整数 flags,
			    结构体 sockaddr *from, 整数 *fromlen) = 0;
  虚函数 ssize_t recvmsg (结构体 msghdr *msg, 整数 flags) = 0;
  虚函数 空 read (空 *ptr, size_t& len) = 0;
  虚函数 ssize_t readv (常量 结构体 iovec *, 整数 iovcnt,
				   ssize_t tot = -1) = 0;

  虚函数 ssize_t sendto (常量 空 *ptr, size_t len, 整数 flags,
	      常量 结构体 sockaddr *to, 整数 tolen) = 0;
  虚函数 ssize_t sendmsg (常量 结构体 msghdr *msg, 整数 flags) = 0;
  虚函数 ssize_t write (常量 空 *ptr, size_t len) = 0;
  虚函数 ssize_t writev (常量 结构体 iovec *, 整数 iovcnt, ssize_t tot = -1) = 0;
  虚函数 整数 setsockopt (整数 level, 整数 optname, 常量 空 *optval,
			  __socklen_t optlen) = 0;
  虚函数 整数 getsockopt (整数 level, 整数 optname, 常量 空 *optval,
			  __socklen_t *optlen) = 0;

  虚函数 整数 ioctl (无符号 整数 cmd, 空 *);
  虚函数 整数 fcntl (整数 cmd, intptr_t);

  整数 open (整数 flags, mode_t mode = 0);
  整数 fstat (结构体 stat *buf);
  整数 fstatvfs (结构体 statvfs *buf);
  整数 fchmod (mode_t newmode);
  整数 fchown (uid_t newuid, gid_t newgid);
  整数 facl (整数, 整数, 结构体 acl *);
  整数 link (常量 字符 *);
  off_t lseek (off_t, 整数)
  {
    set_errno (ESPIPE);
    返回 -1;
  }

  空 set_addr_family (整数 af) {addr_family = af;}
  整数 get_addr_family () {返回 addr_family;}
  虚函数 空 set_socket_type (整数 st) { type = st;}
  虚函数 整数 get_socket_type () 常量 {返回 type;}

  /* select.cc */
  虚函数 select_record *select_read (select_stuff *) = 0;
  虚函数 select_record *select_write (select_stuff *) = 0;
  虚函数 select_record *select_except (select_stuff *) = 0;
};

/* Encapsulate wsock-based socket classes fhandler_socket_inet and
   fhandler_socket_local during development of fhandler_socket_unix.
   TODO: Perhaps we should keep it that way, under the assumption that
   the Windows 10 AF_UNIX class will eventually get useful at one point. */
类 fhandler_socket_wsock: 公开 fhandler_socket
{
 保护:
  虚函数 整数 af_local_connect () = 0;

 保护:
  wsa_event *wsock_events;
  HANDLE wsock_mtx;
  HANDLE wsock_evt;
  布尔类型 init_events ();
  整数 wait_for_events (常量 长整型 event_mask, 常量 DWORD flags);
  空 release_events ();
 公开:
  常量 HANDLE wsock_event () 常量 { 返回 wsock_evt; }
  整数 evaluate_events (常量 长整型 event_mask, 长整型 &events, 常量 布尔类型 erase);
  常量 LONG serial_number () 常量 { 返回 wsock_events->serial_number; }

 保护:
  结构体 status_flags
  {
    无符号 async_io		   : 1; /* async I/O */
    无符号 saw_shutdown_read     : 1; /* Socket saw a SHUT_RD */
    无符号 saw_shutdown_write    : 1; /* Socket saw a SHUT_WR */
    无符号 saw_reuseaddr	   : 1; /* Socket saw SO_REUSEADDR call */
    无符号 connect_state	   : 3;
   公开:
    status_flags () :
      async_io (0), saw_shutdown_read (0), saw_shutdown_write (0),
      saw_reuseaddr (0), connect_state (unconnected)
      {}
  } status;
 公开:
  IMPLEMENT_STATUS_FLAG (布尔类型, async_io)
  IMPLEMENT_STATUS_FLAG (布尔类型, saw_shutdown_read)
  IMPLEMENT_STATUS_FLAG (布尔类型, saw_shutdown_write)
  IMPLEMENT_STATUS_FLAG (布尔类型, saw_reuseaddr)
  IMPLEMENT_STATUS_FLAG (conn_state, connect_state)

 保护:
  结构体 _WSAPROTOCOL_INFOW *prot_info_ptr;
 公开:
  布尔类型 need_fixup_before () 常量 {返回 prot_info_ptr != NULL;}
  空 set_close_on_exec (布尔类型 val);
  空 init_fixup_before ();
  整数 fixup_before_fork_exec (DWORD);
  空 fixup_after_fork (HANDLE);
  空 fixup_after_exec ();
  整数 dup (fhandler_base *child, 整数);

#ifdef __INSIDE_CYGWIN_NET__
 保护:
  整数 set_socket_handle (SOCKET sock, 整数 af, 整数 type, 整数 flags);
 公开:
  /* Originally get_socket returned an int, which is not a good idea
     to cast a handle to on 64 bit.  The right type here is very certainly
     SOCKET instead.  On the other hand, we don't want to have to include
     winsock.h just to build fhandler.h.  Therefore we define get_socket
     now only when building network related code. */
  SOCKET get_socket () { 返回 (SOCKET) get_handle(); }
#endif

 保护:
  虚函数 ssize_t recv_internal (结构体 _WSAMSG *wsamsg, 布尔类型 use_recvmsg) = 0;
  ssize_t send_internal (结构体 _WSAMSG *wsamsg, 整数 flags);

 公开:
  fhandler_socket_wsock ();
  ~fhandler_socket_wsock ();

  fhandler_socket_wsock *is_wsock_socket () { 返回 这个; }

  ssize_t recvfrom (空 *ptr, size_t len, 整数 flags,
		    结构体 sockaddr *from, 整数 *fromlen);
  ssize_t recvmsg (结构体 msghdr *msg, 整数 flags);
  空 read (空 *ptr, size_t& len);
  ssize_t readv (常量 结构体 iovec *, 整数 iovcnt, ssize_t tot = -1);
  ssize_t write (常量 空 *ptr, size_t len);
  ssize_t writev (常量 结构体 iovec *, 整数 iovcnt, ssize_t tot = -1);
  整数 shutdown (整数 how);
  整数 close (整数 flag = -1);

  整数 ioctl (无符号 整数 cmd, 空 *);
  整数 fcntl (整数 cmd, intptr_t);

  /* select.cc */
  select_record *select_read (select_stuff *);
  select_record *select_write (select_stuff *);
  select_record *select_except (select_stuff *);
};

类 fhandler_socket_inet: 公开 fhandler_socket_wsock
{
 私有:
  布尔类型 oobinline;	/* True if option SO_OOBINLINE is set */
  布尔类型 tcp_quickack;	/* True if quickack is enabled */
  布尔类型 tcp_fastopen;	/* True if TCP_FASTOPEN is set on older systems */
  整数  tcp_keepidle;	/* TCP_KEEPIDLE value in secs on older systems */
  整数  tcp_keepcnt;	/* TCP_KEEPCNT value on older systems */
  整数  tcp_keepintvl;	/* TCP_KEEPINTVL value in secs on older systems */

  整数 set_keepalive (整数 keepidle, 整数 keepcnt, 整数 keepintvl);
 保护:
  整数 af_local_connect () { 返回 0; }

 保护:
  ssize_t recv_internal (结构体 _WSAMSG *wsamsg, 布尔类型 use_recvmsg);

 公开:
  fhandler_socket_inet ();
  ~fhandler_socket_inet ();

  整数 socket (整数 af, 整数 type, 整数 protocol, 整数 flags);
  整数 socketpair (整数 af, 整数 type, 整数 protocol, 整数 flags,
		  fhandler_socket *fh_out);
  整数 bind (常量 结构体 sockaddr *name, 整数 namelen);
  整数 listen (整数 backlog);
  整数 accept4 (结构体 sockaddr *peer, 整数 *len, 整数 flags);
  整数 connect (常量 结构体 sockaddr *name, 整数 namelen);
  整数 getsockname (结构体 sockaddr *name, 整数 *namelen);
  整数 getpeername (结构体 sockaddr *name, 整数 *namelen);
  ssize_t sendto (常量 空 *ptr, size_t len, 整数 flags,
	      常量 结构体 sockaddr *to, 整数 tolen);
  ssize_t sendmsg (常量 结构体 msghdr *msg, 整数 flags);
  整数 setsockopt (整数 level, 整数 optname, 常量 空 *optval,
		  __socklen_t optlen);
  整数 getsockopt (整数 level, 整数 optname, 常量 空 *optval,
		  __socklen_t *optlen);

  /* from here on: CLONING */
  fhandler_socket_inet (空 *) {}

  空 copy_from (fhandler_base *x)
  {
    pc.free_strings ();
    *这个 = *重新解释转换<fhandler_socket_inet *> (x);
    _copy_from_reset_helper ();
  }

  fhandler_socket_inet *clone (cygheap_types malloc_type = HEAP_FHANDLER)
  {
    空 *ptr = (空 *) ccalloc (malloc_type, 1, 大小 (fhandler_socket_inet));
    fhandler_socket_inet *fh = 新建 (ptr) fhandler_socket_inet (ptr);
    fh->copy_from (这个);
    返回 fh;
  }
};

类 fhandler_socket_local: 公开 fhandler_socket_wsock
{
 保护:
  字符 *sun_path;
  字符 *peer_sun_path;
  空 set_sun_path (常量 字符 *path);
  字符 *get_sun_path () {返回 sun_path;}
  空 set_peer_sun_path (常量 字符 *path);
  字符 *get_peer_sun_path () {返回 peer_sun_path;}

 保护:
  整数 connect_secret[4];
  pid_t sec_pid;
  uid_t sec_uid;
  gid_t sec_gid;
  pid_t sec_peer_pid;
  uid_t sec_peer_uid;
  gid_t sec_peer_gid;
  空 af_local_set_secret (字符 *);
  空 af_local_setblocking (布尔类型 &, 布尔类型 &);
  空 af_local_unsetblocking (布尔类型, 布尔类型);
  空 af_local_set_cred ();
  空 af_local_copy (fhandler_socket_local *);
  布尔类型 af_local_recv_secret ();
  布尔类型 af_local_send_secret ();
  布尔类型 af_local_recv_cred ();
  布尔类型 af_local_send_cred ();
  整数 af_local_accept ();
  整数 af_local_connect ();
  整数 af_local_set_no_getpeereid ();
  空 af_local_set_sockpair_cred ();

 保护:
  ssize_t recv_internal (结构体 _WSAMSG *wsamsg, 布尔类型 use_recvmsg);

 保护:
  结构体 status_flags
  {
    无符号 no_getpeereid	   : 1;
   公开:
    status_flags () : no_getpeereid (0) {}
  } status;
 公开:
  IMPLEMENT_STATUS_FLAG (布尔类型, no_getpeereid)

 公开:
  fhandler_socket_local ();
  ~fhandler_socket_local ();

  整数 dup (fhandler_base *child, 整数);

  整数 socket (整数 af, 整数 type, 整数 protocol, 整数 flags);
  整数 socketpair (整数 af, 整数 type, 整数 protocol, 整数 flags,
		  fhandler_socket *fh_out);
  整数 bind (常量 结构体 sockaddr *name, 整数 namelen);
  整数 listen (整数 backlog);
  整数 accept4 (结构体 sockaddr *peer, 整数 *len, 整数 flags);
  整数 connect (常量 结构体 sockaddr *name, 整数 namelen);
  整数 getsockname (结构体 sockaddr *name, 整数 *namelen);
  整数 getpeername (结构体 sockaddr *name, 整数 *namelen);
  整数 getpeereid (pid_t *pid, uid_t *euid, gid_t *egid);
  ssize_t sendto (常量 空 *ptr, size_t len, 整数 flags,
	      常量 结构体 sockaddr *to, 整数 tolen);
  ssize_t sendmsg (常量 结构体 msghdr *msg, 整数 flags);
  整数 setsockopt (整数 level, 整数 optname, 常量 空 *optval,
		  __socklen_t optlen);
  整数 getsockopt (整数 level, 整数 optname, 常量 空 *optval,
		  __socklen_t *optlen);

  整数 open (整数 flags, mode_t mode = 0);
  整数 close (整数 flag = -1);
  整数 fcntl (整数 cmd, intptr_t);
  整数 fstat (结构体 stat *buf);
  整数 fstatvfs (结构体 statvfs *buf);
  整数 fchmod (mode_t newmode);
  整数 fchown (uid_t newuid, gid_t newgid);
  整数 facl (整数, 整数, 结构体 acl *);
  结构体 __acl_t *acl_get (uint32_t);
  整数 acl_set (结构体 __acl_t *, uint32_t);
  整数 link (常量 字符 *);

  /* from here on: CLONING */
  fhandler_socket_local (空 *) {}

  空 copy_from (fhandler_base *x)
  {
    pc.free_strings ();
    *这个 = *重新解释转换<fhandler_socket_local *> (x);
    _copy_from_reset_helper ();
  }

  fhandler_socket_local *clone (cygheap_types malloc_type = HEAP_FHANDLER)
  {
    空 *ptr = (空 *) ccalloc (malloc_type, 1, 大小 (fhandler_socket_local));
    fhandler_socket_local *fh = 新建 (ptr) fhandler_socket_local (ptr);
    fh->copy_from (这个);
    返回 fh;
  }
};

/* Sharable spinlock with low CPU profile.  These locks are NOT recursive! */
类 af_unix_spinlock_t
{
  LONG  locked;          /* 0 or 1 */

公开:
  af_unix_spinlock_t () : locked (0) {}
  空 lock ()
  {
    LONG ret = InterlockedExchange (&locked, 1);
    如果 (ret)
      {
	/* This loop counts the ms Sleep up from 0 to 45 in loop, 15ms steps,
	   with 256 iterations each, . */
        循环 (uint16_t i = 0; ret; i += 64)
          {
            Sleep (15 * (i >> 14));
            ret = InterlockedExchange (&locked, 1);
          }
      }
  }
  空 unlock ()
  {
    InterlockedExchange (&locked, 0);
  }
};

/* Internal representation of shutdown states */
枚举 shut_state {
  _SHUT_NONE	= 0,
  _SHUT_RECV	= 1,
  _SHUT_SEND	= 2,
  _SHUT_MASK	= 3
};

类 sun_name_t
{
 公开:
  __socklen_t un_len;
  联合体
    {
      结构体 sockaddr_un un;
      /* Allows 108 bytes sun_path plus trailing NUL */
      字符 _nul[大小 (结构体 sockaddr_un) + 1];
    };
  sun_name_t () { set (NULL, 0); }
  sun_name_t (常量 结构体 sockaddr *name, __socklen_t namelen)
    { set ((常量 结构体 sockaddr_un *) name, namelen); }
  空 set (常量 结构体 sockaddr_un *name, __socklen_t namelen);
};

/* For each AF_UNIX socket, we need to maintain socket-wide data,
   regardless of the number of descriptors.  The shmem region gets created
   in socket, socketpair or accept4 and reopened by dup, fork or exec. */
类 af_unix_shmem_t
{
  /* Don't use SRWLOCKs here.  They are not sharable.  If you must lock
     multiple locks at the same time, always lock in the order bind ->
     conn -> state -> io and unlock io -> state -> conn -> bind to avoid
     deadlocks. */
  af_unix_spinlock_t _bind_lock;
  af_unix_spinlock_t _conn_lock;
  af_unix_spinlock_t _state_lock;
  af_unix_spinlock_t _io_lock;
  LONG _connection_state;	/* conn_state */
  LONG _binding_state;		/* bind_state */
  LONG _shutdown;		/* shut_state */
  LONG _so_error;		/* SO_ERROR */
  LONG _so_passcred;		/* SO_PASSCRED */
  LONG _reuseaddr;		/* dummy */
  整数  _type;			/* socket type */
  sun_name_t _sun_path;
  sun_name_t _peer_sun_path;
  结构体 ucred _sock_cred;	/* filled at listen time */
  结构体 ucred _peer_cred;	/* filled at connect time */

 公开:
  空 bind_lock () { _bind_lock.lock (); }
  空 bind_unlock () { _bind_lock.unlock (); }
  空 conn_lock () { _conn_lock.lock (); }
  空 conn_unlock () { _conn_lock.unlock (); }
  空 state_lock () { _state_lock.lock (); }
  空 state_unlock () { _state_lock.unlock (); }
  空 io_lock () { _io_lock.lock (); }
  空 io_unlock () { _io_lock.unlock (); }

  conn_state connect_state (conn_state val)
    { 返回 (conn_state) InterlockedExchange (&_connection_state, val); }
  conn_state connect_state () 常量 { 返回 (conn_state) _connection_state; }

  bind_state binding_state (bind_state val)
    { 返回 (bind_state) InterlockedExchange (&_binding_state, val); }
  bind_state binding_state () 常量 { 返回 (bind_state) _binding_state; }

  整数 shutdown (整数 shut)
    { 返回 (整数) InterlockedExchange (&_shutdown, shut); }
  整数 shutdown () 常量 { 返回 (整数) _shutdown; }

  整数 so_error (整数 err) { 返回 (整数) InterlockedExchange (&_so_error, err); }
  整数 so_error () 常量 { 返回 _so_error; }

  布尔类型 so_passcred (布尔类型 pc)
    { 返回 (布尔类型) InterlockedExchange (&_so_passcred, pc); }
  布尔类型 so_passcred () 常量 { 返回 _so_passcred; }

  整数 reuseaddr (整数 val)
    { 返回 (整数) InterlockedExchange (&_reuseaddr, val); }
  整数 reuseaddr () 常量 { 返回 _reuseaddr; }

  空 set_socket_type (整数 val) { _type = val; }
  整数 get_socket_type () 常量 { 返回 _type; }

  空 sun_path (结构体 sockaddr_un *un, __socklen_t unlen)
    { _sun_path.set (un, unlen); }
  空 peer_sun_path (结构体 sockaddr_un *un, __socklen_t unlen)
    { _peer_sun_path.set (un, unlen); }
  sun_name_t *sun_path () {返回 &_sun_path;}
  sun_name_t *peer_sun_path () {返回 &_peer_sun_path;}

  空 sock_cred (结构体 ucred *uc) { _sock_cred = *uc; }
  结构体 ucred *sock_cred () { 返回 &_sock_cred; }
  空 peer_cred (结构体 ucred *uc) { _peer_cred = *uc; }
  结构体 ucred *peer_cred () { 返回 &_peer_cred; }
};

#ifdef __WITH_AF_UNIX

类 fhandler_socket_unix : 公开 fhandler_socket
{
 保护:
  HANDLE shmem_handle;		/* Shared memory region used to share
				   socket-wide state. */
  af_unix_shmem_t *shmem;
  HANDLE backing_file_handle;	/* Either NT symlink or INVALID_HANDLE_VALUE,
				   if the socket is backed by a file in the
				   file system (actually a reparse point) */
  HANDLE connect_wait_thr;
  HANDLE cwt_termination_evt;
  PVOID cwt_param;

  空 bind_lock () { shmem->bind_lock (); }
  空 bind_unlock () { shmem->bind_unlock (); }
  空 conn_lock () { shmem->conn_lock (); }
  空 conn_unlock () { shmem->conn_unlock (); }
  空 state_lock () { shmem->state_lock (); }
  空 state_unlock () { shmem->state_unlock (); }
  空 io_lock () { shmem->io_lock (); }
  空 io_unlock () { shmem->io_unlock (); }
  conn_state connect_state (conn_state val)
    { 返回 shmem->connect_state (val); }
  conn_state connect_state () 常量 { 返回 shmem->connect_state (); }
  bind_state binding_state (bind_state val)
    { 返回 shmem->binding_state (val); }
  bind_state binding_state () 常量 { 返回 shmem->binding_state (); }
  整数 saw_shutdown (整数 shut) { 返回 shmem->shutdown (shut); }
  整数 saw_shutdown () 常量 { 返回 shmem->shutdown (); }
  整数 so_error (整数 err) { 返回 shmem->so_error (err); }
  整数 so_error () 常量 { 返回 shmem->so_error (); }
  布尔类型 so_passcred (布尔类型 pc) { 返回 shmem->so_passcred (pc); }
  布尔类型 so_passcred () 常量 { 返回 shmem->so_passcred (); }
  整数 reuseaddr (整数 err) { 返回 shmem->reuseaddr (err); }
  整数 reuseaddr () 常量 { 返回 shmem->reuseaddr (); }
  空 set_socket_type (整数 val) { shmem->set_socket_type (val); }
  整数 get_socket_type () 常量 { 返回 shmem->get_socket_type (); }

  整数 create_shmem ();
  整数 reopen_shmem ();
  空 gen_pipe_name ();
  静态 HANDLE create_abstract_link (常量 sun_name_t *sun,
				      PUNICODE_STRING pipe_name);
  静态 HANDLE create_reparse_point (常量 sun_name_t *sun,
				      PUNICODE_STRING pipe_name);
  HANDLE create_file (常量 sun_name_t *sun);
  静态 整数 open_abstract_link (sun_name_t *sun, PUNICODE_STRING pipe_name);
  静态 整数 open_reparse_point (sun_name_t *sun, PUNICODE_STRING pipe_name);
  静态 整数 open_file (sun_name_t *sun, 整数 &type, PUNICODE_STRING pipe_name);
  HANDLE autobind (sun_name_t *sun);
  宽字符 get_type_char ();
  空 set_pipe_non_blocking (布尔类型 nonblocking);
  整数 send_sock_info (布尔类型 from_bind);
  整数 grab_admin_pkg ();
  整数 recv_peer_info ();
  HANDLE create_pipe (布尔类型 single_instance);
  HANDLE create_pipe_instance ();
  NTSTATUS open_pipe (PUNICODE_STRING pipe_name, 布尔类型 xchg_sock_info);
  整数 wait_pipe (PUNICODE_STRING pipe_name);
  整数 connect_pipe (PUNICODE_STRING pipe_name);
  整数 listen_pipe ();
  ULONG peek_pipe (PFILE_PIPE_PEEK_BUFFER pbuf, ULONG psize, HANDLE evt);
  整数 disconnect_pipe (HANDLE ph);
  /* The NULL pointer check is required for FS methods like fstat.  When
     called via stat or lstat, there's no shared memory, just a path in pc. */
  sun_name_t *sun_path () {返回 shmem ? shmem->sun_path () : NULL;}
  sun_name_t *peer_sun_path () {返回 shmem->peer_sun_path ();}
  空 sun_path (结构体 sockaddr_un *un, __socklen_t unlen)
    { shmem->sun_path (un, unlen); }
  空 sun_path (sun_name_t *snt)
    { snt ? sun_path (&snt->un, snt->un_len) : sun_path (NULL, 0); }
  空 peer_sun_path (结构体 sockaddr_un *un, __socklen_t unlen)
    { shmem->peer_sun_path (un, unlen); }
  空 peer_sun_path (sun_name_t *snt)
    { snt ? peer_sun_path (&snt->un, snt->un_len)
	  : peer_sun_path (NULL, 0); }
  空 init_cred ();
  空 set_cred ();
  空 sock_cred (结构体 ucred *uc) { shmem->sock_cred (uc); }
  结构体 ucred *sock_cred () { 返回 shmem->sock_cred (); }
  空 peer_cred (结构体 ucred *uc) { shmem->peer_cred (uc); }
  结构体 ucred *peer_cred () { 返回 shmem->peer_cred (); }
  空 fixup_after_fork (HANDLE parent);
  空 fixup_after_exec ();
  空 set_close_on_exec (布尔类型 val);
  空 fixup_helper ();

 公开:
  fhandler_socket_unix ();
  ~fhandler_socket_unix ();

  整数 dup (fhandler_base *child, 整数);

  DWORD wait_pipe_thread (PUNICODE_STRING pipe_name);

  整数 socket (整数 af, 整数 type, 整数 protocol, 整数 flags);
  整数 socketpair (整数 af, 整数 type, 整数 protocol, 整数 flags,
		  fhandler_socket *fh_out);
  整数 bind (常量 结构体 sockaddr *name, 整数 namelen);
  整数 listen (整数 backlog);
  整数 accept4 (结构体 sockaddr *peer, 整数 *len, 整数 flags);
  整数 connect (常量 结构体 sockaddr *name, 整数 namelen);
  整数 getsockname (结构体 sockaddr *name, 整数 *namelen);
  整数 getpeername (结构体 sockaddr *name, 整数 *namelen);
  整数 shutdown (整数 how);
  整数 open (整数 flags, mode_t mode = 0);
  整数 close (整数 flag = -1);
  整数 getpeereid (pid_t *pid, uid_t *euid, gid_t *egid);
  ssize_t recvmsg (结构体 msghdr *msg, 整数 flags);
  ssize_t recvfrom (空 *ptr, size_t len, 整数 flags,
		    结构体 sockaddr *from, 整数 *fromlen);
  空 read (空 *ptr, size_t& len);
  ssize_t readv (常量 结构体 iovec *常量 iov, 整数 iovcnt,
			   ssize_t tot = -1);

  ssize_t sendmsg (常量 结构体 msghdr *msg, 整数 flags);
  ssize_t sendto (常量 空 *ptr, size_t len, 整数 flags,
		  常量 结构体 sockaddr *to, 整数 tolen);
  ssize_t write (常量 空 *ptr, size_t len);
  ssize_t writev (常量 结构体 iovec *常量 iov, 整数 iovcnt,
			    ssize_t tot = -1);
  整数 setsockopt (整数 level, 整数 optname, 常量 空 *optval,
		  __socklen_t optlen);
  整数 getsockopt (整数 level, 整数 optname, 常量 空 *optval,
		  __socklen_t *optlen);

  虚函数 整数 ioctl (无符号 整数 cmd, 空 *);
  虚函数 整数 fcntl (整数 cmd, intptr_t);

  整数 fstat (结构体 stat *buf);
  整数 fstatvfs (结构体 statvfs *buf);
  整数 fchmod (mode_t newmode);
  整数 fchown (uid_t newuid, gid_t newgid);
  整数 facl (整数, 整数, 结构体 acl *);
  结构体 __acl_t *acl_get (uint32_t);
  整数 acl_set (结构体 __acl_t *, uint32_t);
  整数 link (常量 字符 *);

  /* select.cc */
  select_record *select_read (select_stuff *);
  select_record *select_write (select_stuff *);
  select_record *select_except (select_stuff *);

  /* from here on: CLONING */
  fhandler_socket_unix (空 *) {}

  空 copy_from (fhandler_base *x)
  {
    pc.free_strings ();
    *这个 = *重新解释转换<fhandler_socket_unix *> (x);
    _copy_from_reset_helper ();
  }

  fhandler_socket_unix *clone (cygheap_types malloc_type = HEAP_FHANDLER)
  {
    空 *ptr = (空 *) ccalloc (malloc_type, 1, 大小 (fhandler_socket_unix));
    fhandler_socket_unix *fh = 新建 (ptr) fhandler_socket_unix (ptr);
    fh->copy_from (这个);
    返回 fh;
  }
};

#endif /* __WITH_AF_UNIX */

/* A parent of fhandler_pipe and fhandler_fifo. */
类 fhandler_pipe_fifo: 公开 fhandler_base
{
  结构体 status_flags
  {
    无符号 isclosed		: 1; /* Set when pipe/FIFO fhandler is closed. */
   公开:
    status_flags () : isclosed (0) {}
  } status;

 保护:
  size_t pipe_buf_size;
  HANDLE pipe_mtx; /* Used only in the pipe case */
  布尔类型 real_non_blocking_mode; /* Used only in the pipe case */
  虚函数 空 release_select_sem (常量 字符 *) {};

  IMPLEMENT_STATUS_FLAG (布尔类型, isclosed)

 公开:
  fhandler_pipe_fifo ();

  虚函数 布尔类型 reader_closed () { 返回 假; };
  ssize_t raw_write (常量 空 *ptr, size_t len);

  友元 ssize_t pipe_data_available (整数, fhandler_base *, HANDLE, 整数);
};

类 fhandler_pipe: 公开 fhandler_pipe_fifo
{
私有:
  pid_t popen_pid;
  空 release_select_sem (常量 字符 *);
公开:
  fhandler_pipe ();

  布尔类型 ispipe() 常量 { 返回 真; }
  空 set_pipe_buf_size ();

  空 set_popen_pid (pid_t pid) {popen_pid = pid;}
  pid_t get_popen_pid () 常量 {返回 popen_pid;}
  off_t lseek (off_t offset, 整数 whence);
  select_record *select_read (select_stuff *);
  select_record *select_write (select_stuff *);
  select_record *select_except (select_stuff *);
  字符 *get_proc_fd_name (字符 *buf);
  整数 open (整数 flags, mode_t mode = 0);
  布尔类型 open_setup (整数 flags);
  空 fixup_after_fork (HANDLE);
  整数 dup (fhandler_base *child, 整数);
  空 set_close_on_exec (布尔类型 val);
  整数 close (整数 flag = -1);
  空 raw_read (空 *ptr, size_t& len);
  整数 ioctl (无符号 整数 cmd, 空 *);
  整数 fstat (结构体 stat *buf);
  整数 fstatvfs (结构体 statvfs *buf);
  整数 fadvise (off_t, off_t, 整数);
  整数 fallocate (整数, off_t, off_t);
  整数 init (HANDLE, DWORD, mode_t, int64_t = 0);
  静态 整数 create (fhandler_pipe *[2], 无符号, 整数);
  静态 DWORD create (LPSECURITY_ATTRIBUTES, HANDLE *, HANDLE *, DWORD,
		       常量 字符 *, DWORD, int64_t *unique_id = NULL);
  fhandler_pipe (空 *) {}

  空 copy_from (fhandler_base *x)
  {
    pc.free_strings ();
    *这个 = *重新解释转换<fhandler_pipe *> (x);
    _copy_from_reset_helper ();
  }

  fhandler_pipe *clone (cygheap_types malloc_type = HEAP_FHANDLER)
  {
    空 *ptr = (空 *) ccalloc (malloc_type, 1, 大小 (fhandler_pipe));
    fhandler_pipe *fh = 新建 (ptr) fhandler_pipe (ptr);
    fh->copy_from (这个);
    返回 fh;
  }
  NTSTATUS set_pipe_non_blocking (布尔类型 nonblocking);
};

#define CYGWIN_FIFO_PIPE_NAME_LEN     47

枚举 fifo_client_connect_state
{
  fc_unknown,
  fc_error,
  fc_disconnected,
  fc_closing,
  fc_listening,
  fc_connected,
  fc_input_avail,
};

结构体 fifo_client_handler
{
  HANDLE h;
  fifo_client_connect_state _state;
  布尔类型 last_read;  /* true if our last successful read was from this client. */
  fifo_client_handler () : h (NULL), _state (fc_unknown), last_read (假) {}
  空 close (整数 flag = -1) { NtClose (h); }
  fifo_client_connect_state get_state () 常量 { 返回 _state; }
  空 set_state (fifo_client_connect_state s) { _state = s; }
  /* Query O/S.  Return previous state. */
  fifo_client_connect_state query_and_set_state ();
};

类 fhandler_fifo;

结构体 fifo_reader_id_t
{
  DWORD winpid;
  fhandler_fifo *fh;

  运算符 布尔类型 () 常量 { 返回 winpid != 0 || fh != NULL; }

  友元 布尔类型 运算符 == (常量 fifo_reader_id_t &l, 常量 fifo_reader_id_t &r)
  {
    返回 l.winpid == r.winpid && l.fh == r.fh;
  }

  友元 布尔类型 运算符 != (常量 fifo_reader_id_t &l, 常量 fifo_reader_id_t &r)
  {
    返回 l.winpid != r.winpid || l.fh != r.fh;
  }
};

/* Info needed by all fhandlers for a given FIFO, stored in named
   shared memory.  This is mostly for readers, but writers need access
   in order to update the count of open writers. */
类 fifo_shmem_t
{
  LONG _nreaders, _nwriters;
  /* Set to 1 the first time a writer opens. */
  LONG _writer_opened;
  fifo_reader_id_t _owner, _prev_owner, _pending_owner;
  af_unix_spinlock_t _owner_lock, _reading_lock, _nreaders_lock, _nwriters_lock;

  /* Info about shared memory block used for temporary storage of the
     owner's fc_handler list. */
  LONG _sh_nhandlers, _sh_shandlers, _sh_fc_handler_committed,
    _sh_fc_handler_updated;

公开:
  整数 nreaders () 常量 { 返回 (整数) _nreaders; }
  整数 inc_nreaders () { 返回 (整数) InterlockedIncrement (&_nreaders); }
  整数 dec_nreaders () { 返回 (整数) InterlockedDecrement (&_nreaders); }
  整数 nwriters () 常量 { 返回 (整数) _nwriters; }
  整数 inc_nwriters () { 返回 (整数) InterlockedIncrement (&_nwriters); }
  整数 dec_nwriters () { 返回 (整数) InterlockedDecrement (&_nwriters); }

  布尔类型 writer_opened () 常量 { 返回 (布尔类型) _writer_opened; }
  空 set_writer_opened () { InterlockedExchange (&_writer_opened, 1); }

  fifo_reader_id_t get_owner () 常量 { 返回 _owner; }
  空 set_owner (fifo_reader_id_t fr_id) { _owner = fr_id; }
  fifo_reader_id_t get_prev_owner () 常量 { 返回 _prev_owner; }
  空 set_prev_owner (fifo_reader_id_t fr_id) { _prev_owner = fr_id; }
  fifo_reader_id_t get_pending_owner () 常量 { 返回 _pending_owner; }
  空 set_pending_owner (fifo_reader_id_t fr_id) { _pending_owner = fr_id; }

  空 owner_lock () { _owner_lock.lock (); }
  空 owner_unlock () { _owner_lock.unlock (); }
  空 reading_lock () { _reading_lock.lock (); }
  空 reading_unlock () { _reading_lock.unlock (); }
  空 nreaders_lock () { _nreaders_lock.lock (); }
  空 nreaders_unlock () { _nreaders_lock.unlock (); }
  空 nwriters_lock () { _nwriters_lock.lock (); }
  空 nwriters_unlock () { _nwriters_lock.unlock (); }

  整数 get_shared_nhandlers () 常量 { 返回 (整数) _sh_nhandlers; }
  空 set_shared_nhandlers (整数 n) { InterlockedExchange (&_sh_nhandlers, n); }
  整数 get_shared_shandlers () 常量 { 返回 (整数) _sh_shandlers; }
  空 set_shared_shandlers (整数 n) { InterlockedExchange (&_sh_shandlers, n); }
  size_t get_shared_fc_handler_committed () 常量
  { 返回 (size_t) _sh_fc_handler_committed; }
  空 set_shared_fc_handler_committed (size_t n)
  { InterlockedExchange (&_sh_fc_handler_committed, (LONG) n); }
  布尔类型 shared_fc_handler_updated () 常量 { 返回 _sh_fc_handler_updated; }
  空 shared_fc_handler_updated (布尔类型 val)
  { InterlockedExchange (&_sh_fc_handler_updated, val); }
};

类 fhandler_fifo: 公开 fhandler_pipe_fifo
{
  /* Handles to named events shared by all fhandlers for a given FIFO. */
  HANDLE read_ready;            /* A reader is open; OK for a writer to open. */
  HANDLE write_ready;           /* A writer is open; OK for a reader to open. */
  HANDLE writer_opening;        /* A writer is opening; no EOF. */

  /* Handles to named events needed by all readers of a given FIFO. */
  HANDLE owner_needed_evt;      /* The owner is closing. */
  HANDLE owner_found_evt;       /* A new owner has taken over. */
  HANDLE update_needed_evt;     /* shared_fc_handler needs updating. */

  /* Handles to non-shared events needed for fifo_reader_threads. */
  HANDLE cancel_evt;            /* Signal thread to terminate. */
  HANDLE thr_sync_evt;          /* The thread has terminated. */

  UNICODE_STRING pipe_name;
  PWCHAR pipe_name_buf;
  fifo_client_handler *fc_handler;     /* Dynamically growing array. */
  整数 shandlers;                       /* Size (capacity) of the array. */
  整数 nhandlers;                       /* Number of elements in the array. */
  af_unix_spinlock_t _fifo_client_lock;
  布尔类型 reader, writer, duplexer;
  fifo_reader_id_t me;

  HANDLE shmem_handle;
  fifo_shmem_t *shmem;
  HANDLE shared_fc_hdl;
  /* Dynamically growing array in shared memory. */
  fifo_client_handler *shared_fc_handler;

  布尔类型 wait (HANDLE);
  HANDLE create_pipe_instance ();
  NTSTATUS open_pipe (HANDLE&);
  NTSTATUS wait_open_pipe (HANDLE&);
  整数 add_client_handler (布尔类型 new_pipe_instance = 真);
  空 delete_client_handler (整数);
  空 cleanup_handlers ();
  空 close_all_handlers ();
  空 cancel_reader_thread ();

  整数 create_shmem (布尔类型 only_open = 假);
  整数 reopen_shmem ();
  整数 create_shared_fc_handler ();
  整数 reopen_shared_fc_handler ();
  整数 remap_shared_fc_handler (size_t);

  整数 nreaders () 常量 { 返回 shmem->nreaders (); }
  整数 inc_nreaders () { 返回 shmem->inc_nreaders (); }
  整数 dec_nreaders () { 返回 shmem->dec_nreaders (); }
  整数 nwriters () 常量 { 返回 shmem->nwriters (); }
  整数 inc_nwriters () { 返回 shmem->inc_nwriters (); }
  整数 dec_nwriters () { 返回 shmem->dec_nwriters (); }
  布尔类型 writer_opened () 常量 { 返回 shmem->writer_opened (); }
  空 set_writer_opened () { shmem->set_writer_opened (); }
  空 nreaders_lock () { shmem->nreaders_lock (); }
  空 nreaders_unlock () { shmem->nreaders_unlock (); }
  空 nwriters_lock () { shmem->nwriters_lock (); }
  空 nwriters_unlock () { shmem->nwriters_unlock (); }

  fifo_reader_id_t get_owner () 常量 { 返回 shmem->get_owner (); }
  空 set_owner (fifo_reader_id_t fr_id) { shmem->set_owner (fr_id); }
  fifo_reader_id_t get_prev_owner () 常量 { 返回 shmem->get_prev_owner (); }
  空 set_prev_owner (fifo_reader_id_t fr_id)
  { shmem->set_prev_owner (fr_id); }
  fifo_reader_id_t get_pending_owner () 常量
  { 返回 shmem->get_pending_owner (); }
  空 set_pending_owner (fifo_reader_id_t fr_id)
  { shmem->set_pending_owner (fr_id); }
  空 owner_lock () { shmem->owner_lock (); }
  空 owner_unlock () { shmem->owner_unlock (); }

  空 owner_needed ()
  {
    ResetEvent (owner_found_evt);
    SetEvent (owner_needed_evt);
  }
  空 owner_found ()
  {
    ResetEvent (owner_needed_evt);
    SetEvent (owner_found_evt);
  }

  整数 get_shared_nhandlers () { 返回 shmem->get_shared_nhandlers (); }
  空 set_shared_nhandlers (整数 n) { shmem->set_shared_nhandlers (n); }
  整数 get_shared_shandlers () { 返回 shmem->get_shared_shandlers (); }
  空 set_shared_shandlers (整数 n) { shmem->set_shared_shandlers (n); }
  size_t get_shared_fc_handler_committed () 常量
  { 返回 shmem->get_shared_fc_handler_committed (); }
  空 set_shared_fc_handler_committed (size_t n)
  { shmem->set_shared_fc_handler_committed (n); }
  整数 update_my_handlers ();
  整数 update_shared_handlers ();
  布尔类型 shared_fc_handler_updated () 常量
  { 返回 shmem->shared_fc_handler_updated (); }
  空 shared_fc_handler_updated (布尔类型 val)
  { shmem->shared_fc_handler_updated (val); }

  空 release_select_sem (常量 字符 *);

公开:
  fhandler_fifo ();
  ~fhandler_fifo ()
  {
    如果 (pipe_name_buf)
      cfree (pipe_name_buf);
  }
  /* Called if we appear to be at EOF after polling fc_handlers. */
  布尔类型 hit_eof ()
  { 返回 !nwriters () && !IsEventSignalled (writer_opening); }
  /* Special EOF test needed by select.cc:peek_fifo(). */
  布尔类型 select_hit_eof () { 返回 hit_eof () && writer_opened (); }
  整数 get_nhandlers () 常量 { 返回 nhandlers; }
  fifo_client_handler &get_fc_handler (整数 i) { 返回 fc_handler[i]; }
  PUNICODE_STRING get_pipe_name ();
  DWORD fifo_reader_thread_func ();
  空 fifo_client_lock () { _fifo_client_lock.lock (); }
  空 fifo_client_unlock () { _fifo_client_lock.unlock (); }
  空 record_connection (fifo_client_handler&, 布尔类型 = 真,
			  fifo_client_connect_state = fc_connected);

  整数 take_ownership (DWORD timeout = INFINITE);
  空 reading_lock () { shmem->reading_lock (); }
  空 reading_unlock () { shmem->reading_unlock (); }

  整数 open (整数, mode_t);
  off_t lseek (off_t offset, 整数 whence);
  整数 close (整数 flag = -1);
  整数 fcntl (整数 cmd, intptr_t);
  整数 dup (fhandler_base *child, 整数);
  布尔类型 isfifo () 常量 { 返回 真; }
  空 set_close_on_exec (布尔类型 val);
  空 raw_read (空 *ptr, size_t& ulen);
  空 fixup_after_fork (HANDLE);
  空 fixup_after_exec ();
  整数 fstat (结构体 stat *buf);
  整数 fstatvfs (结构体 statvfs *buf);
  select_record *select_read (select_stuff *);
  select_record *select_write (select_stuff *);
  select_record *select_except (select_stuff *);

  fhandler_fifo (空 *) {}

  空 copy_from (fhandler_base *x)
  {
    pc.free_strings ();
    *这个 = *重新解释转换<fhandler_fifo *> (x);
    _copy_from_reset_helper ();
  }

  fhandler_fifo *clone (cygheap_types malloc_type = HEAP_FHANDLER)
  {
    空 *ptr = (空 *) ccalloc (malloc_type, 1, 大小 (fhandler_fifo));
    fhandler_fifo *fhf = 新建 (ptr) fhandler_fifo (ptr);
    fhf->copy_from (这个);
    fhf->pipe_name_buf = NULL;
    返回 fhf;
  }
};

类 fhandler_dev_raw: 公开 fhandler_base
{
 保护:
  字符 *devbufalloc;
  字符 *devbuf;
  DWORD devbufalign;
  DWORD devbufsiz;
  DWORD devbufstart;
  DWORD devbufend;
  结构体 status_flags
  {
    无符号 lastblk_to_read : 1;
   公开:
    status_flags () : lastblk_to_read (0) {}
  } status;

  IMPLEMENT_STATUS_FLAG (布尔类型, lastblk_to_read)

  fhandler_dev_raw ();

 公开:
  ~fhandler_dev_raw ();

  整数 open (整数 flags, mode_t mode = 0);

  整数 fstat (结构体 stat *buf);

  整数 dup (fhandler_base *child, 整数);
  整数 ioctl (无符号 整数 cmd, 空 *buf);

  空 fixup_after_fork (HANDLE);
  空 fixup_after_exec ();

  fhandler_dev_raw (空 *) {}

  空 copy_from (fhandler_base *x)
  {
    pc.free_strings ();
    *这个 = *重新解释转换<fhandler_dev_raw *> (x);
    _copy_from_reset_helper ();
  }

  fhandler_dev_raw *clone (cygheap_types malloc_type = HEAP_FHANDLER)
  {
    空 *ptr = (空 *) ccalloc (malloc_type, 1, 大小 (fhandler_dev_raw));
    fhandler_dev_raw *fh = 新建 (ptr) fhandler_dev_raw (ptr);
    fh->copy_from (这个);
    返回 fh;
  }
};

#define MAX_PARTITIONS 15

结构体 part_t
{
  LONG refcnt;
  HANDLE hdl[MAX_PARTITIONS];
};

类 fhandler_dev_floppy: 公开 fhandler_dev_raw
{
 私有:
  off_t drive_size;
  part_t *partitions;
  结构体 status_flags
  {
    无符号 eom_detected    : 1;
   公开:
    status_flags () : eom_detected (0) {}
  } status;

  IMPLEMENT_STATUS_FLAG (布尔类型, eom_detected)

  内联 off_t get_current_position ();
  整数 get_drive_info (结构体 hd_geometry *geo);

  整数 lock_partition (DWORD to_write);

  BOOL write_file (常量 空 *buf, DWORD to_write, DWORD *written, 整数 *err);
  BOOL read_file (空 *buf, DWORD to_read, DWORD *read, 整数 *err);

 公开:
  fhandler_dev_floppy ();

  整数 open (整数 flags, mode_t mode = 0);
  整数 close (整数 flag = -1);
  整数 dup (fhandler_base *child, 整数);
  空 raw_read (空 *ptr, size_t& ulen);
  ssize_t raw_write (常量 空 *ptr, size_t ulen);
  off_t lseek (off_t offset, 整数 whence);
  整数 ioctl (无符号 整数 cmd, 空 *buf);

  fhandler_dev_floppy (空 *) {}

  空 copy_from (fhandler_base *x)
  {
    pc.free_strings ();
    *这个 = *重新解释转换<fhandler_dev_floppy *> (x);
    _copy_from_reset_helper ();
  }

  fhandler_dev_floppy *clone (cygheap_types malloc_type = HEAP_FHANDLER)
  {
    空 *ptr = (空 *) ccalloc (malloc_type, 1, 大小 (fhandler_dev_floppy));
    fhandler_dev_floppy *fh = 新建 (ptr) fhandler_dev_floppy (ptr);
    fh->copy_from (这个);
    返回 fh;
  }
};

类 fhandler_dev_tape: 公开 fhandler_dev_raw
{
  HANDLE mt_mtx;
  OVERLAPPED ov;

  布尔类型 is_rewind_device () { 返回 get_minor () < 128; }
  无符号 整数 driveno () { 返回 (无符号 整数) get_minor () & 0x7f; }
  空 drive_init ();

  内联 布尔类型 _lock (布尔类型);
  内联 整数 unlock (整数 ret = 0);

 公开:
  fhandler_dev_tape ();

  整数 open (整数 flags, mode_t mode = 0);
  虚函数 整数 close (整数 flag = -1);

  空 raw_read (空 *ptr, size_t& ulen);
  ssize_t raw_write (常量 空 *ptr, size_t ulen);

  虚函数 off_t lseek (off_t offset, 整数 whence);

  虚函数 整数 fstat (结构体 stat *buf);

  虚函数 整数 dup (fhandler_base *child, 整数);
  虚函数 空 fixup_after_fork (HANDLE parent);
  虚函数 空 set_close_on_exec (布尔类型 val);
  虚函数 整数 ioctl (无符号 整数 cmd, 空 *buf);

  fhandler_dev_tape (空 *) {}

  空 copy_from (fhandler_base *x)
  {
    pc.free_strings ();
    *这个 = *重新解释转换<fhandler_dev_tape *> (x);
    _copy_from_reset_helper ();
  }

  fhandler_dev_tape *clone (cygheap_types malloc_type = HEAP_FHANDLER)
  {
    空 *ptr = (空 *) ccalloc (malloc_type, 1, 大小 (fhandler_dev_tape));
    fhandler_dev_tape *fh = 新建 (ptr) fhandler_dev_tape (ptr);
    fh->copy_from (这个);
    返回 fh;
  }
};

/* Standard disk file */

类 fhandler_disk_file: 公开 fhandler_base
{
  HANDLE prw_handle;
  布尔类型 prw_handle_isasync;
  整数 readdir_helper (DIR *, dirent *, DWORD, DWORD, PUNICODE_STRING fname);

  整数 prw_open (布尔类型, 空 *);
  uint64_t fs_ioc_getflags ();
  整数 fs_ioc_setflags (uint64_t);

  整数 falloc_allocate (整数, off_t, off_t);
  整数 falloc_punch_hole (off_t, off_t);
  整数 falloc_zero_range (整数, off_t, off_t);

 公开:
  fhandler_disk_file ();
  fhandler_disk_file (path_conv &pc);

  整数 open (整数 flags, mode_t mode);
  整数 close (整数 flag = -1);
  整数 fcntl (整数 cmd, intptr_t);
  整数 dup (fhandler_base *child, 整数);
  空 fixup_after_fork (HANDLE parent);
  整数 mand_lock (整数, 结构体 flock *);
  整数 fstat (结构体 stat *buf);
  整数 fchmod (mode_t mode);
  整数 fchown (uid_t uid, gid_t gid);
  整数 facl (整数, 整数, 结构体 acl *);
  结构体 __acl_t *acl_get (uint32_t);
  整数 acl_set (结构体 __acl_t *, uint32_t);
  ssize_t fgetxattr (常量 字符 *, 空 *, size_t);
  整数 fsetxattr (常量 字符 *, 常量 空 *, size_t, 整数);
  整数 fadvise (off_t, off_t, 整数);
  整数 fallocate (整数, off_t, off_t);
  整数 link (常量 字符 *);
  整数 utimens (常量 结构体 timespec *);
  整数 fstatvfs (结构体 statvfs *buf);
  整数 ioctl (无符号 整数 cmd, 空 *buf);

  HANDLE mmap (caddr_t *addr, size_t len, 整数 prot, 整数 flags, off_t off);
  整数 munmap (HANDLE h, caddr_t addr, size_t len);
  整数 msync (HANDLE h, caddr_t addr, size_t len, 整数 flags);
  布尔类型 fixup_mmap_after_fork (HANDLE h, 整数 prot, 整数 flags,
			      off_t offset, SIZE_T size, 空 *address);
  整数 mkdir (mode_t mode);
  整数 rmdir ();
  DIR *opendir (整数 fd);
  整数 readdir (DIR *, dirent *);
  长整型 telldir (DIR *);
  空 seekdir (DIR *, 长整型);
  空 rewinddir (DIR *);
  整数 closedir (DIR *);

  ssize_t pread (空 *, size_t, off_t, 空 *aio = NULL);
  ssize_t pwrite (空 *, size_t, off_t, 空 *aio = NULL);

  fhandler_disk_file (空 *) {}
  dev_t get_dev () { 返回 pc.fs_serial_number (); }

  空 copy_from (fhandler_base *x)
  {
    pc.free_strings ();
    *这个 = *重新解释转换<fhandler_disk_file *> (x);
    _copy_from_reset_helper ();
  }

  fhandler_disk_file *clone (cygheap_types malloc_type = HEAP_FHANDLER)
  {
    空 *ptr = (空 *) ccalloc (malloc_type, 1, 大小 (fhandler_disk_file));
    fhandler_disk_file *fh = 新建 (ptr) fhandler_disk_file (ptr);
    fh->copy_from (这个);
    返回 fh;
  }
};

类 fhandler_dev: 公开 fhandler_disk_file
{
  常量 结构体 _device *devidx;
  布尔类型 dir_exists;
  整数 drive, part;
公开:
  fhandler_dev ();
  整数 open (整数 flags, mode_t mode);
  整数 close (整数 flag = -1);
  整数 fstat (结构体 stat *buf);
  整数 fstatvfs (结构体 statvfs *buf);
  整数 rmdir ();
  DIR *opendir (整数 fd);
  整数 readdir (DIR *, dirent *);
  空 rewinddir (DIR *);

  fhandler_dev (空 *) {}
  dev_t get_dev () { 返回 dir_exists ? pc.fs_serial_number ()
				       : get_device (); }

  空 copy_from (fhandler_base *x)
  {
    pc.free_strings ();
    *这个 = *重新解释转换<fhandler_dev *> (x);
    _copy_from_reset_helper ();
  }

  fhandler_dev *clone (cygheap_types malloc_type = HEAP_FHANDLER)
  {
    空 *ptr = (空 *) ccalloc (malloc_type, 1, 大小 (fhandler_dev));
    fhandler_dev *fh = 新建 (ptr) fhandler_dev (ptr);
    fh->copy_from (这个);
    返回 fh;
  }
};

类 fhandler_cygdrive: 公开 fhandler_disk_file
{
 公开:
  fhandler_cygdrive ();
  整数 open (整数 flags, mode_t mode);
  DIR *opendir (整数 fd);
  整数 readdir (DIR *, dirent *);
  空 rewinddir (DIR *);
  整数 closedir (DIR *);
  整数 fstat (结构体 stat *buf);
  整数 fstatvfs (结构体 statvfs *buf);

  fhandler_cygdrive (空 *) {}
  dev_t get_dev () { 返回 get_device (); }

  空 copy_from (fhandler_base *x)
  {
    pc.free_strings ();
    *这个 = *重新解释转换<fhandler_cygdrive *> (x);
    _copy_from_reset_helper ();
  }

  fhandler_cygdrive *clone (cygheap_types malloc_type = HEAP_FHANDLER)
  {
    空 *ptr = (空 *) ccalloc (malloc_type, 1, 大小 (fhandler_cygdrive));
    fhandler_cygdrive *fh = 新建 (ptr) fhandler_cygdrive (ptr);
    fh->copy_from (这个);
    返回 fh;
  }
};

类 fhandler_serial: 公开 fhandler_base
{
 私有:
  cc_t vmin_;				/* from termios */
  cc_t vtime_;				/* from termios */
  pid_t pgrp_;
  整数 rts;				/* for Windows 9x purposes only */
  整数 dtr;				/* for Windows 9x purposes only */

 公开:
  /* Constructor */
  fhandler_serial ();

  整数 open (整数 flags, mode_t mode);
  整数 init (HANDLE h, DWORD a, mode_t flags, int64_t = 0);
  空 raw_read (空 *ptr, size_t& ulen);
  ssize_t raw_write (常量 空 *ptr, size_t ulen);
  整数 tcsendbreak (整数);
  整数 tcdrain ();
  整数 tcflow (整数);
  整数 ioctl (无符号 整数 cmd, 空 *);
  整数 switch_modem_lines (整数 set, 整数 clr);
  整数 tcsetattr (整数 a, 常量 结构体 termios *t);
  整数 tcgetattr (结构体 termios *t);
  off_t lseek (off_t, 整数)
  {
    set_errno (ESPIPE);
    返回 -1;
  }
  整数 tcflush (整数);
  布尔类型 is_tty () 常量 { 返回 真; }

  /* We maintain a pgrp so that tcsetpgrp and tcgetpgrp work, but we
     don't use it for permissions checking.  fhandler_pty_slave does
     permission checking on pgrps.  */
  虚函数 整数 tcgetpgrp () { 返回 pgrp_; }
  虚函数 整数 tcsetpgrp (常量 pid_t pid) { pgrp_ = pid; 返回 0; }
  select_record *select_read (select_stuff *);
  select_record *select_write (select_stuff *);
  select_record *select_except (select_stuff *);

  fhandler_serial (空 *) {}

  空 copy_from (fhandler_base *x)
  {
    pc.free_strings ();
    *这个 = *重新解释转换<fhandler_serial *> (x);
    _copy_from_reset_helper ();
  }

  fhandler_serial *clone (cygheap_types malloc_type = HEAP_FHANDLER)
  {
    空 *ptr = (空 *) ccalloc (malloc_type, 1, 大小 (fhandler_serial));
    fhandler_serial *fh = 新建 (ptr) fhandler_serial (ptr);
    fh->copy_from (这个);
    返回 fh;
  }
};

#define acquire_input_mutex(ms) \
  __acquire_input_mutex (__PRETTY_FUNCTION__, __LINE__, ms)

#define release_input_mutex() \
  __release_input_mutex (__PRETTY_FUNCTION__, __LINE__)

#define acquire_output_mutex(ms) \
  __acquire_output_mutex (__PRETTY_FUNCTION__, __LINE__, ms)

#define release_output_mutex() \
  __release_output_mutex (__PRETTY_FUNCTION__, __LINE__)

/*
 -1: CTTY is not initialized yet. Can associate with the TTY
     which is associated with the own session.
 -2: CTTY has been released by setsid(). Can associate with
     a new TTY as CTTY, but cannot associate with the TTYs
     already associated with other sessions.
*/
#define CTTY_UNINITIALIZED -1
#define CTTY_RELEASED -2
#define CTTY_IS_VALID(c) ((c) > 0)

外部 DWORD mutex_timeout;
DWORD acquire_attach_mutex (DWORD t);
空 release_attach_mutex (空);

类 tty;
类 tty_min;
类 fhandler_termios: 公开 fhandler_base
{
 私有:
  HANDLE output_handle;
 保护:
  虚函数 空 doecho (常量 空 *, DWORD) {};
  虚函数 整数 accept_input () {返回 1;};
  整数 ioctl (无符号 整数, 空 *);
  tty_min *_tc;
  tty *get_ttyp () {返回 (tty *) tc ();}
  整数 eat_readahead (整数 n);
  虚函数 空 acquire_input_mutex_if_necessary (DWORD ms) {};
  虚函数 空 release_input_mutex_if_necessary (空) {};
  虚函数 空 discard_input () {};
  dev_t dev_referred_via;

  /* Result status of processing keys in process_sigs(). */
  枚举 process_sig_state {
    signalled, /* Signalled normally */
    not_signalled, /* Not signalled at all */
    not_signalled_but_done, /* Not signalled, but CTRL_C_EVENT was sent. */
    not_signalled_with_nat_reader, /* Not signalled, but detected non-cygwin
				      process may be reading the tty. */
    done_with_debugger /* The key was processed (CTRL_C_EVENT was sent)
			  for inferior of GDB. */
  };
  静态 布尔类型 process_alive (DWORD pid);
  静态 DWORD get_console_process_id (DWORD pid, 布尔类型 match,
				       布尔类型 cygwin = 假,
				       布尔类型 stub_only = 假,
				       布尔类型 nat = 假);

 公开:
  虚函数 pid_t tc_getpgid () { 返回 0; };
  tty_min*& tc () {返回 _tc;}
  fhandler_termios () :
  fhandler_base ()
  {
    need_fork_fixup (真);
  }
  HANDLE& get_output_handle () { 返回 output_handle; }
  HANDLE& get_output_handle_nat () { 返回 output_handle; }
  静态 process_sig_state process_sigs (字符 c, tty *ttyp,
					 fhandler_termios *fh);
  静态 布尔类型 process_stop_start (字符 c, tty *ttyp);
  line_edit_status line_edit (常量 字符 *rptr, size_t nread, termios&,
			      ssize_t *bytes_read = NULL);
  空 set_output_handle (HANDLE h) { output_handle = h; }
  空 tcinit (布尔类型 force);
  布尔类型 is_tty () 常量 { 返回 真; }
  空 sigflush ();
  整数 tcgetpgrp ();
  整数 tcsetpgrp (整数 pid);
  bg_check_types bg_check (整数 sig, 布尔类型 dontsignal = 假);
  虚函数 DWORD __acquire_output_mutex (常量 字符 *fn, 整数 ln, DWORD ms) {返回 1;}
  虚函数 空 __release_output_mutex (常量 字符 *fn, 整数 ln) {}
  空 echo_erase (整数 force = 0);
  虚函数 off_t lseek (off_t, 整数);
  pid_t tcgetsid ();
  虚函数 整数 fstat (结构体 stat *buf);
  虚函数 空 discard_key_events (size_t n) {}

  fhandler_termios (空 *) {}

  虚函数 空 copy_from (fhandler_base *x)
  {
    pc.free_strings ();
    *这个 = *重新解释转换<fhandler_termios *> (x);
    _copy_from_reset_helper ();
  }

  虚函数 fhandler_termios *clone (cygheap_types malloc_type = HEAP_FHANDLER)
  {
    空 *ptr = (空 *) ccalloc (malloc_type, 1, 大小 (fhandler_termios));
    fhandler_termios *fh = 新建 (ptr) fhandler_termios (ptr);
    fh->copy_from (这个);
    返回 fh;
  }
  静态 布尔类型 path_iscygexec_a (LPCSTR n, LPSTR c);
  静态 布尔类型 path_iscygexec_w (LPCWSTR n, LPWSTR c);
  虚函数 空 cleanup_before_exit () {}
  虚函数 空 setpgid_aux (pid_t pid) {}
  虚函数 布尔类型 need_console_handler () { 返回 假; }
  虚函数 布尔类型 need_send_ctrl_c_event () { 返回 真; }
  静态 空 atexit_func ();

  结构体 ptys_handle_set_t
  {
    HANDLE from_master_nat;
    HANDLE input_available_event;
    HANDLE input_transferred_to_cyg;
    HANDLE input_mutex;
    HANDLE pipe_sw_mutex;
  };
  结构体 cons_handle_set_t
  {
    HANDLE input_handle;
    HANDLE output_handle;
    HANDLE input_mutex;
    HANDLE output_mutex;
    HANDLE cons_mode_mutex;
    _minor_t unit;
  };
  类 spawn_worker
  {
  私有:
    ptys_handle_set_t ptys_handle_set;
    cons_handle_set_t cons_handle_set;
    布尔类型 ptys_need_cleanup;
    布尔类型 cons_need_cleanup;
    布尔类型 stdin_is_ptys;
    布尔类型 console_app;
    tty *ptys_ttyp;
  公开:
    spawn_worker () :
      ptys_need_cleanup (假), cons_need_cleanup (假),
      stdin_is_ptys (假), console_app (假), ptys_ttyp (NULL) {}
    空 setup (布尔类型 iscygwin, HANDLE h_stdin, path_conv &pc,
		布尔类型 nopcon, 布尔类型 reset_sendsig, 常量 WCHAR *envblock);
    布尔类型 need_cleanup () { 返回 ptys_need_cleanup || cons_need_cleanup; }
    空 cleanup ();
    布尔类型 is_attaching (DWORD pid);
    空 wait_for_resume_if_necessary (PROCESS_INFORMATION &);
  };
};

枚举 ansi_intensity
{
  INTENSITY_INVISIBLE,
  INTENSITY_DIM,
  INTENSITY_NORMAL,
  INTENSITY_BOLD
};

#define normal 0
#define gotesc 1
#define gotsquare 2
#define gotarg1 3
#define gotrsquare 4
#define gotcommand 5
#define gettitle 6
#define eattitle 7
#define gotparen 8
#define gotrparen 9
#define eatpalette 10
#define endpalette 11
#define MAXARGS 16

枚举 cltype
{
  cl_curr_pos = 1,
  cl_disp_beg,
  cl_disp_end,
  cl_buf_beg,
  cl_buf_end
};

类 dev_console
{
  DWORD owner;
  布尔类型 is_legacy;
  布尔类型 orig_virtual_terminal_processing_mode;

  WORD default_color, underline_color, dim_color;

  /* Used to determine if an input keystroke should be modified with META. */
  整数 meta_mask;

/* Output state */
  整数 state;
  整数 args[MAXARGS];
  整数 nargs;
  无符号 rarg;
  布尔类型 saw_question_mark;
  布尔类型 saw_greater_than_sign;
  布尔类型 saw_space;
  布尔类型 saw_exclamation_mark;
  布尔类型 vt100_graphics_mode_G0;
  布尔类型 vt100_graphics_mode_G1;
  布尔类型 iso_2022_G1;
  布尔类型 alternate_charset_active;
  布尔类型 metabit;
  字符 backspace_keycode;
  布尔类型 screen_alternated; /* For xterm compatible mode only */

  字符 my_title_buf [TITLESIZE + 1];

  WORD current_win32_attr;
  ansi_intensity intensity;
  布尔类型 underline, blink, reverse;
  WORD fg, bg;

  /* saved cursor coordinates */
  整数 savex, savey;


  结构体
    {
      短整型 Top;
      短整型 Bottom;
    } scroll_region;

  CONSOLE_SCREEN_BUFFER_INFO b;
  COORD dwWinSize;
  COORD dwEnd;

  /* saved screen */
  COORD save_bufsize;
  PCHAR_INFO save_buf;
  COORD save_cursor;
  SHORT save_top;

  COORD dwLastCursorPosition;
  COORD dwMousePosition;	/* scroll-adjusted coord of mouse event */
  COORD dwLastMousePosition;	/* scroll-adjusted coord of previous mouse event */
  DWORD dwLastButtonState;	/* (not noting mouse wheel events) */
  整数 last_button_code;		/* transformed mouse report button code */
  整数 nModifiers;

  布尔类型 insert_mode;
  整数 use_mouse;
  布尔类型 ext_mouse_mode5;
  布尔类型 ext_mouse_mode6;
  布尔类型 ext_mouse_mode15;
  布尔类型 use_focus;
  布尔类型 raw_win32_keyboard_mode;
  字符 cons_rabuf[40];  // cannot get longer than char buf[40] in char_command
  字符 *cons_rapoi;
  布尔类型 cursor_key_app_mode;
  布尔类型 disable_master_thread;
  tty::cons_mode curr_input_mode;
  tty::cons_mode curr_output_mode;
  DWORD prev_input_mode;
  DWORD prev_output_mode;
  布尔类型 master_thread_suspended;
  整数 num_processed; /* Number of input events in the current input buffer
			already processed by cons_master_thread(). */
  布尔类型 need_win32_input_mode_fix;
  易变 布尔类型 is_processed_input;

  内联 UINT get_console_cp ();
  DWORD con_to_str (字符 *d, 整数 dlen, WCHAR w);
  DWORD str_to_con (mbtowc_p, PWCHAR d, 常量 字符 *s, DWORD sz);
  空 set_color (HANDLE);
  空 set_default_attr ();
  整数 set_cl_x (cltype);
  整数 set_cl_y (cltype);
  布尔类型 fillin (HANDLE);
  布尔类型 scroll_window (HANDLE, 整数, 整数, 整数, 整数);
  空 scroll_buffer (HANDLE, 整数, 整数, 整数, 整数, 整数, 整数);
  空 clear_screen (HANDLE, 整数, 整数, 整数, 整数);
  空 save_restore (HANDLE, 字符);

  友元 类 fhandler_console;
};

/* This is a input and output console handle */
类 fhandler_console: 公开 fhandler_termios
{
公开:
  结构体 console_state
  {
    tty_min tty_min_state;
    dev_console con;
  };
  枚举 input_states
  {
    input_error = -1,
    input_processing = 0,
    input_ok = 1,
    input_signalled = 2,
    input_winch = 3,
    input_empty = 4,
  };
  类型定义 cons_handle_set_t handle_set_t;
  HANDLE thread_sync_event;
私有:
  静态 常量 无符号 MAX_WRITE_CHARS;
  静态 console_state *shared_console_info[MAX_CONS_DEV + 1];
  静态 布尔类型 invisible_console;
  HANDLE input_mutex, output_mutex;
  HANDLE cons_mode_mutex;
  handle_set_t handle_set;
  _minor_t unit;
  size_t num_input_events_processed;

  /* Used when we encounter a truncated multi-byte sequence.  The
     lead bytes are stored here and revisited in the next write call. */
  结构体 {
    整数 len;
    无符号 字符 buf[4]; /* Max len of valid UTF-8 sequence. */
  } trunc_buf;
  PWCHAR write_buf;

/* Output calls */
  空 set_default_attr ();

  空 scroll_buffer (整数, 整数, 整数, 整数, 整数, 整数);
  空 scroll_buffer_screen (整数, 整数, 整数, 整数, 整数, 整数);
  空 clear_screen (cltype, cltype, cltype, cltype);
  空 cursor_set (布尔类型, 整数, 整数);
  空 cursor_get (整数 *, 整数 *);
  空 cursor_rel (整数, 整数);
  内联 空 write_replacement_char ();
  内联 布尔类型 write_console (PWCHAR, DWORD, DWORD&);
  常量 无符号 字符 *write_normal (无符号 常量 字符*, 无符号 常量 字符 *);
  空 char_command (字符);
  布尔类型 set_raw_win32_keyboard_mode (布尔类型);
  空 set_console_title (字符 *);

/* Input calls */
  整数 igncr_enabled ();
  空 set_cursor_maybe ();
  静态 布尔类型 create_invisible_console_workaround (布尔类型 force);
  静态 console_state *open_shared_console (HWND, HANDLE&, 布尔类型&);
  静态 空 fix_tab_position (HANDLE h, DWORD owner);

/* console mode calls */
  常量 handle_set_t *get_handle_set (空) {返回 &handle_set;}
  静态 空 set_input_mode (tty::cons_mode m, 常量 termios *t,
			      常量 handle_set_t *p);
  静态 空 set_output_mode (tty::cons_mode m, 常量 termios *t,
			       常量 handle_set_t *p);

  静态 BOOL CALLBACK enum_windows (HWND hw, LPARAM lp);

 公开:
  pid_t tc_getpgid ()
  {
    返回 shared_console_info[unit] ?
      shared_console_info[unit]->tty_min_state.getpgid () : 0;
  }
  fhandler_console (fh_devices);
  静态 console_state *open_shared_console (HWND hw, HANDLE& h)
  {
    布尔类型 createit = 假;
    返回 open_shared_console (hw, h, createit);
  }

  fhandler_console* is_console () { 返回 这个; }

  布尔类型 use_archetype () 常量 {返回 真;}

  整数 open (整数 flags, mode_t mode);
  布尔类型 open_setup (整数 flags);
  空 post_open_setup (整数 fd);
  整数 dup (fhandler_base *, 整数);

  空 read (空 *ptr, size_t& len);
  ssize_t write (常量 空 *ptr, size_t len);
  ssize_t raw_write (常量 空 *ptr, size_t len);
  空 doecho (常量 空 *str, DWORD len);
  整数 close (整数 flag = -1);
  静态 布尔类型 exists ()
    {
      acquire_attach_mutex (mutex_timeout);
      UINT cp = GetConsoleCP ();
      release_attach_mutex ();
      返回 !!cp;
    }

  整数 tcflush (整数);
  整数 tcsetattr (整数 a, 常量 结构体 termios *t);
  整数 tcgetattr (结构体 termios *t);

  整数 ioctl (无符号 整数 cmd, 空 *);
  整数 init (HANDLE, DWORD, mode_t, int64_t = 0);
  布尔类型 mouse_aware (MOUSE_EVENT_RECORD& mouse_event);
  布尔类型 focus_aware () {返回 shared_console_info[unit]->con.use_focus;}
  布尔类型 get_cons_readahead_valid ()
  {
    acquire_input_mutex (INFINITE);
    布尔类型 ret = shared_console_info[unit]->con.cons_rapoi != NULL &&
      *shared_console_info[unit]->con.cons_rapoi;
    release_input_mutex ();
    返回 ret;
  }

  select_record *select_read (select_stuff *);
  select_record *select_write (select_stuff *);
  select_record *select_except (select_stuff *);
  空 fixup_after_fork_exec (布尔类型);
  空 fixup_after_exec () {fixup_after_fork_exec (真);}
  空 fixup_after_fork (HANDLE) {fixup_after_fork_exec (假);}
  空 set_close_on_exec (布尔类型 val);
  布尔类型 send_winch_maybe ();
  空 setup ();
  布尔类型 set_unit ();
  静态 布尔类型 need_invisible (布尔类型 force = 假);
  静态 空 free_console ();
  静态 常量 字符 *get_nonascii_key (INPUT_RECORD& input_rec, 字符 *);

  fhandler_console (空 *) {}

  空 copy_from (fhandler_base *x)
  {
    pc.free_strings ();
    dev_t via = 这个->dev_referred_via; /* Do not copy dev_referred_via */
    *这个 = *重新解释转换<fhandler_console *> (x);
    这个->dev_referred_via = via;
    _copy_from_reset_helper ();
  }

  fhandler_console *clone (cygheap_types malloc_type = HEAP_FHANDLER)
  {
    空 *ptr = (空 *) ccalloc (malloc_type, 1, 大小 (fhandler_console));
    fhandler_console *fh = 新建 (ptr) fhandler_console (ptr);
    fh->copy_from (这个);
    返回 fh;
  }
  input_states process_input_message (size_t len);
  bg_check_types bg_check (整数 sig, 布尔类型 dontsignal = 假);
  空 setup_io_mutex (空);
  DWORD __acquire_input_mutex (常量 字符 *fn, 整数 ln, DWORD ms);
  空 __release_input_mutex (常量 字符 *fn, 整数 ln);
  DWORD __acquire_output_mutex (常量 字符 *fn, 整数 ln, DWORD ms);
  空 __release_output_mutex (常量 字符 *fn, 整数 ln);
  空 acquire_input_mutex_if_necessary (DWORD ms)
  {
    acquire_input_mutex (ms);
  }
  空 release_input_mutex_if_necessary (空)
  {
    release_input_mutex ();
  }

  字符 *&rabuf ();
  size_t &ralen ();
  size_t &raixget ();
  size_t &raixput ();
  size_t &rabuflen ();

  空 get_duplicated_handle_set (handle_set_t *p);
  静态 空 close_handle_set (handle_set_t *p);

  静态 空 cons_master_thread (handle_set_t *p, tty *ttyp);
  空 setup_for_non_cygwin_app ();
  静态 空 cleanup_for_non_cygwin_app (handle_set_t *p);
  静态 空 set_console_mode_to_native ();
  布尔类型 need_console_handler ();
  静态 布尔类型 master_thread_unavailable (_minor_t unit);
  静态 空 set_disable_master_thread (布尔类型 x, fhandler_console *cons = NULL);
  静态 DWORD attach_console (DWORD, 布尔类型 *err = NULL);
  静态 空 detach_console (DWORD, DWORD);
  DWORD get_owner ();
  空 wpbuf_put (字符 c);
  空 wpbuf_send ();
  整数 fstat (结构体 stat *buf);
  空 discard_key_events (size_t n);
  空 fix_input_mode_if_necessary ();
  布尔类型 input_ready ();

  类 console_unit
  {
    整数 n;
  公开:
    运算符 console_state * () 常量;
    运算符 整数 () 常量 { 返回 n; }
    console_unit (整数, HANDLE *input_mutex = NULL);
  };

  空 setup_pcon_hand_over ();
  静态 空 pcon_hand_over_proc ();
  静态 tty::cons_mode cons_mode_on_close (handle_set_t *);
  静态 整数 active_non_cygwin_apps_exist (pid_t pgid);

  友元 tty_min * tty_list::get_cttyp ();
};

类 fhandler_pty_common: 公开 fhandler_termios
{
 公开:
  fhandler_pty_common ()
    : fhandler_termios (),
    output_mutex (NULL), input_mutex (NULL), pipe_sw_mutex (NULL),
    input_available_event (NULL), input_transferred_to_cyg (NULL)
  {
    pc.file_attributes (FILE_ATTRIBUTE_NORMAL);
  }
  静态 常量 无符号 pipesize = 128 * 1024;
  HANDLE output_mutex, input_mutex, pipe_sw_mutex;
  HANDLE input_available_event;
  HANDLE input_transferred_to_cyg;

  布尔类型 use_archetype () 常量 {返回 真;}
  DWORD __acquire_output_mutex (常量 字符 *fn, 整数 ln, DWORD ms);
  空 __release_output_mutex (常量 字符 *fn, 整数 ln);

  整数 close (整数 flag = -1);
  off_t lseek (off_t, 整数);
  布尔类型 bytes_available (DWORD& n);
  空 set_close_on_exec (布尔类型 val);
  select_record *select_read (select_stuff *);
  select_record *select_write (select_stuff *);
  select_record *select_except (select_stuff *);

  fhandler_pty_common (空 *) {}

  虚函数 空 copy_from (fhandler_base *x)
  {
    pc.free_strings ();
    *这个 = *重新解释转换<fhandler_pty_common *> (x);
    _copy_from_reset_helper ();
  }

  虚函数 fhandler_pty_common *clone (cygheap_types malloc_type = HEAP_FHANDLER)
  {
    空 *ptr = (空 *) ccalloc (malloc_type, 1, 大小 (fhandler_pty_common));
    fhandler_pty_common *fh = 新建 (ptr) fhandler_pty_common (ptr);
    fh->copy_from (这个);
    返回 fh;
  }

  空 resize_pseudo_console (结构体 winsize *);
  布尔类型 to_be_read_from_nat_pipe (空);
  静态 DWORD attach_console_temporarily (DWORD target_pid);
  静态 空 resume_from_temporarily_attach (DWORD resume_pid);

 保护:
  静态 BOOL process_opost_output (HANDLE h, 常量 空 *ptr, ssize_t& len,
				    布尔类型 is_echo, tty *ttyp,
				    布尔类型 is_nonblocking);
};

类 fhandler_pty_slave: 公开 fhandler_pty_common
{
  HANDLE inuse;			// used to indicate that a tty is in use
  HANDLE output_handle_nat, io_handle_nat;
  HANDLE slave_reading;
  LONG num_reader;

  /* Helper functions for fchmod and fchown. */
  布尔类型 fch_open_handles (布尔类型 chown);
  整数 fch_set_sd (security_descriptor &sd, 布尔类型 chown);
  空 fch_close_handles ();

 公开:
  pid_t tc_getpgid () { 返回 _tc ? _tc->pgid : 0; }

  类型定义 ptys_handle_set_t handle_set_t;

  /* Constructor */
  fhandler_pty_slave (整数, dev_t via = 0);

  空 set_output_handle_nat (HANDLE h) { output_handle_nat = h; }
  HANDLE& get_output_handle_nat () { 返回 output_handle_nat; }
  空 set_handle_nat (HANDLE h) { io_handle_nat = h; }
  HANDLE& get_handle_nat () { 返回 io_handle_nat; }

  整数 open (整数 flags, mode_t mode = 0);
  布尔类型 open_setup (整数 flags);
  空 post_open_setup (整数 fd);
  ssize_t write (常量 空 *ptr, size_t len);
  空 read (空 *ptr, size_t& len);
  整数 init (HANDLE, DWORD, mode_t, int64_t = 0);

  整数 tcsetattr (整数 a, 常量 结构体 termios *t);
  整数 tcgetattr (结构体 termios *t);
  整数 tcflush (整数);
  整数 ioctl (无符号 整数 cmd, 空 *);
  整数 close (整数 flag = -1);
  空 cleanup ();
  整数 dup (fhandler_base *child, 整数);
  空 fixup_after_fork (HANDLE parent);
  空 fixup_after_exec ();

  select_record *select_read (select_stuff *);
  select_record *select_write (select_stuff *);
  select_record *select_except (select_stuff *);
  bg_check_types bg_check (整数 sig, 布尔类型 dontsignal = 假);
  虚函数 字符 常量 *ttyname () { 返回 pc.dev.name (); }
  整数 fstat (结构体 stat *buf);
  整数 facl (整数, 整数, 结构体 acl *);
  整数 fchmod (mode_t mode);
  整数 fchown (uid_t uid, gid_t gid);

  fhandler_pty_slave (空 *) {}

  空 copy_from (fhandler_base *x)
  {
    pc.free_strings ();
    dev_t via = 这个->dev_referred_via; /* Do not copy dev_referred_via */
    *这个 = *重新解释转换<fhandler_pty_slave *> (x);
    这个->dev_referred_via = via;
    _copy_from_reset_helper ();
  }

  fhandler_pty_slave *clone (cygheap_types malloc_type = HEAP_FHANDLER)
  {
    空 *ptr = (空 *) ccalloc (malloc_type, 1, 大小 (fhandler_pty_slave));
    fhandler_pty_slave *fh = 新建 (ptr) fhandler_pty_slave (ptr);
    fh->copy_from (这个);
    返回 fh;
  }
  布尔类型 setup_pseudoconsole ();
  静态 DWORD get_winpid_to_hand_over (tty *ttyp, DWORD force_switch_to);
  静态 空 close_pseudoconsole (tty *ttyp, DWORD force_switch_to = 0);
  静态 空 hand_over_only (tty *ttyp, DWORD force_switch_to = 0);
  布尔类型 term_has_pcon_cap (常量 WCHAR *env);
  空 set_switch_to_nat_pipe (空);
  空 reset_switch_to_nat_pipe (空);
  空 mask_switch_to_nat_pipe (布尔类型 mask, 布尔类型 xfer);
  空 setup_locale (空);
  空 create_invisible_console (空);
  静态 空 transfer_input (tty::xfer_dir dir, HANDLE from, tty *ttyp,
			      HANDLE input_available_event,
			      HANDLE input_transferred_to_cyg);
  HANDLE get_input_available_event (空) { 返回 input_available_event; }
  布尔类型 pcon_activated (空) { 返回 get_ttyp ()->pcon_activated; }
  空 cleanup_before_exit ();
  空 get_duplicated_handle_set (handle_set_t *p);
  静态 空 close_handle_set (handle_set_t *p);
  空 setup_for_non_cygwin_app (布尔类型 nopcon, 常量 WCHAR *envblock,
				 布尔类型 stdin_is_ptys);
  静态 空 cleanup_for_non_cygwin_app (handle_set_t *p, tty *ttyp,
					  布尔类型 stdin_is_ptys,
					  DWORD force_switch_to = 0);
  空 setpgid_aux (pid_t pid);
  静态 空 release_ownership_of_nat_pipe (tty *ttyp, fhandler_termios *fh);
  空 replace_nat_handles (HANDLE new_input, HANDLE new_output);
  空 fixup_input_state_for_cygwin_app (空);
};

#define __ptsname(buf, unit) __small_sprintf ((buf), "/dev/pty%d", (unit))
类 fhandler_pty_master: 公开 fhandler_pty_common
{
公开:
  /* Parameter set for the static function pty_master_thread() */
  结构体 master_thread_param_t {
    HANDLE from_master_nat;
    HANDLE from_master;
    HANDLE to_master_nat;
    HANDLE to_master;
    HANDLE to_slave_nat;
    HANDLE to_slave;
    HANDLE master_ctl;
    HANDLE input_available_event;
    fhandler_pty_master *master;
  };
  /* Parameter set for the static function pty_master_fwd_thread() */
  结构体 master_fwd_thread_param_t {
    HANDLE to_master;
    HANDLE from_slave_nat;
    HANDLE input_transferred_to_cyg;
    HANDLE output_mutex;
    tty *ttyp;
    fhandler_pty_master *master;
  };
私有:
  整数 pktmode;			// non-zero if pty in a packet mode.
  HANDLE master_ctl;		// Control socket for handle duplication
  cygthread *master_thread;	// Master control thread
  HANDLE from_master_nat, to_master_nat, from_slave_nat, to_slave_nat;
  HANDLE echo_r, echo_w;
  DWORD dwProcessId;		// Owner of master handles
  HANDLE to_master, from_master;
  cygthread *master_fwd_thread;	// Master forwarding thread
  HANDLE thread_param_copied_event;
  HANDLE helper_goodbye;
  HANDLE helper_h_process;
  HANDLE h_pcon_in_dupped;
  DWORD nat_pipe_owner_pid_dupped;

公开:
  HANDLE get_echo_handle () 常量 { 返回 echo_r; }
  /* Constructor */
  fhandler_pty_master (整数, dev_t via = 0);

  静态 DWORD pty_master_thread (常量 master_thread_param_t *p);
  静态 DWORD pty_master_fwd_thread (常量 master_fwd_thread_param_t *p);
  整数 process_slave_output (字符 *buf, size_t len, 整数 pktmode_on);
  空 doecho (常量 空 *str, DWORD len);
  整数 accept_input ();
  整数 open (整数 flags, mode_t mode = 0);
  布尔类型 open_setup (整数 flags);
  ssize_t write (常量 空 *ptr, size_t len);
  空 read (空 *ptr, size_t& len);
  整数 close (整数 flag = -1);
  空 cleanup ();

  整数 tcsetattr (整数 a, 常量 结构体 termios *t);
  整数 tcgetattr (结构体 termios *t);
  整数 tcflush (整数);
  整数 ioctl (无符号 整数 cmd, 空 *);

  整数 ptsname_r (字符 *, size_t);

  布尔类型 hit_eof ();
  布尔类型 setup ();
  整数 dup (fhandler_base *, 整数);
  空 fixup_after_fork (HANDLE parent);
  空 fixup_after_exec ();
  整数 tcgetpgrp ();
  空 flush_to_slave ();
  空 discard_input ();
  空 acquire_input_mutex_if_necessary (DWORD ms)
  {
    WaitForSingleObject (input_mutex, ms);
  }
  空 release_input_mutex_if_necessary (空)
  {
    ReleaseMutex (input_mutex);
  }

  fhandler_pty_master (空 *) {}

  空 copy_from (fhandler_base *x)
  {
    pc.free_strings ();
    dev_t via = 这个->dev_referred_via; /* Do not copy dev_referred_via */
    *这个 = *重新解释转换<fhandler_pty_master *> (x);
    这个->dev_referred_via = via;
    _copy_from_reset_helper ();
  }

  fhandler_pty_master *clone (cygheap_types malloc_type = HEAP_FHANDLER)
  {
    空 *ptr = (空 *) ccalloc (malloc_type, 1, 大小 (fhandler_pty_master));
    fhandler_pty_master *fh = 新建 (ptr) fhandler_pty_master (ptr);
    fh->copy_from (这个);
    返回 fh;
  }
  空 get_master_thread_param (master_thread_param_t *p);
  空 get_master_fwd_thread_param (master_fwd_thread_param_t *p);
  布尔类型 need_send_ctrl_c_event ();
  空 apply_line_edit_to_transferred_input ();
  line_edit_status line_edit_maybe (常量 字符 *p, size_t len, termios&,
				    ssize_t *n);
};

类 fhandler_dev_null: 公开 fhandler_base
{
 公开:
  fhandler_dev_null ();

  select_record *select_read (select_stuff *);
  select_record *select_write (select_stuff *);
  select_record *select_except (select_stuff *);

  fhandler_dev_null (空 *) {}

  空 copy_from (fhandler_base *x)
  {
    pc.free_strings ();
    *这个 = *重新解释转换<fhandler_dev_null *> (x);
    _copy_from_reset_helper ();
  }

  fhandler_dev_null *clone (cygheap_types malloc_type = HEAP_FHANDLER)
  {
    空 *ptr = (空 *) ccalloc (malloc_type, 1, 大小 (fhandler_dev_null));
    fhandler_dev_null *fh = 新建 (ptr) fhandler_dev_null (ptr);
    fh->copy_from (这个);
    返回 fh;
  }

  ssize_t write (常量 空 *ptr, size_t len);
};

类 fhandler_dev_zero: 公开 fhandler_base
{
 公开:
  fhandler_dev_zero ();
  ssize_t write (常量 空 *ptr, size_t len);
  空 read (空 *ptr, size_t& len);
  off_t lseek (off_t, 整数) { 返回 0; }

  虚函数 HANDLE mmap (caddr_t *addr, size_t len, 整数 prot,
		       整数 flags, off_t off);
  虚函数 整数 munmap (HANDLE h, caddr_t addr, size_t len);
  虚函数 整数 msync (HANDLE h, caddr_t addr, size_t len, 整数 flags);
  虚函数 布尔类型 fixup_mmap_after_fork (HANDLE h, 整数 prot, 整数 flags,
				      off_t offset, SIZE_T size,
				      空 *address);

  fhandler_dev_zero (空 *) {}

  空 copy_from (fhandler_base *x)
  {
    pc.free_strings ();
    *这个 = *重新解释转换<fhandler_dev_zero *> (x);
    _copy_from_reset_helper ();
  }

  fhandler_dev_zero *clone (cygheap_types malloc_type = HEAP_FHANDLER)
  {
    空 *ptr = (空 *) ccalloc (malloc_type, 1, 大小 (fhandler_dev_zero));
    fhandler_dev_zero *fh = 新建 (ptr) fhandler_dev_zero (ptr);
    fh->copy_from (这个);
    返回 fh;
  }
};

类 fhandler_dev_random: 公开 fhandler_base
{
 保护:
  uint32_t pseudo;

  整数 pseudo_write (常量 空 *ptr, size_t len);
  整数 pseudo_read (空 *ptr, size_t len);

 公开:
  ssize_t write (常量 空 *ptr, size_t len);
  空 read (空 *ptr, size_t& len);
  off_t lseek (off_t, 整数) { 返回 0; }

  fhandler_dev_random () : fhandler_base () {}
  fhandler_dev_random (空 *) {}

  空 copy_from (fhandler_base *x)
  {
    pc.free_strings ();
    *这个 = *重新解释转换<fhandler_dev_random *> (x);
    _copy_from_reset_helper ();
  }

  fhandler_dev_random *clone (cygheap_types malloc_type = HEAP_FHANDLER)
  {
    空 *ptr = (空 *) ccalloc (malloc_type, 1, 大小 (fhandler_dev_random));
    fhandler_dev_random *fh = 新建 (ptr) fhandler_dev_random (ptr);
    fh->copy_from (这个);
    返回 fh;
  }
};

类 fhandler_dev_clipboard: 公开 fhandler_base
{
  UINT cygnativeformat;
  off_t pos;
  空 *membuffer;
  size_t msize;
  整数 set_clipboard (常量 空 *buf, size_t len);

 公开:
  fhandler_dev_clipboard ();
  整数 is_windows () { 返回 1; }
  整数 fstat (结构体 stat *buf);
  ssize_t write (常量 空 *ptr, size_t len);
  空 read (空 *ptr, size_t& len);
  off_t lseek (off_t offset, 整数 whence);
  整数 close (整数 flag = -1);

  整数 dup (fhandler_base *child, 整数);
  空 fixup_after_exec ();

  fhandler_dev_clipboard (空 *) {}

  空 copy_from (fhandler_base *x)
  {
    pc.free_strings ();
    *这个 = *重新解释转换<fhandler_dev_clipboard *> (x);
    _copy_from_reset_helper ();
  }

  fhandler_dev_clipboard *clone (cygheap_types malloc_type = HEAP_FHANDLER)
  {
    空 *ptr = (空 *) ccalloc (malloc_type, 1, 大小 (fhandler_dev_clipboard));
    fhandler_dev_clipboard *fh = 新建 (ptr) fhandler_dev_clipboard (ptr);
    fh->copy_from (这个);
    返回 fh;
  }
};

类 fhandler_windows: 公开 fhandler_base
{
 私有:
  HWND hWnd_;	// the window whose messages are to be retrieved by read() call
  整数 method_;  // write method (Post or Send)
 公开:
  fhandler_windows ();
  整数 is_windows () { 返回 1; }
  HWND get_hwnd () { 返回 hWnd_; }
  整数 open (整数 flags, mode_t mode = 0);
  ssize_t write (常量 空 *ptr, size_t len);
  空 read (空 *ptr, size_t& len);
  整数 ioctl (无符号 整数 cmd, 空 *);
  off_t lseek (off_t, 整数) { 返回 0; }
  整数 close (整数 flag = -1) { 返回 0; }

  select_record *select_read (select_stuff *);
  select_record *select_write (select_stuff *);
  select_record *select_except (select_stuff *);

  fhandler_windows (空 *) {}

  空 copy_from (fhandler_base *x)
  {
    pc.free_strings ();
    *这个 = *重新解释转换<fhandler_windows *> (x);
    _copy_from_reset_helper ();
  }

  fhandler_windows *clone (cygheap_types malloc_type = HEAP_FHANDLER)
  {
    空 *ptr = (空 *) ccalloc (malloc_type, 1, 大小 (fhandler_windows));
    fhandler_windows *fh = 新建 (ptr) fhandler_windows (ptr);
    fh->copy_from (这个);
    返回 fh;
  }
};

类 fhandler_dev_mixer: 公开 fhandler_base
{
 私有:
  整数 rec_source;
 公开:
  fhandler_dev_mixer () {}
  整数 open (整数, mode_t mode = 0);
  ssize_t write (常量 空 *, size_t);
  空 read (空 *, size_t&);
  整数 ioctl (无符号 整数, 空 *);

  fhandler_dev_mixer (空 *) {}

  空 copy_from (fhandler_base *x)
  {
    pc.free_strings ();
    *这个 = *重新解释转换<fhandler_dev_mixer *> (x);
    _copy_from_reset_helper ();
  }

  fhandler_dev_mixer *clone (cygheap_types malloc_type = HEAP_FHANDLER)
  {
    空 *ptr = (空 *) ccalloc (malloc_type, 1, 大小 (fhandler_dev_mixer));
    fhandler_dev_mixer *fh = 新建 (ptr) fhandler_dev_mixer (ptr);
    fh->copy_from (这个);
    返回 fh;
  }
};

类 fhandler_dev_dsp: 公开 fhandler_base
{
 公开:
  类 Audio;
  类 Audio_out;
  类 Audio_in;
 私有:
  整数 audioformat_;
  整数 audiofreq_;
  整数 audiobits_;
  整数 audiochannels_;
  Audio_out *audio_out_;
  Audio_in  *audio_in_;
  布尔类型 being_closed;
  布尔类型 fragment_has_been_set;
  整数 fragstotal_;
  整数 fragsize_;
 公开:
  fhandler_dev_dsp ();
  fhandler_dev_dsp *base () 常量 {返回 (fhandler_dev_dsp *)archetype;}

  整数 open (整数, mode_t mode = 0);
  ssize_t write (常量 空 *, size_t);
  空 read (空 *, size_t&);
  整数 ioctl (无符号 整数, 空 *);
  整数 fcntl (整数 cmd, intptr_t);
  整数 close (整数 flag = -1);
  空 fixup_after_fork (HANDLE);
  空 fixup_after_exec ();
  布尔类型 open_setup (整数);

 私有:
  ssize_t _write (常量 空 *, size_t, fhandler_dev_dsp *);
  空 _read (空 *, size_t&, fhandler_dev_dsp *);
  整数 _ioctl (无符号 整数, 空 *, fhandler_dev_dsp *);
  整数 _fcntl (整数 cmd, intptr_t);
  空 _fixup_after_fork (HANDLE);
  空 _fixup_after_exec ();

  空 close_audio_in ();
  空 close_audio_out (布尔类型 = 假);

  布尔类型 _read_ready();
  布尔类型 _write_ready();

 公开:
  布尔类型 use_archetype () 常量 {返回 真;}

  fhandler_dev_dsp (空 *) {}

  空 copy_from (fhandler_base *x)
  {
    pc.free_strings ();
    *这个 = *重新解释转换<fhandler_dev_dsp *> (x);
    _copy_from_reset_helper ();
  }

  fhandler_dev_dsp *clone (cygheap_types malloc_type = HEAP_FHANDLER)
  {
    空 *ptr = (空 *) ccalloc (malloc_type, 1, 大小 (fhandler_dev_dsp));
    fhandler_dev_dsp *fh = 新建 (ptr) fhandler_dev_dsp (ptr);
    fh->copy_from (这个);
    返回 fh;
  }

  /* select.cc */
  select_record *select_read (select_stuff *);
  select_record *select_write (select_stuff *);
  select_record *select_except (select_stuff *);

  布尔类型 read_ready ();
  布尔类型 write_ready ();
  布尔类型 is_closed () { 返回 being_closed; };
};

类 fhandler_virtual : 公开 fhandler_base
{
 保护:
  字符 *filebuf;
  off_t filesize;
  off_t position;
  布尔类型 diropen;

 公开:

  fhandler_virtual ();
  虚函数 ~fhandler_virtual();

  虚函数 virtual_ftype_t exists();
  DIR *opendir (整数 fd);
  长整型 telldir (DIR *);
  空 seekdir (DIR *, 长整型);
  空 rewinddir (DIR *);
  整数 closedir (DIR *);
  ssize_t write (常量 空 *ptr, size_t len);
  空 read (空 *ptr, size_t& len);
  off_t lseek (off_t, 整数);
  整数 dup (fhandler_base *child, 整数);
  整数 open (整数 flags, mode_t mode = 0);
  整数 close (整数 flag = -1);
  整数 fstatvfs (结构体 statvfs *buf);
  整数 fchmod (mode_t mode);
  整数 fchown (uid_t uid, gid_t gid);
  整数 facl (整数, 整数, 结构体 acl *);
  虚函数 布尔类型 fill_filebuf ();
  字符 *get_filebuf () { 返回 filebuf; }
  空 fixup_after_exec ();

  fhandler_virtual (空 *) {}

  整数 &fileid () { 返回 pc.virt_fileid (); }

  虚函数 空 copy_from (fhandler_base *x)
  {
    pc.free_strings ();
    *这个 = *重新解释转换<fhandler_virtual *> (x);
    _copy_from_reset_helper ();
  }

  虚函数 fhandler_virtual *clone (cygheap_types malloc_type = HEAP_FHANDLER)
  {
    空 *ptr = (空 *) ccalloc (malloc_type, 1, 大小 (fhandler_virtual));
    fhandler_virtual *fh = 新建 (ptr) fhandler_virtual (ptr);
    fh->copy_from (这个);
    返回 fh;
  }
};

类 fhandler_proc: 公开 fhandler_virtual
{
 公开:
  fhandler_proc ();
  virtual_ftype_t exists();
  DIR *opendir (整数 fd);
  整数 closedir (DIR *);
  整数 readdir (DIR *, dirent *);
  静态 fh_devices get_proc_fhandler (常量 字符 *path);

  整数 open (整数 flags, mode_t mode = 0);
  整数 fstat (结构体 stat *buf);
  布尔类型 fill_filebuf ();

  fhandler_proc (空 *) {}

  虚函数 空 copy_from (fhandler_base *x)
  {
    pc.free_strings ();
    *这个 = *重新解释转换<fhandler_proc *> (x);
    _copy_from_reset_helper ();
  }

  虚函数 fhandler_proc *clone (cygheap_types malloc_type = HEAP_FHANDLER)
  {
    空 *ptr = (空 *) ccalloc (malloc_type, 1, 大小 (fhandler_proc));
    fhandler_proc *fh = 新建 (ptr) fhandler_proc (ptr);
    fh->copy_from (这个);
    返回 fh;
  }
};

类 fhandler_procsys: 公开 fhandler_virtual
{
 公开:
  fhandler_procsys ();
  virtual_ftype_t exists(结构体 stat *buf);
  virtual_ftype_t exists();
  DIR *opendir (整数 fd);
  整数 readdir (DIR *, dirent *);
  长整型 telldir (DIR *);
  空 seekdir (DIR *, 长整型);
  整数 closedir (DIR *);
  整数 open (整数 flags, mode_t mode = 0);
  整数 close (整数 flag = -1);
  空 read (空 *ptr, size_t& len);
  ssize_t write (常量 空 *ptr, size_t len);
  整数 fstat (结构体 stat *buf);
  布尔类型 fill_filebuf ();

  fhandler_procsys (空 *) {}

  空 copy_from (fhandler_base *x)
  {
    pc.free_strings ();
    *这个 = *重新解释转换<fhandler_procsys *> (x);
    _copy_from_reset_helper ();
  }

  fhandler_procsys *clone (cygheap_types malloc_type = HEAP_FHANDLER)
  {
    空 *ptr = (空 *) ccalloc (malloc_type, 1, 大小 (fhandler_procsys));
    fhandler_procsys *fh = 新建 (ptr) fhandler_procsys (ptr);
    fh->copy_from (这个);
    返回 fh;
  }
};

类 fhandler_procsysvipc: 公开 fhandler_proc
{
  pid_t pid;
 公开:
  fhandler_procsysvipc ();
  virtual_ftype_t exists();
  整数 readdir (DIR *, dirent *);
  整数 open (整数 flags, mode_t mode = 0);
  整数 fstat (结构体 stat *buf);
  布尔类型 fill_filebuf ();

  fhandler_procsysvipc (空 *) {}

  空 copy_from (fhandler_base *x)
  {
    pc.free_strings ();
    *这个 = *重新解释转换<fhandler_procsysvipc *> (x);
    _copy_from_reset_helper ();
  }

  fhandler_procsysvipc *clone (cygheap_types malloc_type = HEAP_FHANDLER)
  {
    空 *ptr = (空 *) ccalloc (malloc_type, 1, 大小 (fhandler_procsysvipc));
    fhandler_procsysvipc *fh = 新建 (ptr) fhandler_procsysvipc (ptr);
    fh->copy_from (这个);
    返回 fh;
  }
};

类 fhandler_netdrive: 公开 fhandler_virtual
{
 公开:
  fhandler_netdrive ();
  virtual_ftype_t exists();
  DIR *opendir (整数);
  整数 readdir (DIR *, dirent *);
  空 seekdir (DIR *, 长整型);
  空 rewinddir (DIR *);
  整数 closedir (DIR *);
  整数 open (整数 flags, mode_t mode = 0);
  整数 close (整数 flag = -1);
  整数 fstat (结构体 stat *buf);

  fhandler_netdrive (空 *) {}

  空 copy_from (fhandler_base *x)
  {
    pc.free_strings ();
    *这个 = *重新解释转换<fhandler_netdrive *> (x);
    _copy_from_reset_helper ();
  }

  fhandler_netdrive *clone (cygheap_types malloc_type = HEAP_FHANDLER)
  {
    空 *ptr = (空 *) ccalloc (malloc_type, 1, 大小 (fhandler_netdrive));
    fhandler_netdrive *fh = 新建 (ptr) fhandler_netdrive (ptr);
    fh->copy_from (这个);
    返回 fh;
  }
};

类 fhandler_registry: 公开 fhandler_proc
{
 私有:
  宽字符 *value_name;
  DWORD wow64;
  整数 prefix_len;
 公开:
  fhandler_registry ();
  空 set_name (path_conv &pc);
  virtual_ftype_t exists();
  DIR *opendir (整数 fd);
  整数 readdir (DIR *, dirent *);
  长整型 telldir (DIR *);
  空 seekdir (DIR *, 长整型);
  空 rewinddir (DIR *);
  整数 closedir (DIR *);

  整数 open (整数 flags, mode_t mode = 0);
  整数 fstat (结构体 stat *buf);
  布尔类型 fill_filebuf ();
  整数 close (整数 flag = -1);
  整数 dup (fhandler_base *child, 整数);

  fhandler_registry (空 *) {}

  空 copy_from (fhandler_base *x)
  {
    pc.free_strings ();
    *这个 = *重新解释转换<fhandler_registry *> (x);
    _copy_from_reset_helper ();
  }

  fhandler_registry *clone (cygheap_types malloc_type = HEAP_FHANDLER)
  {
    空 *ptr = (空 *) ccalloc (malloc_type, 1, 大小 (fhandler_registry));
    fhandler_registry *fh = 新建 (ptr) fhandler_registry (ptr);
    fh->copy_from (这个);
    返回 fh;
  }
};

类 pinfo;
类 fhandler_process: 公开 fhandler_proc
{
 保护:
  pid_t pid;
  virtual_ftype_t fd_type;
 公开:
  fhandler_process ();
  virtual_ftype_t exists();
  DIR *opendir (整数 fd);
  整数 closedir (DIR *);
  整数 readdir (DIR *, dirent *);
  整数 open (整数 flags, mode_t mode = 0);
  整数 fstat (结构体 stat *buf);
  布尔类型 fill_filebuf ();

  fhandler_process (空 *) {}

  空 copy_from (fhandler_base *x)
  {
    pc.free_strings ();
    *这个 = *重新解释转换<fhandler_process *> (x);
    _copy_from_reset_helper ();
  }

  fhandler_process *clone (cygheap_types malloc_type = HEAP_FHANDLER)
  {
    空 *ptr = (空 *) ccalloc (malloc_type, 1, 大小 (fhandler_process));
    fhandler_process *fh = 新建 (ptr) fhandler_process (ptr);
    fh->copy_from (这个);
    返回 fh;
  }
};

类 fhandler_process_fd : 公开 fhandler_process
{
  fhandler_base *fetch_fh (HANDLE &, uint32_t);

 公开:
  fhandler_process_fd () : fhandler_process () {}
  fhandler_process_fd (空 *) {}

  虚函数 fhandler_base *fd_reopen (整数, mode_t);
  整数 fstat (结构体 stat *buf);
  虚函数 整数 link (常量 字符 *);

  空 copy_from (fhandler_base *x)
  {
    pc.free_strings ();
    *这个 = *重新解释转换<fhandler_process_fd *> (x);
    _copy_from_reset_helper ();
  }

  fhandler_process_fd *clone (cygheap_types malloc_type = HEAP_FHANDLER)
  {
    空 *ptr = (空 *) ccalloc (malloc_type, 1, 大小 (fhandler_process_fd));
    fhandler_process_fd *fh = 新建 (ptr) fhandler_process_fd (ptr);
    fh->copy_from (这个);
    返回 fh;
  }
};

类 fhandler_procnet: 公开 fhandler_proc
{
  pid_t pid;
 公开:
  fhandler_procnet ();
  fhandler_procnet (空 *) {}
  virtual_ftype_t exists();
  整数 readdir (DIR *, dirent *);
  整数 open (整数 flags, mode_t mode = 0);
  整数 fstat (结构体 stat *buf);
  布尔类型 fill_filebuf ();

  空 copy_from (fhandler_base *x)
  {
    pc.free_strings ();
    *这个 = *重新解释转换<fhandler_procnet *> (x);
    _copy_from_reset_helper ();
  }

  fhandler_procnet *clone (cygheap_types malloc_type = HEAP_FHANDLER)
  {
    空 *ptr = (空 *) ccalloc (malloc_type, 1, 大小 (fhandler_procnet));
    fhandler_procnet *fh = 新建 (ptr) fhandler_procnet (ptr);
    fh->copy_from (这个);
    返回 fh;
  }
};

类 fhandler_dev_disk: 公开 fhandler_virtual
{
公开:
  枚举 dev_disk_location {
    unknown_loc, invalid_loc, disk_dir,
    /* Keep these in sync with dev_disk.cc:by_dir_names array: */
    disk_by_drive, disk_by_id, disk_by_label,
    disk_by_partuuid, disk_by_uuid, disk_by_voluuid
  };

私有:
  dev_disk_location loc;
  布尔类型 loc_is_link;

  空 init_dev_disk ();
  空 ensure_inited ()
  {
    如果 (loc == unknown_loc)
      init_dev_disk ();
  }

  整数 drive_from_id;
  整数 part_from_id;

 公开:
  fhandler_dev_disk ();
  fhandler_dev_disk (空 *) {}
  virtual_ftype_t exists();
  DIR *opendir (整数 fd);
  整数 closedir (DIR *);
  整数 readdir (DIR *, dirent *);
  整数 open (整数 flags, mode_t mode = 0);
  整数 fstat (结构体 stat *buf);
  布尔类型 fill_filebuf ();

  空 copy_from (fhandler_base *x)
  {
    pc.free_strings ();
    *这个 = *重新解释转换<fhandler_dev_disk *> (x);
    _copy_from_reset_helper ();
  }

  fhandler_dev_disk *clone (cygheap_types malloc_type = HEAP_FHANDLER)
  {
    空 *ptr = (空 *) ccalloc (malloc_type, 1, 大小 (fhandler_dev_disk));
    fhandler_dev_disk *fh = 新建 (ptr) fhandler_dev_disk (ptr);
    fh->copy_from (这个);
    返回 fh;
  }
};

类 fhandler_dev_fd: 公开 fhandler_virtual
{
 公开:
  fhandler_dev_fd ();
  virtual_ftype_t exists();

  整数 fstat (结构体 stat *buf);
  布尔类型 fill_filebuf ();

  fhandler_dev_fd (空 *) {}

  虚函数 空 copy_from (fhandler_base *x)
  {
    pc.free_strings ();
    *这个 = *重新解释转换<fhandler_dev_fd *> (x);
    _copy_from_reset_helper ();
  }

  虚函数 fhandler_dev_fd *clone (cygheap_types malloc_type = HEAP_FHANDLER)
  {
    空 *ptr = (空 *) ccalloc (malloc_type, 1, 大小 (fhandler_dev_fd));
    fhandler_dev_fd *fh = 新建 (ptr) fhandler_dev_fd (ptr);
    fh->copy_from (这个);
    返回 fh;
  }
};

类 fhandler_signalfd : 公开 fhandler_base
{
  sigset_t sigset;

 公开:
  fhandler_signalfd ();
  fhandler_signalfd (空 *) {}

  fhandler_signalfd *is_signalfd () { 返回 这个; }

  字符 *get_proc_fd_name (字符 *buf);

  整数 signalfd (常量 sigset_t *mask, 整数 flags);
  整数 fstat (结构体 stat *buf);
  空 read (空 *ptr, size_t& len);
  ssize_t write (常量 空 *, size_t);

  整数 poll ();
  内联 sigset_t get_sigset () 常量 { 返回 sigset; }

  select_record *select_read (select_stuff *);
  select_record *select_write (select_stuff *);
  select_record *select_except (select_stuff *);

  空 copy_from (fhandler_base *x)
  {
    pc.free_strings ();
    *这个 = *重新解释转换<fhandler_signalfd *> (x);
    _copy_from_reset_helper ();
  }

  fhandler_signalfd *clone (cygheap_types malloc_type = HEAP_FHANDLER)
  {
    空 *ptr = (空 *) ccalloc (malloc_type, 1, 大小 (fhandler_signalfd));
    fhandler_signalfd *fh = 新建 (ptr) fhandler_signalfd (ptr);
    fh->copy_from (这个);
    返回 fh;
  }
};

类 fhandler_timerfd : 公开 fhandler_base
{
  timer_t timerid;

 公开:
  fhandler_timerfd ();
  fhandler_timerfd (空 *) {}
  ~fhandler_timerfd () {}

  fhandler_timerfd *is_timerfd () { 返回 这个; }

  字符 *get_proc_fd_name (字符 *buf);

  整数 timerfd (clockid_t clock_id, 整数 flags);
  整数 settime (整数 flags, 常量 结构体 itimerspec *value,
	       结构体 itimerspec *ovalue);
  整数 gettime (结构体 itimerspec *ovalue);

  整数 fstat (结构体 stat *buf);
  空 read (空 *ptr, size_t& len);
  ssize_t write (常量 空 *, size_t);
  整数 dup (fhandler_base *child, 整数);
  整数 ioctl (无符号 整数, 空 *);
  整数 close (整数 flag = -1);

  HANDLE get_timerfd_handle ();

  空 fixup_after_fork (HANDLE);
  空 fixup_after_exec ();

  select_record *select_read (select_stuff *);
  select_record *select_write (select_stuff *);
  select_record *select_except (select_stuff *);

  空 copy_from (fhandler_base *x)
  {
    pc.free_strings ();
    *这个 = *重新解释转换<fhandler_timerfd *> (x);
    _copy_from_reset_helper ();
  }

  fhandler_timerfd *clone (cygheap_types malloc_type = HEAP_FHANDLER)
  {
    空 *ptr = (空 *) ccalloc (malloc_type, 1, 大小 (fhandler_timerfd));
    fhandler_timerfd *fh = 新建 (ptr) fhandler_timerfd (ptr);
    fh->copy_from (这个);
    返回 fh;
  }
};

类 fhandler_mqueue: 公开 fhandler_disk_file
{
  结构体 mq_info mqi;
  /* Duplicate filebuf usage of fhandler_virtual */
  字符 *filebuf;
  off_t filesize;
  off_t position;

  布尔类型 valid_path ();

  结构体 mq_info *_mqinfo (SIZE_T, mode_t, 整数, 布尔类型);

  结构体 mq_info *mqinfo_create (结构体 mq_attr *, mode_t, 整数);
  结构体 mq_info *mqinfo_open (整数);
  空 mq_open_finish (布尔类型, 布尔类型);

  整数 _dup (HANDLE, fhandler_mqueue *);

  布尔类型 fill_filebuf ();

  整数 mutex_lock (HANDLE, 布尔类型);
  整数 mutex_unlock (HANDLE);
  整数 cond_timedwait (HANDLE, HANDLE, 常量 结构体 timespec *);
  空 cond_signal (HANDLE);

公开:
  fhandler_mqueue ();
  fhandler_mqueue (空 *) {}
  ~fhandler_mqueue ();

  fhandler_mqueue *is_mqueue () { 返回 这个; }

  字符 *get_proc_fd_name (字符 *);

  整数 open (整数, mode_t);
  整数 mq_open (整数, mode_t, 结构体 mq_attr *);
  整数 mq_getattr (结构体 mq_attr *);
  整数 mq_setattr (常量 结构体 mq_attr *, 结构体 mq_attr *);
  整数 mq_notify (常量 结构体 sigevent *);
  整数 mq_timedsend (常量 字符 *, size_t, 无符号 整数,
		    常量 结构体 timespec *);
  ssize_t mq_timedrecv (字符 *, size_t, 无符号 整数 *,
			常量 结构体 timespec *);

  结构体 mq_info *mqinfo () { 返回 &mqi; }

  空 fixup_after_fork (HANDLE);

#define NO_IMPL		{ set_errno (EPERM); return -1; }

  ssize_t fgetxattr (常量 字符 *, 空 *, size_t) NO_IMPL;
  整数 fsetxattr (常量 字符 *, 常量 空 *, size_t, 整数) NO_IMPL;
  整数 fadvise (off_t, off_t, 整数) NO_IMPL;
  整数 fallocate (整数, off_t, off_t) NO_IMPL;
  整数 link (常量 字符 *) NO_IMPL;
  整数 mkdir (mode_t) NO_IMPL;
  ssize_t pread (空 *, size_t, off_t, 空 *aio = NULL) NO_IMPL;
  ssize_t pwrite (空 *, size_t, off_t, 空 *aio = NULL) NO_IMPL;
  整数 lock (整数, 结构体 flock *) NO_IMPL;
  整数 mand_lock (整数, 结构体 flock *) NO_IMPL;
  空 read (空 *, size_t&);
  off_t lseek (off_t, 整数);
  整数 fstat (结构体 stat *);
  整数 dup (fhandler_base *, 整数);
  整数 fcntl (整数 cmd, intptr_t);
  整数 ioctl (无符号 整数, 空 *);
  整数 close (整数 flag = -1);

  空 copy_from (fhandler_base *x)
  {
    pc.free_strings ();
    *这个 = *重新解释转换<fhandler_mqueue *> (x);
    _copy_from_reset_helper ();
  }

  fhandler_mqueue *clone (cygheap_types malloc_type = HEAP_FHANDLER)
  {
    空 *ptr = (空 *) ccalloc (malloc_type, 1, 大小 (fhandler_mqueue));
    fhandler_mqueue *fh = 新建 (ptr) fhandler_mqueue (ptr);
    fh->copy_from (这个);
    返回 fh;
  }
};

结构体 fhandler_nodevice: 公开 fhandler_base
{
  fhandler_nodevice ();
  整数 open (整数 flags, mode_t mode = 0);
};

#define report_tty_counts(fh, call, use_op) \
  termios_printf ("%s %s, %susecount %d",\
		  fh->ttyname (), call,\
		  use_op, ((fhandler_pty_slave *) (fh->archetype ?: fh))->usecount);

类型定义 联合体
{
  字符 __base[大小 (fhandler_base)];
  字符 __console[大小 (fhandler_console)];
  字符 __dev[大小 (fhandler_dev)];
  字符 __cygdrive[大小 (fhandler_cygdrive)];
  字符 __dev_clipboard[大小 (fhandler_dev_clipboard)];
  字符 __dev_dsp[大小 (fhandler_dev_dsp)];
  字符 __dev_floppy[大小 (fhandler_dev_floppy)];
  字符 __dev_null[大小 (fhandler_dev_null)];
  字符 __dev_random[大小 (fhandler_dev_random)];
  字符 __dev_raw[大小 (fhandler_dev_raw)];
  字符 __dev_tape[大小 (fhandler_dev_tape)];
  字符 __dev_zero[大小 (fhandler_dev_zero)];
  字符 __dev_disk[大小 (fhandler_dev_disk)];
  字符 __dev_fd[大小 (fhandler_dev_fd)];
  字符 __disk_file[大小 (fhandler_disk_file)];
  字符 __fifo[大小 (fhandler_fifo)];
  字符 __netdrive[大小 (fhandler_netdrive)];
  字符 __nodevice[大小 (fhandler_nodevice)];
  字符 __pipe[大小 (fhandler_pipe)];
  字符 __proc[大小 (fhandler_proc)];
  字符 __process[大小 (fhandler_process)];
  字符 __process_fd[大小 (fhandler_process_fd)];
  字符 __procnet[大小 (fhandler_procnet)];
  字符 __procsys[大小 (fhandler_procsys)];
  字符 __procsysvipc[大小 (fhandler_procsysvipc)];
  字符 __pty_master[大小 (fhandler_pty_master)];
  字符 __registry[大小 (fhandler_registry)];
  字符 __serial[大小 (fhandler_serial)];
  字符 __signalfd[大小 (fhandler_signalfd)];
  字符 __timerfd[大小 (fhandler_timerfd)];
  字符 __mqueue[大小 (fhandler_mqueue)];
  字符 __socket_inet[大小 (fhandler_socket_inet)];
  字符 __socket_local[大小 (fhandler_socket_local)];
#ifdef __WITH_AF_UNIX
  字符 __socket_unix[大小 (fhandler_socket_unix)];
#endif /* __WITH_AF_UNIX */
  字符 __termios[大小 (fhandler_termios)];
  字符 __pty_common[大小 (fhandler_pty_common)];
  字符 __pty_slave[大小 (fhandler_pty_slave)];
  字符 __virtual[大小 (fhandler_virtual)];
  字符 __windows[大小 (fhandler_windows)];
} fhandler_union;
