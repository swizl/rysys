/* path.h: path data structures

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "devices.h"
#include "mount.h"
#include "cygheap_malloc.h"
#include "nfs.h"

#include <sys/mount.h>
#include <sys/ioctl.h>
#include <fcntl.h>
#include <alloca.h>

外部 内联 布尔类型
has_attribute (DWORD attributes, DWORD attribs_to_test)
{
  返回 attributes != INVALID_FILE_ATTRIBUTES
	 && (attributes & attribs_to_test);
}

外部 内联 布尔类型
isoffline (DWORD attributes)
{
  返回 has_attribute (attributes, FILE_ATTRIBUTE_OFFLINE
				    | FILE_ATTRIBUTE_RECALL_ON_OPEN
				    | FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS);
}

枚举 executable_states
{
  is_executable,
  dont_care_if_executable,
  not_executable = dont_care_if_executable,
  dont_know_if_executable
};

结构体 suffix_info
{
  常量 字符 *name;
  suffix_info (常量 字符 *s): name (s) {}
};

外部 suffix_info stat_suffixes[];

/* DO NOT copy any of these files into the same set of flags as the
   below path_types.  Ever. */
枚举 pathconv_arg
{
  PC_SYM_FOLLOW		 = _BIT ( 0),	/* follow symlinks */
  PC_SYM_NOFOLLOW	 = _BIT ( 1),	/* don't follow symlinks (but honor
					   trailing slashes) */
  PC_SYM_NOFOLLOW_REP	 = _BIT ( 2),	/* don't follow dir reparse point */
  PC_SYM_CONTENTS	 = _BIT ( 3),	/* don't follow, return content only */
  PC_NOFULL		 = _BIT ( 4),	/* keep relative path */
  PC_NULLEMPTY		 = _BIT ( 5),	/* empty path is no error */
  PC_NONULLEMPTY	 = _BIT ( 6),	/* override PC_NULLEMPTY default */
  PC_POSIX		 = _BIT ( 7),	/* return normalized posix path */
  PC_OPEN		 = _BIT ( 9),	/* use open semantics */
  PC_CTTY		 = _BIT (10),	/* could later be used as ctty */
  PC_SYM_NOFOLLOW_PROCFD = _BIT (11),	/* allow /proc/PID/fd redirection */
  PC_KEEP_HANDLE	 = _BIT (12),	/* keep handle for later stat calls */
  PC_NO_ACCESS_CHECK	 = _BIT (13),	/* helper flag for error check */
  PC_SYM_NOFOLLOW_DIR	 = _BIT (14),	/* don't follow a trailing slash */
  PC_DONT_USE		 = _BIT (31)	/* conversion to signed happens. */
};

枚举 path_types
{
  PATH_CTTY		= _BIT ( 0),	/* could later be used as ctty */
  PATH_OPEN		= _BIT ( 1),	/* use open semantics */
  PATH_LNK		= _BIT ( 2),	/* *.lnk-type symlink */
  PATH_REP		= _BIT ( 3),	/* reparse point known to Cygwin */
  PATH_SYMLINK		= _BIT ( 4),	/* symlink understood by Cygwin */
  PATH_SOCKET		= _BIT ( 5),	/* AF_UNIX socket file */
  PATH_RESOLVE_PROCFD	= _BIT ( 6),	/* fd symlink via /proc */
  PATH_REP_NOAPI	= _BIT ( 7),	/* rep. point unknown to WinAPI */
  PATH_APPEXECLINK	= _BIT ( 8),	/* rep. point app execution alias */
  PATH_DONT_USE		= _BIT (31)	/* conversion to signed happens. */
};

枚举 fetch_fh_flags
{
  FFH_LINKAT	= (1 <<  0),
};

NTSTATUS file_get_fai (HANDLE, PFILE_ALL_INFORMATION);
整数 check_reparse_point_target (HANDLE, 布尔类型, PREPARSE_DATA_BUFFER,
				PUNICODE_STRING);

类 symlink_info;

类 path_conv_handle
{
  HANDLE      hdl;
  联合体 {
    FILE_ALL_INFORMATION _fai;
    /* For NFS. */
    fattr3 _fattr3;
  } attribs;
公开:
  path_conv_handle () : hdl (NULL) {}
  内联 空 set (HANDLE h) { hdl = h; }
  内联 空 close ()
  {
    如果 (hdl)
      CloseHandle (hdl);
    set (NULL);
  }
  内联 空 dup (常量 path_conv_handle &pch)
  {
    如果 (pch.handle ()
	&& !DuplicateHandle (GetCurrentProcess (), pch.handle (),
			     GetCurrentProcess (), &hdl,
			     0, TRUE, DUPLICATE_SAME_ACCESS))
      hdl = NULL;
  }
  内联 HANDLE handle () 常量 { 返回 hdl; }
  内联 PFILE_ALL_INFORMATION fai () 常量
  { 返回 (PFILE_ALL_INFORMATION) &attribs._fai; }
  内联 结构体 fattr3 *nfsattr () 常量
  { 返回 (结构体 fattr3 *) &attribs._fattr3; }
  内联 NTSTATUS get_finfo (HANDLE h, 布尔类型 nfs)
  {
    返回 nfs ? nfs_fetch_fattr3 (h, nfsattr ()) : file_get_fai (h, fai ());
  }
  内联 ino_t get_ino (布尔类型 nfs) 常量
  {
    返回 nfs ? nfsattr ()->fileid
	       : fai ()->InternalInformation.IndexNumber.QuadPart;
  }
  内联 DWORD get_dosattr (HANDLE h, 布尔类型 nfs) 常量
  {
    如果 (nfs)
      {
	IO_STATUS_BLOCK io;
	FILE_BASIC_INFORMATION fbi;

	NtQueryInformationFile (h, &io, &fbi, 大小 fbi, FileBasicInformation);
	返回 fbi.FileAttributes;
      }
    返回 fai ()->BasicInformation.FileAttributes;
  }
};

类 path_conv
{
  DWORD fileattr;
  ULONG caseinsensitive;
  fs_info fs;

  PWCHAR wide_path;
  UNICODE_STRING uni_path;
  DWORD symlink_length;
  常量 字符 *path;
  uint32_t mount_flags;
  uint32_t path_flags;
  常量 字符 *suffix;
  常量 字符 *posix_path;
  path_conv_handle conv_handle;
  /* virt_fileid is used by and unique within each fhandler_virtual class.
     We need it here to avoid calling the exists() method too often, in
     case the derived class has a costly exists() operation.
     virt_fileid is evaluated by the fhandler_virtual::exists() call in
     path_conv::check and propageted to the caller's path_conv. */
  整数 _virt_fileid;

  空 add_ext_from_sym (symlink_info&);
  字符 *modifiable_path () {返回 (字符 *) path;}

 公开:
  整数 error;
  device dev;

  整数 &virt_fileid() { 返回 _virt_fileid; }

  空 *serialize (HANDLE, 无符号 整数 &) 常量;
  HANDLE deserialize (空 *);

  常量 字符 *known_suffix () { 返回 suffix; }
  布尔类型 isremote () 常量 {返回 fs.is_remote_drive ();}
  ULONG objcaseinsensitive () 常量 {返回 caseinsensitive;}
  布尔类型 has_acls () 常量 {返回 !(mount_flags & MOUNT_NOACL)
				 && fs.has_acls (); }
  布尔类型 hasgood_inode () 常量 {返回 !(mount_flags & MOUNT_IHASH); }
  布尔类型 isgood_inode (ino_t ino) 常量;
  布尔类型 support_sparse () 常量
  {
    返回 (fs_flags () & FILE_SUPPORTS_SPARSE_FILES)
	   && (fs.is_ssd () || (mount_flags & MOUNT_SPARSE));
  }
  整数 has_dos_filenames_only () 常量 {返回 mount_flags & MOUNT_DOS;}
  整数 has_buggy_reopen () 常量 {返回 fs.has_buggy_reopen ();}
  整数 has_buggy_fileid_dirinfo () 常量 {返回 fs.has_buggy_fileid_dirinfo ();}
  整数 has_buggy_basic_info () 常量 {返回 fs.has_buggy_basic_info ();}
  整数 binmode () 常量
  {
    返回 (mount_flags & MOUNT_TEXT) ? O_TEXT : O_BINARY;
  }
  整数 issymlink () 常量 {返回 path_flags & PATH_SYMLINK;}
  整数 is_lnk_symlink () 常量 {返回 path_flags & PATH_LNK;}
  /* This indicates any known reparse point */
  整数 is_known_reparse_point () 常量 {返回 path_flags & PATH_REP;}
  /* This indicates any known reparse point, handled sanely by WinAPI.
     The difference is crucial: WSL symlinks, for instance, are known
     reparse points, so we want to open them as reparse points usually.
     However they are foreign to WinAPI and not handled sanely.  If one
     is part of $PATH, WinAPI functions may fail under the hood with
     STATUS_IO_REPARSE_TAG_NOT_HANDLED. */
  整数 is_winapi_reparse_point () 常量
  {
    返回 (path_flags & (PATH_REP | PATH_REP_NOAPI)) == PATH_REP;
  }
  整数 is_app_execution_alias () 常量
  {
    返回 path_flags & PATH_APPEXECLINK;
  }

  整数 isfifo () 常量 {返回 dev.is_device (FH_FIFO);}
  整数 iscygdrive () 常量 {返回 dev.is_device (FH_CYGDRIVE);}
#ifdef __WITH_AF_UNIX
  整数 issocket () 常量 {返回 dev.is_device (FH_LOCAL)
				|| dev.is_device (FH_UNIX);}
#else
  整数 issocket () 常量 {返回 dev.is_device (FH_LOCAL);}
#endif /* __WITH_AF_UNIX */

  /* FIXME: This needs a cleanup with better, descriptive names and checking
     all usages for correctness. */

  /* Any file or device with representation on disk.  This includes local
     sockets, FIFOs, message queues and devices created with mknod.  It does
     not include the /proc hierarchy. */
  整数 isondisk () 常量 {返回 dev.isfs ();}
  /* Any device, virtual or with on-disk representation, and anything under
     /proc. */
  整数 isspecial () 常量 {返回 dev.not_device (FH_FS);}
  /* Devices with representation on disk. This includes local sockets, FIFOs,
     devices created with mknod.  It does not include the /proc hierarchy. */
  整数 is_fs_special () 常量 {返回 dev.is_fs_special ();}
  /* Like is_fs_special but excluding local sockets. */
  整数 is_lnk_special () 常量 {返回 is_fs_special () && !issocket ();}

  整数 iscygexec () 常量 {返回 mount_flags & MOUNT_CYGWIN_EXEC;}
  整数 isopen () 常量 {返回 path_flags & PATH_OPEN;}
  整数 isctty_capable () 常量 {返回 path_flags & PATH_CTTY;}
  整数 follow_fd_symlink () 常量 {返回 path_flags & PATH_RESOLVE_PROCFD;}
  空 set_isopen () {path_flags |= PATH_OPEN;}
  空 set_cygexec (布尔类型 isset)
  {
    如果 (isset)
      mount_flags |= MOUNT_CYGWIN_EXEC;
    否则
      mount_flags &= ~MOUNT_CYGWIN_EXEC;
  }
  空 set_cygexec (空 *target)
  {
    如果 (target)
      mount_flags |= MOUNT_CYGWIN_EXEC;
    否则
      mount_flags &= ~MOUNT_CYGWIN_EXEC;
  }
  布尔类型 isro () 常量 {返回 !!(mount_flags & MOUNT_RO);}
  布尔类型 exists () 常量 {返回 fileattr != INVALID_FILE_ATTRIBUTES;}
  布尔类型 has_attribute (DWORD x) 常量 {返回 exists () && (fileattr & x);}
  整数 isdir () 常量 {返回 has_attribute (FILE_ATTRIBUTE_DIRECTORY);}
  布尔类型 isoffline () 常量
  {
    返回 has_attribute (FILE_ATTRIBUTE_OFFLINE
			  | FILE_ATTRIBUTE_RECALL_ON_OPEN
			  | FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS);
  }
  executable_states exec_state ()
  {
    外部 整数 _check_for_executable;
    如果 (mount_flags & (MOUNT_CYGWIN_EXEC | MOUNT_EXEC))
      返回 is_executable;
    如果 (mount_flags & MOUNT_NOTEXEC)
      返回 not_executable;
    如果 (isoffline () || !_check_for_executable)
      返回 dont_care_if_executable;
    返回 dont_know_if_executable;
  }

  空 set_symlink (DWORD n) {path_flags |= PATH_SYMLINK; symlink_length = n;}
  空 set_exec (整数 x = 1) {mount_flags |= x ? MOUNT_EXEC : MOUNT_NOTEXEC;}

  空 check (常量 UNICODE_STRING *upath, uint32_t opt = PC_SYM_FOLLOW,
	      常量 suffix_info *suffixes = NULL);
  空 check (常量 字符 *src, uint32_t opt = PC_SYM_FOLLOW,
	      常量 suffix_info *suffixes = NULL);

  path_conv (常量 device& in_dev)
  : fileattr (INVALID_FILE_ATTRIBUTES), wide_path (NULL), path (NULL),
    mount_flags (0), path_flags (0), suffix (NULL), posix_path (NULL),
    error (0), dev (in_dev)
  {
    set_path (in_dev.native ());
  }

  path_conv (常量 UNICODE_STRING *src, uint32_t opt = PC_SYM_FOLLOW,
	     常量 suffix_info *suffixes = NULL)
  : fileattr (INVALID_FILE_ATTRIBUTES), wide_path (NULL), path (NULL),
    mount_flags (0), path_flags (0), suffix (NULL), posix_path (NULL), error (0)
  {
    check (src, opt | ((opt & PC_NONULLEMPTY) ? 0 : PC_NULLEMPTY), suffixes);
  }

  path_conv (常量 字符 *src, uint32_t opt = PC_SYM_FOLLOW,
	     常量 suffix_info *suffixes = NULL)
  : fileattr (INVALID_FILE_ATTRIBUTES), wide_path (NULL), path (NULL),
    mount_flags (0), path_flags (0), suffix (NULL), posix_path (NULL), error (0)
  {
    check (src, opt | ((opt & PC_NONULLEMPTY) ? 0 : PC_NULLEMPTY), suffixes);
  }

  path_conv ()
  : fileattr (INVALID_FILE_ATTRIBUTES), wide_path (NULL), path (NULL),
    mount_flags (0), path_flags (0), suffix (NULL), posix_path (NULL), error (0)
  {}

  ~path_conv ();
  内联 常量 字符 *get_win32 () 常量 { 返回 path; }
  空 set_nt_native_path (PUNICODE_STRING);
  PUNICODE_STRING get_nt_native_path (PUNICODE_STRING = NULL);
  内联 POBJECT_ATTRIBUTES get_object_attr (OBJECT_ATTRIBUTES &attr,
					     SECURITY_ATTRIBUTES &sa)
  {
    如果 (!get_nt_native_path ())
      返回 NULL;
    InitializeObjectAttributes (&attr, &uni_path,
				objcaseinsensitive ()
				| (sa.bInheritHandle ? OBJ_INHERIT : 0),
				NULL, sa.lpSecurityDescriptor);
    返回 &attr;
  }
  内联 POBJECT_ATTRIBUTES init_reopen_attr (OBJECT_ATTRIBUTES &attr, HANDLE h)
  {
    如果 (!h || has_buggy_reopen ())
      InitializeObjectAttributes (&attr, get_nt_native_path (),
				  objcaseinsensitive (), NULL, NULL)
    否则
      InitializeObjectAttributes (&attr, &ro_u_empty, objcaseinsensitive (),
				  h, NULL);
    返回 &attr;
  }
  内联 size_t get_wide_win32_path_len ()
  {
    get_nt_native_path ();
    返回 uni_path.Length / 大小 (WCHAR);
  }

  PWCHAR get_wide_win32_path (PWCHAR wc);
  运算符 DWORD &() {返回 fileattr;}
  运算符 整数 () {返回 fileattr; }
# define cfree_and_null(x) \
  if (x) \
    { \
      cfree ((void *) (x)); \
      (x) = NULL; \
    }
  空 free_strings ()
  {
    cfree_and_null (path);
    cfree_and_null (posix_path);
    cfree_and_null (wide_path);
  }
  path_conv& eq_worker (常量 path_conv& pc, 常量 字符 *in_path)
  {
    free_strings ();
    memcpy ((空 *) 这个, &pc, 大小 pc);
    /* The device info might contain pointers to allocated strings, in
       contrast to statically allocated strings.  Calling device::dup()
       will duplicate the string if the source was allocated. */
    dev.dup ();
    如果 (in_path)
      path = cstrdup (in_path);
    conv_handle.dup (pc.conv_handle);
    如果 (pc.posix_path)
      posix_path = cstrdup(pc.posix_path);
    如果 (pc.wide_path)
      {
	wide_path = cwcsdup (uni_path.Buffer);
	如果 (!wide_path)
	  api_fatal ("cwcsdup would have returned NULL");
	uni_path.Buffer = wide_path;
      }
    返回 *这个;
  }

  path_conv &运算符 << (常量 path_conv& pc)
  {
    常量 字符 *save_path;

    如果 (!path)
      save_path = pc.path;
    否则
      {
	save_path = (字符 *) alloca (strlen (path) + 1);
	strcpy ((字符 *) save_path, path);
      }
    返回 eq_worker (pc, save_path);
  }

  path_conv &运算符 =(常量 path_conv& pc)
  {
    返回 eq_worker (pc, pc.path);
  }
  dev_t get_device () {返回 dev.get_device ();}
  DWORD file_attributes () 常量 {返回 fileattr;}
  空 file_attributes (DWORD new_attr) {fileattr = new_attr;}
  DWORD fs_flags () 常量 {返回 fs.flags ();}
  DWORD fs_name_len () 常量 {返回 fs.name_len ();}
  布尔类型 fs_got_fs () 常量 { 返回 fs.got_fs (); }
  布尔类型 fs_is_fat () 常量 {返回 fs.is_fat ();}
  布尔类型 fs_is_exfat () 常量 {返回 fs.is_exfat ();}
  布尔类型 fs_is_any_fat () 常量 {返回 fs.is_fat () || fs.is_exfat ();}
  布尔类型 fs_is_ntfs () 常量 {返回 fs.is_ntfs ();}
  布尔类型 fs_is_refs () 常量 {返回 fs.is_refs ();}
  布尔类型 fs_is_samba () 常量 {返回 fs.is_samba ();}
  布尔类型 fs_is_nfs () 常量 {返回 fs.is_nfs ();}
  布尔类型 fs_is_netapp () 常量 {返回 fs.is_netapp ();}
  布尔类型 fs_is_cdrom () 常量 {返回 fs.is_cdrom ();}
  布尔类型 fs_is_mvfs () 常量 {返回 fs.is_mvfs ();}
  布尔类型 fs_is_cifs () 常量 {返回 fs.is_cifs ();}
  布尔类型 fs_is_nwfs () 常量 {返回 fs.is_nwfs ();}
  布尔类型 fs_is_ncfsd () 常量 {返回 fs.is_ncfsd ();}
  布尔类型 fs_is_afs () 常量 {返回 fs.is_afs ();}
  布尔类型 fs_is_prlfs () 常量 {返回 fs.is_prlfs ();}
  fs_info_type fs_type () 常量 {返回 fs.what_fs ();}
  ULONG fs_serial_number () 常量 {返回 fs.serial_number ();}
  内联 常量 字符 *set_path (常量 字符 *p)
  {
    如果 (path)
      cfree (modifiable_path ());
    字符 *new_path = (字符 *) cmalloc_abort (HEAP_STR, strlen (p) + 7);
    strcpy (new_path, p);
    返回 path = new_path;
  }
  布尔类型 is_binary ();

  HANDLE handle () 常量 { 返回 conv_handle.handle (); }
  PFILE_ALL_INFORMATION fai () { 返回 conv_handle.fai (); }
  结构体 fattr3 *nfsattr () { 返回 conv_handle.nfsattr (); }
  内联 NTSTATUS get_finfo (HANDLE h)
  {
    返回 conv_handle.get_finfo (h, fs.is_nfs ());
  }
  内联 ino_t get_ino () 常量 { 返回 conv_handle.get_ino (fs.is_nfs ()); }
  空 close_conv_handle () { conv_handle.close (); }

  ino_t get_ino_by_handle (HANDLE h);
  内联 常量 字符 *get_posix () 常量 { 返回 posix_path; }
  空 set_posix (常量 字符 *);
  DWORD get_symlink_length () { 返回 symlink_length; };
};

/* Symlink marker */
#define SYMLINK_COOKIE "!<symlink>"

/* Socket marker */
#define SOCKET_COOKIE  "!<socket >"

/* Interix symlink marker */
#define INTERIX_SYMLINK_COOKIE  "IntxLNK\1"

枚举 fe_types
{
  FE_NADA = 0,		/* Nothing special */
  FE_NNF = 1,		/* Return NULL if not found */
  FE_CWD = 4,		/* Search CWD for program */
  FE_DLL = 8		/* Search for DLLs, not executables. */
};
常量 字符 *find_exec (常量 字符 *name, path_conv& buf,
				 常量 字符 *search = "PATH",
				 无符号 opt = FE_NADA,
				 常量 字符 **known_suffix = NULL);

/* Common macros for checking for invalid path names */
#define isdrive(s) (isalpha (*(s)) && (s)[1] == ':')
#define iswdrive(s) (iswalpha (*(s)) && (s)[1] == L':')

静态 内联 布尔类型
has_exec_chars (常量 字符 *buf, 整数 len)
{
  返回 len >= 2 &&
	 ((buf[0] == '#' && buf[1] == '!') ||
	  (buf[0] == ':' && buf[1] == '\n') ||
	  (buf[0] == 'M' && buf[1] == 'Z'));
}

整数 pathmatch (常量 字符 *path1, 常量 字符 *path2, 布尔类型 caseinsensitive);
整数 pathnmatch (常量 字符 *path1, 常量 字符 *path2, 整数 len, 布尔类型 caseinsensitive);
布尔类型 has_dot_last_component (常量 字符 *dir, 布尔类型 test_dot_dot);

整数 path_prefix_p (常量 字符 *path1, 常量 字符 *path2, 整数 len1,
		   布尔类型 caseinsensitive);

整数 normalize_win32_path (常量 字符 *, 字符 *, 字符 *&);
整数 normalize_posix_path (常量 字符 *, 字符 *, 字符 *&);
PUNICODE_STRING get_nt_native_path (常量 字符 *, UNICODE_STRING&, 布尔类型);

整数 symlink_worker (常量 字符 *, path_conv &, 布尔类型);
