/* dir.cc: Posix directory-related routines

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include <stdlib.h>
#include <unistd.h>
#include <sys/stat.h>

#define _LIBC
#include <dirent.h>

#include "cygerrno.h"
#include "security.h"
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#include "cygtls.h"
#include "tls_pbuf.h"

外部 "C" 整数
dirfd (DIR *dir)
{
  __try
    {
      如果 (dir->__d_cookie == __DIRENT_COOKIE)
	返回 dir->__d_fd;
      syscall_printf ("-1 = dirfd (%p)", dir);
      set_errno (EINVAL);
    }
  __except (EFAULT) {}
  __endtry
  返回 -1;
}

/* Symbol kept for backward compatibility.  Don't remove.  Don't declare
   in public header file. */
外部 "C" DIR *
__opendir_with_d_ino (常量 字符 *name)
{
  返回 opendir (name);
}

/* opendir: POSIX 5.1.2.1 */
外部 "C" DIR *
opendir (常量 字符 *name)
{
  fhandler_base *fh;
  DIR *res;

  fh = build_fh_name (name, PC_SYM_FOLLOW);
  如果 (!fh)
    res = NULL;
  否则 如果 (fh->error ())
    {
      set_errno (fh->error ());
      res = NULL;
    }
  否则 如果 (!fh->exists ())
    {
      set_errno (ENOENT);
      res = NULL;
    }
  否则 如果 (!fh->pc.isdir ())
    {
      set_errno (ENOTDIR);
      res = NULL;
    }
  否则
    res = fh->opendir (-1);

  如果 (!res && fh)
    删除 fh;
  /* Applications calling flock(2) on dirfd(fd) need this... */
  如果 (res && !fh->nohandle ())
    fh->set_unique_id ();
  返回 res;
}

外部 "C" DIR *
fdopendir (整数 fd)
{
  DIR *res = NULL;

  cygheap_fdget cfd (fd);
  如果 (cfd >= 0)
    res = cfd->opendir (fd);
  返回 res;
}

静态 整数
readdir_worker (DIR *dir, dirent *de)
{
  整数 res = 0;

  __try
    {
      如果 (dir->__d_cookie != __DIRENT_COOKIE)
	{
	  syscall_printf ("%p = readdir (%p)", NULL, dir);
	  res = EBADF;
	  __leave;
	}

      de->d_ino = 0;
      de->d_type = DT_UNKNOWN;
      de->d_reclen = 大小 *de;
      memset (&de->__d_unused1, 0, 大小 (de->__d_unused1));

      res = ((fhandler_base *) dir->__fh)->readdir (dir, de);

      如果 (res == ENMFILE)
	{
	  如果 (!(dir->__flags & dirent_saw_dot))
	    {
	      strcpy (de->d_name, ".");
	      dir->__flags |= dirent_saw_dot;
	      dir->__d_position++;
	      res = 0;
	    }
	  否则 如果 (!(dir->__flags & dirent_saw_dot_dot))
	    {
	      strcpy (de->d_name, "..");
	      dir->__flags |= dirent_saw_dot_dot;
	      dir->__d_position++;
	      res = 0;
	    }
	}

      如果 (!res && !de->d_ino)
	{
	  布尔类型 is_dot = 假;
	  布尔类型 is_dot_dot = 假;

	  如果 (de->d_name[0] == '.')
	    {
	      如果 (de->d_name[1] == '\0')
		is_dot = 真;
	      否则 如果 (de->d_name[1] == '.' && de->d_name[2] == '\0')
		is_dot_dot = 真;
	    }

	  如果 (is_dot_dot && !(dir->__flags & dirent_isroot))
	    de->d_ino = readdir_get_ino (((fhandler_base *)
					 dir->__fh)->get_name (),
					 真);
	  否则
	    {
	      /* Compute d_ino by combining filename hash with directory hash. */
	      de->d_ino = ((fhandler_base *) dir->__fh)->get_ino ();
	      如果 (!is_dot && !is_dot_dot)
		{
		  PUNICODE_STRING w32name =
		      ((fhandler_base *) dir->__fh)->pc.get_nt_native_path ();
		  DWORD devn = ((fhandler_base *) dir->__fh)->get_device ();
		  /* Paths below /proc don't have a Win32 pendant. */
		  如果 (isproc_dev (devn))
		    de->d_ino = hash_path_name (de->d_ino, L"/");
		  否则 如果 (w32name->Buffer[w32name->Length / 大小 (WCHAR) - 1]
			   != L'\\')
		    de->d_ino = hash_path_name (de->d_ino, L"\\");
		  de->d_ino = hash_path_name (de->d_ino, de->d_name);
		}
	    }
	}
    }
  __except (NO_ERROR)
    {
      res = EFAULT;
    }
  __endtry
  返回 res;
}

/* readdir: POSIX 5.1.2.1 */
外部 "C" 结构体 dirent *
readdir (DIR *dir)
{
  整数 res = readdir_worker (dir, dir->__d_dirent);
  如果 (res == 0)
    返回 dir->__d_dirent;
  如果 (res != ENMFILE)
    set_errno (res);
  返回 NULL;
}

外部 "C" 整数
readdir_r (DIR *__restrict dir, dirent *__restrict de, dirent **__restrict ode)
{
  整数 res = readdir_worker (dir, de);
  如果 (!res)
    *ode = de;
  否则
    {
      *ode = NULL;
      如果 (res == ENMFILE)
	res = 0;
    }
  返回 res;
}

外部 "C"
ssize_t posix_getdents(整数 fd, 空 *buf, size_t nbytes, 整数 flags)
{
  结构体 posix_dent *dent_buf, *src;
  ssize_t cnt = 0;

  cygheap_fdget cfd (fd);
  /* Valid descriptor? */
  如果 (cfd < 0)
    返回 -1;
  /* Valid flags?  Right now only DT_FORCE_TYPE is defined */
  如果 ((flags & ~DT_FORCE_TYPE) != 0)
    {
      set_errno (EINVAL);
      返回 -1;
    }
  /* Create type-safe buffer pointer */
  dent_buf = (结构体 posix_dent *) buf;
  /* Check if nbytes is big enough to fit at least one struct posix_dent */
  如果 (nbytes < 大小 (结构体 posix_dent))
    {
      set_errno (EINVAL);
      返回 -1;
    }
  /* Create internal DIR * on first invocation */
  如果 (!cfd->getdents_dir ())
    {
      cfd->getdents_dir (cfd->opendir (fd));
      如果 (!cfd->getdents_dir ())
	返回 -1;
    }
  /* Now loop until EOF or buf is full */
  当 (nbytes >= 大小 (结构体 posix_dent))
    {
      /* Our struct posix_dent is identical to struct dirent */
      src = (结构体 posix_dent *) readdir (cfd->getdents_dir ());
      如果 (!src)
	中断;
      /* Handle the suggested DT_FORCE_TYPE flag */
      如果 (src->d_type == DT_UNKNOWN && (flags & DT_FORCE_TYPE))
	{
	  结构体 stat st;

	  如果 (!fstatat (fd, src->d_name, &st, AT_SYMLINK_NOFOLLOW))
	    src->d_type = IFTODT (st.st_mode);
	}
      *dent_buf++ = *src;
      ++cnt;
      nbytes -= 大小 (结构体 posix_dent);
    }
  返回 cnt * 大小 (结构体 posix_dent);
}

/* telldir */
外部 "C" 长整型
telldir (DIR *dir)
{
  __try
    {
      如果 (dir->__d_cookie == __DIRENT_COOKIE)
	返回 ((fhandler_base *) dir->__fh)->telldir (dir);
      set_errno (EBADF);
    }
  __except (EFAULT) {}
  __endtry
  返回 -1;
}

/* telldir was never defined using off_t in POSIX, only in early versions
   of glibc.  We have to keep the function in as entry point for backward
   compatibility. */
外部 "C" off_t
telldir64 (DIR *dir)
{
  返回 (off_t) telldir (dir);
}

/* seekdir */
外部 "C" 空
seekdir (DIR *dir, 长整型 loc)
{
  __try
    {
      如果 (dir->__d_cookie == __DIRENT_COOKIE)
	{
	  dir->__flags &= dirent_info_mask;
	  ((fhandler_base *) dir->__fh)->seekdir (dir, loc);
	}
    }
  __except (EFAULT) {}
  __endtry
}

/* seekdir was never defined using off_t in POSIX, only in early versions
   of glibc.  We have to keep the function in as entry point for backward
   compatibility. */
外部 "C" 空
seekdir64 (DIR *dir, off_t loc)
{
  seekdir (dir, (长整型) loc);
}

/* rewinddir: POSIX 5.1.2.1 */
外部 "C" 空
rewinddir (DIR *dir)
{
  __try
    {
      如果 (dir->__d_cookie == __DIRENT_COOKIE)
	{
	  dir->__flags &= dirent_info_mask;
	  ((fhandler_base *) dir->__fh)->rewinddir (dir);
	}
      set_errno (EINVAL);	/* Diagnosis */
    }
  __except (EFAULT) {}
  __endtry
}

静态 整数
closedir_worker (DIR *dir, 整数 *fdret)
{
  __try
    {
      如果 (dir->__d_cookie == __DIRENT_COOKIE)
	{
	  /* Reset the marker in case the caller tries to use `dir' again.  */
	  dir->__d_cookie = 0;

	  整数 res = ((fhandler_base *) dir->__fh)->closedir (dir);

	  如果 (fdret)
	    *fdret = dir->__d_fd;
	  否则
	    close (dir->__d_fd);

	  free (dir->__d_dirname);
	  free (dir->__d_dirent);
	  free (dir);
	  返回 res;
	}
      set_errno (EBADF);
    }
  __except (EFAULT) {}
  __endtry
  返回 -1;
}

/* closedir: POSIX 5.1.2.1 */
外部 "C" 整数
closedir (DIR *dir)
{
  整数 res;

  res = closedir_worker (dir, NULL);
  syscall_printf ("%R = closedir(%p)", res, dir);
  返回 res;
}

外部 "C" 整数
fdclosedir (DIR *dir)
{
  整数 fd = -1;

  closedir_worker (dir, &fd);
  syscall_printf ("%d = fdclosedir(%p)", fd, dir);
  返回 fd;
}

/* mkdir: POSIX 5.4.1.1 */
外部 "C" 整数
mkdir (常量 字符 *dir, mode_t mode)
{
  整数 res = -1;
  fhandler_base *fh = NULL;
  tmp_pathbuf tp;

  __try
    {
      如果 (!*dir)
	{
	  set_errno (ENOENT);
	  __leave;
	}
      /* Following Linux, and intentionally ignoring POSIX, do not
	 resolve the last component of DIR if it is a symlink, even if
	 DIR has a trailing slash.  Achieve this by stripping trailing
	 slashes or backslashes.

	 Exception: If DIR == 'x:' followed by one or more slashes or
	 backslashes, and if there's at least one backslash, assume
	 that the user is referring to the root directory of drive x.
	 Retain one backslash in this case.  */
      如果 (isdirsep (dir[strlen (dir) - 1]))
	{
	  /* This converts // to /, but since both give EEXIST, we're okay.  */
	  字符 *buf;
	  字符 *p = stpcpy (buf = tp.c_get (), dir) - 1;
	  布尔类型 msdos = 假;
	  dir = buf;
	  当 (p > dir && isdirsep (*p))
	    {
	      如果 (*p == '\\')
		msdos = 真;
	      *p-- = '\0';
	    }
	  如果 (msdos && p == dir + 1 && isdrive (dir))
	    p[1] = '\\';
	}
      如果 (!(fh = build_fh_name (dir, PC_SYM_NOFOLLOW)))
	__leave;   /* errno already set */;

      如果 (fh->error ())
	{
	  debug_printf ("got %d error from build_fh_name", fh->error ());
	  set_errno (fh->error ());
	}
      否则 如果 (fh->exists ())
	set_errno (EEXIST);
      否则 如果 (has_dot_last_component (dir, 真))
	set_errno (ENOENT);
      否则 如果 (!fh->mkdir (mode))
	res = 0;
      删除 fh;
    }
  __except (EFAULT) {}
  __endtry
  syscall_printf ("%R = mkdir(%s, %d)", res, dir, mode);
  返回 res;
}

/* rmdir: POSIX 5.5.2.1 */
外部 "C" 整数
rmdir (常量 字符 *dir)
{
  整数 res = -1;
  fhandler_base *fh = NULL;
  tmp_pathbuf tp;

  __try
    {
      如果 (!*dir)
	{
	  set_errno (ENOENT);
	  __leave;
	}
      /* Following Linux, and intentionally ignoring POSIX, do not
	 resolve the last component of DIR if it is a symlink, even if
	 DIR has a trailing slash.  Achieve this by stripping trailing
	 slashes or backslashes.

	 Exception: If DIR == 'x:' followed by one or more slashes or
	 backslashes, and if there's at least one backslash, assume
	 that the user is referring to the root directory of drive x.
	 Retain one backslash in this case.  */
      如果 (isdirsep (dir[strlen (dir) - 1]))
	{
	  /* This converts // to /, but since both give ENOTEMPTY,
	     we're okay.  */
	  字符 *buf;
	  字符 *p = stpcpy (buf = tp.c_get (), dir) - 1;
	  布尔类型 msdos = 假;
	  dir = buf;
	  当 (p > dir && isdirsep (*p))
	    {
	      如果 (*p == '\\')
		msdos = 真;
	      *p-- = '\0';
	    }
	  如果 (msdos && p == dir + 1 && isdrive (dir))
	    p[1] = '\\';
	}
      如果 (!(fh = build_fh_name (dir, PC_SYM_NOFOLLOW)))
	__leave;   /* errno already set */;

      如果 (fh->error ())
	{
	  debug_printf ("got %d error from build_fh_name", fh->error ());
	  set_errno (fh->error ());
	}
      否则 如果 (!fh->exists ())
	set_errno (ENOENT);
      否则 如果 (has_dot_last_component (dir, 假))
	set_errno (EINVAL);
      否则 如果 (!fh->rmdir ())
	res = 0;
      删除 fh;
    }
  __except (EFAULT) {}
  __endtry
  syscall_printf ("%R = rmdir(%s)", res, dir);
  返回 res;
}
