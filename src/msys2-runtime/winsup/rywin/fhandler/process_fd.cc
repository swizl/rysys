/* fhandler_process_fd.cc: fhandler for /proc/<pid>/fd/<desc> operations

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include "path.h"
#include "fhandler.h"
#include "fhandler_virtual.h"
#include "pinfo.h"
#include "dtable.h"
#include "cygheap.h"
#include "tls_pbuf.h"

fhandler_base *
fhandler_process_fd::fetch_fh (HANDLE &out_hdl, uint32_t flags)
{
  常量 字符 *path;
  字符 *e;
  整数 fd;
  HANDLE proc;
  HANDLE hdl = NULL;
  path_conv pc;

  path = get_name () + proc_len + 1;
  pid = strtoul (path, &e, 10);
  path = e + 4;
  fd = strtoul (path, &e, 10);

  out_hdl = NULL;
  如果 (pid == myself->pid)
    {
      cygheap_fdget cfd (fd, 真);
      如果 (cfd < 0)
	返回 NULL;
      如果 ((flags & FFH_LINKAT)
	 && (cfd->get_flags () & (O_TMPFILE | O_EXCL)) == (O_TMPFILE | O_EXCL))
	{
	  set_errno (ENOENT);
	  返回 NULL;
	}
      proc = GetCurrentProcess ();
      pc << cfd->pc;
      hdl = cfd->get_handle ();
    }
  否则
    {
      pinfo p (pid);
      如果 (!p)
	{
	  set_errno (ENOENT);
	  返回 NULL;
	}
      proc = OpenProcess (PROCESS_DUP_HANDLE, 假, p->dwProcessId);
      如果 (!proc)
	{
	  __seterrno ();
	  返回 NULL;
	}
      size_t size;
      空 *buf = p->file_pathconv (fd, flags, size);
      如果 (size == 0)
	{
	  set_errno (ENOENT);
	  CloseHandle (proc);
	  返回 NULL;
	}
      hdl = pc.deserialize (buf);
    }
  如果 (hdl == NULL)
    {
      如果 (proc != GetCurrentProcess ())
	CloseHandle (proc);
      set_errno (EACCES);
      返回 NULL;
    }
  BOOL ret = DuplicateHandle (proc, hdl, GetCurrentProcess (), &hdl,
			      0, FALSE, DUPLICATE_SAME_ACCESS);
  如果 (proc != GetCurrentProcess ())
    CloseHandle (proc);
  如果 (!ret)
    {
      __seterrno ();
      CloseHandle (hdl);
      返回 NULL;
    }
  /* relative path?  This happens for special types like pipes and sockets. */
  如果 (*pc.get_posix () != '/')
    {
      tmp_pathbuf tp;
      字符 *fullpath = tp.c_get ();

      stpcpy (stpncpy (fullpath, get_name (), path - get_name ()),
	      pc.get_posix ());
      pc.set_posix (fullpath);
    }
  fhandler_base *fh = build_fh_pc (pc);
  如果 (!fh)
    {
      CloseHandle (hdl);
      返回 NULL;
    }
  out_hdl = hdl;
  返回 fh;
}

fhandler_base *
fhandler_process_fd::fd_reopen (整数 flags, mode_t mode)
{
  fhandler_base *fh;
  HANDLE hdl;

  fh = fetch_fh (hdl, 0);
  如果 (!fh)
    返回 NULL;
  fh->set_handle (hdl);
  整数 ret = fh->open_with_arch (flags, mode);
  CloseHandle (hdl);
  如果 (!ret)
    {
      删除 fh;
      fh = NULL;
    }
  返回 fh;
}

整数
fhandler_process_fd::fstat (结构体 stat *statbuf)
{
  如果 (!pc.follow_fd_symlink ())
    返回 fhandler_process::fstat (statbuf);

  fhandler_base *fh;
  HANDLE hdl;

  fh = fetch_fh (hdl, 0);
  如果 (!fh)
    返回 -1;
  fh->set_handle (hdl);
  整数 ret = fh->fstat (statbuf);
  CloseHandle (hdl);
  删除 fh;
  返回 ret;
}

整数
fhandler_process_fd::link (常量 字符 *newpath)
{
  fhandler_base *fh;
  HANDLE hdl;

  fh = fetch_fh (hdl, FFH_LINKAT);
  如果 (!fh)
    返回 -1;
  fh->set_handle (hdl);
  整数 ret = fh->link (newpath);
  CloseHandle (hdl);
  删除 fh;
  返回 ret;
}
