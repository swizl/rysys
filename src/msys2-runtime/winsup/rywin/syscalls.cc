/* syscalls.cc: syscalls

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include "miscfuncs.h"
#include <sys/stat.h>
#include <sys/vfs.h> /* needed for statfs */
#include <sys/statvfs.h> /* needed for statvfs */
#include <stdlib.h>
#include <stdio.h>
#include <process.h>
#include <utmp.h>
#include <utmpx.h>
#include <sys/uio.h>
#include <ctype.h>
#include <wctype.h>
#include <unistd.h>
#include <sys/wait.h>
#include <dirent.h>
#include <ntsecapi.h>
#include <iptypes.h>
#include <assert.h>
#include "ntdll.h"

#include <rywin/version.h>
#include "cygerrno.h"
#include "perprocess.h"
#include "security.h"
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "sigproc.h"
#include "pinfo.h"
#include "shared_info.h"
#include "cygheap.h"
#include "registry.h"
#include "environ.h"
#include "tls_pbuf.h"
#include "sync.h"
#include "child_info.h"
#include <rywin/fs.h>  /* needed for RENAME_NOREPLACE */
#include <sys/reent.h>  /* needed for _fwalk_sglue() declaration */

静态 整数 mknod_worker (path_conv &, mode_t, _major_t, _minor_t);

/* Close all files and process any queued deletions.
   Lots of unix style applications will open a tmp file, unlink it,
   but never call close.  This function is called by _exit to
   ensure we don't leave any such files lying around.  */

空
close_all_files (布尔类型 norelease)
{
  cygheap->fdtab.lock ();

  semaphore::terminate ();

  HANDLE h = NULL;

  循环 (整数 i = 0; i < (整数) cygheap->fdtab.size; i++)
    {
      cygheap_fdget cfd (i, 假, 假);
      如果 (cfd >= 0)
	{
	  debug_only_printf ("closing fd %d", i);
	  如果 (i == 2 && cfd->get_dev () != FH_PIPEW)
	    DuplicateHandle (GetCurrentProcess (), cfd->get_output_handle (),
			     GetCurrentProcess (), &h,
			     0, 假, DUPLICATE_SAME_ACCESS);
	  cfd->close_with_arch ();
	  如果 (!norelease)
	    cfd.release ();
	}
    }

  如果 (!have_execed && cygheap->ctty)
    cygheap->close_ctty ();

  如果 (h)
    SetStdHandle (STD_ERROR_HANDLE, h);
  cygheap->fdtab.unlock ();
}

/* Close or set the close-on-exec flag for all open file descriptors
   from firstfd to lastfd.  CLOSE_RANGE_UNSHARE is not supported.
   Available on FreeBSD since 13 and Linux since 5.9 */
外部 "C" 整数
close_range (无符号 整数 firstfd, 无符号 整数 lastfd, 整数 flags)
{
  pthread_testcancel ();

  如果 (!(firstfd <= lastfd && !(flags & ~CLOSE_RANGE_CLOEXEC)))
    {
      set_errno (EINVAL);
      返回 -1;
    }

  cygheap->fdtab.lock ();

  无符号 整数 size = (lastfd < cygheap->fdtab.size ? lastfd + 1 :
		      cygheap->fdtab.size);

  循环 (无符号 整数 i = firstfd; i < size; i++)
    {
      cygheap_fdget cfd ((整数) i, 假, 假);
      如果 (cfd < 0)
	继续;

      如果 (flags & CLOSE_RANGE_CLOEXEC)
	{
	  syscall_printf ("set FD_CLOEXEC on fd %u", i);
	  cfd->fcntl (F_SETFD, FD_CLOEXEC);
	}
      否则
	{
	  syscall_printf ("closing fd %u", i);
	  cfd->close_with_arch ();
	  cfd.release ();
	}
    }

  cygheap->fdtab.unlock ();
  返回 0;
}

外部 "C" 整数
dup (整数 fd)
{
  整数 res;
  cygheap_fdnew newfd;
  如果 (newfd < 0)
    res = -1;
  否则
    res = cygheap->fdtab.dup3 (fd, newfd, 0);
  syscall_printf ("%R = dup(%d)", res, fd);
  返回 res;
}

内联 整数
dup_finish (整数 oldfd, 整数 newfd, 整数 flags)
{
  整数 res;
  如果 ((res = cygheap->fdtab.dup3 (oldfd, newfd, flags | O_EXCL)) == newfd)
    {
      cygheap_fdget cfd (newfd);
      assert ((fhandler_base *) cfd);
      cfd->inc_refcnt ();
      cygheap->fdtab.unlock ();	/* dup3 exits with lock set on success */
    }
  返回 res;
}

外部 "C" 整数
dup2 (整数 oldfd, 整数 newfd)
{
  整数 res;
  如果 (newfd >= OPEN_MAX || newfd < 0)
    {
      set_errno (EBADF);
      res = -1;
    }
  否则 如果 (newfd == oldfd)
    {
      cygheap_fdget cfd (oldfd);
      res = (cfd >= 0) ? oldfd : -1;
    }
  否则
    res = dup_finish (oldfd, newfd, 0);

  syscall_printf ("%R = dup2(%d, %d)", res, oldfd, newfd);
  返回 res;
}

外部 "C" 整数
dup3 (整数 oldfd, 整数 newfd, 整数 flags)
{
  整数 res;
  如果 (newfd >= OPEN_MAX)
    {
      set_errno (EBADF);
      res = -1;
    }
  否则 如果 (newfd == oldfd)
    {
      cygheap_fdget cfd (oldfd, 假, 假);
      set_errno (cfd < 0 ? EBADF : EINVAL);
      res = -1;
    }
  否则
    res = dup_finish (oldfd, newfd, flags);

  syscall_printf ("%R = dup3(%d, %d, %y)", res, oldfd, newfd, flags);
  返回 res;
}

静态 常量 字符 desktop_ini[] =
  "[.ShellClassInfo]\r\n"
  "CLSID={645FF040-5081-101B-9F08-00AA002F954E}\r\n"
  "LocalizedResourceName=@%SystemRoot%\\system32\\shell32.dll,-8964\r\n";

枚举 bin_status
{
  dont_move,
  move_to_bin,
  has_been_moved,
  dir_not_empty
};

/* Typically the recycler on drive C has been created at installation
   time.  The name is then written in camel back.  On any other drive,
   the recycler is created on first usage.  shell32.dll then creates
   the recycler in all upper case.  That's only important if the entire
   operation is running case sensitive. */
静态 WCHAR recycler_basename_drive_c[] = L"\\$Recycle.Bin\\";
静态 WCHAR recycler_basename_other[] = L"\\$RECYCLE.BIN\\";

静态 bin_status
try_to_bin (path_conv &pc, HANDLE &fh, ACCESS_MASK access, ULONG flags)
{
  bin_status bin_stat = move_to_bin;
  NTSTATUS status;
  OBJECT_ATTRIBUTES attr;
  IO_STATUS_BLOCK io;
  HANDLE rootdir = NULL, recyclerdir = NULL, tmp_fh = NULL;
  USHORT recycler_base_len = 0, recycler_user_len = 0;
  UNICODE_STRING root, recycler, fname;
  PWCHAR recycler_basename = NULL;
  WCHAR recyclerbuf[NAME_MAX + 1]; /* Enough for recycler + SID + filename */
  PFILE_NAME_INFORMATION pfni;
  PFILE_INTERNAL_INFORMATION pfii;
  PFILE_RENAME_INFORMATION pfri;
  ULONG frisiz;
  FILE_DISPOSITION_INFORMATION disp = { TRUE };
  布尔类型 fs_has_per_user_recycler = pc.fs_is_ntfs () || pc.fs_is_refs ();

  tmp_pathbuf tp;
  PBYTE infobuf = (PBYTE) tp.w_get ();

  pfni = (PFILE_NAME_INFORMATION) infobuf;
  status = NtQueryInformationFile (fh, &io, pfni, NT_MAX_PATH * 大小 (WCHAR),
				   FileNameInformation);
  如果 (!NT_SUCCESS (status))
    {
      debug_printf ("NtQueryInformationFile (%S, FileNameInformation) "
		    "failed, status = %y", pc.get_nt_native_path (), status);
      跳转 out;
    }
  /* The filename could change, the parent dir not.  So we split both paths
     and take the prefix.  However, there are two special cases:
     - The handle refers to the root dir of the volume.
     - The handle refers to the recycler or a subdir.
     Both cases are handled by just returning and not even trying to move
     them into the recycler. */
  如果 (pfni->FileNameLength == 2) /* root dir. */
    跳转 out;
  /* Initialize recycler path. */
  RtlInitEmptyUnicodeString (&recycler, recyclerbuf, 大小 recyclerbuf);
  如果 (!pc.isremote ())
    {
      recycler_basename = wcsncmp (pc.get_nt_native_path ()->Buffer,
				   L"\\??\\C:\\", 7)
			  ? recycler_basename_other
			  : recycler_basename_drive_c;
      RtlAppendUnicodeToString (&recycler, recycler_basename);
      RtlInitCountedUnicodeString(&fname, pfni->FileName, pfni->FileNameLength);
      /* Is the file a subdir of the recycler? */
      如果 (RtlEqualUnicodePathPrefix (&fname, &recycler, TRUE))
	跳转 out;
      /* Is fname the recycler?  Temporarily hide trailing backslash. */
      recycler.Length -= 大小 (WCHAR);
      如果 (RtlEqualUnicodeString (&fname, &recycler, TRUE))
	跳转 out;
      /* Is fname really a subcomponent of the full path?  If not, there's
	 a high probability we're accessing the file via a virtual drive
	 created with "subst".  Check and accommodate it.  Note that we
	 only get here if the virtual drive is really pointing to a local
	 drive.  Otherwise pc.isremote () returns "true". */
      如果 (!RtlEqualUnicodePathSuffix (pc.get_nt_native_path (), &fname, TRUE))
	{
	  WCHAR drive[3] = { pc.get_nt_native_path ()->Buffer[4], ':', '\0' };
	  PWCHAR tgt = tp.w_get ();

	  如果 (QueryDosDeviceW (drive, tgt, NT_MAX_PATH)
	      && !wcsncmp (tgt, L"\\??\\", 4))
	    {
	      UNICODE_STRING new_path;

	      wcsncpy (tgt + 6, fname.Buffer, fname.Length / 大小 (WCHAR));
	      RtlInitCountedUnicodeString(&new_path, tgt,
					  6 * 大小 (WCHAR) + fname.Length);
	      pc.set_nt_native_path (&new_path);
	    }
	}
      /* Create root dir path from file name information. */
      RtlSplitUnicodePath (&fname, &fname, NULL);
      RtlSplitUnicodePath (pc.get_nt_native_path (), &root, NULL);
      root.Length -= fname.Length - 大小 (WCHAR);

      /* Open root directory.  All recycler bin ops are caseinsensitive. */
      InitializeObjectAttributes (&attr, &root, OBJ_CASE_INSENSITIVE,
				  NULL, NULL);
      status = NtOpenFile (&rootdir, FILE_TRAVERSE, &attr, &io,
			   FILE_SHARE_VALID_FLAGS, FILE_OPEN_FOR_BACKUP_INTENT);
      如果 (!NT_SUCCESS (status))
	{
	  debug_printf ("NtOpenFile (%S) failed, status = %y", &root, status);
	  跳转 out;
	}

      /* Strip leading backslash */
      ++recycler.Buffer;
      recycler.Length -= 大小 (WCHAR);
      /* Store length of recycler base dir, if it's necessary to create it. */
      recycler_base_len = recycler.Length;
      /* On NTFS or ReFS the recycler dir contains user specific subdirs, which
	 are the actual recycle bins per user.  The name of this dir is the
	 string representation of the user SID. */
      如果 (fs_has_per_user_recycler)
	{
	  UNICODE_STRING sid;
	  WCHAR sidbuf[128];
	  /* Unhide trailing backslash. */
	  recycler.Length += 大小 (WCHAR);
	  RtlInitEmptyUnicodeString (&sid, sidbuf, 大小 sidbuf);
	  RtlConvertSidToUnicodeString (&sid, cygheap->user.sid (), FALSE);
	  RtlAppendUnicodeStringToString (&recycler, &sid);
	  recycler_user_len = recycler.Length;
	}
      RtlAppendUnicodeToString (&recycler, L"\\");
    }
  如果 (pc.file_attributes () & FILE_ATTRIBUTE_TEMPORARY)
    {
      UNICODE_STRING basename;

      RtlSplitUnicodePath (pc.get_nt_native_path (), NULL, &basename);
      RtlAppendUnicodeToString (&recycler, basename.Buffer);
    }
  否则
    {
      /* Create unique filename.  Start with a dot, followed by "msys"
	 transposed to the Unicode private use area in the U+f700 area
	 on file systems supporting Unicode (except Samba), followed by
	 the inode number in hex, followed by a path hash in hex.  The
	 combination allows to remove multiple hardlinks to the same file. */
      RtlAppendUnicodeToString (&recycler,
				(pc.fs_flags () & FILE_UNICODE_ON_DISK
				 && !pc.fs_is_samba ())
				? L".\xf76d\xf773\xf779\xf773" : L".msys");
      pfii = (PFILE_INTERNAL_INFORMATION) infobuf;
      status = NtQueryInformationFile (fh, &io, pfii, 大小 *pfii,
				       FileInternalInformation);
      如果 (!NT_SUCCESS (status))
	{
	  debug_printf ("NtQueryInformationFile (%S, FileInternalInformation) "
			"failed, status = %y",
			pc.get_nt_native_path (), status);
	  跳转 out;
	}
      RtlInt64ToHexUnicodeString (pfii->IndexNumber.QuadPart, &recycler, TRUE);
      RtlInt64ToHexUnicodeString (hash_path_name (0, pc.get_nt_native_path ()),
				  &recycler, TRUE);
    }
  /* Shoot. */
  pfri = (PFILE_RENAME_INFORMATION) infobuf;
  pfri->ReplaceIfExists = TRUE;
  pfri->RootDirectory = rootdir;
  pfri->FileNameLength = recycler.Length;
  memcpy (pfri->FileName, recycler.Buffer, recycler.Length);
  frisiz = 大小 *pfri + pfri->FileNameLength - 大小 (WCHAR);

  status = NtSetInformationFile (fh, &io, pfri, frisiz, FileRenameInformation);
  如果 (status == STATUS_OBJECT_PATH_NOT_FOUND && !pc.isremote ())
    {
      /* The recycler and/or the recycler/SID directory don't exist, or the
	 case of recycler dir has changed and the rename op is case sensitive.
	 First reopen root dir with permission to create subdirs. */
      NtClose (rootdir);
      InitializeObjectAttributes (&attr, &root, OBJ_CASE_INSENSITIVE,
				  NULL, NULL);
      status = NtOpenFile (&rootdir, FILE_ADD_SUBDIRECTORY, &attr, &io,
			   FILE_SHARE_VALID_FLAGS, FILE_OPEN_FOR_BACKUP_INTENT);
      如果 (!NT_SUCCESS (status))
	{
	  debug_printf ("NtOpenFile (%S) failed, status = %y",
			&recycler, status);
	  跳转 out;
	}
      /* Correct the rootdir HANDLE in pfri after reopening the dir. */
      pfri->RootDirectory = rootdir;
      /* Then check if recycler exists by opening and potentially creating it.
	 Yes, we can really do that.  Typically the recycle bin is created
	 by the first user actually using the bin. */
      InitializeObjectAttributes (&attr, &recycler, OBJ_CASE_INSENSITIVE,
				  rootdir, recycler_sd (真, 真));
      recycler.Length = recycler_base_len;
      status = NtCreateFile (&recyclerdir,
			     READ_CONTROL
			     | (fs_has_per_user_recycler ? 0 : FILE_ADD_FILE),
			     &attr, &io, NULL,
			     FILE_ATTRIBUTE_DIRECTORY
			     | FILE_ATTRIBUTE_SYSTEM
			     | FILE_ATTRIBUTE_HIDDEN,
			     FILE_SHARE_VALID_FLAGS, FILE_OPEN_IF,
			     FILE_DIRECTORY_FILE, NULL, 0);
      如果 (!NT_SUCCESS (status))
	{
	  debug_printf ("NtCreateFile (%S) failed, status = %y",
			&recycler, status);
	  跳转 out;
	}
      /* If we opened the recycler (in contrast to creating it) and our
	 rename op is case sensitive, fetch the actual case of the recycler
	 and store the name in recycler_basename, as well as in pfri->FileName
	 for the below 2nd try to rename the file. */
      如果 (io.Information == FILE_OPENED && !pc.objcaseinsensitive ())
	{
	  pfni = (PFILE_NAME_INFORMATION) tp.w_get ();
	  status = NtQueryInformationFile (recyclerdir, &io, pfni,
					   NT_MAX_PATH * 大小 (WCHAR),
					   FileNameInformation);
	  如果 (NT_SUCCESS (status))
	    {
	      size_t len = pfni->FileNameLength / 大小 (WCHAR) - 1;
	      PWCHAR p = pfni->FileName + 1;
	      p[len] = L'\0';
	      wcpncpy (pfri->FileName, p, len);
	      wcpncpy (recycler_basename + 1, p, len);
	    }
	}

      /* Next, if necessary, check if the recycler/SID dir exists and
	 create it if not. */
      如果 (fs_has_per_user_recycler)
	{
	  NtClose (recyclerdir);
	  recycler.Length = recycler_user_len;
	  InitializeObjectAttributes (&attr, &recycler, OBJ_CASE_INSENSITIVE,
				      rootdir, recycler_sd (假, 真));
	  status = NtCreateFile (&recyclerdir, READ_CONTROL | FILE_ADD_FILE,
				 &attr, &io, NULL, FILE_ATTRIBUTE_DIRECTORY
						   | FILE_ATTRIBUTE_SYSTEM
						   | FILE_ATTRIBUTE_HIDDEN,
				 FILE_SHARE_VALID_FLAGS, FILE_OPEN_IF,
				 FILE_DIRECTORY_FILE, NULL, 0);
	  如果 (!NT_SUCCESS (status))
	    {
	      debug_printf ("NtCreateFile (%S) failed, status = %y",
			    &recycler, status);
	      跳转 out;
	    }
	}
      /* The desktop.ini file is expected by Windows Explorer.  Otherwise,
         the created bin is treated as corrupted */
      如果 (io.Information == FILE_CREATED)
	{
	  RtlInitUnicodeString (&fname, L"desktop.ini");
	  InitializeObjectAttributes (&attr, &fname, OBJ_CASE_INSENSITIVE,
				      recyclerdir, recycler_sd (假, 假));
	  status = NtCreateFile (&tmp_fh, FILE_GENERIC_WRITE, &attr, &io, NULL,
				 FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_HIDDEN,
				 FILE_SHARE_VALID_FLAGS, FILE_CREATE,
				 FILE_SYNCHRONOUS_IO_NONALERT
				 | FILE_NON_DIRECTORY_FILE, NULL, 0);
	  如果 (!NT_SUCCESS (status))
	    debug_printf ("NtCreateFile (%S) failed, status = %y",
			  &recycler, status);
	  否则
	    {
	      status = NtWriteFile (tmp_fh, NULL, NULL, NULL, &io,
				    (PVOID) desktop_ini, 大小 desktop_ini - 1,
				    NULL, NULL);
	      如果 (!NT_SUCCESS (status))
		debug_printf ("NtWriteFile (%S) failed, status = %y",
			      &fname, status);
	      NtClose (tmp_fh);
	    }
	}
      NtClose (recyclerdir);
      /* Shoot again. */
      status = NtSetInformationFile (fh, &io, pfri, frisiz,
				     FileRenameInformation);
    }
  如果 (!NT_SUCCESS (status))
    {
      debug_printf ("Move %S to %S failed, status = %y",
		    pc.get_nt_native_path (), &recycler, status);
      跳转 out;
    }
  /* Moving to the bin worked. */
  bin_stat = has_been_moved;
  /* If we're only moving a just created O_TMPFILE, we're done here. */
  如果 (pc.file_attributes () & FILE_ATTRIBUTE_TEMPORARY)
    跳转 out;
  /* Now we try to set the delete disposition.  If that worked, we're done.
     We try this here first, as long as we still have the open handle.
     Otherwise the below code closes the handle to allow replacing the file. */
  status = NtSetInformationFile (fh, &io, &disp, 大小 disp,
				 FileDispositionInformation);
  开关 (status)
    {
    情况 STATUS_SUCCESS:
      中断;
    情况 STATUS_DIRECTORY_NOT_EMPTY:
      /* Uh oh!  This was supposed to be avoided by the check_dir_not_empty
	 test in unlink_nt, but given that the test isn't atomic, this *can*
	 happen.  Try to move the dir back ASAP. */
      pfri->RootDirectory = NULL;
      pfri->FileNameLength = pc.get_nt_native_path ()->Length;
      memcpy (pfri->FileName, pc.get_nt_native_path ()->Buffer,
			      pc.get_nt_native_path ()->Length);
      frisiz = 大小 *pfri + pfri->FileNameLength - 大小 (WCHAR);
      如果 (NT_SUCCESS (NtSetInformationFile (fh, &io, pfri, frisiz,
					    FileRenameInformation)))
	{
	  /* Give notice to unlink_nt and leave immediately.  This avoids
	     closing the handle, which might still be used if called from
	     the rm -r workaround code. */
	  bin_stat = dir_not_empty;
	  跳转 out;
	}
      debug_printf ("Renaming dir %S back to %S failed, status = %y",
		    &recycler, pc.get_nt_native_path (), status);
      中断;
    情况 STATUS_FILE_RENAMED:
      /* On NFS, the subsequent request to set the delete disposition fails
	 with STATUS_FILE_RENAMED.  We have to reopen the file, close the
	 original handle, and set the delete disposition on the reopened
	 handle to make sure setting delete disposition works. */
      InitializeObjectAttributes (&attr, &ro_u_empty, 0, fh, NULL);
      status = NtOpenFile (&tmp_fh, access, &attr, &io,
			   FILE_SHARE_VALID_FLAGS, flags);
      如果 (!NT_SUCCESS (status))
	debug_printf ("NtOpenFile (%S) for reopening in renamed case failed, "
		      "status = %y", pc.get_nt_native_path (), status);
      否则
	{
	  NtClose (fh);
	  fh = tmp_fh;
	  status = NtSetInformationFile (fh, &io, &disp, 大小 disp,
					 FileDispositionInformation);
	  如果 (!NT_SUCCESS (status))
	    debug_printf ("Setting delete disposition %S (%S) in renamed "
			  "case failed, status = %y",
			  &recycler, pc.get_nt_native_path (), status);
	}
      中断;
    默认:
      debug_printf ("Setting delete disposition on %S (%S) failed, status = %y",
		    &recycler, pc.get_nt_native_path (), status);
      中断;
    }
  /* In case of success, restore R/O attribute to accommodate hardlinks.
     That leaves potentially hardlinks around with the R/O bit suddenly
     off if setting the delete disposition failed, but please, keep in
     mind this is really a border case only. */
  如果 ((access & FILE_WRITE_ATTRIBUTES) && NT_SUCCESS (status) && !pc.isdir ())
    NtSetAttributesFile (fh, pc.file_attributes ());
  NtClose (fh);
  fh = NULL; /* So unlink_nt doesn't close the handle twice. */
  /* On success or when trying to unlink a directory we just return here.
     The below code only works for files.  It also fails on NFS. */
  如果 (NT_SUCCESS (status) || pc.isdir () || pc.fs_is_nfs ())
    跳转 out;
  /* The final trick.  We create a temporary file with delete-on-close
     semantic and rename that file to the file just moved to the bin.
     This typically overwrites the original file and we get rid of it,
     even if neither setting the delete dispostion, nor setting
     delete-on-close on the original file succeeds.  There are still
     cases in which this fails, for instance, when trying to delete a
     hardlink to a DLL used by the unlinking application itself. */
  如果 (pc.isremote ())
    {
      /* In the remote case we need the full path, but recycler is only
	 a relative path.  Convert to absolute path. */
      RtlInitEmptyUnicodeString (&fname, tp.w_get (),
				 (NT_MAX_PATH - 1) * 大小 (WCHAR));
      RtlCopyUnicodeString (&fname, pc.get_nt_native_path ());
      RtlSplitUnicodePath (&fname, &fname, NULL);
      /* Reset max length, overwritten by RtlSplitUnicodePath. */
      fname.MaximumLength = (NT_MAX_PATH - 1) * 大小 (WCHAR); /* reset */
      RtlAppendUnicodeStringToString (&fname, &recycler);
    }
  否则
    fname = recycler;
  RtlAppendUnicodeToString (&fname, L"X");
  InitializeObjectAttributes (&attr, &fname, 0, rootdir, NULL);
  status = NtCreateFile (&tmp_fh, DELETE, &attr, &io, NULL,
			 FILE_ATTRIBUTE_NORMAL, 0, FILE_SUPERSEDE,
			 FILE_NON_DIRECTORY_FILE | FILE_DELETE_ON_CLOSE,
			 NULL, 0);
  如果 (!NT_SUCCESS (status))
    {
      debug_printf ("Creating file %S for overwriting %S (%S) failed, "
		    "status = %y", &fname, &recycler, pc.get_nt_native_path (),
		    status);
      跳转 out;
    }
  status = NtSetInformationFile (tmp_fh, &io, pfri, frisiz,
				 FileRenameInformation);
  NtClose (tmp_fh);
  如果 (!NT_SUCCESS (status))
    debug_printf ("Overwriting %S (%S) with %S failed, status = %y",
		  &recycler, pc.get_nt_native_path (), &fname, status);

out:
  如果 (rootdir)
    NtClose (rootdir);
  debug_printf ("%S, return bin_status %d", pc.get_nt_native_path (), bin_stat);
  返回 bin_stat;
}

静态 NTSTATUS
check_dir_not_empty (HANDLE dir, path_conv &pc)
{
  IO_STATUS_BLOCK io;
  常量 ULONG bufsiz = 3 * 大小 (FILE_NAMES_INFORMATION)
		       + 3 * NAME_MAX * 大小 (WCHAR);
  PFILE_NAMES_INFORMATION pfni_buf = (PFILE_NAMES_INFORMATION)
				     alloca (bufsiz);
  PFILE_NAMES_INFORMATION pfni;
  NTSTATUS status = NtQueryDirectoryFile (dir, NULL, NULL, 0, &io, pfni_buf,
					  bufsiz, FileNamesInformation,
					  FALSE, NULL, TRUE);
  如果 (!NT_SUCCESS (status))
    {
      debug_printf ("Checking if directory %S is empty failed, status = %y",
		    pc.get_nt_native_path (), status);
      返回 status;
    }
  整数 cnt = 1;
  做
    {
      pfni = pfni_buf;
      当 (pfni->NextEntryOffset)
	{
	  如果 (++cnt > 2)
	    {
	      UNICODE_STRING fname;
	      OBJECT_ATTRIBUTES attr;
	      FILE_BASIC_INFORMATION fbi;

	      pfni = (PFILE_NAMES_INFORMATION)
		     ((caddr_t) pfni + pfni->NextEntryOffset);
	      RtlInitCountedUnicodeString(&fname, pfni->FileName,
					  pfni->FileNameLength);
	      InitializeObjectAttributes (&attr, &fname, 0, dir, NULL);
	      status = NtQueryAttributesFile (&attr, &fbi);
	      /* Intensive testing shows that sometimes directories, for which
		 the delete disposition has already been set, and the deleting
		 handle is already closed, can linger in the parent dir for a
		 couple of ms for no apparent reason (Windows Defender or other
		 real-time scanners are suspect).

		 A fast rm -r is capable to exploit this problem.  Setting the
		 delete disposition of the parent dir then fails with
		 STATUS_DIRECTORY_NOT_EMPTY.  Examining the content of the
		 affected dir can then show either that the dir is empty, or it
		 can contain a lingering subdir.  Calling NtQueryAttributesFile
		 on that subdir returns with STATUS_DELETE_PENDING, or it
		 disappeared before that call.

		 That's what we do here.  If NtQueryAttributesFile succeeded,
		 or if the error code does not indicate an already deleted
		 entry, STATUS_DIRECTORY_NOT_EMPTY is returned.

		 Otherwise STATUS_SUCCESS is returned.  Read on in unlink_nt. */
	      如果 (status != STATUS_DELETE_PENDING
		  && status != STATUS_OBJECT_NAME_NOT_FOUND
		  && status != STATUS_OBJECT_PATH_NOT_FOUND)
		{
		  debug_printf ("Directory %S not empty, found file <%S>, "
				 "query status = %y",
				pc.get_nt_native_path (), &fname, status);
		  返回 STATUS_DIRECTORY_NOT_EMPTY;
		}
	    }
	  pfni = (PFILE_NAMES_INFORMATION) ((caddr_t) pfni + pfni->NextEntryOffset);
	}
    }
  当 (NT_SUCCESS (NtQueryDirectoryFile (dir, NULL, NULL, 0, &io, pfni_buf,
					   bufsiz, FileNamesInformation,
					   FALSE, NULL, FALSE)));
  返回 STATUS_SUCCESS;
}

静态 内联 NTSTATUS
_unlink_nt_post_dir_check (NTSTATUS status, POBJECT_ATTRIBUTES attr, 常量 path_conv &pc)
{
  /* Check for existence of remote dirs after trying to delete them.
     Two reasons:
     - Sometimes SMB indicates failure when it really succeeds.
     - Removing a directory on a Samba drive using an old Samba version
       sometimes doesn't return an error, if the directory can't be removed
       because it's not empty. */
  如果 (pc.isremote ())
    {
      FILE_BASIC_INFORMATION fbi;
      NTSTATUS q_status;

      q_status = NtQueryAttributesFile (attr, &fbi);
      如果 (!NT_SUCCESS (status) && q_status == STATUS_OBJECT_NAME_NOT_FOUND)
          status = STATUS_SUCCESS;
      否则 如果 (pc.fs_is_samba ()
               && NT_SUCCESS (status) && NT_SUCCESS (q_status))
          status = STATUS_DIRECTORY_NOT_EMPTY;
    }
  返回 status;
}

NTSTATUS
unlink_nt (path_conv &pc, 布尔类型 shareable)
{
  NTSTATUS status;
  HANDLE fh, fh_ro = NULL;
  OBJECT_ATTRIBUTES attr;
  IO_STATUS_BLOCK io;
  ACCESS_MASK access = DELETE;
  ULONG flags = FILE_OPEN_FOR_BACKUP_INTENT;
  HANDLE old_trans = NULL, trans = NULL;
  ULONG num_links = 1;
  FILE_DISPOSITION_INFORMATION disp = { TRUE };
  整数 reopened = 0;
  bin_status bin_stat = dont_move;

  syscall_printf ("Trying to delete %S, isdir = %d",
		  pc.get_nt_native_path (), pc.isdir ());

  /* Add the reparse point flag to known reparse points, otherwise we remove
     the target, not the reparse point. */
  如果 (pc.is_known_reparse_point ())
    flags |= FILE_OPEN_REPARSE_POINT;

  pc.get_object_attr (attr, sec_none_nih);

  /* First check if we can use POSIX unlink semantics: W10 1709+, local NTFS.
     For the OPEN_BY_FILE_ID flag, see MINIMAL_WIN_NTFS_FLAGS comment in
     fs_info::update.  With POSIX unlink semantics the entire job gets MUCH
     easier and faster.  Just try to do it and if it fails, it fails. */
  如果 (wincap.has_posix_unlink_semantics ()
      && !pc.isremote () && pc.fs_is_ntfs ()
      && (pc.fs_flags () & FILE_SUPPORTS_OPEN_BY_FILE_ID))
    {
      FILE_DISPOSITION_INFORMATION_EX fdie;

      /* POSIX unlink semantics are nice, but they still fail if the file has
	 the R/O attribute set. If so, ignoring might be an option: W10 1809+
	 Removing the file is very much a safe bet afterwards, so, no
	 transaction. */
      如果 ((pc.file_attributes () & FILE_ATTRIBUTE_READONLY)
          && !wincap.has_posix_unlink_semantics_with_ignore_readonly ())
	access |= FILE_WRITE_ATTRIBUTES;
      status = NtOpenFile (&fh, access, &attr, &io, FILE_SHARE_VALID_FLAGS,
			   flags);
      如果 (!NT_SUCCESS (status))
	跳转 out;
      如果 (access & FILE_WRITE_ATTRIBUTES)
	{
	  status = NtSetAttributesFile (fh, pc.file_attributes ()
					    & ~FILE_ATTRIBUTE_READONLY);
	  如果 (!NT_SUCCESS (status))
	    {
	      NtClose (fh);
	      跳转 out;
	    }
	}
      fdie.Flags = FILE_DISPOSITION_DELETE | FILE_DISPOSITION_POSIX_SEMANTICS;
      如果 (wincap.has_posix_unlink_semantics_with_ignore_readonly ())
        fdie.Flags |= FILE_DISPOSITION_IGNORE_READONLY_ATTRIBUTE;
      status = NtSetInformationFile (fh, &io, &fdie, 大小 fdie,
				     FileDispositionInformationEx);
      /* Restore R/O attribute in case we have multiple hardlinks. */
      如果 (access & FILE_WRITE_ATTRIBUTES)
	NtSetAttributesFile (fh, pc.file_attributes ());
      NtClose (fh);
      /* Trying POSIX delete on in-use executables and DLLs returns
	 STATUS_CANNOT_DELETE.  Trying POSIX delete on a bind mounted fs
	 in hyper-v container returns STATUS_INVALID_PARAMETER.
         Fall back to default method in both cases. */
      如果 (status != STATUS_CANNOT_DELETE && status != STATUS_INVALID_PARAMETER)
	跳转 out;

      debug_printf ("POSIX delete %S fails with %y, try default method",
		    pc.get_nt_native_path (), status);
    }

  /* If the R/O attribute is set, we have to open the file with
     FILE_WRITE_ATTRIBUTES to be able to remove this flags before trying
     to delete it.  We do this separately because there are filesystems
     out there (MVFS), which refuse a request to open a file for DELETE
     if the DOS R/O attribute is set for the file.  After removing the R/O
     attribute, just re-open the file for DELETE and go ahead. */
  如果 (pc.file_attributes () & FILE_ATTRIBUTE_READONLY)
    {
      FILE_STANDARD_INFORMATION fsi;

      /* If possible, hide the non-atomicity of the "remove R/O flag, remove
	 link to file" operation behind a transaction. */
      如果 ((pc.fs_flags () & FILE_SUPPORTS_TRANSACTIONS))
	start_transaction (old_trans, trans);
retry_open:
      status = NtOpenFile (&fh_ro,
                           FILE_READ_ATTRIBUTES | FILE_WRITE_ATTRIBUTES,
                           &attr, &io, FILE_SHARE_VALID_FLAGS, flags);
      如果 (NT_SUCCESS (status))
	{
	  debug_printf ("Opening %S for removing R/O succeeded",
			pc.get_nt_native_path ());
	  NTSTATUS status2 = NtSetAttributesFile (fh_ro,
						  pc.file_attributes ()
						  & ~FILE_ATTRIBUTE_READONLY);
	  如果 (!NT_SUCCESS (status2))
	    debug_printf ("Removing R/O on %S failed, status = %y",
			  pc.get_nt_native_path (), status2);
	  pc.init_reopen_attr (attr, fh_ro);
	}
      否则
	{
	  debug_printf ("Opening %S for removing R/O failed, status = %y",
			pc.get_nt_native_path (), status);
	  如果 (NT_TRANSACTIONAL_ERROR (status) && trans)
	    {
	      /* If NtOpenFile fails due to transactional problems, stop
		 transaction and go ahead without. */
	      stop_transaction (status, old_trans, trans);
	      debug_printf ("Transaction failure.  Retry open.");
	      跳转 retry_open;
	    }
	}
      如果 (pc.is_lnk_symlink ())
	{
	  status = NtQueryInformationFile (fh_ro, &io, &fsi, 大小 fsi,
					   FileStandardInformation);
	  如果 (NT_SUCCESS (status))
	    num_links = fsi.NumberOfLinks;
	}
      access |= FILE_WRITE_ATTRIBUTES;
    }
  /* First try to open the file with only allowing sharing for delete.  If
     the file has an open handle on it, other than just for deletion, this
     will fail.  That indicates that the file has to be moved to the recycle
     bin so that it actually disappears from its directory even though its
     in use.  Otherwise, if opening doesn't fail, the file is not in use and
     we can go straight to setting the delete disposition flag.
     However, while we have the file open with FILE_SHARE_DELETE, using
     this file via another hardlink for anything other than DELETE by
     concurrent processes fails. The 'shareable' argument is to prevent this.

     NOTE: The missing sharing modes FILE_SHARE_READ and FILE_SHARE_WRITE do
	   NOT result in a STATUS_SHARING_VIOLATION, if another handle is
	   opened for reading/writing metadata only.  In other words, if
	   another handle is open, but does not have the file open with
	   FILE_READ_DATA or FILE_WRITE_DATA, the following NtOpenFile call
	   will succeed.  So, apparently there is no reliable way to find out
	   if a file is already open elsewhere for other purposes than
	   reading and writing data.  */
  如果 (shareable)
    status = STATUS_SHARING_VIOLATION;
  否则
    status = NtOpenFile (&fh, access, &attr, &io, FILE_SHARE_DELETE, flags);
  /* STATUS_SHARING_VIOLATION is what we expect. STATUS_LOCK_NOT_GRANTED can
     be generated under not quite clear circumstances when trying to open a
     file on NFS with FILE_SHARE_DELETE only.  This has been observed with
     SFU 3.5 if the NFS share has been mounted under a drive letter.  It's
     not generated for all files, but only for some.  If it's generated once
     for a file, it will be generated all the time.  It looks as if wrong file
     state information is stored within the NFS client which never times out.
     Opening the file with FILE_SHARE_VALID_FLAGS will work, though, and it
     is then possible to delete the file quite normally. */
  如果 (status == STATUS_SHARING_VIOLATION || status == STATUS_LOCK_NOT_GRANTED)
    {
      debug_printf ("Sharing violation when opening %S",
		    pc.get_nt_native_path ());
      /* We never call try_to_bin on NetApp.  Netapp filesystems don't
	 understand the "move and delete" method at all and have all kinds
	 of weird effects.  Just setting the delete dispositon usually
	 works fine, though.

	 NFS implements its own mechanism to remove in-use files, which looks
	 quite similar to what we do in try_to_bin for remote files.  However,
	 apparently it doesn't work as desired in all cases.  This has been
	 observed when running the gawk 4.1.62++ testcase "testext.awk" under
	 Windows 10.  So for NFS we still call try_to_bin to rename the file,
	 at least to make room for subsequent creation of a file with the
	 same filename. */
      如果 (!pc.fs_is_netapp ())
	bin_stat = move_to_bin;
      /* If the file is not a directory, of if we didn't set the move_to_bin
	 flag, just proceed with the FILE_SHARE_VALID_FLAGS set. */
      如果 (!pc.isdir () || bin_stat == dont_move)
	status = NtOpenFile (&fh, access, &attr, &io,
			     FILE_SHARE_VALID_FLAGS, flags);
      否则
	{
	  /* Otherwise it's getting tricky.  The directory is opened in some
	     process, so we're supposed to move it to the recycler and mark it
	     for deletion.  But what if the directory is not empty?  The move
	     will work, but the subsequent delete will fail.  So we would
	     have to move it back.  While we do that in try_to_bin, it's bad,
	     because the move results in a temporary inconsistent state.
	     So, we test first if the directory is empty.  If not, we bail
	     out with STATUS_DIRECTORY_NOT_EMPTY.  This avoids most of the
	     problems. */
	  status = NtOpenFile (&fh, access | FILE_LIST_DIRECTORY | SYNCHRONIZE,
			       &attr, &io, FILE_SHARE_VALID_FLAGS,
			       flags | FILE_SYNCHRONOUS_IO_NONALERT);
	  如果 (NT_SUCCESS (status))
	    {
	      status = check_dir_not_empty (fh, pc);
	      如果 (!NT_SUCCESS (status))
		{
		  NtClose (fh);
		  如果 (fh_ro)
		    NtClose (fh_ro);
		  跳转 out;
		}
	    }
	}
    }
  如果 (fh_ro)
    NtClose (fh_ro);
  如果 (!NT_SUCCESS (status))
    {
      如果 (status == STATUS_DELETE_PENDING)
	{
	  debug_printf ("Delete %S already pending", pc.get_nt_native_path ());
	  status = STATUS_SUCCESS;
	  跳转 out;
	}
      debug_printf ("Opening %S for delete failed, status = %y",
		    pc.get_nt_native_path (), status);
      跳转 out;
    }
  /* Try to move to bin if a sharing violation occured.  If that worked,
     we're done. */
  如果 (bin_stat == move_to_bin
      && (bin_stat = try_to_bin (pc, fh, access, flags)) >= has_been_moved)
    {
      如果 (bin_stat == has_been_moved)
	status = STATUS_SUCCESS;
      否则
	{
	  status = STATUS_DIRECTORY_NOT_EMPTY;
	  NtClose (fh);
	}
      跳转 out;
    }

try_again:
  /* Try to set delete disposition. */
  status = NtSetInformationFile (fh, &io, &disp, 大小 disp,
				 FileDispositionInformation);
  如果 (!NT_SUCCESS (status))
    {
      debug_printf ("Setting delete disposition on %S failed, status = %y",
		    pc.get_nt_native_path (), status);
      如果 (status == STATUS_DIRECTORY_NOT_EMPTY)
	{
	  NTSTATUS status2 = STATUS_SUCCESS;

	  如果 (!reopened)
	    {
	      /* Have to close and reopen the file from scratch, otherwise
		 we collide with the delete-only sharing mode. */
	      pc.get_object_attr (attr, sec_none_nih);
	      NtClose (fh);
	      status2 = NtOpenFile (&fh, access | FILE_LIST_DIRECTORY
					 | SYNCHRONIZE,
				    &attr, &io, FILE_SHARE_VALID_FLAGS,
				    flags | FILE_SYNCHRONOUS_IO_NONALERT);
	    }
	  如果 (NT_SUCCESS (status2) && reopened < 20)
	    {
	      /* Workaround rm -r problem:

		 Sometimes a deleted directory lingers in its parent dir
		 after the deleting handle has already been closed.  This
		 can break deleting the parent dir.  See the comment in
		 check_dir_not_empty for more information.

		 What we do here is this:  If check_dir_not_empty returns
		 STATUS_SUCCESS, the dir is either empty, or only inhabited
		 by already deleted entries.  If so, we try to move the dir
		 into the bin.  This usually works.

		 However, if we're on a filesystem which doesn't support
		 the try_to_bin method, or if moving to the bin doesn't work
		 for some reason, just try to delete the directory again,
		 with a very short grace period to free the CPU for a while.
		 This gives the OS time to clean up.  5ms is enough in my
		 testing to make sure that we don't have to try more than
		 once in practically all cases.
		 While this is an extrem bordercase, we don't want to hang
		 infinitely in case a file in the directory is in the "delete
		 pending" state but an application holds an open handle to it
		 for a longer time.  So we don't try this more than 20 times,
		 which means a process time of 100-120ms. */
	      如果 (check_dir_not_empty (fh, pc) == STATUS_SUCCESS)
		{
		  如果 (bin_stat == dont_move)
		    {
		      bin_stat = move_to_bin;
		      如果 (!pc.fs_is_nfs () && !pc.fs_is_netapp ())
			{
			  debug_printf ("Try-to-bin %S",
					pc.get_nt_native_path ());
			  bin_stat = try_to_bin (pc, fh, access, flags);
			}
		    }
		  /* Do NOT handle bin_stat == dir_not_empty here! */
		  如果 (bin_stat == has_been_moved)
		    status = STATUS_SUCCESS;
		  否则
		    {
		      debug_printf ("Try %S again", pc.get_nt_native_path ());
		      ++reopened;
		      Sleep (5L);
		      跳转 try_again;
		    }
		}
	    }
	  否则 如果 (status2 != STATUS_OBJECT_PATH_NOT_FOUND
		   && status2 !=  STATUS_OBJECT_NAME_NOT_FOUND)
	    {
	      fh = NULL;
	      debug_printf ("Opening dir %S for check_dir_not_empty failed, "
			    "status = %y", pc.get_nt_native_path (), status2);
	    }
	  否则 /* Directory disappeared between NtClose and NtOpenFile. */
	    status = STATUS_SUCCESS;
	}
      /* Trying to delete a hardlink to a file in use by the system in some
	 way (for instance, font files) by setting the delete disposition fails
	 with STATUS_CANNOT_DELETE.  Strange enough, deleting these hardlinks
	 using delete-on-close semantic works... most of the time.

	 Don't use delete-on-close on remote shares.  If two processes
	 have open handles on a file and one of them calls unlink, the
	 file is removed from the remote share even though the other
	 process still has an open handle.  That process than gets Win32
	 error 59, ERROR_UNEXP_NET_ERR when trying to access the file.
	 Microsoft KB 837665 describes this problem as a bug in 2K3, but
	 I have reproduced it on other systems. */
      否则 如果 (status == STATUS_CANNOT_DELETE
	       && (!pc.isremote () || pc.fs_is_ncfsd ()))
	{
	  HANDLE fh2;

	  debug_printf ("Cannot delete %S, try delete-on-close",
			pc.get_nt_native_path ());
	  /* Re-open from handle so we open the correct file no matter if it
	     has been moved to the bin or not. */
	  status = NtOpenFile (&fh2, DELETE,
			       pc.init_reopen_attr (attr, fh), &io,
			       bin_stat == move_to_bin ? FILE_SHARE_VALID_FLAGS
						       : FILE_SHARE_DELETE,
			       flags | FILE_DELETE_ON_CLOSE);
	  如果 (!NT_SUCCESS (status))
	    {
	      debug_printf ("Setting delete-on-close on %S failed, status = %y",
			    pc.get_nt_native_path (), status);
	      /* This is really the last chance.  If it hasn't been moved
		 to the bin already, try it now.  If moving to the bin
		 succeeds, we got rid of the file in some way, even if
		 unlinking didn't work. */
	      如果 (bin_stat == dont_move)
		bin_stat = try_to_bin (pc, fh, access, flags);
	      如果 (bin_stat >= has_been_moved)
		status = bin_stat == has_been_moved
				     ? STATUS_SUCCESS
				     : STATUS_DIRECTORY_NOT_EMPTY;
	    }
	  否则
	    NtClose (fh2);
	}
    }
  如果 (fh)
    {
      如果 (access & FILE_WRITE_ATTRIBUTES)
	{
	  /* Restore R/O attribute if setting the delete disposition failed. */
	  如果 (!NT_SUCCESS (status))
	    NtSetAttributesFile (fh, pc.file_attributes ());
	  /* If we succeeded, restore R/O attribute to accommodate hardlinks.
	     Only ever try to do this for our own winsymlinks, because there's
	     a problem with setting the delete disposition:
	     http://msdn.microsoft.com/en-us/library/ff545765%28VS.85%29.aspx
	     "Subsequently, the only legal operation by such a caller is
	     to close the open file handle."

	     FIXME?  We could use FILE_HARD_LINK_INFORMATION to find all
	     hardlinks and use one of them to restore the R/O bit, after the
	     NtClose, but before we stop the transaction.  This avoids the
	     aforementioned problem entirely . */
	  否则 如果 (pc.is_lnk_symlink () && num_links > 1)
	    NtSetAttributesFile (fh, pc.file_attributes ());
	}

      NtClose (fh);

    }
out:
  /* Stop transaction if we started one. */
  如果 (trans)
    stop_transaction (status, old_trans, trans);

  如果 (pc.isdir ())
    status = _unlink_nt_post_dir_check (status, &attr, pc);

  syscall_printf ("%S, return status = %y", pc.get_nt_native_path (), status);
  返回 status;
}

外部 "C" 整数
unlink (常量 字符 *ourname)
{
  整数 res = -1;
  dev_t devn;
  NTSTATUS status;

  path_conv win32_name (ourname, PC_SYM_NOFOLLOW, stat_suffixes);

  如果 (win32_name.error)
    {
      set_errno (win32_name.error);
      跳转 done;
    }

  devn = win32_name.get_device ();
  如果 (isproc_dev (devn))
    {
      set_errno (EROFS);
      跳转 done;
    }
  如果 (!win32_name.exists ())
    {
      debug_printf ("unlinking a nonexistent file");
      set_errno (ENOENT);
      跳转 done;
    }
  如果 (!win32_name.isondisk ())
    {
      debug_printf ("unlinking a virtual file");
      set_errno (EPERM);
      跳转 done;
    }
  否则 如果 (win32_name.isdir ())
    {
      debug_printf ("unlinking a directory");
      set_errno (EISDIR);
      跳转 done;
    }

  status = unlink_nt (win32_name, 假);
  如果 (NT_SUCCESS (status))
    res = 0;
  否则
    __seterrno_from_nt_status (status);

 done:
  syscall_printf ("%R = unlink(%s)", res, ourname);
  返回 res;
}

外部 "C" 整数
_remove_r (结构体 _reent *, 常量 字符 *ourname)
{
  path_conv win32_name (ourname, PC_SYM_NOFOLLOW);

  如果 (win32_name.error)
    {
      set_errno (win32_name.error);
      syscall_printf ("%R = remove(%s)",-1, ourname);
      返回 -1;
    }

  整数 res = win32_name.isdir () ? rmdir (ourname) : unlink (ourname);
  syscall_printf ("%R = remove(%s)", res, ourname);
  返回 res;
}

外部 "C" 整数
remove (常量 字符 *ourname)
{
  返回 _remove_r (_REENT, ourname);
}

外部 "C" pid_t
getpid ()
{
  syscall_printf ("%d = getpid()", myself->pid);
  返回 myself->pid;
}

外部 "C" pid_t
_getpid_r (结构体 _reent *)
{
  返回 getpid ();
}

/* getppid: POSIX 4.1.1.1 */
外部 "C" pid_t
getppid ()
{
  syscall_printf ("%d = getppid()", myself->ppid);
  返回 myself->ppid;
}

/* setsid: POSIX 4.3.2.1 */
外部 "C" pid_t
setsid (空)
{
  如果 (myself->pgid == myself->pid)
    syscall_printf ("hmm.  pgid %d pid %d", myself->pgid, myself->pid);
  否则
    {
      myself->ctty = CTTY_RELEASED;
      myself->sid = myself->pid;
      myself->pgid = myself->pid;
      如果 (cygheap->ctty)
	cygheap->close_ctty ();
      syscall_printf ("sid %d, pgid %d, %s", myself->sid, myself->pgid, myctty ());
      返回 myself->sid;
    }

  set_errno (EPERM);
  返回 -1;
}

外部 "C" pid_t
getsid (pid_t pid)
{
  pid_t res;
  如果 (!pid)
    res = myself->sid;
  否则
    {
      pinfo p (pid);
      如果 (p)
	res = p->sid;
      否则
	{
	  set_errno (ESRCH);
	  res = -1;
	}
    }
  syscall_printf ("%R = getsid(%d)", pid);
  返回 res;
}

外部 "C" ssize_t
read (整数 fd, 空 *ptr, size_t len)
{
  size_t res = (size_t) -1;

  pthread_testcancel ();

  __try
    {
      cygheap_fdget cfd (fd);
      如果 (cfd < 0)
	__leave;

      如果 ((cfd->get_flags () & O_PATH)
	  || (cfd->get_flags () & O_ACCMODE) == O_WRONLY)
	{
	  set_errno (EBADF);
	  __leave;
	}

      /* Could block, so let user know we at least got here.  */
      syscall_printf ("read(%d, %p, %d) %sblocking",
		      fd, ptr, len, cfd->is_nonblocking () ? "non" : "");

      cfd->read (ptr, len);
      res = len;
    }
  __except (EFAULT) {}
  __endtry
  syscall_printf ("%lR = read(%d, %p, %d)", res, fd, ptr, len);
  返回 (ssize_t) res;
}

外部 "C" ssize_t
readv (整数 fd, 常量 结构体 iovec *常量 iov, 常量 整数 iovcnt)
{
  ssize_t res = -1;

  pthread_testcancel ();

  __try
    {
      常量 ssize_t tot = check_iovec_for_read (iov, iovcnt);

      cygheap_fdget cfd (fd);
      如果 (cfd < 0)
	__leave;

      如果 (tot <= 0)
	{
	  res = tot;
	  __leave;
	}

      如果 ((cfd->get_flags () & O_PATH)
	  || (cfd->get_flags () & O_ACCMODE) == O_WRONLY)
	{
	  set_errno (EBADF);
	  __leave;
	}

      /* Could block, so let user know we at least got here.  */
      syscall_printf ("readv(%d, %p, %d) %sblocking",
		      fd, iov, iovcnt, cfd->is_nonblocking () ? "non" : "");

      res = cfd->readv (iov, iovcnt, tot);
    }
  __except (EFAULT) {}
  __endtry
  syscall_printf ("%lR = readv(%d, %p, %d)", res, fd, iov, iovcnt);
  返回 res;
}

外部 "C" ssize_t
pread (整数 fd, 空 *ptr, size_t len, off_t off)
{
  ssize_t res;

  pthread_testcancel ();

  cygheap_fdget cfd (fd);
  如果 (cfd < 0)
    res = -1;
  否则 如果 (cfd->get_flags () & O_PATH)
    {
      set_errno (EBADF);
      res = -1;
    }
  否则
    res = cfd->pread (ptr, len, off);

  syscall_printf ("%lR = pread(%d, %p, %d, %d)", res, fd, ptr, len, off);
  返回 res;
}

外部 "C" ssize_t
write (整数 fd, 常量 空 *ptr, size_t len)
{
  ssize_t res = -1;

  pthread_testcancel ();

  __try
    {
      cygheap_fdget cfd (fd);
      如果 (cfd < 0)
	__leave;

      如果 ((cfd->get_flags () & O_PATH)
	  || (cfd->get_flags () & O_ACCMODE) == O_RDONLY)
	{
	  set_errno (EBADF);
	  __leave;
	}

      /* Could block, so let user know we at least got here.  */
      如果 (fd == 1 || fd == 2)
	paranoid_printf ("write(%d, %p, %d)", fd, ptr, len);
      否则
	syscall_printf  ("write(%d, %p, %d)", fd, ptr, len);

      res = cfd->write (ptr, len);
    }
  __except (EFAULT) {}
  __endtry
  syscall_printf ("%lR = write(%d, %p, %d)", res, fd, ptr, len);
  返回 res;
}

外部 "C" ssize_t
writev (常量 整数 fd, 常量 结构体 iovec *常量 iov, 常量 整数 iovcnt)
{
  ssize_t res = -1;

  pthread_testcancel ();

  __try
    {
      常量 ssize_t tot = check_iovec_for_write (iov, iovcnt);

      cygheap_fdget cfd (fd);
      如果 (cfd < 0)
	__leave;

      如果 (tot <= 0)
	{
	  res = tot;
	  __leave;
	}

      如果 ((cfd->get_flags () & O_PATH)
	  || (cfd->get_flags () & O_ACCMODE) == O_RDONLY)
	{
	  set_errno (EBADF);
	  __leave;
	}

      /* Could block, so let user know we at least got here.  */
      如果 (fd == 1 || fd == 2)
	paranoid_printf ("writev(%d, %p, %d)", fd, iov, iovcnt);
      否则
	syscall_printf  ("writev(%d, %p, %d)", fd, iov, iovcnt);

      res = cfd->writev (iov, iovcnt, tot);
    }
  __except (EFAULT) {}
  __endtry
  如果 (fd == 1 || fd == 2)
    paranoid_printf ("%lR = writev(%d, %p, %d)", res, fd, iov, iovcnt);
  否则
    syscall_printf ("%lR = writev(%d, %p, %d)", res, fd, iov, iovcnt);
  返回 res;
}

外部 "C" ssize_t
pwrite (整数 fd, 常量 空 *ptr, size_t len, off_t off)
{
  pthread_testcancel ();

  ssize_t res;
  cygheap_fdget cfd (fd);
  如果 (cfd < 0)
    res = -1;
  否则 如果 (cfd->get_flags () & O_PATH)
    {
      set_errno (EBADF);
      res = -1;
    }
  否则
    res = cfd->pwrite (常量转换<空 *> (ptr), len, off);

  syscall_printf ("%lR = pwrite(%d, %p, %d, %d)", res, fd, ptr, len, off);
  返回 res;
}

/* _open */
/* newlib's fcntl.h defines _open as taking variable args so we must
   correspond.  The third arg if it exists is: mode_t mode. */
外部 "C" 整数
open (常量 字符 *unix_path, 整数 flags, ...)
{
  整数 res = -1;
  整数 fd = -1;
  va_list ap;
  mode_t mode = 0;
  fhandler_base *fh = NULL;
  fhandler_base *fh_file = NULL;

  pthread_testcancel ();

  __try
    {
      syscall_printf ("open(%s, %y)", unix_path, flags);
      如果 (!*unix_path)
	{
	  set_errno (ENOENT);
	  __leave;
	}

      /* check for optional mode argument */
      va_start (ap, flags);
      mode = va_arg (ap, mode_t);
      va_end (ap);

      /* When O_PATH is specified in flags, flag bits other than O_CLOEXEC,
	 O_DIRECTORY, and O_NOFOLLOW are ignored. */
      如果 (flags & O_PATH)
	flags &= (O_PATH | O_CLOEXEC | O_DIRECTORY | O_NOFOLLOW);

      整数 opt = PC_OPEN | PC_SYM_NOFOLLOW_PROCFD;
      opt |= (flags & (O_NOFOLLOW | O_EXCL)) ? PC_SYM_NOFOLLOW
					     : PC_SYM_FOLLOW;

      /* If we're opening a FIFO, we will call device_access_denied
	 below.  This leads to a call to fstat, which can use the
	 path_conv handle. */
      opt |= PC_KEEP_HANDLE;
      如果 (!(fh = build_fh_name (unix_path, opt, stat_suffixes)))
	__leave;		/* errno already set */
      opt &= ~PC_KEEP_HANDLE;
      如果 (!fh->isfifo ())
	fh->pc.close_conv_handle ();
      如果 ((flags & O_NOFOLLOW) && fh->issymlink () && !(flags & O_PATH))
	{
	  set_errno (ELOOP);
	  __leave;
	}
      如果 ((flags & O_DIRECTORY) && fh->exists () && !fh->pc.isdir ())
	{
	  set_errno (ENOTDIR);
	  __leave;
	}
      如果 (((flags & (O_CREAT | O_EXCL)) == (O_CREAT | O_EXCL)) && fh->exists ())
	{
	  set_errno (EEXIST);
	  __leave;
	}
      如果 (flags & O_TMPFILE)
	{
	  如果 ((flags & O_ACCMODE) != O_WRONLY && (flags & O_ACCMODE) != O_RDWR)
	    {
	      set_errno (EINVAL);
	      __leave;
	    }
	  如果 (!fh->pc.isdir ())
	    {
	      set_errno (fh->exists () ? ENOTDIR : ENOENT);
	      __leave;
	    }
	  /* Unfortunately Windows does not allow to create a nameless file.
	     So create unique filename instead.  It starts with ".cyg_tmp_",
	     followed by an 8 byte unique hex number, followed by an 8 byte
	     random hex number. */
	  int64_t rnd;
	  字符 *new_path;

	  new_path = (字符 *) malloc (strlen (fh->get_name ())
				      + 1  /* slash */
				      + 10 /* prefix */
				      + 16 /* 64 bit unique id as hex*/
				      + 16 /* 64 bit random number as hex */
				      + 1  /* trailing NUL */);
	  如果 (!new_path)
	    __leave;
	  fh->set_unique_id ();
	  RtlGenRandom (&rnd, 大小 rnd);
	  __small_sprintf (new_path, "%s/%s%016X%016X",
			   fh->get_name (), ".cyg_tmp_",
			   fh->get_unique_id (), rnd);

	  如果 (!(fh_file = build_fh_name (new_path, opt, NULL)))
	    {
	      free (new_path);
	      __leave;		/* errno already set */
	    }
	  删除 fh;
	  fh = fh_file;
	}

      /* Reserve an fdtable entry here, before calling open_with_arch() below.
         Otherwise there's a tiny chance of hitting OPEN_MAX further on which
         could create a new file without any way for Cygwin to refer to it. */
      cygheap->fdtab.lock();
      fd = cygheap->fdtab.find_unused_handle ();
      如果 (fd < 0)
	{
	  cygheap->fdtab.unlock ();
	  __leave;		/* errno already set */
	}
      cygheap->fdtab.reserve (fd);
      cygheap->fdtab.unlock ();

      如果 (fh->dev () == FH_PROCESSFD && fh->pc.follow_fd_symlink ())
	{
	  /* Reopen file by descriptor */
	  fh_file = fh->fd_reopen (flags, mode & 07777);
	  如果 (!fh_file)
	    __leave;
	  删除 fh;
	  fh = fh_file;
	}
      否则
	{
	  如果 (fh->is_fs_special ())
	    {
	      如果 (fh->device_access_denied (flags))
		__leave;	/* errno already set */
	      否则 如果 (fh->isfifo ())
		fh->pc.close_conv_handle ();
	    }
	  如果 (!fh->open_with_arch (flags, mode & 07777))
	    __leave;		/* errno already set */
	}
      /* Move O_TMPFILEs to the bin to avoid blocking the parent dir. */
      如果 ((flags & O_TMPFILE) && !fh->pc.isremote ())
	try_to_bin (fh->pc, fh->get_handle (), DELETE,
		    FILE_OPEN_FOR_BACKUP_INTENT);

      cygheap->fdtab.lock ();
      cygheap->fdtab.set_fhandler (fd, fh);
      fh->inc_refcnt ();
      cygheap->fdtab.unlock ();

      如果 (fd <= 2)
	set_std_handle (fd);
      res = fd;
    }
  __except (EFAULT) {}
  __endtry
    如果 (res < 0 && fd >= 0)
      {
	cygheap->fdtab.lock ();
	cygheap->fdtab.unreserve (fd);
	cygheap->fdtab.unlock ();
      }
  如果 (res < 0 && fh)
    删除 fh;
  syscall_printf ("%R = open(%s, %y)", res, unix_path, flags);
  返回 res;
}

静态 整数
posix_getdents_lseek (cygheap_fdget &cfd, off_t pos, 整数 dir)
{
  长整型 cur = cfd->telldir (cfd->getdents_dir ());
  长整型 abs_pos;

  开关 (dir)
    {
    情况 SEEK_CUR:
      abs_pos = cur + pos;
      中断;
    情况 SEEK_SET:
    情况 SEEK_DATA:
      abs_pos = pos;
      中断;
    情况 SEEK_END:
    情况 SEEK_HOLE:
      /* First read full dir to learn end-of-dir position. */
      当 (::readdir (cfd->getdents_dir ()))
	;
      长整型 eod = cfd->telldir (cfd->getdents_dir ());
      /* Seek back so it looks like nothing happend in error case */
      cfd->seekdir (cfd->getdents_dir (), cur);
      如果 (dir == SEEK_HOLE)
	{
	  如果 (pos > eod)
	    {
	      set_errno (ENXIO);
	      返回 -1;
	    }
	  abs_pos = eod;
	}
      否则
	abs_pos = eod + pos;
      中断;
    }
  如果 (abs_pos < 0)
    {
      set_errno (EINVAL);
      返回 -1;
    }
  如果 (abs_pos != cur)
    {
      cfd->seekdir (cfd->getdents_dir (), abs_pos);
      /* In SEEK_DATA case, check that we didn't seek beyond EOF */
      如果 (dir == SEEK_DATA || dir == SEEK_HOLE)
	{
	  pos = cfd->telldir (cfd->getdents_dir ());
	  如果 (pos < abs_pos)
	    {
	      /* Seek back so it looks like nothing happend */
	      cfd->seekdir (cfd->getdents_dir (), cur);
	      set_errno (ENXIO);
	      返回 -1;
	    }
	}
    }
  返回 abs_pos;
}

外部 "C" off_t
lseek (整数 fd, off_t pos, 整数 dir)
{
  off_t res;

  如果 (dir < SEEK_SET || dir > SEEK_HOLE)
    {
      set_errno (EINVAL);
      res = -1;
    }
  否则
    {
      cygheap_fdget cfd (fd);
      如果 (cfd < 0)
	res = -1;
      否则 如果 (cfd->getdents_dir ())
	res = posix_getdents_lseek (cfd, pos, dir);
      否则
	res = cfd->lseek (pos, dir);
    }
  /* Can't use %R/%lR here since res is always 8 bytes */
  syscall_printf (res == -1 ? "%D = lseek(%d, %D, %d), errno %d"
			    : "%D = lseek(%d, %D, %d)",
		  res, fd, pos, dir, get_errno ());

  返回 res;
}

/* Takes three flag values:

   -1: default behaviour, called from close(2).

    0: called via posix_close (0), i.e., the call shall not return -1 with
       errno set to [EINTR], which implies that fildes will always be closed
       (except for [EBADF], where fildes was invalid).

    POSIX_CLOSE_RESTART: called via posix_close (POSIX_CLOSE_RESTART), i. e.
       if the call is interrupted by a signal that is to be caught, the call
       may return -1 with errno set to [EINTR], in which case fildes
       shall be left open; however, it is unspecified whether fildes can
       subsequently be passed to any function except close() or posix_close()
       without error.

     Note that POSIX_CLOSE_RESTART means the opposite of SA_RESTART! */
静态 内联 整数
__close (整数 fd, 整数 flag)
{
  整数 res;

  pthread_testcancel ();

  cygheap_fdget cfd (fd, 真);
  如果 (cfd < 0)
    res = -1;
  否则
    {
      res = cfd->close_with_arch (flag);
      如果 (res != EINTR)
	cfd.release ();
    }

  返回 res;
}

外部 "C" 整数
close (整数 fd)
{
  syscall_printf ("close(%d)", fd);
  整数 ret =  __close (fd, -1);
  syscall_printf ("%R = close(%d)", ret, fd);
  返回 ret;
}

外部 "C" 整数
posix_close (整数 fd, 整数 flag)
{
   整数 real_flag = flag;

  /* POSIX-1.2024 says: If flag is invalid, posix_close() may fail with errno
     set to [EINVAL], but shall otherwise behave as if flag had been 0 and
     close fd. */
  如果 (real_flag != 0 && real_flag != POSIX_CLOSE_RESTART)
    real_flag = 0;
  syscall_printf ("posix_close(%d, %d)", fd, flag);
  整数 ret = __close (fd, real_flag);
  如果 (!ret && flag != real_flag)
    {
      set_errno (EINVAL);
      ret = -1;
    }
  syscall_printf ("%R = posix_close(%d, %d)", ret, fd, flag);
  返回 ret;
}

外部 "C" 整数
isatty (整数 fd)
{
  整数 res;

  cygheap_fdget cfd (fd);
  如果 (cfd < 0)
    res = 0;
  否则
    res = cfd->is_tty ();
  syscall_printf ("%R = isatty(%d)", res, fd);
  返回 res;
}

外部 "C" 整数
link (常量 字符 *oldpath, 常量 字符 *newpath)
{
  整数 res = -1;
  fhandler_base *fh;

  如果 (!(fh = build_fh_name (oldpath, PC_SYM_NOFOLLOW | PC_KEEP_HANDLE,
			    stat_suffixes)))
    跳转 error;

  如果 (fh->error ())
    {
      debug_printf ("got %d error from build_fh_name", fh->error ());
      set_errno (fh->error ());
    }
  否则 如果 (fh->pc.isdir ())
    set_errno (EPERM); /* We do not permit linking directories.  */
  否则 如果 (!fh->pc.exists ())
    set_errno (ENOENT);
  否则
    res = fh->link (newpath);

  删除 fh;
 error:
  syscall_printf ("%R = link(%s, %s)", res, oldpath, newpath);
  返回 res;
}

/* chown: POSIX 5.6.5.1 */
/*
 * chown () is only implemented for Windows NT.  Under other operating
 * systems, it is only a stub that always returns zero.
 */
静态 整数
chown_worker (常量 字符 *name, 无符号 fmode, uid_t uid, gid_t gid)
{
  整数 res = -1;
  fhandler_base *fh;

  如果 (!(fh = build_fh_name (name, fmode, stat_suffixes)))
    跳转 error;

  如果 (fh->error ())
    {
      debug_printf ("got %d error from build_fh_name", fh->error ());
      set_errno (fh->error ());
    }
  否则
    res = fh->fchown (uid, gid);

  删除 fh;
 error:
  syscall_printf ("%R = %schown(%s,...)",
		  res, (fmode & PC_SYM_NOFOLLOW) ? "l" : "", name);
  返回 res;
}

外部 "C" 整数
chown (常量 字符 * name, uid_t uid, gid_t gid)
{
  返回 chown_worker (name, PC_SYM_FOLLOW, uid, gid);
}

外部 "C" 整数
lchown (常量 字符 * name, uid_t uid, gid_t gid)
{
  返回 chown_worker (name, PC_SYM_NOFOLLOW, uid, gid);
}

外部 "C" 整数
fchown (整数 fd, uid_t uid, gid_t gid)
{
  cygheap_fdget cfd (fd);
  如果 (cfd < 0)
    {
      syscall_printf ("-1 = fchown (%d,...)", fd);
      返回 -1;
    }
  否则 如果 (cfd->get_flags () & O_PATH)
    {
      set_errno (EBADF);
      返回 -1;
    }

  整数 res = cfd->fchown (uid, gid);

  syscall_printf ("%R = fchown(%s,...)", res, cfd->get_name ());
  返回 res;
}

/* umask: POSIX 5.3.3.1 */
外部 "C" mode_t
umask (mode_t mask)
{
  mode_t oldmask;

  oldmask = cygheap->umask;
  cygheap->umask = mask & 0777;
  返回 oldmask;
}

#define FILTERED_MODE(m)	((m) & (S_ISUID | S_ISGID | S_ISVTX \
					| S_IRWXU | S_IRWXG | S_IRWXO))

整数
chmod_device (path_conv& pc, mode_t mode)
{
  返回 mknod_worker (pc, (pc.dev.mode () & S_IFMT) | FILTERED_MODE (mode),
		       pc.dev.get_major (), pc.dev.get_minor ());
}

/* chmod: POSIX 5.6.4.1 */
外部 "C" 整数
chmod (常量 字符 *path, mode_t mode)
{
  整数 res = -1;
  fhandler_base *fh;
  如果 (!(fh = build_fh_name (path, PC_SYM_FOLLOW, stat_suffixes)))
    跳转 error;

  如果 (fh->error ())
    {
      debug_printf ("got %d error from build_fh_name", fh->error ());
      set_errno (fh->error ());
    }
  否则
    res = fh->fchmod (FILTERED_MODE (mode));

  删除 fh;
 error:
  syscall_printf ("%R = chmod(%s, 0%o)", res, path, mode);
  返回 res;
}

/* fchmod: P96 5.6.4.1 */

外部 "C" 整数
fchmod (整数 fd, mode_t mode)
{
  cygheap_fdget cfd (fd);
  如果 (cfd < 0)
    {
      syscall_printf ("-1 = fchmod (%d, 0%o)", fd, mode);
      返回 -1;
    }
  否则 如果 (cfd->get_flags () & O_PATH)
    {
      set_errno (EBADF);
      返回 -1;
    }

  返回 cfd->fchmod (FILTERED_MODE (mode));
}

静态 结构体 stat dev_st;
静态 布尔类型 dev_st_inited;

空
fhandler_base::stat_fixup (结构体 stat *buf)
{
  /* For devices, set inode number to device number.  This gives us a valid,
     unique inode number without having to call hash_path_name.  /dev/tty needs
     a bit of persuasion to get the same st_ino value in stat and fstat. */
  如果 (!buf->st_ino)
    {
      如果 (get_major () == DEV_VIRTFS_MAJOR)
	buf->st_ino = get_ino ();
      否则 如果 (dev () == FH_TTY ||
	       ((get_major () == DEV_PTYS_MAJOR
		 || get_major () == DEV_CONS_MAJOR)
		&& !strcmp (get_name (), "/dev/tty")))
	buf->st_ino = FH_TTY;
      否则
	buf->st_ino = get_device ();
    }
  /* For /dev-based devices, st_dev must be set to the device number of /dev,
     not it's own device major/minor numbers.  What we do here to speed up
     the process is to fetch the device number of /dev only once, liberally
     assuming that /dev doesn't change over the lifetime of a process. */
  如果 (!buf->st_dev)
    {
      如果 (dev ().is_dev_resident ())
	{
	  如果 (!dev_st_inited)
	    {
	      stat ("/dev", &dev_st);
	      dev_st_inited = 真;
	    }
	  buf->st_dev = dev_st.st_dev;
	}
      否则
	buf->st_dev = get_device ();
    }
  /* Only set st_rdev if it's a device. */
  如果 (!buf->st_rdev && get_major () != DEV_VIRTFS_MAJOR)
    {
      buf->st_rdev = get_device ();
      /* consX, console, conin, and conout point to the same device.
	 Make sure the link count is correct. */
      如果 (buf->st_rdev == (dev_t) myself->ctty && iscons_dev (myself->ctty))
	buf->st_nlink = 4;
      /* CD-ROM drives have two links, /dev/srX and /dev/scdX. */
      否则 如果 (gnu_dev_major (buf->st_rdev) == DEV_CDROM_MAJOR)
	buf->st_nlink = 2;
    }
}

外部 "C" 整数
fstat (整数 fd, 结构体 stat *buf)
{
  整数 res;

  cygheap_fdget cfd (fd);
  如果 (cfd < 0)
    res = -1;
  否则
    {
      memset (buf, 0, 大小 (结构体 stat));
      res = cfd->fstat (buf);
      如果 (!res)
	cfd->stat_fixup (buf);
    }

  syscall_printf ("%R = fstat(%d, %p)", res, fd, buf);
  返回 res;
}

外部 "C" 整数
_fstat_r (结构体 _reent *ptr, 整数 fd, 结构体 stat *buf)
{
  整数 ret;

  如果 ((ret = fstat (fd, buf)) == -1)
    _REENT_ERRNO(ptr) = get_errno ();
  返回 ret;
}

/* fsync: P96 6.6.1.1 */
外部 "C" 整数
fsync (整数 fd)
{
  pthread_testcancel ();
  cygheap_fdget cfd (fd);
  如果 (cfd < 0)
    {
      syscall_printf ("-1 = fsync (%d)", fd);
      返回 -1;
    }
  返回 cfd->fsync ();
}

静态 空
sync_worker (HANDLE dir, USHORT len, LPCWSTR vol)
{
  NTSTATUS status;
  HANDLE fh;
  IO_STATUS_BLOCK io;
  OBJECT_ATTRIBUTES attr;
  UNICODE_STRING uvol = { len, len, (WCHAR *) vol };

  InitializeObjectAttributes (&attr, &uvol, OBJ_CASE_INSENSITIVE, dir, NULL);
  status = NtOpenFile (&fh, GENERIC_WRITE, &attr, &io,
		       FILE_SHARE_VALID_FLAGS, 0);
  如果 (!NT_SUCCESS (status))
    debug_printf ("NtOpenFile (%S), status %y", &uvol, status);
  否则
    {
      status = NtFlushBuffersFile (fh, &io);
      如果 (!NT_SUCCESS (status))
	debug_printf ("NtFlushBuffersFile (%S), status %y", &uvol, status);
      NtClose (fh);
    }
}

/* sync: SUSv3 */
外部 "C" 空
sync ()
{
  OBJECT_ATTRIBUTES attr;
  NTSTATUS status;
  HANDLE devhdl;
  UNICODE_STRING device;

  /* Open \Device object directory. */
  RtlInitUnicodeString (&device, L"\\Device");
  InitializeObjectAttributes (&attr, &device, OBJ_CASE_INSENSITIVE, NULL, NULL);
  status = NtOpenDirectoryObject (&devhdl, DIRECTORY_QUERY, &attr);
  如果 (!NT_SUCCESS (status))
    {
      debug_printf ("NtOpenDirectoryObject, status %y", status);
      返回;
    }
  /* Traverse \Device directory ... */
  tmp_pathbuf tp;
  PDIRECTORY_BASIC_INFORMATION dbi_buf = (PDIRECTORY_BASIC_INFORMATION)
					 tp.w_get ();
  BOOLEAN restart = TRUE;
  布尔类型 last_run = 假;
  ULONG context = 0;
  当 (!last_run)
    {
      status = NtQueryDirectoryObject (devhdl, dbi_buf, 65536, FALSE, restart,
				       &context, NULL);
      如果 (!NT_SUCCESS (status))
	{
	  debug_printf ("NtQueryDirectoryObject, status %y", status);
	  中断;
	}
      如果 (status != STATUS_MORE_ENTRIES)
	last_run = 真;
      restart = FALSE;
      循环 (PDIRECTORY_BASIC_INFORMATION dbi = dbi_buf;
	   dbi->ObjectName.Length > 0;
	   dbi++)
	{
	  /* ... and call sync_worker for each HarddiskVolumeX entry. */
	  如果 (dbi->ObjectName.Length >= 15 * 大小 (WCHAR)
	      && !wcsncasecmp (dbi->ObjectName.Buffer, L"HarddiskVolume", 14)
	      && iswdigit (dbi->ObjectName.Buffer[14]))
	    sync_worker (devhdl, dbi->ObjectName.Length,
			 dbi->ObjectName.Buffer);
	}
    }
  NtClose (devhdl);
}

/* Cygwin internal */
整数
stat_worker (path_conv &pc, 结构体 stat *buf)
{
  整数 res = -1;

  __try
    {
      如果 (pc.error)
	{
	  debug_printf ("got %d error from path_conv", pc.error);
	  set_errno (pc.error);
	}
      否则 如果 (pc.exists ())
	{
	  fhandler_base *fh;

	  memset (buf, 0, 大小 (*buf));

	  如果 (!(fh = build_fh_pc (pc)))
	    __leave;

	  debug_printf ("(%S, %p, %p), file_attributes %d",
			pc.get_nt_native_path (), buf, fh, (DWORD) *fh);

	  res = fh->fstat (buf);
	  如果 (!res)
	    fh->stat_fixup (buf);
	  删除 fh;
	}
      否则
	set_errno (ENOENT);
    }
  __except (EFAULT) {}
  __endtry
  syscall_printf ("%d = (%S,%p)", res, pc.get_nt_native_path (), buf);
  返回 res;
}

外部 "C" 整数
stat (常量 字符 *__restrict name, 结构体 stat *__restrict buf)
{
  syscall_printf ("entering");
  path_conv pc (name, PC_SYM_FOLLOW | PC_POSIX | PC_KEEP_HANDLE
		      | PC_SYM_NOFOLLOW_PROCFD,
		stat_suffixes);
  返回 stat_worker (pc, buf);
}

外部 "C" 整数
_stat_r (结构体 _reent *__restrict ptr, 常量 字符 *__restrict name,
	   结构体 stat *buf)
{
  整数 ret;

  如果 ((ret = stat (name, buf)) == -1)
    _REENT_ERRNO(ptr) = get_errno ();
  返回 ret;
}

/* lstat: Provided by SVR4 and 4.3+BSD, POSIX? */
外部 "C" 整数
lstat (常量 字符 *__restrict name, 结构体 stat *__restrict buf)
{
  syscall_printf ("entering");
  path_conv pc (name, PC_SYM_NOFOLLOW | PC_POSIX | PC_KEEP_HANDLE,
		stat_suffixes);
  返回 stat_worker (pc, buf);
}

外部 "C" 整数
access (常量 字符 *fn, 整数 flags)
{
  // flags were incorrectly specified
  整数 res = -1;
  如果 (flags & ~(F_OK|R_OK|W_OK|X_OK))
    set_errno (EINVAL);
  否则
    {
      fhandler_base *fh = build_fh_name (fn, PC_SYM_FOLLOW | PC_KEEP_HANDLE,
					 stat_suffixes);
      如果 (fh)
	{
	  res =  fh->fhaccess (flags, 假);
	  删除 fh;
	}
    }
  debug_printf ("returning %d", res);
  返回 res;
}

/* Linux provides this extension; it is basically a wrapper around the
   POSIX:2008 faccessat (AT_FDCWD, fn, flags, AT_EACCESS).  We also
   provide eaccess as an alias for this, in cygwin.din.  */
外部 "C" 整数
euidaccess (常量 字符 *fn, 整数 flags)
{
  // flags were incorrectly specified
  整数 res = -1;
  如果 (flags & ~(F_OK|R_OK|W_OK|X_OK))
    set_errno (EINVAL);
  否则
    {
      fhandler_base *fh = build_fh_name (fn, PC_SYM_FOLLOW | PC_KEEP_HANDLE,
					 stat_suffixes);
      如果 (fh)
	{
	  res =  fh->fhaccess (flags, 真);
	  删除 fh;
	}
    }
  debug_printf ("returning %d", res);
  返回 res;
}

静态 空
rename_append_suffix (path_conv &pc, 常量 字符 *path, size_t len,
		      常量 字符 *suffix)
{
  字符 buf[len + 5];

  如果 (ascii_strcasematch (path + len - 4, ".lnk")
      || ascii_strcasematch (path + len - 4, ".exe"))
    len -= 4;
  stpcpy (stpncpy (buf, path, len), suffix);
  pc.check (buf, PC_SYM_NOFOLLOW);
}

/* This function tests if a filename has one of the "approved" executable
   suffix.  This list is probably not complete... */
静态 内联 布尔类型
nt_path_has_executable_suffix (PUNICODE_STRING upath)
{
  静态 常量 PUNICODE_STRING blessed_executable_suffixes[] =
  {
    &ro_u_exe,
    &ro_u_scr,
    &ro_u_sys,
    NULL
  };

  USHORT pos = upath->Length / 大小 (WCHAR);
  PWCHAR path;
  UNICODE_STRING usuf;
  常量 PUNICODE_STRING *suf;

  /* Too short for a native path? */
  如果 (pos < 8)
    返回 假;
  /* Assumption: All executable suffixes have a length of three. */
  path = upath->Buffer + pos - 4;
  如果 (*path != L'.')
    返回 假;
  RtlInitCountedUnicodeString (&usuf, path, 4 * 大小 (WCHAR));
  循环 (suf = blessed_executable_suffixes; *suf; ++suf)
    如果 (RtlEqualUnicodeString (&usuf, *suf, TRUE))
      返回 真;
  返回 假;
}

内联 整数
set_same_file_return (布尔类型 noreplace)
{
  如果 (!noreplace)
    返回 0;
  set_errno (EEXIST);
  返回 -1;
}
/* If newpath names an existing file and the RENAME_NOREPLACE flag is
   specified, fail with EEXIST.  Exception: Don't fail if the purpose
   of the rename is just to change the case of oldpath on a
   case-insensitive file system. */
静态 整数
rename2 (常量 字符 *oldpath, 常量 字符 *newpath, 无符号 整数 at2flags)
{
  tmp_pathbuf tp;
  整数 res = -1;
  path_conv oldpc, newpc, new2pc, *dstpc, *removepc = NULL;
  布尔类型 old_dir_requested = 假, new_dir_requested = 假;
  布尔类型 old_explicit_suffix = 假, new_explicit_suffix = 假;
  布尔类型 use_posix_semantics;
  布尔类型 noreplace = at2flags & RENAME_NOREPLACE;
  size_t olen, nlen;
  布尔类型 equal_path;
  NTSTATUS status = STATUS_SUCCESS;
  HANDLE fh = NULL, nfh;
  HANDLE old_trans = NULL, trans = NULL;
  OBJECT_ATTRIBUTES attr;
  IO_STATUS_BLOCK io;
  FILE_STANDARD_INFORMATION ofsi;
  PFILE_RENAME_INFORMATION pfri;

  __try
    {
      如果 (at2flags & ~RENAME_NOREPLACE)
	/* RENAME_NOREPLACE is the only flag currently supported. */
	{
	  set_errno (EINVAL);
	  __leave;
	}
      如果 (!*oldpath || !*newpath)
	{
	  /* Reject rename("","x"), rename("x","").  */
	  set_errno (ENOENT);
	  __leave;
	}
      如果 (has_dot_last_component (oldpath, 真))
	{
	  /* Reject rename("dir/.","x").  */
	  oldpc.check (oldpath, PC_SYM_NOFOLLOW, stat_suffixes);
	  set_errno (oldpc.isdir () ? EINVAL : ENOTDIR);
	  __leave;
	}
      如果 (has_dot_last_component (newpath, 真))
	{
	  /* Reject rename("dir","x/.").  */
	  newpc.check (newpath, PC_SYM_NOFOLLOW, stat_suffixes);
	  set_errno (!newpc.exists () ? ENOENT
				      : newpc.isdir () ? EINVAL : ENOTDIR);
	  __leave;
	}

      /* A trailing slash requires that the pathname points to an existing
	 directory.  If it's not, it's a ENOTDIR condition.  The same goes
	 for newpath a bit further down this function. */
      olen = strlen (oldpath);
      如果 (isdirsep (oldpath[olen - 1]))
	{
	  字符 *buf;
	  字符 *p = stpcpy (buf = tp.c_get (), oldpath) - 1;
	  oldpath = buf;
	  当 (p >= oldpath && isdirsep (*p))
	    *p-- = '\0';
	  olen = p + 1 - oldpath;
	  如果 (!olen)
	    {
	      /* The root directory cannot be renamed.  This also rejects
		 the corner case of rename("/","/"), even though it is the
		 same file.  */
	      set_errno (EINVAL);
	      __leave;
	    }
	  old_dir_requested = 真;
	}
      oldpc.check (oldpath, PC_SYM_NOFOLLOW, stat_suffixes);
      如果 (oldpc.error)
	{
	  set_errno (oldpc.error);
	  __leave;
	}
      如果 (!oldpc.exists ())
	{
	  set_errno (ENOENT);
	  __leave;
	}
      如果 (oldpc.isspecial () && !oldpc.issocket () && !oldpc.is_fs_special ())
	{
	  /* No renames from virtual FS */
	  set_errno (EROFS);
	  __leave;
	}
      如果 (oldpc.has_attribute (FILE_ATTRIBUTE_REPARSE_POINT)
	  && !oldpc.issymlink ())
	{
	  /* Volume mount point.  If we try to rename a volume mount point, NT
	     returns STATUS_NOT_SAME_DEVICE ==> Win32 ERROR_NOT_SAME_DEVICE ==>
	     errno EXDEV.  That's bad since mv(1) will now perform a
	     cross-device move.  So what we do here is to treat the volume
	     mount point just like Linux treats a mount point. */
	  set_errno (EBUSY);
	  __leave;
	}
      如果 (old_dir_requested && !oldpc.isdir ())
	{
	  /* Reject rename("file/","x").  */
	  set_errno (ENOTDIR);
	  __leave;
	}
      如果 (oldpc.known_suffix ()
	   && (ascii_strcasematch (oldpath + olen - 4, ".lnk")
	       || ascii_strcasematch (oldpath + olen - 4, ".exe")))
	old_explicit_suffix = 真;

      nlen = strlen (newpath);
      如果 (isdirsep (newpath[nlen - 1]))
	{
	  字符 *buf;
	  字符 *p = stpcpy (buf = tp.c_get (), newpath) - 1;
	  newpath = buf;
	  当 (p >= newpath && isdirsep (*p))
	    *p-- = '\0';
	  nlen = p + 1 - newpath;
	  如果 (!nlen) /* The root directory is never empty.  */
	    {
	      set_errno (ENOTEMPTY);
	      __leave;
	    }
	  new_dir_requested = 真;
	}
      newpc.check (newpath, PC_SYM_NOFOLLOW, stat_suffixes);
      如果 (newpc.error)
	{
	  set_errno (newpc.error);
	  __leave;
	}
      如果 (newpc.isspecial () && !newpc.issocket ())
	{
	  /* No renames to virtual FSes */
	  set_errno (EROFS);
	  __leave;
	}
      如果 (new_dir_requested && !(newpc.exists ()
				 ? newpc.isdir () : oldpc.isdir ()))
	{
	  /* Reject rename("file1","file2/"), but allow rename("dir","d/").  */
	  set_errno (newpc.exists () ? ENOTDIR : ENOENT);
	  __leave;
	}
      如果 (newpc.exists ()
	  && (oldpc.isdir () ? !newpc.isdir () : newpc.isdir ()))
	{
	  /* Reject rename("file","dir") and rename("dir","file").  */
	  set_errno (newpc.isdir () ? EISDIR : ENOTDIR);
	  __leave;
	}
      如果 (newpc.known_suffix ()
	  && (ascii_strcasematch (newpath + nlen - 4, ".lnk")
	      || ascii_strcasematch (newpath + nlen - 4, ".exe")))
	new_explicit_suffix = 真;

      /* This test is necessary in almost every case, so do it once here. */
      equal_path = RtlEqualUnicodeString (oldpc.get_nt_native_path (),
					  newpc.get_nt_native_path (),
					  oldpc.objcaseinsensitive ());

      /* First check if oldpath and newpath only differ by case.  If so, it's
	 just a request to change the case of the filename.  By simply setting
	 the file attributes to INVALID_FILE_ATTRIBUTES (which translates to
	 "file doesn't exist"), all later tests are skipped. */
      如果 (oldpc.objcaseinsensitive () && newpc.exists () && equal_path
	  && old_explicit_suffix == new_explicit_suffix)
	{
	  如果 (RtlEqualUnicodeString (oldpc.get_nt_native_path (),
				     newpc.get_nt_native_path (),
				     FALSE))
	    {
	      res = set_same_file_return (noreplace);
	      __leave;
	    }
	  newpc.file_attributes (INVALID_FILE_ATTRIBUTES);
	}
      否则 如果 (oldpc.isdir ())
	{
	  /* Check for newpath being identical or a subdir of oldpath. */
	  如果 (RtlPrefixUnicodeString (oldpc.get_nt_native_path (),
				      newpc.get_nt_native_path (),
				      oldpc.objcaseinsensitive ()))
	    {
	      如果 (newpc.get_nt_native_path ()->Length
		  == oldpc.get_nt_native_path ()->Length)
		{
		  res = set_same_file_return (noreplace);
		  __leave;
		}
	      如果 (*(PWCHAR) ((PBYTE) newpc.get_nt_native_path ()->Buffer
			     + oldpc.get_nt_native_path ()->Length) == L'\\')
		{
		  set_errno (EINVAL);
		  __leave;
		}
	    }
	}
      否则 如果 (!newpc.exists ())
	{
	  如果 (equal_path && old_explicit_suffix != new_explicit_suffix)
	    {
	      newpc.check (newpath, PC_SYM_NOFOLLOW);
	      如果 (RtlEqualUnicodeString (oldpc.get_nt_native_path (),
					 newpc.get_nt_native_path (),
					 oldpc.objcaseinsensitive ()))
		{
		  res = set_same_file_return (noreplace);
		  __leave;
		}
	    }
	  否则 如果 (oldpc.is_lnk_special ()
		   && !RtlEqualUnicodePathSuffix (newpc.get_nt_native_path (),
						  &ro_u_lnk, TRUE))
	    rename_append_suffix (newpc, newpath, nlen, ".lnk");
	  否则 如果 (oldpc.is_binary () && !old_explicit_suffix
		   && oldpc.known_suffix ()
		   && !nt_path_has_executable_suffix
						(newpc.get_nt_native_path ()))
	    /* Never append .exe suffix if oldpath had .exe suffix given
	       explicitely, or if oldpath wasn't already a .exe file, or
	       if the destination filename has one of the blessed executable
	       suffixes.
	       Note: To rename an executable foo.exe to bar-without-suffix,
	       the .exe suffix must be given explicitly in oldpath. */
	    rename_append_suffix (newpc, newpath, nlen, ".exe");
	}
      否则
	{
	  如果 (equal_path && old_explicit_suffix != new_explicit_suffix)
	    {
	      newpc.check (newpath, PC_SYM_NOFOLLOW);
	      如果 (RtlEqualUnicodeString (oldpc.get_nt_native_path (),
					 newpc.get_nt_native_path (),
					 oldpc.objcaseinsensitive ()))
		{
		  res = set_same_file_return (noreplace);
		  __leave;
		}
	    }
	  否则 如果 (oldpc.is_lnk_special ())
	    {
	      如果 (!newpc.is_lnk_special ()
		  && !RtlEqualUnicodePathSuffix (newpc.get_nt_native_path (),
						 &ro_u_lnk, TRUE))
		{
		  rename_append_suffix (new2pc, newpath, nlen, ".lnk");
		  removepc = &newpc;
		}
	    }
	  否则 如果 (oldpc.is_binary ())
	    {
	      /* Never append .exe suffix if oldpath had .exe suffix given
		 explicitely, or if newfile is a binary (in which case the given
		 name probably makes sense as it is), or if the destination
		 filename has one of the blessed executable suffixes. */
	      如果 (!old_explicit_suffix && oldpc.known_suffix ()
		  && !newpc.is_binary ()
		  && !nt_path_has_executable_suffix
						(newpc.get_nt_native_path ()))
		{
		  rename_append_suffix (new2pc, newpath, nlen, ".exe");
		  removepc = &newpc;
		}
	    }
	  否则
	    {
	      /* If the new path is an existing .lnk symlink or a .exe file,
		 but the new path has not been specified with explicit suffix,
		 rename to the new name without suffix, as expected, but also
		 remove the clashing symlink or executable.  Did I ever mention
		 how I hate the file suffix idea? */
	      如果 ((newpc.is_lnk_special ()
		   || RtlEqualUnicodePathSuffix (newpc.get_nt_native_path (),
						 &ro_u_exe, TRUE))
		  && !new_explicit_suffix)
		{
		  new2pc.check (newpath, PC_SYM_NOFOLLOW, stat_suffixes);
		  newpc.get_nt_native_path ()->Length -= 4 * 大小 (WCHAR);
		  如果 (new2pc.is_binary () || new2pc.is_lnk_special ())
		    removepc = &new2pc;
		}
	    }
	}
      dstpc = (removepc == &newpc) ? &new2pc : &newpc;

      /* Check cross-device before touching anything.  Otherwise we might end
	 up with an unlinked target dir even if the actual rename didn't work.*/
      如果 (oldpc.fs_type () != dstpc->fs_type ()
	  || oldpc.fs_serial_number () != dstpc->fs_serial_number ())
	{
	  set_errno (EXDEV);
	  __leave;
	}

      /* Should we replace an existing file? */
      如果 ((removepc || dstpc->exists ()) && noreplace)
	{
	  set_errno (EEXIST);
	  __leave;
	}

      /* POSIX semantics only on local NTFS drives. For the OPEN_BY_FILE_ID
         flag, see MINIMAL_WIN_NTFS_FLAGS comment in fs_info::update. */
      use_posix_semantics = wincap.has_posix_rename_semantics ()
			&& !oldpc.isremote ()
			&& oldpc.fs_is_ntfs ()
			&& (oldpc.fs_flags () & FILE_SUPPORTS_OPEN_BY_FILE_ID);

ignore_posix_semantics_retry:
      /* Opening the file must be part of the transaction.  It's not sufficient
	 to call only NtSetInformationFile under the transaction.  Therefore we
	 have to start the transaction here, if necessary.  Don't start
	 transaction on W10 1709 or later on local NTFS.  Use POSIX semantics
	 instead. */
      如果 (!use_posix_semantics
	  && (dstpc->fs_flags () & FILE_SUPPORTS_TRANSACTIONS)
	  && (dstpc->isdir ()
	      || (!removepc && dstpc->has_attribute (FILE_ATTRIBUTE_READONLY))))
	start_transaction (old_trans, trans);

      整数 retry_count;
      retry_count = 0;
    retry:
      /* Talking about inconsistent behaviour...
	 - DELETE is required to rename a file.  So far, so good.
	 - At least one cifs FS (Tru64) needs FILE_READ_ATTRIBUTE, otherwise the
	   FileRenameInformation call fails with STATUS_ACCESS_DENIED.  However,
	   on NFS we get a STATUS_ACCESS_DENIED if FILE_READ_ATTRIBUTE is used
	   and the file we try to rename is a symlink.  Urgh.
	 - Samba (only some versions?) doesn't like the FILE_SHARE_DELETE
	   mode if the file has the R/O attribute set and returns
	   STATUS_ACCESS_DENIED in that case. */
      {
	ULONG access = DELETE
		       | (oldpc.fs_is_cifs () ? FILE_READ_ATTRIBUTES : 0);
	ULONG sharing = FILE_SHARE_READ | FILE_SHARE_WRITE
			| (oldpc.fs_is_samba () ? 0 : FILE_SHARE_DELETE);
	ULONG flags = FILE_OPEN_FOR_BACKUP_INTENT
		      | (oldpc.is_known_reparse_point ()
			 ? FILE_OPEN_REPARSE_POINT : 0);
	status = NtOpenFile (&fh, access,
			     oldpc.get_object_attr (attr, sec_none_nih),
			     &io, sharing, flags);
      }
      如果 (!NT_SUCCESS (status))
	{
	  debug_printf ("status %y", status);
	  如果 (status == STATUS_SHARING_VIOLATION
	      && cygwait (10L) != WAIT_SIGNALED)
	    {
	      /* Typical BLODA problem.  Some virus scanners check newly
		 generated files and while doing that disallow DELETE access.
		 That's really bad because it breaks applications which copy
		 files by creating a temporary filename and then rename the
		 temp filename to the target filename.  This renaming fails due
		 to the jealous virus scanner and the application fails to
		 create the target file.

		 This kludge tries to work around that by yielding until the
		 sharing violation goes away, or a signal arrived, or after
		 about a second, give or take. */
	      如果 (++retry_count < 40)
		{
		  yield ();
		  跳转 retry;
		}
	    }
	  否则 如果 (NT_TRANSACTIONAL_ERROR (status) && trans)
	    {
	      /* If NtOpenFile fails due to transactional problems, stop
		 transaction and go ahead without. */
	      stop_transaction (status, old_trans, trans);
	      debug_printf ("Transaction failure.  Retry open.");
	      跳转 retry;
	    }
	  __seterrno_from_nt_status (status);
	  __leave;
	}

      如果 (use_posix_semantics)
	跳转 skip_pre_W10_checks;

      /* Renaming a dir to another, existing dir fails always, even if
	 ReplaceIfExists is set to TRUE and the existing dir is empty.  So
	 we have to remove the destination dir first.  This also covers the
	 case that the destination directory is not empty.  In that case,
	 unlink_nt returns with STATUS_DIRECTORY_NOT_EMPTY. */
      如果 (dstpc->isdir ())
	{
	  status = unlink_nt (*dstpc, 假);
	  如果 (!NT_SUCCESS (status))
	    {
	      __seterrno_from_nt_status (status);
	      __leave;
	    }
	}
      /* You can't copy a file if the destination exists and has the R/O
	 attribute set.  Remove the R/O attribute first.  But first check
	 if a removepc exists.  If so, dstpc points to a non-existing file
	 due to a mangled suffix. */
      否则 如果 (!removepc && dstpc->has_attribute (FILE_ATTRIBUTE_READONLY))
	{
	  status = NtOpenFile (&nfh, FILE_WRITE_ATTRIBUTES,
			       dstpc->get_object_attr (attr, sec_none_nih),
			       &io, FILE_SHARE_VALID_FLAGS,
			       FILE_OPEN_FOR_BACKUP_INTENT
			       | (dstpc->is_known_reparse_point ()
				  ? FILE_OPEN_REPARSE_POINT : 0));
	  如果 (!NT_SUCCESS (status))
	    {
	      __seterrno_from_nt_status (status);
	      __leave;
	    }
	  status = NtSetAttributesFile (nfh, dstpc->file_attributes ()
					     & ~FILE_ATTRIBUTE_READONLY);
	  NtClose (nfh);
	  如果 (!NT_SUCCESS (status))
	    {
	      __seterrno_from_nt_status (status);
	      __leave;
	    }
	}

skip_pre_W10_checks:

      /* SUSv3: If the old argument and the new argument resolve to the same
	 existing file, rename() shall return successfully and perform no
	 other action.
	 The test tries to be as quick as possible.  Due to the above cross
	 device check we already know both files are on the same device.  So
	 it just tests if oldpath has more than 1 hardlink, then it opens
	 newpath and tests for identical file ids.  If so, oldpath and newpath
	 refer to the same file. */
      如果 ((removepc || dstpc->exists ())
	  && !oldpc.isdir ()
	  && NT_SUCCESS (NtQueryInformationFile (fh, &io, &ofsi, 大小 ofsi,
						 FileStandardInformation))
	  && ofsi.NumberOfLinks > 1
	  && NT_SUCCESS (NtOpenFile (&nfh, READ_CONTROL,
		     (removepc ?: dstpc)->get_object_attr (attr, sec_none_nih),
		     &io, FILE_SHARE_VALID_FLAGS,
		     FILE_OPEN_FOR_BACKUP_INTENT
		     | ((removepc ?: dstpc)->is_known_reparse_point ()
			? FILE_OPEN_REPARSE_POINT : 0))))
	{
	  FILE_INTERNAL_INFORMATION ofii, nfii;

	  如果 (NT_SUCCESS (NtQueryInformationFile (fh, &io, &ofii, 大小 ofii,
						  FileInternalInformation))
	      && NT_SUCCESS (NtQueryInformationFile (nfh, &io, &nfii,
						     大小 nfii,
						     FileInternalInformation))
	      && ofii.IndexNumber.QuadPart == nfii.IndexNumber.QuadPart)
	    {
	      debug_printf ("%s and %s are the same file", oldpath, newpath);
	      NtClose (nfh);
	      res = set_same_file_return (noreplace);
	      __leave;
	    }
	  NtClose (nfh);
	}
      /* Create FILE_RENAME_INFORMATION struct.  Using a tmp_pathbuf area
	 allows for paths of up to 32757 chars.  This test is just for
	 paranoia's sake. */
      如果 (dstpc->get_nt_native_path ()->Length
	  > NT_MAX_PATH * 大小 (WCHAR) - 大小 (FILE_RENAME_INFORMATION))
	{
	  debug_printf ("target filename too long");
	  set_errno (EINVAL);
	  __leave;
	}
      pfri = (PFILE_RENAME_INFORMATION) tp.w_get ();
      如果 (use_posix_semantics)
	pfri->Flags = noreplace ? 0
				: (FILE_RENAME_REPLACE_IF_EXISTS
				   | FILE_RENAME_POSIX_SEMANTICS
				   | FILE_RENAME_IGNORE_READONLY_ATTRIBUTE);
      否则
	pfri->ReplaceIfExists = !noreplace;
      pfri->RootDirectory = NULL;
      pfri->FileNameLength = dstpc->get_nt_native_path ()->Length;
      memcpy (&pfri->FileName,  dstpc->get_nt_native_path ()->Buffer,
	      pfri->FileNameLength);
      /* If dstpc points to an existing file and RENAME_NOREPLACE has
	 been specified, then we should get NT error
	 STATUS_OBJECT_NAME_COLLISION ==> Win32 error
	 ERROR_ALREADY_EXISTS ==> Cygwin error EEXIST. */
      status = NtSetInformationFile (fh, &io, pfri,
				     大小 *pfri + pfri->FileNameLength,
				     use_posix_semantics
				     ? FileRenameInformationEx
				     : FileRenameInformation);
      /* This happens if the access rights don't allow deleting the destination.
	 Even if the handle to the original file is opened with BACKUP
	 and/or RECOVERY, these flags don't apply to the destination of the
	 rename operation.  So, a privileged user can't rename a file to an
	 existing file, if the permissions of the existing file aren't right.
	 Like directories, we have to handle this separately by removing the
	 destination before renaming. */
      如果 (status == STATUS_ACCESS_DENIED && dstpc->exists ()
	  && !dstpc->isdir ())
	{
	  布尔类型 need_open = 假;

	  如果 ((dstpc->fs_flags () & FILE_SUPPORTS_TRANSACTIONS) && !trans)
	    {
	      /* As mentioned earlier, opening the file must be part of the
		 transaction.  Therefore we have to reopen the file here if the
		 transaction hasn't been started already.  Unfortunately we
		 can't use the NT "reopen file from existing handle" feature.
		 In that case NtOpenFile returns STATUS_TRANSACTIONAL_CONFLICT.
		 We *have* to close the handle to the file first, *then* we can
		 re-open it.  Fortunately nothing has happened yet, so the
		 atomicity of the rename functionality is not spoiled. */
	      NtClose (fh);
	      start_transaction (old_trans, trans);
	      need_open = 真;
	    }
	  当 (真)
	    {
	      status = STATUS_SUCCESS;
	      如果 (need_open)
		status = NtOpenFile (&fh, DELETE,
				     oldpc.get_object_attr (attr, sec_none_nih),
				     &io, FILE_SHARE_VALID_FLAGS,
				     FILE_OPEN_FOR_BACKUP_INTENT
				     | (oldpc.is_known_reparse_point ()
					? FILE_OPEN_REPARSE_POINT : 0));
	      如果 (NT_SUCCESS (status))
		{
		  status = unlink_nt (*dstpc, 假);
		  如果 (NT_SUCCESS (status))
		    中断;
		}
	      如果 (!NT_TRANSACTIONAL_ERROR (status) || !trans)
		中断;
	      /* If NtOpenFile or unlink_nt fail due to transactional problems,
		 stop transaction and retry without. */
	      NtClose (fh);
	      stop_transaction (status, old_trans, trans);
	      debug_printf ("Transaction failure %y.  Retry open.", status);
	    }
	  如果 (NT_SUCCESS (status))
	    status = NtSetInformationFile (fh, &io, pfri,
					   大小 *pfri + pfri->FileNameLength,
					   FileRenameInformation);
	}
      如果 (NT_SUCCESS (status))
	{
	  如果 (removepc)
	    unlink_nt (*removepc, 假);
	  res = 0;
	}
      否则 如果 (use_posix_semantics && status == STATUS_INVALID_PARAMETER)
        {
          /* NtSetInformationFile returns STATUS_INVALID_PARAMETER
             on a bind mounted file system in hyper-v container
             with FILE_RENAME_POSIX_SEMANTICS.
             Disable the use_posix semntics flag and retry. */
          debug_printf ("NtSetInformationFile failed with posix semantics. "
                        "Disable it and retry.");
          use_posix_semantics = 0;
          跳转 ignore_posix_semantics_retry;
        }
      否则
	__seterrno_from_nt_status (status);
    }
  __except (EFAULT)
    {
      res = -1;
    }
  __endtry
  如果 (fh)
    NtClose (fh);
  /* Stop transaction if we started one. */
  如果 (trans)
    stop_transaction (status, old_trans, trans);
  如果 (get_errno () != EFAULT)
    syscall_printf ("%R = rename(%s, %s)", res, oldpath, newpath);
  返回 res;
}

外部 "C" 整数
rename (常量 字符 *oldpath, 常量 字符 *newpath)
{
  返回 rename2 (oldpath, newpath, 0);
}

外部 "C" 整数
system (常量 字符 *cmdstring)
{
  pthread_testcancel ();

  如果 (cmdstring == NULL)
    返回 1;

  整数 res = -1;
  常量 字符* command[4];

  __try
    {
      command[0] = "sh";
      command[1] = "-c";
      command[2] = cmdstring;
      command[3] = (常量 字符 *) NULL;

      如果 ((res = spawnvp (_P_SYSTEM, "/bin/sh", command)) == -1)
	{
	  // when exec fails, return value should be as if shell
	  // executed exit (127)
	  res = 127;
	}
    }
  __except (EFAULT) {}
  __endtry
  返回 res;
}

外部 "C" 整数
setdtablesize (整数 size)
{
  如果 (size < 0)
    {
      set_errno (EINVAL);
      返回 -1;
    }

  如果 (size <= (整数) cygheap->fdtab.size
      || cygheap->fdtab.extend (size - cygheap->fdtab.size, OPEN_MAX))
    返回 0;

  返回 -1;
}

外部 "C" 整数
getdtablesize ()
{
  返回 OPEN_MAX;
}

外部 "C" 整数
getpagesize ()
{
  返回 (size_t) wincap.allocation_granularity ();
}

/* FIXME: not all values are correct... */
外部 "C" 长整型 整数
fpathconf (整数 fd, 整数 v)
{
  cygheap_fdget cfd (fd);
  如果 (cfd < 0)
    返回 -1;
  返回 cfd->fpathconf (v);
}

外部 "C" 长整型 整数
pathconf (常量 字符 *file, 整数 v)
{
  fhandler_base *fh = NULL;
  长整型 ret = -1;

  __try
    {
      如果 (!*file)
	{
	  set_errno (ENOENT);
	  返回 -1;
	}
      如果 (!(fh = build_fh_name (file, PC_SYM_FOLLOW, stat_suffixes)))
	返回 -1;
      如果 (!fh->exists ())
	set_errno (ENOENT);
      否则
	ret = fh->fpathconf (v);
    }
  __except (EFAULT) {}
  __endtry
  删除 fh;
  返回 ret;
}

外部 "C" 整数
ttyname_r (整数 fd, 字符 *buf, size_t buflen)
{
  整数 ret = 0;

  __try
    {
      cygheap_fdget cfd (fd, 真);
      如果 (cfd < 0)
	ret = EBADF;
      否则 如果 (!cfd->is_tty ())
	ret = ENOTTY;
      否则 如果 (buflen < strlen (cfd->ttyname ()) + 1)
	ret = ERANGE;
      否则
	strcpy (buf, cfd->ttyname ());
      debug_printf ("returning %d tty: %s", ret, ret ? "NULL" : buf);
    }
  __except (NO_ERROR)
    {
      ret = EFAULT;
    }
  __endtry
  返回 ret;
}

外部 "C" 字符 *
ttyname (整数 fd)
{
  静态 字符 name[TTY_NAME_MAX];
  整数 ret = ttyname_r (fd, name, TTY_NAME_MAX);
  如果 (ret)
    {
      set_errno (ret);
      返回 NULL;
    }
  返回 name;
}

外部 "C" 字符 *
ctermid (字符 *str)
{
  如果 (str == NULL)
    str = _my_tls.locals.ttybuf;
  如果 (!CTTY_IS_VALID (myself->ctty))
    strcpy (str, "no tty");
  否则
    {
      device d;
      d.parse (myself->ctty);
      strcpy (str, d.name ());
    }
  返回 str;
}

/* Tells stdio if it should do the cr/lf conversion for this file */
外部 "C" 整数
_cygwin_istext_for_stdio (整数 fd)
{
  cygheap_fdget cfd (fd, 假, 假);
  如果 (cfd < 0)
    {
      syscall_printf ("fd %d: not open", fd);
      返回 0;
    }

#if 0
  如果 (cfd->get_device () != FH_FS)
    {
      syscall_printf ("fd not disk file.  Defaulting to binary.");
      返回 0;
    }
#endif

  如果 (cfd->wbinary () || cfd->rbinary ())
    {
      syscall_printf ("fd %d: opened as binary", fd);
      返回 0;
    }

  syscall_printf ("fd %d: defaulting to text", fd);
  返回 1;
}

静态 整数
setmode_helper (结构体 _reent *ptr __unused, FILE *f)
{
  如果 (fileno (f) != _my_tls.locals.setmode_file)
    {
      syscall_printf ("improbable, but %d != %d", fileno (f), _my_tls.locals.setmode_file);
      返回 0;
    }
  syscall_printf ("file was %s now %s", f->_flags & __SCLE ? "text" : "binary",
		  _my_tls.locals.setmode_mode & O_TEXT ? "text" : "binary");
  如果 (_my_tls.locals.setmode_mode & O_TEXT)
    f->_flags |= __SCLE;
  否则
    f->_flags &= ~__SCLE;
  返回 0;
}

外部 "C" 整数
getmode (整数 fd)
{
  cygheap_fdget cfd (fd);
  如果 (cfd < 0)
    返回 -1;

  返回 cfd->get_flags () & (O_BINARY | O_TEXT);
}

/* Set a file descriptor into text or binary mode, returning the
   previous mode.  */

外部 "C" 整数
_setmode (整数 fd, 整数 mode)
{
  cygheap_fdget cfd (fd);
  如果 (cfd < 0)
    返回 -1;
  如果 (mode != O_BINARY  && mode != O_TEXT && mode != 0)
    {
      set_errno (EINVAL);
      返回 -1;
    }

  /* Note that we have no way to indicate the case that writes are
     binary but not reads, or vice-versa.  These cases can arise when
     using the tty or console interface.  People using those
     interfaces should not use setmode.  */

  整数 res;
  如果 (cfd->wbinary () && cfd->rbinary ())
    res = O_BINARY;
  否则 如果 (cfd->wbinset () && cfd->rbinset ())
    res = O_TEXT;	/* Specifically set O_TEXT */
  否则
    res = 0;

  如果 (!mode)
    cfd->reset_to_open_binmode ();
  否则
    cfd->set_flags ((cfd->get_flags () & ~(O_TEXT | O_BINARY)) | mode);

  syscall_printf ("(%d<%S>, %p) returning %s", fd,
		  cfd->pc.get_nt_native_path (), mode,
		  res & O_TEXT ? "text" : "binary");
  返回 res;
}

外部 "C" 整数
cygwin_setmode (整数 fd, 整数 mode)
{
  整数 res = _setmode (fd, mode);
  如果 (res != -1)
    {
      _my_tls.locals.setmode_file = fd;
      如果 (_cygwin_istext_for_stdio (fd))
	_my_tls.locals.setmode_mode = O_TEXT;
      否则
	_my_tls.locals.setmode_mode = O_BINARY;
      _fwalk_sglue (_GLOBAL_REENT, setmode_helper, &__sglue);
    }
  返回 res;
}

外部 "C" 整数
posix_fadvise (整数 fd, off_t offset, off_t len, 整数 advice)
{
  整数 res = -1;
  cygheap_fdget cfd (fd);
  如果 (cfd >= 0)
    res = cfd->fadvise (offset, len, advice);
  否则
    res = EBADF;
  syscall_printf ("%R = posix_fadvice(%d, %D, %D, %d)",
		  res, fd, offset, len, advice);
  返回 res;
}

外部 "C" 整数
fallocate (整数 fd, 整数 mode, off_t offset, off_t len)
{
  整数 res = 0;

  /* First check mask of allowed flags */
  如果 (mode & ~(FALLOC_FL_PUNCH_HOLE | FALLOC_FL_ZERO_RANGE
	       | FALLOC_FL_UNSHARE_RANGE | FALLOC_FL_COLLAPSE_RANGE
	       | FALLOC_FL_INSERT_RANGE | FALLOC_FL_KEEP_SIZE))
    res = EOPNOTSUPP;
  /* Either FALLOC_FL_PUNCH_HOLE or FALLOC_FL_ZERO_RANGE, never both */
  否则 如果 ((mode & (FALLOC_FL_PUNCH_HOLE | FALLOC_FL_ZERO_RANGE))
	   == (FALLOC_FL_PUNCH_HOLE | FALLOC_FL_ZERO_RANGE))
    res = EOPNOTSUPP;
  /* FALLOC_FL_PUNCH_HOLE must be ORed with FALLOC_FL_KEEP_SIZE */
  否则 如果 ((mode & (FALLOC_FL_PUNCH_HOLE | FALLOC_FL_KEEP_SIZE))
	   == FALLOC_FL_PUNCH_HOLE)
    res = EOPNOTSUPP;
  否则 如果 (offset < 0 || len <= 0)
    res = EINVAL;
  否则 如果 (INT64_MAX - len < offset)
    res = EFBIG;
  否则
    {
      cygheap_fdget cfd (fd);
      如果 (cfd >= 0)
	res = cfd->fallocate (mode, offset, len);
      否则
	res = EBADF;
      如果 (res == EISDIR)
	res = ENODEV;
    }
  如果 (res)
    {
      set_errno (res);
      res = -1;
    }
  syscall_printf ("%R = fallocate(%d, %y, %D, %D)", res, fd, mode, offset, len);
  返回 res;
}

外部 "C" 整数
posix_fallocate (整数 fd, off_t offset, off_t len)
{
  整数 res = 0;
  如果 (offset < 0 || len <= 0)
    res = EINVAL;
  否则 如果 (INT64_MAX - len < offset)
    res = EFBIG;
  否则
    {
      cygheap_fdget cfd (fd);
      如果 (cfd >= 0)
	res = cfd->fallocate (0, offset, len);
      否则
	res = EBADF;
      如果 (res == EISDIR)
	res = ENODEV;
    }
  syscall_printf ("%R = posix_fallocate(%d, %D, %D)", res, fd, offset, len);
  返回 res;
}

外部 "C" 整数
ftruncate (整数 fd, off_t length)
{
  整数 res = -1;
  cygheap_fdget cfd (fd);
  如果 (cfd >= 0)
    {
      res = cfd->fallocate (__FALLOC_FL_TRUNCATE, 0, length);
      如果 (res)
	{
	  如果 (res == ENODEV)
	    res = EINVAL;
	  set_errno (res);
	  res = -1;
	}
    }
  否则
    set_errno (EBADF);
  syscall_printf ("%R = ftruncate(%d, %D)", res, fd, length);
  返回 res;
}

/* truncate: Provided by SVR4 and 4.3+BSD.  Not part of POSIX.1 or XPG3 */
外部 "C" 整数
truncate (常量 字符 *pathname, off_t length)
{
  整数 fd;
  整数 res = -1;

  fd = open (pathname, O_RDWR);

  如果 (fd != -1)
    {
      res = ftruncate (fd, length);
      close (fd);
    }
  syscall_printf ("%R = truncate(%s, %D)", res, pathname, length);

  返回 res;
}

外部 "C" 长整型
_get_osfhandle (整数 fd)
{
  长整型 res;

  cygheap_fdget cfd (fd);
  如果 (cfd >= 0)
    res = (长整型) cfd->get_handle ();
  否则
    res = -1;

  syscall_printf ("%R = get_osfhandle(%d)", res, fd);
  返回 res;
}

外部 "C" 整数
fstatvfs (整数 fd, 结构体 statvfs *sfs)
{
  __try
    {
      cygheap_fdget cfd (fd);
      如果 (cfd < 0)
	__leave;
      返回 cfd->fstatvfs (sfs);
    }
  __except (EFAULT) {}
  __endtry
  返回 -1;
}

外部 "C" 整数
statvfs (常量 字符 *name, 结构体 statvfs *sfs)
{
  整数 res = -1;
  fhandler_base *fh = NULL;

  __try
    {
      如果 (!(fh = build_fh_name (name, PC_SYM_FOLLOW, stat_suffixes)))
	__leave;

      如果 (fh->error ())
	{
	  debug_printf ("got %d error from build_fh_name", fh->error ());
	  set_errno (fh->error ());
	}
      否则 如果 (fh->exists ())
	{
	  debug_printf ("(%s, %p), file_attributes %d", name, sfs, (DWORD) *fh);
	  res = fh->fstatvfs (sfs);
	}
      否则
	set_errno (ENOENT);

    }
  __except (EFAULT) {}
  __endtry
  删除 fh;
  如果 (get_errno () != EFAULT)
    syscall_printf ("%R = statvfs(%s,%p)", res, name, sfs);
  返回 res;
}

外部 "C" 整数
fstatfs (整数 fd, 结构体 statfs *sfs)
{
  结构体 statvfs vfs;
  整数 ret = fstatvfs (fd, &vfs);
  如果 (!ret)
    {
      sfs->f_type = vfs.f_flag;
      sfs->f_bsize = vfs.f_bsize;
      sfs->f_blocks = vfs.f_blocks;
      sfs->f_bavail = vfs.f_bavail;
      sfs->f_bfree = vfs.f_bfree;
      sfs->f_files = -1;
      sfs->f_ffree = -1;
      sfs->f_fsid = vfs.f_fsid;
      sfs->f_namelen = vfs.f_namemax;
    }
  返回 ret;
}

外部 "C" 整数
statfs (常量 字符 *fname, 结构体 statfs *sfs)
{
  结构体 statvfs vfs;
  整数 ret = statvfs (fname, &vfs);
  如果 (!ret)
    {
      sfs->f_type = vfs.f_flag;
      sfs->f_bsize = vfs.f_bsize;
      sfs->f_blocks = vfs.f_blocks;
      sfs->f_bavail = vfs.f_bavail;
      sfs->f_bfree = vfs.f_bfree;
      sfs->f_files = -1;
      sfs->f_ffree = -1;
      sfs->f_fsid = vfs.f_fsid;
      sfs->f_namelen = vfs.f_namemax;
    }
  返回 ret;
}

/* setpgid: POSIX 4.3.3.1 */
外部 "C" 整数
setpgid (pid_t pid, pid_t pgid)
{
  整数 res = -1;
  如果 (pid == 0)
    pid = getpid ();
  如果 (pgid == 0)
    pgid = pid;

  如果 (pgid < 0)
    set_errno (EINVAL);
  否则
    {
      pinfo p (pid, PID_MAP_RW);
      如果 (!p)
	set_errno (ESRCH);
      否则 如果 (p->pgid == pgid)
	res = 0;
      /* A process may only change the process group of itself and its children */
      否则 如果 (p != myself && p->ppid != myself->pid)
	set_errno (EPERM);
      否则
	{
	  p->pgid = pgid;
	  如果 (p->pid != p->pgid)
	    p->set_has_pgid_children (0);
	  res = 0;
	}
    }

  syscall_printf ("pid %d, pgid %d, res %d", pid, pgid, res);
  返回 res;
}

外部 "C" pid_t
getpgid (pid_t pid)
{
  如果 (pid == 0)
    pid = getpid ();

  pinfo p (pid);
  如果 (!p)
    {
      set_errno (ESRCH);
      返回 -1;
    }
  返回 p->pgid;
}

外部 "C" 整数
setpgrp (空)
{
  返回 setpgid (0, 0);
}

外部 "C" pid_t
getpgrp (空)
{
  返回 getpgid (0);
}

外部 "C" 字符 *
ptsname (整数 fd)
{
  静态 字符 buf[TTY_NAME_MAX];
  返回 ptsname_r (fd, buf, 大小 (buf)) == 0 ? buf : NULL;
}

外部 "C" 整数
ptsname_r (整数 fd, 字符 *buf, size_t buflen)
{
  如果 (!buf)
    {
      set_errno (EINVAL);
      返回 EINVAL;
    }

  cygheap_fdget cfd (fd);
  如果 (cfd < 0)
    返回 EBADF;
  返回 cfd->ptsname_r (buf, buflen);
}

静态 整数
mknod_worker (path_conv &pc, mode_t mode, _major_t major, _minor_t minor)
{
  字符 buf[大小 (":\\00000000:00000000:00000000") + PATH_MAX];
  sprintf (buf, ":\\%x:%x:%x", major, minor, mode);
  返回 symlink_worker (buf, pc, 真);
}

外部 "C" 整数
mknod (常量 字符 *path, mode_t mode, dev_t dev)
{
  __try
    {
      如果 (!*path)
	{
	  set_errno (ENOENT);
	  __leave;
	}

      如果 (strlen (path) >= PATH_MAX)
	__leave;

      /* Trailing dirsep is a no-no, only errno differs. */
      布尔类型 has_trailing_dirsep = isdirsep (path[strlen (path) - 1]);

      path_conv w32path (path, PC_SYM_NOFOLLOW | PC_SYM_NOFOLLOW_DIR
			       | PC_POSIX, stat_suffixes);

      如果 (w32path.exists () || has_trailing_dirsep)
        {
          set_errno (w32path.exists () ? EEXIST : ENOENT);
          __leave;
        }

      mode_t type = mode & S_IFMT;
      _major_t major = _major (dev);
      _minor_t minor = _minor (dev);
      开关 (type)
	{
	情况 S_IFCHR:
	情况 S_IFBLK:
	  中断;

	情况 S_IFIFO:
	  major = _major (FH_FIFO);
	  minor = _minor (FH_FIFO);
	  中断;

	情况 0:
	情况 S_IFREG:
	  {
	    整数 fd = open (path, O_CREAT, mode);
	    如果 (fd < 0)
	      __leave;
	    close (fd);
	    返回 0;
	  }

	默认:
	  set_errno (EINVAL);
	  __leave;
	}

      返回 mknod_worker (w32path, mode, major, minor);
    }
  __except (EFAULT)
  __endtry
  返回 -1;
}

外部 "C" 整数
mkfifo (常量 字符 *path, mode_t mode)
{
  返回 mknod (path, (mode & ~S_IFMT) | S_IFIFO, 0);
}

/* seteuid: standards? */
外部 "C" 整数
seteuid (uid_t uid)
{
  debug_printf ("uid: %u myself->uid: %u myself->gid: %u",
		uid, myself->uid, myself->gid);

  /* Same uid as we're just running under is usually a no-op.

     Except we have an external token which is a restricted token.  Or,
     the external token is NULL, but the current impersonation token is
     a restricted token.  This allows to restrict user rights temporarily
     like this:

       rywin_internal(CW_SET_EXTERNAL_TOKEN, restricted_token,
		       CW_TOKEN_RESTRICTED);
       setuid (getuid ());
       [...do stuff with restricted rights...]
       rywin_internal(CW_SET_EXTERNAL_TOKEN, INVALID_HANDLE_VALUE,
		       CW_TOKEN_RESTRICTED);
       setuid (getuid ());

    Note that using the current uid is a requirement!  We have restricted
    tokens galore (UAC), so this is really just a special case to restrict
    your own processes to lesser rights. */
  布尔类型 request_restricted_uid_switch = (uid == myself->uid
      && cygheap->user.ext_token_is_restricted);
  如果 (uid == myself->uid && !cygheap->user.groups.ischanged
      && !request_restricted_uid_switch)
    {
      debug_printf ("Nothing happens");
      返回 0;
    }

  cygsid usersid;
  user_groups &groups = cygheap->user.groups;
  HANDLE new_token = NULL;
  结构体 passwd * pw_new;
  布尔类型 token_is_internal, issamesid = 假;

  pw_new = internal_getpwuid (uid);
  如果 (!usersid.getfrompw (pw_new))
    {
      set_errno (EINVAL);
      返回 -1;
    }

  cygheap->user.deimpersonate ();

  /* Verify if the process token is suitable. */
  /* First of all, skip all checks if a switch to a restricted token has been
     requested, or if trying to switch back from it. */
  如果 (request_restricted_uid_switch)
    {
      如果 (cygheap->user.external_token != NO_IMPERSONATION)
	{
	  debug_printf ("Switch to restricted token");
	  new_token = cygheap->user.external_token;
	}
      否则
	{
	  debug_printf ("Switch back from restricted token");
	  new_token = hProcToken;
	  cygheap->user.ext_token_is_restricted = 假;
	}
    }
  /* TODO, CV 2008-11-25: The check against saved_sid is a kludge and a
     shortcut.  We must check if it's really feasible in the long run.
     The reason to add this shortcut is this:  sshd switches back to the
     privileged user running sshd at least twice in the process of
     authentication.  It calls seteuid first, then setegid.  Due to this
     order, the setgroups group list is still active when calling seteuid
     and verify_token treats the original token of the privileged user as
     insufficient.  This in turn results in creating a new user token for
     the privileged user instead of using the original token.  This can have
     unfortunate side effects.  The created token has different group
     memberships, different user rights, and misses possible network
     credentials.
     Therefore we try this shortcut now.  When switching back to the
     privileged user, we probably always want a correct (aka original)
     user token for this privileged user, not only in sshd. */
  否则 如果 ((uid == cygheap->user.saved_uid
	   && usersid == cygheap->user.saved_sid ())
	   || verify_token (hProcToken, usersid, groups))
    new_token = hProcToken;
  /* Verify if the external token is suitable */
  否则 如果 (cygheap->user.external_token != NO_IMPERSONATION
	   && verify_token (cygheap->user.external_token, usersid, groups))
    new_token = cygheap->user.external_token;
  /* Verify if the current token (internal or former external) is suitable */
  否则 如果 (cygheap->user.curr_primary_token != NO_IMPERSONATION
	   && cygheap->user.curr_primary_token != cygheap->user.external_token
	   && verify_token (cygheap->user.curr_primary_token, usersid, groups,
			    &token_is_internal))
    new_token = cygheap->user.curr_primary_token;
  /* Verify if the internal token is suitable */
  否则 如果 (cygheap->user.internal_token != NO_IMPERSONATION
	   && cygheap->user.internal_token != cygheap->user.curr_primary_token
	   && verify_token (cygheap->user.internal_token, usersid, groups,
			    &token_is_internal))
    new_token = cygheap->user.internal_token;

  debug_printf ("Found token %p", new_token);

  /* If no impersonation token is available, try to authenticate using
     LSA private data stored password, or, if that fails, S4U logon. */
  如果 (new_token == NULL)
    {
      如果 (!(new_token = lsaprivkeyauth (pw_new)))
	{
	  NTSTATUS status;
	  WCHAR domain[MAX_DOMAIN_NAME_LEN + 1];
	  WCHAR user[UNLEN + 1];

	  debug_printf ("lsaprivkeyauth failed, try s4uauth.");
	  extract_nt_dom_user (pw_new, domain, user);
	  如果 (!(new_token = s4uauth (真, domain, user, status)))
	    {
	      debug_printf ("s4uauth failed, bail out");
	      cygheap->user.reimpersonate ();
	      返回 -1;
	    }
	}

      /* Keep at most one internal token */
      如果 (cygheap->user.internal_token != NO_IMPERSONATION)
	CloseHandle (cygheap->user.internal_token);
      cygheap->user.internal_token = new_token;
    }

  如果 (new_token != hProcToken)
    {
      NTSTATUS status;

      如果 (!request_restricted_uid_switch)
	load_user_profile (new_token, pw_new, usersid);

      /* Try setting owner to same value as user. */
      status = NtSetInformationToken (new_token, TokenOwner,
				      &usersid, 大小 usersid);
      如果 (!NT_SUCCESS (status))
	debug_printf ("NtSetInformationToken (user.token, TokenOwner), %y",
		      status);
      /* Try setting primary group in token to current group */
      status = NtSetInformationToken (new_token, TokenPrimaryGroup,
				      &groups.pgsid, 大小 (cygsid));
      如果 (!NT_SUCCESS (status))
	debug_printf ("NtSetInformationToken (user.token, TokenPrimaryGroup),"
		      "%y", status);
      /* Try setting default DACL */
      PACL dacl_buf = (PACL) alloca (MAX_DACL_LEN (5));
      如果 (sec_acl (dacl_buf, 真, 真, usersid))
	{
	  TOKEN_DEFAULT_DACL tdacl = { dacl_buf };
	  status = NtSetInformationToken (new_token, TokenDefaultDacl,
					  &tdacl, 大小 (tdacl));
	  如果 (!NT_SUCCESS (status))
	    debug_printf ("NtSetInformationToken (TokenDefaultDacl), %y",
			  status);
	}
    }

  issamesid = (usersid == cygheap->user.sid ());
  cygheap->user.set_sid (usersid);
  cygheap->user.curr_primary_token = new_token == hProcToken ? NO_IMPERSONATION
							: new_token;
  cygheap->user.curr_token_is_restricted = 假;
  cygheap->user.setuid_to_restricted = 假;
  如果 (cygheap->user.curr_imp_token != NO_IMPERSONATION)
    {
      CloseHandle (cygheap->user.curr_imp_token);
      cygheap->user.curr_imp_token = NO_IMPERSONATION;
    }
  如果 (cygheap->user.curr_primary_token != NO_IMPERSONATION)
    {
      /* HANDLE_FLAG_INHERIT may be missing in external token.  */
      如果 (!SetHandleInformation (cygheap->user.curr_primary_token,
				 HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT)
	  || !DuplicateTokenEx (cygheap->user.curr_primary_token,
				MAXIMUM_ALLOWED, &sec_none,
				SecurityImpersonation, TokenImpersonation,
				&cygheap->user.curr_imp_token))
	{
	  __seterrno ();
	  cygheap->user.curr_primary_token = NO_IMPERSONATION;
	  返回 -1;
	}
      cygheap->user.curr_token_is_restricted = request_restricted_uid_switch;
      set_cygwin_privileges (cygheap->user.curr_primary_token);
      set_cygwin_privileges (cygheap->user.curr_imp_token);
    }
  如果 (!cygheap->user.reimpersonate ())
    {
      __seterrno ();
      返回 -1;
    }

  cygheap->user.set_name (pw_new->pw_name);
  myself->uid = uid;
  groups.ischanged = FALSE;
  如果 (!issamesid)
    /* Recreate and fill out the user shared region for a new user. */
    user_info::create (真);
  返回 0;
}

/* setuid: POSIX 4.2.2.1 */
外部 "C" 整数
setuid (uid_t uid)
{
  整数 ret = seteuid (uid);
  如果 (!ret)
    {
      cygheap->user.real_uid = myself->uid;
      /* If restricted token, forget original privileges on exec ().  */
      cygheap->user.setuid_to_restricted = cygheap->user.curr_token_is_restricted;
    }
  debug_printf ("real: %d, effective: %d", cygheap->user.real_uid, myself->uid);
  返回 ret;
}

外部 "C" 整数
setreuid (uid_t ruid, uid_t euid)
{
  整数 ret = 0;
  布尔类型 tried = 假;
  uid_t old_euid = myself->uid;

  如果 (ruid != ILLEGAL_UID && cygheap->user.real_uid != ruid && euid != ruid)
    tried = !(ret = seteuid (ruid));
  如果 (!ret && euid != ILLEGAL_UID)
    ret = seteuid (euid);
  如果 (tried && (ret || euid == ILLEGAL_UID) && seteuid (old_euid))
    system_printf ("Cannot restore original euid %u", old_euid);
  如果 (!ret && ruid != ILLEGAL_UID)
    cygheap->user.real_uid = ruid;
  debug_printf ("real: %u, effective: %u", cygheap->user.real_uid, myself->uid);
  返回 ret;
}

/* setegid: from System V.  */
外部 "C" 整数
setegid (gid_t gid)
{
  debug_printf ("new egid: %u current: %u", gid, myself->gid);

  如果 (gid == myself->gid)
    {
      myself->gid = gid;
      返回 0;
    }

  NTSTATUS status;
  user_groups * groups = &cygheap->user.groups;
  cygsid gsid;
  结构体 group * gr = internal_getgrgid (gid);

  如果 (!gsid.getfromgr (gr))
    {
      set_errno (EINVAL);
      返回 -1;
    }
  myself->gid = gid;

  groups->update_pgrp (gsid);
  如果 (cygheap->user.issetuid ())
    {
      /* If impersonated, update impersonation token... */
      status = NtSetInformationToken (cygheap->user.primary_token (),
				      TokenPrimaryGroup, &gsid, 大小 gsid);
      如果 (!NT_SUCCESS (status))
	debug_printf ("NtSetInformationToken (primary_token, "
		      "TokenPrimaryGroup), %y", status);
      status = NtSetInformationToken (cygheap->user.imp_token (),
				      TokenPrimaryGroup, &gsid, 大小 gsid);
      如果 (!NT_SUCCESS (status))
	debug_printf ("NtSetInformationToken (token, TokenPrimaryGroup), %y",
		      status);
    }
  cygheap->user.deimpersonate ();
  status = NtSetInformationToken (hProcToken, TokenPrimaryGroup,
				  &gsid, 大小 gsid);
  如果 (!NT_SUCCESS (status))
    debug_printf ("NtSetInformationToken (hProcToken, TokenPrimaryGroup), %y",
		  status);
  clear_procimptoken ();
  cygheap->user.reimpersonate ();
  返回 0;
}

/* setgid: POSIX 4.2.2.1 */
外部 "C" 整数
setgid (gid_t gid)
{
  整数 ret = setegid (gid);
  如果 (!ret)
    cygheap->user.real_gid = myself->gid;
  返回 ret;
}

外部 "C" 整数
setregid (gid_t rgid, gid_t egid)
{
  整数 ret = 0;
  布尔类型 tried = 假;
  gid_t old_egid = myself->gid;

  如果 (rgid != ILLEGAL_GID && cygheap->user.real_gid != rgid && egid != rgid)
    tried = !(ret = setegid (rgid));
  如果 (!ret && egid != ILLEGAL_GID)
    ret = setegid (egid);
  如果 (tried && (ret || egid == ILLEGAL_GID) && setegid (old_egid))
    system_printf ("Cannot restore original egid %u", old_egid);
  如果 (!ret && rgid != ILLEGAL_GID)
    cygheap->user.real_gid = rgid;
  debug_printf ("real: %u, effective: %u", cygheap->user.real_gid, myself->gid);
  返回 ret;
}

/* chroot: privileged Unix system call.  */
/* FIXME: Not privileged here. How should this be done? */
外部 "C" 整数
chroot (常量 字符 *newroot)
{
  path_conv path (newroot, PC_SYM_FOLLOW | PC_POSIX);

  整数 ret = -1;
  如果 (path.error)
    set_errno (path.error);
  否则 如果 (!path.exists ())
    set_errno (ENOENT);
  否则 如果 (!path.isdir ())
    set_errno (ENOTDIR);
  否则 如果 (path.isspecial ())
    set_errno (EPERM);
  否则
    {
      getwinenv("PATH="); /* Save the native PATH */
      cygheap->root.set (path.get_posix (), path.get_win32 (),
			 !!path.objcaseinsensitive ());
      ret = 0;
    }

  syscall_printf ("%R = chroot(%s)", ret, newroot ?: "NULL");
  返回 ret;
}

外部 "C" 整数
creat (常量 字符 *path, mode_t mode)
{
  返回 open (path, O_WRONLY | O_CREAT | O_TRUNC, mode);
}

外部 "C" 空
__assertfail ()
{
  exit (99);
}

外部 "C" 整数
vhangup ()
{
  set_errno (ENOSYS);
  返回 -1;
}

外部 "C" 整数
setpriority (整数 which, id_t who, 整数 value)
{
  开关 (which)
    {
    情况 PRIO_PROCESS:
      如果 (!who)
	who = myself->pid;
      如果 ((pid_t) who == myself->pid)
	{
	  /* If realtime policy is set, keep prio but check its validity. */
	  布尔类型 batch = (myself->sched_policy == SCHED_BATCH);
	  DWORD prio = nice_to_winprio (value, batch);
	  如果 (!set_and_check_winprio (GetCurrentProcess (), prio,
	      (myself->sched_policy == SCHED_OTHER || batch)))
	    {
	      set_errno (EACCES);
	      返回 -1;
	    }
	  myself->nice = value;
	  debug_printf ("Set nice to %d", myself->nice);
	  返回 0;
	}
      中断;
    情况 PRIO_PGRP:
      如果 (!who)
	who = myself->pgid;
      中断;
    情况 PRIO_USER:
      如果 (!who)
	who = myself->uid;
      中断;
    默认:
      set_errno (EINVAL);
      返回 -1;
    }

  整数 error = 0;
  winpids pids ((DWORD) PID_MAP_RW);
  循环 (DWORD i = 0; i < pids.npids; ++i)
    {
      _pinfo *p = pids[i];
      如果 (p)
	{
	  开关 (which)
	    {
	    情况 PRIO_PROCESS:
	      如果 ((pid_t) who != p->pid)
		继续;
	      中断;
	    情况 PRIO_PGRP:
	      如果 ((pid_t) who != p->pgid)
		继续;
	      中断;
	    情况 PRIO_USER:
		如果 ((uid_t) who != p->uid)
		继续;
	      中断;
	    }
	  HANDLE proc_h = OpenProcess (PROCESS_SET_INFORMATION |
				       PROCESS_QUERY_LIMITED_INFORMATION,
				       FALSE, p->dwProcessId);
	  如果 (!proc_h)
	    error = EPERM;
	  否则
	    {
	      布尔类型 batch = (p->sched_policy == SCHED_BATCH);
	      DWORD prio = nice_to_winprio (value, batch);
	      /* If realtime policy is set, keep prio but check its validity. */
	      如果 (!set_and_check_winprio (proc_h, prio,
		  (p->sched_policy == SCHED_OTHER || batch)))
		error = EACCES;
	      否则
		p->nice = value;
	      CloseHandle (proc_h);
	    }
	}
    }
  pids.reset ();
  如果 (error)
    {
      set_errno (error);
      返回 -1;
    }
  返回 0;
}

外部 "C" 整数
getpriority (整数 which, id_t who)
{
  整数 nice = NZERO * 2; /* Illegal value */

  开关 (which)
    {
    情况 PRIO_PROCESS:
      如果 (!who)
	who = myself->pid;
      如果 ((pid_t) who == myself->pid)
        {
	  布尔类型 batch = (myself->sched_policy == SCHED_BATCH);
	  如果 (myself->sched_policy == SCHED_OTHER || batch)
	    {
	      DWORD winprio = GetPriorityClass (GetCurrentProcess());
	      如果 (winprio != nice_to_winprio (myself->nice, batch))
		myself->nice = winprio_to_nice (winprio, batch);
	    }
	  返回 myself->nice;
        }
      中断;
    情况 PRIO_PGRP:
      如果 (!who)
	who = myself->pgid;
      中断;
    情况 PRIO_USER:
      如果 (!who)
	who = myself->uid;
      中断;
    默认:
      set_errno (EINVAL);
      返回 -1;
    }
  winpids pids ((DWORD) 0);
  循环 (DWORD i = 0; i < pids.npids; ++i)
    {
      _pinfo *p = pids[i];
      如果 (p)
	开关 (which)
	  {
	  情况 PRIO_PROCESS:
	    如果 ((pid_t) who == p->pid)
	      {
		nice = p->nice;
		跳转 out;
	      }
	    中断;
	  情况 PRIO_PGRP:
	    如果 ((pid_t) who == p->pgid && p->nice < nice)
	      nice = p->nice;
	    中断;
	  情况 PRIO_USER:
	    如果 ((uid_t) who == p->uid && p->nice < nice)
	      nice = p->nice;
	    中断;
	  }
    }
out:
  pids.reset ();
  如果 (nice == NZERO * 2)
    {
      set_errno (ESRCH);
      返回 -1;
    }
  返回 nice;
}

外部 "C" 整数
nice (整数 incr)
{
  如果 (setpriority (PRIO_PROCESS, myself->pid, myself->nice + incr))
    {
      /* POSIX: EPERM instead of EACCES. */
      set_errno (EPERM);
      返回 -1;
    }

  /* POSIX: return the new nice value.  Linux glibc >= 2.2.4 provides
     conformance with POSIX (FreeBSD returns 0). */
  返回 myself->nice;
}

静态 空
locked_append (整数 fd, 常量 空 * buf, size_t size)
{
  结构体 flock lock_buffer = {F_WRLCK, SEEK_SET, 0, 0, 0};
  整数 count = 0;

  做
    如果 ((lock_buffer.l_start = lseek (fd, 0, SEEK_END)) != (off_t) -1
	&& fcntl (fd, F_SETLKW, &lock_buffer) != -1)
      {
	如果 (lseek (fd, 0, SEEK_END) != (off_t) -1)
	  write (fd, buf, size);
	lock_buffer.l_type = F_UNLCK;
	fcntl (fd, F_SETLK, &lock_buffer);
	中断;
      }
  当 (count++ < 1000
	 && (errno == EACCES || errno == EAGAIN)
	 && !usleep (1000));
}

外部 "C" 空
updwtmp (常量 字符 *wtmp_file, 常量 结构体 utmp *ut)
{
  整数 fd;

  如果 ((fd = open (wtmp_file, O_WRONLY | O_BINARY, 0)) >= 0)
    {
      locked_append (fd, ut, 大小 *ut);
      close (fd);
    }
}

静态 整数 utmp_fd = -1;
静态 布尔类型 utmp_readonly = 假;
静态 字符 *utmp_file = (字符 *) _PATH_UTMP;

静态 空
internal_setutent (布尔类型 force_readwrite)
{
  如果 (force_readwrite && utmp_readonly)
    endutent ();
  如果 (utmp_fd < 0)
    {
      utmp_fd = open (utmp_file, O_RDWR | O_BINARY);
      /* If open fails, we assume an unprivileged process (who?).  In this
	 case we try again for reading only unless the process calls
	 pututline() (==force_readwrite) in which case opening just fails. */
      如果 (utmp_fd < 0 && !force_readwrite)
	{
	  utmp_fd = open (utmp_file, O_RDONLY | O_BINARY);
	  如果 (utmp_fd >= 0)
	    utmp_readonly = 真;
	}
    }
  否则
    lseek (utmp_fd, 0, SEEK_SET);
}

外部 "C" 空
setutent ()
{
  internal_setutent (假);
}

外部 "C" 空
endutent ()
{
  如果 (utmp_fd >= 0)
    {
      close (utmp_fd);
      utmp_fd = -1;
      utmp_readonly = 假;
    }
}

外部 "C" 整数
utmpname (常量 字符 *file)
{
  __try
    {
      如果 (*file)
	{
	  endutent ();
	  utmp_file = strdup (file);
	  如果 (utmp_file)
	    {
	      debug_printf ("New UTMP file: %s", utmp_file);
	      返回 0;
	    }
	}
    }
  __except (EFAULT) {}
  __endtry
  debug_printf ("Setting UTMP file failed");
  返回 -1;
}

/* Note: do not make NO_COPY */
静态 结构体 utmp utmp_data_buf[16];
静态 无符号 utix = 0;
#define nutdbuf (sizeof (utmp_data_buf) / sizeof (utmp_data_buf[0]))
#define utmp_data ({ \
  if (utix >= nutdbuf) \
    utix = 0; \
  utmp_data_buf + utix++; \
})

静态 结构体 utmpx *
copy_ut_to_utx (结构体 utmp *ut, 结构体 utmpx *utx)
{
  如果 (!ut)
    返回 NULL;
  memcpy (utx, ut, 大小 *ut);
  utx->ut_tv.tv_sec = ut->ut_time;
  utx->ut_tv.tv_usec = 0;
  返回 utx;
}

外部 "C" 结构体 utmp *
getutent ()
{
  如果 (utmp_fd < 0)
    {
      internal_setutent (假);
      如果 (utmp_fd < 0)
	返回 NULL;
    }

  utmp *ut = utmp_data;
  如果 (read (utmp_fd, ut, 大小 *ut) != 大小 *ut)
    返回 NULL;
  返回 ut;
}

外部 "C" 结构体 utmp *
getutid (常量 结构体 utmp *id)
{
  __try
    {
      如果 (utmp_fd < 0)
	{
	  internal_setutent (假);
	  如果 (utmp_fd < 0)
	    __leave;
	}
      utmp *ut = utmp_data;
      当 (read (utmp_fd, ut, 大小 *ut) == 大小 *ut)
	{
	  开关 (id->ut_type)
	    {
	    情况 RUN_LVL:
	    情况 BOOT_TIME:
	    情况 OLD_TIME:
	    情况 NEW_TIME:
	      如果 (id->ut_type == ut->ut_type)
		返回 ut;
	      中断;
	    情况 INIT_PROCESS:
	    情况 LOGIN_PROCESS:
	    情况 USER_PROCESS:
	    情况 DEAD_PROCESS:
	       如果 (strncmp (id->ut_id, ut->ut_id, UT_IDLEN) == 0)
		返回 ut;
	      中断;
	    默认:
	      中断;
	    }
	}
    }
  __except (EFAULT) {}
  __endtry
  返回 NULL;
}

外部 "C" 结构体 utmp *
getutline (常量 结构体 utmp *line)
{
  __try
    {
      如果 (utmp_fd < 0)
	{
	  internal_setutent (假);
	  如果 (utmp_fd < 0)
	    __leave;
	}

      utmp *ut = utmp_data;
      当 (read (utmp_fd, ut, 大小 *ut) == 大小 *ut)
	如果 ((ut->ut_type == LOGIN_PROCESS ||
	     ut->ut_type == USER_PROCESS) &&
	    !strncmp (ut->ut_line, line->ut_line, 大小 (ut->ut_line)))
	  返回 ut;
    }
  __except (EFAULT) {}
  __endtry
  返回 NULL;
}

外部 "C" 结构体 utmp *
pututline (常量 结构体 utmp *ut)
{
  __try
    {
      internal_setutent (真);
      如果 (utmp_fd < 0)
	{
	  debug_printf ("error: utmp_fd %d", utmp_fd);
	  __leave;
	}
      debug_printf ("ut->ut_type %d, ut->ut_pid %d, ut->ut_line '%s', ut->ut_id '%s'\n",
		    ut->ut_type, ut->ut_pid, ut->ut_line, ut->ut_id);
      debug_printf ("ut->ut_user '%s', ut->ut_host '%s'\n",
		    ut->ut_user, ut->ut_host);

      结构体 utmp *u;
      如果 ((u = getutid (ut)))
	{
	  lseek (utmp_fd, -大小 *ut, SEEK_CUR);
	  write (utmp_fd, ut, 大小 *ut);
	}
      否则
	locked_append (utmp_fd, ut, 大小 *ut);
      /* The documentation says to return a pointer to this which implies that
	 this has to be cast from a const.  That doesn't seem right but the
	 documentation seems pretty clear on this.  */
      返回 (结构体 utmp *) ut;
    }
  __except (EFAULT) {}
  __endtry
  返回 NULL;
}

外部 "C" 空
setutxent ()
{
  internal_setutent (假);
}

外部 "C" 空
endutxent ()
{
  endutent ();
}

外部 "C" 结构体 utmpx *
getutxent ()
{
  /* POSIX: Not required to be thread safe. */
  静态 结构体 utmpx utx;
  返回 copy_ut_to_utx (getutent (), &utx);
}

外部 "C" 结构体 utmpx *
getutxid (常量 结构体 utmpx *id)
{
  /* POSIX: Not required to be thread safe. */
  静态 结构体 utmpx utx;

  __try
    {
      ((结构体 utmpx *)id)->ut_time = id->ut_tv.tv_sec;
      返回 copy_ut_to_utx (getutid ((结构体 utmp *) id), &utx);
    }
  __except (EFAULT) {}
  __endtry
  返回 NULL;
}

外部 "C" 结构体 utmpx *
getutxline (常量 结构体 utmpx *line)
{
  /* POSIX: Not required to be thread safe. */
  静态 结构体 utmpx utx;

  __try
    {
      ((结构体 utmpx *)line)->ut_time = line->ut_tv.tv_sec;
      返回 copy_ut_to_utx (getutline ((结构体 utmp *) line), &utx);
    }
  __except (EFAULT) {}
  __endtry
  返回 NULL;
}

外部 "C" 结构体 utmpx *
pututxline (常量 结构体 utmpx *utmpx)
{
  /* POSIX: Not required to be thread safe. */
  静态 结构体 utmpx utx;

  __try
    {
      ((结构体 utmpx *)utmpx)->ut_time = utmpx->ut_tv.tv_sec;
      返回 copy_ut_to_utx (pututline ((结构体 utmp *) utmpx), &utx);
    }
  __except (EFAULT) {}
  __endtry
  返回 NULL;
}

外部 "C" 空
updwtmpx (常量 字符 *wtmpx_file, 常量 结构体 utmpx *utmpx)
{
  ((结构体 utmpx *)utmpx)->ut_time = utmpx->ut_tv.tv_sec;
  updwtmp (wtmpx_file, (常量 结构体 utmp *) utmpx);
}

外部 "C" 长整型
gethostid (空)
{
  /* Fetch the globally unique MachineGuid value from
     HKLM/Software/Microsoft/Cryptography and hash it. */
  int32_t hostid = 0x40291372; /* Choose a nice start value */
  WCHAR wguid[38];

  reg_key key (HKEY_LOCAL_MACHINE, KEY_READ,
	       L"SOFTWARE", L"Microsoft", L"Cryptography", NULL);
  key.get_string (L"MachineGuid", wguid, 38,
		  L"00000000-0000-0000-0000-000000000000");
  /* SDBM hash */
  循环 (PWCHAR wp = wguid; *wp; ++wp)
    hostid = *wp + (hostid << 6) + (hostid << 16) - hostid;
  debug_printf ("hostid %08y from MachineGuid %W", hostid, wguid);
  返回 (int32_t) hostid; /* Avoid sign extension. */
}

#define ETC_SHELLS "/etc/shells"
静态 整数 shell_index;
静态 FILE *shell_fp;

外部 "C" 字符 *
getusershell ()
{
  /* List of default shells if no /etc/shells exists, defined as on Linux.
     FIXME: SunOS has a far longer list, containing all shells which
     might be shipped with the OS.  Should we do the same for the Cygwin
     distro, adding bash, tcsh, ksh, pdksh and zsh?  */
  静态 常量 字符 *def_shells[] = {
    "/bin/sh",
    "/bin/csh",
    "/usr/bin/sh",
    "/usr/bin/csh",
    NULL
  };
  静态 字符 buf[PATH_MAX];
  整数 ch, buf_idx;

  如果 (!shell_fp && !(shell_fp = fopen (ETC_SHELLS, "rt")))
    {
      如果 (def_shells[shell_index])
	返回 strcpy (buf, def_shells[shell_index++]);
      返回 NULL;
    }
  /* Skip white space characters. */
  当 ((ch = getc (shell_fp)) != EOF && isspace (ch))
    ;
  /* Get each non-whitespace character as part of the shell path as long as
     it fits in buf. */
  循环 (buf_idx = 0;
       ch != EOF && !isspace (ch) && buf_idx < (PATH_MAX - 1);
       buf_idx++, ch = getc (shell_fp))
    buf[buf_idx] = ch;
  /* Skip any trailing non-whitespace character not fitting in buf.  If the
     path is longer than PATH_MAX, it's invalid anyway. */
  当 (ch != EOF && !isspace (ch))
    ch = getc (shell_fp);
  如果 (buf_idx)
    {
      buf[buf_idx] = '\0';
      返回 buf;
    }
  返回 NULL;
}

外部 "C" 空
setusershell ()
{
  如果 (shell_fp)
    fseek (shell_fp, 0L, SEEK_SET);
  shell_index = 0;
}

外部 "C" 空
endusershell ()
{
  如果 (shell_fp)
    {
      fclose (shell_fp);
      shell_fp = NULL;
    }
  shell_index = 0;
}

外部 "C" 空
flockfile (FILE *file)
{
  _flockfile (file);
}

外部 "C" 整数
ftrylockfile (FILE *file)
{
  返回 _ftrylockfile (file);
}

外部 "C" 空
funlockfile (FILE *file)
{
  _funlockfile (file);
}

外部 "C" FILE *
popen (常量 字符 *command, 常量 字符 *in_type)
{
  常量 字符 *type = in_type;
  字符 fdopen_flags[3] = "\0\0";
  整数 pipe_flags = 0;

#define rw	fdopen_flags[0]
#define bintext	fdopen_flags[1]

  /* Sanity check.  GLibc allows any order and any number of repetition,
     as long as the string doesn't contradict itself.  We do the same here. */
  当 (*type)
    {
      如果 (*type == 'r' || *type == 'w')
	{
	  如果 (rw && rw != *type)
	    中断;
	  rw = *type++;
	}
      否则 如果 (*type == 'b' || *type == 't')
	{
	  如果 (bintext && bintext != *type)
	    中断;
	  bintext = *type++;
	}
      否则 如果 (*type == 'e')
	{
	  pipe_flags = O_CLOEXEC;
	  ++type;
	}
      否则
	中断;
    }
  如果 ((rw != 'r' && rw != 'w') || (*type != '\0'))
    {
      set_errno (EINVAL);
      返回 NULL;
    }

  整数 fds[2];
  如果 (pipe2 (fds, pipe_flags) < 0)
    返回 NULL;

  整数 myix = rw == 'r' ? 0 : 1;

  lock_process now;
  FILE *fp = fdopen (fds[myix], fdopen_flags);
  如果 (fp)
    {
      /* If fds are in the range of stdin/stdout/stderr, move them
	 out of the way (possibly temporarily).  Otherwise, spawn_guts
	 will be confused.  We do this here rather than adding logic to
	 spawn_guts because spawn_guts is likely to be a more frequently
	 used routine and having stdin/stdout/stderr closed and reassigned
	 to pipe handles is an unlikely event. */
      整数 orig_fds[2] = {fds[0], fds[1]};
      循环 (整数 i = 0; i < 2; i++)
	如果 (fds[i] <= 2)
	  {
	    cygheap_fdnew newfd(3);
	    cygheap->fdtab.move_fd (fds[i], newfd);
	    fds[i] = newfd;
	  }

      整数 myfd = fds[myix];	/* myfd - convenience variable for manipulation
				   of the "parent" end of the pipe. */
      整数 stdchild = myix ^ 1;	/* stdchild denotes the index into fd for the
				   handle which will be redirected to
				   stdin/stdout */
      整数 __std[2];
      __std[myix] = -1;		/* -1 means don't pass this fd to the child
				   process */
      __std[stdchild] = fds[stdchild]; /* Do pass this as the std handle */

      常量 字符 *argv[4] =
	{
	  "/bin/sh",
	  "-c",
	  command,
	  NULL
	};

      /* With 'e' flag given, we have to revert the close-on-exec on the child
         end of the pipe.  Otherwise don't pass our end of the pipe to the
	 child process. */
      如果 (pipe_flags & O_CLOEXEC)
	fcntl (__std[stdchild], F_SETFD, 0);
      否则
	fcntl (myfd, F_SETFD, FD_CLOEXEC);

      /* Also don't pass the file handle currently associated with stdin/stdout
	 to the child.  This function may actually fail if the stdchild fd
	 is closed.  But that's ok. */
      整数 stdchild_state = fcntl (stdchild, F_GETFD, 0);
      fcntl (stdchild, F_SETFD, stdchild_state | FD_CLOEXEC);

      /* Start a shell process to run the given command without forking. */
      child_info_spawn ch_spawn_local (_CH_NADA);
      pid_t pid = ch_spawn_local.worker ("/usr/bin/sh", argv, environ, _P_NOWAIT,
					 __std[0], __std[1]);

      /* Reinstate the close-on-exec state */
      fcntl (stdchild, F_SETFD, stdchild_state);

      /* If pid >= 0 then spawn_guts succeeded.  */
      如果 (pid >= 0)
	{
	  close (fds[stdchild]);	/* Close the child end of the pipe. */
	  /* Move the fd back to its original slot if it has been moved since
	     we're always supposed to open the lowest numbered available fd
	     and, if fds[mix] != orig_fds[myix] then orig_fds[myix] is
	     presumably lower. */
	  如果 (fds[myix] != orig_fds[myix])
	    cygheap->fdtab.move_fd (fds[myix], myfd = orig_fds[myix]);
	  fhandler_pipe *fh = (fhandler_pipe *) cygheap->fdtab[myfd];
	  /* Flag that this handle is associated with popen. */
	  fh->set_popen_pid (pid);
	  返回 fp;
	}
    }

  /* If we reach here we've seen an error but the pipe handles are open.
     Close them and return NULL. */
  整数 save_errno = get_errno ();
  如果 (fp)
    {
      /* Must fclose fp to avoid memory leak. */
      fclose (fp);
      close (fds[myix ^ 1]);
    }
  否则
    {
      close (fds[0]);
      close (fds[1]);
    }
  set_errno (save_errno);

#undef rw
#undef bintext

  返回 NULL;
}

整数
pclose (FILE *fp)
{
  fhandler_pipe *fh = (fhandler_pipe *) cygheap->fdtab[fileno(fp)];

  如果 (fh->get_device () != FH_PIPEW && fh->get_device () != FH_PIPER)
    {
      set_errno (EBADF);
      返回 -1;
    }

  整数 pid = fh->get_popen_pid ();
  如果 (!pid)
    {
      set_errno (ECHILD);
      返回 -1;
    }

  如果 (fclose (fp))
    返回 -1;

  整数 status;
  当 (1)
    如果 (waitpid (pid, &status, 0) == pid)
      中断;
    否则 如果 (get_errno () == EINTR)
      继续;
    否则
      返回 -1;

  返回 status;
}

/* Preliminary(?) implementation of the openat family of functions. */

静态 整数
gen_full_path_at (字符 *path_ret, 整数 dirfd, 常量 字符 *pathname,
		  整数 flags = 0)
{
  /* futimesat allows a NULL pathname. */
  如果 (!pathname && !(flags & _AT_NULL_PATHNAME_ALLOWED))
    {
      set_errno (EFAULT);
      返回 -1;
    }
  如果 (pathname && isabspath_strict (pathname))
    stpcpy (path_ret, pathname);
  否则
    {
      字符 *p;

      如果 (dirfd == AT_FDCWD)
	{
	  cwdstuff::acquire_read ();
	  p = stpcpy (path_ret, cygheap->cwd.get_posix ());
	  cwdstuff::release_read ();
	}
      否则
	{
	  cygheap_fdget cfd (dirfd);
	  如果 (cfd < 0)
	    返回 -1;
	  如果 (!cfd->pc.isdir () && !(flags & AT_EMPTY_PATH))
	    {
	      set_errno (ENOTDIR);
	      返回 -1;
	    }
	  p = stpcpy (path_ret, cfd->get_name ());
	}
      如果 (pathname)
	{
	  如果 (!*pathname)
	    {
	      如果 (flags & AT_EMPTY_PATH)
		返回 0;
	      set_errno (ENOENT);
	      返回 -1;
	    }
	  如果 (strlen (pathname) >= PATH_MAX)
	    {
	      set_errno (ENAMETOOLONG);
	      返回 -1;
	    }
	  如果 (p[-1] != '/')
	    *p++ = '/';
	  stpcpy (p, pathname);
	}
    }
  返回 0;
}

外部 "C" 整数
openat (整数 dirfd, 常量 字符 *pathname, 整数 flags, ...)
{
  tmp_pathbuf tp;
  __try
    {
      字符 *path = tp.c_get ();
      如果 (gen_full_path_at (path, dirfd, pathname))
	__leave;

      va_list ap;
      mode_t mode;

      va_start (ap, flags);
      mode = va_arg (ap, mode_t);
      va_end (ap);
      返回 open (path, flags, mode);
    }
  __except (EFAULT) {}
  __endtry
  返回 -1;
}

外部 "C" 整数
faccessat (整数 dirfd, 常量 字符 *pathname, 整数 mode, 整数 flags)
{
  tmp_pathbuf tp;
  整数 res = -1;

  __try
    {
      字符 *path = tp.c_get ();
      如果 (!gen_full_path_at (path, dirfd, pathname))
	{
	  如果 ((mode & ~(F_OK|R_OK|W_OK|X_OK))
	      || (flags & ~(AT_SYMLINK_NOFOLLOW|AT_EACCESS)))
	    set_errno (EINVAL);
	  否则
	    {
	      fhandler_base *fh = build_fh_name (path,
						 (flags & AT_SYMLINK_NOFOLLOW
						  ? PC_SYM_NOFOLLOW
						  : PC_SYM_FOLLOW)
						 | PC_KEEP_HANDLE,
						 stat_suffixes);
	      如果 (fh)
		{
		  res = fh->fhaccess (mode, !!(flags & AT_EACCESS));
		  删除 fh;
		}
	    }
	}
    }
  __except (EFAULT) {}
  __endtry
  debug_printf ("returning %d", res);
  返回 res;
}

外部 "C" 整数
fchmodat (整数 dirfd, 常量 字符 *pathname, mode_t mode, 整数 flags)
{
  tmp_pathbuf tp;
  __try
    {
      如果 (flags & ~AT_SYMLINK_NOFOLLOW)
	{
	  set_errno (EINVAL);
	  __leave;
	}
      字符 *path = tp.c_get ();
      如果 (gen_full_path_at (path, dirfd, pathname))
	__leave;
      如果 (flags & AT_SYMLINK_NOFOLLOW)
	{
          /* BSD has lchmod, but Linux does not.  POSIX says
	     AT_SYMLINK_NOFOLLOW is allowed to fail on symlinks.
	     Linux blindly fails even for non-symlinks, but we allow
	     it to succeed. */
	  path_conv pc (path, PC_SYM_NOFOLLOW, stat_suffixes);
	  如果 (pc.issymlink ())
	    {
	      set_errno (EOPNOTSUPP);
	      __leave;
	    }
	}
      返回 chmod (path, mode);
    }
  __except (EFAULT) {}
  __endtry
  返回 -1;
}

外部 "C" 整数
fchownat (整数 dirfd, 常量 字符 *pathname, uid_t uid, gid_t gid, 整数 flags)
{
  tmp_pathbuf tp;
  __try
    {
      如果 (flags & ~(AT_SYMLINK_NOFOLLOW | AT_EMPTY_PATH))
	{
	  set_errno (EINVAL);
	  __leave;
	}
      字符 *path = tp.c_get ();
      整数 res = gen_full_path_at (path, dirfd, pathname, flags);
      如果 (res)
	__leave;
      如果 (!*pathname) /* Implies AT_EMPTY_PATH */
	{
	  /* If dirfd refers to a symlink (which was necessarily opened with
	     O_PATH | O_NOFOLLOW), we must operate directly on that symlink. */
	  flags = AT_SYMLINK_NOFOLLOW;
	}
      返回 chown_worker (path, (flags & AT_SYMLINK_NOFOLLOW)
				 ? PC_SYM_NOFOLLOW : PC_SYM_FOLLOW, uid, gid);
    }
  __except (EFAULT) {}
  __endtry
  返回 -1;
}

外部 "C" 整数
fstatat (整数 dirfd, 常量 字符 *__restrict pathname, 结构体 stat *__restrict st,
	 整数 flags)
{
  tmp_pathbuf tp;
  __try
    {
      如果 (flags & ~(AT_SYMLINK_NOFOLLOW | AT_EMPTY_PATH))
	{
	  set_errno (EINVAL);
	  __leave;
	}
      字符 *path = tp.c_get ();
      整数 res = gen_full_path_at (path, dirfd, pathname, flags);
      如果 (res)
	  __leave;
      path_conv pc (path, ((flags & AT_SYMLINK_NOFOLLOW)
			   ? PC_SYM_NOFOLLOW : PC_SYM_FOLLOW)
			  | PC_POSIX | PC_KEEP_HANDLE, stat_suffixes);
      返回 stat_worker (pc, st);
    }
  __except (EFAULT) {}
  __endtry
  返回 -1;
}

外部 整数 utimens_worker (path_conv &, 常量 结构体 timespec *);

外部 "C" 整数
utimensat (整数 dirfd, 常量 字符 *pathname, 常量 结构体 timespec *times,
	   整数 flags)
{
  tmp_pathbuf tp;
  __try
    {
      字符 *path = tp.c_get ();
      如果 (flags & ~AT_SYMLINK_NOFOLLOW)
	{
	  set_errno (EINVAL);
	  __leave;
	}
      如果 (gen_full_path_at (path, dirfd, pathname))
	__leave;
      path_conv win32 (path, PC_POSIX | ((flags & AT_SYMLINK_NOFOLLOW)
					 ? PC_SYM_NOFOLLOW : PC_SYM_FOLLOW),
		       stat_suffixes);
      返回 utimens_worker (win32, times);
    }
  __except (EFAULT) {}
  __endtry
  返回 -1;
}

外部 "C" 整数
futimesat (整数 dirfd, 常量 字符 *pathname, 常量 结构体 timeval times[2])
{
  tmp_pathbuf tp;
  __try
    {
      字符 *path = tp.c_get ();
      如果 (gen_full_path_at (path, dirfd, pathname, _AT_NULL_PATHNAME_ALLOWED))
	__leave;
      返回 utimes (path, times);
    }
  __except (EFAULT) {}
  __endtry
  返回 -1;
}

外部 "C" 整数
linkat (整数 olddirfd, 常量 字符 *oldpathname,
	整数 newdirfd, 常量 字符 *newpathname,
	整数 flags)
{
  tmp_pathbuf tp;
  fhandler_base *fh = NULL;

  __try
    {
      如果 (flags & ~(AT_SYMLINK_FOLLOW | AT_EMPTY_PATH))
	{
	  set_errno (EINVAL);
	  __leave;
	}
      字符 *oldpath = tp.c_get ();
      如果 ((flags & AT_EMPTY_PATH) && oldpathname && oldpathname[0] == '\0')
	{
	  /* Operate directly on olddirfd, which can be anything
	     except a directory. */
	  如果 (olddirfd == AT_FDCWD)
	    {
	      set_errno (EPERM);
	      __leave;
	    }
	  cygheap_fdget cfd (olddirfd);
	  如果 (cfd < 0)
	    __leave;
	  如果 (cfd->pc.isdir ())
	    {
	      set_errno (EPERM);
	      __leave;
	    }
	  fh = cfd;
	  flags = 0;		/* In case AT_SYMLINK_FOLLOW was set. */
	}
      否则 如果 (gen_full_path_at (oldpath, olddirfd, oldpathname))
	__leave;
      字符 *newpath = tp.c_get ();
      如果 (gen_full_path_at (newpath, newdirfd, newpathname))
	__leave;
      如果 (flags & AT_SYMLINK_FOLLOW)
	{
	  path_conv old_name (oldpath,
			      PC_SYM_FOLLOW | PC_SYM_NOFOLLOW_PROCFD | PC_POSIX,
			      stat_suffixes);
	  如果 (old_name.error)
	    {
	      set_errno (old_name.error);
	      __leave;
	    }
	  strcpy (oldpath, old_name.get_posix ());
	}
      如果 (fh)
	返回 fh->link (newpath);
      返回 link (oldpath, newpath);
    }
  __except (EFAULT) {}
  __endtry
  返回 -1;
}

外部 "C" 整数
mkdirat (整数 dirfd, 常量 字符 *pathname, mode_t mode)
{
  tmp_pathbuf tp;
  __try
    {
      字符 *path = tp.c_get ();
      如果 (gen_full_path_at (path, dirfd, pathname))
	__leave;
      返回 mkdir (path, mode);
    }
  __except (EFAULT) {}
  __endtry
  返回 -1;
}

外部 "C" 整数
mkfifoat (整数 dirfd, 常量 字符 *pathname, mode_t mode)
{
  tmp_pathbuf tp;
  __try
    {
      字符 *path = tp.c_get ();
      如果 (gen_full_path_at (path, dirfd, pathname))
	__leave;
      返回 mkfifo (path, mode);
    }
  __except (EFAULT) {}
  __endtry
  返回 -1;
}

外部 "C" 整数
mknodat (整数 dirfd, 常量 字符 *pathname, mode_t mode, dev_t dev)
{
  tmp_pathbuf tp;
  __try
    {
      字符 *path = tp.c_get ();
      如果 (gen_full_path_at (path, dirfd, pathname))
	__leave;
      返回 mknod (path, mode, dev);
    }
  __except (EFAULT) {}
  __endtry
  返回 -1;
}

外部 "C" ssize_t
readlinkat (整数 dirfd, 常量 字符 *__restrict pathname, 字符 *__restrict buf,
	    size_t bufsize)
{
  tmp_pathbuf tp;
  __try
    {
      字符 *path = tp.c_get ();
      整数 save_errno = errno;
      整数 res = gen_full_path_at (path, dirfd, pathname);
      如果 (res)
	{
	  如果 (errno != ENOENT && errno != ENOTDIR)
	    __leave;
	  /* pathname is an empty string.  This is OK if dirfd refers
	     to a symlink that was opened with O_PATH | O_NOFOLLOW.
	     In this case, readlinkat operates on the symlink.
	     Don't propagate errors from gen_full_path_at after this point. */
	  errno = save_errno;
	  cygheap_fdget cfd (dirfd);
	  如果 (cfd < 0
	      || (!(cfd->issymlink ()
		&& cfd->get_flags () & O_PATH
		&& cfd->get_flags () & O_NOFOLLOW)))
	    {
	      set_errno (ENOENT);
	      __leave;
	    }
	  strcpy (path, cfd->get_name ());
	}
      返回 readlink (path, buf, bufsize);
    }
  __except (EFAULT) {}
  __endtry
  返回 -1;
}

外部 "C" 整数
renameat2 (整数 olddirfd, 常量 字符 *oldpathname,
	   整数 newdirfd, 常量 字符 *newpathname, 无符号 整数 flags)
{
  tmp_pathbuf tp;
  __try
    {
      字符 *oldpath = tp.c_get ();
      如果 (gen_full_path_at (oldpath, olddirfd, oldpathname))
	__leave;
      字符 *newpath = tp.c_get ();
      如果 (gen_full_path_at (newpath, newdirfd, newpathname))
	__leave;
      返回 rename2 (oldpath, newpath, flags);
    }
  __except (EFAULT) {}
  __endtry
  返回 -1;
}

外部 "C" 整数
renameat (整数 olddirfd, 常量 字符 *oldpathname,
	  整数 newdirfd, 常量 字符 *newpathname)
{
  返回 renameat2 (olddirfd, oldpathname, newdirfd, newpathname, 0);
}

外部 "C" 整数
scandirat (整数 dirfd, 常量 字符 *pathname, 结构体 dirent ***namelist,
	   整数 (*select) (常量 结构体 dirent *),
	   整数 (*compar) (常量 结构体 dirent **, 常量 结构体 dirent **))
{
  tmp_pathbuf tp;
  __try
    {
      字符 *path = tp.c_get ();
      如果 (gen_full_path_at (path, dirfd, pathname))
	__leave;
      返回 scandir (path, namelist, select, compar);
    }
  __except (EFAULT) {}
  __endtry
  返回 -1;
}

外部 "C" 整数
symlinkat (常量 字符 *oldpath, 整数 newdirfd, 常量 字符 *newpathname)
{
  tmp_pathbuf tp;
  __try
    {
      字符 *newpath = tp.c_get ();
      如果 (gen_full_path_at (newpath, newdirfd, newpathname))
	__leave;
      返回 symlink (oldpath, newpath);
    }
  __except (EFAULT) {}
  __endtry
  返回 -1;
}

外部 "C" 整数
unlinkat (整数 dirfd, 常量 字符 *pathname, 整数 flags)
{
  tmp_pathbuf tp;
  __try
    {
      如果 (flags & ~AT_REMOVEDIR)
	{
	  set_errno (EINVAL);
	  __leave;
	}
      字符 *path = tp.c_get ();
      如果 (gen_full_path_at (path, dirfd, pathname))
	__leave;
      返回 (flags & AT_REMOVEDIR) ? rmdir (path) : unlink (path);
    }
  __except (EFAULT) {}
  __endtry
  返回 -1;
}

静态 整数
pipe_worker (整数 filedes[2], 无符号 整数 psize, 整数 mode)
{
  fhandler_pipe *fhs[2];
  整数 res = fhandler_pipe::create (fhs, psize, mode);
  如果 (!res)
    {
      cygheap_fdnew fdin;
      cygheap_fdnew fdout (fdin, 假);
      字符 buf[大小 ("pipe:[9223372036854775807]")];
      __small_sprintf (buf, "pipe:[%D]", fhs[0]->get_plain_ino ());
      fhs[0]->pc.set_posix (buf);
      __small_sprintf (buf, "pipe:[%D]", fhs[1]->get_plain_ino ());
      fhs[1]->pc.set_posix (buf);
      fdin = fhs[0];
      fdout = fhs[1];
      filedes[0] = fdin;
      filedes[1] = fdout;
    }
  返回 res;
}

/* MS compatible version of pipe.  Hopefully nobody is using it... */
外部 "C" 整数
_pipe (整数 filedes[2], 无符号 整数 psize, 整数 mode)
{
  整数 res = pipe_worker (filedes, psize, mode);
  整数 read, write;
  如果 (res != 0)
    read = write = -1;
  否则
    {
      read = filedes[0];
      write = filedes[1];
    }
  syscall_printf ("%R = _pipe([%d, %d], %u, %y)", res, read, write, psize, mode);
  返回 res;
}

外部 "C" 整数
pipe (整数 filedes[2])
{
  整数 res = pipe_worker (filedes, DEFAULT_PIPEBUFSIZE, O_BINARY);
  整数 read, write;
  如果 (res != 0)
    read = write = -1;
  否则
    {
      read = filedes[0];
      write = filedes[1];
    }
  syscall_printf ("%R = pipe([%d, %d])", res, read, write);
  返回 res;
}

外部 "C" 整数
pipe2 (整数 filedes[2], 整数 mode)
{
  整数 res = pipe_worker (filedes, DEFAULT_PIPEBUFSIZE, mode);
  整数 read, write;
  如果 (res != 0)
    read = write = -1;
  否则
    {
      read = filedes[0];
      write = filedes[1];
    }
  syscall_printf ("%R = pipe2([%d, %d], %y)", res, read, write, mode);
  返回 res;
}

外部 "C" FILE *
tmpfile (空)
{
  字符 *dir = getenv ("TMPDIR");
  如果 (!dir)
    dir = P_tmpdir;
  整数 fd = open (dir, O_RDWR | O_BINARY | O_TMPFILE, S_IRUSR | S_IWUSR);
  如果 (fd < 0)
    返回 NULL;
  FILE *fp = fdopen (fd, "wb+");
  整数 e = errno;
  如果 (!fp)
    close (fd); // ..will remove tmp file
  set_errno (e);
  返回 fp;
}

EXPORT_ALIAS (close, _close)
EXPORT_ALIAS (fsync, fdatasync)
EXPORT_ALIAS (isatty, _isatty)
EXPORT_ALIAS (lseek, _lseek)
EXPORT_ALIAS (open, _open)
EXPORT_ALIAS (read, _read)
EXPORT_ALIAS (utmpname, utmpxname)
EXPORT_ALIAS (write, _write)
