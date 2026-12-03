/* fhandler_virtual.cc: base fhandler class for virtual filesystems

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include <rywin/acl.h>
#include <sys/statvfs.h>
#include "cygerrno.h"
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#include "sync.h"
#include "child_info.h"

#include <dirent.h>

fhandler_virtual::fhandler_virtual ():
  fhandler_base (), filebuf (NULL)
{
}

fhandler_virtual::~fhandler_virtual ()
{
  如果 (filebuf)
    {
      cfree (filebuf);
      filebuf = NULL;
    }
}

空
fhandler_virtual::fixup_after_exec ()
{
}

DIR *
fhandler_virtual::opendir (整数 fd)
{
  DIR *dir;
  DIR *res = NULL;
  size_t len;

  如果 ((len = strlen (get_name ())) > PATH_MAX - 3)
    set_errno (ENAMETOOLONG);
  否则 如果 ((dir = (DIR *) malloc (大小 (DIR))) == NULL)
    set_errno (ENOMEM);
  否则 如果 ((dir->__d_dirname = (字符 *) malloc (len + 3)) == NULL)
    {
      free (dir);
      set_errno (ENOMEM);
    }
  否则 如果 ((dir->__d_dirent =
      (结构体 dirent *) malloc (大小 (结构体 dirent))) == NULL)
    {
      free (dir->__d_dirname);
      free (dir);
      set_errno (ENOMEM);
    }
  否则
    {
      strcpy (dir->__d_dirname, get_name ());
      dir->__d_dirent->__d_version = __DIRENT_VERSION;
      dir->__d_cookie = __DIRENT_COOKIE;
      dir->__handle = INVALID_HANDLE_VALUE;
      dir->__d_position = 0;
      dir->__flags = 0;

      如果 (fd >= 0)
	{
	  dir->__d_fd = fd;
	  dir->__fh = 这个;
	  res = dir;
	}
      否则
	{
	  cygheap_fdnew cfd;
	  如果 (cfd >= 0 && open (O_RDONLY, 0))
	    {
	      cfd = 这个;
	      dir->__d_fd = cfd;
	      dir->__fh = 这个;
	      res = dir;
	    }
	}
      close_on_exec (真);
    }

  syscall_printf ("%p = opendir (%s)", res, get_name ());
  返回 res;
}

长整型
fhandler_virtual::telldir (DIR * dir)
{
  返回 dir->__d_position;
}

空
fhandler_virtual::seekdir (DIR * dir, 长整型 loc)
{
  dir->__flags |= dirent_saw_dot | dirent_saw_dot_dot;
  dir->__d_position = loc;
}

空
fhandler_virtual::rewinddir (DIR * dir)
{
  dir->__d_position = 0;
  dir->__flags |= dirent_saw_dot | dirent_saw_dot_dot;
}

整数
fhandler_virtual::closedir (DIR * dir)
{
  返回 0;
}

off_t
fhandler_virtual::lseek (off_t offset, 整数 whence)
{
  /*
   * On Linux, when you lseek within a /proc file,
   * the contents of the file are updated.
   */
  如果 (!fill_filebuf ())
    返回 (off_t) -1;
  开关 (whence)
    {
    情况 SEEK_SET:
      position = offset;
      中断;
    情况 SEEK_CUR:
      position += offset;
      中断;
    情况 SEEK_END:
      position = filesize + offset;
      中断;
    默认:
      set_errno (EINVAL);
      返回 (off_t) -1;
    }
  返回 position;
}

整数
fhandler_virtual::dup (fhandler_base * child, 整数 flags)
{
  整数 ret = fhandler_base::dup (child, flags);

  如果 (!ret)
    {
      fhandler_virtual *fhproc_child = (fhandler_virtual *) child;
      fhproc_child->filebuf = (字符 *) cmalloc_abort (HEAP_BUF, filesize);
      memcpy (fhproc_child->filebuf, filebuf, filesize);
    }
  返回 ret;
}

整数
fhandler_virtual::close (整数 flag)
{
  如果 (!have_execed)
    {
      如果 (filebuf)
	{
	  cfree (filebuf);
	  filebuf = NULL;
	}
    }
  返回 0;
}

空
fhandler_virtual::read (空 *ptr, size_t& len)
{
  如果 (len == 0)
    返回;
  如果 (diropen)
    {
      set_errno (EISDIR);
      len = (size_t) -1;
      返回;
    }
  如果 (!filebuf)
    {
      len = (size_t) 0;
      返回;
    }
  如果 ((ssize_t) len > filesize - position)
    len = (size_t) (filesize - position);
  如果 ((ssize_t) len < 0)
    len = 0;
  否则
    memcpy (ptr, filebuf + position, len);
  position += len;
}

ssize_t
fhandler_virtual::write (常量 空 *ptr, size_t len)
{
  set_errno (EACCES);
  返回 -1;
}

/* low-level open for all proc files */
整数
fhandler_virtual::open (整数 flags, mode_t mode)
{
  rbinary (真);
  wbinary (真);

  set_flags ((flags & ~O_TEXT) | O_BINARY);

  返回 1;
}

virtual_ftype_t
fhandler_virtual::exists ()
{
  返回 virt_none;
}

布尔类型
fhandler_virtual::fill_filebuf ()
{
  返回 真;
}

整数
fhandler_virtual::fchmod (mode_t mode)
{
  /* Same as on Linux. */
  set_errno (EPERM);
  返回 -1;
}

整数
fhandler_virtual::fchown (uid_t uid, gid_t gid)
{
  /* Same as on Linux. */
  set_errno (EPERM);
  返回 -1;
}

整数
fhandler_virtual::facl (整数 cmd, 整数 nentries, aclent_t *aclbufp)
{
  整数 res = fhandler_base::facl (cmd, nentries, aclbufp);
  如果 (res >= 0 && cmd == GETACL)
    {
      aclbufp[0].a_perm = (S_IRUSR | (pc.isdir () ? S_IXUSR : 0)) >> 6;
      aclbufp[1].a_perm = (S_IRGRP | (pc.isdir () ? S_IXGRP : 0)) >> 3;
      aclbufp[2].a_perm = S_IROTH | (pc.isdir () ? S_IXOTH : 0);
    }
  返回 res;
}

整数
fhandler_virtual::fstatvfs (结构体 statvfs *sfs)
{
  /* Virtual file system.  Just return an empty buffer with a few values
     set to something useful.  Just as on Linux. */
  memset (sfs, 0, 大小 (*sfs));
  sfs->f_bsize = sfs->f_frsize = 4096;
  sfs->f_flag = ST_RDONLY;
  sfs->f_namemax = NAME_MAX;
  返回 0;
}
