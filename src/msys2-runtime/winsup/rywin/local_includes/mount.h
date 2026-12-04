/* mount.h: mount definitions.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef _MOUNT_H
#define _MOUNT_H

#define __CCP_APP_SLASH	0x10000000	/* Internal flag for conv_to_posix_path.
					   always append slash, even 如果 path
					   is "X:\\" only. */

枚举 disk_type
{
  DT_NODISK,
  DT_CDROM,
  DT_FLOPPY,
  DT_HARDDISK,
  DT_SHARE_SMB,
  DT_SHARE_NFS
};

disk_type get_device_type (LPCWSTR);
disk_type get_disk_type (LPCWSTR);

/* Don't add new fs types without adding them to fs_names in mount.cc!
   Don't reorder without reordering fs_names in mount.cc! */
枚举 fs_info_type
{
  none = 0,
  fat,
  exfat,
  ntfs,
  refs,
  samba,
  nfs,
  netapp,
  cdrom,
  udf,
  csc_cache,
  unixfs,
  mvfs,
  cifs,
  nwfs,
  ncfsd,
  afs,
  prlfs,
  /* Always last. */
  max_fs_type
};

外部 结构体 fs_names_t {
    常量 字符 *name;
    布尔类型 block_device;
} fs_names[];

#define IMPLEMENT_FS_FLAG(type) \
  bool is_##type (bool val) { if (val) status.fs_type = type; return val; } \
  bool is_##type () const   { return status.fs_type == type; }

类 fs_info
{
  结构体 status_flags
  {
    ULONG flags;		/* Volume flags */
    ULONG samba_version;	/* Samba version if available */
    ULONG name_len;		/* MaximumComponentNameLength */
    fs_info_type fs_type;	/* Filesystem type */
    无符号 is_remote_drive		: 1;
    无符号 is_ssd			: 1;
    无符号 has_acls			: 1;
    无符号 hasgood_inode		: 1;
    无符号 caseinsensitive		: 1;
    无符号 has_buggy_reopen		: 1;
    无符号 has_buggy_fileid_dirinfo	: 1;
    无符号 has_buggy_basic_info	: 1;
    无符号 has_dos_filenames_only	: 1;
  } status;
  ULONG sernum;			/* Volume Serial Number */
  字符 fsn[80];			/* Windows filesystem name */

 公开:
  空 clear ()
  {
    memset (&status, 0 , 大小 status);
    sernum = 0UL;
    fsn[0] = '\0';
  }
  fs_info () { clear (); }

  IMPLEMENT_STATUS_FLAG (ULONG, flags)
  IMPLEMENT_STATUS_FLAG (ULONG, samba_version)
  IMPLEMENT_STATUS_FLAG (ULONG, name_len)
  IMPLEMENT_STATUS_FLAG (布尔类型, is_remote_drive)
  IMPLEMENT_STATUS_FLAG (布尔类型, is_ssd)
  IMPLEMENT_STATUS_FLAG (布尔类型, has_acls)
  IMPLEMENT_STATUS_FLAG (布尔类型, hasgood_inode)
  IMPLEMENT_STATUS_FLAG (布尔类型, caseinsensitive)
  IMPLEMENT_STATUS_FLAG (布尔类型, has_buggy_reopen)
  IMPLEMENT_STATUS_FLAG (布尔类型, has_buggy_fileid_dirinfo)
  IMPLEMENT_STATUS_FLAG (布尔类型, has_buggy_basic_info)
  IMPLEMENT_STATUS_FLAG (布尔类型, has_dos_filenames_only)
  IMPLEMENT_FS_FLAG (fat)
  IMPLEMENT_FS_FLAG (exfat)
  IMPLEMENT_FS_FLAG (ntfs)
  IMPLEMENT_FS_FLAG (refs)
  IMPLEMENT_FS_FLAG (samba)
  IMPLEMENT_FS_FLAG (nfs)
  IMPLEMENT_FS_FLAG (netapp)
  IMPLEMENT_FS_FLAG (cdrom)
  IMPLEMENT_FS_FLAG (udf)
  IMPLEMENT_FS_FLAG (csc_cache)
  IMPLEMENT_FS_FLAG (unixfs)
  IMPLEMENT_FS_FLAG (mvfs)
  IMPLEMENT_FS_FLAG (cifs)
  IMPLEMENT_FS_FLAG (nwfs)
  IMPLEMENT_FS_FLAG (ncfsd)
  IMPLEMENT_FS_FLAG (afs)
  IMPLEMENT_FS_FLAG (prlfs)
  fs_info_type what_fs () 常量 { 返回 status.fs_type; }
  布尔类型 got_fs () 常量 { 返回 status.fs_type != none; }

  ULONG serial_number () 常量 { 返回 sernum; }

  常量 字符 *fsname () 常量 { 返回 fsn[0] ? fsn : "unknown"; }

  布尔类型 update (PUNICODE_STRING, HANDLE);
  布尔类型 inited () 常量 { 返回 !!status.flags; }
};

/* Mount table entry */

类 mount_item
{
 公开:
  /* FIXME: Nasty static allocation.  Need to have a heap in the shared
     area [with the user being able to configure at runtime the max size].  */
  /* Win32-style mounted partition source ("C:\foo\bar").
     native_path[0] == 0 for unused entries.  */
  字符 native_path[CYG_MAX_PATH];
  整数 native_pathlen;

  /* POSIX-style mount point ("/foo/bar") */
  字符 posix_path[CYG_MAX_PATH];
  整数 posix_pathlen;

  无符号 flags;

  空 init (常量 字符 *dev, 常量 字符 *path, 无符号 flags);

  结构体 mntent *getmntent ();
  整数 build_win32 (字符 *, 常量 字符 *, 无符号 *, 无符号);
};

/* Don't change this number willy-nilly.  What we need is to have a more
   dynamic allocation scheme, but the current scheme should be satisfactory
   for a long while yet.  */
#define MAX_MOUNTS 64

类 reg_key;
结构体 device;

/* NOTE: Do not make gratuitous changes to the names or organization of the
   below class.  The layout is checksummed to determine compatibility between
   different cygwin versions. */
类 mount_info
{
 公开:
  整数 nmounts;
  mount_item mount[MAX_MOUNTS];

  静态 布尔类型 got_usr_bin;
  静态 整数 root_idx;

  /* cygdrive_prefix is used as the root of the path automatically
     prepended to a path when the path has no associated mount.
     cygdrive_flags are the default flags for the cygdrives. */
  字符 cygdrive[CYG_MAX_PATH];
  size_t cygdrive_len;
  无符号 cygdrive_flags;
 私有:
  整数 posix_sorted[MAX_MOUNTS];
  整数 native_sorted[MAX_MOUNTS];
  整数 longest_posix_sorted[MAX_MOUNTS];
  整数 shortest_native_sorted[MAX_MOUNTS];

 公开:
  空 init (布尔类型);
  整数 add_item (常量 字符 *dev, 常量 字符 *path, 无符号 flags);
  整数 del_item (常量 字符 *path, 无符号 flags);

  整数 conv_to_win32_path (常量 字符 *src_path, 字符 *dst, device&,
			  无符号 *flags = NULL);
  整数 conv_to_posix_path (PWCHAR src_path, 字符 *posix_path, 整数 ccp_flags);
  整数 conv_to_posix_path (常量 字符 *src_path, 字符 *posix_path,
			  整数 ccp_flags);
  结构体 mntent *getmntent (整数 x);

  整数 write_cygdrive_info (常量 字符 *cygdrive_prefix, 无符号 flags);
  整数 get_cygdrive_info (字符 *user, 字符 *system, 字符* user_flags,
			 字符* system_flags);
  空 cygdrive_posix_path (常量 字符 *src, 字符 *dst, 整数 flags);
  size_t get_mounts_here (常量 字符 *parent_dir, size_t,
			  PUNICODE_STRING mount_points,
			  PUNICODE_STRING cygd);
  空 free_mounts_here (PUNICODE_STRING, 整数, PUNICODE_STRING);


 私有:
  空 sort ();
  空 mount_slash ();
  空 create_root_entry (常量 PWCHAR root);

  布尔类型 from_fstab_line (字符 *line, 布尔类型 user);
  布尔类型 from_fstab (布尔类型 user, WCHAR [], PWCHAR);

  整数 cygdrive_win32_path (常量 字符 *src, 字符 *dst, 整数& unit);
  结构体 mntent *cygdrive_getmntent ();
};

枚举 {
  NO_FLOPPIES = 假,
  WITH_FLOPPIES = 真
};

类 dos_drive_mappings
{
  结构体 mapping
  {
    mapping *next;
    size_t ntlen;
    宽字符 *ntdevpath;
    结构体 dosmount
    {
      dosmount *next;
      宽字符 *path;
      size_t len;
    } dos;
  } *mappings, *cur_mapping;
  mapping::dosmount *cur_dos;

公开:
  dos_drive_mappings (布尔类型 with_floppies);
  ~dos_drive_mappings ();
  宽字符 *fixup_if_match (宽字符 *path);
  常量 宽字符 *next_dos_mount ();
};
#endif
