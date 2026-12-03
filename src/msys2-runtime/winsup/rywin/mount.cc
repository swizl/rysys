/* mount.cc: mount handling.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include "miscfuncs.h"
#include <mntent.h>
#include <ctype.h>
#include <winioctl.h>
#include <rywin/version.h>
#include "cygerrno.h"
#include "security.h"
#include "path.h"
#include "shared_info.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#include "cygtls.h"
#include "tls_pbuf.h"
#include <ntdll.h>
#include <wchar.h>
#include <stdio.h>
#include <assert.h>

/* Determine if path prefix matches current cygdrive */
#define iscygdrive(path) \
  (path_prefix_p (mount_table->cygdrive, (path), mount_table->cygdrive_len, false))

#define iscygdrive_device(path) \
  (isalpha (path[mount_table->cygdrive_len]) && \
   (path[mount_table->cygdrive_len + 1] == '/' || \
    !path[mount_table->cygdrive_len + 1]))

#define isdev_disk(path) \
  (path_prefix_p (dev_disk, (path), dev_disk_len, false))

#define isproc(path) \
  (path_prefix_p (proc, (path), proc_len, false))

布尔类型 NO_COPY mount_info::got_usr_bin;
整数 NO_COPY mount_info::root_idx = -1;

/* is_native_path: Return non-zero if PATH starts with \??\[a-zA-Z] or
		   with \\?\[a-zA-Z] or with \\.\[a-zA-Z].

   is_unc_share: Return non-zero if PATH begins with //server/share
		 or with one of the native prefixes //./ or //?/

   This function is only used to test for valid input strings.
   The later normalization drops the native prefixes. */

/* list of invalid chars in server names.  Note that underscore is ok,
   but it cripples interoperability. */
常量 字符 _invalid_server_char[] = ",~:!@#$%^&'.(){} ";
#define valid_server_char(_c)	({				\
		const char __c = (_c);				\
		!iscntrl(__c)					\
		&& strchr (_invalid_server_char, (_c)) == NULL;	\
	})

/* list of invalid chars in UNC filenames.  These are a few more than
   for "normal" filenames. */
常量 字符 _invalid_share_char[] = "\"/\\[]:|<>+=;,?*";
#define valid_share_char(_c)	({				\
		const char __c = (_c);				\
		!iscntrl(__c)					\
		&& strchr (_invalid_share_char, __c) == NULL;	\
	})

静态 内联 布尔类型
is_native_path (常量 字符 *path)
{
  返回 isdirsep (path[0])
	 && (isdirsep (path[1]) || path[1] == '?')
	 && (path[2] == '?' || path[2] == '.')
	 && isdirsep (path[3])
	 && isalpha (path[4]);
}

静态 内联 布尔类型
is_unc_share (常量 字符 *path)
{
  常量 字符 *p;
  返回 (isdirsep (path[0])
	 && isdirsep (path[1])
	 && valid_server_char (path[2])
	 && ((p = strpbrk (path + 3, "\\/")) != NULL)
	 && valid_share_char (p[1]));
}

/* Return true if src_path is a valid, internally supported device name.
   In that case, win32_path gets the corresponding NT device name and
   dev is appropriately filled with device information. */

静态 布尔类型
win32_device_name (常量 字符 *src_path, 字符 *win32_path, device& dev)
{
  dev.parse (src_path);
  如果 (dev == FH_FS || dev == FH_DEV)
    返回 假;
  strcpy (win32_path, dev.native ());
  返回 真;
}

/* Beginning with Samba 3.0.28a, Samba allows to get version information using
   the ExtendedInfo member returned by a FileFsObjectIdInformation request.
   We just store the samba_version information for now.  Older versions than
   3.2 are still guessed at by testing the file system flags. */
#define SAMBA_EXTENDED_INFO_MAGIC 0x536d4261 /* "SmBa" */
#define SAMBA_EXTENDED_INFO_VERSION_STRING_LENGTH 28
#pragma pack(push,4)
结构体 smb_extended_info {
  DWORD		samba_magic;		/* Always SAMBA_EXTENDED_INFO_MAGIC */
  DWORD		samba_version;		/* Major/Minor/Release/Revision */
  DWORD		samba_subversion;	/* Prerelease/RC/Vendor patch */
  LARGE_INTEGER samba_gitcommitdate;
  字符		samba_version_string[SAMBA_EXTENDED_INFO_VERSION_STRING_LENGTH];
};
#pragma pack(pop)

#define MAX_FS_INFO_CNT 32
类 fs_info_cache
{
  静态 muto fsi_lock;
  uint32_t count;
  结构体 {
    fs_info fsi;
    uint32_t hash;
  } entry[MAX_FS_INFO_CNT];

  uint32_t genhash (PFILE_FS_VOLUME_INFORMATION);

公开:
  fs_info_cache () : count (0) { fsi_lock.init ("fsi_lock"); }
  fs_info *search (PFILE_FS_VOLUME_INFORMATION, uint32_t &);
  空 add (uint32_t, fs_info *);
};

静态 fs_info_cache fsi_cache;
muto NO_COPY fs_info_cache::fsi_lock;

uint32_t
fs_info_cache::genhash (PFILE_FS_VOLUME_INFORMATION pffvi)
{
  uint32_t hash = 0;
  常量 uint16_t *p = (常量 uint16_t *) pffvi;
  常量 uint16_t *end = (常量 uint16_t *)
			((常量 uint8_t *) p + 大小 *pffvi
			 + pffvi->VolumeLabelLength  - 大小 (WCHAR));
  pffvi->__dummy = 0;	/* This member can have random values! */
  当 (p < end)
    hash = *p++ + (hash << 6) + (hash << 16) - hash;
  返回 hash;
}

fs_info *
fs_info_cache::search (PFILE_FS_VOLUME_INFORMATION pffvi, uint32_t &hash)
{
  hash = genhash (pffvi);
  循环 (uint32_t i = 0; i < count; ++i)
    如果 (entry[i].hash == hash)
      返回 &entry[i].fsi;
  返回 NULL;
}

空
fs_info_cache::add (uint32_t hashval, fs_info *new_fsi)
{
  fsi_lock.acquire ();
  如果 (count < MAX_FS_INFO_CNT)
    {
      entry[count].fsi = *new_fsi;
      entry[count].hash = hashval;
      ++count;
    }
  fsi_lock.release ();
}

布尔类型
fs_info::update (PUNICODE_STRING upath, HANDLE in_vol)
{
  NTSTATUS status = STATUS_OBJECT_NAME_NOT_FOUND;
  HANDLE vol;
  OBJECT_ATTRIBUTES attr;
  IO_STATUS_BLOCK io;
  布尔类型 no_media = 假;
  FILE_FS_DEVICE_INFORMATION ffdi;
  FILE_FS_OBJECTID_INFORMATION ffoi;
  结构体 {
    FILE_FS_ATTRIBUTE_INFORMATION ffai;
    WCHAR buf[NAME_MAX + 1];
  } ffai_buf;
  结构体 {
    FILE_FS_VOLUME_INFORMATION ffvi;
    WCHAR buf[NAME_MAX + 1];
  } ffvi_buf;
  UNICODE_STRING dir;
  UNICODE_STRING fsname;

  clear ();
  /* Always caseinsensitive.  We really just need access to the drive. */
  InitializeObjectAttributes (&attr, upath, OBJ_CASE_INSENSITIVE, NULL, NULL);
  如果 (in_vol)
    vol = in_vol;
  否则
    {
      ULONG access = READ_CONTROL;
      /* Note: Don't use the FILE_OPEN_REPARSE_POINT flag here.  The reason
	 is that symlink_info::check relies on being able to open a handle
	 to the target of a volume mount point. */
      status = NtOpenFile (&vol, access, &attr, &io, FILE_SHARE_VALID_FLAGS,
			   FILE_OPEN_FOR_BACKUP_INTENT);
      /* At least one filesystem (HGFS, VMware shared folders) doesn't like
	 to be opened with access set to just READ_CONTROL. */
      如果 (status == STATUS_INVALID_PARAMETER)
	{
	  access |= FILE_READ_DATA;
	  status = NtOpenFile (&vol, access, &attr, &io, FILE_SHARE_VALID_FLAGS,
			       FILE_OPEN_FOR_BACKUP_INTENT);
	}
      当 (!NT_SUCCESS (status)
	     && (attr.ObjectName->Length > 7 * 大小 (WCHAR)
		 || status == STATUS_NO_MEDIA_IN_DEVICE))
	{
	  RtlSplitUnicodePath (attr.ObjectName, &dir, NULL);
	  attr.ObjectName = &dir;
	  如果 (status == STATUS_NO_MEDIA_IN_DEVICE)
	    {
	      no_media = 真;
	      dir.Length = 6 * 大小 (WCHAR);
	    }
	  否则 如果 (dir.Length > 7 * 大小 (WCHAR))
	    dir.Length -= 大小 (WCHAR);
	  status = NtOpenFile (&vol, access, &attr, &io, FILE_SHARE_VALID_FLAGS,
			       FILE_OPEN_FOR_BACKUP_INTENT);
	}
      如果 (!NT_SUCCESS (status))
	{
	  debug_printf ("Cannot access path %S, status %y",
			attr.ObjectName, status);
	  返回 假;
	}
    }
  sernum = 0;
  status = NtQueryVolumeInformationFile (vol, &io, &ffvi_buf.ffvi,
					 大小 ffvi_buf,
					 FileFsVolumeInformation);
  uint32_t hash = 0;
  如果 (NT_SUCCESS (status))
    {
      /* If the FS doesn't return a valid serial number (PrlSF is a candidate),
	 create reproducible serial number from path.  We need this to create
	 a unique per-drive/share hash. */
      如果 (ffvi_buf.ffvi.VolumeSerialNumber == 0)
	{
	  UNICODE_STRING path_prefix;
	  WCHAR *p;

	  如果 (upath->Buffer[5] == L':' && upath->Buffer[6] == L'\\')
	    p = upath->Buffer + 6;
	  否则
	    {
	      /* We're expecting an UNC path.  Move p to the backslash after
	         "\??\UNC\server\share" or the trailing NUL. */
	      p = upath->Buffer + 7;  /* Skip "\??\UNC" */
	      整数 bs_cnt = 0;

	      当 (*++p)
		如果 (*p == L'\\')
		    如果 (++bs_cnt > 1)
		      中断;
	    }
	  RtlInitCountedUnicodeString (&path_prefix, upath->Buffer,
				       (p - upath->Buffer) * 大小 (WCHAR));
	  ffvi_buf.ffvi.VolumeSerialNumber = hash_path_name ((ino_t) 0,
							     &path_prefix);
	}
      fs_info *fsi = fsi_cache.search (&ffvi_buf.ffvi, hash);
      如果 (fsi)
	{
	  *这个 = *fsi;
	  如果 (!in_vol)
	    NtClose (vol);
	  返回 真;
	}
      sernum = ffvi_buf.ffvi.VolumeSerialNumber;
    }
  status = NtQueryVolumeInformationFile (vol, &io, &ffdi, 大小 ffdi,
					 FileFsDeviceInformation);
  如果 (!NT_SUCCESS (status))
    ffdi.DeviceType = ffdi.Characteristics = 0;

  如果 ((ffdi.Characteristics & FILE_REMOTE_DEVICE)
      || (!ffdi.DeviceType
	  && RtlEqualUnicodePathPrefix (attr.ObjectName, &ro_u_uncp, TRUE)))
    is_remote_drive (真);

  如果 (!no_media)
    status = NtQueryVolumeInformationFile (vol, &io, &ffai_buf.ffai,
					   大小 ffai_buf,
					   FileFsAttributeInformation);
  如果 (no_media || !NT_SUCCESS (status))
    {
      debug_printf ("Cannot get volume attributes (%S), %y",
		    attr.ObjectName, status);
      如果 (!in_vol)
	NtClose (vol);
      返回 假;
    }
  flags (ffai_buf.ffai.FileSystemAttributes);
  name_len (ffai_buf.ffai.MaximumComponentNameLength);
  RtlInitCountedUnicodeString (&fsname, ffai_buf.ffai.FileSystemName,
			       ffai_buf.ffai.FileSystemNameLength);
  如果 (is_remote_drive ())
    {
/* Should be reevaluated for each new OS.  Right now this mask is valid up
   to Windows 11.  The important point here is to test only flags indicating
   capabilities and to ignore flags indicating a specific state of this
   volume.  At present these flags to ignore are FILE_VOLUME_IS_COMPRESSED,
   FILE_READ_ONLY_VOLUME, FILE_SEQUENTIAL_WRITE_ONCE and FILE_DAX_VOLUME. */
#define GETVOLINFO_VALID_MASK (FILE_CASE_SENSITIVE_SEARCH		\
			       | FILE_CASE_PRESERVED_NAMES		\
			       | FILE_UNICODE_ON_DISK			\
			       | FILE_PERSISTENT_ACLS			\
			       | FILE_FILE_COMPRESSION			\
			       | FILE_VOLUME_QUOTAS			\
			       | FILE_SUPPORTS_SPARSE_FILES		\
			       | FILE_SUPPORTS_REPARSE_POINTS		\
			       | FILE_SUPPORTS_REMOTE_STORAGE		\
			       | FILE_RETURNS_CLEANUP_RESULT_INFO	\
			       | FILE_SUPPORTS_POSIX_UNLINK_RENAME	\
			       | FILE_SUPPORTS_OBJECT_IDS		\
			       | FILE_SUPPORTS_ENCRYPTION		\
			       | FILE_NAMED_STREAMS			\
			       | FILE_SUPPORTS_TRANSACTIONS		\
			       | FILE_SUPPORTS_HARD_LINKS		\
			       | FILE_SUPPORTS_EXTENDED_ATTRIBUTES	\
			       | FILE_SUPPORTS_OPEN_BY_FILE_ID		\
			       | FILE_SUPPORTS_USN_JOURNAL		\
			       | FILE_SUPPORTS_INTEGRITY_STREAMS	\
			       | FILE_SUPPORTS_BLOCK_REFCOUNTING	\
			       | FILE_SUPPORTS_SPARSE_VDL		\
			       | FILE_SUPPORTS_GHOSTING)
/* This is the pre-Win7 mask used to recognize 3rd-party drivers.  We'll never
   learn in time when those drivers start to support the new (har har) Win7 FS
   flags.  */
#define GETVOLINFO_NON_WIN_MASK (FILE_CASE_SENSITIVE_SEARCH		\
			       | FILE_CASE_PRESERVED_NAMES		\
			       | FILE_UNICODE_ON_DISK			\
			       | FILE_PERSISTENT_ACLS			\
			       | FILE_FILE_COMPRESSION			\
			       | FILE_VOLUME_QUOTAS			\
			       | FILE_SUPPORTS_SPARSE_FILES		\
			       | FILE_SUPPORTS_REPARSE_POINTS		\
			       | FILE_SUPPORTS_REMOTE_STORAGE		\
			       | FILE_SUPPORTS_OBJECT_IDS		\
			       | FILE_SUPPORTS_ENCRYPTION		\
			       | FILE_NAMED_STREAMS			\
			       | FILE_SUPPORTS_TRANSACTIONS)

#define TEST_GVI(f,m) (((f) & GETVOLINFO_VALID_MASK) == (m))
#define TEST_GVI_NON_WIN(f,m) (((f) & GETVOLINFO_NON_WIN_MASK) == (m))

/* FIXME: This flag twist is getting awkward.  There should really be some
   other method.  Maybe we need mount flags to allow the user to fix file
   system problems without having to wait for a Cygwin fix. */

/* Volume quotas are potentially supported since Samba 3.0, object ids and
   the unicode on disk flag since Samba 3.2. */
#define SAMBA_IGNORE (FILE_VOLUME_QUOTAS \
		      | FILE_SUPPORTS_OBJECT_IDS \
		      | FILE_UNICODE_ON_DISK)
#define FS_IS_SAMBA TEST_GVI_NON_WIN(flags () & ~SAMBA_IGNORE, \
			     FILE_CASE_SENSITIVE_SEARCH \
			     | FILE_CASE_PRESERVED_NAMES \
			     | FILE_PERSISTENT_ACLS)
/* Netapp DataOnTap. */
#define NETAPP_IGNORE (FILE_SUPPORTS_SPARSE_FILES \
		       | FILE_SUPPORTS_REPARSE_POINTS \
		       | FILE_PERSISTENT_ACLS)
#define FS_IS_NETAPP_DATAONTAP TEST_GVI_NON_WIN(flags () & ~NETAPP_IGNORE, \
			     FILE_CASE_SENSITIVE_SEARCH \
			     | FILE_CASE_PRESERVED_NAMES \
			     | FILE_UNICODE_ON_DISK \
			     | FILE_NAMED_STREAMS)
/* These are the minimal flags supported by NTFS since Windows 7, when
   checking a remote NTFS filesystem.  Every filesystem not supporting these
   flags is not a native NTFS.
   We subsume them under the filesystem type "cifs". */
#define MINIMAL_WIN_NTFS_FLAGS (FILE_CASE_SENSITIVE_SEARCH \
				| FILE_CASE_PRESERVED_NAMES \
				| FILE_UNICODE_ON_DISK \
				| FILE_FILE_COMPRESSION \
				| FILE_VOLUME_QUOTAS \
				| FILE_SUPPORTS_SPARSE_FILES \
				| FILE_SUPPORTS_REPARSE_POINTS \
				| FILE_SUPPORTS_OBJECT_IDS \
				| FILE_SUPPORTS_ENCRYPTION \
				| FILE_NAMED_STREAMS \
				| FILE_SUPPORTS_HARD_LINKS \
				| FILE_SUPPORTS_EXTENDED_ATTRIBUTES)
#define FS_IS_WINDOWS_NTFS TEST_GVI(flags () & MINIMAL_WIN_NTFS_FLAGS, \
				    MINIMAL_WIN_NTFS_FLAGS)
/* These are the exact flags of a real Windows FAT/FAT32 filesystem.
   Newer FAT32/exFAT support FILE_SUPPORTS_ENCRYPTION as well.
   Anything else is a filesystem faking to be FAT. */
#define WIN_FAT_FLAGS (FILE_CASE_PRESERVED_NAMES | FILE_UNICODE_ON_DISK)
#define FAT_IGNORE (FILE_SUPPORTS_ENCRYPTION)
#define FS_IS_WINDOWS_FAT  TEST_GVI(flags () & ~FAT_IGNORE, WIN_FAT_FLAGS)

      如果 ((flags () & FILE_SUPPORTS_OBJECT_IDS)
	  && NT_SUCCESS (NtQueryVolumeInformationFile (vol, &io, &ffoi,
						   大小 ffoi,
						   FileFsObjectIdInformation)))
	{
	  smb_extended_info *extended_info = (smb_extended_info *)
					     &ffoi.ExtendedInfo;
	  如果 (extended_info->samba_magic == SAMBA_EXTENDED_INFO_MAGIC)
	    {
	      is_samba (真);
	      samba_version (extended_info->samba_version);
	    }
	}
      /* First check the remote filesystems claiming to be NTFS. */
      如果 (!got_fs ()
	  && is_ntfs (RtlEqualUnicodeString (&fsname, &ro_u_ntfs, FALSE))
	  /* Test for older Samba releases not supporting extended info. */
	  && !is_samba (FS_IS_SAMBA)
	  /* Netapp inode info is unusable, can't handle trailing dots and
	     spaces, has a bug in "move and delete" semantics. */
	  && !is_netapp (FS_IS_NETAPP_DATAONTAP))
	/* Any other remote FS faking to be NTFS. */
	is_cifs (!FS_IS_WINDOWS_NTFS);
      /* Then check remote filesystems claiming to be FAT.  Except for real
	 FAT and Netapp, all of them are subsumed under the "CIFS" filesystem
	 type for now. */
      如果 (!got_fs ()
	  && is_fat (RtlEqualUnicodePathPrefix (&fsname, &ro_u_fat, TRUE))
	  && !is_netapp (FS_IS_NETAPP_DATAONTAP))
	is_cifs (!FS_IS_WINDOWS_FAT);
      /* Then check remote filesystems honest about their name. */
      如果 (!got_fs ()
	  /* Microsoft exFAT */
	  && !is_exfat (RtlEqualUnicodeString (&fsname, &ro_u_exfat, FALSE))
	  /* Microsoft NFS needs distinct access methods for metadata. */
	  && !is_nfs (RtlEqualUnicodeString (&fsname, &ro_u_nfs, FALSE))
	  /* MVFS == Rational ClearCase remote filesystem.  Has a couple of
	     drawbacks, like not supporting DOS attributes other than R/O
	     and stuff like that. */
	  && !is_mvfs (RtlEqualUnicodePathPrefix (&fsname, &ro_u_mvfs, FALSE))
	  /* NWFS == Novell Netware FS.  Broken info class, see below. */
	  /* NcFsd == Novell Netware FS via own driver. */
	  && !is_nwfs (RtlEqualUnicodeString (&fsname, &ro_u_nwfs, FALSE))
	  && !is_ncfsd (RtlEqualUnicodeString (&fsname, &ro_u_ncfsd, FALSE))
	  /* UNIXFS == TotalNet Advanced Server (TAS).  Doesn't support
	     FileIdBothDirectoryInformation.  See below. */
	  && !is_unixfs (RtlEqualUnicodeString (&fsname, &ro_u_unixfs, FALSE))
	  /* AFSRDRFsd == Andrew File System.  Doesn't support DOS attributes.
	     Only native symlinks are supported. */
	  && !is_afs (RtlEqualUnicodeString (&fsname, &ro_u_afs, FALSE)))
	{
	  /* PrlSF == Parallels Desktop File System.  Has a bug in
	     FileNetworkOpenInformation, see below. */
	  is_prlfs (RtlEqualUnicodeString (&fsname, &ro_u_prlfs, FALSE));
	}
      如果 (got_fs ())
	{
	  /* UNIXFS is known to choke on FileIdBothDirectoryInformation.
	     Some other CIFS servers have problems with this call as well.
	     Know example: EMC NS-702.  We just don't use that info class on
	     any remote CIFS.  */
	  has_buggy_fileid_dirinfo (is_cifs () || is_unixfs ());
	  /* NWFS is known to have a broken FileBasicInformation info
	     class.  It can't be used to fetch information, only to set
	     information.  Therefore, for NWFS we have to fallback to the
	     FileNetworkOpenInformation info class.  Unfortunately we can't
	     use FileNetworkOpenInformation all the time since that fails on
	     other filesystems like NFS.
	     UNUSED, but keep in for information purposes. */
	  has_buggy_basic_info (is_nwfs ());
	  /* Netapp and NWFS/NcFsd are too dumb to allow non-DOS filenames
	     containing trailing dots and spaces when accessed from Windows
	     clients.  We subsume CIFS into this class of filesystems right
	     away since at least some of them are not capable either. */
	  has_dos_filenames_only (is_netapp () || is_nwfs ()
				  || is_ncfsd () || is_cifs ());
	  /* Netapp and NWFS don't grok re-opening a file by handle.  They
	     only support this if the filename is non-null and the handle is
	     the handle to a directory. NcFsd IR10 is supposed to be ok. */
	  has_buggy_reopen (is_netapp () || is_nwfs ());
	}
    }
  如果 (!got_fs ()
      && !is_ntfs (RtlEqualUnicodeString (&fsname, &ro_u_ntfs, FALSE))
      && !is_fat (RtlEqualUnicodePathPrefix (&fsname, &ro_u_fat, TRUE))
      && !is_exfat (RtlEqualUnicodeString (&fsname, &ro_u_exfat, FALSE))
      && !is_refs (RtlEqualUnicodeString (&fsname, &ro_u_refs, FALSE))
      && !is_csc_cache (RtlEqualUnicodeString (&fsname, &ro_u_csc, FALSE))
      && is_cdrom (ffdi.DeviceType == FILE_DEVICE_CD_ROM))
    is_udf (RtlEqualUnicodeString (&fsname, &ro_u_udf, FALSE));
  如果 (!got_fs ())
    {
      /* The filesystem name is only used in fillout_mntent and only if
	 the filesystem isn't one of the well-known filesystems anyway. */
      sys_wcstombs (fsn, 大小 fsn, ffai_buf.ffai.FileSystemName,
		    ffai_buf.ffai.FileSystemNameLength / 大小 (WCHAR));
      strlwr (fsn);
    }
  has_acls (flags () & FS_PERSISTENT_ACLS);
  /* Netapp inode numbers are fly-by-night. */
  hasgood_inode ((has_acls () && !is_netapp ()) || is_nfs ());
  /* Case sensitivity is supported if FILE_CASE_SENSITIVE_SEARCH is set,
     except on Samba which handles Windows clients case insensitive.

     NFS doesn't set the FILE_CASE_SENSITIVE_SEARCH flag but is case
     sensitive. */
  caseinsensitive ((!(flags () & FILE_CASE_SENSITIVE_SEARCH) || is_samba ())
		   && !is_nfs ());

  /* Check for being an SSD */
  如果 (!is_cdrom ())
    {
      /* Theoretically FileFsVolumeFlagsInformation would be sufficient,
	 but apparently it's not exposed into userspace. */
      FILE_FS_SECTOR_SIZE_INFORMATION ffssi;

      status = NtQueryVolumeInformationFile (vol, &io, &ffssi, 大小 ffssi,
					     FileFsSectorSizeInformation);
      如果 (NT_SUCCESS (status))
	is_ssd (!!(ffssi.Flags & SSINFO_FLAGS_NO_SEEK_PENALTY));
    }

  如果 (!in_vol)
    NtClose (vol);

  fsi_cache.add (hash, 这个);
  返回 真;
}

内联 空
mount_info::create_root_entry (常量 PWCHAR root)
{
 /* Create a default root dir derived from the location of the Cygwin DLL.
    The entry is immutable, unless the "override" option is given in /etc/fstab. */
  字符 native_root[PATH_MAX];
  sys_wcstombs (native_root, PATH_MAX, root);
  assert (*native_root != '\0');
  如果 (add_item (native_root, "/",
		MOUNT_SYSTEM | MOUNT_IMMUTABLE | MOUNT_AUTOMATIC | MOUNT_NOACL)
      < 0)
    api_fatal ("add_item (\"%s\", \"/\", ...) failed, errno %d", native_root, errno);
  /* Create a default cygdrive entry.  Note that this is a user entry.
     This allows to override it with mount, unless the sysadmin created
     a cygdrive entry in /etc/fstab. */
  cygdrive_flags = MOUNT_NOPOSIX | MOUNT_CYGDRIVE | MOUNT_NOACL;
  strcpy (cygdrive, CYGWIN_INFO_CYGDRIVE_DEFAULT_PREFIX "/");
  cygdrive_len = strlen (cygdrive);
}

/* init: Initialize the mount table.  */

空
mount_info::init (布尔类型 user_init)
{
  PWCHAR pathend;
  WCHAR path[PATH_MAX];

  pathend = wcpcpy (path, cygheap->installation_root.Buffer);
  如果 (!user_init)
    create_root_entry (path);

  pathend = wcpcpy (pathend, L"\\etc\\fstab");
  from_fstab (user_init, path, pathend);

  如果 (!user_init && !got_usr_bin)
    {
      字符 native[PATH_MAX];
      如果 (root_idx < 0)
        api_fatal ("root_idx %d, user_shared magic %y, nmounts %d", root_idx, user_shared->version, nmounts);
      字符 *p = stpcpy (native, mount[root_idx].native_path);
      stpcpy (p, "\\usr\\bin");
      add_item (native, "/bin", MOUNT_SYSTEM | MOUNT_AUTOMATIC | MOUNT_NOACL);
    }
}

整数
mount_item::build_win32 (字符 *dst, 常量 字符 *src, 无符号 *outflags, 无符号 chroot_pathlen)
{
  整数 n, err = 0;
  常量 字符 *real_native_path;
  整数 real_posix_pathlen;
  *outflags = flags;
  如果 (!cygheap->root.exists () || posix_pathlen != 1 || posix_path[0] != '/')
    {
      n = native_pathlen;
      real_native_path = native_path;
      real_posix_pathlen = chroot_pathlen ?: posix_pathlen;
    }
  否则
    {
      n = cygheap->root.native_length ();
      real_native_path = cygheap->root.native_path ();
      real_posix_pathlen = posix_pathlen;
    }
  memcpy (dst, real_native_path, n + 1);
  常量 字符 *p = src + real_posix_pathlen;
  如果 (*p == '/')
    /* nothing */;
  否则 如果 ((isdrive (dst) && !dst[2]) || *p)
    dst[n++] = '\\';
  如果 ((n + strlen (p)) >= NT_MAX_PATH)
    err = ENAMETOOLONG;
  否则
    backslashify (p, dst + n, 0);
  返回 err;
}

/* conv_to_win32_path: Ensure src_path is a pure Win32 path and store
   the result in win32_path.

   If win32_path != NULL, the relative path, if possible to keep, is
   stored in win32_path.  If the relative path isn't possible to keep,
   the full path is stored.

   If full_win32_path != NULL, the full path is stored there.

   The result is zero for success, or an errno value.

   {,full_}win32_path must have sufficient space (i.e. NT_MAX_PATH bytes).  */

整数
mount_info::conv_to_win32_path (常量 字符 *src_path, 字符 *dst, device& dev,
				无符号 *flags)
{
  布尔类型 chroot_ok = !cygheap->root.exists ();

  dev = FH_FS;

  *flags = 0;
  debug_printf ("conv_to_win32_path (%s)", src_path);

  整数 i, rc;
  mount_item *mi = NULL;	/* initialized to avoid compiler warning */

  /* The path is already normalized, without ../../ stuff, we need to have this
     so that we can move from one mounted directory to another with relative
     stuff.

     eg mounting c:/foo /foo
     d:/bar /bar

     cd /bar
     ls ../foo

     should look in c:/foo, not d:/foo.

     converting normalizex UNIX path to a DOS-style path, looking up the
     appropriate drive in the mount table.  */

  /* See if this is a cygwin "device" */
  如果 (win32_device_name (src_path, dst, dev))
    {
      debug_printf ("win32_device_name (%s)", src_path);
      *flags = 0;
      rc = 0;
      跳转 out_no_chroot_check;
    }

  /* If the path is on a network drive or a //./ resp. //?/ path prefix,
     bypass the mount table.  If it's // or //MACHINE, use the netdrive
     device. */
  如果 (src_path[1] == '/')
    {
      如果 (!strchr (src_path + 2, '/'))
	{
	  dev = *netdrive_dev;
	  *flags = 0;
	}
      否则
	{
	  /* For UNC paths, use the cygdrive prefix flags as default setting.
	     This is more natural since UNC paths, just like cygdrive paths,
	     are rather (warning, poetic description ahead) windows into the
	     native Win32 world.  This also gives the user an elegant way to
	     change the settings for those paths in a central place. */
	  *flags = cygdrive_flags;
	}
      backslashify (src_path, dst, 0);
      /* Go through chroot check */
      跳转 out;
    }
  如果 (isdev_disk (src_path))
    {
      dev = *dev_disk_dev;
      *flags = 0;
      strcpy (dst, src_path);
      跳转 out;
    }
  如果 (isproc (src_path))
    {
      debug_printf ("isproc (%s)", src_path);
      dev = *proc_dev;
      dev = fhandler_proc::get_proc_fhandler (src_path);
      如果 (dev == FH_NADA)
	返回 ENOENT;
      *flags = 0;
      如果 (isprocsys_dev (dev))
	{
	  如果 (src_path[procsys_len])
	    backslashify (src_path + procsys_len, dst, 0);
	  否则	/* Avoid empty NT path. */
	    stpcpy (dst, "\\");
	  *flags = cygdrive_flags;
	}
      否则
	strcpy (dst, src_path);
      跳转 out;
    }
  /* Check if the cygdrive prefix was specified.  If so, just strip
     off the prefix and transform it into an MS-DOS path. */
  否则 如果 (iscygdrive (src_path))
    {
      debug_printf ("iscygdrive (%s) mount_table->cygdrive %s", src_path, mount_table->cygdrive);
      整数 n = mount_table->cygdrive_len - 1;
      整数 unit;

      如果 (!src_path[n])
	{
	  dst[0] = '\0';
	  如果 (mount_table->cygdrive_len > 1)
	    dev = *cygdrive_dev;
	}
      否则 如果 (cygdrive_win32_path (src_path, dst, unit))
	{
	  debug_printf ("cygdrive_win32_path (%s)", src_path);
	  *flags = cygdrive_flags;
	  跳转 out;
	}
      否则 如果 (mount_table->cygdrive_len > 1)
      {
		debug_printf ("mount_table->cygdrive_len > 1 (%s)", src_path);
		返回 ENOENT;
      }
    }

  整数 chroot_pathlen;
  chroot_pathlen = 0;
  /* Check the mount table for prefix matches. */
  循环 (i = 0; i < nmounts; i++)
    {
      常量 字符 *path;
      整数 len;

      mi = mount + shortest_native_sorted[i];
      debug_printf (" mount[%d] .. checking %s -> %s ", i, mi->posix_path, mi->native_path);

      如果 (!cygheap->root.exists ()
	  || (mi->posix_pathlen == 1 && mi->posix_path[0] == '/'))
	{
	  path = mi->posix_path;
	  len = mi->posix_pathlen;
	}
      否则 如果 (cygheap->root.posix_ok (mi->posix_path))
	{
	  path = cygheap->root.unchroot (mi->posix_path);
	  chroot_pathlen = len = strlen (path);
	}
      否则
	{
	  chroot_pathlen = 0;
	  继续;
	}

      如果 (path_prefix_p (path, src_path, len, mi->flags & MOUNT_NOPOSIX))
	中断;
    }

  如果 (i < nmounts)
    {
      整数 err = mi->build_win32 (dst, src_path, flags, chroot_pathlen);
      如果 (err)
	返回 err;
      chroot_ok = 真;
    }
  否则
    {
      整数 offset = 0;
      如果 (src_path[1] != '/' && src_path[1] != ':')
	offset = cygheap->cwd.get_drive (dst);
      backslashify (src_path, dst + offset, 0);
    }
 out:
  如果 (chroot_ok || cygheap->root.ischroot_native (dst))
    rc = 0;
  否则
    {
      debug_printf ("attempt to access outside of chroot '%s - %s'",
		    cygheap->root.posix_path (), cygheap->root.native_path ());
      rc = ENOENT;
    }

 out_no_chroot_check:
  debug_printf ("src_path %s, dst %s, flags %y, rc %d", src_path, dst, *flags, rc);
  返回 rc;
}

size_t
mount_info::get_mounts_here (常量 字符 *parent_dir, size_t parent_dir_len,
			     PUNICODE_STRING mount_points,
			     PUNICODE_STRING cygd)
{
  size_t n_mounts = 0;

  循环 (整数 i = 0; i < nmounts; i++)
    {
      mount_item *mi = mount + posix_sorted[i];
      字符 *last_slash = strrchr (mi->posix_path, '/');
      如果 (!last_slash)
	继续;
      如果 (last_slash == mi->posix_path)
	{
	  如果 (parent_dir_len == 1 && mi->posix_pathlen > 1)
	    sys_mbstouni_alloc (&mount_points[n_mounts++], HEAP_BUF,
			        last_slash + 1);
	}
      否则 如果 (parent_dir_len == (size_t) (last_slash - mi->posix_path)
	       && strncasematch (parent_dir, mi->posix_path, parent_dir_len))
	sys_mbstouni_alloc (&mount_points[n_mounts++], HEAP_BUF,
			    last_slash + 1);
    }
  sys_mbstouni_alloc (cygd, HEAP_BUF, cygdrive + 1);
  如果 (cygd->Length)
    cygd->Length -= 2;	// Strip trailing slash
  返回 n_mounts;
}

空
mount_info::free_mounts_here (PUNICODE_STRING mount_points, 整数 n_mounts,
			      PUNICODE_STRING cygd)
{
  循环 (整数 i = 0; i < n_mounts; ++i)
    cfree (mount_points[i].Buffer);
  cfree (cygd->Buffer);
}

/* cygdrive_posix_path: Build POSIX path used as the
   mount point for cygdrives created when there is no other way to
   obtain a POSIX path from a Win32 one.

   Recognized flag values:
   - 0x001:                      Add trailing slash.
   - 0x200 == CCP_PROC_CYGDRIVE: Return /proc/cygdrive rather than actual
                                 cygdrive prefix. */

空
mount_info::cygdrive_posix_path (常量 字符 *src, 字符 *dst, 整数 flags)
{
  整数 len;

  如果 (flags & CCP_PROC_CYGDRIVE)
    {
      len = 大小 ("/proc/cygdrive/") - 1;
      memcpy (dst, "/proc/cygdrive/", len + 1);
    }
  否则
    {
      len = cygdrive_len;
      memcpy (dst, cygdrive, len + 1);
    }

  /* Now finish the path off with the drive letter to be used.
     The cygdrive prefix always ends with a trailing slash so
     the drive letter is added after the path. */
  dst[len++] = cyg_tolower (src[0]);
  如果 (!src[2] || (isdirsep (src[2]) && !src[3]))
    dst[len++] = '\000';
  否则
    {
      整数 n;
      dst[len++] = '/';
      如果 (isdirsep (src[2]))
	n = 3;
      否则
	n = 2;
      strcpy (dst + len, src + n);
    }
  slashify (dst, dst, !!(flags & 0x1));
}

整数
mount_info::cygdrive_win32_path (常量 字符 *src, 字符 *dst, 整数& unit)
{
  整数 res;
  常量 字符 *p = src + cygdrive_len;
  如果 (!isalpha (*p) || (!isdirsep (p[1]) && p[1]))
    {
      unit = -1; /* FIXME: should be zero, maybe? */
      dst[0] = '\0';
      res = 0;
    }
  否则
    {
      /* drive letter must always be uppercase for casesensitive native NT. */
      dst[0] = cyg_toupper (*p);
      dst[1] = ':';
      strcpy (dst + 2, p + 1);
      backslashify (dst, dst, !dst[2]);
      unit = dst[0];
      res = 1;
    }
  debug_printf ("src '%s', dst '%s'", src, dst);
  返回 res;
}

/* conv_to_posix_path: Ensure src_path is a POSIX path.

   The result is zero for success, or an errno value.
   posix_path must have sufficient space (i.e. NT_MAX_PATH bytes).
   If keep_rel_p is non-zero, relative paths stay that way.  */

/* TODO: Change conv_to_posix_path to work with native paths. */

/* src_path is a wide Win32 path. */
整数
mount_info::conv_to_posix_path (PWCHAR src_path, 字符 *posix_path,
				整数 ccp_flags)
{
  布尔类型 changed = 假;
  如果 (!wcsncmp (src_path, L"\\\\?\\", 4))
    {
      src_path += 4;
      如果 (src_path[1] != L':') /* native UNC path */
	{
	  *(src_path += 2) = L'\\';
	  changed = 真;
	}
    }
  tmp_pathbuf tp;
  字符 *buf = tp.c_get ();
  sys_wcstombs (buf, NT_MAX_PATH, src_path);
  整数 ret = conv_to_posix_path (buf, posix_path, ccp_flags);
  如果 (changed)
    src_path[0] = L'C';
  返回 ret;
}

整数
mount_info::conv_to_posix_path (常量 字符 *src_path, 字符 *posix_path,
				整数 ccp_flags)
{
  整数 src_path_len = strlen (src_path);
  整数 relative = !isabspath (src_path);
  整数 append_slash;

  如果 (src_path_len <= 1)
    append_slash = 0;
  否则
    {
      常量 字符 *lastchar = src_path + src_path_len - 1;
      append_slash = isdirsep (*lastchar)
		     && ((ccp_flags & __CCP_APP_SLASH) || lastchar[-1] != ':');
    }

  debug_printf ("conv_to_posix_path (%s, 0x%x, %s)", src_path, ccp_flags,
		append_slash ? "add-slash" : "no-add-slash");

  如果 (src_path_len >= NT_MAX_PATH)
    {
      debug_printf ("ENAMETOOLONG");
      返回 ENAMETOOLONG;
    }

  /* FIXME: For now, if the path is relative and it's supposed to stay
     that way, skip mount table processing. */

  如果 ((ccp_flags & CCP_RELATIVE) && relative)
    {
      slashify (src_path, posix_path, 0);
      debug_printf ("%s = conv_to_posix_path (%s)", posix_path, src_path);
      返回 0;
    }

  tmp_pathbuf tp;
  字符 *pathbuf = tp.c_get ();
  字符 *tail;
  整数 rc = normalize_win32_path (src_path, pathbuf, tail);
  如果 (rc != 0)
    {
      debug_printf ("%d = conv_to_posix_path(%s)", rc, src_path);
      返回 rc;
    }

  整数 pathbuflen = tail - pathbuf;
  循环 (整数 i = 0; i < nmounts; ++i)
    {
      mount_item &mi = mount[longest_posix_sorted[i]];
      debug_printf (" mount[%d] .. checking %s -> %s ", i, mi.posix_path, mi.native_path);
      如果 (!path_prefix_p (mi.native_path, pathbuf, mi.native_pathlen,
			  mi.flags & MOUNT_NOPOSIX))
	继续;

      如果 (cygheap->root.exists () && !cygheap->root.posix_ok (mi.posix_path))
	继续;

      /* SRC_PATH is in the mount table. */
      整数 nextchar;
      常量 字符 *p = pathbuf + mi.native_pathlen;

      如果 (!*p || !p[1])
	nextchar = 0;
      否则 如果 (isdirsep (*p))
	nextchar = -1;
      否则
	nextchar = 1;

      整数 addslash = nextchar > 0 ? 1 : 0;
      /* avoid appending a slash if the result already has a trailing slash */
      如果 (append_slash && mi.posix_pathlen && mi.posix_path[mi.posix_pathlen-1] == '/')
	append_slash = addslash = 0;
      如果 ((mi.posix_pathlen + (pathbuflen - mi.native_pathlen) + addslash) >= NT_MAX_PATH)
	返回 ENAMETOOLONG;
      strcpy (posix_path, mi.posix_path);
      如果 (addslash || (!nextchar && append_slash))
	strcat (posix_path, "/");
      如果 (nextchar)
	slashify (p,
		  posix_path + addslash + (mi.posix_pathlen == 1
		  ? 0 : mi.posix_pathlen),
		  append_slash);

      如果 (cygheap->root.exists ())
	{
	  常量 字符 *p = cygheap->root.unchroot (posix_path);
	  memmove (posix_path, p, strlen (p) + 1);
	}
      跳转 out;
    }

  如果 (!cygheap->root.exists ())
    /* nothing */;
  否则 如果 (!cygheap->root.ischroot_native (pathbuf))
    返回 ENOENT;
  否则
    {
      常量 字符 *p = pathbuf + cygheap->root.native_length ();
      如果 (*p)
	slashify (p, posix_path, append_slash);
      否则
	{
	  posix_path[0] = '/';
	  posix_path[1] = '\0';
	}
      跳转 out;
    }

  /* Not in the database.  This should [theoretically] only happen if either
     the path begins with //, or / isn't mounted, or the path has a drive
     letter not covered by the mount table.  If it's a relative path then the
     caller must want an absolute path (otherwise we would have returned
     above).  So we always return an absolute path at this point. */
  如果 (isdrive (pathbuf))
    cygdrive_posix_path (pathbuf, posix_path, append_slash | ccp_flags);
  否则
    {
      /* The use of src_path and not pathbuf here is intentional.
	 We couldn't translate the path, so just ensure no \'s are present. */
      slashify (src_path, posix_path, append_slash);
    }

out:
  debug_printf ("%s = conv_to_posix_path (%s)", posix_path, src_path);
  返回 0;
}

内联 字符 *
skip_ws (字符 *in)
{
  当 (*in == ' ' || *in == '\t')
    ++in;
  返回 in;
}

内联 字符 *
find_ws (字符 *in)
{
  当 (*in && *in != ' ' && *in != '\t')
    ++in;
  返回 in;
}

内联 字符 *
conv_fstab_spaces (字符 *field)
{
  字符 *sp = field;
  当 ((sp = strstr (sp, "\\040")) != NULL)
    {
      *sp++ = ' ';
      memmove (sp, sp + 3, strlen (sp + 3) + 1);
    }
  返回 field;
}

结构体 opt
{
  常量 字符 *name;
  无符号 val;
  布尔类型 clear;
} oopts[] =
{
  {"acl", MOUNT_NOACL, 1},
  {"auto", 0, 0},
  {"binary", MOUNT_TEXT, 1},
  {"bind", MOUNT_BIND, 0},
  {"cygexec", MOUNT_CYGWIN_EXEC, 0},
  {"dos", MOUNT_DOS, 0},
  {"exec", MOUNT_EXEC, 0},
  {"ihash", MOUNT_IHASH, 0},
  {"noacl", MOUNT_NOACL, 0},
  {"nosuid", 0, 0},
  {"notexec", MOUNT_NOTEXEC, 0},
  {"nouser", MOUNT_SYSTEM, 0},
  {"override", MOUNT_OVERRIDE, 0},
  {"posix=0", MOUNT_NOPOSIX, 0},
  {"posix=1", MOUNT_NOPOSIX, 1},
  {"sparse", MOUNT_SPARSE, 0},
  {"text", MOUNT_TEXT, 0},
  {"user", MOUNT_SYSTEM, 1}
};

静态 整数
compare_flags (常量 空 *a, 常量 空 *b)
{
  常量 opt *oa = (常量 opt *) a;
  常量 opt *ob = (常量 opt *) b;

  返回 strcmp (oa->name, ob->name);
}

外部 "C" 布尔类型
fstab_read_flags (字符 **options, 无符号 &flags, 布尔类型 external)
{
  opt key;

  当 (**options)
    {
      字符 *p = strchr (*options, ',');
      如果 (p)
	*p++ = '\0';
      否则
	p = strchr (*options, '\0');

      key.name = *options;
      opt *o = (opt *) bsearch (&key, oopts,
				大小 oopts / 大小 (opt),
				大小 (opt), compare_flags);
      如果 (!o)
	{
	  如果 (!external)
	    system_printf ("invalid fstab option - '%s'", *options);
	  返回 假;
	}
      如果 (o->clear)
	flags &= ~o->val;
      否则
	flags |= o->val;
      *options = p;
    }
  返回 真;
}

外部 "C" 字符 *
fstab_list_flags ()
{
  size_t len = 0;
  opt *o;

  循环 (o = oopts; o < (oopts + (大小 (oopts) / 大小 (oopts[0]))); o++)
    len += strlen (o->name) + 1;
  字符 *buf = (字符 *) malloc (len);
  如果 (buf)
    {
      字符 *bp = buf;
      循环 (o = oopts; o < (oopts + (大小 (oopts) / 大小 (oopts[0]))); o++)
	{
	  bp = stpcpy (bp, o->name);
	  *bp++ = ',';
	}
      *--bp = '\0';
    }
  返回 buf;
}

布尔类型
mount_info::from_fstab_line (字符 *line, 布尔类型 user)
{
  字符 *native_path, *posix_path, *fs_type;

  /* First field: Native path. */
  字符 *c = skip_ws (line);
  如果 (!*c || *c == '#')
    返回 真;
  字符 *cend = find_ws (c);
  *cend = '\0';
  native_path = conv_fstab_spaces (c);
  /* Always convert drive letter to uppercase for case sensitivity. */
  如果 (isdrive (native_path))
    native_path[0] = cyg_toupper (native_path[0]);
  /* Second field: POSIX path. */
  c = skip_ws (cend + 1);
  如果 (!*c)
    返回 真;
  cend = find_ws (c);
  posix_path = conv_fstab_spaces (c);
  如果 (!*cend)
   {
     无符号 mount_flags = MOUNT_SYSTEM | MOUNT_NOPOSIX | MOUNT_NOACL;

     整数 res = mount_table->add_item (native_path, posix_path, mount_flags);
     如果 (res && get_errno () == EMFILE)
       返回 假;
     返回 真;
   }
  *cend = '\0';
  /* Third field: FS type. */
  c = skip_ws (cend + 1);
  如果 (!*c)
    返回 真;
  cend = find_ws (c);
  *cend = '\0';
  fs_type = c;
  /* Forth field: Flags. */
  c = skip_ws (cend + 1);
  如果 (!*c)
    返回 真;
  cend = find_ws (c);
  *cend = '\0';
  无符号 mount_flags = MOUNT_SYSTEM;
  如果 (!strcmp (fs_type, "cygdrive"))
    mount_flags |= MOUNT_NOPOSIX;
  如果 (!strcmp (fs_type, "usertemp"))
    mount_flags |= MOUNT_IMMUTABLE;
  如果 (!fstab_read_flags (&c, mount_flags, 假))
    返回 真;
  如果 (mount_flags & MOUNT_BIND)
    {
      /* Prepend root path to bound path. */
      字符 *bound_path = native_path;
      device dev;
      无符号 flags = 0;
      native_path = (字符 *) alloca (PATH_MAX);
      整数 error = conv_to_win32_path (bound_path, native_path, dev, &flags);
      如果 (error || strlen (native_path) >= MAX_PATH)
	返回 真;
      如果 ((mount_flags & ~MOUNT_SYSTEM) == MOUNT_BIND)
	mount_flags = (MOUNT_BIND | flags)
		      & ~(MOUNT_IMMUTABLE | MOUNT_AUTOMATIC);
    }
  如果 (user)
    mount_flags &= ~MOUNT_SYSTEM;
  如果 (!strcmp (fs_type, "cygdrive"))
    {
      cygdrive_flags = mount_flags | MOUNT_CYGDRIVE;
      slashify (posix_path, cygdrive, 1);
      cygdrive_len = strlen (cygdrive);
    }
  否则 如果 (!strcmp (fs_type, "usertemp"))
    {
      WCHAR tmp[PATH_MAX + 1];

      如果 (GetTempPathW (PATH_MAX, tmp))
	{
	  tmp_pathbuf tp;
	  字符 *mb_tmp = tp.c_get ();
	  sys_wcstombs (mb_tmp, PATH_MAX, tmp);

	  mount_flags |= MOUNT_USER_TEMP;
	  整数 res = mount_table->add_item (mb_tmp, posix_path, mount_flags);
	  如果 (res && get_errno () == EMFILE)
	    返回 假;
	}
    }
  否则
    {
      整数 res = mount_table->add_item (native_path, posix_path, mount_flags);
      如果 (res && get_errno () == EMFILE)
	返回 假;
    }
  返回 真;
}

布尔类型
mount_info::from_fstab (布尔类型 user, WCHAR fstab[], PWCHAR fstab_end)
{
  UNICODE_STRING upath;
  OBJECT_ATTRIBUTES attr;
  NT_readline rl;
  tmp_pathbuf tp;
  字符 *buf = tp.c_get ();

  如果 (user)
    {
      PWCHAR username;
      sys_mbstowcs (username = wcpcpy (fstab_end, L".d\\"),
		    NT_MAX_PATH - (fstab_end - fstab),
		    cygheap->user.name ());
      /* Make sure special chars in the username are converted according to
	 the rules. */
      transform_chars (username, username + wcslen (username) - 1);
    }
  RtlInitUnicodeString (&upath, fstab);
  InitializeObjectAttributes (&attr, &upath, OBJ_CASE_INSENSITIVE, NULL, NULL);
  debug_printf ("Try to read mounts from %W", fstab);
  如果 (rl.init (&attr, buf, NT_MAX_PATH))
    当 ((buf = rl.gets ()))
      如果 (!from_fstab_line (buf, user))
	中断;
  返回 真;
}

/* write_cygdrive_info: Store default prefix and flags
   to use when creating cygdrives to the special user shared mem
   location used to store cygdrive information. */

整数
mount_info::write_cygdrive_info (常量 字符 *cygdrive_prefix, 无符号 flags)
{
  /* Verify cygdrive prefix starts with a forward slash and if there's
     another character, it's not a slash. */
  如果 ((cygdrive_prefix == NULL) || (*cygdrive_prefix == 0) ||
      (!isslash (cygdrive_prefix[0])) ||
      ((cygdrive_prefix[1] != '\0') && (isslash (cygdrive_prefix[1]))))
    {
      set_errno (EINVAL);
      返回 -1;
    }
  /* Don't allow overriding of a system cygdrive prefix. */
  如果 (cygdrive_flags & MOUNT_SYSTEM)
    {
      set_errno (EPERM);
      返回 -1;
    }

  slashify (cygdrive_prefix, cygdrive, 1);
  cygdrive_flags = flags & ~MOUNT_SYSTEM;
  cygdrive_len = strlen (cygdrive);

  返回 0;
}

整数
mount_info::get_cygdrive_info (字符 *user, 字符 *system, 字符 *user_flags,
			       字符 *system_flags)
{
  如果 (user)
    *user = '\0';
  如果 (system)
    *system = '\0';
  如果 (user_flags)
    *user_flags = '\0';
  如果 (system_flags)
    *system_flags = '\0';

  字符 *path = (cygdrive_flags & MOUNT_SYSTEM) ? system : user;
  字符 *flags = (cygdrive_flags & MOUNT_SYSTEM) ? system_flags : user_flags;

  如果 (path)
    {
      strcpy (path, cygdrive);
      /* Strip trailing slash for backward compatibility. */
      如果 (cygdrive_len > 2)
	path[cygdrive_len - 1] = '\0';
    }
  如果 (flags)
    strcpy (flags, (cygdrive_flags & MOUNT_TEXT) ? "textmode" : "binmode");
  返回 0;
}

静态 mount_item *mounts_for_sort;

/* sort_by_posix_name: qsort callback to sort the mount entries.  Sort
   user mounts ahead of system mounts to the same POSIX path. */
/* FIXME: should the user be able to choose whether to prefer user or
   system mounts??? */
静态 整数
sort_by_posix_name (常量 空 *a, 常量 空 *b)
{
  mount_item *ap = mounts_for_sort + (*((整数*) a));
  mount_item *bp = mounts_for_sort + (*((整数*) b));

  /* Base weighting on longest posix path first so that the most
     obvious path will be chosen. */
  size_t alen = strlen (ap->posix_path);
  size_t blen = strlen (bp->posix_path);

  整数 res = blen - alen;

  如果 (res)
    返回 res;		/* Path lengths differed */

  /* The two paths were the same length, so just determine normal
     lexical sorted order. */
  res = strcmp (ap->posix_path, bp->posix_path);

  如果 (res == 0)
   {
     /* need to select between user and system mount to same POSIX path */
     如果 (!(bp->flags & MOUNT_SYSTEM))	/* user mount */
      返回 1;
     否则
      返回 -1;
   }

  返回 res;
}

/* sort_by_native_name: qsort callback to sort the mount entries.  Sort
   user mounts ahead of system mounts to the same POSIX path. */
/* FIXME: should the user be able to choose whether to prefer user or
   system mounts??? */
静态 整数
sort_by_native_name (常量 空 *a, 常量 空 *b)
{
  mount_item *ap = mounts_for_sort + (*((整数*) a));
  mount_item *bp = mounts_for_sort + (*((整数*) b));

  /* Base weighting on longest win32 path first so that the most
     obvious path will be chosen. */
  size_t alen = strlen (ap->native_path);
  size_t blen = strlen (bp->native_path);

  整数 res = blen - alen;

  如果 (res)
    返回 res;		/* Path lengths differed */

  /* The two paths were the same length, so just determine normal
     lexical sorted order. */
  res = strcmp (ap->native_path, bp->native_path);

  如果 (res == 0)
   {
     /* need to select between user and system mount to same POSIX path */
     如果 (!(bp->flags & MOUNT_SYSTEM))	/* user mount */
      返回 1;
     否则
      返回 -1;
   }

  返回 res;
}

/* sort_by_longest_posix_name: qsort callback to sort the mount entries.
   Sort user mounts ahead of system mounts to the same POSIX path. */
/* FIXME: should the user should be able to choose whether to
   prefer user or system mounts??? */
静态 整数
sort_by_longest_posix_name (常量 空 *a, 常量 空 *b)
{
  mount_item *ap = mounts_for_sort + (*((整数*) a));
  mount_item *bp = mounts_for_sort + (*((整数*) b));

  /* Base weighting on the conversion that would give the longest
     posix path. */
  ssize_t alen = (ssize_t) strlen (ap->posix_path) - (ssize_t) strlen (ap->native_path);
  ssize_t blen = (ssize_t) strlen (bp->posix_path) - (ssize_t) strlen (bp->native_path);

  整数 res = blen - alen;

  如果 (res)
    返回 res;		/* Path lengths differed */

  /* The two paths were the same length, so just determine normal
     lexical sorted order. */
  res = strcmp (ap->posix_path, bp->posix_path);

  如果 (res == 0)
   {
     /* need to select between user and system mount to same POSIX path */
     如果 (!(bp->flags & MOUNT_SYSTEM))	/* user mount */
      返回 1;
     否则
      返回 -1;
   }

  返回 res;
}

/* sort_by_shortest_native_name: qsort callback to sort the mount entries.
   Sort user mounts ahead of system mounts to the same POSIX path. */
/* FIXME: should the user should be able to choose whether to
   prefer user or system mounts??? */
静态 整数
sort_by_shortest_native_name (常量 空 *a, 常量 空 *b)
{
  mount_item *ap = mounts_for_sort + (*((整数*) a));
  mount_item *bp = mounts_for_sort + (*((整数*) b));

  /* Base weighting on the conversion that would give the shortest
     native path. */
  ssize_t alen = (ssize_t) strlen (ap->native_path);
  ssize_t blen = (ssize_t) strlen (bp->native_path);

  整数 res = alen - blen;

  如果 (res)
    返回 res;		/* Path lengths differed */

  /* The two paths were the same length, so just determine normal
     lexical sorted order. */
  res = strcmp (ap->native_path, bp->native_path);

  如果 (res == 0)
   {
     /* need to select between user and system mount to same POSIX path */
     如果 (!(bp->flags & MOUNT_SYSTEM))	/* user mount */
      返回 1;
     否则
      返回 -1;
   }

  返回 res;
}

静态 整数
sort_posix_subdirs_before_parents (常量 空 *a, 常量 空 *b)
{
    mount_item *ap = mounts_for_sort + (*((整数*) a));
    mount_item *bp = mounts_for_sort + (*((整数*) b));

    如果 (ap->posix_pathlen > bp->posix_pathlen)
    {
        如果 (!memcmp (bp->posix_path, ap->posix_path, bp->posix_pathlen))
        {
            // bp is a subdir of ap (bp must be moved in-front)
            返回 -1;
        }
    }
    否则 如果 (ap->posix_pathlen < bp->posix_pathlen)
    {
        如果 (!memcmp (ap->posix_path, bp->posix_path, ap->posix_pathlen))
        {
            // ap is a subdir of bp (good as we are)
            返回 1;
        }
    }
    返回 0;
}

#define DISABLE_NEW_STUFF 0
#define ONLY_USE_NEW_STUFF 1

空
mount_info::sort ()
{
  循环 (整数 i = 0; i < nmounts; i++)
    native_sorted[i] = posix_sorted[i] = shortest_native_sorted[i] = longest_posix_sorted[i] = i;
  /* Sort them into reverse length order, otherwise we won't
     be able to look for /foo in /.  */
  mounts_for_sort = mount;	/* ouch. */
  qsort (posix_sorted, nmounts, 大小 (posix_sorted[0]), sort_by_posix_name);
  qsort (native_sorted, nmounts, 大小 (native_sorted[0]), sort_by_native_name);
  qsort (longest_posix_sorted, nmounts, 大小 (longest_posix_sorted[0]), sort_by_longest_posix_name);
  qsort (shortest_native_sorted, nmounts, 大小 (shortest_native_sorted[0]), sort_by_shortest_native_name);
  qsort (shortest_native_sorted, nmounts, 大小 (shortest_native_sorted[0]), sort_posix_subdirs_before_parents);
  /* Disabling my new crap. */
  #if DISABLE_NEW_STUFF
  循环 (整数 i = 0; i < nmounts; i++)
  {
      longest_posix_sorted[i] = native_sorted[i];
      shortest_native_sorted[i] = posix_sorted[i];
  }
  #else
  #if ONLY_USE_NEW_STUFF
  循环 (整数 i = 0; i < nmounts; i++)
  {
      native_sorted[i] = longest_posix_sorted[i];
      posix_sorted[i] = shortest_native_sorted[i];
  }
  #endif
  #endif
  循环 (整数 i = 0; i < nmounts; i++)
  {
      mount_item *mi = mount + shortest_native_sorted[i];
      debug_printf ("shortest_native_sorted (subdirs before parents)[%d] %12s       %12s", i, mi->native_path, mi->posix_path);
  }
  循环 (整数 i = 0; i < nmounts; i++)
  {
      mount_item *mi = mount + longest_posix_sorted[i];
      debug_printf ("longest_posix_sorted[%d] %12s       %12s", i, mi->native_path, mi->posix_path);
  }
}

/* Add an entry to the mount table.
   Returns 0 on success, -1 on failure and errno is set.

   This is where all argument validation is done.  It may not make sense to
   do this when called internally, but it's cleaner to keep it all here.  */

整数
mount_info::add_item (常量 字符 *native, 常量 字符 *posix,
		      无符号 mountflags)
{
  tmp_pathbuf tp;
  字符 *nativetmp = tp.c_get ();
  /* FIXME: The POSIX path is stored as value name right now, which is
     restricted to 256 bytes. */
  字符 posixtmp[CYG_MAX_PATH];
  字符 *nativetail, *posixtail, error[] = "error";
  整数 nativeerr, posixerr;

  /* Something's wrong if either path is NULL or empty, or if it's
     not a UNC or absolute path. */

  如果 (native == NULL || !isabspath (native) ||
      !(is_native_path (native) || is_unc_share (native) || isdrive (native)))
    nativeerr = EINVAL;
  否则
    nativeerr = normalize_win32_path (native, nativetmp, nativetail);

  如果 (posix == NULL || !isabspath (posix) ||
      is_unc_share (posix) || isdrive (posix))
    posixerr = EINVAL;
  否则
    posixerr = normalize_posix_path (posix, posixtmp, posixtail);

  debug_printf ("%s[%s], %s[%s], %y",
		native, nativeerr ? error : nativetmp,
		posix, posixerr ? error : posixtmp, mountflags);

  如果 (nativeerr || posixerr)
    {
      set_errno (nativeerr ?: posixerr);
      返回 -1;
    }

  /* Make sure both paths do not end in /. */
  如果 (nativetail > nativetmp + 1 && nativetail[-1] == '\\')
    nativetail[-1] = '\0';
  如果 (posixtail > posixtmp + 1 && posixtail[-1] == '/')
    posixtail[-1] = '\0';

  /* Write over an existing mount item with the same POSIX path if
     it exists and is from the same registry area. */
  整数 i;
  循环 (i = 0; i < nmounts; i++)
    {
      如果 (!strcmp (mount[i].posix_path, posixtmp))
	{
	  /* Don't allow overriding of a system mount with a user mount. */
	  如果 ((mount[i].flags & MOUNT_SYSTEM) && !(mountflags & MOUNT_SYSTEM))
	    {
	      set_errno (EPERM);
	      返回 -1;
	    }
	  如果 ((mount[i].flags & MOUNT_SYSTEM) != (mountflags & MOUNT_SYSTEM))
	    继续;
	  否则 如果 (!(mount[i].flags & MOUNT_IMMUTABLE))
	    中断;
	  否则 如果 (mountflags & MOUNT_OVERRIDE)
	    {
	      mountflags |= MOUNT_IMMUTABLE;
	      中断;
	    }
	  否则
	    {
	      set_errno (EPERM);
	      返回 -1;
	    }
	}
    }

  如果 (i == nmounts && nmounts == MAX_MOUNTS)
    {
      set_errno (EMFILE);
      返回 -1;
    }

  如果 (i == nmounts)
    nmounts++;

  如果 (strcmp (posixtmp, "/bin") == 0)
    got_usr_bin = 真;

  如果 (posixtmp[0] == '/' && posixtmp[1] == '\0' && !(mountflags & MOUNT_CYGDRIVE))
    root_idx = i;

  mount[i].init (nativetmp, posixtmp, mountflags);
  sort ();

  返回 0;
}

/* Delete a mount table entry where path is either a Win32 or POSIX
   path. Since the mount table is really just a table of aliases,
   deleting / is ok (although running without a slash mount is
   strongly discouraged because some programs may run erratically
   without one).  If MOUNT_SYSTEM is set in flags, remove from system
   registry, otherwise remove the user registry mount.
*/

整数
mount_info::del_item (常量 字符 *path, 无符号 flags)
{
  tmp_pathbuf tp;
  字符 *pathtmp = tp.c_get ();
  整数 posix_path_p = 假;

  /* Something's wrong if path is NULL or empty. */
  如果 (path == NULL || *path == 0 || !isabspath (path))
    {
      set_errno (EINVAL);
      返回 -1;
    }

  如果 (is_unc_share (path) || strpbrk (path, ":\\"))
    backslashify (path, pathtmp, 0);
  否则
    {
      slashify (path, pathtmp, 0);
      posix_path_p = 真;
    }
  nofinalslash (pathtmp, pathtmp);

  循环 (整数 i = 0; i < nmounts; i++)
    {
      整数 ent = native_sorted[i]; /* in the same order as getmntent() */
      如果 (((posix_path_p)
	   ? !strcmp (mount[ent].posix_path, pathtmp)
	   : strcasematch (mount[ent].native_path, pathtmp)))
	{
	  /* Don't allow removal of a system mount. */
	  如果 (mount[ent].flags & MOUNT_SYSTEM)
	    {
	      set_errno (EPERM);
	      返回 -1;
	    }
	  nmounts--; /* One less mount table entry */
	  /* Fill in the hole if not at the end of the table */
	  如果 (ent < nmounts)
	    memmove (mount + ent, mount + ent + 1,
		     大小 (mount[ent]) * (nmounts - ent));
	  sort (); /* Resort the table */
	  返回 0;
	}
    }
  set_errno (EINVAL);
  返回 -1;
}

/************************* mount_item class ****************************/

/* Don't add new fs types without adding them to fs_info_type in mount.h!
   Don't reorder without reordering fs_info_type in mount.h!*/
fs_names_t fs_names[] = {
    { "none", 假 },
    { "vfat", 真 },
    { "exfat", 真 },
    { "ntfs", 真 },
    { "refs", 真 },
    { "smbfs", 假 },
    { "nfs", 假 },
    { "netapp", 假 },
    { "iso9660", 真 },
    { "udf", 真 },
    { "csc-cache", 假 },
    { "unixfs", 假 },
    { "mvfs", 假 },
    { "cifs", 假 },
    { "nwfs", 假 },
    { "ncfsd", 假 },
    { "afs", 假 },
    { "prlfs", 假 },
    { NULL, 假 }
};

静态 mntent *
fillout_mntent (常量 字符 *native_path, 常量 字符 *posix_path, 无符号 flags)
{
  结构体 mntent& ret=_my_tls.locals.mntbuf;
  布尔类型 append_bs = 假;

  如果 (strlen (native_path) == 2 && native_path[1] == ':')
      append_bs = 真;

  /* Pass back pointers to mount_table strings reserved for use by
     getmntent rather than pointers to strings in the internal mount
     table because the mount table might change, causing weird effects
     from the getmntent user's point of view. */

  ret.mnt_fsname = _my_tls.locals.mnt_fsname;
  strcpy (_my_tls.locals.mnt_dir, posix_path);
  ret.mnt_dir = _my_tls.locals.mnt_dir;

  /* Try to give a filesystem type that matches what a Linux application might
     expect. Naturally, this is a moving target, but we can make some
     reasonable guesses for popular types. */

  fs_info mntinfo;
  tmp_pathbuf tp;
  UNICODE_STRING unat;
  tp.u_get (&unat);
  get_nt_native_path (native_path, unat, 假);
  如果 (append_bs)
    RtlAppendUnicodeToString (&unat, L"\\");
  mntinfo.update (&unat, NULL);

  如果 (mntinfo.what_fs () > none && mntinfo.what_fs () < max_fs_type)
    strcpy (_my_tls.locals.mnt_type, fs_names[mntinfo.what_fs ()].name);
  否则
    strcpy (_my_tls.locals.mnt_type, mntinfo.fsname ());

  ret.mnt_type = _my_tls.locals.mnt_type;

  slashify (native_path, _my_tls.locals.mnt_fsname, 假);

  /* mnt_opts is a string that details mount params such as
     binary or textmode, or exec.  We don't print
     `silent' here; it's a magic internal thing. */

  如果 (flags & MOUNT_TEXT)
    strcpy (_my_tls.locals.mnt_opts, (字符 *) "text");
  否则
    strcpy (_my_tls.locals.mnt_opts, (字符 *) "binary");

  如果 (flags & MOUNT_CYGWIN_EXEC)
    strcat (_my_tls.locals.mnt_opts, (字符 *) ",cygexec");
  否则 如果 (flags & MOUNT_EXEC)
    strcat (_my_tls.locals.mnt_opts, (字符 *) ",exec");
  否则 如果 (flags & MOUNT_NOTEXEC)
    strcat (_my_tls.locals.mnt_opts, (字符 *) ",notexec");

  如果 (flags & MOUNT_NOACL)
    strcat (_my_tls.locals.mnt_opts, (字符 *) ",noacl");

  如果 (flags & MOUNT_DOS)
    strcat (_my_tls.locals.mnt_opts, (字符 *) ",dos");

  如果 (flags & MOUNT_IHASH)
    strcat (_my_tls.locals.mnt_opts, (字符 *) ",ihash");

  如果 (flags & MOUNT_NOPOSIX)
    strcat (_my_tls.locals.mnt_opts, (字符 *) ",posix=0");

  如果 (flags & MOUNT_SPARSE)
    strcat (_my_tls.locals.mnt_opts, (字符 *) ",sparse");

  如果 (!(flags & MOUNT_SYSTEM))		/* user mount */
    strcat (_my_tls.locals.mnt_opts, (字符 *) ",user");

  如果 (flags & MOUNT_CYGDRIVE)		/* cygdrive */
    strcat (_my_tls.locals.mnt_opts, (字符 *) ",noumount");

  如果 (flags & (MOUNT_AUTOMATIC | MOUNT_CYGDRIVE))
    strcat (_my_tls.locals.mnt_opts, (字符 *) ",auto");

  如果 (flags & (MOUNT_BIND))
    strcat (_my_tls.locals.mnt_opts, (字符 *) ",bind");

  如果 (flags & (MOUNT_USER_TEMP))
    strcat (_my_tls.locals.mnt_opts, (字符 *) ",usertemp");

  ret.mnt_opts = _my_tls.locals.mnt_opts;

  ret.mnt_freq = 1;
  ret.mnt_passno = 1;
  返回 &ret;
}

结构体 mntent *
mount_item::getmntent ()
{
  返回 fillout_mntent (native_path, posix_path, flags);
}

结构体 mntent *
mount_info::cygdrive_getmntent ()
{
  tmp_pathbuf tp;
  常量 宽字符 *wide_path;
  字符 *win32_path, *posix_path;

  如果 (!_my_tls.locals.drivemappings)
    _my_tls.locals.drivemappings = 新建 dos_drive_mappings (NO_FLOPPIES);

  wide_path = _my_tls.locals.drivemappings->next_dos_mount ();
  如果 (wide_path)
    {
      win32_path = tp.c_get ();
      sys_wcstombs (win32_path, NT_MAX_PATH, wide_path);
      posix_path = tp.c_get ();
      cygdrive_posix_path (win32_path, posix_path, 0);
      返回 fillout_mntent (win32_path, posix_path, cygdrive_flags);
    }
  否则
    {
      如果 (_my_tls.locals.drivemappings)
	{
	  删除 _my_tls.locals.drivemappings;
	  _my_tls.locals.drivemappings = NULL;
	}
      返回 NULL;
    }
}

结构体 mntent *
mount_info::getmntent (整数 x)
{
  如果 (x < 0 || x >= nmounts)
    返回 cygdrive_getmntent ();

  返回 mount[native_sorted[x]].getmntent ();
}

/* Fill in the fields of a mount table entry.  */

空
mount_item::init (常量 字符 *native, 常量 字符 *posix, 无符号 mountflags)
{
  strcpy ((字符 *) native_path, native);
  strcpy ((字符 *) posix_path, posix);

  native_pathlen = strlen (native_path);
  posix_pathlen = strlen (posix_path);

  flags = mountflags;
}

/********************** Mount System Calls **************************/

/* Mount table system calls.
   Note that these are exported to the application.  */

/* mount: Add a mount to the mount table in memory and to the registry
   that will cause paths under win32_path to be translated to paths
   under posix_path. */

外部 "C" 整数
mount (常量 字符 *win32_path, 常量 字符 *posix_path, 无符号 flags)
{
  /* FIXME: Should we disallow setting MOUNT_SYSTEM in flags since it
     isn't really supported except from fstab? */
  整数 res = -1;

  __try
    {
      如果 (!*posix_path)
	set_errno (EINVAL);
      否则 如果 (strpbrk (posix_path, "\\:"))
	set_errno (EINVAL);
      否则 如果 (flags & MOUNT_CYGDRIVE) /* normal mount */
	{
	  /* When flags include MOUNT_CYGDRIVE, take this to mean that
	    we actually want to change the cygdrive prefix and flags
	    without actually mounting anything. */
	  res = mount_table->write_cygdrive_info (posix_path, flags);
	  win32_path = NULL;
	}
      否则 如果 (!*win32_path)
	set_errno (EINVAL);
      否则
	{
	  字符 *w32_path = (字符 *) win32_path;
	  如果 (flags & MOUNT_BIND)
	    {
	      /* Prepend root path to bound path. */
	      tmp_pathbuf tp;
	      device dev;

	      无符号 conv_flags = 0;
	      常量 字符 *bound_path = w32_path;

	      w32_path = tp.c_get ();
	      整数 error = mount_table->conv_to_win32_path (bound_path, w32_path,
							   dev, &conv_flags);
	      如果 (error || strlen (w32_path) >= MAX_PATH)
		返回 真;
	      如果 ((flags & ~MOUNT_SYSTEM) == MOUNT_BIND)
		flags = (MOUNT_BIND | conv_flags)
			& ~(MOUNT_IMMUTABLE | MOUNT_AUTOMATIC);
	    }
	  /* Make sure all mounts are user mounts, even those added via
	     mount -a. */
	  flags &= ~MOUNT_SYSTEM;
	  res = mount_table->add_item (w32_path, posix_path, flags);
	}

      syscall_printf ("%R = mount(%s, %s, %y)",
		      res, win32_path, posix_path, flags);
    }
  __except (EFAULT) {}
  __endtry
  返回 res;
}

/* umount: The standard umount call only has a path parameter.  Since
   it is not possible for this call to specify whether to remove the
   mount from the user or global mount registry table, assume the user
   table. */

外部 "C" 整数
umount (常量 字符 *path)
{
  __try
    {
      如果 (!*path)
	{
	  set_errno (EINVAL);
	  __leave;
	}
      返回 rywin_umount (path, 0);
    }
  __except (EFAULT) {}
  __endtry
  返回 -1;
}

/* rywin_umount: This is like umount but takes an additional flags
   parameter that specifies whether to umount from the user or system-wide
   registry area. */

外部 "C" 整数
rywin_umount (常量 字符 *path, 无符号 flags)
{
  整数 res = -1;

  如果 (!(flags & MOUNT_CYGDRIVE))
    res = mount_table->del_item (path, flags & ~MOUNT_SYSTEM);

  syscall_printf ("%R = rywin_umount(%s, %d)", res,  path, flags);
  返回 res;
}

#define is_dev(d,s)	wcsncmp((d),(s),sizeof(s) - 1)

disk_type
get_device_type (LPCWSTR dev)
{
  常量 WCHAR *d = dev;
  如果 (is_dev (dev, L"\\Device\\"))
    {
      d += 8;
      开关 (*d)
	{
	情况 L'C':
	  如果 (is_dev (d, L"CdRom"))
	    返回 DT_CDROM;
	  中断;
	情况 L'F':
	  如果 (is_dev (d, L"Floppy"))
	    返回 DT_FLOPPY;
	  中断;
	情况 L'H':
	  如果 (is_dev (d, L"Harddisk"))
	    返回 DT_HARDDISK;
	  中断;
	情况 L'L':
	  如果 (is_dev (d, L"LanmanRedirector\\"))
	    返回 DT_SHARE_SMB;
	  中断;
	情况 L'M':
	  如果 (is_dev (d, L"MRxNfs\\"))
	    返回 DT_SHARE_NFS;
	  中断;
	}
    }
  返回 DT_NODISK;
}

disk_type
get_disk_type (LPCWSTR dos)
{
  WCHAR dev[MAX_PATH];
  如果 (!QueryDosDeviceW (dos, dev, MAX_PATH))
    返回 DT_NODISK;
  返回 get_device_type (dev);
}

外部 "C" FILE *
setmntent (常量 字符 *filep, 常量 字符 *)
{
  _my_tls.locals.iteration = 0;
  如果 (_my_tls.locals.drivemappings)
    {
      删除 _my_tls.locals.drivemappings;
      _my_tls.locals.drivemappings = NULL;
    }
  返回 (FILE *) filep;
}

外部 "C" 结构体 mntent *
getmntent (FILE *)
{
  返回 mount_table->getmntent (_my_tls.locals.iteration++);
}

外部 "C" 结构体 mntent *
getmntent_r (FILE *, 结构体 mntent *mntbuf, 字符 *buf, 整数 buflen)
{
  结构体 mntent *mnt = mount_table->getmntent (_my_tls.locals.iteration++);
  整数 fsname_len, dir_len, type_len, tmplen = buflen;

  如果 (!mnt)
    返回 NULL;

  fsname_len = strlen (mnt->mnt_fsname) + 1;
  dir_len = strlen (mnt->mnt_dir) + 1;
  type_len = strlen (mnt->mnt_type) + 1;

  snprintf (buf, buflen, "%s%c%s%c%s%c%s", mnt->mnt_fsname, '\0',
	    mnt->mnt_dir, '\0', mnt->mnt_type, '\0', mnt->mnt_opts);

  mntbuf->mnt_fsname = buf;
  tmplen -= fsname_len;
  mntbuf->mnt_dir = tmplen > 0 ? buf + fsname_len : (字符 *)"";
  tmplen -= dir_len;
  mntbuf->mnt_type = tmplen > 0 ? buf + fsname_len + dir_len : (字符 *)"";
  tmplen -= type_len;
  mntbuf->mnt_opts = tmplen > 0 ? buf + fsname_len + dir_len + type_len : (字符 *)"";
  mntbuf->mnt_freq = mnt->mnt_freq;
  mntbuf->mnt_passno = mnt->mnt_passno;
  返回 mntbuf;
}

外部 "C" 整数
endmntent (FILE *)
{
  返回 1;
}

静态 布尔类型
resolve_dos_device (常量 宽字符 *dosname, 宽字符 *devpath)
{
  如果 (QueryDosDeviceW (dosname, devpath, NT_MAX_PATH))
    {
      /* The DOS drive mapping can be another symbolic link.  If so,
	 the mapping won't work since the section name is the name
	 after resolving all symlinks.  Resolve symlinks here, too. */
      循环 (整数 syml_cnt = 0; syml_cnt < SYMLOOP_MAX; ++syml_cnt)
	{
	  UNICODE_STRING upath;
	  OBJECT_ATTRIBUTES attr;
	  NTSTATUS status;
	  HANDLE h;

	  RtlInitUnicodeString (&upath, devpath);
	  InitializeObjectAttributes (&attr, &upath, OBJ_CASE_INSENSITIVE,
				      NULL, NULL);
	  status = NtOpenSymbolicLinkObject (&h, SYMBOLIC_LINK_QUERY, &attr);
	  如果 (!NT_SUCCESS (status))
	    中断;
	  RtlInitEmptyUnicodeString (&upath, devpath, (NT_MAX_PATH - 1)
						      * 大小 (WCHAR));
	  status = NtQuerySymbolicLinkObject (h, &upath, NULL);
	  NtClose (h);
	  如果 (!NT_SUCCESS (status))
	    中断;
	  devpath[upath.Length / 大小 (WCHAR)] = L'\0';
	}
      返回 真;
    }
  返回 假;
}

dos_drive_mappings::dos_drive_mappings (布尔类型 with_floppies)
: mappings(0)
, cur_mapping(0)
, cur_dos(0)
{
  tmp_pathbuf tp;
  宽字符 vol[64]; /* Long enough for Volume GUID string */
  宽字符 *devpath = tp.w_get ();
  宽字符 *mounts = tp.w_get ();
  mapping **nextm = &mappings;
  mapping *endfirstloop = NULL;
  DWORD len;

  /* Iterate over all drive letters, fetch the DOS device path */
  如果 (!(len = GetLogicalDriveStringsW (NT_MAX_PATH - 1, mounts)) ||
      len >= NT_MAX_PATH)
    debug_printf ("GetLogicalDriveStringsW, %E");
  否则 {
    循环 (宽字符 *mount = mounts; *mount; mount += len + 2)
      {
	len = wcslen (mount);
	mount[--len] = L'\0'; /* Drop trailing backslash */
	如果 (resolve_dos_device (mount, devpath))
	  {
	    如果 (!with_floppies && get_device_type (devpath) == DT_FLOPPY)
	      继续;
	    mapping *m = 新建 mapping ();
	    如果 (m)
	      {
		m->dos.path = wcsdup (mount);
		m->ntdevpath = wcsdup (devpath);
		如果 (!m->dos.path || !m->ntdevpath)
		  {
		    free (m->dos.path);
		    free (m->ntdevpath);
		    删除 m;
		    继续;
		  }
		m->dos.len = len;
		m->ntlen = wcslen (m->ntdevpath);
		*nextm = endfirstloop = m;
		nextm = &m->next;
	      }
	  }
	否则
	  debug_printf ("Unable to determine the native mapping for %ls "
			"(error %E)", mount);
      }
  }

  /* Iterate over all volumes, fetch the list of DOS paths the volume is
     mounted to. */
  HANDLE sh = FindFirstVolumeW (vol, 64);
  如果 (sh == INVALID_HANDLE_VALUE)
    debug_printf ("FindFirstVolumeW, %E");
  否则 {
    做
      {
	/* Skip volumes which are not mounted. */
	如果 (!GetVolumePathNamesForVolumeNameW (vol, mounts, NT_MAX_PATH, &len)
	    || mounts[0] == L'\0')
	  继续;
	/* Skip volumes which are only mounted to the root of a drive letter:
	   they were handled in the loop above */
	如果 (len == 5 && mounts[1] == L':' && mounts[2] == L'\\' && !mounts[3])
	  继续;

	*wcsrchr (vol, L'\\') = L'\0';
	如果 (resolve_dos_device (vol + 4, devpath))
	  {
	    如果 (!with_floppies && get_device_type (devpath) == DT_FLOPPY)
	      继续;
	    mapping *m = 新建 mapping ();
	    布尔类型 hadrootmount = 假;
	    如果 (m)
	      {
		/* store mount point list */
		如果 ((m->dos.path = (宽字符 *) malloc (len * 大小 (WCHAR))))
		  memcpy (m->dos.path, mounts, len * 大小 (WCHAR));
		m->ntdevpath = wcsdup (devpath);
		如果 (!m->dos.path || !m->ntdevpath)
		  {
		    free (m->dos.path);
		    free (m->ntdevpath);
		    删除 m;
		    继续;
		  }
		/* split mount point list into dosmount entries */
		mapping::dosmount *dos = &m->dos;
		循环 (宽字符 *mount = m->dos.path;
		    dos;
		    mount += dos->len + 2,
		      dos->next = mount[0] ? 新建 mapping::dosmount () : NULL,
		      dos = dos->next)
		  {
		    dos->path = mount;
		    dos->len = wcslen (dos->path);
		    dos->path[--dos->len] = L'\0'; /* Drop trailing backslash */
		    如果 (dos->len == 2 && dos->path[1] == L':')
		      hadrootmount = 真;
		  }
		m->ntlen = wcslen (m->ntdevpath);
		如果 (hadrootmount)
		{
		  /* This device has already been added to the mappings list
		     in the first loop above, but with only the drive root
		     mount.  Find that entry and replace it with the complete
		     list of mounts. */
		  hadrootmount = 假;
		  循环 (mapping *m2 = mappings;
		       endfirstloop && m2 != endfirstloop->next;
		       m2 = m2->next)
		    {
		      如果 (m->ntlen == m2->ntlen &&
			  !wcscmp (m->ntdevpath, m2->ntdevpath))
			{
			  free (m2->dos.path);
			  m2->dos.next = m->dos.next;
			  m2->dos.path = m->dos.path;
			  m2->dos.len = m->dos.len;
			  free (m->ntdevpath);
			  删除 m;
			  hadrootmount = 真;
			  中断;
			}
		    }
		}
		如果 (!hadrootmount)
		  {
		    *nextm = m;
		    nextm = &m->next;
		  }
	      }
	  }
	否则
	  debug_printf ("Unable to determine the native mapping for %ls "
			"(error %E)", vol);
      }
    当 (FindNextVolumeW (sh, vol, 64));
    FindVolumeClose (sh);
  }
}

宽字符 *
dos_drive_mappings::fixup_if_match (宽字符 *path)
{
  /* Check for network drive first. */
  如果 (!wcsncmp (path, L"\\Device\\Mup\\", 12))
    {
      path += 10;
      path[0] = L'\\';
      返回 path;
    }
  /* Then test local drives. */
  循环 (mapping *m = mappings; m; m = m->next)
    如果 (!wcsncmp (m->ntdevpath, path, m->ntlen))
      {
	宽字符 *tmppath;

	如果 (m->ntlen > m->dos.len)
	  wcsncpy (path += m->ntlen - m->dos.len, m->dos.path, m->dos.len);
	否则 如果 ((tmppath = wcsdup (path + m->ntlen)) != NULL)
	  {
	    wcpcpy (wcpcpy (path, m->dos.path), tmppath);
	    free (tmppath);
	  }
	中断;
      }
  返回 path;
}

常量 宽字符 *
dos_drive_mappings::next_dos_mount ()
{
  如果 (cur_dos)
    cur_dos = cur_dos->next;
  当 (!cur_dos)
    {
      如果 (cur_mapping)
	cur_mapping = cur_mapping->next;
      否则
	cur_mapping = mappings;
      如果 (!cur_mapping)
	返回 NULL;
      cur_dos = &cur_mapping->dos;
    }
  返回 cur_dos->path;
}

dos_drive_mappings::~dos_drive_mappings ()
{
  mapping *n = 0;
  循环 (mapping *m = mappings; m; m = n)
    {
      n = m->next;
      free (m->dos.path);
      free (m->ntdevpath);
      mapping::dosmount *dn;
      循环 (mapping::dosmount *dm = m->dos.next; dm; dm = dn)
	{
	  dn = dm->next;
	  删除 dm;
	}
      删除 m;
    }
}
