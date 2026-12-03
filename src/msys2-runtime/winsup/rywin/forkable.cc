/* forkable.cc

   Copyright 2015 Red Hat, Inc.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include "cygerrno.h"
#include "perprocess.h"
#include "sync.h"
#include "environ.h"
#include "security.h"
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#include "pinfo.h"
#include "shared_info.h"
#include "dll_init.h"
#include "child_info.h"
#include "cygtls.h"
#include "exception.h"
#include <wchar.h>
#include <sys/reent.h>
#include <assert.h>
#include <tls_pbuf.h>

#define MUTEXSEP L"@"
#define PATHSEP L"\\"

/* Create the lastsepcount directories found in ntdirname, where
   counting is done along path separators (including trailing ones).
   Returns true when these directories exist afterwards, false otherways.
   The ntdirname is used for the path-splitting. */
静态 布尔类型
mkdirs (PWCHAR ntdirname, 整数 lastsepcount)
{
  布尔类型 success = 真;
  整数 i = lastsepcount;
  循环 (--i; i > 0; --i)
    {
      PWCHAR lastsep = wcsrchr (ntdirname, L'\\');
      如果 (!lastsep)
	中断;
      *lastsep = L'\0';
    }

  循环 (++i; i <= lastsepcount; ++i)
    {
      如果 (success && (i == 0 || wcslen (wcsrchr (ntdirname, L'\\')) > 1))
	{
	  UNICODE_STRING dn;
	  RtlInitUnicodeString (&dn, ntdirname);
	  OBJECT_ATTRIBUTES oa;
	  InitializeObjectAttributes (&oa, &dn, 0, NULL, NULL);
	  HANDLE dh = NULL;
	  NTSTATUS status;
	  IO_STATUS_BLOCK iosb;
	  status = NtCreateFile (&dh, GENERIC_READ | SYNCHRONIZE,
				 &oa, &iosb, NULL, FILE_ATTRIBUTE_NORMAL,
				 FILE_SHARE_READ | FILE_SHARE_WRITE,
				 FILE_CREATE,
				 FILE_DIRECTORY_FILE
				 | FILE_SYNCHRONOUS_IO_NONALERT,
				 NULL, 0);
	  如果 (NT_SUCCESS(status))
	    NtClose (dh);
	  否则 如果 (status != STATUS_OBJECT_NAME_COLLISION) /* already exists */
	    success = 假;
	  debug_printf ("%y = NtCreateFile (%p, dir %W)", status, dh, ntdirname);
	}
      如果 (i < lastsepcount)
	ntdirname[wcslen (ntdirname)] = L'\\'; /* restore original value */
    }
  返回 success;
}

/* Recursively remove the directory specified in ntmaxpathbuf,
   using ntmaxpathbuf as the buffer to form subsequent filenames. */
静态 空
rmdirs (WCHAR ntmaxpathbuf[NT_MAX_PATH])
{
  PWCHAR basebuf = wcsrchr (ntmaxpathbuf, L'\\'); /* find last pathsep */
  如果 (basebuf && *(basebuf+1))
    basebuf += wcslen (basebuf); /* last pathsep is not trailing one */
  如果 (!basebuf)
    basebuf = ntmaxpathbuf + wcslen (ntmaxpathbuf);
  *basebuf = L'\0'; /* kill trailing pathsep, if any */

  NTSTATUS status;
  HANDLE hdir = dll_list::ntopenfile (ntmaxpathbuf, &status,
				      FILE_DIRECTORY_FILE |
				      FILE_DELETE_ON_CLOSE);
  如果 (hdir == INVALID_HANDLE_VALUE)
    返回;

  *basebuf++ = L'\\'; /* (re-)add trailing pathsep */

  结构体 {
    FILE_DIRECTORY_INFORMATION fdi;
    WCHAR buf[NAME_MAX];
  } fdibuf;
  IO_STATUS_BLOCK iosb;

  当 (NT_SUCCESS (status = NtQueryDirectoryFile (hdir, NULL, NULL, NULL,
						    &iosb,
						    &fdibuf, 大小 (fdibuf),
						    FileDirectoryInformation,
						    FALSE, NULL, FALSE)))
    {
      PFILE_DIRECTORY_INFORMATION pfdi = &fdibuf.fdi;
      当 (真)
	{
	  整数 namelen = pfdi->FileNameLength / 大小 (WCHAR);
	  wcsncpy (basebuf, pfdi->FileName, namelen);
	  basebuf[namelen] = L'\0';

	  如果 (pfdi->FileAttributes & FILE_ATTRIBUTE_DIRECTORY)
	    {
	      如果 (wcscmp (basebuf, L".") && wcscmp (basebuf, L".."))
		rmdirs (ntmaxpathbuf);
	    }
	  否则
	    {
	      UNICODE_STRING fn;
	      RtlInitUnicodeString (&fn, ntmaxpathbuf);

	      path_conv pc (&fn);
	      unlink_nt (pc, 真); /* move to bin */
	    }

	  如果 (!pfdi->NextEntryOffset)
	    中断;
	  pfdi = (PFILE_DIRECTORY_INFORMATION)((caddr_t)pfdi
					       + pfdi->NextEntryOffset);
	}
    }
  如果 (status != STATUS_NO_MORE_FILES)
    debug_printf ("%y = NtQueryDirectoryFile (%p, io %y, info %d)",
		  status, hdir, iosb.Status, iosb.Information);

  CloseHandle (hdir);
}

/* Get the NTFS file id for the real file behind the dll handle.
   As we may open a wrong (or no) file while the dll is renamed,
   we retry until we get the same file id a second time.
   We use NtQueryVirtualMemory (MemorySectionName) for the current
   file name, as GetModuleFileNameW () yields the as-loaded name.
   While we have the file handle open, also read the attributes.
   NOTE: Uses dll_list::nt_max_path_buf (). */
布尔类型
dll::stat_real_file_once ()
{
  如果 (fii.IndexNumber.QuadPart != -1LL)
    返回 真;

  NTSTATUS fstatus;
  HANDLE fhandle = dll_list::ntopenfile (ntname, &fstatus);
  如果 (fhandle == INVALID_HANDLE_VALUE)
    {
      system_printf ("WARNING: Unable (ntstatus %y) to open real file %W",
		     fstatus, ntname);
      返回 假;
    }

  如果 (!dll_list::read_fii (fhandle, &fii))
    system_printf ("WARNING: Unable to read real file attributes for %W",
		   ntname);

  NtClose (fhandle);
  返回 fii.IndexNumber.QuadPart != -1LL;
}

/* easy use of NtOpenFile */
HANDLE
dll_list::ntopenfile (PCWCHAR ntname, NTSTATUS *pstatus, ULONG openopts,
		      ACCESS_MASK access, HANDLE rootDir)
{
  NTSTATUS status;
  如果 (!pstatus)
    pstatus = &status;

  UNICODE_STRING fn;
  如果 (openopts & FILE_OPEN_BY_FILE_ID)
    RtlInitCountedUnicodeString (&fn, ntname, 8);
  否则
    RtlInitUnicodeString (&fn, ntname);

  OBJECT_ATTRIBUTES oa;
  InitializeObjectAttributes (&oa, &fn, 0, rootDir, NULL);

  access |= FILE_READ_ATTRIBUTES;
  如果 (openopts & FILE_DELETE_ON_CLOSE)
    access |= DELETE;
  如果 (openopts & FILE_DIRECTORY_FILE)
    access |= FILE_LIST_DIRECTORY;
  否则
    openopts |= FILE_NON_DIRECTORY_FILE;

  access |= SYNCHRONIZE;
  openopts |= FILE_SYNCHRONOUS_IO_NONALERT;

  HANDLE fh = INVALID_HANDLE_VALUE;
  ULONG share = FILE_SHARE_VALID_FLAGS;
  IO_STATUS_BLOCK iosb;
  *pstatus = NtOpenFile (&fh, access, &oa, &iosb, share, openopts);
  如果 (openopts & FILE_OPEN_BY_FILE_ID)
    debug_printf ("%y = NtOpenFile (%p, a %xh, sh %xh, o %xh, io %y, by id %llX)",
	*pstatus, fh, access, share, openopts, iosb.Status, *(LONGLONG*)fn.Buffer);
  否则
    debug_printf ("%y = NtOpenFile (%p, a %xh, sh %xh, o %xh, io %y, '%W')",
	*pstatus, fh, access, share, openopts, iosb.Status, fn.Buffer);

  返回 NT_SUCCESS(*pstatus) ? fh : INVALID_HANDLE_VALUE;
}

布尔类型
dll_list::read_fii (HANDLE fh, PFILE_INTERNAL_INFORMATION pfii)
{
  pfii->IndexNumber.QuadPart = -1LL;

  NTSTATUS status;
  IO_STATUS_BLOCK iosb;
  status = NtQueryInformationFile (fh, &iosb,
				   pfii, 大小 (*pfii),
				   FileInternalInformation);
  如果 (!NT_SUCCESS (status))
    {
      system_printf ("WARNING: %y = NtQueryInformationFile (%p,"
		     " InternalInfo, io.Status %y)",
		     status, fh, iosb.Status);
      pfii->IndexNumber.QuadPart = -1LL;
      返回 假;
    }
  返回 真;
}

/* Into buf if not NULL, write the IndexNumber in pli.
   Return the number of characters (that would be) written. */
静态 整数
format_IndexNumber (PWCHAR buf, ssize_t bufsize, LARGE_INTEGER 常量 *pli)
{
  如果 (!buf)
    返回 16;
  如果 (bufsize >= 0 && bufsize <= 16)
    返回 0;
  返回 __small_swprintf (buf, L"%016X", pli->QuadPart);
}

/* Into buf if not NULL, write the ntname of cygwin installation_root.
   Return the number of characters (that would be) written. */
静态 整数
rootname (PWCHAR buf, ssize_t bufsize)
{
  UNICODE_STRING &cygroot = cygheap->installation_root;
  如果 (!buf)
    返回 6 /* "\??\UN" */ + cygroot.Length / 大小 (WCHAR);
  返回 dll_list::form_ntname (buf, bufsize, cygroot.Buffer) - buf;
}

/* Into buf if not NULL, write the string representation of current user sid.
   Return the number of characters (that would be) written. */
静态 整数
sidname (PWCHAR buf, ssize_t bufsize)
{
  如果 (!buf)
    返回 128;
  如果 (bufsize >= 0 && bufsize <= 128)
    返回 0;
  UNICODE_STRING sid;
  WCHAR sidbuf[128+1];
  RtlInitEmptyUnicodeString (&sid, sidbuf, 大小 (sidbuf));
  RtlConvertSidToUnicodeString (&sid, cygheap->user.sid (), FALSE);
  返回 wcpcpy (buf, sid.Buffer) - buf;
}

/* Into buf if not NULL, write the IndexNumber of the main executable.
   Return the number of characters (that would be) written. */
静态 整数
exename (PWCHAR buf, ssize_t bufsize)
{
  如果 (!buf)
    返回 format_IndexNumber (NULL, bufsize, NULL);
  dll *d = dlls.main_executable;
  返回 format_IndexNumber (buf, bufsize, &d->fii.IndexNumber);
}

/* Into buf if not NULL, write the current Windows Thread Identifier.
   Return the number of characters (that would be) written. */
静态 整数
winthrname (PWCHAR buf, ssize_t bufsize)
{
  如果 (!buf)
    返回 大小 (DWORD) * 4;
  如果 (bufsize >= 0 && bufsize <= (整数)大小 (DWORD) * 4)
    返回 0;

  返回 __small_swprintf (buf, L"%08X%08X",
			   GetCurrentProcessId(), GetCurrentThreadId());
}

结构体 namepart {
  PCWCHAR text; /* used when no pathfunc, description otherwise */
  整数 (*textfunc)(PWCHAR buf, ssize_t bufsize);
  布尔类型 mutex_from_dir; /* on path-separators add mutex-separator */
  布尔类型 create_dir;
};
/* mutex name is formed along dir names */
静态 namepart 常量
forkable_nameparts[] = {
 /* text             textfunc  mutex_from_dir  create */
  { L"<cygroot>",    rootname,          假, 假, },
  { L"\\var\\run\\",     NULL,          假, 假, },
  { L"cygfork",          NULL,          真,  假, },
  { L"<sid>",         sidname,          真,  真,  },
  { L"<exe>",         exename,          假, 假, },
  { MUTEXSEP,            NULL,          假, 假, },
  { L"<winthr>",   winthrname,          真,  真,  },

  { NULL, NULL },
};

/* Nominate the hardlink to an individual DLL inside dirx_name,
   that ends with the path separator (hence the "x" varname).
   With NULL as dirx_name, never nominate the hardlink any more.
   With "" as dirx_name, denominate the hardlink. */
空
dll::nominate_forkable (PCWCHAR dirx_name)
{
  如果 (!dirx_name)
    {
      debug_printf ("type %d disable %W", type, ntname);
      forkable_ntname = NULL; /* never create a hardlink for this dll */
    }

  如果 (!forkable_ntname)
    返回;

  PWCHAR next = wcpcpy (forkable_ntname, dirx_name);

  如果 (!*forkable_ntname)
    返回; /* denominate */

  如果 (type == DLL_LOAD)
    {
      /* Multiple dynamically loaded dlls can have identical basenames
       * when loaded from different directories.  But still the original
       * basename may serve as linked dependency for another dynamically
       * loaded dll.  So we have to create a separate directory for the
       * dynamically loaded dll - using the dll's IndexNumber as name. */
      next += format_IndexNumber (next, -1, &fii.IndexNumber);
      next = wcpcpy (next, L"\\");
    }
  wcpcpy (next, modname);
}

/* Create the nominated hardlink for one indivitual dll,
   inside another subdirectory when dynamically loaded.

   We've not found a performant way yet to protect fork against
   updates to main executables and/or dlls that do not reside on
   the same NTFS filesystem as the <cygroot>/var/run/cygfork/
   directory.  But as long as the main executable can be hardlinked,
   dll redirection works for any other hardlink-able dll, while
   non-hardlink-able dlls are used from their original location. */
布尔类型
dll::create_forkable ()
{
  如果 (!forkable_ntname || !*forkable_ntname)
    返回 真; /* disabled */

  PWCHAR ntname = forkable_ntname;

  PWCHAR last = NULL;
  布尔类型 success = 真;
  如果 (type >= DLL_LOAD)
    {
      last = wcsrchr (ntname, L'\\');
      如果 (!last)
	返回 假;
      *last = L'\0';
      success = mkdirs (ntname, 1);
      *last = L'\\';
      如果 (!success)
	返回 假;
    }

  /* open device as parent handle for FILE_OPEN_BY_FILE_ID */
  PWCHAR devname = dll_list::nt_max_path_buf ();
  PWCHAR n = ntname;
  PWCHAR d = devname;
  整数 pathseps = 0;
  当 (*n)
    {
      如果 (*d == L'\\' && ++pathseps > 4)
	中断; // "\\??\\UNC\\server\\share"
      *d = *n++;
      如果 (*d++ == L':')
        中断; // "\\??\\C:"
    }
  *d = L'\0';

  HANDLE devhandle = dll_list::ntopenfile (devname);
  如果 (devhandle == INVALID_HANDLE_VALUE)
    返回 假; /* impossible */

  整数 ntlen = wcslen (ntname);
  整数 bufsize = 大小 (FILE_LINK_INFORMATION) + ntlen * 大小 (*ntname);
  PFILE_LINK_INFORMATION pfli = (PFILE_LINK_INFORMATION) alloca (bufsize);

  wcscpy (pfli->FileName, ntname);

  pfli->FileNameLength = ntlen * 大小 (*ntname);
  pfli->ReplaceIfExists = FALSE; /* allow concurrency */
  pfli->RootDirectory = NULL;

  /* When we get STATUS_TRANSACTION_NOT_ACTIVE from hardlink creation,
     the current process has renamed the file while it had the readonly
     attribute.  The rename() function uses a transaction for combined
     writeable+rename action if possible to provide atomicity.
     Although the transaction is closed afterwards, creating a hardlink
     for this file requires the FILE_WRITE_ATTRIBUTES access, for unknown
     reason.  On the other hand, always requesting FILE_WRITE_ATTRIBUTES
     would fail for users that do not own the original file. */
  布尔类型 ret = 假;
  整数 access = 0; /* first attempt */
  当 (真)
    {
      HANDLE fh = dll_list::ntopenfile ((PCWCHAR)&fii.IndexNumber, NULL,
					FILE_OPEN_BY_FILE_ID,
					access,
					devhandle);
      如果 (fh == INVALID_HANDLE_VALUE)
	中断; /* impossible */

      IO_STATUS_BLOCK iosb;
      NTSTATUS status = NtSetInformationFile (fh, &iosb, pfli, bufsize,
					      FileLinkInformation);
      NtClose (fh);
      debug_printf ("%y = NtSetInformationFile (%p, FileLink %W, iosb.Status %y)",
		    status, fh, pfli->FileName, iosb.Status);
      如果 (NT_SUCCESS (status) || status == STATUS_OBJECT_NAME_COLLISION)
	{
	  ret = 真;
	  中断;
	}

      如果 (status != STATUS_TRANSACTION_NOT_ACTIVE ||
	  access == FILE_WRITE_ATTRIBUTES)
	中断;

      access = FILE_WRITE_ATTRIBUTES; /* second attempt */
    }

  NtClose (devhandle);

  返回 ret;
}

/* return the number of characters necessary to store one forkable name */
size_t
dll_list::forkable_ntnamesize (dll_type type, PCWCHAR fullntname, PCWCHAR modname)
{
  /* per process, this is the first forkables-method ever called */
  如果 (cygwin_shared->forkable_hardlink_support == 0) /* Unknown */
    {
      /* check existence of forkables dir */
      /* nt_max_path_buf () is already used in dll_list::alloc.
         But as this is run in the very first cygwin process only,
	 using some heap is not a performance issue here. */
      PWCHAR pbuf = (PWCHAR) cmalloc_abort (HEAP_BUF,
					    NT_MAX_PATH * 大小 (WCHAR));
      PWCHAR pnext = pbuf;
      循环 (namepart 常量 *part = forkable_nameparts; part->text; ++part)
	{
	  如果 (part->textfunc)
	    pnext += part->textfunc (pnext, -1);
	  否则
	    pnext += __small_swprintf (pnext, L"%W", part->text);
	  如果 (part->mutex_from_dir)
	    中断; /* up to first mutex-naming dir */
	}

      UNICODE_STRING fn;
      RtlInitUnicodeString (&fn, pbuf);

      HANDLE dh = INVALID_HANDLE_VALUE;
      fs_info fsi;
      如果 (fsi.update (&fn, NULL) &&
/* FIXME: !fsi.is_readonly () && */
	  fsi.is_ntfs ())
	dh = ntopenfile (pbuf, NULL, FILE_DIRECTORY_FILE);
      如果 (dh != INVALID_HANDLE_VALUE)
	{
	  cygwin_shared->forkable_hardlink_support = 1; /* Yes */
	  NtClose (dh);
	  debug_printf ("enabled");
	}
      否则
	{
	  cygwin_shared->forkable_hardlink_support = -1; /* No */
	  debug_printf ("disabled, missing or not on NTFS %W", fn.Buffer);
	}
      cfree (pbuf);
    }

  如果 (!forkables_supported ())
      返回 0;

  如果 (!forkables_dirx_size)
    {
      DWORD forkables_mutex_size = 0;
      布尔类型 needsep = 假;
      循环 (namepart 常量 *part = forkable_nameparts; part->text; ++part)
	{
	  如果 (needsep)
	    {
	      forkables_dirx_size += wcslen (PATHSEP);
	      forkables_mutex_size += wcslen (MUTEXSEP);
	    }
	  needsep = part->mutex_from_dir;
	  整数 len = 0;
	  如果 (part->textfunc)
	    len = part->textfunc (NULL, 0);
	  否则
	    len = wcslen (part->text);
	  forkables_dirx_size += len;
	  forkables_mutex_size += len;
	}
      /* trailing path sep */
      forkables_dirx_size += wcslen (PATHSEP);
      /* trailing zeros */
      ++forkables_dirx_size;
      ++forkables_mutex_size;

      /* allocate here, to avoid cygheap size changes during fork */
      forkables_dirx_ntname = (PWCHAR) cmalloc (HEAP_2_DLL,
	  (forkables_dirx_size + forkables_mutex_size) *
	    大小 (*forkables_dirx_ntname));
      *forkables_dirx_ntname = L'\0';

      forkables_mutex_name = forkables_dirx_ntname + forkables_dirx_size;
      *forkables_mutex_name = L'\0';
    }

  size_t ret = forkables_dirx_size;
  如果 (type >= DLL_LOAD)
    ret += format_IndexNumber (NULL, -1, NULL) + 1; /* one more directory */
  返回 ret + wcslen (modname);
}

/* Prepare top-level names necessary to nominate individual DLL hardlinks,
   eventually releasing/removing previous forkable hardlinks. */
空
dll_list::prepare_forkables_nomination ()
{
  PWCHAR pbuf = nt_max_path_buf ();

  布尔类型 needsep = 假;
  布尔类型 domutex = 假;
  namepart 常量 *part;
  循环 (part = forkable_nameparts; part->text; ++part)
    {
      如果 (part->mutex_from_dir)
	domutex = 真; /* mutex naming starts with first mutex_from_dir */
      如果 (!domutex)
	继续;
      如果 (needsep)
	pbuf += __small_swprintf (pbuf, L"%W", MUTEXSEP);
      needsep = part->mutex_from_dir;
      如果 (part->textfunc)
	pbuf += part->textfunc (pbuf, -1);
      否则
	pbuf += __small_swprintf (pbuf, L"%W", part->text);
    }

  如果 (!wcscmp (forkables_mutex_name, nt_max_path_buf ()))
    返回; /* nothing changed */

  如果 (*forkables_mutex_name &&
      wcscmp (forkables_mutex_name, nt_max_path_buf ()))
    {
      /* The mutex name has changed since last fork and we either have
	 dlopen'ed a more recent or dlclose'd the most recent dll,
	 so we will not use the current forkable hardlinks any more.
	 Removing from the file system is done later, upon exit. */
      close_mutex ();
      denominate_forkables ();
    }
  wcscpy (forkables_mutex_name, nt_max_path_buf ());

  pbuf = forkables_dirx_ntname;
  needsep = 假;
  循环 (namepart 常量 *part = forkable_nameparts; part->text; ++part)
    {
      如果 (needsep)
	pbuf += __small_swprintf (pbuf, L"%W", PATHSEP);
      needsep = part->mutex_from_dir;
      如果 (part->textfunc)
	pbuf += part->textfunc (pbuf, -1);
      否则
	pbuf += __small_swprintf (pbuf, L"%W", part->text);
    }
  pbuf += __small_swprintf (pbuf, L"%W", PATHSEP);

  debug_printf ("forkables dir %W", forkables_dirx_ntname);
  debug_printf ("forkables mutex %W", forkables_mutex_name);
}

/* Test if creating hardlinks is necessary. If creating hardlinks is possible
   in general, each individual dll is tested if its previously created
   hardlink (if any, or the original file) still is the same.
   Testing is protected against hardlink removal by concurrent processes. */
空
dll_list::update_forkables_needs ()
{
  如果 (forkables_created)
    {
      /* already have created hardlinks in this process, ... */
      dll *d = &start;
      当 ((d = d->next) != NULL)
	如果 (d->forkable_ntname && !*d->forkable_ntname)
	  {
	    /* ... but another dll was loaded since last fork */
	    debug_printf ("needed, since last fork loaded %W", d->ntname);
	    forkables_created = 假;
	    中断;
	  }
    }
}

/* Create the nominated forkable hardlinks and directories as necessary,
   mutex-protected to avoid concurrent processes removing them. */
布尔类型
dll_list::update_forkables ()
{
  /* existence of mutex indicates that we use these hardlinks */
  如果 (!forkables_mutex)
    {
      /* neither my parent nor myself did have need for hardlinks yet */
      forkables_mutex = CreateMutexW (&sec_none, FALSE,
				      forkables_mutex_name);
      debug_printf ("%p = CreateMutexW (%W): %E",
		    forkables_mutex, forkables_mutex_name);
      如果 (!forkables_mutex)
	返回 假;

      /* Make sure another process does not rmdirs_synchronized () */
      debug_printf ("WFSO (%p, %W, inf)...",
		    forkables_mutex, forkables_mutex_name);
      DWORD ret = WaitForSingleObject (forkables_mutex, INFINITE);
      debug_printf ("%u = WFSO (%p, %W)",
		    ret, forkables_mutex, forkables_mutex_name);
      开关 (ret)
	{
	情况 WAIT_OBJECT_0:
	情况 WAIT_ABANDONED:
	  中断;
	默认:
	  system_printf ("cannot wait for mutex %W: %E",
			 forkables_mutex_name);
	  返回 假;
	}

      BOOL bret = ReleaseMutex (forkables_mutex);
      debug_printf ("%d = ReleaseMutex (%p, %W)",
		    bret, forkables_mutex, forkables_mutex_name);
    }

  返回 create_forkables ();
}

/* Create the nominated forkable hardlinks and directories as necessary,
   as well as the .local file for dll-redirection. */
布尔类型
dll_list::create_forkables ()
{
  布尔类型 success = 真;

  整数 lastsepcount = 1; /* we have trailing pathsep */
  循环 (namepart 常量 *part = forkable_nameparts; part->text; ++part)
    如果 (part->create_dir)
      ++lastsepcount;

  PWCHAR ntname = nt_max_path_buf ();
  wcsncpy (ntname, forkables_dirx_ntname, NT_MAX_PATH);

  如果 (!mkdirs (ntname, lastsepcount))
    success = 假;

  如果 (success)
    {
      /* create the DotLocal file as empty file */
      wcsncat (ntname, main_executable->modname, NT_MAX_PATH);
      wcsncat (ntname, L".local", NT_MAX_PATH);

      UNICODE_STRING fn;
      RtlInitUnicodeString (&fn, ntname);

      OBJECT_ATTRIBUTES oa;
      InitializeObjectAttributes (&oa, &fn, 0, NULL, NULL);
      HANDLE hlocal = NULL;
      NTSTATUS status;
      IO_STATUS_BLOCK iosb;
      status = NtCreateFile (&hlocal, GENERIC_WRITE | SYNCHRONIZE,
			     &oa, &iosb, NULL, FILE_ATTRIBUTE_NORMAL,
			     FILE_SHARE_READ | FILE_SHARE_WRITE,
			     FILE_CREATE,
			     FILE_NON_DIRECTORY_FILE
			     | FILE_SYNCHRONOUS_IO_NONALERT,
			     NULL, 0);
      如果 (NT_SUCCESS (status))
	CloseHandle (hlocal);
      否则 如果 (status != STATUS_OBJECT_NAME_COLLISION) /* already exists */
	success = 假;
      debug_printf ("%y = NtCreateFile (%p, %W)", status, hlocal, ntname);
    }

  如果 (success)
    {
      dll *d = &start;
      当 ((d = d->next))
	如果 (!d->create_forkable ())
	  d->nominate_forkable (NULL); /* never again */
      debug_printf ("hardlinks created");
    }

  返回 success;
}

静态 空
rmdirs_synchronized (WCHAR ntbuf[NT_MAX_PATH], 整数 depth, 整数 maxdepth,
		     PFILE_DIRECTORY_INFORMATION pfdi, ULONG fdisize)
{
  如果 (depth == maxdepth)
    {
      debug_printf ("sync on %W", ntbuf);
      /* calculate mutex name from path parts, using
	 full path name length to allocate mutex name buffer */
      WCHAR mutexname[wcslen (ntbuf)];
      mutexname[0] = L'\0';
      PWCHAR mutexnext = mutexname;

      /* mutex name is formed by dir names */
      整数 pathcount = 0;
      循环 (namepart 常量 *part = forkable_nameparts; part->text; ++part)
	如果 (part->mutex_from_dir)
	  ++pathcount;

      PWCHAR pathseps[pathcount];

      /* along the path separators split needed path parts */
      整数 i = pathcount;
      当 (--i >= 0)
	如果 ((pathseps[i] = wcsrchr (ntbuf, L'\\')))
	  *pathseps[i] = L'\0';
	否则
	  返回; /* something's wrong */

      /* build the mutex name from dir names */
      循环 (i = 0; i < pathcount; ++i)
	{
	  如果 (i > 0)
	    mutexnext = wcpcpy (mutexnext, MUTEXSEP);
	  mutexnext = wcpcpy (mutexnext, &pathseps[i][1]);
	  *pathseps[i] = L'\\'; /* restore full path */
	}

      HANDLE mutex = CreateMutexW (&sec_none_nih, TRUE, mutexname);
      DWORD lasterror = GetLastError ();
      debug_printf ("%p = CreateMutexW (%W): %E", mutex, mutexname);
      如果 (mutex)
	{
	  如果 (lasterror != ERROR_ALREADY_EXISTS)
	    {
	      debug_printf ("cleaning up for mutex %W", mutexname);
	      rmdirs (ntbuf);
	    }
	  BOOL bret = CloseHandle (mutex);
	  debug_printf ("%d = CloseHandle (%p, %W): %E",
			bret, mutex, mutexname);
	}
      返回;
    }

  IO_STATUS_BLOCK iosb;
  NTSTATUS status;

  HANDLE hdir = dll_list::ntopenfile (ntbuf, &status,
				 FILE_DIRECTORY_FILE |
				 (depth ? FILE_DELETE_ON_CLOSE : 0));
  如果 (hdir == INVALID_HANDLE_VALUE)
    返回;

  PWCHAR plast = ntbuf + wcslen (ntbuf);
  当 (NT_SUCCESS (status = NtQueryDirectoryFile (hdir,
						    NULL, NULL, NULL, &iosb,
						    pfdi, fdisize,
						    FileDirectoryInformation,
						    TRUE, NULL, FALSE)))
    如果 (pfdi->FileAttributes & FILE_ATTRIBUTE_DIRECTORY)
      {
	整数 namelen = pfdi->FileNameLength / 大小 (WCHAR);
	如果 (!wcsncmp (pfdi->FileName, L".", namelen) ||
	    !wcsncmp (pfdi->FileName, L"..", namelen))
	  继续;
	*plast = L'\\';
	wcsncpy (plast+1, pfdi->FileName, namelen);
	plast[1+namelen] = L'\0';
	rmdirs_synchronized (ntbuf, depth+1, maxdepth, pfdi, fdisize);
	*plast = L'\0';
      }
  如果 (status != STATUS_NO_MORE_FILES)
    debug_printf ("%y = NtQueryDirectoryFile (%p, io %y, info %d)",
		  status, hdir, iosb.Status, iosb.Information);
  CloseHandle (hdir);
}

/* Try to lock the mutex handle with almost no timeout, then close the
   mutex handle.  Locking before closing is to get the mutex closing
   promoted synchronously, otherways we might end up with no one
   succeeding in create-with-lock, which is the precondition
   to actually remove the hardlinks from the filesystem. */
布尔类型
dll_list::close_mutex ()
{
  如果 (!forkables_mutex || !*forkables_mutex_name)
    返回 假;

  HANDLE hmutex = forkables_mutex;
  forkables_mutex = NULL;

  布尔类型 locked = 假;
  DWORD ret = WaitForSingleObject (hmutex, 1);
  debug_printf ("%u = WFSO (%p, %W, 1)",
		ret, hmutex, forkables_mutex_name);
  开关 (ret)
    {
    情况 WAIT_OBJECT_0:
    情况 WAIT_ABANDONED:
      locked = 真;
      中断;
    情况 WAIT_TIMEOUT:
      中断;
    默认:
      system_printf ("error locking mutex %W: %E", forkables_mutex_name);
      中断;
    }
  BOOL bret = CloseHandle (hmutex);
  debug_printf ("%d = CloseHandle (%p, %W): %E",
		bret, hmutex, forkables_mutex_name);
  返回 locked;
}

/* Release the forkable hardlinks, and remove them if the
   mutex can be create-locked after locked-closing. */
空
dll_list::cleanup_forkables ()
{
  如果 (!forkables_supported ())
    返回;

  布尔类型 locked = close_mutex ();

  /* Start the removal below with current forkables dir,
     which is cleaned in denominate_forkables (). */
  PWCHAR buf = nt_max_path_buf ();
  PWCHAR pathsep = wcpncpy (buf, forkables_dirx_ntname, NT_MAX_PATH);
  buf[NT_MAX_PATH-1] = L'\0';

  denominate_forkables ();

  如果 (!locked)
    返回;

  /* drop last path separator */
  当 (--pathsep >= buf && *pathsep != L'\\');
  *pathsep = L'\0';

  try_remove_forkables (buf, pathsep - buf, NT_MAX_PATH);
}

空
dll_list::try_remove_forkables (PWCHAR dirbuf, size_t dirlen, size_t dirbufsize)
{
  /* Instead of just the current forkables, try to remove any forkables
     found, to ensure some cleanup even in situations like power-loss. */
  PWCHAR end = dirbuf + wcslen (dirbuf);
  整数 backcount = 0;
  循环 (namepart 常量 *part = forkable_nameparts; part->text; ++part)
    如果 (part->create_dir)
      {
	/* drop one path separator per create_dir */
	当 (--end >= dirbuf && *end != L'\\');
	如果 (end < dirbuf)
	  返回;
	*end = L'\0';
	++backcount;
      }

  /* reading one at a time to reduce stack pressure */
  结构体 {
    FILE_DIRECTORY_INFORMATION fdi;
    WCHAR buf[NAME_MAX];
  } fdibuf;
  rmdirs_synchronized (dirbuf, 0, backcount, &fdibuf.fdi, 大小 (fdibuf));
}

空
dll_list::denominate_forkables ()
{
  *forkables_dirx_ntname = L'\0';
  *forkables_mutex_name = L'\0';

  dll *d = &start;
  当 ((d = d->next))
    d->nominate_forkable (forkables_dirx_ntname);
}

/* Set or clear HANDLE_FLAG_INHERIT for all handles necessary
   to maintain forkables-hardlinks. */
空
dll_list::set_forkables_inheritance (布尔类型 inherit)
{
  DWORD mask = HANDLE_FLAG_INHERIT;
  DWORD flags = inherit ? HANDLE_FLAG_INHERIT : 0;

  如果 (forkables_mutex)
    SetHandleInformation (forkables_mutex, mask, flags);
}

/* create the forkable hardlinks, if necessary */
空
dll_list::request_forkables ()
{
  如果 (!forkables_supported ())
    返回;

  prepare_forkables_nomination ();

  update_forkables_needs ();

  set_forkables_inheritance (真);

  如果 (forkables_created)
    返回; /* nothing new to create */

  dll *d = &start;
  当 ((d = d->next))
    d->nominate_forkable (forkables_dirx_ntname);

  如果 (update_forkables ())
    forkables_created = 真;
}


空
dll_list::release_forkables ()
{
  如果 (!forkables_supported ())
    返回;

  set_forkables_inheritance (假);
}
