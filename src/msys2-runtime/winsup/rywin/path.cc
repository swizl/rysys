/* path.cc: path support.

  This file is part of Cygwin.

  This software is a copyrighted work licensed under the terms of the
  Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
  details. */

  /* This module's job is to
     - convert between POSIX and Win32 style filenames,
     - support the `mount' functionality,
     - support symlinks for files and directories

     Pathnames are handled as follows:

     - A \ or : in a path denotes a pure windows spec.
     - Paths beginning with // (or \\) are not translated (i.e. looked
       up in the mount table) and are assumed to be UNC path names.

     The goal in the above set of rules is to allow both POSIX and Win32
     flavors of pathnames without either interfering.  The rules are
     intended to be as close to a superset of both as possible.

     Note that you can have more than one path to a file.  The mount
     table is always prefered when translating Win32 paths to POSIX
     paths.  Win32 paths in mount table entries may be UNC paths or
     standard Win32 paths starting with <drive-letter>:

     Text vs Binary issues are not considered here in path style
     decisions, although the appropriate flags are retrieved and
     stored in various structures.

     Removing mounted filesystem support would simplify things greatly,
     but having it gives us a mechanism of treating disk that lives on a
     UNIX machine as having UNIX semantics [it allows one to edit a text
     file on that disk and not have cr's magically appear and perhaps
     break apps running on UNIX boxes].  It also useful to be able to
     layout a hierarchy without changing the underlying directories.

     The semantics of mounting file systems is not intended to precisely
     follow normal UNIX systems.

     Each DOS drive is defined to have a current directory.  Supporting
     this would complicate things so for now things are defined so that
     c: means c:\.
  */

/* This file includes both the XPG and GNU basename functions, with the
   former exported as "basename" for ABI compatibility but the latter
   declared as such for source compatibility with glibc.  This tells
   <string.h> not to declare the GNU variant in order to prevent a conflicting
   declaration error with the XPG variant implemented herein. */
#define basename basename
#include "winsup.h"
#include <w32api/winioctl.h>
#include <w32api/shlobj.h>
#include <sys/param.h>
#include <sys/cygwin.h>
#include <wctype.h>
#include <assert.h>
#include "cygerrno.h"
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#include "shared_info.h"
#include "tls_pbuf.h"
#include "environ.h"
#include "rywin_path_conv.h"
#undef basename

suffix_info stat_suffixes[] =
{
  suffix_info (""),
  suffix_info (".exe"),
  suffix_info (NULL)
};

类 symlink_info
{
  字符 contents[SYMLINK_MAX + 1];
  字符 *ext_here;
  布尔类型 _ext_tacked_on;
  size_t _path_len;
  无符号 _path_flags;
  无符号 _mount_flags;
  无符号 _pc_flags;	/* Relevant pathconv_arg flags from path_conv caller */
  DWORD _fileattr;
  布尔类型 _issymlink;
  整数 _error;
  dev_t _dev;
  __mode_t _mode;
公开:
  空 reset () {
    clear_content ();
    path_flags (0);
    issymlink (真);
    dev (FH_NADA);
    /* mount_flags is an incoming value set in path_conv */
  }
  整数 check (字符 *path, 常量 suffix_info *suffixes, fs_info &fs,
	     path_conv_handle &conv_hdl);
  整数 set (字符 *path);
  布尔类型 parse_device (常量 字符 *);
  整数 check_sysfile (HANDLE h);
  整数 check_shortcut (HANDLE h);
  整数 check_reparse_point (HANDLE h, 布尔类型 remote);
  整数 check_nfs_symlink (HANDLE h);
  整数 posixify (字符 *srcbuf);
  布尔类型 set_error (整数);

  布尔类型 has_ext () 常量 { 返回 ext_here && *ext_here; }
  字符 *ext () 常量 { 返回 ext_here; }
  布尔类型 ext_tacked_on () 常量 { 返回 _ext_tacked_on; }
  空 ext_tacked_on (布尔类型 _neto) { _ext_tacked_on = _neto; }
  常量 字符 *content () 常量 { 返回 contents; }
  空 clear_content () { contents[0] = '\0'; }
  size_t path_len () 常量 { 返回 _path_len; }
  空 path_len (size_t _pl) { _path_len = _pl; }
  无符号 path_flags () 常量 { 返回 _path_flags; }
  空 path_flags (无符号 _pflags) { _path_flags = _pflags; }
  无符号 mount_flags () 常量 { 返回 _mount_flags; }
  空 mount_flags (无符号 _mflags) { _mount_flags = _mflags; }
  无符号 pc_flags () 常量 { 返回 _pc_flags; }
  空 pc_flags (无符号 _pflags) { _pc_flags = _pflags; }
  无符号 fileattr () 常量 { 返回 _fileattr; }
  空 fileattr (无符号 _fflags) { _fileattr = _fflags; }
  布尔类型 issymlink () 常量 { 返回 _issymlink; }
  空 issymlink (布尔类型 _is) { _issymlink = _is; }
  整数 error () 常量 { 返回 _error; }
  空 error (整数 _err) { _error = _err; }
  布尔类型 isdevice () 常量 { 返回 _dev != FH_NADA; }
  dev_t dev () 常量 { 返回 _dev; }
  空 dev (dev_t _ndev) { _dev = _ndev; }
  __mode_t mode () 常量 { 返回 _mode; }
  空 mode (__mode_t _nmode) { _mode = _nmode; }
};

SRWLOCK NO_COPY cwdstuff::cwd_lock;

静态 常量 GUID GUID_shortcut
			= { 0x00021401L, 0, 0, {0xc0, 0, 0, 0, 0, 0, 0, 0x46}};

枚举
{
  WSH_FLAG_IDLIST = 0x01,	/* Contains an ITEMIDLIST. */
  WSH_FLAG_FILE = 0x02,		/* Contains a file locator element. */
  WSH_FLAG_DESC = 0x04,		/* Contains a description. */
  WSH_FLAG_RELPATH = 0x08,	/* Contains a relative path. */
  WSH_FLAG_WD = 0x10,		/* Contains a working dir. */
  WSH_FLAG_CMDLINE = 0x20,	/* Contains command line args. */
  WSH_FLAG_ICON = 0x40		/* Contains a custom icon. */
};

结构体 win_shortcut_hdr
{
  DWORD size;		/* Header size in bytes.  Must contain 0x4c. */
  GUID magic;		/* GUID of shortcut files. */
  DWORD flags;	/* Content flags.  See above. */

  /* The next fields from attr to icon_no are always set to 0 in Cygwin
     and U/Win shortcuts. */
  DWORD attr;	/* Target file attributes. */
  FILETIME ctime;	/* These filetime items are never touched by the */
  FILETIME mtime;	/* system, apparently. Values don't matter. */
  FILETIME atime;
  DWORD filesize;	/* Target filesize. */
  DWORD icon_no;	/* Icon number. */

  DWORD run;		/* Values defined in winuser.h. Use SW_NORMAL. */
  DWORD hotkey;	/* Hotkey value. Set to 0.  */
  DWORD dummy[2];	/* Future extension probably. Always 0. */
};

/* Return non-zero if PATH1 is a prefix of PATH2.
   Both are assumed to be of the same path style and / vs \ usage.
   Neither may be "".
   LEN1 = strlen (PATH1).  It's passed because often it's already known.

   Examples:
   /foo/ is a prefix of /foo  <-- may seem odd, but desired
   /foo is a prefix of /foo/
   / is a prefix of /foo/bar
   / is not a prefix of foo/bar
   foo/ is a prefix foo/bar
   /foo is not a prefix of /foobar
*/

整数
path_prefix_p (常量 字符 *path1, 常量 字符 *path2, 整数 len1,
	       布尔类型 caseinsensitive)
{
  /* Handle case where PATH1 has trailing '/' and when it doesn't.  */
  如果 (len1 > 0 && isdirsep (path1[len1 - 1]))
    len1--;

  如果 (len1 == 0)
    返回 isdirsep (path2[0]) && !isdirsep (path2[1]);

  如果 (isdirsep (path2[len1]) || path2[len1] == 0 || path1[len1 - 1] == ':')
    返回 caseinsensitive ? strncasematch (path1, path2, len1)
			   : !strncmp (path1, path2, len1);

  返回 0;
}

/* Return non-zero if paths match in first len chars.
   Check is dependent of the case sensitivity setting. */
整数
pathnmatch (常量 字符 *path1, 常量 字符 *path2, 整数 len, 布尔类型 caseinsensitive)
{
  返回 caseinsensitive
	 ? strncasematch (path1, path2, len) : !strncmp (path1, path2, len);
}

/* Return non-zero if paths match. Check is dependent of the case
   sensitivity setting. */
整数
pathmatch (常量 字符 *path1, 常量 字符 *path2, 布尔类型 caseinsensitive)
{
  返回 caseinsensitive
	 ? strcasematch (path1, path2) : !strcmp (path1, path2);
}

/* TODO: This function is used in mkdir and rmdir to generate correct
   error messages in case of paths ending in /. or /.. components.
   Right now, normalize_posix_path will just normalize
   those components away, which changes the semantics.  */
布尔类型
has_dot_last_component (常量 字符 *dir, 布尔类型 test_dot_dot)
{
  /* SUSv3: . and .. are not allowed as last components in various system
     calls.  Don't test for backslash path separator since that's a Win32
     path following Win32 rules. */
  常量 字符 *last_comp = strchr (dir, '\0');

  如果 (last_comp == dir)
    返回 假;	/* Empty string.  Probably shouldn't happen here? */

  /* Detect run of trailing slashes */
  当 (last_comp > dir && *--last_comp == '/')
    继续;

  /* Detect just a run of slashes or a path that does not end with a slash. */
  如果 (*last_comp != '.')
    返回 假;

  /* We know we have a trailing dot here.  Check that it really is a standalone "."
     path component by checking that it is at the beginning of the string or is
     preceded by a "/" */
  如果 (last_comp == dir || *--last_comp == '/')
    返回 真;

  /* If we're not checking for '..' we're done.  Ditto if we're now pointing to
     a non-dot. */
  如果 (!test_dot_dot || *last_comp != '.')
    返回 假;		/* either not testing for .. or this was not '..' */

  /* Repeat previous test for standalone or path component. */
  返回 last_comp == dir || last_comp[-1] == '/';
}

/* Normalize a POSIX path.
   All duplicate /'s, except for 2 leading /'s, are deleted.
   The result is 0 for success, or an errno error value.  */

整数
normalize_posix_path (常量 字符 *src, 字符 *dst, 字符 *&tail)
{
  常量 字符 *in_src = src;
  字符 *dst_start = dst;
  布尔类型 check_parent = 假;
  syscall_printf ("src %s", src);

  如果 ((isdrive (src) && isdirsep (src[2])) || *src == '\\')
    跳转 win32_path;

  tail = dst;
  如果 (!isslash (src[0]))
    {
      如果 (!cygheap->cwd.get (dst))
	返回 get_errno ();
      tail = strchr (tail, '\0');
      如果 (isslash (dst[0]) && isslash (dst[1]))
	++dst_start;
      如果 (*src == '.')
	{
	  如果 (tail == dst_start + 1 && *dst_start == '/')
	     tail--;
	  跳转 sawdot;
	}
      如果 (tail > dst && !isslash (tail[-1]))
	*tail++ = '/';
    }
  /* Two leading /'s?  If so, preserve them.  */
  否则 如果 (isslash (src[1]) && !isslash (src[2]))
    {
      *tail++ = *src++;
      ++dst_start;
    }

  当 (*src)
    {
      如果 (*src == '\\')
	跳转 win32_path;
      /* Strip runs of /'s.  */
      如果 (!isslash (*src))
	*tail++ = *src++;
      否则
	{
	  check_parent = 真;
	  当 (*++src)
	    {
	      如果 (isslash (*src))
		继续;

	      如果 (*src != '.')
		中断;

	    sawdot:
	      如果 (src[1] != '.')
		{
		  如果 (!src[1])
		    {
		      *tail++ = '/';
		      跳转 done;
		    }
		  如果 (!isslash (src[1]))
		    中断;
		}
	      否则 如果 (src[2] && !isslash (src[2]))
		中断;
	      否则
		{
		  /* According to POSIX semantics all elements of path must
		     exist.  To follow it, we must validate our path before
		     removing the trailing component.  Check_parent is needed
		     for performance optimization, in order not to verify paths
		     which are already verified. For example this prevents
		     double check in case of foo/bar/../.. */
		  如果 (check_parent)
		    {
		      如果 (tail > dst_start) /* Don't check for / or // dir. */
			{
			  *tail = 0;
			  debug_printf ("checking %s before '..'", dst);
			  /* In conjunction with native and NFS symlinks,
			     this call can result in a recursion which eats
			     up our tmp_pathbuf buffers.  This in turn results
			     in a api_fatal call.  To avoid that, we're
			     checking our remaining buffers and return an
			     error code instead.  Note that this only happens
			     if the path contains 15 or more relative native/NFS
			     symlinks with a ".." in the target path. */
			  tmp_pathbuf tp;
			  如果 (!tp.check_usage (4, 3))
			    返回 ELOOP;
			  path_conv head (dst, PC_SYM_FOLLOW | PC_POSIX);
			  如果 (!head.exists ())
			    返回 ENOENT;
			  如果 (!head.isdir ())
			    返回 ENOTDIR;
			  /* At this point, dst is a normalized path.  If the
			     normalized path created by path_conv does not
			     match the normalized path we're just testing, then
			     the path in dst contains native symlinks.  If we
			     just plunge along, removing the previous path
			     component, we may end up removing a symlink from
			     the path and the resulting path will be invalid.
			     So we replace dst with what we found in head
			     instead.  All the work replacing symlinks has been
			     done in that path anyway, so why repeat it? */
			  tail = stpcpy (dst, head.get_posix ());
			}
		      check_parent = 假;
		    }
		  当 (tail > dst_start && !isslash (*--tail))
		    继续;
		  src++;
		}
	    }

	  *tail++ = '/';
	}
	如果 ((tail - dst) >= NT_MAX_PATH)
	  {
	    debug_printf ("ENAMETOOLONG = normalize_posix_path (%s)", src);
	    返回 ENAMETOOLONG;
	  }
    }

done:
  *tail = '\0';

  debug_printf ("%s = normalize_posix_path (%s)", dst, in_src);
  返回 0;

win32_path:
  整数 err = normalize_win32_path (in_src, dst, tail);
  如果 (!err)
    循环 (字符 *p = dst; (p = strchr (p, '\\')); p++)
      *p = '/';
  返回 err ?: -1;
}

内联 空
path_conv::add_ext_from_sym (symlink_info &sym)
{
  如果 (sym.has_ext ())
    {
      suffix = path + sym.path_len ();
      如果 (sym.ext_tacked_on ())
	strcpy ((字符 *) suffix, sym.ext ());
    }
}

静态 空 mkrelpath (字符 *dst, 布尔类型 caseinsensitive);

静态 空
mkrelpath (字符 *path, 布尔类型 caseinsensitive)
{
  tmp_pathbuf tp;
  字符 *cwd_win32 = tp.c_get ();
  如果 (!cygheap->cwd.get (cwd_win32, 0))
    返回;

  无符号 cwdlen = strlen (cwd_win32);
  如果 (!path_prefix_p (cwd_win32, path, cwdlen, caseinsensitive))
    返回;

  size_t n = strlen (path);
  如果 (n < cwdlen)
    返回;

  字符 *tail = path;
  如果 (n == cwdlen)
    tail += cwdlen;
  否则
    tail += isdirsep (cwd_win32[cwdlen - 1]) ? cwdlen : cwdlen + 1;

  memmove (path, tail, strlen (tail) + 1);
  如果 (!*path)
    strcpy (path, ".");
}

空
path_conv::set_posix (常量 字符 *path_copy)
{
  如果 (path_copy)
    {
      size_t n = strlen (path_copy) + 1;
      字符 *p = (字符 *) crealloc_abort ((空 *) posix_path, n);
      posix_path = (常量 字符 *) memcpy (p, path_copy, n);
    }
}

静态 内联 空
str2uni_cat (UNICODE_STRING &tgt, 常量 字符 *srcstr)
{
  整数 len = sys_mbstowcs (tgt.Buffer + tgt.Length / 大小 (WCHAR),
			  (tgt.MaximumLength - tgt.Length) / 大小 (WCHAR),
			  srcstr);
  如果 (len)
    tgt.Length += (len - 1) * 大小 (WCHAR);
}

PUNICODE_STRING
get_nt_native_path (常量 字符 *path, UNICODE_STRING& upath, 布尔类型 dos)
{
  upath.Length = 0;
  如果 (path[0] == '/')		/* special path w/o NT path representation. */
    str2uni_cat (upath, path);
  否则 如果 (path[0] != '\\')	/* X:\...  or relative path. */
    {
      如果 (path[1] == ':')	/* X:\... */
	{
	  RtlAppendUnicodeStringToString (&upath, &ro_u_natp);
	  str2uni_cat (upath, path);
	  /* The drive letter must be upper case. */
	  upath.Buffer[4] = towupper (upath.Buffer[4]);
	  transform_chars (&upath, 7);
	}
      否则			/* relative path */
	{
	  str2uni_cat (upath, path);
	  transform_chars (&upath, 0);
	}
    }
  否则 如果 (path[1] != '\\')	/* \Device\... */
    str2uni_cat (upath, path);
  否则 如果 ((path[2] != '.' && path[2] != '?')
	   || path[3] != '\\')	/* \\server\share\... */
    {
      RtlAppendUnicodeStringToString (&upath, &ro_u_uncp);
      str2uni_cat (upath, path + 2);
      transform_chars (&upath, 8);
    }
  否则				/* \\.\device or \\?\foo */
    {
      RtlAppendUnicodeStringToString (&upath, &ro_u_natp);
      str2uni_cat (upath, path + 4);
    }
  如果 (dos)
    {
      /* Unfortunately we can't just use transform_chars with the tfx_rev_chars
	 table since only leading and trailing spaces and dots are affected.
	 So we step to every backslash and fix surrounding dots and spaces.
	 That makes these broken filesystems a bit slower, but, hey. */
      PWCHAR cp = upath.Buffer + 7;
      PWCHAR cend = upath.Buffer + upath.Length / 大小 (WCHAR);
      当 (++cp < cend)
	如果 (*cp == L'\\')
	  {
	    PWCHAR ccp = cp - 1;
	    当 (*ccp == L'.' || *ccp == L' ')
	      *ccp-- |= 0xf000;
	    当 (cp[1] == L' ')
	      *++cp |= 0xf000;
	  }
      当 (*--cp == L'.' || *cp == L' ')
	*cp |= 0xf000;
    }
  返回 &upath;
}

/* Handle with extrem care!  Only used in a certain instance in try_to_bin.
   Every other usage needs a careful check. */
空
path_conv::set_nt_native_path (PUNICODE_STRING new_path)
{
  wide_path = (PWCHAR) crealloc_abort (wide_path, new_path->MaximumLength);
  memcpy (wide_path, new_path->Buffer, new_path->Length);
  uni_path.Length = new_path->Length;
  uni_path.MaximumLength = new_path->MaximumLength;
  uni_path.Buffer = wide_path;
}

/* If suffix is not NULL, append the suffix string verbatim.
   This is used by fhandler_mqueue::mq_open to append an NTFS stream suffix. */
PUNICODE_STRING
path_conv::get_nt_native_path (PUNICODE_STRING suffix)
{
  PUNICODE_STRING res;
  如果 (wide_path)
    res = &uni_path;
  否则 如果 (!path)
    res = NULL;
  否则
    {
      uni_path.Length = 0;
      uni_path.MaximumLength = (strlen (path) + 10) * 大小 (WCHAR);
      如果 (suffix)
	uni_path.MaximumLength += suffix->Length;
      wide_path = (PWCHAR) cmalloc_abort (HEAP_STR, uni_path.MaximumLength);
      uni_path.Buffer = wide_path;
      ::get_nt_native_path (path, uni_path, has_dos_filenames_only ());
      如果 (suffix)
	RtlAppendUnicodeStringToString (&uni_path, suffix);
      res = &uni_path;
    }
  返回 res;
}

PWCHAR
path_conv::get_wide_win32_path (PWCHAR wc)
{
  get_nt_native_path ();
  如果 (!wide_path)
    返回 NULL;
  wcpcpy (wc, wide_path);
  如果 (wc[1] == L'?')
    wc[1] = L'\\';
  返回 wc;
}

静态 DWORD
getfileattr (常量 字符 *path, 布尔类型 caseinsensitive) /* path has to be always absolute. */
{
  tmp_pathbuf tp;
  UNICODE_STRING upath;
  OBJECT_ATTRIBUTES attr;
  FILE_BASIC_INFORMATION fbi;
  NTSTATUS status;
  IO_STATUS_BLOCK io;

  tp.u_get (&upath);
  InitializeObjectAttributes (&attr, &upath,
			      caseinsensitive ? OBJ_CASE_INSENSITIVE : 0,
			      NULL, NULL);
  get_nt_native_path (path, upath, 假);

  status = NtQueryAttributesFile (&attr, &fbi);
  如果 (NT_SUCCESS (status))
    返回 fbi.FileAttributes;

  如果 (status != STATUS_OBJECT_NAME_NOT_FOUND
      && status != STATUS_NO_SUCH_FILE) /* File not found on 9x share */
    {
      /* File exists but access denied.  Try to get attribute through
	 directory query. */
      UNICODE_STRING dirname, basename;
      HANDLE dir;
      FILE_BOTH_DIR_INFORMATION fdi;

      RtlSplitUnicodePath (&upath, &dirname, &basename);
      InitializeObjectAttributes (&attr, &dirname,
				  caseinsensitive ? OBJ_CASE_INSENSITIVE : 0,
				  NULL, NULL);
      status = NtOpenFile (&dir, SYNCHRONIZE | FILE_LIST_DIRECTORY,
			   &attr, &io, FILE_SHARE_VALID_FLAGS,
			   FILE_SYNCHRONOUS_IO_NONALERT
			   | FILE_OPEN_FOR_BACKUP_INTENT
			   | FILE_DIRECTORY_FILE);
      如果 (NT_SUCCESS (status))
	{
	  status = NtQueryDirectoryFile (dir, NULL, NULL, 0, &io,
					 &fdi, 大小 fdi,
					 FileBothDirectoryInformation,
					 TRUE, &basename, TRUE);
	  NtClose (dir);
	  如果 (NT_SUCCESS (status) || status == STATUS_BUFFER_OVERFLOW)
	    返回 fdi.FileAttributes;
	}
    }
  SetLastError (RtlNtStatusToDosError (status));
  返回 INVALID_FILE_ATTRIBUTES;
}

/* Convert an arbitrary path SRC to a pure Win32 path, suitable for
   passing to Win32 API routines.

   If an error occurs, `error' is set to the errno value.
   Otherwise it is set to 0.

   follow_mode values:
	SYMLINK_FOLLOW	    - convert to PATH symlink points to
	SYMLINK_NOFOLLOW    - convert to PATH of symlink itself
	SYMLINK_IGNORE	    - do not check PATH for symlinks
	SYMLINK_CONTENTS    - just return symlink contents
*/

/* TODO: This implementation is only preliminary.  For internal
   purposes it's necessary to have a path_conv::check function which
   takes a UNICODE_STRING src path, otherwise we waste a lot of time
   for converting back and forth.  The below implementation does
   realy nothing but converting to char *, until path_conv handles
   wide-char paths directly. */
空
path_conv::check (常量 UNICODE_STRING *src, 无符号 opt,
		  常量 suffix_info *suffixes)
{
  tmp_pathbuf tp;
  字符 *path = tp.c_get ();

  user_shared->warned_msdos = 真;
  sys_wcstombs (path, NT_MAX_PATH, src->Buffer, src->Length / 大小 (WCHAR));
  path_conv::check (path, opt, suffixes);
}

空
path_conv::check (常量 字符 *src, 无符号 opt,
		  常量 suffix_info *suffixes)
{
  /* The tmp_buf array is used when expanding symlinks.  It is NT_MAX_PATH * 2
     in length so that we can hold the expanded symlink plus a trailer.  */
  tmp_pathbuf tp;
  字符 *path_copy = tp.c_get ();
  字符 *pathbuf = tp.c_get ();
  字符 *tmp_buf = tp.t_get ();
  字符 *THIS_path = tp.c_get ();
  symlink_info sym;
  布尔类型 need_directory = 0;
  布尔类型 add_ext = 假;
  布尔类型 is_relpath;
  字符 *tail, *path_end;
  virt_fileid () = -1;

#if 0
  静态 path_conv last_path_conv;
  静态 字符 last_src[CYG_MAX_PATH];

  如果 (*last_src && strcmp (last_src, src) == 0)
    {
      *这个 = last_path_conv;
      返回;
    }
#endif

  __try
    {
      整数 loop = 0;
      mount_flags = 0;
      path_flags = 0;
      suffix = NULL;
      fileattr = INVALID_FILE_ATTRIBUTES;
      caseinsensitive = OBJ_CASE_INSENSITIVE;
      如果 (wide_path)
	cfree (wide_path);
      wide_path = NULL;
      如果 (path)
	{
	  cfree (modifiable_path ());
	  path = NULL;
	}
      close_conv_handle ();
      fs.clear ();
      如果 (posix_path)
	{
	  cfree ((空 *) posix_path);
	  posix_path = NULL;
	}
      整数 component = 0;		// Number of translated components

      如果 (!(opt & PC_NULLEMPTY))
	error = 0;
      否则 如果 (!*src)
	{
	  error = ENOENT;
	  返回;
	}

      布尔类型 is_msdos = 假;
      /* This loop handles symlink expansion.  */
      循环 (;;)
	{
	  is_relpath = !isabspath (src);
	  error = normalize_posix_path (src, path_copy, tail);
	  如果 (error > 0)
	    返回;
	  如果 (error < 0)
	    {
	      如果 (component == 0)
		is_msdos = 真;
	      error = 0;
	    }

	  /* Detect if the user was looking for a directory.  We have to strip
	     the trailing slash initially while trying to add extensions but
	     take it into account during processing */
	  如果 (tail > path_copy + 2 && isslash (tail[-1]))
	    {
	      need_directory = 1;
	      *--tail = '\0';
	    }
	  /* Special case for "/" must set need_directory, without removing
	     trailing slash */
	  否则 如果 (tail == path_copy + 1 && isslash (tail[-1]))
	    {
	      need_directory = 1;
	    }
	  path_end = tail;

	  /* Scan path_copy from right to left looking either for a symlink
	     or an actual existing file.  If an existing file is found, just
	     return.  If a symlink is found, exit the for loop.
	     Also: be careful to preserve the errno returned from
	     symlink.check as the caller may need it. */
	  /* FIXME: Do we have to worry about multiple \'s here? */
	  component = 0;		// Number of translated components
	  sym.clear_content ();
	  sym.path_flags (0);

	  整数 symlen = 0;

	  /* Make sure to check certain flags on last component only. */
	  循环 (无符号 pc_flags = opt & (PC_NO_ACCESS_CHECK | PC_KEEP_HANDLE
					 | PC_SYM_FOLLOW | PC_SYM_NOFOLLOW_REP);
	       ;
	       pc_flags = opt & (PC_SYM_FOLLOW | PC_SYM_NOFOLLOW_REP))
	    {
	      常量 suffix_info *suff;
	      字符 *full_path;

	      /* Don't allow symlink.check to set anything in the path_conv
		 class if we're working on an inner component of the path */
	      如果 (component)
		{
		  suff = NULL;
		  full_path = pathbuf;
		}
	      否则
		{
		  suff = suffixes;
		  full_path = THIS_path;
		}

    retry_fs_via_processfd:

	      /* Convert to native path spec sans symbolic link info. */
	      无符号 mnt_flags;
	      error = mount_table->conv_to_win32_path (path_copy, full_path,
						       dev,
						       &mnt_flags);

	      如果 (error)
		返回;

	      sym.pc_flags (pc_flags);
	      sym.mount_flags (mnt_flags);

	      如果 (!dev.exists ())
		{
		  error = ENXIO;
		  返回;
		}

	      如果 (iscygdrive_dev (dev))
		{
		  如果 (!component)
		    fileattr = FILE_ATTRIBUTE_DIRECTORY
			       | FILE_ATTRIBUTE_READONLY;
		  否则
		    {
		      fileattr = getfileattr (THIS_path,
					    sym.mount_flags () & MOUNT_NOPOSIX);
		      dev = FH_FS;
		    }
		  跳转 out;
		}
	      否则 如果 (isdev_dev (dev))
		{
		  /* Make sure that the path handling goes on as with FH_FS. */
		}
	      否则 如果 (isvirtual_dev (dev))
		{
		  /* FIXME: Calling build_fhandler here is not the right way to
			    handle this. */
		  fhandler_virtual *fh = (fhandler_virtual *)
					 build_fh_dev (dev, path_copy);
		  virtual_ftype_t file_type;
		  如果 (!fh)
		    file_type = virt_none;
		  否则
		    {
		      file_type = fh->exists ();
		      virt_fileid () = fh->fileid ();
		      如果 (file_type == virt_symlink
			  || file_type == virt_fdsymlink)
			{
			  fh->fill_filebuf ();
			  symlen = sym.set (fh->get_filebuf ());
			}
		      否则 如果 (file_type == virt_fsdir && dev == FH_PROCESSFD)
			{
			  /* FIXME: This is YA bad hack to workaround that
			     we're checking for isvirtual_dev at this point.
			     This should only happen if the file is actually
			     a virtual file, and NOT already if the preceeding
			     path components constitute a virtual file.

			     Anyway, what we do here is this:  If the descriptor
			     symlink points to a dir, and if there are trailing
			     path components, it's actually pointing somewhere
			     else.  The format_process_fd function returns the
			     full path, resolved symlink plus trailing path
			     components, in its filebuf.  This is a POSIX path
			     we know nothing about, so we have to convert it to
			     native again, calling conv_to_win32_path.  Since
			     basically nothing happened yet, just copy it over
			     into full_path and jump back to the
			     conv_to_win32_path call.  What a mess. */
			  stpcpy (path_copy, fh->get_filebuf ());
			  删除 fh;
			  跳转 retry_fs_via_processfd;
			}
		      否则 如果 (file_type == virt_none && dev == FH_PROCESSFD)
			{
			  error = get_errno ();
			  如果 (error)
			    {
			      删除 fh;
			      返回;
			    }
			}
		      删除 fh;
		    }
		  开关 (file_type)
		    {
		      情况 virt_directory:
		      情况 virt_rootdir:
			如果 (component == 0)
			  fileattr = FILE_ATTRIBUTE_DIRECTORY;
			中断;
		      情况 virt_file:
			如果 (component == 0)
			  fileattr = 0;
			中断;
		      情况 virt_fdsymlink:
			/* Allow open/linkat to do the right thing. */
			如果 (opt & PC_SYM_NOFOLLOW_PROCFD)
			  {
			    opt &= ~PC_SYM_FOLLOW;
			    sym.path_flags (sym.path_flags ()
					    | PATH_RESOLVE_PROCFD);
			  }
			fallthrough;
		      情况 virt_symlink:
			跳转 is_virtual_symlink;
		      情况 virt_pipe:
			如果 (component == 0)
			  {
			    fileattr = 0;
			    dev.parse (FH_PIPE);
			  }
			中断;
		      情况 virt_socket:
			如果 (component == 0)
			  {
			    fileattr = 0;
			    dev.parse (FH_SOCKET);
			  }
			中断;
		      情况 virt_fsdir:
		      情况 virt_fsfile:
			/* Access to real file or directory via block device
			   entry in /proc/sys.  Convert to real file and go with
			   the flow. */
			dev.parse (FH_FS);
			跳转 is_fs_via_procsys;
		      情况 virt_blk:
			/* Block special device.  Convert to a /dev/sd* like
			   block device unless the trailing slash has been
			   requested.  In this case, the target is the root
			   directory of the filesystem on this block device.
			   So we convert this to a real file and attach the
			   backslash. */
			如果 (component == 0)
			  {
			    fileattr = FILE_ATTRIBUTE_DEVICE;
			    如果 (!need_directory)
			      /* Use a /dev/sd* device number > /dev/sddx.
				 FIXME: Define a new major DEV_ice number. */
			      dev.parse (DEV_SD_HIGHPART_END, 9999);
			    否则
			      {
				dev.parse (FH_FS);
				strcat (full_path, "\\");
				fileattr |= FILE_ATTRIBUTE_DIRECTORY;
			      }
			    跳转 out;
			  }
			中断;
		      情况 virt_chr:
			如果 (component == 0)
			  fileattr = FILE_ATTRIBUTE_DEVICE;
			中断;
		      默认:
			如果 (component == 0)
			  fileattr = INVALID_FILE_ATTRIBUTES;
			跳转 virtual_component_retry;
		    }
		  如果 (component == 0 || dev != FH_NETDRIVE)
		    mount_flags |= MOUNT_RO;
		  跳转 out;
		}
	      /* devn should not be a device.  If it is, then stop parsing. */
	      否则 如果 (dev != FH_FS)
		{
		  fileattr = 0;
		  mount_flags = sym.mount_flags ();
		  如果 (component)
		    {
		      error = ENOTDIR;
		      返回;
		    }
		  跳转 out;		/* Found a device.  Stop parsing. */
		}

	      /* If path is only a drivename, Windows interprets it as the
		 current working directory on this drive instead of the root
		 dir which is what we want. So we need the trailing backslash
		 in this case. */
	      如果 (full_path[0] && full_path[1] == ':' && full_path[2] == '\0')
		{
		  full_path[2] = '\\';
		  full_path[3] = '\0';
		}

	      /* If the incoming path was given in DOS notation, always treat
		 it as caseinsensitive,noacl path.  This must be set before
		 calling sym.check, otherwise the path is potentially treated
		 casesensitive. */
	      如果 (is_msdos)
		sym.mount_flags (sym.mount_flags ()
				 | MOUNT_NOPOSIX | MOUNT_NOACL);

    is_fs_via_procsys:

	      symlen = sym.check (full_path, suff, fs, conv_handle);

    is_virtual_symlink:

	      如果 (sym.isdevice ())
		{
		  如果 (component)
		    {
		      error = ENOTDIR;
		      返回;
		    }
		  dev.parse (sym.dev ());
		  dev.setfs (1);
		  dev.mode (sym.mode ());
		  fileattr = sym.fileattr ();
		  跳转 out;
		}

	      如果 (sym.path_flags () & PATH_SOCKET)
		{
		  如果 (component)
		    {
		      error = ENOTDIR;
		      返回;
		    }
		  fileattr = sym.fileattr ();
#ifdef __WITH_AF_UNIX
		  dev.parse ((sym.path_flags () & PATH_REP) ? FH_UNIX : FH_LOCAL);
#else
		  dev.parse (FH_LOCAL);
#endif /* __WITH_AF_UNIX */
		  dev.setfs (1);
		  mount_flags = sym.mount_flags ();
		  path_flags = sym.path_flags ();
		  跳转 out;
		}

	      如果 (!component)
		{
		  /* Make sure that /dev always exists. */
		  fileattr = isdev_dev (dev) ? FILE_ATTRIBUTE_DIRECTORY
					     : sym.fileattr ();
		  mount_flags = sym.mount_flags ();
		  path_flags = sym.path_flags ();
		}
	      否则 如果 (isdev_dev (dev))
		{
		  /* If we're looking for a non-existing file below /dev,
		     make sure that the device type is converted to FH_FS, so
		     that subsequent code handles the file correctly.  Unless
		     /dev itself doesn't exist on disk.  In that case /dev
		     is handled as virtual filesystem, and virtual filesystems
		     are read-only.  The PC_KEEP_HANDLE check allows to check
		     for a call from an informational system call.  In that
		     case we just stick to ENOENT, and the device type doesn't
		     matter anyway. */
		  如果 (sym.error () == ENOENT && !(opt & PC_KEEP_HANDLE))
		    sym.error (EROFS);
		  否则
		    dev = FH_FS;
		}

	      /* If symlink.check found an existing non-symlink file, then
		 it sets the appropriate flag.  It also sets any suffix found
		 into `ext_here'. */
	      如果 (!sym.issymlink ()
		  && sym.fileattr () != INVALID_FILE_ATTRIBUTES)
		{
		  error = sym.error ();
		  如果 (component == 0)
		    add_ext = 真;
		  否则 如果 (!(sym.fileattr () & FILE_ATTRIBUTE_DIRECTORY))
		    {
		      error = ENOTDIR;
		      跳转 out;
		    }
		  跳转 out;	// file found
		}
	      /* Found a symlink if symlen > 0 or short-circuited a native
		 symlink or junction point if symlen < 0.
		 If symlen > 0 and component == 0, then the src path itself
		 was a symlink.  If !follow_mode then we're done.  Otherwise
		 we have to insert the path found into the full path that we
		 are building and perform all of these operations again on the
		 newly derived path. */
	      否则 如果 (symlen)
		{
		  /* if symlen is negativ, the actual native symlink or
		      junction point is an inner path component.  Just fix up
		      symlen to be positive and don't try any PC_SYM_FOLLOW
		      handling. */
		  如果 (symlen < 0)
		    symlen = -symlen;
		  否则 如果 (component == 0
			   && (!(opt & PC_SYM_FOLLOW)
			       || (is_winapi_reparse_point ()
				   && (opt & PC_SYM_NOFOLLOW_REP))))
		    {
		      /* Usually a trailing slash requires to follow a symlink,
			 even with PC_SYM_NOFOLLOW.  The reason is that "foo/"
			 is equivalent to "foo/." so the symlink is in fact not
			 the last path component.

			 PC_SYM_NOFOLLOW_DIR is used to indicate that the
			 last path component is the target symlink and the
			 trailing slash is supposed to be ignored. */
		      如果 (!need_directory || (opt & PC_SYM_NOFOLLOW_DIR))
			{
			  /* last component of path is a symlink. */
			  set_symlink (symlen);
			  /* make sure not to set errno to ENOTDIR. */
			  need_directory = 0;
			  如果 (opt & PC_SYM_CONTENTS)
			    {
			      strcpy (THIS_path, sym.content ());
			      跳转 out;
			    }
			  add_ext = 真;
			  跳转 out;
			}
		    }
		  /* Following a symlink we can't trust the collected
		     filesystem information any longer. */
		  fs.clear ();
		  /* Close handle, if we have any.  Otherwise we're collecting
		     handles while following symlinks. */
		  conv_handle.close ();
		  中断;
		}
	      否则 如果 (sym.error () && sym.error () != ENOENT)
		{
		  error = sym.error ();
		  跳转 out;
		}
	      /* No existing file found. */

    virtual_component_retry:
	      /* Find the new "tail" of the path, e.g. in '/for/bar/baz',
		 /baz is the tail. */
	      如果 (tail != path_end)
		*tail = '/';
	      当 (--tail > path_copy + 1 && *tail != '/') {}
	      /* Exit loop if there is no tail or we are at the
		 beginning of a UNC path */
	      如果 (tail <= path_copy + 1)
		跳转 out;	// all done

	      /* Haven't found an existing pathname component yet.
		 Pinch off the tail and try again. */
	      *tail = '\0';
	      component++;
	    }

	  /* Arrive here if above loop detected a symlink. */
	  如果 (++loop > SYMLOOP_MAX)
	    {
	      error = ELOOP;   // Eep.
	      返回;
	    }

	  /* Place the link content, possibly with head and/or tail,
	     in tmp_buf */

	  字符 *headptr;
	  如果 (isabspath (sym.content ()))
	    headptr = tmp_buf;	/* absolute path */
	  否则
	    {
	      /* Copy the first part of the path (with ending /) and point to
		 the end. */
	      字符 *prevtail = tail;
	      当 (--prevtail > path_copy  && *prevtail != '/') {}
	      整数 headlen = prevtail - path_copy + 1;;
	      memcpy (tmp_buf, path_copy, headlen);
	      headptr = &tmp_buf[headlen];
	    }

	  /* Make sure there is enough space */
	  如果 (headptr + symlen >= tmp_buf + (2 * NT_MAX_PATH))
	    {
	    too_long:
	      error = ENAMETOOLONG;
	      set_path ("::ENAMETOOLONG::");
	      返回;
	    }

	 /* Copy the symlink contents to the end of tmp_buf.
	    Convert slashes. */
	  循环 (常量 字符 *p = sym.content (); *p; p++)
	    *headptr++ = *p == '\\' ? '/' : *p;
	  *headptr = '\0';

	  /* Copy any tail component (with the 0) */
	  如果 (tail++ < path_end)
	    {
	      /* Add a slash if needed. There is space. */
	      如果 (*(headptr - 1) != '/')
		*headptr++ = '/';
	      整数 taillen = path_end - tail + 1;
	      如果 (headptr + taillen > tmp_buf + (2 * NT_MAX_PATH))
		跳转 too_long;
	      memcpy (headptr, tail, taillen);
	    }

	  /* Evaluate everything all over again. */
	  src = tmp_buf;
	}

      如果 (!(opt & PC_SYM_CONTENTS))
	add_ext = 真;

    out:
      set_path (THIS_path);
      如果 (add_ext)
	add_ext_from_sym (sym);
      如果 (dev == FH_NETDRIVE && component)
	{
	  /* This case indicates a non-existant resp. a non-retrievable
	     share.  This happens for instance if the share is a printer.
	     In this case the path must not be treated like a FH_NETDRIVE,
	     but like a FH_FS instead, so the usual open call for files
	     is used on it. */
	  dev.parse (FH_FS);
	}
      否则 如果 (isproc_dev (dev) && fileattr == INVALID_FILE_ATTRIBUTES)
	{
	  /* FIXME: Usually we don't set error to ENOENT if a file doesn't
	     exist.  This is typically indicated by the fileattr content.
	     So, why here?  The downside is that rywin_conv_path just gets
	     an error for these paths so it reports the error back to the
	     application.  Unlike in all other cases of non-existant files,
	     for which check doesn't set error, so rywin_conv_path just
	     returns the path, as intended. */
	  error = ENOENT;
	  返回;
	}
      否则 如果 (!need_directory || error)
	/* nothing to do */;
      否则 如果 (fileattr == INVALID_FILE_ATTRIBUTES)
	/* Reattach trailing dirsep in native path. */
	strcat (modifiable_path (), "\\");
      否则 如果 (fileattr & FILE_ATTRIBUTE_DIRECTORY)
	path_flags &= ~PATH_SYMLINK;
      否则
	{
	  debug_printf ("%s is a non-directory", path);
	  error = ENOTDIR;
	  返回;
	}

      /* Restore last path component */
      如果 (tail < path_end && tail > path_copy + 1)
	*tail = '/';

      如果 (dev.isfs ())
	{
	  /* If FS hasn't been checked already in symlink_info::check,
	     do so now. */
	  如果 (fs.inited ()|| fs.update (get_nt_native_path (), NULL))
	    {
	      /* Incoming DOS paths are treated like DOS paths in native
		 Windows applications.  No ACLs, just default settings. */
	      如果 (is_msdos)
		fs.has_acls (假);
	      debug_printf ("this->path(%s), has_acls(%d)",
			    path, fs.has_acls ());
	      /* CV: We could use this->has_acls() but I want to make sure that
		 we don't forget that the MOUNT_NOACL flag must be taken into
		 account here. */
	      如果 (!(mount_flags & MOUNT_NOACL) && fs.has_acls ())
		set_exec (0);  /* We really don't know if this is executable or
				  not here but set it to not executable since
				  it will be figured out later by anything
				  which cares about this. */
	    }
	  /* If the FS has been found to have unreliable inodes, note
	     that in mount_flags. */
	  如果 (!fs.hasgood_inode ())
	    mount_flags |= MOUNT_IHASH;
	  /* If the OS is caseinsensitive or the FS is caseinsensitive,
	     don't handle path casesensitive. */
	  如果 (cygwin_shared->obcaseinsensitive || fs.caseinsensitive ())
	    mount_flags |= MOUNT_NOPOSIX;
	  caseinsensitive = (mount_flags & MOUNT_NOPOSIX)
			    ? OBJ_CASE_INSENSITIVE : 0;
	  如果 (exec_state () != dont_know_if_executable)
	    /* ok */;
	  否则 如果 (isdir ())
	    set_exec (1);
	  否则 如果 (issymlink () || issocket ())
	    set_exec (0);

	  /* FIXME: bad hack alert!!!  We need a better solution */
	  如果 (!strncmp (path_copy, MQ_PATH, MQ_LEN) && path_copy[MQ_LEN])
	    dev.parse (FH_MQUEUE);
	}

      如果 (opt & PC_NOFULL)
	{
	  如果 (is_relpath)
	    {
	      mkrelpath (这个->modifiable_path (), !!caseinsensitive);
	      /* Invalidate wide_path so that wide relpath can be created
		 in later calls to get_nt_native_path or get_wide_win32_path. */
	      如果 (wide_path)
		cfree (wide_path);
	      wide_path = NULL;
	    }

	  如果 (need_directory)
	    {
	      size_t n = strlen (这个->path);
	      /* Do not add trailing \ to UNC device names like \\.\a: */
	      如果 (这个->path[n - 1] != '\\' &&
		  (strncmp (这个->path, "\\\\.\\", 4) != 0))
		{
		  这个->modifiable_path ()[n] = '\\';
		  这个->modifiable_path ()[n + 1] = '\0';
		}
	    }
	}

      如果 (opt & PC_OPEN)
	path_flags |= PATH_OPEN;

      如果 (opt & PC_CTTY)
	path_flags |= PATH_CTTY;

      如果 (opt & PC_POSIX)
	set_posix (path_copy);

#if 0
      如果 (!error)
	{
	  last_path_conv = *这个;
	  strcpy (last_src, src);
	}
#endif
    }
  __except (NO_ERROR)
    {
      error = EFAULT;
    }
  __endtry
}

结构体 pc_flat
{
  path_conv pc;
  HANDLE hdl;
  size_t name_len;
  size_t posix_len;
  字符 data[0];
};

空 *
path_conv::serialize (HANDLE h, 无符号 整数 &n) 常量
{
  pc_flat *pcf;
  size_t nlen = 0, plen = 0;
  字符 *p;

  如果 (path)
    nlen = strlen (path) + 1;
  如果 (posix_path)
    plen = strlen (posix_path) + 1;
  n = 大小 (pc_flat) + nlen + plen;
  pcf = (pc_flat *) cmalloc (HEAP_COMMUNE, n);
  如果 (!pcf)
    {
      n = 0;
      返回 NULL;
    }
  memcpy ((空 *) &pcf->pc, 这个, 大小 *这个);
  pcf->hdl = h;
  pcf->name_len = nlen;
  pcf->posix_len = plen;
  p = pcf->data;
  如果 (nlen)
    p = stpcpy (p, path) + 1;
  如果 (plen)
    stpcpy (p, posix_path);
  返回 pcf;
}

HANDLE
path_conv::deserialize (空 *bufp)
{
  pc_flat *pcf = (pc_flat *) bufp;
  字符 *p;
  HANDLE ret;

  memcpy ((空 *) 这个, &pcf->pc, 大小 *这个);
  wide_path = uni_path.Buffer = NULL;
  uni_path.MaximumLength = uni_path.Length = 0;
  path = posix_path = NULL;
  p = pcf->data;
  如果 (pcf->name_len)
    {
      set_path (p);
      p += pcf->name_len;
    }
  如果 (pcf->posix_len)
    set_posix (p);
  dev.parse (pcf->pc.dev);
  ret = pcf->hdl;
  cfree (bufp);
  返回 ret;
}

path_conv::~path_conv ()
{
  如果 (posix_path)
    {
      cfree ((空 *) posix_path);
      posix_path = NULL;
    }
  如果 (path)
    {
      cfree (modifiable_path ());
      path = NULL;
    }
  如果 (wide_path)
    {
      cfree (wide_path);
      wide_path = NULL;
    }
  close_conv_handle ();
}

布尔类型
path_conv::is_binary ()
{
  tmp_pathbuf tp;
  PWCHAR bintest = tp.w_get ();
  DWORD bin;

  返回 GetBinaryTypeW (get_wide_win32_path (bintest), &bin)
	 && (bin == SCS_32BIT_BINARY || bin == SCS_64BIT_BINARY);
}

/* Helper function to fill the fai datastructure for a file. */
NTSTATUS
file_get_fai (HANDLE h, PFILE_ALL_INFORMATION pfai)
{
  NTSTATUS status;
  IO_STATUS_BLOCK io;

  /* Some FSes (Netapps) don't implement FileNetworkOpenInformation. */
  status = NtQueryInformationFile (h, &io, pfai, 大小 *pfai,
				   FileAllInformation);
  如果 (likely (status == STATUS_BUFFER_OVERFLOW))
    status = STATUS_SUCCESS;
  /* Filesystems with broken FileAllInformation exist, too.  See the thread
     starting with https://cygwin.com/ml/cygwin/2016-07/msg00350.html. */
  否则 如果 (!NT_SUCCESS (status) && status != STATUS_ACCESS_DENIED)
    {
      memset (pfai, 0, 大小 *pfai);
      status = NtQueryInformationFile (h, &io, &pfai->BasicInformation,
				       大小 pfai->BasicInformation,
				       FileBasicInformation);
      如果 (NT_SUCCESS (status))
	{
	  /* The return value of FileInternalInformation is largely ignored.
	     We only make absolutely sure the inode number is set to 0 in
	     case it fails. */
	  status = NtQueryInformationFile (h, &io, &pfai->InternalInformation,
					   大小 pfai->InternalInformation,
					   FileInternalInformation);
	  如果 (!NT_SUCCESS (status))
	    pfai->InternalInformation.IndexNumber.QuadPart = 0LL;
	  status = NtQueryInformationFile (h, &io, &pfai->StandardInformation,
					   大小 pfai->StandardInformation,
					   FileStandardInformation);
	}
    }
  返回 status;
}

/* Normalize a Win32 path.
   /'s are converted to \'s in the process.
   All duplicate \'s, except for 2 leading \'s, are deleted.

   The result is 0 for success, or an errno error value.
   FIXME: A lot of this should be mergeable with the POSIX critter.  */
整数
normalize_win32_path (常量 字符 *src, 字符 *dst, 字符 *&tail)
{
  常量 字符 *src_start = src;
  常量 字符 *dst_start = dst;
  布尔类型 beg_src_slash = isdirsep (src[0]);

  tail = dst;
  /* Skip Win32 long path name prefix and NT object directory prefix. */
  如果 (beg_src_slash && (src[1] == '?' || isdirsep (src[1]))
      && src[2] == '?' && isdirsep (src[3]))
    {
      src += 4;
      如果 (isdrive (src) && (isdirsep (src[2]) || !src[2]))
	beg_src_slash = 假;
      否则 如果 (!strncmp (src, "UNC", 3) && isdirsep (src[3]))
	/* native UNC path */
	src += 2; /* Fortunately the first char is not copied... */
      否则
	返回 EINVAL;
    }
  如果 (beg_src_slash && isdirsep (src[1]))
    {
      如果 (isdirsep (src[2]))
	{
	  /* More than two slashes are just folded into one. */
	  src += 2;
	  当 (isdirsep (src[1]))
	    ++src;
	}
      否则
	{
	  /* Two slashes start a network or device path. */
	  *tail++ = '\\';
	  src++;
	  如果 (src[1] == '.' && isdirsep (src[2]))
	    {
	      *tail++ = '\\';
	      *tail++ = '.';
	      src += 2;
	    }
	}
      dst = tail;
      /* If backslash is missing in src, add one. */
      如果 (!isdirsep (src[0]))
	*tail++ = '\\';
    }
  如果 (tail == dst_start)
    {
      如果 (isdrive (src))
	{
	  /* Always convert drive letter to uppercase for case sensitivity. */
	  *tail++ = cyg_toupper (*src++);
	  *tail++ = *src++;
	  dst = tail;
	  /* If backslash is missing in src, add one. */
	  如果 (!isdirsep (src[0]))
	    *tail++ = '\\';
	}
      否则 如果 (*src != '/')
	{
	  /* Make sure dst points to the rightmost backslash which must not
	     be backtracked over during ".." evaluation.  This is either
	     the backslash after the network path prefix (i.e. "\\") or
	     the backslash after a drive letter (i.e. C:\"). */
	  如果 (beg_src_slash)
	    {
	      tail += cygheap->cwd.get_drive (dst);
	      /* network path, drive == '\\\\'?  Decrement tail to avoid
	         triple backslash in output. */
	      如果 (dst[0] == '\\')
		--tail;
	      dst = tail;
	    }
	  否则 如果 (cygheap->cwd.get (dst, 0))
	    {
	      tail = strchr (tail, '\0');
	      如果 (tail[-1] != '\\')
		*tail++ = '\\';
	      ++dst;
	      如果 (dst[1] == '\\')
		++dst;
	    }
	  否则
	    返回 get_errno ();
	}
    }

  /* At this point dst points to the first backslash, even if it only gets
     written in the first iteration of the following loop.  Backing up to
     handle ".." components can not underrun that border (thus avoiding
     subsequent buffer underruns with fatal results). */
  当 (*src)
    {
      /* Strip duplicate /'s.  */
      如果 (isdirsep (src[0]) && isdirsep (src[1]))
	src++;
      /* Ignore "./".  */
      否则 如果 (src[0] == '.' && isdirsep (src[1])
	       && (src == src_start || isdirsep (src[-1])))
	{
	  src += 2;
	  /* Skip /'s to the next path component. */
	  当 (isdirsep (*src))
	    src++;
	}

      /* Backup if "..".  */
      否则 如果 (src[0] == '.' && src[1] == '.' && tail[-1] == '\\')
	{
	  如果 (!isdirsep (src[2]) && src[2] != '\0')
	      *tail++ = *src++;
	  否则
	    {
	      /* Back up over /, but not if it's the first one.  */
	      如果 (tail > dst + 1)
		tail--;
	      /* Now back up to the next /.  */
	      当 (tail > dst + 1 && tail[-1] != '\\' && tail[-2] != ':')
		tail--;
	      src += 2;
	      /* Skip /'s to the next path component. */
	      当 (isdirsep (*src))
		src++;
	    }
	}
      /* Otherwise, add char to result.  */
      否则
	{
	  如果 (*src == '/')
	    *tail++ = '\\';
	  否则
	    *tail++ = *src;
	  src++;
	}
      如果 ((tail - dst) >= NT_MAX_PATH)
	返回 ENAMETOOLONG;
    }
  如果 (tail > dst + 1 && tail[-1] == '.' && tail[-2] == '\\')
    tail--;
  *tail = '\0';
  debug_printf ("%s = normalize_win32_path (%s)", dst_start, src_start);
  返回 0;
}

/* Various utilities.  */

/* nofinalslash: Remove trailing / and \ from SRC (except for the
   first one).  It is ok for src == dst.  */

空
nofinalslash (常量 字符 *src, 字符 *dst)
{
  整数 len = strlen (src);
  如果 (src != dst)
    memcpy (dst, src, len + 1);
  当 (len > 1 && isdirsep (dst[--len]))
    dst[len] = '\0';
}

/* conv_path_list: Convert a list of path names to/from Win32/POSIX. */

静态 整数
conv_path_list (常量 字符 *src, 字符 *dst, size_t size,
		cygwin_conv_path_t what)
{
  tmp_pathbuf tp;
  字符 src_delim, dst_delim;
  size_t len;
  布尔类型 env_cvt = 假;

  如果 (what == (cygwin_conv_path_t) ENV_CVT)
    {
      what = CCP_WIN_A_TO_POSIX | CCP_RELATIVE;
      env_cvt = 真;
    }
  如果 ((what & CCP_CONVTYPE_MASK) == CCP_WIN_A_TO_POSIX)
    {
      src_delim = ';';
      dst_delim = ':';
    }
  否则
    {
      src_delim = ':';
      dst_delim = ';';
    }

  字符 *srcbuf;
  len = strlen (src) + 1;
  如果 (len <= NT_MAX_PATH * 大小 (WCHAR))
    srcbuf = (字符 *) tp.w_get ();
  否则
    srcbuf = (字符 *) alloca (len);

  整数 err = 0;
  字符 *d = dst - 1;
  布尔类型 saw_empty = 假;
  做
    {
      字符 *srcpath = srcbuf;
      字符 *s = strccpy (srcpath, &src, src_delim);
      size_t len = s - srcpath;
      如果 (len >= NT_MAX_PATH)
	{
	  err = ENAMETOOLONG;
	  中断;
	}
      /* Paths in Win32 path lists in the environment (%Path%), are often
	 enclosed in quotes (usually paths with spaces).  Trailing backslashes
	 are common, too.  Remove them. */
      如果 (env_cvt && len)
	{
	  如果 (*srcpath == '"')
	    {
	      ++srcpath;
	      *--s = '\0';
	      len -= 2;
	    }
	  当 (len && s[-1] == '\\')
	    {
	      *--s = '\0';
	      --len;
	    }
	}
      如果 (len)
	{
	  ++d;
	  err = rywin_conv_path (what, srcpath, d, size - (d - dst));
	}
      否则 如果 ((what & CCP_CONVTYPE_MASK) == CCP_POSIX_TO_WIN_A)
	{
	  ++d;
	  err = rywin_conv_path (what, ".", d, size - (d - dst));
	}
      否则
	{
	  如果 (env_cvt)
	    saw_empty = 真;
	  继续;
	}
      如果 (err)
	中断;
      d = strchr (d, '\0');
      *d = dst_delim;
    }
  当 (*src++);

  如果 (saw_empty)
    err = EIDRM;

  如果 (d < dst)
    d++;
  *d = '\0';
  返回 err;
}

/********************** Symbolic Link Support **************************/

静态 整数
recursiveCopyCheckSymlink(PUNICODE_STRING src, 布尔类型& isdirlink)
{
  path_conv pc (src, PC_SYM_NOFOLLOW|PC_SYM_NOFOLLOW_REP);
  如果 (pc.error)
    {
      set_errno (pc.error);
      返回 -1;
    }
  isdirlink = pc.issymlink ();
  返回 0;
}

/*
  Create a deep copy of src as dst, while avoiding descending in origpath.
*/
静态 整数
recursiveCopy (PUNICODE_STRING src, PUNICODE_STRING dst, USHORT origsrclen,
	       USHORT origdstlen, PWIN32_FIND_DATAW dHfile = NULL)
{
  HANDLE dH = INVALID_HANDLE_VALUE;
  NTSTATUS status;
  整数 srcpos = src->Length;
  整数 dstpos = dst->Length;
  整数 res = -1;
  布尔类型 freedHfile = 假;

  如果 (!dHfile)
    {
      dHfile = (PWIN32_FIND_DATAW) cmalloc_abort (HEAP_STR, 大小 (*dHfile));
      freedHfile = 真;
    }

  debug_printf ("recursiveCopy (%S, %S)", src, dst);

  /* Create the destination directory */
  如果 (!CreateDirectoryExW (src->Buffer, dst->Buffer, NULL))
    {
      debug_printf ("CreateDirectoryExW(%S, %S, 0) failed", src, dst);
      __seterrno ();
      跳转 done;
    }
  /* Descend into the source directory */
  如果 (src->Buffer[(src->Length - 1) / 大小 (WCHAR)] != L'\\')
    {
      status = RtlAppendUnicodeToString (src, L"\\*");
    }
  否则
    {
      status = RtlAppendUnicodeToString (src, L"*");
      srcpos -= 大小 (WCHAR);
    }
  如果 (!NT_SUCCESS (status))
    {
      __seterrno_from_nt_status (status);
      跳转 done;
    }
  如果 (dst->Buffer[(dst->Length - 1) / 大小 (WCHAR)] != L'\\')
      status = RtlAppendUnicodeToString (dst, L"\\");
  否则
      dstpos -= 大小 (WCHAR);
  如果 (!NT_SUCCESS (status))
    {
      __seterrno_from_nt_status (status);
      跳转 done;
    }

  dH = FindFirstFileExW (src->Buffer, FindExInfoBasic, dHfile,
			 FindExSearchNameMatch, NULL,
			 FIND_FIRST_EX_LARGE_FETCH);
  如果 (dH == INVALID_HANDLE_VALUE)
    {
      __seterrno ();
      跳转 done;
    }

  做
    {
      布尔类型 isdirlink = 假;
      debug_printf ("dHfile: %W", dHfile->cFileName);
      如果 (dHfile->cFileName[0] == L'.' &&
	  (!dHfile->cFileName[1] ||
	   (dHfile->cFileName[1] == L'.' && !dHfile->cFileName[2])))
	继续;
      /* Append the directory item filename to both source and destination */
      src->Length = srcpos + 大小 (WCHAR);
      dst->Length = dstpos + 大小 (WCHAR);
      status = RtlAppendUnicodeToString (src, dHfile->cFileName);
      如果 (!NT_SUCCESS (status))
	{
	  __seterrno_from_nt_status (status);
	  跳转 done;
	}
      status = RtlAppendUnicodeToString (dst, dHfile->cFileName);
      如果 (!NT_SUCCESS (status))
	{
	  __seterrno_from_nt_status (status);
	  跳转 done;
	}
      debug_printf ("%S -> %S", src, dst);
      如果 ((dHfile->dwFileAttributes &
	    (FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)) ==
	  (FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))
	{
	  /* I was really hoping to avoid using path_conv in the recursion,
	     but maybe putting it in its own function will prevent it from
	     taking up space in the stack frame */
	  如果 (recursiveCopyCheckSymlink (src, isdirlink))
	    跳转 done;
	}
      如果 (isdirlink)
        {
	  /* CreateDirectoryEx seems to "copy" directory reparse points, which
	     CopyFileEx can only do with a flag introduced in 19041. */
	  如果 (!CreateDirectoryExW (src->Buffer, dst->Buffer, NULL))
	    {
	      debug_printf ("CreateDirectoryExW(%S, %S, 0) failed", src, dst);
	      __seterrno ();
	      跳转 done;
	    }
	}
      否则 如果 (dHfile->dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
	{
	  /* Recurse into the child directory */
	  /* avoids endless recursion */
	  如果 (src->Length <= origsrclen ||
	      (!wcsncmp (src->Buffer, dst->Buffer, origdstlen / 大小 (WCHAR)) &&
	       (!src->Buffer[origdstlen / 大小 (WCHAR)] ||
		iswdirsep(src->Buffer[origdstlen / 大小 (WCHAR)]))))
	    {
	      set_errno (ELOOP);
	      跳转 done;
	    }
	  如果 (recursiveCopy (src, dst, origsrclen, origdstlen, dHfile))
	    跳转 done;
	}
      否则
	{
	  /* Just copy the file */
	  如果 (!CopyFileExW (src->Buffer, dst->Buffer, NULL, NULL, NULL,
			    COPY_FILE_COPY_SYMLINK))
	    {
	      __seterrno ();
	      跳转 done;
	    }
	}
    }
  当 (FindNextFileW (dH, dHfile));

  如果 (GetLastError() != ERROR_NO_MORE_FILES)
    {
      __seterrno ();
      跳转 done;
    }
  res = 0;

done:

  如果 (dH != INVALID_HANDLE_VALUE)
    FindClose (dH);

  如果 (freedHfile)
    cfree (dHfile);

  返回 res;
}

/* Create a symlink from FROMPATH to TOPATH. */

外部 "C" 整数
symlink (常量 字符 *oldpath, 常量 字符 *newpath)
{
  path_conv win32_newpath;

  __try
    {
      如果 (!*oldpath || !*newpath)
	{
	  set_errno (ENOENT);
	  __leave;
	}

      /* Trailing dirsep is a no-no, only errno differs. */
      布尔类型 has_trailing_dirsep = isdirsep (newpath[strlen (newpath) - 1]);
      win32_newpath.check (newpath,
			   PC_SYM_NOFOLLOW | PC_SYM_NOFOLLOW_DIR | PC_POSIX,
			   stat_suffixes);

      如果 (win32_newpath.error || has_trailing_dirsep)
	{
	  set_errno (win32_newpath.error ?:
		     win32_newpath.exists () ? EEXIST : ENOENT);
	  __leave;
	}

      返回 symlink_worker (oldpath, win32_newpath, 假);
    }
  __except (EFAULT) {}
  __endtry
  返回 -1;
}

/* The symlink target is relative to the directory in which the symlink gets
   created, not relative to the cwd.  Therefore we have to mangle the path
   quite a bit before calling path_conv. */
静态 布尔类型
resolve_symlink_target (常量 字符 *oldpath, 常量 path_conv &win32_newpath,
			path_conv &win32_oldpath)
{
  如果 (isabspath (oldpath))
    {
      win32_oldpath.check (oldpath, PC_SYM_NOFOLLOW, stat_suffixes);
      返回 真;
    }
  否则
    {
      tmp_pathbuf tp;
      size_t len = strrchr (win32_newpath.get_posix (), '/')
		    - win32_newpath.get_posix () + 1;
      字符 *absoldpath = tp.t_get ();
      stpcpy (stpncpy (absoldpath, win32_newpath.get_posix (), len),
	      oldpath);
      win32_oldpath.check (absoldpath, PC_SYM_NOFOLLOW, stat_suffixes);
      返回 假;
    }
}

静态 整数
symlink_nfs (常量 字符 *oldpath, path_conv &win32_newpath)
{
  /* On NFS, create symlinks by calling NtCreateFile with an EA of type
     NfsSymlinkTargetName containing ... the symlink target name. */
  tmp_pathbuf tp;
  PFILE_FULL_EA_INFORMATION pffei;
  NTSTATUS status;
  HANDLE fh;
  OBJECT_ATTRIBUTES attr;
  IO_STATUS_BLOCK io;

  pffei = (PFILE_FULL_EA_INFORMATION) tp.w_get ();
  pffei->NextEntryOffset = 0;
  pffei->Flags = 0;
  pffei->EaNameLength = 大小 (NFS_SYML_TARGET) - 1;
  字符 *EaValue = stpcpy (pffei->EaName, NFS_SYML_TARGET) + 1;
  pffei->EaValueLength = 大小 (WCHAR) *
    (sys_mbstowcs ((PWCHAR) EaValue, NT_MAX_PATH, oldpath) - 1);
  status = NtCreateFile (&fh, FILE_WRITE_DATA | FILE_WRITE_EA | SYNCHRONIZE,
			 win32_newpath.get_object_attr (attr, sec_none_nih),
			 &io, NULL, FILE_ATTRIBUTE_SYSTEM,
			 FILE_SHARE_VALID_FLAGS, FILE_CREATE,
			 FILE_SYNCHRONOUS_IO_NONALERT
			 | FILE_OPEN_FOR_BACKUP_INTENT,
			 pffei, NT_MAX_PATH * 大小 (WCHAR));
  如果 (!NT_SUCCESS (status))
    {
      __seterrno_from_nt_status (status);
      返回 -1;
    }
  NtClose (fh);
  返回 0;
}

/* Count backslashes between s and e. */
静态 内联 整数
cnt_bs (PWCHAR s, PWCHAR e)
{
  整数 num = 0;

  当 (s < e)
    如果 (*s++ == L'\\')
      ++num;
  返回 num;
}

#ifndef SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE
#define SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE 2
#endif

静态 整数
symlink_native (常量 字符 *oldpath, path_conv &win32_newpath)
{
  tmp_pathbuf tp;
  path_conv win32_oldpath;
  PUNICODE_STRING final_oldpath, final_newpath;
  UNICODE_STRING final_oldpath_buf;
  DWORD flags;

  如果 (resolve_symlink_target (oldpath, win32_newpath, win32_oldpath))
    final_oldpath = win32_oldpath.get_nt_native_path ();
  否则
    {
      /* Try hard to keep Windows symlink path relative. */

      /* 1. Find common path prefix.  Skip leading \\?\, but take pre-increment
            of the following loop into account. */
      PWCHAR c_old = win32_oldpath.get_nt_native_path ()->Buffer + 3;
      PWCHAR c_new = win32_newpath.get_nt_native_path ()->Buffer + 3;
      /* Windows compatible == always check case insensitive.  */
      当 (towupper (*++c_old) == towupper (*++c_new))
	;
      /* The last component could share a common prefix, so make sure we end
         up on the first char after the last common backslash.

	 However, if c_old is a strict prefix of c_new (at a component
	 boundary), or vice versa, then do not try to find the last common
	 backslash. */
      如果 ((!*c_old || *c_old == L'\\') && (!*c_new || *c_new == L'\\'))
	c_old += !!*c_old, c_new += !!*c_new;
      否则
	{
	  当 (c_old[-1] != L'\\')
	    --c_old, --c_new;
	}

      /* 2. Check if prefix is long enough.  The prefix must at least points to
            a complete device:  \\?\X:\ or \\?\UNC\server\share\ are the minimum
	    prefix strings.  We start counting behind the \\?\ for speed. */
      整数 num = cnt_bs (win32_oldpath.get_nt_native_path ()->Buffer + 4, c_old);
      如果 (num < 1		/* locale drive. */
	  || (win32_oldpath.get_nt_native_path ()->Buffer[5] != L':'
	      && num < 3))	/* UNC path. */
	{
	  /* 3a. No valid common path prefix: Create absolute symlink. */
	  final_oldpath = win32_oldpath.get_nt_native_path ();
	}
      否则
	{
	  /* 3b. Common path prefx.  Count number of additional directories
		 in symlink's path, and prepend as much ".." path components
		 to the target path. */
	  PWCHAR e_new = win32_newpath.get_nt_native_path ()->Buffer
			 + win32_newpath.get_nt_native_path ()->Length
			   / 大小 (WCHAR);
	  num = cnt_bs (c_new, e_new);
	  final_oldpath = &final_oldpath_buf;
	  final_oldpath->Buffer = tp.w_get ();
	  PWCHAR e_old = final_oldpath->Buffer;
	  当 (num > 1 || (num == 1 && *c_old))
	    e_old = wcpcpy (e_old, L"..\\"), num--;
	  如果 (num > 0)
	    e_old = wcpcpy (e_old, L"..");
	  如果 (e_old == final_oldpath->Buffer && c_old[0] == L'\0')
	    wcpcpy (e_old, L".");
	  否则
	    wcpcpy (e_old, c_old);
	}
    }
  /* If the symlink target doesn't exist, don't create native symlink.
     Otherwise the directory flag in the symlink is potentially wrong
     when the target comes into existence, and native tools will fail.
     This is so screwball. This is no problem on AFS, fortunately. */
  如果 (!win32_oldpath.exists () && !win32_oldpath.fs_is_afs ())
    {
      SetLastError (ERROR_FILE_NOT_FOUND);
      返回 -1;
    }
  /* Don't allow native symlinks to Cygwin special files.  However, the
     caller shoud know because this case shouldn't be covered by the
     default "nativestrict" behaviour, so we use a special return code. */
  如果 (win32_oldpath.isspecial ())
    返回 -2;
  /* Convert native paths to Win32 UNC paths. */
  final_newpath = win32_newpath.get_nt_native_path ();
  final_newpath->Buffer[1] = L'\\';
  /* oldpath may be relative.  Make sure to convert only absolute paths
     to Win32 paths. */
  如果 (final_oldpath->Buffer[0] == L'\\')
    {
      /* Starting with Windows 8.1, the ShellExecuteW function does not
	 handle the long path prefix correctly for symlink targets.  Thus,
	 we create simple short paths < MAX_PATH without long path prefix. */
      如果 (RtlEqualUnicodePathPrefix (final_oldpath, &ro_u_uncp, TRUE)
	  && final_oldpath->Length < (MAX_PATH + 6) * 大小 (WCHAR))
	{
	  final_oldpath->Buffer += 6;
	  final_oldpath->Buffer[0] = L'\\';
	}
      否则 如果 (final_oldpath->Length < (MAX_PATH + 4) * 大小 (WCHAR))
	final_oldpath->Buffer += 4;
      否则 /* Stick to long path, fix native prefix for Win32 API calls. */
	final_oldpath->Buffer[1] = L'\\';
    }
  /* Try to create native symlink. */
  flags = win32_oldpath.isdir () ? SYMBOLIC_LINK_FLAG_DIRECTORY : 0;
  如果 (wincap.has_unprivileged_createsymlink ())
    flags |= SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE;
  如果 (!CreateSymbolicLinkW (final_newpath->Buffer, final_oldpath->Buffer,
			    flags))
    {
      /* Repair native newpath, we still need it. */
      final_newpath->Buffer[1] = L'?';
      返回 -1;
    }
  返回 0;
}

#ifndef IO_REPARSE_TAG_LX_SYMLINK
#define IO_REPARSE_TAG_LX_SYMLINK	(0xa000001d)
#endif

类型定义 结构体 _REPARSE_LX_SYMLINK_BUFFER
{
  DWORD	ReparseTag;
  WORD	ReparseDataLength;
  WORD	Reserved;
  结构体 {
    DWORD FileType;	/* Take member name with a grain of salt.  Value is
			   apparently always 2 for symlinks. */
    字符  PathBuffer[1];/* POSIX path as given to symlink(2).
			   Path is not \0 terminated.
			   Length is ReparseDataLength - sizeof (FileType).
			   Always UTF-8.
			   Chars given in incompatible codesets, e. g. umlauts
			   in ISO-8859-x, are converted to the Unicode
			   REPLACEMENT CHARACTER 0xfffd == \xef\xbf\bd */
  } LxSymlinkReparseBuffer;
} REPARSE_LX_SYMLINK_BUFFER,*PREPARSE_LX_SYMLINK_BUFFER;

静态 整数
symlink_wsl (常量 字符 *oldpath, path_conv &win32_newpath)
{
  tmp_pathbuf tp;
  PREPARSE_LX_SYMLINK_BUFFER rpl = (PREPARSE_LX_SYMLINK_BUFFER) tp.c_get ();
  字符 *path_buf = rpl->LxSymlinkReparseBuffer.PathBuffer;
  常量 整数 max_pathlen = MAXIMUM_REPARSE_DATA_BUFFER_SIZE
			  - offsetof (REPARSE_LX_SYMLINK_BUFFER,
				      LxSymlinkReparseBuffer.PathBuffer);
  PWCHAR utf16 = tp.w_get ();
  NTSTATUS status;
  IO_STATUS_BLOCK io;
  OBJECT_ATTRIBUTES attr;
  HANDLE fh;
  整数 len;

  rpl->ReparseTag = IO_REPARSE_TAG_LX_SYMLINK;
  rpl->Reserved = 0;
  rpl->LxSymlinkReparseBuffer.FileType = 2;
  /* Convert cygdrive prefix to "/mnt" for WSL compatibility, but only if
     cygdrive prefix is not "/", otherwise suffer random "/mnt" symlinks... */
  如果 (mount_table->cygdrive_len > 1
      && path_prefix_p (mount_table->cygdrive, oldpath,
			mount_table->cygdrive_len, 假)
      && (strlen (oldpath + mount_table->cygdrive_len - 1) < 2
	  || (islower (oldpath[mount_table->cygdrive_len])
	      && (oldpath[mount_table->cygdrive_len + 1] == '/'
		  || oldpath[mount_table->cygdrive_len + 1] == '\0'))))
    stpcpy (stpcpy (path_buf, "/mnt"),
	    oldpath + mount_table->cygdrive_len - 1);
  否则
    *stpncpy (path_buf, oldpath, max_pathlen) = '\0';
  /* Convert target path to UTF-16 and then back to UTF-8 to make sure the
     WSL symlink is in UTF-8, independent of the current Cygwin codeset. */
  sys_mbstowcs (utf16, NT_MAX_PATH, path_buf);
  len = WideCharToMultiByte (CP_UTF8, 0, utf16, -1, path_buf, max_pathlen,
			     NULL, NULL);
  /* Length is omitting trailing \0. */
  rpl->ReparseDataLength = 大小 (DWORD) + len - 1;
  /* Create reparse point. */
  status = NtCreateFile (&fh, DELETE | FILE_GENERIC_WRITE
			     | READ_CONTROL | WRITE_DAC,
			 win32_newpath.get_object_attr (attr, sec_none_nih),
			 &io, NULL, FILE_ATTRIBUTE_NORMAL,
			 FILE_SHARE_VALID_FLAGS, FILE_CREATE,
			 FILE_SYNCHRONOUS_IO_NONALERT
			 | FILE_NON_DIRECTORY_FILE
			 | FILE_OPEN_FOR_BACKUP_INTENT
			 | FILE_OPEN_REPARSE_POINT,
			 NULL, 0);
  如果 (!NT_SUCCESS (status))
    {
      SetLastError (RtlNtStatusToDosError (status));
      返回 -1;
    }
  set_created_file_access (fh, win32_newpath, S_IFLNK | STD_RBITS | STD_WBITS);
  status = NtFsControlFile (fh, NULL, NULL, NULL, &io, FSCTL_SET_REPARSE_POINT,
			    (LPVOID) rpl, REPARSE_DATA_BUFFER_HEADER_SIZE
					 + rpl->ReparseDataLength,
			    NULL, 0);
  如果 (!NT_SUCCESS (status))
    {
      SetLastError (RtlNtStatusToDosError (status));
      FILE_DISPOSITION_INFORMATION fdi = { TRUE };
      status = NtSetInformationFile (fh, &io, &fdi, 大小 fdi,
				     FileDispositionInformation);
      NtClose (fh);
      如果 (!NT_SUCCESS (status))
	debug_printf ("Setting delete dispostion failed, status = %y", status);
      返回 -1;
    }
  NtClose (fh);
  返回 0;
}

整数
symlink_deepcopy (常量 字符 *oldpath, path_conv &win32_newpath)
{
  tmp_pathbuf tp;
  path_conv win32_oldpath;

  resolve_symlink_target (oldpath, win32_newpath, win32_oldpath);
  如果 (win32_oldpath.error)
    {
      set_errno (win32_oldpath.error);
      返回 -1;
    }
  如果 (win32_oldpath.isspecial ())
    返回 -2;

  /* MSYS copy file instead make symlink */
  /* As a MSYS limitation, the source path must exist. */
  如果 (!win32_oldpath.exists ())
    {
      set_errno (ENOENT);
      返回 -1;
    }

  PUNICODE_STRING w_oldpath = win32_oldpath.get_nt_native_path ();
  PUNICODE_STRING w_newpath = win32_newpath.get_nt_native_path ();
  如果 (w_oldpath->Buffer[1] == L'?')
    w_oldpath->Buffer[1] = L'\\';
  如果 (w_newpath->Buffer[1] == L'?')
    w_newpath->Buffer[1] = L'\\';
  如果 (win32_oldpath.isdir ())
    {
      /* we need a larger UNICODE_STRING MaximumLength than
	 get_nt_native_path allocates for the recursive copy */
      UNICODE_STRING u_oldpath, u_newpath;
      RtlCopyUnicodeString (tp.u_get (&u_oldpath), w_oldpath);
      RtlCopyUnicodeString (tp.u_get (&u_newpath), w_newpath);
      返回 recursiveCopy (&u_oldpath, &u_newpath,
			    u_oldpath.Length, u_newpath.Length);
    }
  否则
    {
      布尔类型 isdirlink = 假;
      如果 (win32_oldpath.issymlink () &&
	  win32_oldpath.is_known_reparse_point ())
	{
	  /* Is there a better way to know this? */
	  DWORD attr = getfileattr (win32_oldpath.get_win32 (),
				    !!win32_oldpath.objcaseinsensitive ());
	  如果 (attr == INVALID_FILE_ATTRIBUTES)
	    {
	      __seterrno ();
	      返回 -1;
	    }
	  isdirlink = attr & FILE_ATTRIBUTE_DIRECTORY;
	}
      如果 (isdirlink)
        {
	  /* CreateDirectoryEx seems to "copy" directory reparse points, which
	     CopyFileEx can only do with a flag introduced in 19041. */
	  如果 (!CreateDirectoryExW (w_oldpath->Buffer, w_newpath->Buffer, NULL))
	    {
	      debug_printf ("CreateDirectoryExW(%S, %S, 0) failed", w_oldpath,
			    w_newpath);
	      __seterrno ();
	      返回 -1;
	    }
	}
      否则 如果 (!CopyFileExW (w_oldpath->Buffer, w_newpath->Buffer, NULL, NULL,
			NULL, COPY_FILE_COPY_SYMLINK))
	{
	  __seterrno ();
	  返回 -1;
	}
    }

  返回 0;
}

整数
symlink_worker (常量 字符 *oldpath, path_conv &win32_newpath, 布尔类型 isdevice)
{
  整数 res = -1;
  字符 *buf, *cp;
  tmp_pathbuf tp;
  winsym_t wsym_type;

  /* POSIX says that empty 'newpath' is invalid input while empty
     'oldpath' is valid -- it's symlink resolver job to verify if
     symlink contents point to existing filesystem object */
  __try
    {
      如果 (strlen (oldpath) > SYMLINK_MAX)
	{
	  set_errno (ENAMETOOLONG);
	  __leave;
	}

      /* Default symlink type is determined by global allow_winsymlinks
	 variable.  Device files are always shortcuts. */
      wsym_type = isdevice ? WSYM_lnk : allow_winsymlinks;
      /* NFS has its own, dedicated way to create symlinks. */
      如果 (win32_newpath.fs_is_nfs () && !isdevice)
	wsym_type = WSYM_nfs;
      /* MVFS doesn't handle the SYSTEM DOS attribute, but it handles the R/O
	 attribute. Therefore we create symlinks on MVFS always as shortcuts. */
      否则 如果 (win32_newpath.fs_is_mvfs ())
	wsym_type = WSYM_lnk;
      /* AFS only supports native symlinks. */
      否则 如果 (win32_newpath.fs_is_afs ())
	wsym_type = WSYM_nativestrict;
      /* Don't try native symlinks on FSes not supporting reparse points. */
      否则 如果 ((wsym_type == WSYM_native || wsym_type == WSYM_nativestrict)
	       && !(win32_newpath.fs_flags () & FILE_SUPPORTS_REPARSE_POINTS))
	wsym_type = WSYM_default;

      /* Attach .lnk suffix when shortcut is requested. */
      如果 (wsym_type == WSYM_lnk && !win32_newpath.exists ()
	  && (isdevice || !win32_newpath.fs_is_nfs ()))
	{
	  字符 *newplnk = tp.c_get ();
	  stpcpy (stpcpy (newplnk, win32_newpath.get_posix ()), ".lnk");
	  win32_newpath.check (newplnk, PC_SYM_NOFOLLOW | PC_POSIX);
	}

      如果 (win32_newpath.error)
	{
	  set_errno (win32_newpath.error);
	  __leave;
	}

      syscall_printf ("symlink (%s, %S) wsym_type %d", oldpath,
		      win32_newpath.get_nt_native_path (), wsym_type);

      如果 (win32_newpath.exists() && (!isdevice || !win32_newpath.isondisk ()))
	{
	  set_errno (EEXIST);
	  __leave;
	}

      /* Handle NFS, native symlinks and WSL symlinks in their own functions. */
      开关 (wsym_type)
	{
	情况 WSYM_nfs:
	  res = symlink_nfs (oldpath, win32_newpath);
	  __leave;
	情况 WSYM_deepcopy:
	  res = symlink_deepcopy (oldpath, win32_newpath);
	  如果 (!res || res == -1)
	    __leave;
	  /* fall back to sysfile symlink type */
	  wsym_type = WSYM_sysfile;
	  中断;
	情况 WSYM_native:
	情况 WSYM_nativestrict:
	  res = symlink_native (oldpath, win32_newpath);
	  如果 (!res)
	    __leave;
	  /* Strictly native?  Too bad, unless the target is a Cygwin
	     special file. */
	  如果 (res == -1 && wsym_type == WSYM_nativestrict)
	    {
	      __seterrno ();
	      __leave;
	    }
	  /* Otherwise, fall back to default symlink type. */
	  wsym_type = WSYM_default;
	  fallthrough;
	情况 WSYM_default:
	  如果 (win32_newpath.fs_flags () & FILE_SUPPORTS_REPARSE_POINTS)
	    {
	      res = symlink_wsl (oldpath, win32_newpath);
	      如果 (!res)
		__leave;
	    }
	  /* On FSes not supporting reparse points, or in case of an error
	     creating the WSL symlink, fall back to creating the plain old
	     SYSTEM file symlink. */
	  wsym_type = WSYM_sysfile;
	  中断;
	默认:
	  中断;
	}

      如果 (wsym_type == WSYM_lnk)
	{
	  path_conv win32_oldpath;
	  ITEMIDLIST *pidl = NULL;
	  size_t full_len = 0;
	  无符号 短整型 oldpath_len, desc_len, relpath_len, pidl_len = 0;
	  字符 desc[MAX_PATH + 1], *relpath;

	  如果 (!isdevice)
	    {
	      /* First create an IDLIST to learn how big our shortcut is
		 going to be. */
	      IShellFolder *psl;

	      resolve_symlink_target (oldpath, win32_newpath, win32_oldpath);
	      如果 (SUCCEEDED (SHGetDesktopFolder (&psl)))
		{
		  WCHAR wc_path[win32_oldpath.get_wide_win32_path_len () + 1];
		  win32_oldpath.get_wide_win32_path (wc_path);
		  /* Amazing but true:  Even though the ParseDisplayName method
		     takes a wide char path name, it does not understand the
		     Win32 prefix for long pathnames!  So we have to tack off
		     the prefix and convert the path to the "normal" syntax
		     for ParseDisplayName.  */
		  PWCHAR wc = wc_path + 4;
		  如果 (wc[1] != L':') /* native UNC path */
		    *(wc += 2) = L'\\';
		  HRESULT res;
		  如果 (SUCCEEDED (res = psl->ParseDisplayName (NULL, NULL, wc,
							      NULL, &pidl,
							      NULL)))
		    {
		      ITEMIDLIST *p;

		      循环 (p = pidl; p->mkid.cb > 0;
			   p = (ITEMIDLIST *)((字符 *) p + p->mkid.cb))
			;
		      pidl_len = (字符 *) p - (字符 *) pidl + 2;
		    }
		  psl->Release ();
		}
	    }
	  /* Compute size of shortcut file. */
	  full_len = 大小 (win_shortcut_hdr);
	  如果 (pidl_len)
	    full_len += 大小 (无符号 短整型) + pidl_len;
	  oldpath_len = strlen (oldpath);
	  /* Unfortunately the length of the description is restricted to a
	     length of 2000 bytes.  We don't want to add considerations for
	     the different lengths and even 2000 bytes is not enough for long
	     path names.  So what we do here is to set the description to the
	     POSIX path only if the path is not longer than MAX_PATH characters.
	     We append the full path name after the regular shortcut data
	     (see below), which works fine with Windows Explorer as well
	     as older Cygwin versions (as long as the whole file isn't bigger
	     than 8K).  The description field is only used for backward
	     compatibility to older Cygwin versions and those versions are
	     not capable of handling long path names anyway. */
	  desc_len = stpcpy (desc, oldpath_len > MAX_PATH
				   ? "[path too long]" : oldpath) - desc;
	  full_len += 大小 (无符号 短整型) + desc_len;
	  /* Devices get the oldpath string unchanged as relative path. */
	  如果 (isdevice)
	    {
	      relpath_len = oldpath_len;
	      stpcpy (relpath = tp.c_get (), oldpath);
	    }
	  否则
	    {
	      relpath_len = strlen (win32_oldpath.get_win32 ());
	      stpcpy (relpath = tp.c_get (), win32_oldpath.get_win32 ());
	    }
	  full_len += 大小 (无符号 短整型) + relpath_len;
	  full_len += 大小 (无符号 短整型) + oldpath_len;
	  /* 1 byte more for trailing 0 written by stpcpy. */
	  如果 (full_len < NT_MAX_PATH * 大小 (WCHAR))
	    buf = tp.t_get ();
	  否则
	    buf = (字符 *) alloca (full_len + 1);

	  /* Create shortcut header */
	  win_shortcut_hdr *shortcut_header = (win_shortcut_hdr *) buf;
	  memset (shortcut_header, 0, 大小 *shortcut_header);
	  shortcut_header->size = 大小 *shortcut_header;
	  shortcut_header->magic = GUID_shortcut;
	  shortcut_header->flags = (WSH_FLAG_DESC | WSH_FLAG_RELPATH);
	  如果 (pidl)
	    shortcut_header->flags |= WSH_FLAG_IDLIST;
	  shortcut_header->run = SW_NORMAL;
	  cp = buf + 大小 (win_shortcut_hdr);

	  /* Create IDLIST */
	  如果 (pidl)
	    {
	      *(无符号 短整型 *)cp = pidl_len;
	      memcpy (cp += 2, pidl, pidl_len);
	      cp += pidl_len;
	      CoTaskMemFree (pidl);
	    }

	  /* Create description */
	  *(无符号 短整型 *)cp = desc_len;
	  cp = stpcpy (cp += 2, desc);

	  /* Create relpath */
	  *(无符号 短整型 *)cp = relpath_len;
	  cp = stpcpy (cp += 2, relpath);

	  /* Append the POSIX path after the regular shortcut data for
	     the long path support. */
	  无符号 短整型 *plen = (无符号 短整型 *) cp;
	  cp += 2;
	  *(PWCHAR) cp = 0xfeff;		/* BOM */
	  cp += 2;
	  *plen = sys_mbstowcs ((PWCHAR) cp, NT_MAX_PATH, oldpath)
		  * 大小 (WCHAR);
	  cp += *plen;
	}
      否则 /* wsym_type == WSYM_sysfile */
	{
	  /* Default technique creating a symlink. */
	  buf = tp.t_get ();
	  cp = stpcpy (buf, SYMLINK_COOKIE);
	  *(PWCHAR) cp = 0xfeff;		/* BOM */
	  cp += 2;
	  /* Note that the terminating nul is written.  */
	  cp += sys_mbstowcs ((PWCHAR) cp, NT_MAX_PATH, oldpath)
		* 大小 (WCHAR);
	}

      OBJECT_ATTRIBUTES attr;
      IO_STATUS_BLOCK io;
      NTSTATUS status;
      ULONG access;
      HANDLE fh;

      access = DELETE | FILE_GENERIC_WRITE;
      如果 (isdevice && win32_newpath.exists ())
	{
	  status = NtOpenFile (&fh, FILE_WRITE_ATTRIBUTES,
			       win32_newpath.get_object_attr (attr,
							      sec_none_nih),
			       &io, 0, FILE_OPEN_FOR_BACKUP_INTENT);
	  如果 (!NT_SUCCESS (status))
	    {
	      __seterrno_from_nt_status (status);
	      __leave;
	    }
	  status = NtSetAttributesFile (fh, FILE_ATTRIBUTE_NORMAL);
	  NtClose (fh);
	  如果 (!NT_SUCCESS (status))
	    {
	      __seterrno_from_nt_status (status);
	      __leave;
	    }
	}
      否则 如果 (!isdevice && win32_newpath.has_acls ()
	       && !win32_newpath.isremote ())
	/* If the filesystem supports ACLs, we will overwrite the DACL after the
	   call to NtCreateFile.  This requires a handle with READ_CONTROL and
	   WRITE_DAC access, otherwise get_file_sd and set_file_sd both have to
	   open the file again.
	   FIXME: On remote NTFS shares open sometimes fails because even the
	   creator of the file doesn't have the right to change the DACL.
	   I don't know what setting that is or how to recognize such a share,
	   so for now we don't request WRITE_DAC on remote drives. */
	access |= READ_CONTROL | WRITE_DAC;

      status = NtCreateFile (&fh, access,
			     win32_newpath.get_object_attr (attr, sec_none_nih),
			     &io, NULL, FILE_ATTRIBUTE_NORMAL,
			     FILE_SHARE_VALID_FLAGS,
			     isdevice ? FILE_OVERWRITE_IF : FILE_CREATE,
			     FILE_SYNCHRONOUS_IO_NONALERT
			     | FILE_NON_DIRECTORY_FILE
			     | FILE_OPEN_FOR_BACKUP_INTENT,
			     NULL, 0);
      如果 (!NT_SUCCESS (status))
	{
	  __seterrno_from_nt_status (status);
	  __leave;
	}
      如果 (io.Information == FILE_CREATED && win32_newpath.has_acls ())
	set_created_file_access (fh, win32_newpath,
				 S_IFLNK | STD_RBITS | STD_WBITS);
      status = NtWriteFile (fh, NULL, NULL, NULL, &io, buf, cp - buf,
			    NULL, NULL);
      如果 (NT_SUCCESS (status) && io.Information == (ULONG) (cp - buf))
	{
	  status = NtSetAttributesFile (fh, wsym_type == WSYM_lnk
					    ? FILE_ATTRIBUTE_READONLY
					    : FILE_ATTRIBUTE_SYSTEM);
	  如果 (!NT_SUCCESS (status))
	    debug_printf ("Setting attributes failed, status = %y", status);
	  res = 0;
	}
      否则
	{
	  __seterrno_from_nt_status (status);
	  FILE_DISPOSITION_INFORMATION fdi = { TRUE };
	  status = NtSetInformationFile (fh, &io, &fdi, 大小 fdi,
					 FileDispositionInformation);
	  如果 (!NT_SUCCESS (status))
	    debug_printf ("Setting delete dispostion failed, status = %y",
			  status);
	}
      NtClose (fh);

    }
  __except (EFAULT) {}
  __endtry
  syscall_printf ("%d = symlink_worker(%s, %s, %d)",
		  res, oldpath, win32_newpath.get_posix (), isdevice);
  返回 res;
}

静态 布尔类型
cmp_shortcut_header (win_shortcut_hdr *file_header)
{
  /* A Cygwin or U/Win shortcut only contains a description and a relpath.
     Cygwin shortcuts also might contain an ITEMIDLIST. The run type is
     always set to SW_NORMAL. */
  返回 file_header->size == 大小 (win_shortcut_hdr)
      && !memcmp (&file_header->magic, &GUID_shortcut, 大小 GUID_shortcut)
      && (file_header->flags & ~WSH_FLAG_IDLIST)
	 == (WSH_FLAG_DESC | WSH_FLAG_RELPATH)
      && file_header->run == SW_NORMAL;
}

整数
symlink_info::check_shortcut (HANDLE h)
{
  tmp_pathbuf tp;
  win_shortcut_hdr *file_header;
  字符 *buf, *cp;
  无符号 短整型 len;
  整数 res = 0;
  NTSTATUS status;
  IO_STATUS_BLOCK io;
  FILE_STANDARD_INFORMATION fsi;
  LARGE_INTEGER off = { QuadPart:0LL };

  status = NtQueryInformationFile (h, &io, &fsi, 大小 fsi,
				   FileStandardInformation);
  如果 (!NT_SUCCESS (status))
    {
      set_error (EIO);
      返回 0;
    }
  如果 (fsi.EndOfFile.QuadPart <= (LONGLONG) 大小 (win_shortcut_hdr)
      || fsi.EndOfFile.QuadPart > 4 * 65536)
    返回 0;
  如果 (fsi.EndOfFile.LowPart < NT_MAX_PATH * 大小 (WCHAR))
    buf = (字符 *) tp.w_get ();
  否则
    buf = (字符 *) alloca (fsi.EndOfFile.LowPart + 1);
  status = NtReadFile (h, NULL, NULL, NULL, &io, buf, fsi.EndOfFile.LowPart,
		       &off, NULL);
  如果 (!NT_SUCCESS (status))
    {
      如果 (status != STATUS_END_OF_FILE)
	set_error (EIO);
      返回 0;
    }
  file_header = (win_shortcut_hdr *) buf;
  如果 (io.Information != fsi.EndOfFile.LowPart
      || !cmp_shortcut_header (file_header))
    返回 0;
  cp = buf + 大小 (win_shortcut_hdr);
  如果 (file_header->flags & WSH_FLAG_IDLIST) /* Skip ITEMIDLIST */
    cp += *(无符号 短整型 *) cp + 2;
  如果 (!(len = *(无符号 短整型 *) cp))
    返回 0;
  cp += 2;
  /* Check if this is a device file - these start with the sequence :\\ */
  如果 (strncmp (cp, ":\\", 2) == 0)
    res = strlen (strcpy (contents, cp)); /* Don't mess with device files */
  否则
    {
      /* Has appended full path?  If so, use it instead of description. */
      无符号 短整型 relpath_len = *(无符号 短整型 *) (cp + len);
      如果 (cp + len + 2 + relpath_len < buf + fsi.EndOfFile.LowPart)
	{
	  cp += len + 2 + relpath_len;
	  len = *(无符号 短整型 *) cp;
	  cp += 2;
	}
      如果 (*(PWCHAR) cp == 0xfeff)	/* BOM */
	{
	  字符 *tmpbuf = tp.c_get ();
	  如果 (sys_wcstombs (tmpbuf, NT_MAX_PATH, (PWCHAR) (cp + 2))
	      > SYMLINK_MAX)
	    返回 0;
	  res = posixify (tmpbuf);
	}
      否则 如果 (len > SYMLINK_MAX)
	返回 0;
      否则
	{
	  cp[len] = '\0';
	  res = posixify (cp);
	}
    }
  如果 (res) /* It's a symlink.  */
    path_flags (path_flags () | PATH_SYMLINK | PATH_LNK);
  返回 res;
}

整数
symlink_info::check_sysfile (HANDLE h)
{
  tmp_pathbuf tp;
  字符 cookie_buf[大小 (SYMLINK_COOKIE) - 1];
  字符 *srcbuf = tp.c_get ();
  整数 res = 0;
  NTSTATUS status;
  IO_STATUS_BLOCK io;
  布尔类型 interix_symlink = 假;
  LARGE_INTEGER off = { QuadPart:0LL };

  status = NtReadFile (h, NULL, NULL, NULL, &io, cookie_buf,
		       大小 (cookie_buf), &off, NULL);
  如果 (!NT_SUCCESS (status))
    {
      debug_printf ("ReadFile1 failed %y", status);
      如果 (status != STATUS_END_OF_FILE)
	set_error (EIO);
      返回 0;
    }
  off.QuadPart = io.Information;
  如果 (io.Information == 大小 (cookie_buf)
	   && memcmp (cookie_buf, SYMLINK_COOKIE, 大小 (cookie_buf)) == 0)
    {
      /* It's a symlink.  */
      path_flags (path_flags () | PATH_SYMLINK);
    }
  否则 如果 (io.Information == 大小 (cookie_buf)
	   && memcmp (cookie_buf, SOCKET_COOKIE, 大小 (cookie_buf)) == 0)
    path_flags (path_flags () | PATH_SOCKET);
  否则 如果 (io.Information >= 大小 (INTERIX_SYMLINK_COOKIE)
	   && memcmp (cookie_buf, INTERIX_SYMLINK_COOKIE,
		      大小 (INTERIX_SYMLINK_COOKIE) - 1) == 0)
    {
      /* It's an Interix symlink.  */
      path_flags (path_flags () | PATH_SYMLINK);
      interix_symlink = 真;
      /* Interix symlink cookies are shorter than Cygwin symlink cookies, so
	 in case of an Interix symlink cooky we have read too far into the
	 file.  Set file pointer back to the position right after the cookie. */
      off.QuadPart = 大小 (INTERIX_SYMLINK_COOKIE) - 1;
    }
  如果 (path_flags () & PATH_SYMLINK)
    {
      status = NtReadFile (h, NULL, NULL, NULL, &io, srcbuf,
			   NT_MAX_PATH, &off, NULL);
      如果 (!NT_SUCCESS (status))
	{
	  debug_printf ("ReadFile2 failed");
	  如果 (status != STATUS_END_OF_FILE)
	    set_error (EIO);
	}
      否则 如果 (*(PWCHAR) srcbuf == 0xfeff	/* BOM */
	       || interix_symlink)
	{
	  /* Add trailing 0 to Interix symlink target.  Skip BOM in Cygwin
	     symlinks. */
	  如果 (interix_symlink)
	    ((PWCHAR) srcbuf)[io.Information / 大小 (WCHAR)] = L'\0';
	  否则
	    srcbuf += 2;
	  字符 *tmpbuf = tp.c_get ();
	  如果 (sys_wcstombs (tmpbuf, NT_MAX_PATH, (PWCHAR) srcbuf)
	      > SYMLINK_MAX)
	    debug_printf ("symlink string too long");
	  否则
	    res = posixify (tmpbuf);
	}
      否则 如果 (io.Information > SYMLINK_MAX + 1)
	debug_printf ("symlink string too long");
      否则
	res = posixify (srcbuf);
    }
  返回 res;
}

类型定义 结构体 _REPARSE_APPEXECLINK_BUFFER
{
  DWORD ReparseTag;
  WORD  ReparseDataLength;
  WORD  Reserved;
  结构体 {
    DWORD Version;       /* Take member name with a grain of salt. */
    WCHAR Strings[1];    /* Four serialized, NUL-terminated WCHAR strings:
			   - Package ID
			   - Entry Point
			   - Executable Path
			   - Application Type
			   We're only interested in the Executable Path */
  } AppExecLinkReparseBuffer;
} REPARSE_APPEXECLINK_BUFFER,*PREPARSE_APPEXECLINK_BUFFER;

静态 布尔类型
check_reparse_point_string (PUNICODE_STRING subst)
{
  /* Native mount points, or native non-relative symbolic links,
     can be treated as posix symlinks only if the SubstituteName
     can be converted from a native NT object namespace name to
     a win32 name. We only know how to convert names with two
     prefixes :
       "\??\UNC\..."
       "\??\X:..."
     Other reparse points will be treated as files or
     directories, not as posix symlinks.
     */
  如果 (RtlEqualUnicodePathPrefix (subst, &ro_u_natp, FALSE))
    {
      如果 (subst->Length >= 6 * 大小(WCHAR) && subst->Buffer[5] == L':' &&
          (subst->Length == 6 * 大小(WCHAR) || subst->Buffer[6] == L'\\'))
        返回 真;
      否则 如果 (subst->Length >= 8 * 大小(WCHAR) &&
          wcsncmp (subst->Buffer + 4, L"UNC\\", 4) == 0)
        返回 真;
    }
  返回 假;
}

/* Return values:
    <0: Negative errno.
     0: Not a reparse point recognized by us.
    >0: Path flags for a recognized reparse point, always including PATH_REP.
*/
整数
check_reparse_point_target (HANDLE h, 布尔类型 remote, PREPARSE_DATA_BUFFER rp,
			    PUNICODE_STRING psymbuf)
{
  NTSTATUS status;
  IO_STATUS_BLOCK io;

  /* On remote drives or under heavy load, NtFsControlFile can return with
     STATUS_PENDING.  If so, instead of creating an event object, just set
     io.Status to an invalid value and perform a minimal wait until io.Status
     changed. */
  memset (&io, 0xff, 大小 io);
  status = NtFsControlFile (h, NULL, NULL, NULL, &io,
			    FSCTL_GET_REPARSE_POINT, NULL, 0, (LPVOID) rp,
			    MAXIMUM_REPARSE_DATA_BUFFER_SIZE);
  如果 (status == STATUS_PENDING)
    {
      当 (io.Status == (NTSTATUS) 0xffffffff)
	Sleep (1L);
      status = io.Status;
    }
  如果 (!NT_SUCCESS (status))
    {
      debug_printf ("NtFsControlFile(FSCTL_GET_REPARSE_POINT) failed, %y",
		    status);
      /* When accessing the root dir of some remote drives (observed with
	 OS X shares), the FILE_ATTRIBUTE_REPARSE_POINT flag is set, but
	 the followup call to NtFsControlFile(FSCTL_GET_REPARSE_POINT)
	 returns with STATUS_NOT_A_REPARSE_POINT.  That's quite buggy, but
	 we cope here with this scenario by not setting an error code. */
      如果 (status == STATUS_NOT_A_REPARSE_POINT)
	返回 0;
      返回 -EIO;
    }
  如果 (rp->ReparseTag == IO_REPARSE_TAG_SYMLINK)
    {
      /* Windows evaluates native symlink literally.  If a remote symlink
	 points to, say, C:\foo, it will be handled as if the target is the
	 local file C:\foo.  That comes in handy since that's how symlinks
	 are treated under POSIX as well. */
      RtlInitCountedUnicodeString (psymbuf,
		(PWCHAR)((PBYTE) rp->SymbolicLinkReparseBuffer.PathBuffer
			 + rp->SymbolicLinkReparseBuffer.SubstituteNameOffset),
		rp->SymbolicLinkReparseBuffer.SubstituteNameLength);
      如果 ((rp->SymbolicLinkReparseBuffer.Flags & SYMLINK_FLAG_RELATIVE) ||
          check_reparse_point_string (psymbuf))
	返回 PATH_SYMLINK | PATH_REP;
    }
  否则 如果 (!remote && rp->ReparseTag == IO_REPARSE_TAG_MOUNT_POINT)
    {
      /* Don't handle junctions on remote filesystems as symlinks.  This type
	 of reparse point is handled transparently by the OS so that the
	 target of the junction is the remote directory it is supposed to
	 point to.  If we handle it as symlink, it will be mistreated as
	 pointing to a dir on the local system. */
      RtlInitCountedUnicodeString (psymbuf,
		  (PWCHAR)((PBYTE) rp->MountPointReparseBuffer.PathBuffer
			   + rp->MountPointReparseBuffer.SubstituteNameOffset),
		  rp->MountPointReparseBuffer.SubstituteNameLength);
      如果 (RtlEqualUnicodePathPrefix (psymbuf, &ro_u_volume, TRUE))
	{
	  /* Volume mount point.  Not treated as symlink. The return
	     value -EPERM is a hint for the caller to treat this as a
	     volume mount point. */
	  返回 -EPERM;
	}
      如果 (check_reparse_point_string (psymbuf))
	返回 PATH_SYMLINK | PATH_REP;
    }
  否则 如果 (!remote && rp->ReparseTag == IO_REPARSE_TAG_APPEXECLINK)
    {
      /* App execution aliases are commonly used by Windows Store apps. */
      PREPARSE_APPEXECLINK_BUFFER rpl = (PREPARSE_APPEXECLINK_BUFFER) rp;
      WCHAR *buf = rpl->AppExecLinkReparseBuffer.Strings;
      DWORD size = rp->ReparseDataLength / 大小 (WCHAR), n;

      /* It seems that app execution aliases have a payload of four
	 NUL-separated wide string: package id, entry point, executable
	 and application type. We're interested in the executable. */
      循环 (整数 i = 0; i < 3 && size > 0; i++)
	{
	  n = wcsnlen (buf, size - 1);
	  如果 (i == 2 && n > 0 && n < size)
	    {
	      RtlInitCountedUnicodeString (psymbuf, buf, n * 大小 (WCHAR));
	      返回 PATH_SYMLINK | PATH_REP | PATH_APPEXECLINK;
	    }
	  如果 (i == 2)
	    中断;
	  buf += n + 1;
	  size -= n + 1;
	}
    }
  否则 如果 (rp->ReparseTag == IO_REPARSE_TAG_LX_SYMLINK)
    {
      /* WSL symlink.  Problem: We have to convert the path to UTF-16 for
	 the caller.  Reparse points are 16K max.  The buffer given to rp
	 is 32K.  So there's enough trailing space in the buffer to convert
	 to UTF-16 and let psymbuf point to it. */
      PREPARSE_LX_SYMLINK_BUFFER rpl = (PREPARSE_LX_SYMLINK_BUFFER) rp;
      字符 *path_buf = rpl->LxSymlinkReparseBuffer.PathBuffer;
      DWORD path_len = rpl->ReparseDataLength - 大小 (DWORD);
      布尔类型 full_path = 假;
      常量 size_t drv_prefix_len = strlen ("/mnt");
      PBYTE utf16_ptr;
      PWCHAR utf16_buf;
      整数 utf16_bufsize;

      /* 0-terminate path_buf for easier testing. */
      path_buf[path_len] = '\0';
      如果 (path_prefix_p ("/mnt", path_buf, drv_prefix_len, 假))
	{
	  size_t len = strlen (path_buf);

	  如果 (len <= drv_prefix_len + 1)
	    {
	      /* /mnt or /mnt/.  Replace with cygdrive prefix. */
	      stpcpy (path_buf, mount_table->cygdrive);
	      path_len = mount_table->cygdrive_len;
	      如果 (len == drv_prefix_len)
		{
		  path_buf[mount_table->cygdrive_len - 1] = '\0';
		  --path_len;
		}
	      rp->ReparseDataLength = path_len + 大小 (DWORD);
	    }
	  否则 如果 (islower (path_buf[drv_prefix_len + 1])
		   && (path_len == drv_prefix_len + 2
		       || path_buf[drv_prefix_len + 2] == '/'))
	    {
	      /* Skip forward to the slash leading the drive letter.
		 That leaves room for adding the colon. */
	      path_buf += drv_prefix_len;
	      path_len -= drv_prefix_len;
	      full_path = 真;
	    }
	}
      /* Compute buffer for path converted to UTF-16. */
      utf16_ptr = (PBYTE) rpl + 大小 (REPARSE_LX_SYMLINK_BUFFER)
		  + rp->ReparseDataLength;
      /* Skip \0-termination added above. */
      ++utf16_ptr;
      /* Make sure pointer is aligned */
      当 ((intptr_t) utf16_ptr % 大小 (WCHAR))
	++utf16_ptr;
      utf16_buf = (PWCHAR) utf16_ptr;
      utf16_bufsize = NT_MAX_PATH - (utf16_buf - (PWCHAR) rpl);
      /* Now convert path to UTF-16. */
      utf16_bufsize = MultiByteToWideChar (CP_UTF8, 0, path_buf, path_len,
					  utf16_buf, utf16_bufsize);
      如果 (utf16_bufsize)
	{
	  如果 (full_path)
	    {
	      utf16_buf[0] = utf16_buf[1];	/* Move drive letter to front */
	      utf16_buf[1] = L':';		/* Add colon */
	    }
	  RtlInitCountedUnicodeString (psymbuf, utf16_buf,
				       utf16_bufsize * 大小 (WCHAR));
	  返回 PATH_SYMLINK | PATH_REP | PATH_REP_NOAPI;
	}
      返回 -EIO;
    }
  否则 如果 (rp->ReparseTag == IO_REPARSE_TAG_CYGUNIX)
    {
      PREPARSE_GUID_DATA_BUFFER rgp = (PREPARSE_GUID_DATA_BUFFER) rp;

      如果 (memcmp (CYGWIN_SOCKET_GUID, &rgp->ReparseGuid, 大小 (GUID)) == 0)
#ifdef __WITH_AF_UNIX
	返回 PATH_SOCKET | PATH_REP | PATH_REP_NOAPI;
#else
        /* Recognize this as a reparse point but not as a socket.  */
        返回 PATH_REP | PATH_REP_NOAPI;
#endif
    }
  否则 如果 (rp->ReparseTag == IO_REPARSE_TAG_AF_UNIX)
    /* Native Windows AF_UNIX socket; recognize this as a reparse
       point but not as a socket. */
    返回 PATH_REP;
  返回 0;
}

整数
symlink_info::check_reparse_point (HANDLE h, 布尔类型 remote)
{
  tmp_pathbuf tp;
  PREPARSE_DATA_BUFFER rp = (PREPARSE_DATA_BUFFER) tp.c_get ();
  UNICODE_STRING symbuf;
  字符 srcbuf[SYMLINK_MAX + 7];

  整数 ret = check_reparse_point_target (h, remote, rp, &symbuf);
  如果 (ret <= 0)
    {
      如果 (ret == -EIO)
	{
	  set_error (EIO);
	  返回 0;
	}
      /* Maybe it's a reparse point, but it's certainly not one we recognize.
	 Drop REPARSE attribute so we don't try to use the flag accidentally.
	 It's just some arbitrary file or directory for us. */
      fileattr (fileattr () & ~FILE_ATTRIBUTE_REPARSE_POINT);
      返回 ret;
    }
  /* ret is > 0, so it's a known reparse point, path in symbuf. */
  path_flags (path_flags () | ret);
  如果 (ret & PATH_SYMLINK)
    {
      sys_wcstombs (srcbuf, SYMLINK_MAX + 7, symbuf.Buffer,
		    symbuf.Length / 大小 (WCHAR));
      /* A symlink is never a directory. */
      fileattr (fileattr () & ~FILE_ATTRIBUTE_DIRECTORY);
      返回 posixify (srcbuf);
    }
  否则
    返回 0;
}

整数
symlink_info::check_nfs_symlink (HANDLE h)
{
  tmp_pathbuf tp;
  NTSTATUS status;
  IO_STATUS_BLOCK io;
  结构体 {
    FILE_GET_EA_INFORMATION fgei;
    字符 buf[大小 (NFS_SYML_TARGET)];
  } fgei_buf;
  PFILE_FULL_EA_INFORMATION pffei;
  整数 res = 0;

  /* To find out if the file is a symlink and to get the symlink target,
     try to fetch the NfsSymlinkTargetName EA. */
  fgei_buf.fgei.NextEntryOffset = 0;
  fgei_buf.fgei.EaNameLength = 大小 (NFS_SYML_TARGET) - 1;
  stpcpy (fgei_buf.fgei.EaName, NFS_SYML_TARGET);
  pffei = (PFILE_FULL_EA_INFORMATION) tp.w_get ();
  status = NtQueryEaFile (h, &io, pffei, NT_MAX_PATH * 大小 (WCHAR), TRUE,
			  &fgei_buf.fgei, 大小 fgei_buf, NULL, TRUE);
  如果 (NT_SUCCESS (status) && pffei->EaValueLength > 0)
    {
      PWCHAR spath = (PWCHAR)
		     (pffei->EaName + pffei->EaNameLength + 1);
      res = sys_wcstombs (contents, SYMLINK_MAX + 1,
			  spath, pffei->EaValueLength);
      path_flags (path_flags () | PATH_SYMLINK);
    }
  返回 res;
}

整数
symlink_info::posixify (字符 *srcbuf)
{
  /* The definition for a path in a native symlink is a bit weird.  The Flags
     value seem to contain 0 for absolute paths (stored as NT native path)
     and 1 for relative paths.  Relative paths are paths not starting with a
     drive letter.  These are not converted to NT native, but stored as
     given.  A path starting with a single backslash is relative to the
     current drive thus a "relative" value (Flags == 1).
     Funny enough it's possible to store paths with slashes instead of
     backslashes, but they are evaluated incorrectly by subsequent Windows
     calls like CreateFile (ERROR_INVALID_NAME).  So, what we do here is to
     take paths starting with slashes at face value, evaluating them as
     Cygwin specific POSIX paths.
     A path starting with two slashes(!) or backslashes is converted into an
     NT UNC path.  Unfortunately, in contrast to POSIX rules, paths starting
     with three or more (back)slashes are also converted into UNC paths,
     just incorrectly sticking to one redundant leading backslash.  We go
     along with this behaviour to avoid scenarios in which native tools access
     other files than Cygwin.
     The above rules are used exactly the same way on Cygwin specific symlinks
     (sysfiles and shortcuts) to eliminate non-POSIX paths in the output. */

  /* Eliminate native NT prefixes. */
  如果 (srcbuf[0] == '\\' && !strncmp (srcbuf + 1, "??\\", 3))
    {
      srcbuf += 4;
      如果 (srcbuf[1] != ':') /* native UNC path */
	*(srcbuf += 2) = '\\';
    }
  如果 (isdrive (srcbuf))
    mount_table->conv_to_posix_path (srcbuf, contents, 0);
  否则 如果 (srcbuf[0] == '\\')
    {
      如果 (srcbuf[1] == '\\') /* UNC path */
	slashify (srcbuf, contents, 0);
      否则 /* Paths starting with \ are current drive relative. */
	{
	  字符 cvtbuf[SYMLINK_MAX + 1];

	  stpcpy (cvtbuf + cygheap->cwd.get_drive (cvtbuf), srcbuf);
	  mount_table->conv_to_posix_path (cvtbuf, contents, 0);
	}
    }
  否则 /* Everything else is taken as is. */
    slashify (srcbuf, contents, 0);
  返回 strlen (contents);
}

枚举
{
  SCAN_BEG,
  SCAN_LNK,
  SCAN_HASLNK,
  SCAN_JUSTCHECK,
  SCAN_JUSTCHECKTHIS, /* Never try to append a suffix. */
  SCAN_APPENDLNK,
  SCAN_DONE,
};

类 suffix_scan
{
  常量 suffix_info *suffixes, *suffixes_start;
  整数 nextstate;
  字符 *eopath;
公开:
  常量 字符 *path;
  字符 *has (常量 字符 *, 常量 suffix_info *);
  整数 next ();
  整数 lnk_match () {返回 nextstate >= SCAN_APPENDLNK;}
};

字符 *
suffix_scan::has (常量 字符 *in_path, 常量 suffix_info *in_suffixes)
{
  nextstate = SCAN_BEG;
  suffixes = suffixes_start = in_suffixes;

  常量 字符 *fname = strrchr (in_path, '\\');
  fname = fname ? fname + 1 : in_path;
  字符 *ext_here = strrchr (fname, '.');
  path = in_path;
  eopath = strchr (path, '\0');

  如果 (!ext_here)
    跳转 noext;

  如果 (suffixes)
    {
      /* Check if the extension matches a known extension */
      循环 (常量 suffix_info *ex = in_suffixes; ex->name != NULL; ex++)
	如果 (ascii_strcasematch (ext_here, ex->name))
	  {
	    nextstate = SCAN_JUSTCHECK;
	    suffixes = NULL;	/* Has an extension so don't scan for one. */
	    跳转 done;
	  }
    }

  /* Didn't match.  Use last resort -- .lnk. */
  如果 (ascii_strcasematch (ext_here, ".lnk"))
    {
      nextstate = SCAN_HASLNK;
      suffixes = NULL;
    }

 noext:
  ext_here = eopath;

 done:
  size_t namelen = eopath - fname;
  /* Avoid attaching suffixes if the resulting filename would be invalid.
     For performance reasons we don't check the length of a suffix, since
     we know that all suffixes are 4 chars in length.

     FIXME: This is not really correct.  A fully functional test should
            work on wide character paths.  This would probably also speed
	    up symlink_info::check. */
  如果 (namelen > NAME_MAX - 4)
    {
      如果 (namelen > NAME_MAX)
	返回 NULL;
      nextstate = SCAN_JUSTCHECKTHIS;
      suffixes = NULL;
    }
  返回 ext_here;
}

整数
suffix_scan::next ()
{
  循环 (;;)
    {
      如果 (!suffixes)
	开关 (nextstate)
	  {
	  情况 SCAN_BEG:
	    suffixes = suffixes_start;
	    如果 (!suffixes)
	      {
		nextstate = SCAN_LNK;
		返回 1;
	      }
	    nextstate = SCAN_DONE;
	    *eopath = '\0';
	    返回 0;
	  情况 SCAN_HASLNK:
	    nextstate = SCAN_APPENDLNK;	/* Skip SCAN_BEG */
	    返回 1;
	  情况 SCAN_JUSTCHECK:
	    nextstate = SCAN_LNK;
	    返回 1;
	  情况 SCAN_JUSTCHECKTHIS:
	    nextstate = SCAN_DONE;
	    返回 1;
	  情况 SCAN_LNK:
	  情况 SCAN_APPENDLNK:
	    nextstate = SCAN_DONE;
	    strcat (eopath, ".lnk");
	    返回 1;
	  默认:
	    *eopath = '\0';
	    返回 0;
	  }

      如果 (suffixes && suffixes->name)
	{
	  strcpy (eopath, suffixes->name);
	  suffixes++;
	  返回 1;
	}
      suffixes = NULL;
      如果 (nextstate == SCAN_BEG)
	{
	  nextstate = SCAN_LNK;
	  *eopath = '\0';
	}
    }
}

布尔类型
symlink_info::set_error (整数 in_errno)
{
  布尔类型 res;
  如果 (!(pc_flags () & PC_NO_ACCESS_CHECK)
	|| in_errno == ENAMETOOLONG || in_errno == EIO)
    {
      error (in_errno);
      res = 真;
    }
  否则 如果 (in_errno == ENOENT)
    res = 真;
  否则
    {
      fileattr (FILE_ATTRIBUTE_NORMAL);
      res = 假;
    }
  返回 res;
}

布尔类型
symlink_info::parse_device (常量 字符 *contents)
{
  字符 *endptr;
  _major_t mymajor;
  _major_t myminor;
  __mode_t mymode;

  mymajor = strtol (contents += 2, &endptr, 16);
  如果 (endptr == contents)
    返回 假;

  contents = endptr;
  myminor = strtol (++contents, &endptr, 16);
  如果 (endptr == contents)
    返回 假;

  contents = endptr;
  mymode = strtol (++contents, &endptr, 16);
  如果 (endptr == contents)
    返回 假;

  如果 ((mymode & S_IFMT) == S_IFIFO)
    dev (FH_FIFO);
  否则
    dev (FHDEV (mymajor, myminor));
  mode (mymode);
  返回 真;
}

/* Probably we have a virtual drive input path and the resulting full path
   starts with the substitution.  Retrieve the target path of the virtual
   drive and try to revert what GetFinalPathNameByHandleW did to the
   drive letter. */
静态 布尔类型
revert_virtual_drive (PUNICODE_STRING upath, PUNICODE_STRING fpath,
		      布尔类型 is_remote, ULONG ci_flag)
{
  /* Get the drive's target path. */
  WCHAR drive[3] = {(WCHAR) towupper (upath->Buffer[4]), L':', L'\0'};
  WCHAR target[MAX_PATH];
  UNICODE_STRING tpath;
  WCHAR *p;

  DWORD remlen = QueryDosDeviceW (drive, target, MAX_PATH);
  如果 (remlen < 3)
    返回 假;
  remlen -= 2; /* Two L'\0' */

  如果 (target[remlen - 1] == L'\\')
    remlen--;
  RtlInitCountedUnicodeString (&tpath, target, remlen * 大小 (WCHAR));

  常量 USHORT uncp_len = is_remote ? ro_u_uncp.Length / 大小 (WCHAR) - 1 : 0;

  如果 (is_remote)
    {
      /* target path starts with \??\UNC\. */
      如果 (RtlEqualUnicodePathPrefix (&tpath, &ro_u_uncp, TRUE))
	{
	  remlen -= uncp_len;
	  p = target + uncp_len;
	}
      /* target path starts with \Device\<redirector>. */
      否则 如果 ((p = wcschr (target, L';'))
	       && p + 3 < target + remlen
	       && wcsncmp (p + 1, drive, 2) == 0
	       && (p = wcschr (p + 3, L'\\')))
	remlen -= p - target;
      否则
	返回 假;
      如果 (wcsncasecmp (fpath->Buffer + uncp_len, p, remlen))
	返回 假;
    }
  否则 如果 (!RtlEqualUnicodePathPrefix (fpath, &tpath, TRUE))
    返回 假;
  /* Replace fpath with source drive letter and append reminder of
     final path after skipping target path */
  fpath->Buffer[4] = drive[0]; /* Drive letter */
  fpath->Buffer[5] = L':';
  WCHAR *to = fpath->Buffer + 6; /* Next to L':' */
  WCHAR *from = fpath->Buffer + uncp_len + remlen;
  memmove (to, from, (wcslen (from) + 1) * 大小 (WCHAR));
  fpath->Length -= (from - to) * 大小 (WCHAR);
  如果 (RtlEqualUnicodeString (upath, fpath, !!ci_flag))
    返回 假;
  返回 真;
}

/* Check if PATH is a symlink.  PATH must be a valid Win32 path name.

   If PATH is a symlink, put the value of the symlink--the file to
   which it points--into CONTENTS.

   Set PATH_SYMLINK if PATH is a symlink.

   If PATH is a symlink, return the length stored into CONTENTS.  If
   the inner components of PATH contain native symlinks or junctions,
   or if the drive is a virtual drive, compare PATH with the result
   returned by GetFinalPathNameByHandleA.  If they differ, store the
   final path in CONTENTS and return the negative of its length.  In
   all other cases, return 0.  */

整数
symlink_info::check (字符 *path, 常量 suffix_info *suffixes, fs_info &fs,
		     path_conv_handle &conv_hdl)
{
  整数 res;
  HANDLE h;
  NTSTATUS status;
  UNICODE_STRING upath;
  OBJECT_ATTRIBUTES attr;
  IO_STATUS_BLOCK io;
  suffix_scan suffix;
  布尔类型 had_ext;

  常量 ULONG ci_flag = cygwin_shared->obcaseinsensitive
			|| (mount_flags () & MOUNT_NOPOSIX)
			? OBJ_CASE_INSENSITIVE : 0;
  /* TODO: Temporarily do all char->UNICODE conversion here.  This should
     already be slightly faster than using Ascii functions. */
  tmp_pathbuf tp;
  tp.u_get (&upath);
  InitializeObjectAttributes (&attr, &upath, ci_flag, NULL, NULL);

  /* This label is used in case we encounter a FS which only handles
     DOS paths.  See below. */
  布尔类型 restarted = 假;
restart:

  reset ();
  h = NULL;
  res = 0;

  PVOID eabuf = &nfs_aol_ffei;
  ULONG easize = 大小 nfs_aol_ffei;

  ext_here = suffix.has (path, suffixes);
  /* If the filename is too long, don't even try. */
  如果 (!ext_here)
    {
      set_error (ENAMETOOLONG);
      跳转 file_not_symlink;
    }

  had_ext = !!*ext_here;
  path_len (ext_here - path);

  当 (suffix.next ())
    {
      res = 0;
      error (0);
      get_nt_native_path (suffix.path, upath, mount_flags () & MOUNT_DOS);
      如果 (h)
	{
	  NtClose (h);
	  h = NULL;
	}
      /* The EA given to NtCreateFile allows to get a handle to a symlink on
	 an NFS share, rather than getting a handle to the target of the
	 symlink (which would spoil the task of this method quite a bit).
	 Fortunately it's ignored on most other file systems so we don't have
	 to special case NFS too much. */
      status = NtCreateFile (&h,
			     READ_CONTROL | FILE_READ_ATTRIBUTES | FILE_READ_EA,
			     &attr, &io, NULL, 0, FILE_SHARE_VALID_FLAGS,
			     FILE_OPEN,
			     FILE_OPEN_REPARSE_POINT
			     | FILE_OPEN_FOR_BACKUP_INTENT,
			     eabuf, easize);
      debug_printf ("%y = NtCreateFile (%S)", status, &upath);
      /* No right to access EAs or EAs not supported? */
      如果 (!NT_SUCCESS (status)
	  && (status == STATUS_ACCESS_DENIED
	      || status == STATUS_EAS_NOT_SUPPORTED
	      || status == STATUS_NOT_SUPPORTED
	      || status == STATUS_INVALID_NETWORK_RESPONSE
	      /* Or a bug in Samba 3.2.x (x <= 7) when accessing a share's
		 root dir which has EAs enabled? */
	      || status == STATUS_INVALID_PARAMETER))
	{
	  /* If EAs are not supported, there's no sense to check them again
	     with suffixes attached.  So we set eabuf/easize to 0 here once. */
	  如果 (status == STATUS_EAS_NOT_SUPPORTED
	      || status == STATUS_NOT_SUPPORTED)
	    {
	      eabuf = NULL;
	      easize = 0;
	    }
	  status = NtOpenFile (&h, READ_CONTROL | FILE_READ_ATTRIBUTES,
			       &attr, &io, FILE_SHARE_VALID_FLAGS,
			       FILE_OPEN_NO_RECALL
			       | FILE_OPEN_REPARSE_POINT
			       | FILE_OPEN_FOR_BACKUP_INTENT);
	  debug_printf ("%y = NtOpenFile (no-EAs %S)", status, &upath);
	}
      如果 (status == STATUS_OBJECT_NAME_NOT_FOUND)
	{
	  /* There are filesystems out in the wild (Netapp, NWFS, and others)
	     which are uncapable of generating pathnames outside the Win32
	     rules.  That means, filenames on these FSes must not have a
	     leading space or trailing dots and spaces.  This code snippet
	     manages them.  I really hope it's streamlined enough not to
	     slow down normal operation.  This extra check only kicks in if
	     we encountered a STATUS_OBJECT_NAME_NOT_FOUND *and* we didn't
	     already attach a suffix. */
	  如果 (!restarted && !*ext_here && ext_here[-1] != '\\'
	      && !(mount_flags () & MOUNT_DOS))
	    {
	      /* Check for trailing dot or space or leading space in
		 last component. */
	      字符 *p = ext_here - 1;
	      如果 (*p != '.' && *p != ' ')
		{
		  当 (*--p != '\\')
		    assert(p >= path);
		  如果 (*++p != ' ')
		    p = NULL;
		}
	      如果 (p)
		{
		  /* If so, check if file resides on one of the known broken
		     FSes only supporting filenames following DOS rules. */
		  fs.update (&upath, NULL);
		  如果 (fs.has_dos_filenames_only ())
		    {
		      /* If so, try again.  Since we now know the FS, the
			 filenames will be tweaked to follow DOS rules via the
			 third parameter in the call to get_nt_native_path. */
		      mount_flags (mount_flags () | MOUNT_DOS);
		      restarted = 真;
		      跳转 restart;
		    }
		}
	    }
	}
      否则 如果 (status == STATUS_NETWORK_OPEN_RESTRICTION
	       || status == STATUS_SYMLINK_CLASS_DISABLED)
	{
	  /* These status codes are returned if you try to open a native
	     symlink and the usage of this kind of symlink is forbidden
	     (see fsutil).  Since we can't open them at all, not even for
	     stat purposes, we have to return a POSIX error code which is
	     at least a bit helpful.

	     Additionally Windows 8 introduces a bug in NFS: If you have
	     a symlink to a directory, with symlinks underneath, resolving
	     the second level of symlinks fails if remote->remote symlinks
	     are disabled in fsutil.  Unfortunately that's the default. */
	  set_error (ELOOP);
	  中断;
	}

      如果 (NT_SUCCESS (status)
	  /* Check file system while we're having the file open anyway.
	     This speeds up path_conv noticably (~10%). */
	  && (fs.inited () || fs.update (&upath, h)))
	{
	  status = conv_hdl.get_finfo (h, fs.is_nfs ());
	  如果 (NT_SUCCESS (status))
	    fileattr (conv_hdl.get_dosattr (h, fs.is_nfs ()));
	}
      如果 (!NT_SUCCESS (status))
	{
	  debug_printf ("%y = NtQueryInformationFile (%S)", status, &upath);
	  fileattr (INVALID_FILE_ATTRIBUTES);

	  /* One of the inner path components is invalid, or the path contains
	     invalid characters.  Bail out with ENOENT.

	     STATUS_IO_REPARSE_TAG_NOT_HANDLED is returned when trying to
	     traversing a WSL symlink.  For all practical purposes it's
	     equivalent to traversing SYSTEM- or LNK-type symlink returning
	     STATUS_OBJECT_PATH_NOT_FOUND.

	     Note that additional STATUS_OBJECT_PATH_INVALID and
	     STATUS_OBJECT_PATH_SYNTAX_BAD status codes exist.  The first one
	     is seemingly not generated by NtQueryInformationFile, the latter
	     is only generated if the path is no absolute path within the
	     NT name space, which should not happen and would point to an
	     error in get_nt_native_path.  Both status codes are deliberately
	     not tested here unless proved necessary. */
	  如果 (status == STATUS_OBJECT_PATH_NOT_FOUND
	      || status == STATUS_IO_REPARSE_TAG_NOT_HANDLED
	      || status == STATUS_OBJECT_NAME_INVALID
	      || status == STATUS_BAD_NETWORK_PATH
	      || status == STATUS_BAD_NETWORK_NAME
	      || status == STATUS_NO_MEDIA_IN_DEVICE)
	    {
	      set_error (ENOENT);
	      如果 (ext_tacked_on () && !had_ext)
		{
		  *ext_here = '\0';
		  ext_tacked_on (假);
		  ext_here = NULL;
		  path_len (0);
		}
	      跳转 file_not_symlink;
	    }
	  如果 (status != STATUS_OBJECT_NAME_NOT_FOUND
	      && status != STATUS_NO_SUCH_FILE) /* ENOENT on NFS or 9x share */
	    {
	      /* The file exists, but the user can't access it for one reason
		 or the other.  To get the file attributes we try to access the
		 information by opening the parent directory and getting the
		 file attributes using a matching NtQueryDirectoryFile call. */
	      UNICODE_STRING dirname, basename;
	      OBJECT_ATTRIBUTES dattr;
	      HANDLE dir;
	      结构体 {
		FILE_ID_BOTH_DIR_INFORMATION fdi;
		WCHAR dummy_buf[NAME_MAX + 1];
	      } fdi_buf;

	      RtlSplitUnicodePath (&upath, &dirname, &basename);
	      InitializeObjectAttributes (&dattr, &dirname, ci_flag,
					  NULL, NULL);
	      status = NtOpenFile (&dir, SYNCHRONIZE | FILE_LIST_DIRECTORY,
				   &dattr, &io, FILE_SHARE_VALID_FLAGS,
				   FILE_SYNCHRONOUS_IO_NONALERT
				   | FILE_OPEN_FOR_BACKUP_INTENT
				   | FILE_DIRECTORY_FILE);
	      如果 (!NT_SUCCESS (status))
		{
		  debug_printf ("%y = NtOpenFile(%S)", status, &dirname);
		  /* There's a special case if the file is itself the root
		     of a drive which is not accessible by the current user.
		     This case is only recognized by the length of the
		     basename part.  If it's 0, the incoming file is the
		     root of a drive.  So we at least know it's a directory. */
		  如果 (basename.Length)
		    fileattr (FILE_ATTRIBUTE_DIRECTORY);
		  否则
		    {
		      fileattr (0);
		      set_error (geterrno_from_nt_status (status));
		    }
		}
	      否则
		{
		  status = NtQueryDirectoryFile (dir, NULL, NULL, NULL, &io,
						 &fdi_buf, 大小 fdi_buf,
						 FileIdBothDirectoryInformation,
						 TRUE, &basename, TRUE);
		  /* Take the opportunity to check file system while we're
		     having the handle to the parent dir. */
		  fs.update (&upath, dir);
		  NtClose (dir);
		  如果 (!NT_SUCCESS (status))
		    {
		      debug_printf ("%y = NtQueryDirectoryFile(%S)",
				    status, &dirname);
		      如果 (status == STATUS_NO_SUCH_FILE)
			{
			  /* This can happen when trying to access files
			     which match DOS device names on SMB shares.
			     NtOpenFile failed with STATUS_ACCESS_DENIED,
			     but the NtQueryDirectoryFile tells us the
			     file doesn't exist.  We're suspicious in this
			     case and retry with the next suffix instead of
			     just giving up. */
			  set_error (ENOENT);
			  继续;
			}
		      fileattr (0);
		    }
		  否则
		    {
		      PFILE_ALL_INFORMATION pfai = conv_hdl.fai ();

		      fileattr (fdi_buf.fdi.FileAttributes);
		      memcpy (&pfai->BasicInformation.CreationTime,
			      &fdi_buf.fdi.CreationTime,
			      4 * 大小 (LARGE_INTEGER));
		      pfai->BasicInformation.FileAttributes = fileattr ();
		      pfai->StandardInformation.AllocationSize.QuadPart
			= fdi_buf.fdi.AllocationSize.QuadPart;
		      pfai->StandardInformation.EndOfFile.QuadPart
			= fdi_buf.fdi.EndOfFile.QuadPart;
		      pfai->StandardInformation.NumberOfLinks = 1;
		      pfai->InternalInformation.IndexNumber.QuadPart
			= fdi_buf.fdi.FileId.QuadPart;
		    }
		}
	      ext_tacked_on (!!*ext_here);
	      跳转 file_not_symlink;
	    }
	  set_error (ENOENT);
	  继续;
	}

      ext_tacked_on (!!*ext_here);
      /* Don't allow to returns directories with appended suffix.  If we found
	 a directory with a suffix which has been appended here, then this
	 directory doesn't match the request.  So, just do as usual if file
	 hasn't been found. */
      如果 (ext_tacked_on () && !had_ext
	  && (fileattr () & FILE_ATTRIBUTE_DIRECTORY))
	{
	  fileattr (INVALID_FILE_ATTRIBUTES);
	  set_error (ENOENT);
	  继续;
	}

      /* Consider the situation where a virtual drive points to a native
         symlink.  Opening the virtual drive with FILE_OPEN_REPARSE_POINT
	 actually opens the symlink.  If this symlink points to another
	 directory using a relative path, symlink evaluation goes totally
	 awry.  We never want a virtual drive evaluated as symlink. */
      如果 (upath.Length <= 14)
	跳转 file_not_symlink;

      /* Offline files, even if reparse points, are not symlinks. */
      如果 (isoffline (fileattr ()))
	跳转 file_not_symlink;

      /* Reparse points are potentially symlinks.  This check must be
	 performed before checking the SYSTEM attribute for sysfile
	 symlinks, since reparse points can have this flag set, too. */
      如果 (fileattr () & FILE_ATTRIBUTE_REPARSE_POINT)
	{
	  res = check_reparse_point (h, fs.is_remote_drive ());
	  如果 (res > 0)
	    {
	      /* A symlink is never a directory. */
	      conv_hdl.fai ()->BasicInformation.FileAttributes
		&= ~FILE_ATTRIBUTE_DIRECTORY;
	      中断;
	    }
	  否则 如果 (res == 0 && (path_flags () & PATH_REP))
	    /* Known reparse point but not a symlink. */
	    跳转 file_not_symlink;
	  否则
	    {
	      /* Volume moint point or unrecognized reparse point type.
		 Make sure the open handle is not used in later stat calls.
		 The handle has been opened with the FILE_OPEN_REPARSE_POINT
		 flag, so it's a handle to the reparse point, not a handle
		 to the volumes root dir. */
	      pc_flags (pc_flags () & ~PC_KEEP_HANDLE);
	      /* Volume mount point:  The filesystem information for the top
		 level directory should be for the volume top level directory,
		 rather than for the reparse point itself.  So we fetch the
		 filesystem information again, but with a NULL handle.
		 This does what we want because fs_info::update opens the
		 handle without FILE_OPEN_REPARSE_POINT. */
	      如果 (res < 0)
		fs.update (&upath, NULL);
	    }
	}

      /* Windows shortcuts are potentially treated as symlinks.  Valid Cygwin
	 & U/WIN shortcuts are R/O, but definitely not directories. */
      否则 如果 ((fileattr () & (FILE_ATTRIBUTE_READONLY
			       | FILE_ATTRIBUTE_DIRECTORY))
	       == FILE_ATTRIBUTE_READONLY
	       && suffix.lnk_match ())
	{
	  HANDLE sym_h;

	  status = NtOpenFile (&sym_h, SYNCHRONIZE | GENERIC_READ, &attr, &io,
			       FILE_SHARE_VALID_FLAGS,
			       FILE_OPEN_NO_RECALL
			       | FILE_OPEN_FOR_BACKUP_INTENT
			       | FILE_SYNCHRONOUS_IO_NONALERT);
	  如果 (!NT_SUCCESS (status))
	    res = 0;
	  否则
	    {
	      res = check_shortcut (sym_h);
	      NtClose (sym_h);
	    }
	  如果 (!res)
	    {
	      /* If searching for `foo' and then finding a `foo.lnk' which
		 is no shortcut, return the same as if file not found. */
	      如果 (ext_tacked_on ())
		{
		  fileattr (INVALID_FILE_ATTRIBUTES);
		  set_error (ENOENT);
		  继续;
		}
	    }
	  否则 如果 (contents[0] != ':' || contents[1] != '\\'
		   || !parse_device (contents))
	    中断;
	  如果 (fs.is_nfs () && dev () == FH_FIFO)
	    {
	      conv_hdl.nfsattr ()->type = NF3FIFO;
	      conv_hdl.nfsattr ()->mode = mode ();
	      conv_hdl.nfsattr ()->size = 0;
	      /* Marker for fhandler_base::fstat_by_nfs_ea not to override
		 the cached fattr3 data with fresh data from the filesystem,
		 even if the handle is used for other purposes than stat. */
	      conv_hdl.nfsattr ()->filler1 = NF3FIFO;
	    }
	}

      /* If searching for `foo' and then finding a `foo.lnk' which is
	 no shortcut, return the same as if file not found. */
      否则 如果 (suffix.lnk_match () && ext_tacked_on ())
	{
	  fileattr (INVALID_FILE_ATTRIBUTES);
	  set_error (ENOENT);
	  继续;
	}

      /* This is the old Cygwin method creating symlinks.  A symlink will
	 have the `system' file attribute.  Only files can be symlinks
	 (which can be symlinks to directories). */
      否则 如果 ((fileattr () & (FILE_ATTRIBUTE_SYSTEM
			       | FILE_ATTRIBUTE_DIRECTORY))
	       == FILE_ATTRIBUTE_SYSTEM)
	{
	  HANDLE sym_h;

	  status = NtOpenFile (&sym_h, SYNCHRONIZE | GENERIC_READ, &attr, &io,
			       FILE_SHARE_VALID_FLAGS,
			       FILE_OPEN_NO_RECALL
			       | FILE_OPEN_FOR_BACKUP_INTENT
			       | FILE_SYNCHRONOUS_IO_NONALERT);

	  如果 (!NT_SUCCESS (status))
	    res = 0;
	  否则
	    {
	      res = check_sysfile (sym_h);
	      NtClose (sym_h);
	    }
	  如果 (res)
	    中断;
	}

      /* If the file is on an NFS share and could be opened with extended
	 attributes, check if it's a symlink or FIFO. */
      否则 如果 (fs.is_nfs ())
	{
	  /* Make sure filler1 is 0, so we can use it safely as a marker. */
	  conv_hdl.nfsattr ()->filler1 = 0;
	  开关 (conv_hdl.nfsattr ()->type & 7)
	    {
	    情况 NF3LNK:
	      res = check_nfs_symlink (h);
	      中断;
	    情况 NF3FIFO:
	      /* Enable real FIFOs recognized as such. */
	      dev (FH_FIFO);
	      mode (S_IFIFO | (conv_hdl.nfsattr ()->mode & ~S_IFMT));
	      中断;
	    默认:
	      中断;
	    }
	  如果 (res)
	    中断;
	}

      /* Check if the inner path components contain native symlinks or
	 junctions, or if the drive is a virtual drive.  Compare incoming
	 path with path returned by GetFinalPathNameByHandleA.  If they
	 differ, return the final path as symlink content and set symlen
	 to a negative value.  This forces path_conv::check to restart
	 symlink evaluation with the new path. */
      如果 (nativeinnerlinks
	  && (pc_flags () & (PC_SYM_FOLLOW | PC_SYM_NOFOLLOW_REP))
	      == PC_SYM_FOLLOW)
	{
	  PWCHAR fpbuf = tp.w_get ();
	  DWORD ret;

	  ret = GetFinalPathNameByHandleW (h, fpbuf, NT_MAX_PATH, 0);
	  如果 (ret)
	    {
	      UNICODE_STRING fpath;

	      /* If incoming path has no trailing backslash, but final path
		 has one, drop trailing backslash from final path so the
		 below string comparison has a chance to succeed.
		 On the contrary, if incoming path has trailing backslash,
		 but final path does not have one, add trailing backslash
		 to the final path. */
	      如果 (upath.Buffer[(upath.Length - 1) / 大小 (WCHAR)] != L'\\'
		  && fpbuf[ret - 1] == L'\\')
                fpbuf[--ret] = L'\0';
	      如果 (upath.Buffer[(upath.Length - 1) / 大小 (WCHAR)] == L'\\'
		  && fpbuf[ret - 1] != L'\\' && ret < NT_MAX_PATH - 1)
		{
		  fpbuf[ret++] = L'\\';
		  fpbuf[ret] = L'\0';
		}
	      fpbuf[1] = L'?';	/* \\?\ --> \??\ */
	      RtlInitCountedUnicodeString (&fpath, fpbuf, ret * 大小 (WCHAR));
	      如果 (!RtlEqualUnicodeString (&upath, &fpath, !!ci_flag))
	        {
		  /* If the incoming path is a local drive letter path... */
		  如果 (!RtlEqualUnicodePathPrefix (&upath, &ro_u_uncp, TRUE))
		    {
		      /* ...and the final path is an UNC path, revert to the
			 drive letter path syntax. */
		      如果 (RtlEqualUnicodePathPrefix (&fpath, &ro_u_uncp, TRUE))
			{
			  如果 (!revert_virtual_drive (&upath, &fpath, 真,
						     ci_flag))
			    跳转 file_not_symlink;
			}
		      /* ...otherwise, if the final path changes the drive
			 letter, let revert_virtual_drive check for a
			 virtual drive and revert that. */
		      否则 如果 (upath.Buffer[5] == L':'
			       && (WCHAR) towupper (upath.Buffer[4])
				  != (WCHAR) towupper (fpath.Buffer[4]))
			{
			  如果 (!revert_virtual_drive (&upath, &fpath, 假,
						     ci_flag))
			    跳转 file_not_symlink;
			}
		    }
		  /* upath.Buffer is big enough and unused from this point on.
		     Reuse it here, avoiding yet another buffer allocation. */
		  字符 *nfpath = (字符 *) upath.Buffer;
		  sys_wcstombs (nfpath, NT_MAX_PATH, fpbuf);
		  /* For final paths differing in inner path components return
		     length as negative value.  This informs path_conv::check
		     to skip realpath handling on the last path component. */
		  res = -posixify (nfpath);
		  中断;
	        }
	    }
	}

    /* Normal file. */
    file_not_symlink:
      issymlink (假);
      syscall_printf ("%s", isdevice () ? "is a device" : "not a symlink");
      res = 0;
      中断;
    }

  如果 (h)
    {
      如果 (pc_flags () & PC_KEEP_HANDLE)
	conv_hdl.set (h);
      否则
	NtClose (h);
    }

  syscall_printf ("%d = symlink.check(%s, %p) (mount_flags %y, path_flags %y)",
		  res, suffix.path, contents, mount_flags (), path_flags ());
  返回 res;
}

/* "path" is the path in a virtual symlink.  Set a symlink_info struct from
   that and proceed with further path checking afterwards. */
整数
symlink_info::set (字符 *path)
{
  strcpy (contents, path);
  mount_flags (0);
  path_flags (PATH_SYMLINK);
  fileattr (FILE_ATTRIBUTE_NORMAL);
  error (0);
  issymlink (真);
  ext_tacked_on (假);
  ext_here = NULL;
  path_len (0);
  dev (FH_NADA);
  返回 strlen (path);
}

/* readlink system call */

外部 "C" ssize_t
readlink (常量 字符 *__restrict path, 字符 *__restrict buf, size_t buflen)
{
  如果 (buflen < 0)
    {
      set_errno (ENAMETOOLONG);
      返回 -1;
    }

  path_conv pathbuf (path, PC_SYM_CONTENTS, stat_suffixes);

  如果 (pathbuf.error)
    {
      set_errno (pathbuf.error);
      syscall_printf ("-1 = readlink (%s, %p, %lu)", path, buf, buflen);
      返回 -1;
    }

  如果 (!pathbuf.exists ())
    {
      set_errno (ENOENT);
      返回 -1;
    }

  如果 (!pathbuf.issymlink ())
    {
      如果 (pathbuf.exists ())
	set_errno (EINVAL);
      返回 -1;
    }

  size_t pathbuf_len = strlen (pathbuf.get_win32 ());
  ssize_t len = MIN (buflen, pathbuf_len);
  memcpy (buf, pathbuf.get_win32 (), len);

  /* errno set by symlink.check if error */
  返回 len;
}

/* Some programs rely on st_dev/st_ino being unique for each file.
   Hash the path name and hope for the best.  The hash arg is not
   always initialized to zero since readdir needs to compute the
   dirent ino_t based on a combination of the hash of the directory
   done during the opendir call and the hash or the filename within
   the directory.  FIXME: Not bullet-proof. */
/* Cygwin internal */
ino_t
hash_path_name (ino_t hash, PUNICODE_STRING name)
{
  如果 (name->Length == 0)
    返回 hash;

  /* Build up hash. Name is already normalized */
  USHORT len = name->Length / 大小 (WCHAR);
  循环 (USHORT idx = 0; idx < len; ++idx)
    hash = RtlUpcaseUnicodeChar (name->Buffer[idx])
	   + (hash << 6) + (hash << 16) - hash;
  返回 hash;
}

ino_t
hash_path_name (ino_t hash, PCWSTR name)
{
  UNICODE_STRING uname;
  RtlInitUnicodeString (&uname, name);
  返回 hash_path_name (hash, &uname);
}

ino_t
hash_path_name (ino_t hash, 常量 字符 *name)
{
  UNICODE_STRING uname;
  tmp_pathbuf tp;

  tp.u_get (&uname);
  sys_mbstouni (&uname, HEAP_NOTHEAP, name);
  ino_t ret = hash_path_name (hash, &uname);
  返回 ret;
}

外部 "C" 字符 *
getcwd (字符 *buf, size_t ulen)
{
  字符* res = NULL;

  __try
    {
      如果 (ulen == 0 && buf)
	set_errno (EINVAL);
      否则
	res = cygheap->cwd.get (buf, 1, 1, ulen);
    }
  __except (EFAULT) {}
  __endtry
  返回 res;
}

/* getwd: Legacy. */
外部 "C" 字符 *
getwd (字符 *buf)
{
  返回 getcwd (buf, PATH_MAX + 1);  /*Per SuSv3!*/
}

外部 "C" 字符 *
get_current_dir_name (空)
{
  常量 字符 *pwd = getenv ("PWD");
  字符 *cwd = getcwd (NULL, 0);
  结构体 stat pwdbuf, cwdbuf;

  如果 (pwd && strcmp (pwd, cwd) != 0
      && stat (pwd, &pwdbuf) == 0
      && stat (cwd, &cwdbuf) == 0
      && pwdbuf.st_dev == cwdbuf.st_dev
      && pwdbuf.st_ino == cwdbuf.st_ino)
    {
      cwd = (字符 *) realloc (cwd, strlen (pwd) + 1);
      strcpy (cwd, pwd);
    }

  返回 cwd;
}

/* chdir: POSIX 5.2.1.1 */
外部 "C" 整数
chdir (常量 字符 *in_dir)
{
  整数 res = -1;

  __try
    {
      如果 (!*in_dir)
	{
	  set_errno (ENOENT);
	  __leave;
	}

      syscall_printf ("dir '%s'", in_dir);

      /* Convert path.  PC_NONULLEMPTY ensures that we don't check for
	 NULL/empty/invalid again. */
      path_conv path (in_dir, PC_SYM_FOLLOW | PC_POSIX | PC_NONULLEMPTY);
      如果 (path.error)
	{
	  set_errno (path.error);
	  syscall_printf ("-1 = chdir (%s)", in_dir);
	  __leave;
	}

      常量 字符 *posix_cwd = NULL;
      dev_t devn = path.get_device ();
      如果 (!path.exists ())
	set_errno (ENOENT);
      否则 如果 (!path.isdir ())
	set_errno (ENOTDIR);
      否则 如果 (!isvirtual_dev (devn))
	{
	  /* The sequence chdir("xx"); chdir(".."); must be a noop if xx
	     is not a symlink. This is exploited by find.exe.
	     The posix_cwd is just path.get_posix ().
	     In other cases we let cwd.set obtain the Posix path through
	     the mount table. */
	  如果 (!isdrive (path.get_posix ()))
	    posix_cwd = path.get_posix ();
	  res = 0;
	}
      否则
       {
	 posix_cwd = path.get_posix ();
	 res = 0;
       }

      如果 (!res)
	res = cygheap->cwd.set (&path, posix_cwd);

      /* Note that we're accessing cwd.posix without a lock here.
	 I didn't think it was worth locking just for strace. */
      syscall_printf ("%R = chdir() cygheap->cwd.posix '%s' native '%S'", res,
		      cygheap->cwd.get_posix (), path.get_nt_native_path ());
    }
  __except (EFAULT)
    {
      res = -1;
    }
  __endtry
  返回 res;
}

外部 "C" 整数
fchdir (整数 fd)
{
  整数 res;
  cygheap_fdget cfd (fd);
  如果 (cfd >= 0)
    res = chdir (cfd->get_name ());
  否则
    res = -1;

  syscall_printf ("%R = fchdir(%d)", res, fd);
  返回 res;
}

//
// Important: If returned pointer == arg, then this function
//            did not malloc that pointer; otherwise free it.
//
外部 "C" 字符 *
arg_heuristic_with_exclusions (字符 常量 * 常量 arg, 字符 常量 * exclusions, size_t exclusions_count)
{
  字符 *arg_result;

  // Must return something ..
  size_t arglen = (arg ? strlen (arg): 0);
  
  如果 (arglen == 0 || !arg)
  {
    arg_result = (字符 *)malloc (大小 (字符));
    arg_result[0] = '\0';
    返回 arg_result;
  }

  循环 (size_t excl = 0; excl < exclusions_count; ++excl)
    {
      /* Since we've got regex linked we should maybe switch to that, but
         running regexes for every argument could be too slow. */
      如果 ( strcmp (exclusions, "*") == 0 || (strlen (exclusions) && strstr (arg, exclusions) == arg) )
        返回 (字符*)arg;
      exclusions += strlen (exclusions) + 1;
    }

  // Leave enough room for at least 16 path elements; we might be converting
  // a path list.
  size_t stack_len = arglen + 16 * MAX_PATH;
  字符 * stack_path = (字符 *)malloc (stack_len);
  如果 (!stack_path)
    {
      debug_printf ("out of stack space?");
      返回 (字符 *)arg;
    }
  memset (stack_path, 0, MAX_PATH);
  convert (stack_path, stack_len - 1, arg);
  debug_printf ("convert()'ed: %s (length %d)\n.....->: %s", arg, arglen, stack_path);
  // Don't allocate memory if no conversion happened.
  如果 (!strcmp (arg, stack_path))
    {
      如果 (arg != stack_path)
        {
          free (stack_path);
        }
      返回 ((字符 *)arg);
    }
  arg_result = (字符 *)realloc (stack_path, strlen (stack_path)+1);
  // Windows doesn't like empty entries in PATH env. variables (;;)
  字符* semisemi = strstr(arg_result, ";;");
  当 (semisemi)
    {
      memmove(semisemi, semisemi+1, strlen(semisemi));
      semisemi = strstr(semisemi, ";;");
    }
  返回 arg_result;
}

外部 "C" 字符 *
arg_heuristic (字符 常量 * 常量 arg)
{
  返回 arg_heuristic_with_exclusions (arg, NULL, 0);
}


/******************** Exported Path Routines *********************/

/* Cover functions to the path conversion routines.
   These are exported to the world as cygwin_foo by cygwin.din.  */

#define return_with_errno(x) \
  do {\
    int err = (x);\
    if (!err)\
     return 0;\
    set_errno (err);\
    return -1;\
  } while (0)

外部 "C" ssize_t
rywin_conv_path (cygwin_conv_path_t what, 常量 空 *from, 空 *to,
		  size_t size)
{
  tmp_pathbuf tp;
  path_conv p;
  size_t lsiz = 0;
  字符 *buf = NULL;
  PWCHAR path = NULL;
  整数 error = 0;
  整数 how = what & CCP_CONVFLAGS_MASK;
  what &= CCP_CONVTYPE_MASK;
  整数 ret = -1;
  布尔类型 prependglobalroot = 假;

  __try
    {
      如果 (!from)
	{
	  set_errno (EINVAL);
	  __leave;
	}

      开关 (what)
	{
	情况 CCP_POSIX_TO_WIN_A:
	  {
	    p.check ((常量 字符 *) from,
		     PC_POSIX | PC_SYM_FOLLOW | PC_SYM_NOFOLLOW_REP
		     | PC_NO_ACCESS_CHECK
		     | ((how & CCP_RELATIVE) ? PC_NOFULL : 0), stat_suffixes);
	    如果 (p.error)
	      {
	        set_errno (p.error);
		__leave;
	      }
	    PUNICODE_STRING up = p.get_nt_native_path ();
	    buf = tp.c_get ();
	    sys_wcstombs (buf, NT_MAX_PATH,
			  up->Buffer, up->Length / 大小 (WCHAR));
	    /* Convert native path to standard DOS path. */
	    如果 (!strncmp (buf, "\\??\\", 4))
	      {
		buf += 4;
		如果 (buf[1] != ':') /* native UNC path */
		  *(buf += 2) = '\\';
	      }
	    否则 如果 (*buf == '\\')
	      {
		/* Device name points to somewhere else in the NT namespace.
		   Use GLOBALROOT prefix to convert to Win32 path. */
		字符 *p = buf + sys_wcstombs (buf, NT_MAX_PATH,
					      ro_u_globalroot.Buffer,
					      ro_u_globalroot.Length
					      / 大小 (WCHAR));
		sys_wcstombs (p, NT_MAX_PATH - (p - buf),
			      up->Buffer, up->Length / 大小 (WCHAR));
	      }
	    lsiz = strlen (buf) + 1;
	    /* TODO: Incoming "." is a special case which leads to a trailing
	       backslash ".\\" in the Win32 path.  That's a result of the
	       conversion in normalize_posix_path.  This should not occur
	       so the below code is just a band-aid. */
	    如果 ((how & CCP_RELATIVE) && !strcmp ((常量 字符 *) from, ".")
		&& !strcmp (buf, ".\\"))
	      {
		lsiz = 2;
		buf[1] = '\0';
	      }
	  }
	  中断;
	情况 CCP_POSIX_TO_WIN_W:
	  p.check ((常量 字符 *) from,
		   PC_POSIX | PC_SYM_FOLLOW | PC_SYM_NOFOLLOW_REP
		   | PC_NO_ACCESS_CHECK
		   | ((how & CCP_RELATIVE) ? PC_NOFULL : 0), stat_suffixes);
	  如果 (p.error)
	    {
	      set_errno (p.error);
	      __leave;
	    }
	  /* Relative Windows paths are always restricted to MAX_PATH chars. */
	  如果 ((how & CCP_RELATIVE) && !isabspath (p.get_win32 ())
	      && sys_mbstowcs (NULL, 0, p.get_win32 ()) > MAX_PATH)
	    {
	      /* Recreate as absolute path. */
	      p.check ((常量 字符 *) from, PC_POSIX | PC_SYM_FOLLOW
					    | PC_NO_ACCESS_CHECK);
	      如果 (p.error)
		{
		  set_errno (p.error);
		  __leave;
		}
	    }
	  lsiz = p.get_wide_win32_path_len () + 1;
	  path = p.get_nt_native_path ()->Buffer;

	  /* Convert native path to standard DOS path. */
	  如果 (!wcsncmp (path, L"\\??\\", 4))
	    {
	      path[1] = L'\\';

	      /* Drop long path prefix for short pathnames.  Unfortunately there's
		 quite a bunch of Win32 functions, especially in user32.dll,
		 apparently, which don't grok long path names at all, not even
		 in the UNICODE API. */
	      如果 ((path[5] == L':' && lsiz <= MAX_PATH + 4)
		  || (!wcsncmp (path + 4, L"UNC\\", 4) && lsiz <= MAX_PATH + 6))
		{
		  path += 4;
		  lsiz -= 4;
		  如果 (path[1] != L':')
		    {
		      *(path += 2) = '\\';
		      lsiz -= 2;
		    }
		}
	    }
	  否则 如果 (*path == L'\\')
	    {
	      /* Device name points to somewhere else in the NT namespace.
		 Use GLOBALROOT prefix to convert to Win32 path. */
	      prependglobalroot = 真;
	      lsiz += ro_u_globalroot.Length / 大小 (WCHAR);
	    }
	  /* TODO: Same ".\\" band-aid as in CCP_POSIX_TO_WIN_A case. */
	  如果 ((how & CCP_RELATIVE) && !strcmp ((常量 字符 *) from, ".")
	      && !wcscmp (path, L".\\"))
	    {
	      lsiz = 2;
	      path[1] = L'\0';
	    }
	  lsiz *= 大小 (WCHAR);
	  中断;
	情况 CCP_WIN_A_TO_POSIX:
	  buf = tp.c_get ();
	  error = mount_table->conv_to_posix_path ((常量 字符 *) from, buf,
						   how | __CCP_APP_SLASH);
	  如果 (error)
	    {
	      set_errno (p.error);
	      __leave;
	    }
	  lsiz = strlen (buf) + 1;
	  中断;
	情况 CCP_WIN_W_TO_POSIX:
	  buf = tp.c_get ();
	  error = mount_table->conv_to_posix_path ((常量 PWCHAR) from, buf,
						   how | __CCP_APP_SLASH);
	  如果 (error)
	    {
	      set_errno (error);
	      __leave;
	    }
	  lsiz = strlen (buf) + 1;
	  中断;
	默认:
	  set_errno (EINVAL);
	  __leave;
	}
      如果 (!size)
	{
	  ret = lsiz;
	  __leave;
	}
      如果 (size < lsiz)
	{
	  set_errno (ENOSPC);
	  __leave;
	}
      开关 (what)
	{
	情况 CCP_POSIX_TO_WIN_A:
	情况 CCP_WIN_A_TO_POSIX:
	情况 CCP_WIN_W_TO_POSIX:
	  stpcpy ((字符 *) to, buf);
	  中断;
	情况 CCP_POSIX_TO_WIN_W:
	  如果 (prependglobalroot)
	    to = (空 *) wcpcpy ((PWCHAR) to, ro_u_globalroot.Buffer);
	  wcpcpy ((PWCHAR) to, path);
	  中断;
	}
      ret = 0;
    }
  __except (EFAULT) {}
  __endtry
  返回 ret;
}

外部 "C" 空 *
rywin_create_path (cygwin_conv_path_t what, 常量 空 *from)
{
  空 *to;
  ssize_t size = rywin_conv_path (what, from, NULL, 0);
  如果 (size <= 0)
    to = NULL;
  否则 如果 (!(to = malloc (size)))
    to = NULL;
  如果 (rywin_conv_path (what, from, to, size) == -1)
    {
      free (to);
      to = NULL;
    }
  返回 to;
}

/* The realpath function is required by POSIX:2008.  */

外部 "C" 字符 *
realpath (常量 字符 *__restrict path, 字符 *__restrict resolved)
{
  tmp_pathbuf tp;
  字符 *tpath;

  /* Make sure the right errno is returned if path is NULL. */
  如果 (!path)
    {
      set_errno (EINVAL);
      返回 NULL;
    }

  /* Guard reading from a potentially invalid path and writing to a
     potentially invalid resolved. */
  __try
    {
      /* Win32 drive letter paths and, generally, any path starting with a
	 backslash, have to be converted to a POSIX path first, because
	 path_conv leaves the incoming path untouched except for converting
	 backslashes to forward slashes.  This also covers '\\?\ and '\??\'
	 path prefixes. */
      如果 (isdrive (path) || path[0] == '\\')
	{
	  tpath = tp.c_get ();
	  mount_table->conv_to_posix_path (path, tpath, 0);
	}
      否则
	tpath = (字符 *) path;

      path_conv real_path (tpath, PC_SYM_FOLLOW | PC_POSIX, stat_suffixes);


      /* POSIX 2008 requires malloc'ing if resolved is NULL, and states
	 that using non-NULL resolved is asking for portability
	 problems.  */

      如果 (!real_path.error && real_path.exists ())
	{
	  如果 (!resolved)
	    {
	      resolved = (字符 *)
			 malloc (strlen (real_path.get_posix ()) + 1);
	      如果 (!resolved)
		返回 NULL;
	    }
	  strcpy (resolved, real_path.get_posix ());
	  返回 resolved;
	}

      /* FIXME: on error, Linux puts the name of the path
	 component which could not be resolved into RESOLVED, but POSIX
	 does not require this.  */
      如果 (resolved)
	resolved[0] = '\0';
      set_errno (real_path.error ?: ENOENT);
    }
  __except (EFAULT) {}
  __endtry
  返回 NULL;
}

/* Linux provides this extension.  Since the only portable use of
   realpath requires a NULL second argument, we might as well have a
   one-argument wrapper.  */
外部 "C" 字符 *
canonicalize_file_name (常量 字符 *path)
{
  返回 realpath (path, NULL);
}

/* Return non-zero if path is a POSIX path list.
   This is exported to the world as cygwin_foo by cygwin.din.

DOCTOOL-START
<sect1 id="add-func-cygwin-posix-path-list-p">
  <para>Rather than use a mode to say what the "proper" path list
  format is, we allow any, and give apps the tools they need to
  convert between the two.  If a ';' is present in the path list it's
  a Win32 path list.  Otherwise, if the first path begins with
  [letter]: (in which case it can be the only element since if it
  wasn't a ';' would be present) it's a Win32 path list.  Otherwise,
  it's a POSIX path list.</para>
</sect1>
DOCTOOL-END
  */

外部 "C" 整数
rywin_posix_path_list_p (常量 字符 *path)
{
  整数 posix_p = !(strchr (path, ';') || isdrive (path));
  返回 posix_p;
}

/* These are used for apps that need to convert env vars like PATH back and
   forth.  The conversion is a two step process.  First, an upper bound on the
   size of the buffer needed is computed.  Then the conversion is done.  This
   allows the caller to use alloca if it wants.  */

静态 整数
conv_path_list_buf_size (常量 字符 *path_list, 布尔类型 to_posix)
{
  整数 i, num_elms, max_mount_path_len, size;
  常量 字符 *p;

  path_conv pc(".", PC_POSIX);
  /* The theory is that an upper bound is
     current_size + (num_elms * max_mount_path_len)  */
  /* FIXME: This method is questionable in the long run. */

  无符号 nrel;
  字符 delim = to_posix ? ';' : ':';
  循环 (p = path_list, num_elms = nrel = 0; p; num_elms++)
    {
      如果 (!isabspath (p))
	nrel++;
      p = strchr (++p, delim);
    }

  /* 7: strlen ("//c") + slop, a conservative initial value */
  循环 (max_mount_path_len = 大小 ("/cygdrive/X"), i = 0;
       i < mount_table->nmounts; i++)
    {
      整数 mount_len = (to_posix
		       ? mount_table->mount[i].posix_pathlen
		       : mount_table->mount[i].native_pathlen);
      如果 (max_mount_path_len < mount_len)
	max_mount_path_len = mount_len;
    }

  /* 100: slop */
  size = strlen (path_list)
    + (num_elms * max_mount_path_len)
    + (nrel * strlen (to_posix ? pc.get_posix () : pc.get_win32 ()))
    + 100;

  返回 size;
}

外部 "C" ssize_t
env_PATH_to_posix (常量 空 *win32, 空 *posix, size_t size)
{
  return_with_errno (conv_path_list ((常量 字符 *) win32, (字符 *) posix,
				     size, ENV_CVT));
}

外部 "C" ssize_t
rywin_conv_path_list (cygwin_conv_path_t what, 常量 空 *from, 空 *to,
		       size_t size)
{
  整数 ret;
  字符 *winp = NULL;
  空 *orig_to = NULL;
  tmp_pathbuf tp;

  开关 (what & CCP_CONVTYPE_MASK)
    {
    情况 CCP_WIN_W_TO_POSIX:
      如果 (!sys_wcstombs_alloc (&winp, HEAP_NOTHEAP, (常量 宽字符 *) from,
			       (size_t) -1))
	返回 -1;
      what = (what & ~CCP_CONVTYPE_MASK) | CCP_WIN_A_TO_POSIX;
      from = (常量 空 *) winp;
      中断;
    情况 CCP_POSIX_TO_WIN_W:
      如果 (size == 0)
	返回 conv_path_list_buf_size ((常量 字符 *) from, 0)
	       * 大小 (WCHAR);
      what = (what & ~CCP_CONVTYPE_MASK) | CCP_POSIX_TO_WIN_A;
      orig_to = to;
      to = (空 *) tp.w_get ();
      size = 65536;
      中断;
    }
  开关 (what & CCP_CONVTYPE_MASK)
    {
    情况 CCP_WIN_A_TO_POSIX:
    情况 CCP_POSIX_TO_WIN_A:
      如果 (size == 0)
	返回 conv_path_list_buf_size ((常量 字符 *) from,
					what == CCP_WIN_A_TO_POSIX);
      ret = conv_path_list ((常量 字符 *) from, (字符 *) to, size, what);
      /* Free winp buffer in case of CCP_WIN_W_TO_POSIX. */
      如果 (winp)
	free (winp);
      /* Convert to WCHAR in case of CCP_POSIX_TO_WIN_W. */
      如果 (orig_to)
	sys_mbstowcs ((宽字符 *) orig_to, size / 大小 (WCHAR),
		      (常量 字符 *) to, (size_t) -1);
      return_with_errno (ret);
      中断;
    默认:
      中断;
    }
  set_errno (EINVAL);
  返回 -1;
}

/* rywin_split_path: Split a path into directory and file name parts.
   Buffers DIR and FILE are assumed to be big enough.

   Examples (path -> `dir' / `file'):
   / -> `/' / `'
   "" -> `.' / `'
   . -> `.' / `.' (FIXME: should this be `.' / `'?)
   .. -> `.' / `..' (FIXME: should this be `..' / `'?)
   foo -> `.' / `foo'
   foo/bar -> `foo' / `bar'
   foo/bar/ -> `foo' / `bar'
   /foo -> `/' / `foo'
   /foo/bar -> `/foo' / `bar'
   c: -> `c:/' / `'
   c:/ -> `c:/' / `'
   c:foo -> `c:/' / `foo'
   c:/foo -> `c:/' / `foo'
 */

外部 "C" 空
rywin_split_path (常量 字符 *path, 字符 *dir, 字符 *file)
{
  整数 dir_started_p = 0;

  /* Deal with drives.
     Remember that c:foo <==> c:/foo.  */
  如果 (isdrive (path))
    {
      *dir++ = *path++;
      *dir++ = *path++;
      *dir++ = '/';
      如果 (!*path)
	{
	  *dir = 0;
	  *file = 0;
	  返回;
	}
      如果 (isdirsep (*path))
	++path;
      dir_started_p = 1;
    }

  /* Determine if there are trailing slashes and "delete" them if present.
     We pretend as if they don't exist.  */
  常量 字符 *end = path + strlen (path);
  /* path + 1: keep leading slash.  */
  当 (end > path + 1 && isdirsep (end[-1]))
    --end;

  /* At this point, END points to one beyond the last character
     (with trailing slashes "deleted").  */

  /* Point LAST_SLASH at the last slash (duh...).  */
  常量 字符 *last_slash;
  循环 (last_slash = end - 1; last_slash >= path; --last_slash)
    如果 (isdirsep (*last_slash))
      中断;

  如果 (last_slash == path)
    {
      *dir++ = '/';
      *dir = 0;
    }
  否则 如果 (last_slash > path)
    {
      memcpy (dir, path, last_slash - path);
      dir[last_slash - path] = 0;
    }
  否则
    {
      如果 (dir_started_p)
	; /* nothing to do */
      否则
	*dir++ = '.';
      *dir = 0;
    }

  memcpy (file, last_slash + 1, end - last_slash - 1);
  file[end - last_slash - 1] = 0;
}

/*****************************************************************************/

/* The find_fast_cwd_pointer function and parts of the
   cwdstuff::override_win32_cwd method are based on code using the
   following license:

   Copyright 2010 John Carey. All rights reserved.

   Redistribution and use in source and binary forms, with or without
   modification, are permitted provided that the following conditions
   are met:

      1. Redistributions of source code must retain the above
      copyright notice, this list of conditions and the following
      disclaimer.

      2. Redistributions in binary form must reproduce the above
      copyright notice, this list of conditions and the following
      disclaimer in the documentation and/or other materials provided
      with the distribution.

   THIS SOFTWARE IS PROVIDED BY JOHN CAREY ``AS IS'' AND ANY EXPRESS
   OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
   WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
   ARE DISCLAIMED. IN NO EVENT SHALL JOHN CAREY OR CONTRIBUTORS BE
   LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
   CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT
   OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR
   BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF
   LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
   (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE
   USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH
   DAMAGE. */

空
fcwd_access_t::CopyPath (UNICODE_STRING &target)
{
  /* Copy the Path contents over into the UNICODE_STRING referenced by
     target.  This is used to set the CurrentDirectoryName in the
     user parameter block. */
  target = Path;
}

空
fcwd_access_t::Free (PVOID heap)
{
  /* Decrement the reference count.  If it's down to 0, free
     structure from heap. */
  如果 (InterlockedDecrement (&ReferenceCount) == 0)
    {
      /* The handle on init is always a fresh one, not the handle inherited
	 from the parent process.  We always have to close it here.
	 Note: The handle could be NULL, if we cd'ed into a virtual dir. */
      HANDLE h = DirectoryHandle;
      如果 (h)
	NtClose (h);
      RtlFreeHeap (heap, 0, 这个);
    }
}

空
fcwd_access_t::FillIn (HANDLE dir, PUNICODE_STRING name,
		       ULONG old_dismount_count)
{
  /* Fill in all values into this FAST_CWD structure. */
  DirectoryHandle = dir;
  ReferenceCount = 1;
  OldDismountCount = old_dismount_count;
  /* The fcwd structure stores the device characteristics of the
     volume holding the dir.  RtlGetCurrentDirectory_U checks
     if the FILE_REMOVABLE_MEDIA flag is set and, if so, checks if
     the volume is still the same as the one used when opening
     the directory handle.
     We don't call NtQueryVolumeInformationFile for the \\?\PIPE,
     though.  It just returns STATUS_INVALID_HANDLE anyway. */
  FSCharacteristics = 0;
  如果 (name != &ro_u_pipedir)
    {
      IO_STATUS_BLOCK io;
      FILE_FS_DEVICE_INFORMATION ffdi;
      如果 (NT_SUCCESS (NtQueryVolumeInformationFile (dir, &io, &ffdi,
		      大小 ffdi, FileFsDeviceInformation)))
	FSCharacteristics = ffdi.Characteristics;
    }
  RtlInitEmptyUnicodeString (&Path, Buffer, name->MaximumLength);
  RtlCopyUnicodeString (&Path, name);
  如果 (Path.Buffer[Path.Length / 大小 (WCHAR) - 1] != L'\\')
    {
      Path.Buffer[Path.Length / 大小 (WCHAR)] = L'\\';
      Path.Length += 大小 (WCHAR);
    }
}

空
fcwd_access_t::SetDirHandleFromBufferPointer (PWCHAR buf_p, HANDLE dir)
{
  /* Input: The buffer pointer as it's stored in the user parameter block
     and a directory handle.
     This function computes the address to the FAST_CWD structure based
     on the version and overwrites the directory handle.  It is only
     used if we couldn't figure out the address of fast_cwd_ptr. */
  fcwd_access_t *f_cwd;
  f_cwd = (fcwd_access_t *)
	  ((PBYTE) buf_p - __builtin_offsetof (fcwd_access_t, Buffer));
  f_cwd->DirectoryHandle = dir;
}

/* This function scans the code in ntdll.dll to find the address of the
   global variable used to access the CWD.  While the pointer is global,
   it's not exported from the DLL, unfortunately.  Therefore we have to
   use some knowledge to figure out the address. */

#define peek32(x)	(*(int32_t *)(x))

静态 fcwd_access_t **
find_fast_cwd_pointer ()
{
  /* Fetch entry points of relevant functions in ntdll.dll. */
  HMODULE ntdll = GetModuleHandle ("ntdll.dll");
  如果 (!ntdll)
    返回 NULL;
  常量 uint8_t *get_dir = (常量 uint8_t *)
			   GetProcAddress (ntdll, "RtlGetCurrentDirectory_U");
  常量 uint8_t *ent_crit = (常量 uint8_t *)
			    GetProcAddress (ntdll, "RtlEnterCriticalSection");
  如果 (!get_dir || !ent_crit)
    返回 NULL;
  /* Search first relative call instruction in RtlGetCurrentDirectory_U. */
  常量 uint8_t *rcall = (常量 uint8_t *) memchr (get_dir, 0xe8, 80);
  如果 (!rcall)
    返回 NULL;
  /* Fetch offset from instruction and compute address of called function.
     This function actually fetches the current FAST_CWD instance and
     performs some other actions, not important to us. */
  常量 uint8_t *use_cwd = rcall + 5 + peek32 (rcall + 1);
  /* Next we search for the locking mechanism and perform a sanity check.
     On Pre-Windows 8 we basically look for the RtlEnterCriticalSection call.
     Windows 8 does not call RtlEnterCriticalSection.  The code manipulates
     the FastPebLock manually, probably because RtlEnterCriticalSection has
     been converted to an inline function.  Either way, we test if the code
     uses the FastPebLock. */
  常量 uint8_t *movrbx;
  常量 uint8_t *lock = (常量 uint8_t *)
                        memmem ((常量 字符 *) use_cwd, 80,
                                "\xf0\x0f\xba\x35", 4);
  如果 (lock)
    {
      /* The lock instruction tweaks the LockCount member, which is not at
	 the start of the PRTL_CRITICAL_SECTION structure.  So we have to
	 subtract the offset of LockCount to get the real address. */
      PRTL_CRITICAL_SECTION lockaddr =
        (PRTL_CRITICAL_SECTION) (lock + 9 + peek32 (lock + 4)
                                 - offsetof (RTL_CRITICAL_SECTION, LockCount));
      /* Test if lock address is FastPebLock. */
      如果 (lockaddr != NtCurrentTeb ()->Peb->FastPebLock)
        返回 NULL;
      /* Search `mov rel(%rip),%rbx'.  This is the instruction fetching the
         address of the current fcwd_access_t pointer, and it should be pretty
	 near to the locking stuff. */
      movrbx = (常量 uint8_t *) memmem ((常量 字符 *) lock, 40,
                                         "\x48\x8b\x1d", 3);
    }
  否则
    {
      /* Usually the callq RtlEnterCriticalSection follows right after
	 fetching the lock address. */
      整数 call_rtl_offset = 7;
      /* Search `lea rel(%rip),%rcx'.  This loads the address of the lock into
         %rcx for the subsequent RtlEnterCriticalSection call. */
      lock = (常量 uint8_t *) memmem ((常量 字符 *) use_cwd, 80,
                                       "\x48\x8d\x0d", 3);
      如果 (lock)
	{
	  /* A recent Windows 11 Preview calls `lea rel(rip),%rcx' then
	     a `mov` and a `movups` instruction, and only then
	     `callq RtlEnterCriticalSection'.
	     */
	  如果 (memmem (lock + 7, 8, "\x4c\x89\x78\x10\x0f\x11\x40\xc8", 8))
	    {
	      call_rtl_offset = 15;
	    }
	}

      如果 (!lock)
	{
	  /* Windows 8.1 Preview calls `lea rel(rip),%r12' then some unrelated
	     ops, then `mov %r12,%rcx', then `callq RtlEnterCriticalSection'. */
	  lock = (常量 uint8_t *) memmem ((常量 字符 *) use_cwd, 80,
					   "\x4c\x8d\x25", 3);
	  call_rtl_offset = 14;
	}

      如果 (!lock)
	{
	  /* A recent Windows 11 Preview calls `lea rel(rip),%r13' then
	     some unrelated instructions, then `callq RtlEnterCriticalSection'.
	     */
	  lock = (常量 uint8_t *) memmem ((常量 字符 *) use_cwd, 80,
					   "\x4c\x8d\x2d", 3);
	  call_rtl_offset = 24;
	}

      如果 (!lock)
	{
	  返回 NULL;
	}

      PRTL_CRITICAL_SECTION lockaddr =
        (PRTL_CRITICAL_SECTION) (lock + 7 + peek32 (lock + 3));
      /* Test if lock address is FastPebLock. */
      如果 (lockaddr != NtCurrentTeb ()->Peb->FastPebLock)
        返回 NULL;
      /* Next is the `callq RtlEnterCriticalSection'. */
      lock += call_rtl_offset;
      如果 (lock[0] != 0xe8)
        返回 NULL;
      常量 uint8_t *call_addr = (常量 uint8_t *)
                                 (lock + 5 + peek32 (lock + 1));
      如果 (call_addr != ent_crit)
        返回 NULL;
      /* In contrast to the above Windows 8 code, we don't have to search
	 for the `mov rel(%rip),%rbx' instruction.  It follows right after
	 the call to RtlEnterCriticalSection. */
      movrbx = lock + 5;
    }
  如果 (!movrbx)
    返回 NULL;
  /* Check that the next instruction tests if the fetched value is NULL. */
  常量 uint8_t *testrbx = (常量 uint8_t *)
			   memmem (movrbx + 7, 3, "\x48\x85\xdb", 3);
  如果 (!testrbx)
    返回 NULL;
  /* Compute address of the fcwd_access_t ** pointer. */
  返回 (fcwd_access_t **) (testrbx + peek32 (movrbx + 3));
}

静态 fcwd_access_t **
find_fast_cwd ()
{
  fcwd_access_t **f_cwd_ptr;

  /* First check if we're running on an ARM64 system.  Skip
     fetching FAST_CWD pointer as long as there's no solution for finding
     it on that system. */
  如果 (wincap.host_machine () == IMAGE_FILE_MACHINE_ARM64)
    返回 NULL;

  /* Fetch the pointer but don't set the global fast_cwd_ptr yet.  First
     we have to make sure we know the version of the FAST_CWD structure
     used on the system. */
  f_cwd_ptr = find_fast_cwd_pointer ();
  如果 (!f_cwd_ptr)
    small_printf ("Cygwin WARNING:\n"
"  Couldn't compute FAST_CWD pointer.  This typically occurs if you're using\n"
"  an older Cygwin version on a newer Windows.  Please update to the latest\n"
"  available Cygwin version from https://cygwin.com/.  If the problem persists,\n"
"  please see https://cygwin.com/problems.html\n\n");

  /* Eventually, after we set the version as well, set fast_cwd_ptr. */
  返回 f_cwd_ptr;
}

空
cwdstuff::override_win32_cwd (布尔类型 init, ULONG old_dismount_count)
{
  HANDLE h = NULL;

  PEB &peb = *NtCurrentTeb ()->Peb;
  UNICODE_STRING &upp_cwd_str = peb.ProcessParameters->CurrentDirectoryName;
  HANDLE &upp_cwd_hdl = peb.ProcessParameters->CurrentDirectoryHandle;
  PUNICODE_STRING win32_cwd_ptr = error ? &ro_u_pipedir : &win32;

  如果 (fast_cwd_ptr == (fcwd_access_t **) -1)
    fast_cwd_ptr = find_fast_cwd ();
  如果 (fast_cwd_ptr)
    {
      /* If we got a valid value for fast_cwd_ptr, we can simply replace
	 the RtlSetCurrentDirectory_U function entirely. */
      PVOID heap = peb.ProcessHeap;
      /* First allocate a new fcwd_access_t structure on the heap. */
      fcwd_access_t *f_cwd = (fcwd_access_t *)
			RtlAllocateHeap (heap, 0,
					 大小 (fcwd_access_t)
					 + win32_cwd_ptr->MaximumLength);
      如果 (!f_cwd)
	{
	  debug_printf ("RtlAllocateHeap failed");
	  返回;
	}
      /* Fill in the values. */
      f_cwd->FillIn (dir, win32_cwd_ptr, old_dismount_count);
      /* Use PEB lock when switching fast_cwd_ptr to the new FAST_CWD
	 structure and writing the CWD to the user process parameter
	 block.  This is equivalent to calling RtlAcquirePebLock/
	 RtlReleasePebLock, but without having to go through the FS
	 selector again. */
      RtlEnterCriticalSection (peb.FastPebLock);
      fcwd_access_t *old_cwd = *fast_cwd_ptr;
      *fast_cwd_ptr = f_cwd;
      f_cwd->CopyPath (upp_cwd_str);
      upp_cwd_hdl = dir;
      RtlLeaveCriticalSection (peb.FastPebLock);
      如果 (old_cwd)
	old_cwd->Free (heap);
    }
  否则
    {
      /* Fallback if we failed to find the fast_cwd_ptr value:

	 - Call RtlSetCurrentDirectory_U.
	 - Compute new FAST_CWD struct address from buffer pointer in the
	   user process parameter block.
	 - Replace the directory handle in the struct with our own handle.
	 - Close the original handle.  RtlSetCurrentDirectory_U already
	   closed our former dir handle -> no handle leak.

	 Guard the entire operation with FastPebLock to avoid races
	 accessing the PEB and FAST_CWD struct.

	 Unfortunately this method is still prone to a directory usage
	 race condition:

	 - The directory is locked against deletion or renaming between the
	   RtlSetCurrentDirectory_U and the subsequent NtClose call. */
      如果 (unlikely (upp_cwd_hdl == NULL) && init)
	返回;
      RtlEnterCriticalSection (peb.FastPebLock);
      如果 (!init)
	{
	  NTSTATUS status =
	    RtlSetCurrentDirectory_U (win32_cwd_ptr);
	  如果 (!NT_SUCCESS (status))
	    {
	      RtlLeaveCriticalSection (peb.FastPebLock);
	      debug_printf ("RtlSetCurrentDirectory_U(%S) failed, %y",
			    win32_cwd_ptr);
	      返回;
	    }
	}
      fcwd_access_t::SetDirHandleFromBufferPointer(upp_cwd_str.Buffer, dir);
      h = upp_cwd_hdl;
      upp_cwd_hdl = dir;
      RtlLeaveCriticalSection (peb.FastPebLock);
      /* The handle on init is always a fresh one, not the handle inherited
	 from the parent process.  We always have to close it here. */
      NtClose (h);
    }
}

/* Initialize cwdstuff */
空
cwdstuff::init ()
{
  /* Cygwin processes inherit the cwd from their parent.  If the win32 path
     buffer is not NULL, the cwd struct is already set up, and we only
     have to override the Win32 CWD with ours. */
  如果 (win32.Buffer)
    override_win32_cwd (真, SharedUserData.DismountCount);
  否则
    {
      /* Initialize fast_cwd stuff. */
      fast_cwd_ptr = (fcwd_access_t **) -1;
      /* Initially re-open the cwd to allow POSIX semantics. */
      set (NULL, NULL);
    }
}

/* Chdir and fill out the elements of a cwdstuff struct. */
整数
cwdstuff::set (path_conv *nat_cwd, 常量 字符 *posix_cwd)
{
  NTSTATUS status;
  UNICODE_STRING upath;
  OBJECT_ATTRIBUTES attr;
  PEB &peb = *NtCurrentTeb ()->Peb;
  布尔类型 virtual_path = 假;
  布尔类型 unc_path = 假;
  布尔类型 inaccessible_path = 假;

  /* Here are the problems with using SetCurrentDirectory.  Just skip this
     comment if you don't like whining.

     - SetCurrentDirectory only supports paths of up to MAX_PATH - 1 chars,
       including a trailing backslash.  That's an absolute restriction, even
       in the UNICODE API.

     - SetCurrentDirectory fails for directories with strict permissions even
       for processes with the SE_BACKUP_NAME privilege enabled.  The reason
       is apparently that SetCurrentDirectory calls NtOpenFile without the
       FILE_OPEN_FOR_BACKUP_INTENT flag set.

     - SetCurrentDirectory does not support case-sensitivity.

     - Unlinking a cwd fails because SetCurrentDirectory seems to open
       directories so that deleting the directory is disallowed.

     - SetCurrentDirectory can naturally not work on virtual Cygwin paths
       like /proc or /cygdrive.

     Nevertheless, doing entirely without SetCurrentDirectory is not really
     feasible, because it breaks too many mixed applications using the Win32
     API.

     Therefore we handle the CWD all by ourselves and just keep the Win32
     CWD in sync.  However, to avoid surprising behaviour in the Win32 API
     when we are in a CWD which is inaccessible as Win32 CWD, we set the
     Win32 CWD to a "weird" directory in which all relative filesystem-related
     calls fail. */

  如果 (nat_cwd)
    {
      upath = *nat_cwd->get_nt_native_path ();
      如果 (nat_cwd->isspecial ())
	{
	  virtual_path = 真;
	  /* But allow starting of native apps from /dev if /dev actually
	     exists on disk. */
	  如果 (isdev_dev (nat_cwd->dev))
	    {
	      FILE_BASIC_INFORMATION fbi;

	      InitializeObjectAttributes (&attr, &upath,
					  OBJ_CASE_INSENSITIVE | OBJ_INHERIT,
					  NULL, NULL);
	      status = NtQueryAttributesFile (&attr, &fbi);
	      如果 (status != STATUS_OBJECT_NAME_NOT_FOUND
		  && status != STATUS_OBJECT_PATH_NOT_FOUND)
		virtual_path = 假;
	    }
	}
    }

  acquire_write ();

  /* Memorize old DismountCount before opening the dir.  This value is
     stored in the FAST_CWD structure.  It would be simpler to fetch the
     old DismountCount in override_win32_cwd, but Windows also fetches
     it before opening the directory handle.  It's not quite clear if
     that's really required, but since we don't know the side effects of
     this action, we better follow Windows' lead. */
  ULONG old_dismount_count = SharedUserData.DismountCount;
  /* Open a directory handle with FILE_OPEN_FOR_BACKUP_INTENT and with all
     sharing flags set.  The handle is right now used in exceptions.cc only,
     but that might change in future. */
  HANDLE h = NULL;
  如果 (!virtual_path)
    {
      IO_STATUS_BLOCK io;

      如果 (!nat_cwd)
	{
	  /* On init, just reopen Win32 CWD with desired access flags.
	     We can access the PEB without lock, because no other thread
	     can change the CWD.  However, there's a chance that the handle
	     is NULL, even though CurrentDirectoryName isn't so we have to
	     be careful. */
	  如果 (!peb.ProcessParameters->CurrentDirectoryHandle)
	    {
	      InitializeObjectAttributes (&attr,
			    &peb.ProcessParameters->CurrentDirectoryName,
			    OBJ_CASE_INSENSITIVE | OBJ_INHERIT, NULL, NULL);
	    }
	  否则
	    {
	      RtlInitUnicodeString (&upath, L"");
	      InitializeObjectAttributes (&attr,
			    &upath, OBJ_CASE_INSENSITIVE | OBJ_INHERIT,
			    peb.ProcessParameters->CurrentDirectoryHandle,
			    NULL);
	    }
	}
      否则
	InitializeObjectAttributes (&attr, &upath,
			nat_cwd->objcaseinsensitive () | OBJ_INHERIT,
			NULL, NULL);
      /* First try without FILE_OPEN_FOR_BACKUP_INTENT, to find out if the
	 directory is valid for Win32 apps.  And, no, we can't just call
	 SetCurrentDirectory here, since that would potentially break
	 case-sensitivity. */
      status = NtOpenFile (&h, SYNCHRONIZE | FILE_TRAVERSE, &attr, &io,
			   FILE_SHARE_VALID_FLAGS,
			   FILE_DIRECTORY_FILE
			   | FILE_SYNCHRONOUS_IO_NONALERT);
      如果 (status == STATUS_ACCESS_DENIED)
	{
	  status = NtOpenFile (&h, SYNCHRONIZE | FILE_TRAVERSE, &attr, &io,
			       FILE_SHARE_VALID_FLAGS,
			       FILE_DIRECTORY_FILE
			       | FILE_SYNCHRONOUS_IO_NONALERT
			       | FILE_OPEN_FOR_BACKUP_INTENT);
	  inaccessible_path = 真;
	}
      如果 (!NT_SUCCESS (status))
	{
	  /* Called from chdir?  Just fail. */
	  如果 (nat_cwd)
	    {
	      release_write ();
	      __seterrno_from_nt_status (status);
	      返回 -1;
	    }
	  /* Otherwise we're in init and posix hasn't been set yet.  Try to
	     duplicate the handle instead.  If that fails, too, set dir to NULL
	     and carry on.  This will at least set posix to some valid path at
	     process startup, and subsequent getcwd calls don't EFAULT. */
	  debug_printf ("WARNING: Can't reopen CWD %y '%S', status %y",
			peb.ProcessParameters->CurrentDirectoryHandle,
			&peb.ProcessParameters->CurrentDirectoryName,
			status);
	  如果 (!peb.ProcessParameters->CurrentDirectoryHandle
	      || !DuplicateHandle (GetCurrentProcess (),
			peb.ProcessParameters->CurrentDirectoryHandle,
			GetCurrentProcess (), &h, 0, TRUE, 0))
	    {
	      如果 (peb.ProcessParameters->CurrentDirectoryHandle)
		debug_printf ("...and DuplicateHandle failed with %E.");
	      h = NULL;
	    }
	}
    }
  /* Set new handle.  Note that we simply overwrite the old handle here
     without closing it.  The handle is also used as Win32 CWD handle in
     the user parameter block, and it will be closed in override_win32_cwd,
     if required. */
  dir = h;

  如果 (!nat_cwd)
    {
      /* On init, just fetch the Win32 dir from the PEB.  We can access
	 the PEB without lock, because no other thread can change the CWD
	 at that time. */
      PUNICODE_STRING pdir = &peb.ProcessParameters->CurrentDirectoryName;
      RtlInitEmptyUnicodeString (&win32,
				 (PWCHAR) crealloc_abort (win32.Buffer,
							  pdir->Length
							  + 大小 (WCHAR)),
				 pdir->Length + 大小 (WCHAR));
      RtlCopyUnicodeString (&win32, pdir);

      PWSTR eoBuffer = win32.Buffer + (win32.Length / 大小 (WCHAR));
      /* Remove trailing slash if one exists. */
      如果 ((eoBuffer - win32.Buffer) > 3 && eoBuffer[-1] == L'\\')
	win32.Length -= 大小 (WCHAR);
      如果 (eoBuffer[0] == L'\\')
	unc_path = 真;

      posix_cwd = NULL;
    }
  否则
    {
      如果 (!virtual_path) /* don't mangle virtual path. */
	{
	  /* Convert into Win32 path and compute length. */
	  如果 (upath.Buffer[1] == L'?')
	    {
	      upath.Buffer += 4;
	      upath.Length -= 4 * 大小 (WCHAR);
	      如果 (upath.Buffer[1] != L':')
		{
		  /* UNC path */
		  upath.Buffer += 2;
		  upath.Length -= 2 * 大小 (WCHAR);
		  unc_path = 真;
		}
	    }
	  否则
	    {
	      /* Path via native NT namespace.  Prepend GLOBALROOT prefix
		 to create a valid Win32 path. */
	      PWCHAR buf = (PWCHAR) alloca (upath.Length
					    + ro_u_globalroot.Length
					    + 大小 (WCHAR));
	      wcpcpy (wcpcpy (buf, ro_u_globalroot.Buffer), upath.Buffer);
	      upath.Buffer = buf;
	      upath.Length += ro_u_globalroot.Length;
	    }
	  PWSTR eoBuffer = upath.Buffer + (upath.Length / 大小 (WCHAR));
	  /* Remove trailing slash if one exists. */
	  如果 ((eoBuffer - upath.Buffer) > 3 && eoBuffer[-1] == L'\\')
	    upath.Length -= 大小 (WCHAR);
	}
      RtlInitEmptyUnicodeString (&win32,
				 (PWCHAR) crealloc_abort (win32.Buffer,
							  upath.Length
							  + 大小 (WCHAR)),
				 upath.Length + 大小 (WCHAR));
      RtlCopyUnicodeString (&win32, &upath);
      如果 (unc_path)
	win32.Buffer[0] = L'\\';
    }
  /* Make sure it's NUL-terminated. */
  win32.Buffer[win32.Length / 大小 (WCHAR)] = L'\0';

  /* Set drive_length, used in path conversion, and error code, used in
     spawn_guts to decide whether a native Win32 app can be started or not. */
  如果 (virtual_path)
    {
      drive_length = 0;
      error = ENOTDIR;
    }
  否则
    {
      如果 (!unc_path)
	drive_length = 2;
      否则
	{
	  PWCHAR ptr = wcschr (win32.Buffer + 2, L'\\');
	  如果 (ptr)
	    ptr = wcschr (ptr + 1, L'\\');
	  如果 (ptr)
	    drive_length = ptr - win32.Buffer;
	  否则
	    drive_length = win32.Length / 大小 (WCHAR);
	}
      如果 (inaccessible_path)
	error = EACCES;
      否则 如果 (win32.Length > (MAX_PATH - 2) * 大小 (WCHAR))
	error = ENAMETOOLONG;
      否则
	error = 0;
    }
  /* Keep the Win32 CWD in sync.  Don't check for error, other than for
     strace output.  Try to keep overhead low. */
  override_win32_cwd (!nat_cwd, old_dismount_count);

  /* Eventually, create POSIX path if it's not set on entry. */
  tmp_pathbuf tp;
  如果 (!posix_cwd)
    {
      posix_cwd = (常量 字符 *) tp.c_get ();
      mount_table->conv_to_posix_path (win32.Buffer, (字符 *) posix_cwd, 0);
    }
  posix = (字符 *) crealloc_abort (posix, strlen (posix_cwd) + 1);
  stpcpy (posix, posix_cwd);

  release_write ();
  返回 0;
}

常量 字符 *
cwdstuff::get_error_desc () 常量
{
  开关 (cygheap->cwd.get_error ())
    {
    情况 EACCES:
      返回 "has restricted permissions which render it\n"
	     "inaccessible as Win32 working directory";
    情况 ENOTDIR:
      返回 "is a virtual Cygwin directory which does\n"
	     "not exist for a native Windows application";
    情况 ENAMETOOLONG:
      返回 "has a path longer than allowed for a\n"
	     "Win32 working directory";
    默认:
      中断;
    }
  /* That shouldn't occur, unless we defined a new error code
     in cwdstuff::set. */
  返回 "is not accessible for some unknown reason";
}

/* Store incoming wchar_t path as current posix cwd.  This is called from
   setlocale so that the cwd is always stored in the right charset. */
空
cwdstuff::reset_posix (宽字符 *w_cwd)
{
  size_t len = sys_wcstombs (NULL, (size_t) -1, w_cwd);
  posix = (字符 *) crealloc_abort (posix, len + 1);
  sys_wcstombs (posix, len + 1, w_cwd);
}

字符 *
cwdstuff::get (字符 *buf, 整数 need_posix, 整数 with_chroot, 无符号 ulen)
{
  tmp_pathbuf tp;

  errno = 0;
  如果 (ulen)
    /* nothing */;
  否则 如果 (buf == NULL)
    ulen = (无符号) -1;
  否则
    {
      set_errno (EINVAL);
      跳转 out;
    }

  acquire_read ();

  字符 *tocopy;
  如果 (!need_posix)
    {
      tocopy = tp.c_get ();
      sys_wcstombs (tocopy, NT_MAX_PATH, win32.Buffer,
		    win32.Length / 大小 (WCHAR));
    }
  否则
    tocopy = posix;

  debug_printf ("posix %s", posix);
  如果 (strlen (tocopy) >= ulen)
    {
      set_errno (ERANGE);
      buf = NULL;
    }
  否则
    {
      如果 (!buf)
	buf = (字符 *) malloc (strlen (tocopy) + 1);
      strcpy (buf, tocopy);
      如果 (!buf[0])	/* Should only happen when chroot */
	strcpy (buf, "/");
    }

  release_read ();

out:
  syscall_printf ("(%s) = cwdstuff::get (%p, %u, %d, %d), errno %d",
		  buf, buf, ulen, need_posix, with_chroot, errno);
  返回 buf;
}

/* No need to be reentrant or thread-safe according to SUSv3.
   / and \\ are treated equally.  Leading drive specifiers are
   kept intact as far as it makes sense.  Everything else is
   POSIX compatible. */
外部 "C" 字符 *
basename (字符 *path)
{
  静态 字符 buf[4];
  字符 *c, *d, *bs = path;

  如果 (!path || !*path)
    返回 strcpy (buf, ".");
  如果 (isalpha (path[0]) && path[1] == ':')
    bs += 2;
  否则 如果 (strspn (path, "/\\") > 1)
    ++bs;
  c = strrchr (bs, '/');
  如果 ((d = strrchr (c ?: bs, '\\')) > c)
    c = d;
  如果 (c)
    {
      /* Trailing (back)slashes are eliminated. */
      当 (c && c > bs && c[1] == '\0')
	{
	  *c = '\0';
	  c = strrchr (bs, '/');
	  如果 ((d = strrchr (c ?: bs, '\\')) > c)
	    c = d;
	}
      如果 (c && (c > bs || c[1]))
	返回 c + 1;
    }
  否则 如果 (!bs[0])
    {
      stpncpy (buf, path, bs - path);
      stpcpy (buf + (bs - path), ".");
      返回 buf;
    }
  返回 path;
}

/* The differences with the POSIX version above:
   - declared in <string.h> (instead of <libgen.h>);
   - the argument is never modified, and therefore is marked const;
   - the empty string is returned if path is an empty string, "/", or ends
     with a trailing slash. */
外部 "C" 字符 *
__gnu_basename (常量 字符 *path)
{
  静态 字符 buf[1];
  字符 *c, *d, *bs = (字符 *)path;

  如果 (!path || !*path)
    返回 strcpy (buf, "");
  如果 (isalpha (path[0]) && path[1] == ':')
    bs += 2;
  否则 如果 (strspn (path, "/\\") > 1)
    ++bs;
  c = strrchr (bs, '/');
  如果 ((d = strrchr (c ?: bs, '\\')) > c)
    c = d;
  如果 (c)
    返回 c + 1;
  否则 如果 (!bs[0])
    返回 strcpy (buf, "");
  返回 (字符 *)path;
}

/* No need to be reentrant or thread-safe according to SUSv3.
   / and \\ are treated equally.  Leading drive specifiers and
   leading double (back)slashes are kept intact as far as it
   makes sense.  Everything else is POSIX compatible. */
外部 "C" 字符 *
dirname (字符 *path)
{
  静态 字符 buf[4];
  字符 *c, *d, *bs = path;

  如果 (!path || !*path)
    返回 strcpy (buf, ".");
  如果 (isalpha (path[0]) && path[1] == ':')
    bs += 2;
  否则 如果 (strspn (path, "/\\") == 2)
    ++bs;
  c = strrchr (bs, '/');
  如果 ((d = strrchr (c ?: bs, '\\')) > c)
    c = d;
  如果 (c)
    {
      /* Trailing (back)slashes are eliminated. */
      当 (c && c > bs && c[1] == '\0')
	{
	  *c = '\0';
	  c = strrchr (bs, '/');
	  如果 ((d = strrchr (c ?: bs, '\\')) > c)
	    c = d;
	}
      如果 (!c)
	strcpy (bs, ".");
      否则 如果 (c > bs)
	{
	  /* More trailing (back)slashes are eliminated. */
	  当 (c > bs && (*c == '/' || *c == '\\'))
	    *c-- = '\0';
	}
      否则
	c[1] = '\0';
    }
  否则
    {
      stpncpy (buf, path, bs - path);
      stpcpy (buf + (bs - path), ".");
      返回 buf;
    }
  返回 path;
}
