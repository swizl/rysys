/* ntea.cc: code for manipulating Extended Attributes

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include "cygtls.h"
#include "security.h"
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#include "ntdll.h"
#include "tls_pbuf.h"
#include <stdlib.h>
#include <attr/xattr.h>
#include <rywin/limits.h>

/* On storage the `user.` prefix is not included but the terminating null byte
   is needed.*/
#define _XATTR_NAME_MAX_ONDISK_ (XATTR_NAME_MAX - strlen("user.") + 1)

/* At least one maximum sized entry fits.
   CV 2014-04-04: NtQueryEaFile function chokes on buffers bigger than 64K
		  with STATUS_INVALID_PARAMETER if the handle points to a file
		  on a remote share, at least on Windows 7 and later.
		  In theory the buffer should have a size of

		    sizeof (FILE_FULL_EA_INFORMATION) + _XATTR_NAME_MAX_ONDISK_
		    + XATTR_SIZE_MAX

		  (65804 bytes), but we're opting for simplicity here, and
		  a 64K buffer has the advantage that we can use a tmp_pathbuf
		  buffer, rather than having to alloca 64K from stack. */
#define EA_BUFSIZ XATTR_SIZE_MAX

#define NEXT_FEA(p) ((PFILE_FULL_EA_INFORMATION) (p->NextEntryOffset \
		     ? (char *) p + p->NextEntryOffset : NULL))

ssize_t
read_ea (HANDLE hdl, path_conv &pc, 常量 字符 *name, 字符 *value, size_t size)
{
  OBJECT_ATTRIBUTES attr;
  NTSTATUS status;
  IO_STATUS_BLOCK io;
  ssize_t ret = -1;
  HANDLE h = hdl;
  ULONG glen = 0;
  PFILE_GET_EA_INFORMATION gea = NULL;
  PFILE_FULL_EA_INFORMATION fea;
  tmp_pathbuf tp;
  /* We have to store the latest EaName to compare with the next one, since
     NtQueryEaFile has a bug when accessing files on a remote share.  It
     returns the last EA entry of the file infinitely.  Even utilizing the
     optional EaIndex only helps marginally.  If you use that, the last
     EA in the file is returned twice. */
  字符 lastname[_XATTR_NAME_MAX_ONDISK_];

  __try
    {
      pc.get_object_attr (attr, sec_none_nih);

      debug_printf ("read_ea (%S, %s, %p, %lu)",
		    attr.ObjectName, name, value, size);

      /* Early open if handle is NULL.  This allows to return error codes like
	 ENOENT before we actually check for the correctness of the EA name and
	 stuff like that. */
      如果 (!hdl)
	{
	  status = NtOpenFile (&h, READ_CONTROL | FILE_READ_EA, &attr, &io,
			       FILE_SHARE_VALID_FLAGS,
			       FILE_OPEN_FOR_BACKUP_INTENT);
	  如果 (!NT_SUCCESS (status))
	    {
	      __seterrno_from_nt_status (status);
	      __leave;
	    }
	}

      fea = (PFILE_FULL_EA_INFORMATION) tp.w_get ();

      如果 (name)
	{
	  size_t nlen;

	  /* For compatibility with Linux, we only allow user xattrs and
	     return ENOTSUP otherwise. */
	  如果 (ascii_strncasematch (name, "user.", 5))
	    name += 5;
	  否则
	    {
	      set_errno (ENOTSUP);
	      __leave;
	    }

	  如果 ((nlen = strlen (name)) >= _XATTR_NAME_MAX_ONDISK_)
	    {
	      set_errno (EINVAL);
	      __leave;
	    }
	  glen = 大小 (FILE_GET_EA_INFORMATION) + nlen;
	  gea = (PFILE_GET_EA_INFORMATION) alloca (glen);

	  gea->NextEntryOffset = 0;
	  gea->EaNameLength = nlen;
	  strcpy (gea->EaName, name);
	}

      当 (真)
	{
	  如果 (h)
	    {
	      status = NtQueryEaFile (h, &io, fea, EA_BUFSIZ, TRUE, gea, glen,
				      NULL, TRUE);
	      如果 (status != STATUS_ACCESS_DENIED || !hdl)
		中断;
	      pc.init_reopen_attr (attr, h);
	    }
	  status = NtOpenFile (&h, READ_CONTROL | FILE_READ_EA, &attr, &io,
			       FILE_SHARE_VALID_FLAGS,
			       FILE_OPEN_FOR_BACKUP_INTENT);
	  如果 (!NT_SUCCESS (status))
	    中断;
	  hdl = NULL;
	}
      如果 (!NT_SUCCESS (status))
	{
	  开关 (status)
	    {
	    情况 STATUS_NO_EAS_ON_FILE:
	      ret = 0;
	      中断;
	    情况 STATUS_INVALID_DEVICE_REQUEST:
	      set_errno (ENOTSUP);
	      中断;
	    情况 STATUS_NOT_FOUND:
	      /* STATUS_NOT_FOUND is returned when calling NtQueryEaFile on NFS.
		 In theory this should mean that the file just has no EAs, but
		 in fact NFS doesn't support EAs, other than the EAs which are
		 used for NFS requests.  We're playing safe and convert
		 STATUS_NOT_FOUND to ENOATTR, unless we're on NFS, where we
		 convert it to ENOTSUP. */
	      set_errno (pc.fs_is_nfs () ? ENOTSUP : ENOATTR);
	      中断;
	    情况 STATUS_NONEXISTENT_EA_ENTRY:
	      /* Actually STATUS_NONEXISTENT_EA_ENTRY is either never generated,
		 or it was only generated in some old and long forgotton NT
		 version.  See below.  For safty reasons, we handle it here,
		 nevertheless. */
	      set_errno (ENOATTR);
	      中断;
	    默认:
	      __seterrno_from_nt_status (status);
	      中断;
	    }
	  __leave;
	}
      如果 (name)
	{
	  /* Another weird behaviour of NtQueryEaFile.  If you ask for a
	     specific EA which is not present in the file's EA list, you don't
	     get a useful error code like STATUS_NONEXISTENT_EA_ENTRY.  Rather
	     NtQueryEaFile returns success with the entry's EaValueLength
	     set to 0. */
	  如果 (!fea->EaValueLength)
	    {
	      set_errno (ENOATTR);
	      __leave;
	    }
	  如果 (size > 0)
	    {
	      如果 (size < fea->EaValueLength)
		{
		  set_errno (ERANGE);
		  __leave;
		}
	      memcpy (value, fea->EaName + fea->EaNameLength + 1,
		      fea->EaValueLength);
	    }
	  ret = fea->EaValueLength;
	}
      否则
	{
	  ret = 0;
	  做
	    {
	      fea->EaNameLength += 5;	/* "user." */
	      如果 (size > 0)
		{
		  如果 ((size_t) ret + fea->EaNameLength + 1 > size)
		    {
		      set_errno (ERANGE);
		      __leave;
		    }
		  /* For compatibility with Linux, we always prepend "user." to
		     the attribute name, so effectively we only support user
		     attributes from a application point of view. */
		  字符 tmpbuf[_XATTR_NAME_MAX_ONDISK_ * 2];
		  字符 *tp = stpcpy (tmpbuf, "user.");
		  stpcpy (tp, fea->EaName);
		  /* NTFS stores all EA names in uppercase unfortunately.  To
		     keep compatibility with ext/xfs EA namespaces and
		     accompanying tools, which expect the namespaces to be
		     lower case, we return EA names in lowercase if the file
		     is on a native NTFS. */
		  如果 (pc.fs_is_ntfs ())
		    strlwr (tp);
		  tp = stpcpy (value, tmpbuf) + 1;
		  ret += tp - value;
		  value = tp;
		}
	      否则
		ret += fea->EaNameLength + 1;
	      strcpy (lastname, fea->EaName);
	      status = NtQueryEaFile (h, &io, fea, EA_BUFSIZ, TRUE, NULL, 0,
				      NULL, FALSE);
	    }
	  当 (NT_SUCCESS (status) && strcmp (lastname, fea->EaName) != 0);
	}
    }
  __except (EFAULT) {}
  __endtry
  如果 (!hdl && h)
    NtClose (h);
  debug_printf ("%d = read_ea(%S, %s, %p, %lu)",
		ret, attr.ObjectName, name, value, size);
  返回 ret;
}

整数
write_ea (HANDLE hdl, path_conv &pc, 常量 字符 *name, 常量 字符 *value,
	  size_t size, 整数 flags)
{
  OBJECT_ATTRIBUTES attr;
  NTSTATUS status;
  IO_STATUS_BLOCK io;
  整数 ret = -1;
  HANDLE h = hdl;
  PFILE_FULL_EA_INFORMATION fea;
  ULONG flen;
  size_t nlen;

  __try
    {
      pc.get_object_attr (attr, sec_none_nih);

      debug_printf ("write_ea (%S, %s, %p, %lu, %d)",
		    attr.ObjectName, name, value, size, flags);

      /* Early open if handle is NULL.  This allows to return error codes like
	 ENOENT before we actually check for the correctness of the EA name and
	 stuff like that. */
      如果 (!hdl)
	{
	  status = NtOpenFile (&h, READ_CONTROL | FILE_WRITE_EA, &attr, &io,
			       FILE_SHARE_VALID_FLAGS,
			       FILE_OPEN_FOR_BACKUP_INTENT);
	  如果 (!NT_SUCCESS (status))
	    {
	      __seterrno_from_nt_status (status);
	      __leave;
	    }
	}

      /* For compatibility with Linux, we only allow user xattrs and
	 return ENOTSUP otherwise. */
      如果 (!ascii_strncasematch (name, "user.", 5))
	{
	  set_errno (ENOTSUP);
	  __leave;
	}

      /* removexattr is supposed to fail with ENOATTR if the requested EA is
	 not available.  This is equivalent to XATTR_REPLACE for setxattr. */
      如果 (!value)
	flags = XATTR_REPLACE;

      如果 (flags)
	{
	  如果 (flags != XATTR_CREATE && flags != XATTR_REPLACE)
	    {
	      set_errno (EINVAL);
	      __leave;
	    }
	  ssize_t rret = read_ea (hdl, pc, name, NULL, 0);
	  如果 (flags == XATTR_CREATE && rret > 0)
	    {
	      set_errno (EEXIST);
	      __leave;
	    }
	  如果 (flags == XATTR_REPLACE && rret < 0)
	    __leave;
	}

      /* Skip "user." prefix. */
      name += 5;

      如果 ((nlen = strlen (name)) >= _XATTR_NAME_MAX_ONDISK_)
	{
	  set_errno (EINVAL);
	  __leave;
	}
      flen = 大小 (FILE_FULL_EA_INFORMATION) + nlen + 1 + size;
      fea = (PFILE_FULL_EA_INFORMATION) alloca (flen);
      fea->NextEntryOffset = 0;
      fea->Flags = 0;
      fea->EaNameLength = nlen;
      fea->EaValueLength = size;
      strcpy (fea->EaName, name);
      如果 (value)
	memcpy (fea->EaName + fea->EaNameLength + 1, value, size);

      当 (真)
	{
	  如果 (h)
	    {
	      status = NtSetEaFile (h, &io, fea, flen);
	      如果 (status != STATUS_ACCESS_DENIED || !hdl)
		中断;
	      pc.init_reopen_attr (attr, h);
	    }
	  status = NtOpenFile (&h, READ_CONTROL | FILE_WRITE_EA, &attr, &io,
			       FILE_SHARE_VALID_FLAGS,
			       FILE_OPEN_FOR_BACKUP_INTENT);
	  如果 (!NT_SUCCESS (status))
	    中断;
	  hdl = NULL;
	}
      如果 (!NT_SUCCESS (status))
	{
	  开关 (status)
	    {
	    情况 STATUS_EA_TOO_LARGE:
	      /* STATUS_EA_TOO_LARGE has a matching Win32 error code
		 ERROR_EA_TABLE_FULL.  For some reason RtlNtStatusToDosError
		 does not translate STATUS_EA_TOO_LARGE to ERROR_EA_TABLE_FULL,
		 but instead to ERROR_EA_LIST_INCONSISTENT.  This error code is
		 also returned for STATUS_EA_LIST_INCONSISTENT, which means the
		 incoming EA list is... inconsistent.  For obvious reasons we
		 translate ERROR_EA_LIST_INCONSISTENT to EINVAL, so we have to
		 handle STATUS_EA_TOO_LARGE explicitely here, to get the correct
		 mapping to ENOSPC. */
	      set_errno (ENOSPC);
	      中断;
	    情况 STATUS_INVALID_DEVICE_REQUEST:
	      set_errno (ENOTSUP);
	      中断;
	    默认:
	      __seterrno_from_nt_status (status);
	      中断;
	    }
	}
      否则
	ret = 0;
    }
  __except (EFAULT) {}
  __endtry
  如果 (!hdl && h)
    NtClose (h);
  debug_printf ("%d = write_ea(%S, %s, %p, %lu, %d)",
		ret, attr.ObjectName, name, value, size, flags);
  返回 ret;
}

静态 ssize_t
getxattr_worker (path_conv &pc, 常量 字符 *name, 空 *value, size_t size)
{
  整数 res = -1;

  如果 (pc.error)
    {
      debug_printf ("got %d error from path_conv", pc.error);
      set_errno (pc.error);
    }
  否则 如果 (pc.exists ())
    {
      fhandler_base *fh;

      如果 (!(fh = build_fh_pc (pc)))
	返回 -1;

      res = fh->fgetxattr (name, value, size);
      删除 fh;
    }
  否则
    set_errno (ENOENT);
  返回 res;
}

外部 "C" ssize_t
getxattr (常量 字符 *path, 常量 字符 *name, 空 *value, size_t size)
{
  如果 (!name)
    {
      set_errno (EINVAL);
      返回 -1;
    }
  path_conv pc (path, PC_SYM_FOLLOW | PC_POSIX, stat_suffixes);
  返回 getxattr_worker (pc, name, value, size);
}

外部 "C" ssize_t
lgetxattr (常量 字符 *path, 常量 字符 *name, 空 *value, size_t size)
{
  如果 (!name)
    {
      set_errno (EINVAL);
      返回 -1;
    }
  path_conv pc (path, PC_SYM_NOFOLLOW | PC_POSIX, stat_suffixes);
  返回 getxattr_worker (pc, name, value, size);
}

外部 "C" ssize_t
fgetxattr (整数 fd, 常量 字符 *name, 空 *value, size_t size)
{
  整数 res;

  如果 (!name)
    {
      set_errno (EINVAL);
      返回 -1;
    }
  cygheap_fdget cfd (fd);
  如果 (cfd < 0)
    res = -1;
  否则 如果 (cfd->get_flags () & O_PATH)
    {
      set_errno (EBADF);
      res = -1;
    }
  否则
    res = cfd->fgetxattr (name, value, size);
  返回 res;
}

外部 "C" ssize_t
listxattr (常量 字符 *path, 字符 *list, size_t size)
{
  path_conv pc (path, PC_SYM_FOLLOW | PC_POSIX, stat_suffixes);
  返回 getxattr_worker (pc, NULL, list, size);
}

外部 "C" ssize_t
llistxattr (常量 字符 *path, 字符 *list, size_t size)
{
  path_conv pc (path, PC_SYM_NOFOLLOW | PC_POSIX, stat_suffixes);
  返回 getxattr_worker (pc, NULL, list, size);
}

外部 "C" ssize_t
flistxattr (整数 fd, 字符 *list, size_t size)
{
  整数 res;

  cygheap_fdget cfd (fd);
  如果 (cfd < 0)
    res = -1;
  否则 如果 (cfd->get_flags () & O_PATH)
    {
      set_errno (EBADF);
      res = -1;
    }
  否则
    res = cfd->fgetxattr (NULL, list, size);
  返回 res;
}

静态 整数
setxattr_worker (path_conv &pc, 常量 字符 *name, 常量 空 *value,
		 size_t size, 整数 flags)
{
  整数 res = -1;

  如果 (pc.error)
    {
      debug_printf ("got %d error from path_conv", pc.error);
      set_errno (pc.error);
    }
  否则 如果 (pc.exists ())
    {
      fhandler_base *fh;

      如果 (!(fh = build_fh_pc (pc)))
	返回 -1;

      res = fh->fsetxattr (name, value, size, flags);
      删除 fh;
    }
  否则
    set_errno (ENOENT);
  返回 res;
}

外部 "C" 整数
setxattr (常量 字符 *path, 常量 字符 *name, 常量 空 *value, size_t size,
	  整数 flags)
{
  如果 (!size)
    {
      set_errno (EINVAL);
      返回 -1;
    }
  path_conv pc (path, PC_SYM_NOFOLLOW | PC_POSIX, stat_suffixes);
  返回 setxattr_worker (pc, name, value, size, flags);
}

外部 "C" 整数
lsetxattr (常量 字符 *path, 常量 字符 *name, 常量 空 *value, size_t size,
	   整数 flags)
{
  如果 (!size)
    {
      set_errno (EINVAL);
      返回 -1;
    }
  path_conv pc (path, PC_SYM_NOFOLLOW | PC_POSIX, stat_suffixes);
  返回 setxattr_worker (pc, name, value, size, flags);
}

外部 "C" 整数
fsetxattr (整数 fd, 常量 字符 *name, 常量 空 *value, size_t size, 整数 flags)
{
  整数 res;

  如果 (!size)
    {
      set_errno (EINVAL);
      返回 -1;
    }
  cygheap_fdget cfd (fd);
  如果 (cfd < 0)
    res = -1;
  否则 如果 (cfd->get_flags () & O_PATH)
    {
      set_errno (EBADF);
      res = -1;
    }
  否则
    res = cfd->fsetxattr (name, value, size, flags);
  返回 res;
}

外部 "C" 整数
removexattr (常量 字符 *path, 常量 字符 *name)
{
  path_conv pc (path, PC_SYM_FOLLOW | PC_POSIX, stat_suffixes);
  返回 setxattr_worker (pc, name, NULL, 0, 0);
}

外部 "C" 整数
lremovexattr (常量 字符 *path, 常量 字符 *name)
{
  path_conv pc (path, PC_SYM_NOFOLLOW | PC_POSIX, stat_suffixes);
  返回 setxattr_worker (pc, name, NULL, 0, 0);
}

外部 "C" 整数
fremovexattr (整数 fd, 常量 字符 *name)
{
  整数 res;

  cygheap_fdget cfd (fd);
  如果 (cfd < 0)
    res = -1;
  否则 如果 (cfd->get_flags () & O_PATH)
    {
      set_errno (EBADF);
      res = -1;
    }
  否则
    res = cfd->fsetxattr (name, NULL, 0, 0);
  返回 res;
}
