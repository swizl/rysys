/* fhandler_procsys.cc: fhandler for native NT namespace.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include <stdlib.h>
#include "cygerrno.h"
#include "security.h"
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#include <winioctl.h>
#include "ntdll.h"
#include "tls_pbuf.h"

#include <dirent.h>

/* Path of the /proc/sys filesystem */
常量 字符 procsys[] = "/proc/sys";
常量 size_t procsys_len = 大小 (procsys) - 1;

#define mk_unicode_path(p) \
	WCHAR namebuf[strlen (get_name ()) + 1]; \
	{ \
	  const char *from; \
	  PWCHAR to; \
	  for (to = namebuf, from = get_name () + procsys_len; *from; \
	       to++, from++) \
	    /* The NT device namespace is ASCII only. */ \
	    *to = (*from == '/') ? L'\\' : (WCHAR) *from; \
	  if (to == namebuf) \
	    *to++ = L'\\'; \
	  *to = L'\0'; \
	  RtlInitUnicodeString ((p), namebuf); \
	}

virtual_ftype_t
fhandler_procsys::exists (结构体 stat *buf)
{
  UNICODE_STRING path;
  UNICODE_STRING dir;
  OBJECT_ATTRIBUTES attr;
  IO_STATUS_BLOCK io;
  NTSTATUS status;
  HANDLE h;
  FILE_BASIC_INFORMATION fbi;
  布尔类型 internal = 假;
  布尔类型 desperate_parent_check = 假;
  /* Default device type is character device. */
  virtual_ftype_t file_type = virt_chr;

  如果 (strlen (get_name ()) == procsys_len)
    返回 virt_rootdir;
  mk_unicode_path (&path);

  /* Try to open parent dir.  If it works, the object is definitely
     an object within the internal namespace.  We don't need to test
     it for being a file or dir on the filesystem anymore.  If the
     error is STATUS_OBJECT_TYPE_MISMATCH, we know that the file
     itself is external.  Otherwise we don't know. */
  RtlSplitUnicodePath (&path, &dir, NULL);
  /* RtlSplitUnicodePath preserves the trailing backslash in dir.  Don't
     preserve it to open the dir, unless it's the object root. */
  如果 (dir.Length > 大小 (WCHAR))
    dir.Length -= 大小 (WCHAR);
  InitializeObjectAttributes (&attr, &dir, OBJ_CASE_INSENSITIVE, NULL, NULL);
  status = NtOpenDirectoryObject (&h, DIRECTORY_QUERY, &attr);
  debug_printf ("NtOpenDirectoryObject: %y", status);
  如果 (NT_SUCCESS (status))
    {
      internal = 真;
      NtClose (h);
    }

  /* First check if the object is a symlink. */
  InitializeObjectAttributes (&attr, &path, OBJ_CASE_INSENSITIVE, NULL, NULL);
  status = NtOpenSymbolicLinkObject (&h, READ_CONTROL | SYMBOLIC_LINK_QUERY,
				     &attr);
  debug_printf ("NtOpenSymbolicLinkObject: %y", status);
  如果 (NT_SUCCESS (status))
    {
      /* If requested, check permissions. */
      如果 (buf)
	get_object_attribute (h, &buf->st_uid, &buf->st_gid, buf->st_mode);
      NtClose (h);
      返回 virt_symlink;
    }
  否则 如果 (status == STATUS_ACCESS_DENIED)
    返回 virt_symlink;
  /* Then check if it's an object directory. */
  status = NtOpenDirectoryObject (&h, READ_CONTROL | DIRECTORY_QUERY, &attr);
  debug_printf ("NtOpenDirectoryObject: %y", status);
  如果 (NT_SUCCESS (status))
    {
      /* If requested, check permissions. */
      如果 (buf)
	get_object_attribute (h, &buf->st_uid, &buf->st_gid, buf->st_mode);
      NtClose (h);
      返回 virt_directory;
    }
  否则 如果 (status == STATUS_ACCESS_DENIED)
    返回 virt_directory;
  /* Next try to open as file/device. */
  status = NtOpenFile (&h, READ_CONTROL | FILE_READ_ATTRIBUTES, &attr, &io,
		       FILE_SHARE_VALID_FLAGS, FILE_OPEN_FOR_BACKUP_INTENT);
  debug_printf ("NtOpenFile: %y", status);
  /* Name is invalid, that's nothing. */
  如果 (status == STATUS_OBJECT_NAME_INVALID)
    返回 virt_none;
  /* If no media is found, or we get this dreaded sharing violation, let
     the caller immediately try again as normal file. */
  如果 (status == STATUS_NO_MEDIA_IN_DEVICE
      || status == STATUS_SHARING_VIOLATION)
    返回 virt_fsfile;	/* Just try again as normal file. */
  /* If file or path can't be found, let caller try again as normal file. */
  如果 (status == STATUS_OBJECT_PATH_NOT_FOUND
      || status == STATUS_OBJECT_NAME_NOT_FOUND)
    返回 virt_fsfile;
  /* Check for pipe errors, which make a good hint... */
  如果 (status >= STATUS_PIPE_NOT_AVAILABLE && status <= STATUS_PIPE_BUSY)
    返回 virt_pipe;
  如果 (status == STATUS_ACCESS_DENIED && !internal)
    {
      /* Check if this is just some file or dir on a real FS to circumvent
	 most permission problems.  Don't try that on internal objects,
	 since NtQueryAttributesFile might crash the machine if the underlying
	 driver is badly written. */
      status = NtQueryAttributesFile (&attr, &fbi);
      debug_printf ("NtQueryAttributesFile: %y", status);
      如果 (NT_SUCCESS (status))
	返回 (fbi.FileAttributes & FILE_ATTRIBUTE_DIRECTORY)
	       ? virt_fsdir : virt_fsfile;
      /* Ok, so we're desperate and the file still maybe on some filesystem.
	 To check this, we now split the path until we can finally access any
	 of the parent's.  Then we fall through to check the parent type.  In
	 contrast to the first parent check, we now check explicitely with
	 trailing backslash.  This will fail for directories in the internal
	 namespace, so we won't accidentally test those. */
      dir = path;
      InitializeObjectAttributes (&attr, &dir, OBJ_CASE_INSENSITIVE,
				  NULL, NULL);
      做
	{
	  RtlSplitUnicodePath (&dir, &dir, NULL);
	  status = NtOpenFile (&h, READ_CONTROL | FILE_READ_ATTRIBUTES,
			       &attr, &io, FILE_SHARE_VALID_FLAGS,
			       FILE_OPEN_FOR_BACKUP_INTENT);
	  debug_printf ("NtOpenDirectoryObject: %y", status);
	  如果 (dir.Length > 大小 (WCHAR))
	    dir.Length -= 大小 (WCHAR);
	}
      当 (dir.Length > 大小 (WCHAR) && !NT_SUCCESS (status));
      desperate_parent_check = 真;
    }
  如果 (NT_SUCCESS (status))
    {
      FILE_FS_DEVICE_INFORMATION ffdi;

      /* If requested, check permissions.  If this is a parent handle from
	 the above desperate parent check, skip. */
      如果 (buf && !desperate_parent_check)
	get_object_attribute (h, &buf->st_uid, &buf->st_gid, buf->st_mode);

      /* Check for the device type. */
      status = NtQueryVolumeInformationFile (h, &io, &ffdi, 大小 ffdi,
					     FileFsDeviceInformation);
      debug_printf ("NtQueryVolumeInformationFile: %y", status);
      /* Don't call NtQueryInformationFile unless we know it's a safe type.
	 The call is known to crash machines, if the underlying driver is
	 badly written. */
      如果 (NT_SUCCESS (status))
	{
	  如果 (ffdi.DeviceType == FILE_DEVICE_NAMED_PIPE)
	    file_type = internal ? virt_blk : virt_pipe;
	  否则 如果 (ffdi.DeviceType == FILE_DEVICE_DISK
		   || ffdi.DeviceType == FILE_DEVICE_CD_ROM
		   || ffdi.DeviceType == FILE_DEVICE_VIRTUAL_DISK)
	    {
	      /* Check for file attributes.  If we get them, we peeked
		 into a real FS through /proc/sys. */
	      status = NtQueryInformationFile (h, &io, &fbi, 大小 fbi,
					       FileBasicInformation);
	      debug_printf ("NtQueryInformationFile: %y", status);
	      如果 (!NT_SUCCESS (status))
		file_type = virt_blk;
	      否则
		file_type = (fbi.FileAttributes & FILE_ATTRIBUTE_DIRECTORY)
			    ? virt_fsdir : virt_fsfile;
	    }
	}
      NtClose (h);
    }
  /* That's it.  Return type we found above. */
  返回 file_type;
}

virtual_ftype_t
fhandler_procsys::exists ()
{
  返回 exists (NULL);
}

fhandler_procsys::fhandler_procsys ():
  fhandler_virtual ()
{
}

#define UNREADABLE_SYMLINK_CONTENT "<access denied>"

布尔类型
fhandler_procsys::fill_filebuf ()
{
  字符 *fnamep;
  UNICODE_STRING path, target;
  OBJECT_ATTRIBUTES attr;
  NTSTATUS status;
  HANDLE h;
  tmp_pathbuf tp;
  size_t len;

  mk_unicode_path (&path);
  如果 (path.Buffer[path.Length / 大小 (WCHAR) - 1] == L'\\')
    path.Length -= 大小 (WCHAR);
  InitializeObjectAttributes (&attr, &path, OBJ_CASE_INSENSITIVE, NULL, NULL);
  status = NtOpenSymbolicLinkObject (&h, SYMBOLIC_LINK_QUERY, &attr);
  如果 (!NT_SUCCESS (status))
    跳转 unreadable;
  RtlInitEmptyUnicodeString (&target, tp.w_get (),
			     (NT_MAX_PATH - 1) * 大小 (WCHAR));
  status = NtQuerySymbolicLinkObject (h, &target, NULL);
  NtClose (h);
  如果 (!NT_SUCCESS (status))
    跳转 unreadable;
  len = sys_wcstombs (NULL, 0, target.Buffer, target.Length / 大小 (WCHAR));
  filebuf = (字符 *) crealloc_abort (filebuf, procsys_len + len + 1);
  sys_wcstombs (fnamep = stpcpy (filebuf, procsys), len + 1, target.Buffer,
		target.Length / 大小 (WCHAR));
  当 ((fnamep = strchr (fnamep, '\\')))
    *fnamep = '/';
  返回 真;

unreadable:
  filebuf = (字符 *) crealloc_abort (filebuf,
				     大小 (UNREADABLE_SYMLINK_CONTENT));
  strcpy (filebuf, UNREADABLE_SYMLINK_CONTENT);
  返回 假;
}

整数
fhandler_procsys::fstat (结构体 stat *buf)
{
  常量 字符 *path = get_name ();
  debug_printf ("fstat (%s)", path);

  fhandler_base::fstat (buf);
  /* Best bet. */
  buf->st_mode = S_IRUSR | S_IWUSR | S_IRGRP | S_IWGRP;
  buf->st_uid = 544;
  buf->st_gid = 18;
  buf->st_dev = buf->st_rdev = dev ();
  buf->st_ino = get_ino ();
  开关 (exists (buf))
    {
    情况 virt_directory:
    情况 virt_rootdir:
    情况 virt_fsdir:
      buf->st_mode |= S_IFDIR;
      如果 (buf->st_mode & S_IRUSR)
	buf->st_mode |= S_IXUSR;
      如果 (buf->st_mode & S_IRGRP)
	buf->st_mode |= S_IXGRP;
      如果 (buf->st_mode & S_IROTH)
	buf->st_mode |= S_IXOTH;
      中断;
    情况 virt_file:
    情况 virt_fsfile:
      buf->st_mode |= S_IFREG;
      中断;
    情况 virt_symlink:
      buf->st_mode |= S_IFLNK;
      中断;
    情况 virt_pipe:
      buf->st_mode |= S_IFIFO;
      中断;
    情况 virt_socket:
      buf->st_mode |= S_IFSOCK;
      中断;
    情况 virt_chr:
      buf->st_mode |= S_IFCHR;
      中断;
    情况 virt_blk:
      buf->st_mode |= S_IFBLK;
      中断;
    默认:
      set_errno (ENOENT);
      返回 -1;
    }
  返回 0;
}

DIR *
fhandler_procsys::opendir (整数 fd)
{
  UNICODE_STRING path;
  OBJECT_ATTRIBUTES attr;
  NTSTATUS status;
  HANDLE dir_hdl;
  DIR *dir;

  mk_unicode_path (&path);
  InitializeObjectAttributes (&attr, &path, OBJ_CASE_INSENSITIVE, NULL, NULL);
  status = NtOpenDirectoryObject (&dir_hdl, DIRECTORY_QUERY, &attr);
  如果 (!NT_SUCCESS (status))
    {
      __seterrno_from_nt_status (status);
      返回 NULL;
    }

  空 *dbi_buf = NULL;
  ULONG size = 65536;
  ULONG context = 0;
  整数 iter;
  循环 (iter = 0; iter <= 3; ++iter)	/* Allows for a 512K buffer */
    {
      空 *new_buf = realloc (dbi_buf, size);
      如果 (!new_buf)
	跳转 err;
      dbi_buf = new_buf;
      status = NtQueryDirectoryObject (dir_hdl, dbi_buf, size, FALSE, TRUE,
				       &context, NULL);
      如果 (!NT_SUCCESS (status))
	{
	  __seterrno_from_nt_status (status);
	  跳转 err;
	}
      如果 (status != STATUS_MORE_ENTRIES)
	中断;
      size <<= 1;
    }
  如果 (iter > 3)
    {
      __seterrno_from_nt_status (STATUS_INSUFFICIENT_RESOURCES);
      跳转 err;
    }
  如果 (!(dir = fhandler_virtual::opendir (fd)))
    跳转 err;
  /* Note that dir->__handle points to the buffer, it does NOT contain an
     actual handle! */
  dir->__handle = dbi_buf;
  /* dir->__d_internal contains the number of objects returned in the buffer. */
  dir->__d_internal = context;
  返回 dir;

err:
  NtClose (dir_hdl);
  free (dbi_buf);
  返回 NULL;
}

整数
fhandler_procsys::readdir (DIR *dir, dirent *de)
{
  PDIRECTORY_BASIC_INFORMATION dbi;
  整数 res = EBADF;

  如果 (dir->__handle != INVALID_HANDLE_VALUE)
    {
      dbi = ((PDIRECTORY_BASIC_INFORMATION) dir->__handle);
      dbi += dir->__d_position;
      如果 (dir->__d_position >= (__int32_t) dir->__d_internal
	  || dbi->ObjectName.Length == 0)
	res = ENMFILE;
      否则
	{
	  sys_wcstombs (de->d_name, NAME_MAX + 1, dbi->ObjectName.Buffer,
			dbi->ObjectName.Length / 大小 (WCHAR));
	  de->d_ino = hash_path_name (get_ino (), de->d_name);
	  如果 (RtlEqualUnicodeString (&dbi->ObjectTypeName, &ro_u_natdir, FALSE))
	    de->d_type = DT_DIR;
	  否则 如果 (RtlEqualUnicodeString (&dbi->ObjectTypeName, &ro_u_natsyml,
					  FALSE))
	    de->d_type = DT_LNK;
	  否则 如果 (!RtlEqualUnicodeString (&dbi->ObjectTypeName, &ro_u_natdev,
					   FALSE))
	    de->d_type = DT_CHR;
	  否则 /* Can't nail down "Device" objects without further testing. */
	    de->d_type = DT_UNKNOWN;
	  ++dir->__d_position;
	  res = 0;
	}
    }
  syscall_printf ("%d = readdir(%p, %p)", res, dir, de);
  返回 res;
}

长整型
fhandler_procsys::telldir (DIR *dir)
{
  返回 dir->__d_position;
}

空
fhandler_procsys::seekdir (DIR *dir, 长整型 pos)
{
  如果 (pos < 0)
    dir->__d_position = 0;
  否则 如果 (pos > (__int32_t) dir->__d_internal)
    dir->__d_position = (__int32_t) dir->__d_internal;
  否则
    dir->__d_position = pos;
}

整数
fhandler_procsys::closedir (DIR *dir)
{
  如果 (dir->__handle != INVALID_HANDLE_VALUE)
    {
      free (dir->__handle);
      dir->__handle = INVALID_HANDLE_VALUE;
    }
  返回 fhandler_virtual::closedir (dir);
}

空
fhandler_procsys::read (空 *ptr, size_t& len)
{
  fhandler_base::raw_read (ptr, len);
}

ssize_t
fhandler_procsys::write (常量 空 *ptr, size_t len)
{
  返回 fhandler_base::raw_write (ptr, len);
}

整数
fhandler_procsys::open (整数 flags, mode_t mode)
{
  整数 res = 0;

  如果 ((flags & (O_CREAT | O_EXCL)) == (O_CREAT | O_EXCL))
    set_errno (EINVAL);
  否则
    {
      开关 (exists (NULL))
	{
	情况 virt_directory:
	情况 virt_rootdir:
	  如果 ((flags & O_ACCMODE) != O_RDONLY)
	    set_errno (EISDIR);
	  否则
	    {
	      nohandle (真);
	      res = 1;
	    }
	  中断;
	情况 virt_none:
	  set_errno (ENOENT);
	  中断;
	默认:
	  res = fhandler_base::open (flags, mode);
	  中断;
	}
    }
  syscall_printf ("%d = fhandler_procsys::open(%p, 0%o)", res, flags, mode);
  返回 res;
}

整数
fhandler_procsys::close (整数 flag)
{
  如果 (!nohandle ())
    NtClose (get_handle ());
  返回 fhandler_virtual::close ();
}
#if 0
整数
fhandler_procsys::ioctl (无符号 整数 cmd, 空 *)
{
}
#endif
