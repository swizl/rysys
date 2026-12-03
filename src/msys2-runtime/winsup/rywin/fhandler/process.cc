/* fhandler_process.cc: fhandler for /proc/<pid> virtual filesystem

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include <stdlib.h>
#include <stdio.h>
#include <sys/cygwin.h>
#include "cygerrno.h"
#include "security.h"
#include "path.h"
#include "fhandler.h"
#include "fhandler_virtual.h"
#include "pinfo.h"
#include "shared_info.h"
#include "dtable.h"
#include "cygheap.h"
#include "ntdll.h"
#include "cygtls.h"
#include "mount.h"
#include "tls_pbuf.h"
#include <sys/sysmacros.h>
#include <sys/param.h>
#include <ctype.h>

#define _LIBC
#include <dirent.h>

静态 off_t 格式化进程映射 (空 *, 字符 *&);
静态 off_t 格式化进程统计 (空 *, 字符 *&);
静态 off_t 格式化进程状态 (空 *, 字符 *&);
静态 off_t 格式化进程内存统计 (空 *, 字符 *&);
静态 off_t 格式化进程视窗名 (空 *, 字符 *&);
静态 off_t 格式化进程视窗标识 (空 *, 字符 *&);
静态 off_t 格式化进程可执行名 (空 *, 字符 *&);
静态 off_t 格式化进程根目录 (空 *, 字符 *&);
静态 off_t 格式化进程当前目录 (空 *, 字符 *&);
静态 off_t 格式化进程命令行 (空 *, 字符 *&);
静态 off_t 格式化进程父标识 (空 *, 字符 *&);
静态 off_t 格式化进程用户标识 (空 *, 字符 *&);
静态 off_t 格式化进程组标识 (空 *, 字符 *&);
静态 off_t 格式化进程会话标识 (空 *, 字符 *&);
静态 off_t 格式化进程组群标识 (空 *, 字符 *&);
静态 off_t 格式化进程控制终端 (空 *, 字符 *&);
静态 off_t 格式化进程文件描述符 (空 *, 字符 *&);
静态 off_t 格式化进程挂载 (空 *, 字符 *&);
静态 off_t 格式化进程挂载信息 (空 *, 字符 *&);
静态 off_t 格式化进程环境 (空 *, 字符 *&);

静态 常量 virt_tab_t process_tab[] =
{
  { _VN ("."),          FH_PROCESS,   virt_directory, NULL },
  { _VN (".."),         FH_PROCESS,   virt_directory, NULL },
  { _VN ("cmdline"),    FH_PROCESS,   virt_file,      格式化进程命令行 },
  { _VN ("ctty"),       FH_PROCESS,   virt_file,      格式化进程控制终端 },
  { _VN ("cwd"),        FH_PROCESS,   virt_symlink,   格式化进程当前目录 },
  { _VN ("environ"),    FH_PROCESS,   virt_file,      格式化进程环境 },
  { _VN ("exe"),        FH_PROCESS,   virt_symlink,   格式化进程可执行名 },
  { _VN ("exename"),    FH_PROCESS,   virt_file,      格式化进程可执行名 },
  { _VN ("fd"),         FH_PROCESSFD, virt_directory, 格式化进程文件描述符 },
  { _VN ("gid"),        FH_PROCESS,   virt_file,      格式化进程组群标识 },
  { _VN ("maps"),       FH_PROCESS,   virt_file,      格式化进程映射 },
  { _VN ("mountinfo"),  FH_PROCESS,   virt_file,      格式化进程挂载信息 },
  { _VN ("mounts"),     FH_PROCESS,   virt_file,      格式化进程挂载 },
  { _VN ("pgid"),       FH_PROCESS,   virt_file,      格式化进程组标识 },
  { _VN ("ppid"),       FH_PROCESS,   virt_file,      格式化进程父标识 },
  { _VN ("root"),       FH_PROCESS,   virt_symlink,   格式化进程根目录 },
  { _VN ("sid"),        FH_PROCESS,   virt_file,      格式化进程会话标识 },
  { _VN ("stat"),       FH_PROCESS,   virt_file,      格式化进程统计 },
  { _VN ("statm"),      FH_PROCESS,   virt_file,      格式化进程内存统计 },
  { _VN ("status"),     FH_PROCESS,   virt_file,      格式化进程状态 },
  { _VN ("uid"),        FH_PROCESS,   virt_file,      格式化进程用户标识 },
  { _VN ("winexename"), FH_PROCESS,   virt_file,      格式化进程视窗名 },
  { _VN ("winpid"),     FH_PROCESS,   virt_file,      格式化进程视窗标识 },
  { NULL, 0,	        FH_NADA,      virt_none,      NULL }
};

静态 常量 整数 PROCESS_LINK_COUNT =
  (大小 (process_tab) / 大小 (virt_tab_t)) - 1;
整数 get_process_state (DWORD dwProcessId, DWORD *num_threads);
静态 布尔类型 取内存值 (DWORD dwProcessId, size_t &vmsize, size_t &vmrss,
			    size_t &vmtext, size_t &vmdata, size_t &vmlib,
			    size_t &vmshare);

virtual_ftype_t
fhandler_process::exists ()
{
  常量 字符 *path = get_name ();
  debug_printf ("exists (%s)", path);
  path += proc_len + 1;
  当 (*path != 0 && !isdirsep (*path))
    path++;
  如果 (*path == 0)
    {
      fileid () = 0;
      返回 virt_rootdir;
    }

  virt_tab_t *entry = virt_tab_search (path + 1, 真, process_tab,
				       PROCESS_LINK_COUNT);
  如果 (entry)
    {
      如果 (!path[entry->name_len + 1])
	{
	  fileid () = entry - process_tab;
	  返回 entry->type;
	}
      如果 (entry->type == virt_directory)	/* fd subdir only */
	{
	  fileid () = entry - process_tab;
	  如果 (fill_filebuf ())
	    返回 fd_type;
	  /* Check for nameless device entries. */
	  path = strrchr (path, '/');
	  如果 (path && *++path)
	    {
	      如果 (!strncmp (path, "pipe:[", 6))
		返回 virt_pipe;
	      否则 如果 (!strncmp (path, "socket:[", 8))
		返回 virt_socket;
	    }
	}
    }
  fileid () = -1;
  返回 virt_none;
}

fhandler_process::fhandler_process ():
  fhandler_proc ()
{
}

整数
fhandler_process::fstat (结构体 stat *buf)
{
  常量 字符 *path = get_name ();
  整数 file_type = exists ();
  fhandler_base::fstat (buf);
  path += proc_len + 1;
  pid = atoi (path);

  pinfo p (pid);
  /* If p->pid != pid, then pid is actually the Windows PID for an execed
     Cygwin process, and the pinfo entry is the additional entry created
     at exec time.  We don't want to enable the user to access a process
     entry by using the Win32 PID, though. */
  如果 (!p || p->pid != pid)
    {
      set_errno (ENOENT);
      返回 -1;
    }

  buf->st_mode &= ~_IFMT & NO_W;

  开关 (file_type)
    {
    情况 virt_none:
      set_errno (ENOENT);
      返回 -1;
    情况 virt_directory:
    情况 virt_rootdir:
      buf->st_ctime = buf->st_mtime = buf->st_birthtime = p->start_time;
      buf->st_ctim.tv_nsec = buf->st_mtim.tv_nsec
	= buf->st_birthtim.tv_nsec = 0;
      time_as_timestruc_t (&buf->st_atim);
      buf->st_uid = p->uid;
      buf->st_gid = p->gid;
      buf->st_mode |= S_IFDIR | S_IXUSR | S_IXGRP | S_IXOTH;
      如果 (file_type == virt_directory)
	buf->st_nlink = 2;
      否则
	buf->st_nlink = 3;
      返回 0;
    情况 virt_symlink:
    情况 virt_fdsymlink:
      buf->st_uid = p->uid;
      buf->st_gid = p->gid;
      buf->st_mode = S_IFLNK | S_IRWXU | S_IRWXG | S_IRWXO;
      返回 0;
    情况 virt_pipe:
      buf->st_uid = p->uid;
      buf->st_gid = p->gid;
      buf->st_mode = S_IFIFO | S_IRUSR | S_IWUSR;
      返回 0;
    情况 virt_socket:
      buf->st_uid = p->uid;
      buf->st_gid = p->gid;
      buf->st_mode = S_IFSOCK | S_IRUSR | S_IWUSR;
      返回 0;
    情况 virt_file:
    默认:
      buf->st_uid = p->uid;
      buf->st_gid = p->gid;
      buf->st_mode |= S_IFREG | S_IRUSR | S_IRGRP | S_IROTH;
      返回 0;
    }
}

DIR *
fhandler_process::opendir (整数 fd)
{
  DIR *dir = fhandler_virtual::opendir (fd);
  如果 (dir && process_tab[fileid ()].fhandler == FH_PROCESSFD)
    fill_filebuf ();
  返回 dir;
}

整数
fhandler_process::closedir (DIR *dir)
{
  返回 fhandler_virtual::closedir (dir);
}

整数
fhandler_process::readdir (DIR *dir, dirent *de)
{
  整数 res = ENMFILE;
  如果 (process_tab[fileid ()].fhandler == FH_PROCESSFD)
    {
      如果 ((size_t) dir->__d_position >= 2 + filesize / 大小 (整数))
	跳转 out;
    }
  否则 如果 (dir->__d_position >= PROCESS_LINK_COUNT)
    跳转 out;
  如果 (process_tab[fileid ()].fhandler == FH_PROCESSFD && dir->__d_position > 1)
    {
      整数 *p = (整数 *) filebuf;
      __small_sprintf (de->d_name, "%d", p[dir->__d_position++ - 2]);
      de->d_type = DT_LNK;
    }
  否则
    {
      strcpy (de->d_name, process_tab[dir->__d_position].name);
      de->d_type = virt_ftype_to_dtype (process_tab[dir->__d_position].type);
      dir->__d_position++;
    }
  dir->__flags |= dirent_saw_dot | dirent_saw_dot_dot;
  res = 0;
out:
  syscall_printf ("%d = readdir(%p, %p) (%s)", res, dir, de, de->d_name);
  返回 res;
}

整数
fhandler_process::open (整数 flags, mode_t mode)
{
  整数 res = fhandler_virtual::open (flags, mode);
  如果 (!res)
    跳转 out;

  nohandle (真);

  常量 字符 *path;
  path = get_name () + proc_len + 1;
  pid = atoi (path);
  当 (*path != 0 && !isdirsep (*path))
    path++;

  如果 (*path == 0)
    {
      如果 ((flags & (O_CREAT | O_EXCL)) == (O_CREAT | O_EXCL))
	{
	  set_errno (EEXIST);
	  res = 0;
	  跳转 out;
	}
      否则 如果 (flags & O_WRONLY)
	{
	  set_errno (EISDIR);
	  res = 0;
	  跳转 out;
	}
      否则
	{
	  diropen = 真;
	  跳转 success;
	}
    }

  virt_tab_t *entry;
  entry = virt_tab_search (path + 1, 真, process_tab, PROCESS_LINK_COUNT);
  如果 (!entry)
    {
      set_errno ((flags & O_CREAT) ? EROFS : ENOENT);
      res = 0;
      跳转 out;
    }
  如果 (entry->fhandler == FH_PROCESSFD)
    {
      diropen = 真;
      跳转 success;
    }
  如果 (flags & O_WRONLY)
    {
      set_errno (EROFS);
      res = 0;
      跳转 out;
    }

  fileid () = entry - process_tab;
  如果 (!fill_filebuf ())
	{
	  res = 0;
	  跳转 out;
	}

  如果 (flags & O_APPEND)
    position = filesize;
  否则
    position = 0;

success:
  res = 1;
  set_flags ((flags & ~O_TEXT) | O_BINARY);
  set_open_status ();
out:
  syscall_printf ("%d = fhandler_proc::open(%y, 0%o)", res, flags, mode);
  返回 res;
}

结构体 process_fd_t {
  常量 字符 *path;
  _pinfo *p;
  virtual_ftype_t *fd_type;
};

布尔类型
fhandler_process::fill_filebuf ()
{
  常量 字符 *path;
  path = get_name () + proc_len + 1;
  如果 (!pid)
    pid = atoi (path);

  pinfo p (pid);
  /* If p->pid != pid, then pid is actually the Windows PID for an execed
     Cygwin process, and the pinfo entry is the additional entry created
     at exec time.  We don't want to enable the user to access a process
     entry by using the Win32 PID, though. */
  如果 (!p || p->pid != pid)
    {
      set_errno (ENOENT);
      返回 假;
    }

  如果 (process_tab[fileid ()].format_func)
    {
      如果 (process_tab[fileid ()].fhandler == FH_PROCESSFD)
	{
	  process_fd_t fd = { path, p , &fd_type };
	  filesize = process_tab[fileid ()].format_func (&fd, filebuf);
	}
      否则
	filesize = process_tab[fileid ()].format_func (p, filebuf);
      返回 filesize < 0 ? 假 : 真;
    }
  返回 假;
}

静态 off_t
格式化进程文件描述符 (空 *data, 字符 *&destbuf)
{
  _pinfo *p = ((process_fd_t *) data)->p;
  常量 字符 *path = ((process_fd_t *) data)->path;
  size_t fs = 0;
  /* path looks like "$PID/fd", "$PID/fd/", "$PID/fd/[0-9]*".  In the latter
     case a trailing slash and more followup chars are allowed, provided the
     descriptor symlink points to a directory. */
  字符 *fdp = strchr (path, '/') + 3;
  /* The "fd" directory itself? */
  如果 (fdp[0] =='\0' || (fdp[0] == '/' && fdp[1] == '\0'))
    {
      如果 (destbuf)
	cfree (destbuf);
      destbuf = p ? p->fds (fs) : NULL;
      *((process_fd_t *) data)->fd_type = virt_symlink;
    }
  否则
    {
      字符 *e;
      整数 fd;

      如果 (destbuf)
	cfree (destbuf);
      fd = strtol (++fdp, &e, 10);
      如果 (fd < 0 || e == fdp || (*e != '/' && *e != '\0'))
	{
	  set_errno (ENOENT);
	  返回 -1;
	}
      destbuf = p ? p->fd (fd, fs) : NULL;
      如果 (!destbuf || !*destbuf)
	{
	  set_errno (ENOENT);
	  返回 -1;
	}
      如果 (*e == '\0')
	*((process_fd_t *) data)->fd_type = virt_fdsymlink;
      否则 /* trailing path */
	{
	  /* Does the descriptor link point to a directory? */
	  布尔类型 dir;
	  如果 (*destbuf != '/')	/* e.g., "pipe:[" or "socket:[" */
	    dir = 假;
	  否则
	    {
	      path_conv pc (destbuf);
	      dir = pc.isdir ();
	    }
	  如果 (!dir)
	    {
	      set_errno (ENOTDIR);
	      cfree (destbuf);
	      返回 -1;
	    }
	  字符 *newbuf = (字符 *) cmalloc_abort (HEAP_STR, strlen (destbuf)
							   + strlen (e) + 1);
	  stpcpy (stpcpy (newbuf, destbuf), e);
	  cfree (destbuf);
	  destbuf = newbuf;
	  *((process_fd_t *) data)->fd_type = virt_fsdir;
	}
    }
  返回 fs;
}

静态 off_t
格式化进程父标识 (空 *data, 字符 *&destbuf)
{
  _pinfo *p = (_pinfo *) data;
  destbuf = (字符 *) crealloc_abort (destbuf, 40);
  返回 __small_sprintf (destbuf, "%d\n", p->ppid);
}

静态 off_t
格式化进程用户标识 (空 *data, 字符 *&destbuf)
{
  _pinfo *p = (_pinfo *) data;
  destbuf = (字符 *) crealloc_abort (destbuf, 40);
  返回 __small_sprintf (destbuf, "%d\n", p->uid);
}

静态 off_t
格式化进程组标识 (空 *data, 字符 *&destbuf)
{
  _pinfo *p = (_pinfo *) data;
  destbuf = (字符 *) crealloc_abort (destbuf, 40);
  返回 __small_sprintf (destbuf, "%d\n", p->pgid);
}

静态 off_t
格式化进程会话标识 (空 *data, 字符 *&destbuf)
{
  _pinfo *p = (_pinfo *) data;
  destbuf = (字符 *) crealloc_abort (destbuf, 40);
  返回 __small_sprintf (destbuf, "%d\n", p->sid);
}

静态 off_t
格式化进程组群标识 (空 *data, 字符 *&destbuf)
{
  _pinfo *p = (_pinfo *) data;
  destbuf = (字符 *) crealloc_abort (destbuf, 40);
  返回 __small_sprintf (destbuf, "%d\n", p->gid);
}

静态 off_t
格式化进程控制终端 (空 *data, 字符 *&destbuf)
{
  _pinfo *p = (_pinfo *) data;
  如果 (!CTTY_IS_VALID (p->ctty))
    {
      destbuf = (字符 *) crealloc_abort (destbuf, 2);
      返回 __small_sprintf (destbuf, "\n");
    }
  device d;
  d.parse (p->ctty);
  destbuf = (字符 *) crealloc_abort (destbuf, strlen (d.name ()) + 2);
  返回 __small_sprintf (destbuf, "%s\n", d.name ());
}

静态 off_t
格式化进程根目录 (空 *data, 字符 *&destbuf)
{
  _pinfo *p = (_pinfo *) data;
  size_t fs;

  如果 (destbuf)
    {
      cfree (destbuf);
      destbuf = NULL;
    }
  destbuf = p ? p->root (fs) : NULL;
  如果 (!destbuf || !*destbuf)
    {
      destbuf = cstrdup ("<defunct>");
      fs = strlen (destbuf) + 1;
    }
  返回 fs;
}

静态 off_t
格式化进程当前目录 (空 *data, 字符 *&destbuf)
{
  _pinfo *p = (_pinfo *) data;
  size_t fs;

  如果 (destbuf)
    {
      cfree (destbuf);
      destbuf = NULL;
    }
  destbuf = p ? p->cwd (fs) : NULL;
  如果 (!destbuf || !*destbuf)
    {
      destbuf = cstrdup ("<defunct>");
      fs = strlen (destbuf) + 1;
    }
  返回 fs;
}

静态 off_t
格式化进程命令行 (空 *data, 字符 *&destbuf)
{
  _pinfo *p = (_pinfo *) data;
  size_t fs;

  如果 (destbuf)
    {
      cfree (destbuf);
      destbuf = NULL;
    }
  destbuf = p ? p->cmdline (fs) : NULL;
  如果 (destbuf && *destbuf)
    返回 fs;
  返回 格式化进程可执行名 (data, destbuf);
}

静态 off_t
格式化进程可执行名 (空 *data, 字符 *&destbuf)
{
  _pinfo *p = (_pinfo *) data;
  整数 len;
  tmp_pathbuf tp;

  字符 *buf = tp.c_get ();
  如果 (p->process_state & PID_EXITED)
    stpcpy (buf, "<defunct>");
  否则
    {
      mount_table->conv_to_posix_path (p->progname, buf, CCP_RELATIVE);
      len = strlen (buf);
      如果 (len > 4)
	{
	  字符 *s = buf + len - 4;
	  如果 (ascii_strcasematch (s, ".exe"))
	    *s = 0;
	}
    }
  destbuf = (字符 *) crealloc_abort (destbuf, (len = strlen (buf)) + 1);
  stpcpy (destbuf, buf);
  返回 len;
}

静态 off_t
格式化进程视窗标识 (空 *data, 字符 *&destbuf)
{
  _pinfo *p = (_pinfo *) data;
  destbuf = (字符 *) crealloc_abort (destbuf, 20);
  返回 __small_sprintf (destbuf, "%d\n", p->dwProcessId);
}

静态 off_t
格式化进程视窗名 (空 *data, 字符 *&destbuf)
{
  _pinfo *p = (_pinfo *) data;
  size_t len = sys_wcstombs (NULL, 0, p->progname);
  destbuf = (字符 *) crealloc_abort (destbuf, len + 1);
  /* With trailing \0 for backward compat reasons. */
  sys_wcstombs (destbuf, len + 1, p->progname);
  返回 len;
}

静态 off_t
格式化进程环境 (空 *data, 字符 *&destbuf)
{
  _pinfo *p = (_pinfo *) data;
  size_t fs;

  如果 (destbuf)
    {
      cfree (destbuf);
      destbuf = NULL;
    }
  destbuf = p ? p->environ (fs) : NULL;
  如果 (!destbuf || !*destbuf)
    {
      destbuf = cstrdup ("<defunct>");
      fs = strlen (destbuf) + 1;
    }
  返回 fs;
}

结构体 heap_info
{
  结构体 heap
  {
    heap *next;
    无符号 heap_id;
    字符 *base;
    字符 *end;
    无符号 长整型 flags;
  };
  heap *heap_vm_chunks;

  heap_info (DWORD pid)
    : heap_vm_chunks (NULL)
  {
    PDEBUG_BUFFER buf;
    宽字符 mtx_name [32];
    HANDLE mtx;
    NTSTATUS status;
    PDEBUG_HEAP_ARRAY harray;

    /* We need a global mutex here, because RtlQueryProcessDebugInformation
       is neither thread-safe, nor multi-process-safe.  If it's called in
       parallel on the same process it can crash that process.  We can't
       avoid this if a non-Cygwin app calls RtlQueryProcessDebugInformation
       on the same process in parallel, but we can avoid Cygwin processes
       crashing process PID just because they open /proc/PID/maps in parallel
       by serializing RtlQueryProcessDebugInformation on the same process.

       Note that the mutex guards the entire code from
       RtlCreateQueryDebugBuffer to RtlDestroyQueryDebugBuffer including the
       code accessing the debug buffer.  Apparently the debug buffer needs
       safeguarded against parallel access all the time it's used!!! */
    __small_swprintf (mtx_name, L"cyg-heapinfo-mtx-%u", pid);
    mtx = CreateMutexW (&sec_none_nih, FALSE, mtx_name);
    如果 (!mtx)
      返回;
    WaitForSingleObject (mtx, INFINITE);
    buf = RtlCreateQueryDebugBuffer (16 * 65536, FALSE);
    如果 (buf)
      status = RtlQueryProcessDebugInformation (pid,
						PDI_HEAPS | PDI_HEAP_BLOCKS,
						buf);
    如果 (!buf)
      {
	ReleaseMutex (mtx);
	CloseHandle (mtx);
	返回;
      }
    如果 (NT_SUCCESS (status)
	&& (harray = (PDEBUG_HEAP_ARRAY) buf->HeapInformation) != NULL)
      循环 (ULONG hcnt = 0; hcnt < harray->Count; ++hcnt)
	{
	  PDEBUG_HEAP_BLOCK barray = (PDEBUG_HEAP_BLOCK)
				     harray->Heaps[hcnt].Blocks;
	  如果 (!barray)
	    继续;
	  循环 (ULONG bcnt = 0; bcnt < harray->Heaps[hcnt].BlockCount; ++bcnt)
	    如果 (barray[bcnt].Flags & 2)
	      {
		heap *h = (heap *) malloc (大小 (heap));
		如果 (h)
		  {
		    *h = (heap) { heap_vm_chunks,
				  hcnt, (字符 *) barray[bcnt].Address,
				  (字符 *) barray[bcnt].Address
					   + barray[bcnt].Size,
				  harray->Heaps[hcnt].Flags };
		    heap_vm_chunks = h;
		  }
	      }
	}
    RtlDestroyQueryDebugBuffer (buf);
    ReleaseMutex (mtx);
    CloseHandle (mtx);
  }

  字符 *fill_if_match (字符 *base, ULONG type, 字符 *dest)
  {
    循环 (heap *h = heap_vm_chunks; h; h = h->next)
      如果 (base >= h->base && base < h->end)
	{
	  字符 *p = dest + __small_sprintf (dest, "[win heap %ld", h->heap_id);
	  如果 (!(h->flags & HEAP_FLAG_NONDEFAULT))
	    p = stpcpy (p, " default");
	  如果 ((h->flags & HEAP_FLAG_SHAREABLE) && (type & MEM_MAPPED))
	    p = stpcpy (p, " shared");
	  如果 (h->flags & HEAP_FLAG_EXECUTABLE)
	    p = stpcpy (p, " exec");
	  如果 (h->flags & HEAP_FLAG_GROWABLE)
	    p = stpcpy (p, " grow");
	  如果 (h->flags & HEAP_FLAG_NOSERIALIZE)
	    p = stpcpy (p, " noserial");
	  如果 (h->flags == HEAP_FLAG_DEBUGGED)
	    p = stpcpy (p, " debug");
	  stpcpy (p, "]");
	  返回 dest;
	}
    返回 NULL;
  }

  ~heap_info ()
  {
    heap *n = 0;
    循环 (heap *m = heap_vm_chunks; m; m = n)
      {
	n = m->next;
	free (m);
      }
  }
};

结构体 thread_info
{
  结构体 region
  {
    region *next;
    ULONG thread_id;
    字符 *start;
    字符 *end;
    布尔类型 teb;
  };
  region *regions;

  thread_info (DWORD pid, HANDLE process)
    : regions (NULL)
  {
    NTSTATUS status;
    PVOID buf = NULL;
    ULONG size = 50 * (大小 (SYSTEM_PROCESS_INFORMATION)
		       + 16 * 大小 (SYSTEM_THREADS));
    PSYSTEM_PROCESS_INFORMATION proc;
    PSYSTEM_THREADS thread;

    做
      {
	buf = realloc (buf, size);
	status = NtQuerySystemInformation (SystemProcessInformation,
					   buf, size, NULL);
	size <<= 1;
      }
    当 (status == STATUS_INFO_LENGTH_MISMATCH);
    如果 (!NT_SUCCESS (status))
      {
	如果 (buf)
	  free (buf);
	debug_printf ("NtQuerySystemInformation, %y", status);
	返回;
      }
    proc = (PSYSTEM_PROCESS_INFORMATION) buf;
    当 (真)
      {
	如果 ((DWORD) (uintptr_t) proc->UniqueProcessId == pid)
	  中断;
	如果 (!proc->NextEntryOffset)
	  {
	    free (buf);
	    返回;
	  }
	proc = (PSYSTEM_PROCESS_INFORMATION) ((PBYTE) proc
					      + proc->NextEntryOffset);
      }
    thread = proc->Threads;
    循环 (ULONG i = 0; i < proc->NumberOfThreads; ++i)
      {
	THREAD_BASIC_INFORMATION tbi;
	TEB teb;
	HANDLE thread_h;

	thread_h = OpenThread (THREAD_QUERY_LIMITED_INFORMATION, FALSE,
			 (ULONG) (ULONG_PTR) thread[i].ClientId.UniqueThread);
	如果 (!thread_h)
	  继续;
	status = NtQueryInformationThread (thread_h, ThreadBasicInformation,
					   &tbi, 大小 tbi, NULL);
	CloseHandle (thread_h);
	如果 (!NT_SUCCESS (status))
	  继续;
	region *r = (region *) malloc (大小 (region));
	如果 (r)
	  {
	    *r = (region) { regions,
			    (ULONG) (ULONG_PTR) thread[i].ClientId.UniqueThread,
			    (字符 *) tbi.TebBaseAddress,
			    (字符 *) tbi.TebBaseAddress
				     + 2 * wincap.page_size (),
			    真 };
	    regions = r;
	  }
	如果 (!ReadProcessMemory (process, (PVOID) tbi.TebBaseAddress,
				&teb, 大小 teb, NULL))
	  继续;
	r = (region *) malloc (大小 (region));
	如果 (r)
	  {
	    *r = (region) { regions,
			    (ULONG) (ULONG_PTR) thread[i].ClientId.UniqueThread,
			    (字符 *) (teb.DeallocationStack
				      ?: teb.Tib.StackLimit),
			    (字符 *) teb.Tib.StackBase,
			    假 };
	    regions = r;
	  }
      }
    free (buf);
  }

  字符 *fill_if_match (字符 *base, ULONG type, 字符 *dest)
  {
    循环 (region *r = regions; r; r = r->next)
      如果 (base >= r->start && base < r->end)
	{
	  字符 *p = dest + __small_sprintf (dest, "[%s (tid %ld)",
					    r->teb ? "teb" : "stack",
					    r->thread_id);
	  如果 (type & MEM_MAPPED)
	    p = stpcpy (p, " shared");
	  stpcpy (p, "]");
	  返回 dest;
	}
    返回 NULL;
  }
  /* Helper to look for TEBs inside single allocated region since W10 1511. */
  字符 *fill_if_match (字符 *start, 字符 *dest)
  {
    循环 (region *r = regions; r; r = r->next)
      如果 (r->teb && start == r->start)
	{
	  __small_sprintf (dest, "[teb (tid %ld)]", r->thread_id);
	  返回 r->end;
	}
    返回 NULL;
  }

  ~thread_info ()
  {
    region *n = 0;
    循环 (region *m = regions; m; m = n)
      {
	n = m->next;
	free (m);
      }
  }
};

静态 off_t
格式化进程映射 (空 *data, 字符 *&destbuf)
{
  _pinfo *p = (_pinfo *) data;
  HANDLE proc = OpenProcess (PROCESS_QUERY_INFORMATION
			     | PROCESS_VM_READ, FALSE, p->dwProcessId);
  如果 (!proc)
    {
      如果 (!(p->process_state & PID_EXITED))
        {
          DWORD error = GetLastError ();
          __seterrno_from_win_error (error);
          debug_printf ("OpenProcess: ret %u; pid: %d", error, p->dwProcessId);
          返回 -1;
        }
      否则
        {
          /* Else it's a zombie process; just return an empty string */
          destbuf = (字符 *) crealloc_abort (destbuf, 1);
          destbuf[0] = '\0';
          返回 0;
        }
    }

  NTSTATUS status;
  PROCESS_BASIC_INFORMATION pbi;
  PPEB peb = NULL;

  memset (&pbi, 0, 大小 (pbi));
  status = NtQueryInformationProcess (proc, ProcessBasicInformation,
				      &pbi, 大小 pbi, NULL);
  如果 (NT_SUCCESS (status))
    peb = pbi.PebBaseAddress;
  /* myself is in the same spot in every process, so is the pointer to the
     procinfo.  But make sure the destructor doesn't try to release procinfo! */
  pinfo proc_pinfo;
  如果 (ReadProcessMemory (proc, &myself, &proc_pinfo, 大小 proc_pinfo, NULL))
    proc_pinfo.preserve ();
  /* The heap info on the cygheap is also in the same spot in each process
     because the cygheap is located at the same address. */
  user_heap_info user_heap;
  shared_region_info region_info;
  ReadProcessMemory (proc, &cygheap->user_heap, &user_heap,
		     大小 user_heap, NULL);
  ReadProcessMemory (proc, &cygheap->shared_regions, &region_info,
		     大小 region_info, NULL);

  off_t len = 0;

  联合体 access
  {
    字符 flags[8];
    off_t word;
  } a;

  结构体 region {
    access a;
    字符 *abase;
    字符 *rbase;
    字符 *rend;
    DWORD state;
  } cur = {{{'\0'}}, (字符 *)1, 0, 0};

  MEMORY_BASIC_INFORMATION mb;
  dos_drive_mappings drive_maps (WITH_FLOPPIES);
  heap_info heaps (p->dwProcessId);
  thread_info threads (p->dwProcessId, proc);
  结构体 stat st;
  长整型 last_pass = 0;

  tmp_pathbuf tp;
  PMEMORY_SECTION_NAME msi = (PMEMORY_SECTION_NAME) tp.w_get ();
  字符 *posix_modname = tp.c_get ();
  size_t maxsize = 0;
  字符 *peb_teb_abase = NULL;

  如果 (destbuf)
    {
      cfree (destbuf);
      destbuf = NULL;
    }

  /* Iterate over each VM region in the address space, coalescing
     memory regions with the same permissions. Once we run out, do one
     last_pass to trigger output of the last accumulated region. */
  循环 (字符 *i = 0;
       VirtualQueryEx (proc, i, &mb, 大小(mb)) || (1 == ++last_pass);
       i = cur.rend)
    {
      如果 (last_pass)
	posix_modname[0] = '\0';
      如果 (mb.State == MEM_FREE)
	a.word = 0;
      否则 如果 (mb.State == MEM_RESERVE)
	{
	  字符 *p = stpcpy (a.flags, "===");
	  stpcpy (p, (mb.Type & MEM_MAPPED) ? "s" : "p");
	}
      否则
	{
	  静态 DWORD 常量 RO = (PAGE_EXECUTE_READ | PAGE_READONLY);
	  静态 DWORD 常量 RW = (PAGE_EXECUTE_READWRITE | PAGE_READWRITE
				   | PAGE_EXECUTE_WRITECOPY | PAGE_WRITECOPY);
	  静态 DWORD 常量 X = (PAGE_EXECUTE | PAGE_EXECUTE_READ
				  | PAGE_EXECUTE_READWRITE
				  | PAGE_EXECUTE_WRITECOPY);
	  静态 DWORD 常量 WC = (PAGE_EXECUTE_WRITECOPY | PAGE_WRITECOPY);
	  DWORD p = mb.Protect;
	  a = (access) {{
	      (p & (RO | RW))				? 'r' : '-',
	      (p & (RW))				? 'w' : '-',
	      (p & (X))					? 'x' : '-',
	      (mb.Type & MEM_MAPPED) && !(p & (WC))	? 's'
	      : (p & PAGE_GUARD)			? 'g' : 'p',
	      '\0', // zero-fill the remaining bytes
	    }};
	}

      region next = { a,
		      (字符 *) mb.AllocationBase,
		      (字符 *) mb.BaseAddress,
		      (字符 *) mb.BaseAddress+mb.RegionSize,
		      mb.State
      };

      /* Windows permissions are more fine-grained than the unix rwxp,
	 so we reduce clutter by manually coalescing regions sharing
	 the same allocation base and effective permissions. */
      布尔类型 newbase = (next.abase != cur.abase);
      如果 (!last_pass && !newbase && next.a.word == cur.a.word)
	  cur.rend = next.rend; /* merge with previous */
      否则
	{
	  字符 *peb_teb_end = NULL;
peb_teb_rinse_repeat:
	  /* Starting with W10 1511, PEB and TEBs don't get allocated
	     separately.  Rather they are created in a single region.  Examine
	     the region starting at the PEB address page-wise. */
	  如果 (wincap.has_new_pebteb_region ())
	    {
	      如果 (peb_teb_abase && !peb_teb_end && cur.abase == peb_teb_abase)
		{
		  posix_modname[0] = '\0';
		  peb_teb_end = cur.rend;
		  如果 (cur.state == MEM_COMMIT)
		    cur.rend = cur.rbase + wincap.page_size ();
		}
	      如果 (cur.state == MEM_COMMIT)
		{
		  如果 (!peb_teb_abase && cur.rbase == (字符 *) peb)
		    {
		      peb_teb_abase = cur.abase;
		      peb_teb_end = cur.rend;
		      cur.rend = cur.rbase + wincap.page_size ();
		      strcpy (posix_modname, "[peb]");
		    }
		  否则 如果 (peb_teb_end)
		    {
		      字符 *end;
		      posix_modname[0] = '\0';
		      end = threads.fill_if_match (cur.rbase, posix_modname);

		      如果 (end)
			cur.rend = end;
		      否则
			{
			  字符 *base = cur.rbase;
			  做
			    {
			      base += wincap.page_size ();
			    }
			  当 (!threads.fill_if_match (base, posix_modname)
				 && base < peb_teb_end);
			  如果 (posix_modname[0])
			    {
			      posix_modname[0] = '\0';
			      cur.rend = base;
			    }
			  否则
			      cur.rend = peb_teb_end;
			}
		    }
		}
	    }
	  /* output the current region if it's "interesting". */
	  如果 (cur.a.word)
	    {
	      size_t newlen = strlen (posix_modname) + 62;
	      如果 (len + newlen >= maxsize)
		destbuf = (字符 *)
		  crealloc_abort (destbuf,
				  maxsize += roundup2 (newlen, 2048UL));
	      整数 written = __small_sprintf (destbuf + len,
					     "%08lx-%08lx %s %08lx %04x:%04x %U   ",
					     cur.rbase, cur.rend, cur.a.flags,
					     cur.rbase - cur.abase,
					     st.st_dev >> 16,
					     st.st_dev & 0xffff,
					     st.st_ino);
	      当 (written < 62)
		destbuf[len + written++] = ' ';
	      len += written;
	      len += __small_sprintf (destbuf + len, "%s\n", posix_modname);
	    }

	  如果 (peb_teb_end && cur.state == MEM_COMMIT)
	    {
	      cur.rbase = cur.rend;
	      cur.rend += wincap.page_size ();
	      如果 (cur.rbase < peb_teb_end)
		跳转 peb_teb_rinse_repeat;
	    }
	  /* start of a new region (but possibly still the same allocation). */
	  cur = next;
	  /* if a new allocation, figure out what kind it is. */
	  如果 (newbase && !last_pass && cur.state != MEM_FREE)
	    {
	      /* If the return length pointer is missing, NtQueryVirtualMemory
		 returns with STATUS_ACCESS_VIOLATION on Windows 2000. */
	      SIZE_T ret_len = 0;

	      st.st_dev = 0;
	      st.st_ino = 0;
	      如果 ((mb.Type & (MEM_MAPPED | MEM_IMAGE))
		  && NT_SUCCESS (status = NtQueryVirtualMemory (proc, cur.abase,
						       MemorySectionName,
						       msi, 65536, &ret_len)))
		{
		  PWCHAR dosname =
		      drive_maps.fixup_if_match (msi->SectionFileName.Buffer);
		  如果 (mount_table->conv_to_posix_path (dosname,
						       posix_modname, 0))
		    sys_wcstombs (posix_modname, NT_MAX_PATH, dosname);
		  stat (posix_modname, &st);
		}
	      否则 如果 (!threads.fill_if_match (cur.abase, mb.Type,
					       posix_modname)
		       && !heaps.fill_if_match (cur.abase, mb.Type,
						posix_modname))
		{
		  如果 (cur.abase == (字符 *) peb)
		    strcpy (posix_modname, "[peb]");
		  否则 如果 (cur.abase == (字符 *) &SharedUserData)
		    strcpy (posix_modname, "[shared-user-data]");
		  否则 如果 (cur.abase == region_info.cygwin_shared_addr)
		    strcpy (posix_modname, "[cygwin-shared]");
		  否则 如果 (cur.abase == region_info.user_shared_addr)
		    strcpy (posix_modname, "[cygwin-user-shared]");
		  否则 如果 (cur.abase == region_info.myself_shared_addr)
		    strcpy (posix_modname, "[procinfo]");
		  否则 如果 (cur.abase == region_info.console_shared_addr)
		    strcpy (posix_modname, "[cygwin-shared-console]");
		  否则 如果 (cur.abase == (字符 *) cygheap)
		    strcpy (posix_modname, "[cygheap]");
		  否则 如果 (cur.abase == user_heap.base)
		    strcpy (posix_modname, "[heap]");
		  否则
		    posix_modname[0] = 0;
		}
	    }
	}
    }
  CloseHandle (proc);
  返回 len;
}

静态 off_t
格式化进程统计 (空 *data, 字符 *&destbuf)
{
  _pinfo *p = (_pinfo *) data;
  字符 cmd[NAME_MAX + 1];
  DWORD num_threads = 0;
  整数 state = 'R';
  无符号 长整型 fault_count = 0UL,
		vmsize = 0UL, vmrss = 0UL, vmmaxrss = 0UL;
  uint64_t utime = 0ULL, stime = 0ULL, start_time = 0ULL;
/* ctty maj is 31:16, min is 15:0; tty_nr s/b maj 15:8, min 31:20, 7:0;
   maj is 31:16 >> 16 & fff << 8; min is 15:0 >> 8 & ff << 20 | & ff */
  整数 tty_nr = 0;
  如果 (CTTY_IS_VALID (p->ctty))
    tty_nr =   (((p->ctty >>  8) & 0xff)  << 20)
	     | (((p->ctty >> 16) & 0xfff) <<  8)
	     |   (p->ctty        & 0xff);

  如果 (p->process_state & PID_EXITED)
    strcpy (cmd, "<defunct>");
  否则
    {
      PWCHAR last_slash = wcsrchr (p->progname, L'\\');
      sys_wcstombs (cmd, NAME_MAX + 1,
		    last_slash ? last_slash + 1 : p->progname);
      整数 len = strlen (cmd);
      如果 (len > 4)
	{
	  字符 *s = cmd + len - 4;
	  如果 (ascii_strcasematch (s, ".exe"))
	    *s = 0;
	 }
    }
  /* Note: under Windows, a process is always running - it's only threads
     that get suspended.  Therefore the default state is R (runnable). */
  如果 (p->process_state & PID_EXITED)
    state = 'Z';
  否则 如果 (p->process_state & PID_STOPPED)
    state = 'T';
  否则
    state = get_process_state (p->dwProcessId, &num_threads);

  整数 nice = 0, prio = 0;

  NTSTATUS status;
  HANDLE hProcess;
  VM_COUNTERS vmc = { 0 };
  KERNEL_USER_TIMES put = { 0 };
  QUOTA_LIMITS ql = { 0 };
  SYSTEM_TIMEOFDAY_INFORMATION stodi = { 0 };

  hProcess = OpenProcess (PROCESS_QUERY_LIMITED_INFORMATION,
			  FALSE, p->dwProcessId);
  如果 (hProcess == NULL)
    {
      如果 (!(p->process_state & PID_EXITED))
        {
          DWORD error = GetLastError ();
          __seterrno_from_win_error (error);
          debug_printf ("OpenProcess: ret %u; pid: %d", error, p->dwProcessId);
          返回 -1;
        }
      /* Else it's a zombie process; just leave each structure zero'd */
    }
  否则
    {
      status = NtQueryInformationProcess (hProcess, ProcessVmCounters,
					  (PVOID) &vmc, 大小 vmc, NULL);
      如果 (!NT_SUCCESS (status))
	debug_printf ("NtQueryInformationProcess(ProcessVmCounters): status %y",
		      status);
      status = NtQueryInformationProcess (hProcess, ProcessTimes,
					  (PVOID) &put, 大小 put, NULL);
      如果 (!NT_SUCCESS (status))
	debug_printf ("NtQueryInformationProcess(ProcessTimes): status %y",
		      status);
      status = NtQueryInformationProcess (hProcess, ProcessQuotaLimits,
					  (PVOID) &ql, 大小 ql, NULL);
      如果 (!NT_SUCCESS (status))
	debug_printf ("NtQueryInformationProcess(ProcessQuotaLimits): "
		      "status %y", status);

      nice = p->nice;
      DWORD winprio = GetPriorityClass (hProcess);
      如果 (p->sched_policy == SCHED_FIFO || p->sched_policy == SCHED_RR)
	/* Linux proc_pid_stat(5): (18) priority - For processes running a
	   real-time scheduling policy ..., this is the negated scheduling
	   priority, minus one. */
	prio = - winprio_to_schedprio (winprio) - 1; /* -33(high)...-2(low) */
      否则 如果 (p->sched_policy == SCHED_IDLE)
	/* Return the lowest priority unless no longer consistent. */
	prio = NZERO + (winprio == IDLE_PRIORITY_CLASS ? NZERO - 1 :
			winprio_to_nice (winprio));
      否则
	{
	  /* Use originally requested nice value unless no longer consistent. */
	  布尔类型 batch = (p->sched_policy == SCHED_BATCH);
	  如果 (winprio != nice_to_winprio (nice, batch))
	    nice = winprio_to_nice (winprio, batch);
	  prio = NZERO + nice; /* 0(high)...39(low) */
	}
      CloseHandle (hProcess);
    }
  status = NtQuerySystemInformation (SystemTimeOfDayInformation,
				     (PVOID) &stodi, 大小 stodi, NULL);
  如果 (!NT_SUCCESS (status))
    debug_printf ("NtQuerySystemInformation(SystemTimeOfDayInformation): "
		  "status %y", status);
  fault_count = vmc.PageFaultCount;
  utime = put.UserTime.QuadPart * CLOCKS_PER_SEC / NS100PERSEC;
  stime = put.KernelTime.QuadPart * CLOCKS_PER_SEC / NS100PERSEC;
  如果 (put.CreateTime.QuadPart)
    start_time = (put.CreateTime.QuadPart - stodi.BootTime.QuadPart)
		 * CLOCKS_PER_SEC / NS100PERSEC;
  否则
    start_time = (p->start_time - to_time_t (&stodi.BootTime)) * CLOCKS_PER_SEC;
  无符号 page_size = wincap.page_size ();
  vmsize = vmc.PagefileUsage;			/* bytes */
  vmrss = vmc.WorkingSetSize / page_size;	/* pages */
  vmmaxrss = ql.MaximumWorkingSetSize;		/* bytes */

  destbuf = (字符 *) crealloc_abort (destbuf, strlen (cmd) + 320);
  返回 __small_sprintf (destbuf, "%d (%s) %c "
				   "%d %d %d %d "
				   "%d %u %lu %lu %u %u "
				   "%U %U %U %U "
				   "%d %d %u %d "
				   "%U "
				   "%lu %ld %lu\n",
			  p->pid, cmd, state,
			  p->ppid, p->pgid, p->sid, tty_nr,
			  -1, 0, fault_count, fault_count, 0, 0,
			  utime, stime, utime, stime,
			  prio, nice, num_threads, 0,
			  start_time,
			  vmsize, vmrss, vmmaxrss
			  );
}

静态 off_t
格式化进程状态 (空 *data, 字符 *&destbuf)
{
  _pinfo *p = (_pinfo *) data;
  字符 cmd[NAME_MAX + 1];
  DWORD num_threads = 0;
  整数 state = 'R';
  常量 字符 *state_str = "unknown";
  size_t vmsize = 0, vmrss = 0, vmdata = 0, vmlib = 0, vmtext = 0, vmshare = 0;
  sigset_t pnd = 0, blk = 0, ign = 0;
  布尔类型 fetch_siginfo = 假;

  PWCHAR last_slash = wcsrchr (p->progname, L'\\');
  sys_wcstombs (cmd, NAME_MAX + 1, last_slash ? last_slash + 1 : p->progname);
  整数 len = strlen (cmd);
  如果 (len > 4)
    {
      字符 *s = cmd + len - 4;
      如果 (ascii_strcasematch (s, ".exe"))
	*s = 0;
     }
  /* Note: under Windows, a process is always running - it's only threads
     that get suspended.  Therefore the default state is R (runnable). */
  如果 (p->process_state & PID_EXITED)
    state = 'Z';
  否则 如果 (p->process_state & PID_STOPPED)
    state = 'T';
  否则
    state = get_process_state (p->dwProcessId, &num_threads);
  开关 (state)
    {
    情况 'O':
      state_str = "running";
      fetch_siginfo = 真;
      中断;
    情况 'D':
    情况 'S':
      state_str = "sleeping";
      fetch_siginfo = 真;
      中断;
    情况 'R':
      state_str = "runnable";
      fetch_siginfo = 真;
      中断;
    情况 'Z':
      state_str = "zombie";
      中断;
    情况 'T':
      state_str = "stopped";
      中断;
    }
  取内存值 (p->dwProcessId, vmsize, vmrss, vmtext, vmdata,
		  vmlib, vmshare);
  如果 (fetch_siginfo)
    p->siginfo (pnd, blk, ign);
  /* The real uid value for *this* process is stored at cygheap->user.real_uid
     but we can't get at the real uid value for any other process, so
     just fake it as p->uid.  Similar for p->gid. */
  size_t kb_per_page = wincap.allocation_granularity() / 1024;
  destbuf = (字符 *) crealloc_abort (destbuf, strlen (cmd) + 320);
  返回 __small_sprintf (destbuf, "Name:\t%s\n"
				   "State:\t%c (%s)\n"
				   "Tgid:\t%d\n"
				   "Pid:\t%d\n"
				   "PPid:\t%d\n"
				   "Uid:\t%d %d %d %d\n"
				   "Gid:\t%d %d %d %d\n"
				   "VmSize:\t%8lu kB\n"
				   "VmLck:\t%8lu kB\n"
				   "VmRSS:\t%8lu kB\n"
				   "VmData:\t%8lu kB\n"
				   "VmStk:\t%8lu kB\n"
				   "VmExe:\t%8lu kB\n"
				   "VmLib:\t%8lu kB\n"
				   "Threads:\t%u\n"
				   "SigPnd:\t%016lx\n"
				   "SigBlk:\t%016lx\n"
				   "SigIgn:\t%016lx\n",
			  cmd,
			  state, state_str,
			  p->pgid,
			  p->pid,
			  p->ppid,
			  p->uid, p->uid, p->uid, p->uid,
			  p->gid, p->gid, p->gid, p->gid,
			  vmsize * kb_per_page, 0UL, vmrss * kb_per_page,
			  vmdata * kb_per_page, 0UL, vmtext * kb_per_page,
			  vmlib * kb_per_page,
			  num_threads,
			  pnd, blk, ign
			  );
}

静态 off_t
格式化进程内存统计 (空 *data, 字符 *&destbuf)
{
  _pinfo *p = (_pinfo *) data;
  size_t vmsize = 0, vmrss = 0, vmtext = 0, vmdata = 0, vmlib = 0, vmshare = 0;

  如果 (!取内存值 (p->dwProcessId, vmsize, vmrss, vmtext, vmdata,
		       vmlib, vmshare) && !(p->process_state & PID_EXITED))
    返回 -1;  /* Error out unless it's a zombie process */

  destbuf = (字符 *) crealloc_abort (destbuf, 96);
  返回 __small_sprintf (destbuf, "%lu %lu %lu %lu %lu %lu 0\n",
			  vmsize, vmrss, vmshare, vmtext, vmlib, vmdata);
}

外部 "C" {
  FILE *setmntent (常量 字符 *, 常量 字符 *);
  结构体 mntent *getmntent (FILE *);
};

静态 size_t
转义字符串长度 (常量 字符 *str, 常量 字符 *escapees)
{
  size_t i, len = 0;

  循环 (i = strcspn (str, escapees);
       str[i];
       i += strcspn (str + i + 1, escapees) + 1)
    len += 3;
  返回 len + i;
}

静态 size_t
转义字符串 (字符 *destbuf, 常量 字符 *str, 常量 字符 *escapees)
{
  size_t s, i;
  字符 *p = destbuf;

  循环 (s = 0, i = strcspn (str, escapees);
       str[i];
       s = i + 1, i += strcspn (str + s, escapees) + 1)
    {
      p = stpncpy (p, str + s, i - s);
      p += __small_sprintf (p, "\\%03o", (整数)(无符号 字符) str[i]);
    }
  p = stpcpy (p, str + s);
  返回 (p - destbuf);
}

静态 off_t
格式化进程挂载内容 (空 *data, 字符 *&destbuf, 布尔类型 mountinfo)
{
  静态 常量 字符 MOUNTSTUFF_ESCAPEES[] = " \t\n\\#";
  _pinfo *p = (_pinfo *) data;
  user_info *u_shared = NULL;
  HANDLE u_hdl = NULL;
  off_t len = 0;
  结构体 mntent *mnt;

  如果 (p->uid != myself->uid)
    {
      WCHAR sid_string[UNLEN + 1] = L""; /* Large enough for SID */

      cygsid p_sid;

      如果 (!p_sid.getfrompw (internal_getpwuid (p->uid)))
	返回 0;
      p_sid.string (sid_string);
      u_shared = (user_info *) open_shared (sid_string, USER_VERSION, u_hdl,
					    大小 (user_info), SH_JUSTOPEN,
					    &sec_none_nih);
      如果 (!u_shared)
	返回 0;
    }
  否则
    u_shared = user_shared;
  mount_info *mtab = &u_shared->mountinfo;

  /* Store old value of _my_tls.locals.drivemappings here. */
  类 dos_drive_mappings *drivemappings = _my_tls.locals.drivemappings;
  _my_tls.locals.drivemappings = NULL;

  循环 (整数 iteration = 0; (mnt = mtab->getmntent (iteration)); ++iteration)
    {
      /* We have no access to the drives mapped into another user session and
	 _my_tls.locals.available_drives contains the mappings of the current
	 user.  So, when printing the mount table of another user, we check
	 each cygdrive entry if it's a remote drive.  If so, ignore it. */
      如果 (iteration >= mtab->nmounts && u_hdl)
	{
	  WCHAR drive[3] = { (WCHAR) mnt->mnt_fsname[0], L':', L'\0' };
	  disk_type dt = get_disk_type (drive);

	  如果 (dt == DT_SHARE_SMB || dt == DT_SHARE_NFS)
	    继续;
	}
      destbuf = (字符 *) crealloc_abort (destbuf, len
						  + 转义字符串长度 (mnt->mnt_fsname, MOUNTSTUFF_ESCAPEES)
						  + 转义字符串长度 (mnt->mnt_dir, MOUNTSTUFF_ESCAPEES)
						  + 转义字符串长度 (mnt->mnt_type, MOUNTSTUFF_ESCAPEES)
						  + strlen (mnt->mnt_opts)
						  + 30);
      如果 (mountinfo)
	{
	  path_conv pc (mnt->mnt_dir, PC_SYM_NOFOLLOW | PC_POSIX);
	  dev_t dev = pc.exists () ? pc.fs_serial_number () : -1;

	  len += __small_sprintf (destbuf + len,
				  "%d %d %d:%d / ",
				  iteration, iteration,
				  major (dev), minor (dev));
	  len += 转义字符串 (destbuf + len,
				mnt->mnt_dir,
				MOUNTSTUFF_ESCAPEES);
	  len += __small_sprintf (destbuf + len,
				  " %s - ",
				  mnt->mnt_opts);
	  len += 转义字符串 (destbuf + len,
				mnt->mnt_type,
				MOUNTSTUFF_ESCAPEES);
	  destbuf[len++] = ' ';
	  len += 转义字符串 (destbuf + len,
				mnt->mnt_fsname,
				MOUNTSTUFF_ESCAPEES);
	  len += __small_sprintf (destbuf + len,
				  " %s\n",
				  (pc.fs_flags () & FILE_READ_ONLY_VOLUME)
				  ? "ro" : "rw");
	}
      否则
        {
	  len += 转义字符串 (destbuf + len,
				mnt->mnt_fsname,
				MOUNTSTUFF_ESCAPEES);
	  destbuf[len++] = ' ';
	  len += 转义字符串 (destbuf + len,
				mnt->mnt_dir,
				MOUNTSTUFF_ESCAPEES);
	  destbuf[len++] = ' ';
	  len += 转义字符串 (destbuf + len,
				mnt->mnt_type,
				MOUNTSTUFF_ESCAPEES);
	  len += __small_sprintf (destbuf + len, " %s %d %d\n",
				  mnt->mnt_opts, mnt->mnt_freq,
				  mnt->mnt_passno);
	}
    }

  /* Restore old value of _my_tls.locals.drivemappings here. */
  _my_tls.locals.drivemappings = drivemappings;

  如果 (u_hdl) /* Only not-NULL if open_shared has been called. */
    {
      UnmapViewOfFile (u_shared);
      CloseHandle (u_hdl);
    }
  返回 len;
}

静态 off_t
格式化进程挂载 (空 *data, 字符 *&destbuf)
{
  返回 格式化进程挂载内容 (data, destbuf, 假);
}

静态 off_t
格式化进程挂载信息 (空 *data, 字符 *&destbuf)
{
  返回 格式化进程挂载内容 (data, destbuf, 真);
}

整数
get_process_state (DWORD dwProcessId, DWORD *num_threads)
{
  /* This isn't really heavy magic - just go through the processes' threads
     one by one and return a value accordingly.  Errors are silently ignored. */
  常量 ULONGLONG cache_time = 20;
  静态 NO_COPY muto cache_guard;
  NTSTATUS status;
  静态 PSYSTEM_PROCESS_INFORMATION p = NULL;
  静态 ULONGLONG t0 = 0;
  PSYSTEM_PROCESS_INFORMATION sp;
  静态 ULONG n = 0x4000;
  整数 state =' ';

  cache_guard.init ("get_process_state")->acquire ();

  如果 (GetTickCount64 () - t0 < cache_time && p)
    跳转 reuse_query;

  如果 (!p)
    p = (PSYSTEM_PROCESS_INFORMATION) malloc (n);
  如果 (!p)
    跳转 out;
  当 (真)
    {
      status = NtQuerySystemInformation (SystemProcessInformation,
					 (PVOID) p, n, NULL);
      如果 (status != STATUS_INFO_LENGTH_MISMATCH)
	中断;
      n <<= 1;
      PSYSTEM_PROCESS_INFORMATION new_p = (PSYSTEM_PROCESS_INFORMATION) realloc (p, n);
      如果 (!new_p)
	跳转 out;
      p = new_p;
    }
  如果 (!NT_SUCCESS (status))
    {
      debug_printf ("NtQuerySystemInformation: status %y, %u",
		    status, RtlNtStatusToDosError (status));
      跳转 out;
    }
  t0 = GetTickCount64 ();
reuse_query:
  state = 'Z';
  sp = p;
  循环 (;;)
    {
      如果 ((DWORD) (uintptr_t) sp->UniqueProcessId == dwProcessId)
	{
	  SYSTEM_THREADS *st;
	  st = &sp->Threads[0];
	  如果 (num_threads)
	    *num_threads = sp->NumberOfThreads;
	  state = 'S';
	  循环 (无符号 i = 0; i < sp->NumberOfThreads; i++)
	    {
	      /* FIXME: at some point we should consider generating 'O' */
	      如果 (st->State == StateRunning ||
		  st->State == StateReady)
		{
		  state = 'R';
		  跳转 out;
		}
	      st++;
	    }
	  中断;
	}
      如果 (!sp->NextEntryOffset)
	 中断;
      sp = (PSYSTEM_PROCESS_INFORMATION) ((字符 *) sp + sp->NextEntryOffset);
    }
out:
  cache_guard.release ();
  返回 state;
}

静态 布尔类型
取内存值 (DWORD dwProcessId, size_t &vmsize, size_t &vmrss,
		size_t &vmtext, size_t &vmdata, size_t &vmlib, size_t &vmshare)
{
  布尔类型 res = 假;
  NTSTATUS status;
  HANDLE hProcess;
  VM_COUNTERS vmc;
  PMEMORY_WORKING_SET_LIST p;
  SIZE_T n = 0x4000, length;
  常量 size_t page_scale = wincap.allocation_granularity()
			    / wincap.page_size();

  /* This appears to work despite MSDN claiming that QueryWorkingSet requires
     PROCESS_QUERY_INFORMATION *and* PROCESS_VM_READ.  Since we're trying to do
     everything with least perms, we stick to PROCESS_QUERY_INFORMATION only
     unless this changes in Windows for some reason. */
  hProcess = OpenProcess (PROCESS_QUERY_INFORMATION, FALSE, dwProcessId);
  如果 (hProcess == NULL)
    {
      __seterrno ();
      debug_printf ("OpenProcess, %E");
      返回 假;
    }
  p = (PMEMORY_WORKING_SET_LIST) malloc (n);
  如果 (!p)
    跳转 out;
  当 (真)
    {
      status = NtQueryVirtualMemory (hProcess, 0, MemoryWorkingSetList,
				     (PVOID) p, n,
				     (length = (SIZE_T) -1, &length));
      如果 (status != STATUS_INFO_LENGTH_MISMATCH)
	中断;
      n <<= 1;
      PMEMORY_WORKING_SET_LIST new_p = (PMEMORY_WORKING_SET_LIST)
				       realloc (p, n);
      如果 (!new_p)
	跳转 out;
      p = new_p;
    }
  如果 (!NT_SUCCESS (status))
    {
      debug_printf ("NtQueryVirtualMemory: status %y", status);
      如果 (status == STATUS_PROCESS_IS_TERMINATING)
	{
	  vmsize = vmrss = vmtext = vmdata = vmlib = vmshare = 0;
	  res = 真;
	}
      否则
	__seterrno_from_nt_status (status);
      跳转 out;
    }
  循环 (无符号 长整型 i = 0; i < p->NumberOfPages; i++)
    {
      ++vmrss;
      无符号 flags = p->WorkingSetList[i] & 0x0FFF;
      如果 ((flags & (WSLE_PAGE_EXECUTE | WSLE_PAGE_SHAREABLE))
	  == (WSLE_PAGE_EXECUTE | WSLE_PAGE_SHAREABLE))
	++vmlib;
      否则 如果 (flags & WSLE_PAGE_SHAREABLE)
	++vmshare;
      否则 如果 (flags & WSLE_PAGE_EXECUTE)
	++vmtext;
      否则
	++vmdata;
    }
  status = NtQueryInformationProcess (hProcess, ProcessVmCounters, (PVOID) &vmc,
				      大小 vmc, NULL);
  如果 (!NT_SUCCESS (status))
    {
      debug_printf ("NtQueryInformationProcess: status %y", status);
      __seterrno_from_nt_status (status);
      跳转 out;
    }
  vmsize = vmc.PagefileUsage / wincap.page_size ();
  /* Return number of Cygwin pages.  Page size in Cygwin is equivalent
     to Windows allocation_granularity. */
  vmsize = howmany (vmsize, page_scale);
  vmrss = howmany (vmrss, page_scale);
  vmshare = howmany (vmshare, page_scale);
  vmtext = howmany (vmtext, page_scale);
  vmlib = howmany (vmlib, page_scale);
  vmdata = howmany (vmdata, page_scale);
  res = 真;
out:
  free (p);
  CloseHandle (hProcess);
  返回 res;
}
