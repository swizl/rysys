/* base.cc.  Base functions, inherited by all fhandlers.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include <unistd.h>
#include <stdlib.h>
#include <sys/uio.h>
#include <rywin/acl.h>
#include <sys/param.h>
#include "cygerrno.h"
#include "perprocess.h"
#include "security.h"
#include "rywin/version.h"
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#include "pinfo.h"
#include <assert.h>
#include <winioctl.h>
#include "ntdll.h"
#include "cygtls.h"
#include "sigproc.h"
#include "shared_info.h"
#include <asm/socket.h>
#include "cygwait.h"

静态 常量 整数 CHUNK_SIZE = 1024; /* Used for crlf conversions */

结构体 __cygwin_perfile *perfile_table;

整数
fhandler_base::puts_readahead (常量 字符 *s, size_t len)
{
  整数 success = 1;
  当 ((len == (size_t) -1 ? *s : len--)
	 && (success = put_readahead (*s++) > 0))
    继续;
  返回 success;
}

整数
fhandler_base::put_readahead (字符 value)
{
  字符 *newrabuf;
  如果 (raixput () < rabuflen ())
    /* Nothing to do */;
  否则 如果 ((newrabuf = (字符 *) realloc (rabuf (), rabuflen () += 32)))
    rabuf () = newrabuf;
  否则
    返回 0;

  rabuf ()[raixput ()++] = value;
  ralen ()++;
  返回 1;
}

整数
fhandler_base::get_readahead ()
{
  整数 chret = -1;
  如果 (raixget () < ralen ())
    chret = ((无符号 字符) rabuf ()[raixget ()++]) & 0xff;
  /* FIXME - not thread safe */
  如果 (raixget () >= ralen ())
    raixget () = raixput () = ralen () = 0;
  返回 chret;
}

整数
fhandler_base::peek_readahead (整数 queryput)
{
  整数 chret = -1;
  如果 (!queryput && raixget () < ralen ())
    chret = ((无符号 字符) rabuf ()[raixget ()]) & 0xff;
  否则 如果 (queryput && raixput () > 0)
    chret = ((无符号 字符) rabuf ()[raixput () - 1]) & 0xff;
  返回 chret;
}

空
fhandler_base::set_readahead_valid (整数 val, 整数 ch)
{
  如果 (!val)
    ralen () = raixget () = raixput () = 0;
  如果 (ch != -1)
    put_readahead (ch);
}

整数
fhandler_base::get_readahead_into_buffer (字符 *buf, size_t buflen)
{
  整数 ch;
  整数 copied_chars = 0;

  当 (buflen)
    如果 ((ch = get_readahead ()) < 0)
      中断;
    否则
      {
	buf[copied_chars++] = (无符号 字符)(ch & 0xff);
	buflen--;
      }

  返回 copied_chars;
}

/* Record the file name. and name hash */
空
fhandler_base::set_name (path_conv &in_pc)
{
  pc << in_pc;
}

字符 *fhandler_base::get_proc_fd_name (字符 *buf)
{
  IO_STATUS_BLOCK io;
  FILE_STANDARD_INFORMATION fsi;

  /* If the file had been opened with O_TMPFILE, don't expose the filename. */
  如果 ((get_flags () & O_TMPFILE)
      || (get_device () == FH_FS
	  && NT_SUCCESS (NtQueryInformationFile (get_handle (), &io,
						 &fsi, 大小 fsi,
						 FileStandardInformation))
	  && fsi.DeletePending))
    {
      stpcpy (stpcpy (buf, get_name ()), " (deleted)");
      返回 buf;
    }
  如果 (get_name ())
    返回 strcpy (buf, get_name ());
  如果 (dev ().name ())
    返回 strcpy (buf, dev ().name ());
  返回 strcpy (buf, "");
}

/* Detect if we are sitting at EOF for conditions where Windows
   returns an error but UNIX doesn't.  */
整数
is_at_eof (HANDLE h)
{
  IO_STATUS_BLOCK io;
  FILE_POSITION_INFORMATION fpi;
  FILE_STANDARD_INFORMATION fsi;

  如果 (NT_SUCCESS (NtQueryInformationFile (h, &io, &fsi, 大小 fsi,
					  FileStandardInformation))
      && NT_SUCCESS (NtQueryInformationFile (h, &io, &fpi, 大小 fpi,
					     FilePositionInformation))
      && fsi.EndOfFile.QuadPart == fpi.CurrentByteOffset.QuadPart)
    返回 1;
  返回 0;
}

空
fhandler_base::set_flags (整数 flags, 整数 supplied_bin)
{
  整数 bin;
  整数 fmode;
  debug_printf ("flags %y, supplied_bin %y", flags, supplied_bin);
  如果 ((bin = flags & (O_BINARY | O_TEXT)))
    debug_printf ("O_TEXT/O_BINARY set in flags %y", bin);
  否则 如果 (rbinset () && wbinset ())
    bin = rbinary () ? O_BINARY : O_TEXT;	// FIXME: Not quite right
  否则 如果 ((fmode = get_default_fmode (flags)) & O_BINARY)
    bin = O_BINARY;
  否则 如果 (fmode & O_TEXT)
    bin = O_TEXT;
  否则 如果 (supplied_bin)
    bin = supplied_bin;
  否则
    bin = wbinary () || rbinary () ? O_BINARY : O_TEXT;

  openflags = flags | bin;

  bin &= O_BINARY;
  rbinary (bin ? 真 : 假);
  wbinary (bin ? 真 : 假);
  syscall_printf ("filemode set to %s", bin ? "binary" : "text");
}

/* Normal file i/o handlers.  */

/* Cover function to ReadFile to achieve (as much as possible) Posix style
   semantics and use of errno.  */
空
fhandler_base::raw_read (空 *ptr, size_t& len)
{
  NTSTATUS status;
  IO_STATUS_BLOCK io;
  整数 try_noreserve = 1;

retry:
  status = NtReadFile (get_handle (), NULL, NULL, NULL, &io, ptr, len,
		       NULL, NULL);
  如果 (NT_SUCCESS (status))
    len = io.Information;
  否则
    {
      /* Some errors are not really errors.  Detect such cases here.  */
      开关 (status)
	{
	情况 STATUS_END_OF_FILE:
	情况 STATUS_PIPE_BROKEN:
	  /* This is really EOF.  */
	  len = 0;
	  中断;
	情况 STATUS_MORE_ENTRIES:
	情况 STATUS_BUFFER_OVERFLOW:
	  /* `io.Information' is supposedly valid.  */
	  len = io.Information;
	  中断;
	情况 STATUS_ACCESS_VIOLATION:
	  如果 (is_at_eof (get_handle ()))
	    {
	      len = 0;
	      中断;
	    }
	  如果 (try_noreserve)
	    {
	      try_noreserve = 0;
	      开关 (mmap_is_attached_or_noreserve (ptr, len))
		{
		情况 MMAP_NORESERVE_COMMITED:
		  跳转 retry;
		情况 MMAP_RAISE_SIGBUS:
		  raise(SIGBUS);
		情况 MMAP_NONE:
		  中断;
		}
	    }
	  fallthrough;
	情况 STATUS_INVALID_DEVICE_REQUEST:
	情况 STATUS_INVALID_PARAMETER:
	情况 STATUS_INVALID_HANDLE:
	  如果 (pc.isdir ())
	    {
	      set_errno (EISDIR);
	      len = (size_t) -1;
	      中断;
	    }
	  fallthrough;
	默认:
	  __seterrno_from_nt_status (status);
	  len = (size_t) -1;
	  中断;
	}
    }
}

/* Cover function to WriteFile to provide Posix interface and semantics
   (as much as possible).  */
ssize_t
fhandler_base::raw_write (常量 空 *ptr, size_t len)
{
  NTSTATUS status;
  IO_STATUS_BLOCK io;
  静态 _RDATA LARGE_INTEGER off_current =
			  { QuadPart:FILE_USE_FILE_POINTER_POSITION };
  静态 _RDATA LARGE_INTEGER off_append =
			  { QuadPart:FILE_WRITE_TO_END_OF_FILE };

  status = NtWriteFile (get_output_handle (), NULL, NULL, NULL, &io,
			(PVOID) ptr, len,
			(get_flags () & O_APPEND) ? &off_append : &off_current,
			NULL);
  如果 (!NT_SUCCESS (status))
    {
      __seterrno_from_nt_status (status);
      如果 (get_errno () == EPIPE)
	raise (SIGPIPE);
      返回 -1;
    }
  返回 io.Information;
}

整数
fhandler_base::get_default_fmode (整数 flags)
{
  整数 fmode = __fmode;
  如果 (perfile_table)
    {
      size_t nlen = strlen (get_name ());
      无符号 accflags = (flags & O_ACCMODE);
      循环 (__cygwin_perfile *pf = perfile_table; pf->name; pf++)
	如果 (!*pf->name && (pf->flags & O_ACCMODE) == accflags)
	  {
	    fmode = pf->flags & ~O_ACCMODE;
	    中断;
	  }
	否则
	  {
	    size_t pflen = strlen (pf->name);
	    常量 字符 *stem = get_name () + nlen - pflen;
	    如果 (pflen > nlen || (stem != get_name () && !isdirsep (stem[-1])))
	      继续;
	    否则 如果 ((pf->flags & O_ACCMODE) == accflags
		     && pathmatch (stem, pf->name, !!pc.objcaseinsensitive ()))
	      {
		fmode = pf->flags & ~O_ACCMODE;
		中断;
	      }
	  }
    }
  返回 fmode;
}

布尔类型
fhandler_base::device_access_denied (整数 flags)
{
  整数 mode = 0;

  如果 (flags & O_PATH)
    返回 假;

  如果 (flags & O_RDWR)
    mode |= R_OK | W_OK;
  如果 (flags & (O_WRONLY | O_APPEND))
    mode |= W_OK;
  如果 (!mode)
    mode |= R_OK;

  返回 fhaccess (mode, 真);
}

整数
fhandler_base::fhaccess (整数 flags, 布尔类型 effective)
{
  整数 res = -1;
  如果 (error ())
    {
      set_errno (error ());
      跳转 done;
    }

  如果 (!exists ())
    {
      set_errno (ENOENT);
      跳转 done;
    }

  如果 (!(flags & (R_OK | W_OK | X_OK)))
    返回 0;

  如果 (is_fs_special ())
    /* short circuit */;
  否则 如果 (has_attribute (FILE_ATTRIBUTE_READONLY) && (flags & W_OK)
	   && !pc.isdir ())
    跳转 eaccess_done;
  否则 如果 (has_acls ())
    {
      res = check_file_access (pc, flags, effective);
      跳转 done;
    }
  否则 如果 (get_device () == FH_REGISTRY && open (O_RDONLY, 0) && get_handle ())
    {
      res = check_registry_access (get_handle (), flags, effective);
      close ();
      返回 res;
    }

  结构体 stat st;
  如果 (fstat (&st))
    跳转 done;

  如果 (flags & R_OK)
    {
      如果 (st.st_uid == (effective ? myself->uid : cygheap->user.real_uid))
	{
	  如果 (!(st.st_mode & S_IRUSR))
	    跳转 eaccess_done;
	}
      否则 如果 (st.st_gid == (effective ? myself->gid : cygheap->user.real_gid))
	{
	  如果 (!(st.st_mode & S_IRGRP))
	    跳转 eaccess_done;
	}
      否则 如果 (!(st.st_mode & S_IROTH))
	跳转 eaccess_done;
    }

  如果 (flags & W_OK)
    {
      如果 (st.st_uid == (effective ? myself->uid : cygheap->user.real_uid))
	{
	  如果 (!(st.st_mode & S_IWUSR))
	    跳转 eaccess_done;
	}
      否则 如果 (st.st_gid == (effective ? myself->gid : cygheap->user.real_gid))
	{
	  如果 (!(st.st_mode & S_IWGRP))
	    跳转 eaccess_done;
	}
      否则 如果 (!(st.st_mode & S_IWOTH))
	跳转 eaccess_done;
    }

  如果 (flags & X_OK)
    {
      如果 (st.st_uid == (effective ? myself->uid : cygheap->user.real_uid))
	{
	  如果 (!(st.st_mode & S_IXUSR))
	    跳转 eaccess_done;
	}
      否则 如果 (st.st_gid == (effective ? myself->gid : cygheap->user.real_gid))
	{
	  如果 (!(st.st_mode & S_IXGRP))
	    跳转 eaccess_done;
	}
      否则 如果 (!(st.st_mode & S_IXOTH))
	跳转 eaccess_done;
    }

  res = 0;
  跳转 done;

eaccess_done:
  set_errno (EACCES);
done:
  如果 (!res && (flags & W_OK) && get_device () == FH_FS
      && (pc.fs_flags () & FILE_READ_ONLY_VOLUME))
    {
      set_errno (EROFS);
      res = -1;
    }
  debug_printf ("returning %d", res);
  返回 res;
}

整数
fhandler_base::open_with_arch (整数 flags, mode_t mode)
{
  整数 res;
  如果 (!(res = (archetype && archetype->io_handle)
	|| open (flags, mode & 07777)))
    {
      如果 (archetype && archetype->usecount == 0)
	cygheap->fdtab.delete_archetype (archetype);
    }
  否则 如果 (archetype)
    {
      如果 (!archetype->get_handle ())
	{
	  archetype->copy_from (这个);
	  archetype_usecount (1);
	  archetype->archetype = NULL;
	  usecount = 0;
	}
      否则
	{
	  字符 *name;
	  /* Preserve any name (like /dev/tty) derived from build_fh_pc. */
	  如果 (!get_name ())
	    name = NULL;
	  否则
	    {
	      name = (字符 *) alloca (strlen (get_name ()) + 1);
	      strcpy (name, get_name ());
	    }
	  fhandler_base *arch = archetype;
	  copy_from (archetype);
	  如果 (name)
	    set_name (name);
	  archetype = arch;
	  archetype_usecount (1);
	  usecount = 0;
	}
      如果 (!open_setup (flags))
	api_fatal ("open_setup failed, %E");
    }
  /* For pty and console, PATH_OPEN flag has not been set in open().
     So set it here unconditionally. */
  pc.set_isopen ();

  close_on_exec (flags & O_CLOEXEC);
  /* A unique ID is necessary to recognize fhandler entries which are
     duplicated by dup(2) or fork(2).  This is used in BSD flock calls
     to identify the descriptor.  Skip nohandle fhandlers since advisory
     locking is unusable for those anyway. */
  如果 (!nohandle ())
    set_unique_id ();
  返回 res;
}

/* Open a fake handle to \\Device\\Null.  This is a helper function for
   fhandlers which just need some handle to keep track of BSD flock locks. */
整数
fhandler_base::open_null (整数 flags)
{
  整数 res = 0;
  HANDLE fh;
  OBJECT_ATTRIBUTES attr;
  IO_STATUS_BLOCK io;
  NTSTATUS status;

  InitializeObjectAttributes (&attr, &ro_u_null, OBJ_CASE_INSENSITIVE |
			      ((flags & O_CLOEXEC) ? 0 : OBJ_INHERIT),
			      NULL, NULL);
  status = NtCreateFile (&fh, GENERIC_READ | SYNCHRONIZE, &attr, &io, NULL, 0,
			 FILE_SHARE_READ | FILE_SHARE_WRITE, FILE_OPEN,
			 FILE_SYNCHRONOUS_IO_NONALERT, NULL, 0);
  如果 (!NT_SUCCESS (status))
    {
      __seterrno_from_nt_status (status);
      跳转 done;
    }
  set_handle (fh);
  set_flags (flags, pc.binmode ());
  res = 1;
  set_open_status ();
done:
  debug_printf ("%y = NtCreateFile (%p, ... %S ...)", status, fh, &ro_u_null);
  syscall_printf ("%d = fhandler_base::open_null (%y)", res, flags);
  返回 res;
}

/* Open system call handler function. */
整数
fhandler_base::open (整数 flags, mode_t mode)
{
  整数 res = 0;
  HANDLE fh;
  ULONG file_attributes = 0;
  ULONG shared = (get_major () == DEV_TAPE_MAJOR ? 0 : FILE_SHARE_VALID_FLAGS);
  ULONG create_disposition;
  FILE_BASIC_INFORMATION fbi;
  OBJECT_ATTRIBUTES attr;
  IO_STATUS_BLOCK io, io_bi;
  NTSTATUS status;
  PFILE_FULL_EA_INFORMATION p = NULL;
  ULONG plen = 0;

  syscall_printf ("(%S, %y)%s", pc.get_nt_native_path (), flags,
				get_handle () ? " by handle" : "");

  如果 (flags & O_PATH)
    query_open (query_read_attributes);

  /* Allow to reopen from handle.  This is utilized by
     open ("/proc/PID/fd/DESCRIPTOR", ...); */
  如果 (get_handle ())
    {
      pc.init_reopen_attr (attr, get_handle ());
      如果 (!(flags & O_CLOEXEC))
	attr.Attributes |= OBJ_INHERIT;
      如果 (pc.has_buggy_reopen ())
	debug_printf ("Reopen by handle requested but FS doesn't support it");
    }
  否则
    pc.get_object_attr (attr, *sec_none_cloexec (flags));

  options = FILE_OPEN_FOR_BACKUP_INTENT;
  开关 (query_open ())
    {
    情况 query_read_control:
      access = READ_CONTROL;
      中断;
    情况 query_read_attributes:
      access = READ_CONTROL | FILE_READ_ATTRIBUTES;
      中断;
    情况 query_write_control:
      access = READ_CONTROL | WRITE_OWNER | WRITE_DAC | FILE_WRITE_ATTRIBUTES;
      中断;
    情况 query_write_dac:
      access = READ_CONTROL | WRITE_DAC | FILE_WRITE_ATTRIBUTES;
      中断;
    情况 query_write_attributes:
      access = READ_CONTROL | FILE_WRITE_ATTRIBUTES;
      中断;
    默认:
      开关 (flags & O_ACCMODE)
	{
	情况 O_RDONLY:
	  access = GENERIC_READ;
	  中断;
	情况 O_WRONLY:
	  access = GENERIC_WRITE | READ_CONTROL | FILE_READ_ATTRIBUTES;
	  中断;
	默认:
	  access = GENERIC_READ | GENERIC_WRITE;
	  中断;
	}
      如果 (flags & O_SYNC)
	options |= FILE_WRITE_THROUGH;
      如果 (flags & O_DIRECT)
	options |= FILE_NO_INTERMEDIATE_BUFFERING;
      如果 (get_major () != DEV_SERIAL_MAJOR && get_major () != DEV_TAPE_MAJOR)
	{
	  options |= FILE_SYNCHRONOUS_IO_NONALERT;
	  access |= SYNCHRONIZE;
	}
      中断;
    }

  /* Don't use the FILE_OVERWRITE{_IF} flags here.  See below for an
     explanation, why that's not such a good idea. */
  如果 (((flags & O_EXCL) && (flags & O_CREAT)) || (flags & O_TMPFILE))
    create_disposition = FILE_CREATE;
  否则
    create_disposition = (flags & O_CREAT) ? FILE_OPEN_IF : FILE_OPEN;

  如果 (get_device () == FH_FS
#ifdef __WITH_AF_UNIX
      || get_device () == FH_UNIX
#endif
      )
    {
      /* Add the reparse point flag to known reparse points, otherwise we
	 open the target, not the reparse point.  This would break lstat. */
      如果 (pc.is_known_reparse_point ())
	options |= FILE_OPEN_REPARSE_POINT;
    }

  /* If the file is a FIFO, open has been called for an operation on the file
     constituting the FIFO, e. g., chmod or statvfs.  Handle it like a normal
     file.  Eespecially the access flags have to be set correctly. */
  如果 (get_device () == FH_FS || get_device () == FH_FIFO)
    {
      /* O_TMPFILE files are created with delete-on-close semantics, as well
	 as with FILE_ATTRIBUTE_TEMPORARY.  The latter speeds up file access,
	 because the OS tries to keep the file in memory as much as possible.
	 In conjunction with FILE_DELETE_ON_CLOSE, ideally the OS never has
	 to write to the disk at all.
	 Note that O_TMPFILE_FILE_ATTRS also sets the DOS HIDDEN attribute
	 to help telling Cygwin O_TMPFILE files apart from other files
	 accidentally setting FILE_ATTRIBUTE_TEMPORARY. */
      如果 (flags & O_TMPFILE)
	{
	  access |= DELETE;
	  file_attributes |= O_TMPFILE_FILE_ATTRS;
	  options |= FILE_DELETE_ON_CLOSE;
	}

      如果 (pc.fs_is_nfs ())
	{
	  /* Make sure we can read EAs of files on an NFS share.  Also make
	     sure that we're going to act on the file itself, even if it's a
	     a symlink. */
	  access |= FILE_READ_EA;
	  如果 (query_open ())
	    {
	      如果 (query_open () >= query_write_control)
		access |=  FILE_WRITE_EA;
	      plen = 大小 nfs_aol_ffei;
	      p = (PFILE_FULL_EA_INFORMATION) &nfs_aol_ffei;
	    }
	}

      如果 (flags & (O_CREAT | O_TMPFILE))
	{
	  file_attributes |= FILE_ATTRIBUTE_NORMAL;

	  如果 (pc.fs_is_nfs ())
	    {
	      /* When creating a file on an NFS share, we have to set the
		 file mode by writing a NFS fattr3 structure with the
		 correct mode bits set. */
	      access |= FILE_WRITE_EA;
	      plen = 大小 (FILE_FULL_EA_INFORMATION) + 大小 (NFS_V3_ATTR)
		     + 大小 (fattr3);
	      p = (PFILE_FULL_EA_INFORMATION) alloca (plen);
	      p->NextEntryOffset = 0;
	      p->Flags = 0;
	      p->EaNameLength = 大小 (NFS_V3_ATTR) - 1;
	      p->EaValueLength = 大小 (fattr3);
	      strcpy (p->EaName, NFS_V3_ATTR);
	      fattr3 *nfs_attr = (fattr3 *) (p->EaName
					     + p->EaNameLength + 1);
	      memset (nfs_attr, 0, 大小 (fattr3));
	      nfs_attr->type = NF3REG;
	      nfs_attr->mode = (mode & 07777) & ~cygheap->umask;
	    }
	  否则 如果 (!has_acls ()
		   && !(mode & ~cygheap->umask & (S_IWUSR | S_IWGRP | S_IWOTH)))
	    /* If mode has no write bits set, and ACLs are not used, we set
	       the DOS R/O attribute. */
	    file_attributes |= FILE_ATTRIBUTE_READONLY;
	  /* Never set the WRITE_DAC flag here.  Calls to fstat may return
	     wrong st_ctime information after calls to fchmod, fchown, etc
	     because Windows only guarantees the update of metadata when
	     the handle is closed or flushed.  However, flushing the file
	     on every fstat to enforce POSIXy stat behaviour is excessivly
	     slow, compared to an extra open/close to change the file's
	     security descriptor. */
	}
    }

  status = NtCreateFile (&fh, access, &attr, &io, NULL, file_attributes, shared,
			 create_disposition, options, p, plen);
  /* Pre-W10, we can't reopen a file by handle with delete disposition
     set, so we have to lie our ass off. */
  如果 (get_handle () && status == STATUS_DELETE_PENDING)
    {
      BOOL ret = DuplicateHandle (GetCurrentProcess (), get_handle (),
				  GetCurrentProcess (), &fh,
				  access, !(flags & O_CLOEXEC), 0);
      如果 (!ret)
	ret = DuplicateHandle (GetCurrentProcess (), get_handle (),
			       GetCurrentProcess (), &fh,
			       0, !(flags & O_CLOEXEC),
			       DUPLICATE_SAME_ACCESS);
      如果 (!ret)
	debug_printf ("DuplicateHandle after STATUS_DELETE_PENDING, %E");
      否则
	status = STATUS_SUCCESS;
    }
  如果 (!NT_SUCCESS (status))
    {
      /* Trying to create a directory should return EISDIR, not ENOENT. */
      PUNICODE_STRING upath = pc.get_nt_native_path ();
      如果 (status == STATUS_OBJECT_NAME_INVALID && (flags & O_CREAT)
	  && upath->Buffer[upath->Length / 大小 (WCHAR) - 1] == '\\')
	set_errno (EISDIR);
      否则
	__seterrno_from_nt_status (status);
      如果 (!nohandle ())
	跳转 done;
   }

  如果 (get_device () == FH_FS && (flags & O_CREAT))
    {
      /* Fix up file attributes if we just made an attempt to create the file.

	 Originally we only did that in the FILE_CREATED case below, but that's
	 insufficient:

	 If two threads try to create the same file at the same time, it's
	 possible that path_conv::check returns the file as non-existant, i. e.,
	 pc.file_attributes () returns INVALID_FILE_ATTRIBUTES, 0xffffffff.
	 However, one of the NtCreateFile will beat the other, so only one of
	 them returns with FILE_CREATED.

	 The other fhandler_base::open() will instead run into the O_TRUNC
	 conditional (further below), blindly check for the SPARSE attribute
	 and remove that bit.  The result is that the attributes will be
	 0xfffffdff, i.e., everything but SPARSE.  Most annoying is that
	 pc.isdir() will return TRUE.  Hilarity ensues.

	 Note that we use a different IO_STATUS_BLOCK, so as not to overwrite
	 io.Information... */
      如果 (!NT_SUCCESS (NtQueryInformationFile (fh, &io_bi, &fbi, 大小 fbi,
					       FileBasicInformation)))
	fbi.FileAttributes = file_attributes | FILE_ATTRIBUTE_ARCHIVE;
      pc.file_attributes (fbi.FileAttributes);
    }

  如果 (io.Information == FILE_CREATED)
    {
      /* Always create files using a NULL SD.  Create correct permission bits
	 afterwards, maintaining the owner and group information just like
	 chmod.  This is done for two reasons.

	 On Windows filesystems we need to create the file with default
	 permissions to allow inheriting ACEs.  When providing an explicit DACL
	 in calls to [Nt]CreateFile, the created file will not inherit default
	 permissions from the parent object.  This breaks not only Windows
	 inheritance, but also POSIX ACL inheritance.

	 Another reason to do this are remote shares.  Files on a remote share
	 are created as the user used for authentication.  In a domain that's
	 usually the user you're logged in as.  Outside of a domain you're
	 authenticating using a local user account on the sharing machine.
	 If the SIDs of the client machine are used, that's entirely unexpected
	 behaviour.  Doing it like we do here creates the expected SD in a
	 domain as well as on standalone servers.  This is the result of a
	 discussion on the samba-technical list, starting at
	 http://lists.samba.org/archive/samba-technical/2008-July/060247.html */
      如果 (has_acls ())
	set_created_file_access (fh, pc, mode);
    }

  如果 ((flags & O_TRUNC)
      && (flags & O_ACCMODE) != O_RDONLY
      && io.Information != FILE_CREATED
      && get_device () == FH_FS)
    {
      /* If you O_TRUNC a file on Linux, the data is truncated, but the EAs are
	 preserved.  If you open a file on Windows with FILE_OVERWRITE{_IF} or
	 FILE_SUPERSEDE, all streams are truncated, including the EAs.  So we
	 don't use FILE_OVERWRITE{_IF} but just open the file and truncate the
	 data stream to size 0.  Apart from being more Linux compatible, this
	 has the pleasant side-effect to be more than 5% faster. */
      FILE_END_OF_FILE_INFORMATION feofi = { EndOfFile:{ QuadPart:0 } };
      status = NtSetInformationFile (fh, &io, &feofi, 大小 feofi,
				     FileEndOfFileInformation);
      /* In theory, truncating the file should never fail, since the opened
	 handle has FILE_WRITE_DATA permissions, which is all you need to
	 be allowed to truncate a file.  Better safe than sorry. */
      如果 (!NT_SUCCESS (status))
	{
	  __seterrno_from_nt_status (status);
	  NtClose (fh);
	  跳转 done;
	}
      /* Drop sparseness */
      如果 (pc.file_attributes () & FILE_ATTRIBUTE_SPARSE_FILE)
	{
	  FILE_SET_SPARSE_BUFFER fssb = { SetSparse: FALSE };
	  status = NtFsControlFile (fh, NULL, NULL, NULL, &io,
				    FSCTL_SET_SPARSE, &fssb, 大小 fssb, NULL, 0);
	  如果 (NT_SUCCESS (status))
	    pc.file_attributes (pc.file_attributes () & ~FILE_ATTRIBUTE_SPARSE_FILE);
	}
    }

  set_handle (fh);
  set_flags (flags, pc.binmode ());

  res = 1;
  set_open_status ();
done:
  debug_printf ("%y = NtCreateFile "
		"(%p, %y, %S, io, NULL, %y, %y, %y, %y, NULL, 0)",
		status, fh, access, pc.get_nt_native_path (), file_attributes,
		shared, create_disposition, options);

  syscall_printf ("%d = fhandler_base::open(%S, %y)",
		  res, pc.get_nt_native_path (), flags);
  返回 res;
}

fhandler_base *
fhandler_base::fd_reopen (整数, mode_t)
{
  /* This is implemented in fhandler_process only. */
  返回 NULL;
}

布尔类型
fhandler_base::open_setup (整数)
{
  返回 真;
}

/* states:
   open buffer in binary mode?  Just do the read.

   open buffer in text mode?  Scan buffer for control zs and handle
   the first one found.  Then scan buffer, converting every \r\n into
   an \n.  If last char is an \r, look ahead one more char, if \n then
   modify \r, if not, remember char.
*/
空
fhandler_base::read (空 *in_ptr, size_t& len)
{
  字符 *ptr = (字符 *) in_ptr;
  ssize_t copied_chars = get_readahead_into_buffer (ptr, len);

  如果 (copied_chars || !len)
    {
      len = (size_t) copied_chars;
      跳转 out;
    }

  raw_read (ptr, len);

  如果 (rbinary () || (ssize_t) len <= 0)
    跳转 out;

  /* Scan buffer and turn \r\n into \n */
  字符 *src, *dst, *end;
  src = (字符 *) ptr;
  dst = (字符 *) ptr;
  end = src + len - 1;

  /* Read up to the last but one char - the last char needs special handling */
  当 (src < end)
    {
      如果 (*src == '\r' && src[1] == '\n')
	src++;
      *dst++ = *src++;
    }

  /* If not beyond end and last char is a '\r' then read one more
     to see if we should translate this one too */
  如果 (src > end)
    /* nothing */;
  否则 如果 (*src != '\r')
    *dst++ = *src;
  否则
    {
      字符 c1;
      size_t c1len = 1;
      raw_read (&c1, c1len);
      如果 (c1len <= 0)
	/* nothing */;
      否则 如果 (c1 == '\n')
	*dst++ = '\n';
      否则
	{
	  set_readahead_valid (1, c1);
	  *dst++ = *src;
	}
    }

  len = dst - (字符 *) ptr;

out:
  debug_printf ("returning %d, %s mode", len, rbinary () ? "binary" : "text");
}

ssize_t
fhandler_base::write (常量 空 *ptr, size_t len)
{
  ssize_t res;

  如果 (did_lseek ())
    {
      IO_STATUS_BLOCK io;
      FILE_POSITION_INFORMATION fpi;
      FILE_STANDARD_INFORMATION fsi;

      did_lseek (假); /* don't do it again */

      /* If the file system supports sparse files and the application is
         writing after a long seek beyond EOF spanning more than one
	 sparsifiable chunk, convert the file to a sparse file. */
      如果 (!(get_flags () & O_APPEND)
	  && !has_attribute (FILE_ATTRIBUTE_SPARSE_FILE)
	  && NT_SUCCESS (NtQueryInformationFile (get_output_handle (),
						 &io, &fsi, 大小 fsi,
						 FileStandardInformation))
	  && NT_SUCCESS (NtQueryInformationFile (get_output_handle (),
						 &io, &fpi, 大小 fpi,
						 FilePositionInformation))
	  && span_sparse_chunk (fpi.CurrentByteOffset.QuadPart,
				fsi.EndOfFile.QuadPart))
	{
	  NTSTATUS status;
	  status = NtFsControlFile (get_output_handle (), NULL, NULL, NULL,
				    &io, FSCTL_SET_SPARSE, NULL, 0, NULL, 0);
	  如果 (NT_SUCCESS (status))
	    pc.file_attributes (pc.file_attributes ()
				| FILE_ATTRIBUTE_SPARSE_FILE);
	  debug_printf ("%y = NtFsControlFile(%S, FSCTL_SET_SPARSE)",
			status, pc.get_nt_native_path ());
	}
    }

  如果 (wbinary ())
    res = raw_write (ptr, len);
  否则
    {
      debug_printf ("text write");
      /* This is the Microsoft/DJGPP way.  Still not ideal, but it's
	 compatible.
	 Modified slightly by CGF 2000-10-07 */

      整数 left_in_data = len;
      字符 *data = (字符 *)ptr;
      res = 0;

      当 (left_in_data > 0)
	{
	  字符 buf[CHUNK_SIZE + 1], *buf_ptr = buf;
	  整数 left_in_buf = CHUNK_SIZE;

	  当 (left_in_buf > 0 && left_in_data > 0)
	    {
	      字符 ch = *data++;
	      如果 (ch == '\n')
		{
		  *buf_ptr++ = '\r';
		  left_in_buf--;
		}
	      *buf_ptr++ = ch;
	      left_in_buf--;
	      left_in_data--;
	      如果 (left_in_data > 0 && ch == '\r' && *data == '\n')
		{
		  *buf_ptr++ = *data++;
		  left_in_buf--;
		  left_in_data--;
		}
	    }

	  /* We've got a buffer-full, or we're out of data.  Write it out */
	  ssize_t nbytes;
	  ptrdiff_t want = buf_ptr - buf;
	  如果 ((nbytes = raw_write (buf, (size_t) want)) == want)
	    {
	      /* Keep track of how much written not counting additional \r's */
	      res = data - (字符 *)ptr;
	      继续;
	    }

	  如果 (nbytes == -1)
	    res = -1;		/* Error */
	  否则
	    res += nbytes;	/* Partial write.  Return total bytes written. */
	  中断;		/* All done */
	}
    }

  返回 res;
}

ssize_t
fhandler_base::readv (常量 结构体 iovec *常量 iov, 常量 整数 iovcnt,
		      ssize_t tot)
{
  assert (iov);
  assert (iovcnt >= 1);

  size_t len = tot;
  如果 (iovcnt == 1)
    {
      len = iov->iov_len;
      read (iov->iov_base, len);
      返回 len;
    }

  如果 (tot == -1)		// i.e. if not pre-calculated by the caller.
    {
      len = 0;
      常量 结构体 iovec *iovptr = iov + iovcnt;
      做
	{
	  iovptr -= 1;
	  len += iovptr->iov_len;
	}
      当 (iovptr != iov);
    }

  如果 (!len)
    返回 0;

  字符 *buf = (字符 *) malloc (len);

  如果 (!buf)
    {
      set_errno (ENOMEM);
      返回 -1;
    }

  read (buf, len);
  ssize_t nbytes = (ssize_t) len;

  常量 结构体 iovec *iovptr = iov;

  字符 *p = buf;
  当 (nbytes > 0)
    {
      常量 整数 frag = MIN (nbytes, (ssize_t) iovptr->iov_len);
      memcpy (iovptr->iov_base, p, frag);
      p += frag;
      iovptr += 1;
      nbytes -= frag;
    }

  free (buf);
  返回 len;
}

ssize_t
fhandler_base::writev (常量 结构体 iovec *常量 iov, 常量 整数 iovcnt,
		       ssize_t tot)
{
  assert (iov);
  assert (iovcnt >= 1);

  如果 (iovcnt == 1)
    返回 write (iov->iov_base, iov->iov_len);

  如果 (tot == -1)		// i.e. if not pre-calculated by the caller.
    {
      tot = 0;
      常量 结构体 iovec *iovptr = iov + iovcnt;
      做
	{
	  iovptr -= 1;
	  tot += iovptr->iov_len;
	}
      当 (iovptr != iov);
    }

  assert (tot >= 0);

  如果 (tot == 0)
    返回 0;

  字符 *常量 buf = (字符 *) malloc (tot);

  如果 (!buf)
    {
      set_errno (ENOMEM);
      返回 -1;
    }

  字符 *bufptr = buf;
  常量 结构体 iovec *iovptr = iov;
  整数 nbytes = tot;

  当 (nbytes != 0)
    {
      常量 整数 frag = MIN (nbytes, (ssize_t) iovptr->iov_len);
      memcpy (bufptr, iovptr->iov_base, frag);
      bufptr += frag;
      iovptr += 1;
      nbytes -= frag;
    }
  ssize_t ret = write (buf, tot);
  free (buf);
  返回 ret;
}

off_t
fhandler_base::lseek (off_t offset, 整数 whence)
{
  NTSTATUS status;
  IO_STATUS_BLOCK io;
  FILE_POSITION_INFORMATION fpi;
  FILE_STANDARD_INFORMATION fsi;

  /* Seeks on text files is tough, we rewind and read till we get to the
     right place.  */

  如果 (whence != SEEK_CUR || offset != 0)
    {
      如果 (whence == SEEK_CUR)
	offset -= ralen () - raixget ();
      set_readahead_valid (0);
    }

  开关 (whence)
    {
    情况 SEEK_SET:
      fpi.CurrentByteOffset.QuadPart = offset;
      中断;
    情况 SEEK_CUR:
      status = NtQueryInformationFile (get_handle (), &io, &fpi, 大小 fpi,
				       FilePositionInformation);
      如果 (!NT_SUCCESS (status))
	{
	  __seterrno_from_nt_status (status);
	  返回 -1;
	}
      fpi.CurrentByteOffset.QuadPart += offset;
      中断;
    情况 SEEK_END:
      status = NtQueryInformationFile (get_handle (), &io, &fsi, 大小 fsi,
				       FileStandardInformation);
      如果 (!NT_SUCCESS (status))
	{
	  __seterrno_from_nt_status (status);
	  返回 -1;
	}
      fpi.CurrentByteOffset.QuadPart = fsi.EndOfFile.QuadPart + offset;
      中断;
    情况 SEEK_DATA:
    情况 SEEK_HOLE:
      {
	FILE_ALLOCATED_RANGE_BUFFER inp, out;

	status = NtQueryInformationFile (get_handle (), &io, &fsi, 大小 fsi,
					 FileStandardInformation);
	如果 (!NT_SUCCESS (status))
	  {
	    __seterrno_from_nt_status (status);
	    返回 -1;
	  }
	/* Per Linux man page, ENXIO if offset is beyond EOF */
	如果 (offset >= fsi.EndOfFile.QuadPart)
	  {
	    set_errno (ENXIO);
	    返回 -1;
	  }
	如果 (!has_attribute (FILE_ATTRIBUTE_SPARSE_FILE))
	  {
	    /* Default behaviour if sparse files are not supported:
	       SEEK_DATA: seek to offset
	       SEEK_HOLE: seek to EOF */
	    fpi.CurrentByteOffset.QuadPart = (whence == SEEK_DATA)
					     ? offset
					     : fsi.EndOfFile.QuadPart;
	    中断;
	  }
	inp.FileOffset.QuadPart = offset;
	inp.Length.QuadPart = fsi.EndOfFile.QuadPart - offset;
	/* Note that we only fetch a single region, so we expect the
	   function to fail with STATUS_BUFFER_OVERFLOW.  It still
	   returns the data region containing offset, or the next
	   region after offset, if offset is within a hole. */
	status = NtFsControlFile (get_output_handle (), NULL, NULL, NULL,
				  &io, FSCTL_QUERY_ALLOCATED_RANGES,
				  &inp, 大小 inp,
				  &out, 大小 out);
	如果 (!NT_SUCCESS (status) && status != STATUS_BUFFER_OVERFLOW)
	  {
	    /* On error, fall back to default behaviour, see above. */
	    fpi.CurrentByteOffset.QuadPart = (whence == SEEK_DATA)
					     ? offset
					     : fsi.EndOfFile.QuadPart;
	    中断;
	  }
	如果 (io.Information == 0)
	  {
	    /* No valid region, so offset is within a hole at EOF.
	       SEEK_DATA: ENXIO
	       SEEK_HOLE: seek to offset */
	    如果 (whence == SEEK_DATA)
	      {
		set_errno (ENXIO);
		返回 -1;
	      }
	    fpi.CurrentByteOffset.QuadPart = offset;
	  }
	否则 如果 (out.FileOffset.QuadPart == offset)
	  {
	    /* offset within valid data range?  In that case, that region
	       supposedly starts at offset, and the region length is corrected
	       accordingly.  That's quite helpful.
	       SEEK_DATA: seek to offset
	       SEEK_HOLE: seek to end of range */
	    fpi.CurrentByteOffset.QuadPart = offset;
	    如果 (whence == SEEK_HOLE)
	      fpi.CurrentByteOffset.QuadPart += out.Length.QuadPart;
	  }
	否则
	  {
	    /* Is range beyond offset?
	       SEEK_DATA: seek to start of range
	       SEEK_HOLE: seek to offset */
	    fpi.CurrentByteOffset.QuadPart = (whence == SEEK_DATA)
					     ? out.FileOffset.QuadPart
					     : offset;
	  }
      }
      中断;
    默认: /* Should never be reached */
      set_errno (EINVAL);
      返回 -1;
    }

  debug_printf ("setting file pointer to %U", fpi.CurrentByteOffset.QuadPart);
  status = NtSetInformationFile (get_handle (), &io, &fpi, 大小 fpi,
				 FilePositionInformation);
  如果 (!NT_SUCCESS (status))
    {
      __seterrno_from_nt_status (status);
      返回 -1;
    }
  off_t res = fpi.CurrentByteOffset.QuadPart;

  /* When next we write(), we will check to see if *this* seek went beyond
     the end of the file and if so, potentially sparsify the file. */
  如果 (pc.support_sparse ())
    did_lseek (真);

  /* If this was a SEEK_CUR with offset 0, we still might have
     readahead that we have to take into account when calculating
     the actual position for the application.  */
  如果 (whence == SEEK_CUR)
    res -= ralen () - raixget ();

  返回 res;
}

ssize_t
fhandler_base::pread (空 *, size_t, off_t, 空 *)
{
  set_errno (ESPIPE);
  返回 -1;
}

ssize_t
fhandler_base::pwrite (空 *, size_t, off_t, 空 *)
{
  set_errno (ESPIPE);
  返回 -1;
}

整数
fhandler_base::close_with_arch (整数 flag)
{
  整数 res;
  fhandler_base *fh;
  如果 (usecount)
    {
      /* This was the archetype itself. */
      如果 (--usecount)
	{
	  debug_printf ("not closing passed in archetype %p, usecount %d", archetype, usecount);
	  返回 0;
	}
      debug_printf ("closing passed in archetype %p, usecount %d", archetype, usecount);
      /* Set archetype temporarily so that it will eventually be deleted. */
      archetype = fh = 这个;
    }
  否则 如果 (!archetype)
    fh = 这个;
  否则 如果 (archetype_usecount (-1) == 0)
    {
      debug_printf ("closing archetype");
      fh = archetype;
    }
  否则
    {
      debug_printf ("not closing archetype");
      返回 0;
    }

  cleanup ();
  res = fh->close (flag);
  如果 (archetype)
    {
      cygheap->fdtab.delete_archetype (archetype);
      archetype = NULL;
    }
  返回 res;
}

空
fhandler_base::cleanup ()
{
  /* Delete all POSIX locks on the file.  Delete all flock locks on the
     file if this is the last reference to this file. */
  如果 (unique_id)
    del_my_locks (on_close);
}

整数
fhandler_base::close (整数 flag)
{
  整数 res = -1;

  syscall_printf ("closing '%s' handle %p", get_name (), get_handle ());
  如果 (nohandle () || CloseHandle (get_handle ()))
    res = 0;
  否则
    {
      paranoid_printf ("CloseHandle failed, %E");
      __seterrno ();
    }
  clear_getdents ();
  返回 res;
}

整数
fhandler_base::ioctl (无符号 整数 cmd, 空 *buf)
{
  整数 res;

  开关 (cmd)
    {
    情况 FIONBIO:
      set_nonblocking (*(整数 *) buf);
      res = 0;
      中断;
    情况 FIONREAD:
    情况 TIOCSCTTY:
    情况 TIOCGWINSZ:
    情况 TIOCSWINSZ:
      set_errno (ENOTTY);
      res = -1;
      中断;
    默认:
      set_errno (EINVAL);
      res = -1;
      中断;
    }

  syscall_printf ("%d = ioctl(%x, %p)", res, cmd, buf);
  返回 res;
}

整数
fhandler_base::fstat (结构体 stat *buf)
{
  如果 (is_fs_special ())
    返回 fstat_fs (buf);

  开关 (get_device ())
    {
    情况 FH_PIPE:
      buf->st_mode = S_IFIFO | S_IRUSR | S_IWUSR;
      中断;
    情况 FH_PIPEW:
      buf->st_mode = S_IFIFO | S_IWUSR;
      中断;
    情况 FH_PIPER:
      buf->st_mode = S_IFIFO | S_IRUSR;
      中断;
    默认:
      buf->st_mode = S_IFCHR | STD_RBITS | STD_WBITS | S_IWGRP | S_IWOTH;
      中断;
    }

  buf->st_uid = geteuid ();
  buf->st_gid = getegid ();
  buf->st_nlink = 1;
  buf->st_blksize = PREFERRED_IO_BLKSIZE;

  buf->st_ctim.tv_sec = 1164931200L;	/* Arbitrary value: 2006-12-01 */
  buf->st_ctim.tv_nsec = 0L;
  buf->st_birthtim = buf->st_ctim;
  buf->st_mtim.tv_sec = time (NULL);	/* Arbitrary value: current time,
					   like Linux */
  buf->st_mtim.tv_nsec = 0L;
  buf->st_atim = buf->st_mtim;

  返回 0;
}

整数
fhandler_base::fstatvfs (结构体 statvfs *sfs)
{
  /* If we hit this base implementation, it's some device in /dev.
     Just call statvfs on /dev for simplicity. */
  path_conv pc ("/dev", PC_KEEP_HANDLE);
  fhandler_disk_file fh (pc);
  返回 fh.fstatvfs (sfs);
}

整数
fhandler_base::init (HANDLE f, DWORD a, mode_t bin, int64_t dummy)
{
  set_handle (f);
  access = a;
  a &= GENERIC_READ | GENERIC_WRITE;
  整数 flags = 0;
  如果 (a == GENERIC_READ)
    flags = O_RDONLY;
  否则 如果 (a == GENERIC_WRITE)
    flags = O_WRONLY;
  否则 如果 (a == (GENERIC_READ | GENERIC_WRITE))
    flags = O_RDWR;
  set_flags (flags | bin);
  set_open_status ();
  debug_printf ("created new fhandler_base for handle %p, bin %d", f, rbinary ());
  返回 1;
}

整数
fhandler_base::dup (fhandler_base *child, 整数 flags)
{
  debug_printf ("in fhandler_base dup");

  HANDLE nh;
  如果 (!nohandle () && !archetype)
    {
      如果 (!DuplicateHandle (GetCurrentProcess (), get_handle (),
			    GetCurrentProcess (), &nh,
			    0, !(flags & O_CLOEXEC), DUPLICATE_SAME_ACCESS))
	{
	  debug_printf ("dup(%s) failed, handle %p, %E",
			get_name (), get_handle ());
	  __seterrno ();
	  返回 -1;
	}

      VerifyHandle (nh);
      child->set_handle (nh);
      /* Just set to NULL, the struct is potentially still valid
	 in the parent fhandler. */
    }
  child->getdents_dir (NULL);
  返回 0;
}

整数 fhandler_base::fcntl (整数 cmd, intptr_t arg)
{
  整数 res;

  开关 (cmd)
    {
    情况 F_GETFD:
      res = close_on_exec () ? FD_CLOEXEC : 0;
      中断;
    情况 F_SETFD:
      set_close_on_exec ((arg & FD_CLOEXEC) ? 1 : 0);
      res = 0;
      中断;
    情况 F_GETFL:
      res = get_flags ();
      debug_printf ("GETFL: %y", res);
      中断;
    情况 F_SETFL:
      {
	/* Only O_APPEND, O_ASYNC and O_NONBLOCK are allowed.
	   Each other flag will be ignored.
	   Since O_ASYNC isn't defined in fcntl.h it's currently
	   ignored as well.  */
	常量 整数 allowed_flags = O_APPEND | O_NONBLOCK;
	整数 new_flags = arg & allowed_flags;
	set_flags ((get_flags () & ~allowed_flags) | new_flags);
      }
      res = 0;
      中断;
    情况 F_GETLK:
    情况 F_SETLK:
    情况 F_SETLKW:
	{
	  结构体 flock *fl = (结构体 flock *) arg;
	  fl->l_type &= F_RDLCK | F_WRLCK | F_UNLCK;
	  res = mandatory_locking () ? mand_lock (cmd, fl) : lock (cmd, fl);
	}
      中断;
    默认:
      set_errno (EINVAL);
      res = -1;
      中断;
    }
  返回 res;
}

/* Base terminal handlers.  These just return errors.  */

整数
fhandler_base::tcflush (整数)
{
  set_errno (ENOTTY);
  返回 -1;
}

整数
fhandler_base::tcsendbreak (整数)
{
  set_errno (ENOTTY);
  返回 -1;
}

整数
fhandler_base::tcdrain ()
{
  set_errno (ENOTTY);
  返回 -1;
}

整数
fhandler_base::tcflow (整数)
{
  set_errno (ENOTTY);
  返回 -1;
}

整数
fhandler_base::tcsetattr (整数, 常量 结构体 termios *)
{
  set_errno (ENOTTY);
  返回 -1;
}

整数
fhandler_base::tcgetattr (结构体 termios *)
{
  set_errno (ENOTTY);
  返回 -1;
}

整数
fhandler_base::tcsetpgrp (常量 pid_t)
{
  set_errno (ENOTTY);
  返回 -1;
}

整数
fhandler_base::tcgetpgrp ()
{
  set_errno (ENOTTY);
  返回 -1;
}

pid_t
fhandler_base::tcgetsid ()
{
  set_errno (ENOTTY);
  返回 -1;
}

整数
fhandler_base::ptsname_r (字符 *, size_t)
{
  set_errno (ENOTTY);
  返回 ENOTTY;
}

/* Normal I/O constructor */
fhandler_base::fhandler_base () :
  status (),
  open_status (),
  access (0),
  io_handle (NULL),
  ino (0),
  _refcnt (0),
  openflags (0),
  unique_id (0),
  select_sem (NULL),
  archetype (NULL),
  usecount (0)
{
  ra.rabuf = NULL;
  ra.ralen = 0;
  ra.raixget = 0;
  ra.raixput = 0;
  ra.rabuflen = 0;
}

/* Normal I/O destructor */
fhandler_base::~fhandler_base ()
{
  如果 (ra.rabuf)
    free (ra.rabuf);
}

空
fhandler_base::set_no_inheritance (HANDLE &h, 布尔类型 not_inheriting)
{
  如果 (!SetHandleInformation (h, HANDLE_FLAG_INHERIT,
			     not_inheriting ? 0 : HANDLE_FLAG_INHERIT))
    debug_printf ("SetHandleInformation failed, %E");
#ifdef DEBUGGING_AND_FDS_PROTECTED
  如果 (h)
    setclexec (oh, h, not_inheriting);
#endif
}

布尔类型
fhandler_base::fork_fixup (HANDLE parent, HANDLE &h, 常量 字符 *name)
{
  HANDLE oh = h;
  布尔类型 res = 假;
  如果 (!close_on_exec ())
    debug_printf ("handle %p already opened", h);
  否则 如果 (!DuplicateHandle (parent, h, GetCurrentProcess (), &h,
			     0, !close_on_exec (), DUPLICATE_SAME_ACCESS))
    system_printf ("%s - %E, handle %s<%p>", get_name (), name, h);
  否则
    {
      如果 (oh != h)
	VerifyHandle (h);
      res = 真;
    }
  返回 res;
}

空
fhandler_base::set_close_on_exec (布尔类型 val)
{
  如果 (!nohandle ())
    set_no_inheritance (io_handle, val);
  close_on_exec (val);
  debug_printf ("set close_on_exec for %s to %d", get_name (), val);
}

空
fhandler_base::fixup_after_fork (HANDLE parent)
{
  debug_printf ("inheriting '%s' from parent", get_name ());
  如果 (!nohandle ())
    fork_fixup (parent, io_handle, "io_handle");
  /* POSIX locks are not inherited across fork. */
  如果 (unique_id)
    del_my_locks (after_fork);
}

空
fhandler_base::fixup_after_exec ()
{
  debug_printf ("here for '%s'", get_name ());
  如果 (unique_id && close_on_exec ())
    del_my_locks (after_exec);
  getdents_dir (NULL);
  mandatory_locking (假);
}

布尔类型
fhandler_base::is_nonblocking ()
{
  返回 (openflags & O_NONBLOCK) != 0;
}

空
fhandler_base::set_nonblocking (整数 yes)
{
  整数 current = openflags & O_NONBLOCK;
  整数 new_flags = yes ? (!current ? O_NONBLOCK : current) : 0;
  openflags = (openflags & ~O_NONBLOCK) | new_flags;
}

整数
fhandler_base::mkdir (mode_t)
{
  如果 (exists ())
    set_errno (EEXIST);
  否则
    set_errno (EROFS);
  返回 -1;
}

整数
fhandler_base::rmdir ()
{
  如果 (!exists ())
    set_errno (ENOENT);
  否则 如果 (!pc.isdir ())
    set_errno (ENOTDIR);
  否则
    set_errno (EROFS);
  返回 -1;
}

DIR *
fhandler_base::opendir (整数 fd)
{
  set_errno (ENOTDIR);
  返回 NULL;
}

整数
fhandler_base::readdir (DIR *, dirent *)
{
  返回 ENOTDIR;
}

长整型
fhandler_base::telldir (DIR *)
{
  set_errno (ENOTDIR);
  返回 -1;
}

空
fhandler_base::seekdir (DIR *, 长整型)
{
  set_errno (ENOTDIR);
}

空
fhandler_base::rewinddir (DIR *)
{
  set_errno (ENOTDIR);
}

整数
fhandler_base::closedir (DIR *)
{
  set_errno (ENOTDIR);
  返回 -1;
}

整数
fhandler_base::fchmod (mode_t mode)
{
  如果 (pc.is_fs_special ())
    {
      fhandler_disk_file fh (pc);
      返回 fh.fchmod (mode);
    }
  /* By default, just succeeds. */
  返回 0;
}

整数
fhandler_base::fchown (uid_t uid, gid_t gid)
{
  如果 (pc.is_fs_special ())
    {
      fhandler_disk_file fh (pc);
      返回 fh.fchown (uid, gid);
    }
  /* By default, just succeeds. */
  返回 0;
}

整数
fhandler_base::facl (整数 cmd, 整数 nentries, aclent_t *aclbufp)
{
  整数 res = -1;
  开关 (cmd)
    {
      情况 SETACL:
	/* By default, just succeeds. */
	res = 0;
	中断;
      情况 GETACL:
	如果 (!aclbufp)
	  set_errno(EFAULT);
	否则 如果 (nentries < MIN_ACL_ENTRIES)
	  set_errno (ENOSPC);
	否则
	  {
	    aclbufp[0].a_type = USER_OBJ;
	    aclbufp[0].a_id = myself->uid;
	    aclbufp[0].a_perm = (S_IRUSR | S_IWUSR) >> 6;
	    aclbufp[1].a_type = GROUP_OBJ;
	    aclbufp[1].a_id = myself->gid;
	    aclbufp[1].a_perm = (S_IRGRP | S_IWGRP) >> 3;
	    aclbufp[2].a_type = OTHER_OBJ;
	    aclbufp[2].a_id = ILLEGAL_GID;
	    aclbufp[2].a_perm = S_IROTH | S_IWOTH;
	    res = MIN_ACL_ENTRIES;
	  }
	中断;
      情况 GETACLCNT:
	res = MIN_ACL_ENTRIES;
	中断;
      默认:
	set_errno (EINVAL);
	中断;
    }
  返回 res;
}

ssize_t
fhandler_base::fgetxattr (常量 字符 *name, 空 *value, size_t size)
{
  set_errno (ENOTSUP);
  返回 -1;
}

整数
fhandler_base::fsetxattr (常量 字符 *name, 常量 空 *value, size_t size,
			  整数 flags)
{
  set_errno (ENOTSUP);
  返回 -1;
}

整数
fhandler_base::fadvise (off_t offset, off_t length, 整数 advice)
{
  set_errno (EINVAL);
  返回 -1;
}

整数
fhandler_base::fallocate (整数 mode, off_t offset, off_t length)
{
  返回 ENODEV;
}

整数
fhandler_base::link (常量 字符 *newpath)
{
  set_errno (EPERM);
  返回 -1;
}

整数
fhandler_base::utimens (常量 结构体 timespec *tvp)
{
  如果 (is_fs_special ())
    返回 utimens_fs (tvp);

  set_errno (EINVAL);
  返回 -1;
}

整数
fhandler_base::fsync ()
{
  如果 (!get_handle () || nohandle ()
      || (pc.isspecial () && !S_ISBLK (pc.dev.mode ())))
    {
      set_errno (EINVAL);
      返回 -1;
    }
  如果 (pc.isdir ()) /* Just succeed. */
    返回 0;
  如果 (FlushFileBuffers (get_handle ()))
    返回 0;

  /* Ignore ERROR_INVALID_FUNCTION because FlushFileBuffers() always fails
     with this code on raw devices which are unbuffered by default.  */
  DWORD errcode = GetLastError();
  如果 (errcode == ERROR_INVALID_FUNCTION)
    返回 0;

  __seterrno_from_win_error (errcode);
  返回 -1;
}

整数
fhandler_base::fpathconf (整数 v)
{
  整数 ret;

  开关 (v)
    {
    情况 _PC_LINK_MAX:
      返回 pc.fs_is_ntfs () || pc.fs_is_samba () || pc.fs_is_nfs ()
	     ? LINK_MAX : 1;
    情况 _PC_MAX_CANON:
      如果 (is_tty ())
	返回 MAX_CANON;
      set_errno (EINVAL);
      中断;
    情况 _PC_MAX_INPUT:
      如果 (is_tty ())
	返回 MAX_INPUT;
      set_errno (EINVAL);
      中断;
    情况 _PC_NAME_MAX:
      /* NAME_MAX is without trailing \0 */
      如果 (!pc.isdir ())
	返回 NAME_MAX;
      ret = NT_MAX_PATH - strlen (get_name ()) - 2;
      返回 ret < 0 ? 0 : ret > NAME_MAX ? NAME_MAX : ret;
    情况 _PC_PATH_MAX:
      /* PATH_MAX is with trailing \0 */
      如果 (!pc.isdir ())
	返回 PATH_MAX;
      ret = NT_MAX_PATH - strlen (get_name ()) - 1;
      返回 ret < 0 ? 0 : ret > PATH_MAX ? PATH_MAX : ret;
    情况 _PC_PIPE_BUF:
      如果 (pc.isdir ()
	  || get_device () == FH_FIFO || get_device () == FH_PIPE
	  || get_device () == FH_PIPER || get_device () == FH_PIPEW)
	返回 PIPE_BUF;
      set_errno (EINVAL);
      中断;
    情况 _PC_CHOWN_RESTRICTED:
      返回 1;
    情况 _PC_NO_TRUNC:
      返回 1;
    情况 _PC_VDISABLE:
      如果 (is_tty ())
	返回 _POSIX_VDISABLE;
      set_errno (EINVAL);
      中断;
    情况 _PC_ASYNC_IO:
      返回 1;
    情况 _PC_PRIO_IO:
      中断;
    情况 _PC_SYNC_IO:
      返回 1;
    情况 _PC_FILESIZEBITS:
      返回 FILESIZEBITS;
    情况 _PC_2_SYMLINKS:
      返回 1;
    情况 _PC_SYMLINK_MAX:
      返回 SYMLINK_MAX;
    情况 _PC_POSIX_PERMISSIONS:
    情况 _PC_POSIX_SECURITY:
      如果 (get_device () == FH_FS)
	返回 pc.has_acls () || pc.fs_is_nfs ();
      set_errno (EINVAL);
      中断;
    情况 _PC_CASE_INSENSITIVE:
      返回 !!pc.objcaseinsensitive ();
    默认:
      set_errno (EINVAL);
      中断;
    }
  返回 -1;
}

NTSTATUS
fhandler_base::npfs_handle (HANDLE &nph)
{
  静态 NO_COPY SRWLOCK npfs_lock;
  静态 NO_COPY HANDLE npfs_dirh;

  NTSTATUS status = STATUS_SUCCESS;
  OBJECT_ATTRIBUTES attr;
  IO_STATUS_BLOCK io;

  /* Lockless after first call. */
  如果 (npfs_dirh)
    {
      nph = npfs_dirh;
      返回 STATUS_SUCCESS;
    }
  AcquireSRWLockExclusive (&npfs_lock);
  如果 (!npfs_dirh)
    {
      InitializeObjectAttributes (&attr, &ro_u_npfs, 0, NULL, NULL);
      status = NtOpenFile (&npfs_dirh, FILE_READ_ATTRIBUTES | SYNCHRONIZE,
			   &attr, &io, FILE_SHARE_READ | FILE_SHARE_WRITE,
			   0);
    }
  ReleaseSRWLockExclusive (&npfs_lock);
  如果 (NT_SUCCESS (status))
    nph = npfs_dirh;
  返回 status;
}
