/* fhandler_procsysvipc.cc: fhandler for /proc/sysvipc virtual filesystem

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include <stdlib.h>
#include <stdio.h>
#include <sys/cygwin.h>
#include "cygerrno.h"
#include "cygserver.h"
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
#include "tls_pbuf.h"
#include <sys/param.h>
#include <ctype.h>

#define _LIBC
#include <dirent.h>

#define _KERNEL
#include <sys/ipc.h>
#include <sys/msg.h>
#include <sys/sem.h>
#include <sys/shm.h>

静态 off_t 格式化procsysvipc消息 (空 *, 字符 *&);
静态 off_t 格式化procsysvipc信号量 (空 *, 字符 *&);
静态 off_t 格式化procsysvipc共享内存 (空 *, 字符 *&);

静态 常量 virt_tab_t procsysvipc_tab[] =
{
  { _VN ("."),		FH_PROCSYSVIPC,   virt_directory, NULL },
  { _VN (".."),		FH_PROCSYSVIPC,   virt_directory, NULL },
  { _VN ("msg"),	FH_PROCSYSVIPC,   virt_file,   格式化procsysvipc消息 },
  { _VN ("sem"),	FH_PROCSYSVIPC,   virt_file,   格式化procsysvipc信号量 },
  { _VN ("shm"),	FH_PROCSYSVIPC,   virt_file,   格式化procsysvipc共享内存 },
  { NULL, 0,		FH_NADA,		  virt_none,   NULL }
};

静态 常量 整数 PROCSYSVIPC_LINK_COUNT =
  (大小 (procsysvipc_tab) / 大小 (virt_tab_t)) - 1;

virtual_ftype_t
fhandler_procsysvipc::exists ()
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

  virt_tab_t *entry = virt_tab_search (path + 1, 真, procsysvipc_tab,
				       PROCSYSVIPC_LINK_COUNT);

  cygserver_init ();

  如果 (entry)
    {
      如果 (entry->type == virt_file)
	{
	  如果 (cygserver_running != CYGSERVER_OK)
	    返回 virt_none;
	}
	  fileid () = entry - procsysvipc_tab;
	  返回 entry->type;
	}
  fileid () = -1;
  返回 virt_none;
}

fhandler_procsysvipc::fhandler_procsysvipc ():
  fhandler_proc ()
{
}

整数
fhandler_procsysvipc::fstat (结构体 stat *buf)
{
  fhandler_base::fstat (buf);
  buf->st_mode &= ~_IFMT & NO_W;
  整数 file_type = exists ();
  开关 (file_type)
    {
    情况 virt_none:
      set_errno (ENOENT);
      返回 -1;
    情况 virt_directory:
    情况 virt_rootdir:
      buf->st_mode |= S_IFDIR | S_IXUSR | S_IXGRP | S_IXOTH;
      buf->st_nlink = 2;
      返回 0;
    情况 virt_file:
    默认:
      buf->st_mode |= S_IFREG | S_IRUSR | S_IRGRP | S_IROTH;
      返回 0;
    }
}

整数
fhandler_procsysvipc::readdir (DIR *dir, dirent *de)
{
  整数 res = ENMFILE;
  如果 (dir->__d_position >= PROCSYSVIPC_LINK_COUNT)
    跳转 out;
  {
    cygserver_init ();
    如果 (cygserver_running != CYGSERVER_OK)
      跳转 out;
  }
  strcpy (de->d_name, procsysvipc_tab[dir->__d_position].name);
  de->d_type = virt_ftype_to_dtype (procsysvipc_tab[dir->__d_position].type);
  dir->__d_position++;
  dir->__flags |= dirent_saw_dot | dirent_saw_dot_dot;
  res = 0;
out:
  syscall_printf ("%d = readdir(%p, %p) (%s)", res, dir, de, de->d_name);
  返回 res;
}

整数
fhandler_procsysvipc::open (整数 flags, mode_t mode)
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
  entry = virt_tab_search (path + 1, 真, procsysvipc_tab, PROCSYSVIPC_LINK_COUNT);
  如果 (!entry)
    {
      set_errno ((flags & O_CREAT) ? EROFS : ENOENT);
      res = 0;
      跳转 out;
    }
  如果 (flags & O_WRONLY)
    {
      set_errno (EROFS);
      res = 0;
      跳转 out;
    }

  fileid () = entry - procsysvipc_tab;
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
  syscall_printf ("%d = fhandler_proc::open(%p, 0%o)", res, flags, mode);
  返回 res;
}

布尔类型
fhandler_procsysvipc::fill_filebuf ()
{
  如果 (procsysvipc_tab[fileid ()].format_func)
    {
      filesize = procsysvipc_tab[fileid ()].format_func (NULL, filebuf);
      返回 真;
    }
  返回 假;
}

#define MSG_HEADLINE "       key      msqid perms      cbytes       qnum lspid lrpid   uid   gid  cuid  cgid      stime      rtime      ctime\n"

静态 off_t
格式化procsysvipc消息 (空 *, 字符 *&destbuf)
{
  字符 *buf;
  结构体 msginfo msginfo;
  结构体 msqid_ds *xmsqids;

  msgctl (0, IPC_INFO, (结构体 msqid_ds *) &msginfo);
  /* Don't use tmp_pathbuf.  The required buffer sizes can be up to 128K! */
  xmsqids = (结构体 msqid_ds *) malloc (大小 (结构体 msqid_ds)
					* msginfo.msgmni);
  如果 (!xmsqids)
    返回 0;
  /* buf size = sizeof headline + 128 bytes per msg queue entry. */
  buf = (字符 *) malloc (大小 (MSG_HEADLINE) + msginfo.msgmni * 128);
  如果 (!buf)
    {
      free (xmsqids);
      返回 0;
    }

  字符 *bufptr = stpcpy (buf, MSG_HEADLINE);
  msgctl (msginfo.msgmni, IPC_INFO, (结构体 msqid_ds *) xmsqids);
  循环 (整数 i = 0; i < msginfo.msgmni; i++)
    {
      如果 (xmsqids[i].msg_qbytes != 0)
	{
	   bufptr += sprintf (bufptr,
		     "%10llu %10u %5o %11u %10u %5d %5d %5u %5u %5u %5u "
		     "%10ld %10ld %10ld\n",
		     xmsqids[i].msg_perm.key,
		     IXSEQ_TO_IPCID(i, xmsqids[i].msg_perm),
		     xmsqids[i].msg_perm.mode,
		     xmsqids[i].msg_cbytes,
		     xmsqids[i].msg_qnum,
		     xmsqids[i].msg_lspid,
		     xmsqids[i].msg_lrpid,
		     (无符号) xmsqids[i].msg_perm.uid,
		     (无符号) xmsqids[i].msg_perm.gid,
		     (无符号) xmsqids[i].msg_perm.cuid,
		     (无符号) xmsqids[i].msg_perm.cgid,
		     xmsqids[i].msg_stime,
		     xmsqids[i].msg_rtime,
		     xmsqids[i].msg_ctime);
	}
      }

  off_t size = bufptr - buf;
  destbuf = (字符 *) crealloc_abort (destbuf, size);
  memcpy (destbuf, buf, size);
  free (buf);
  free (xmsqids);
  返回 size;
}

#undef MSG_HEADLINE

#define SEM_HEADLINE "       key      semid perms      nsems   uid   gid  cuid  cgid      otime      ctime\n"

静态 off_t
格式化procsysvipc信号量 (空 *, 字符 *&destbuf)
{
  字符 *buf;
  联合体 semun semun;
  结构体 seminfo seminfo;
  结构体 semid_ds *xsemids;

  semun.buf = (结构体 semid_ds *) &seminfo;
  semctl (0, 0, IPC_INFO, semun);
  /* Don't use tmp_pathbuf.  The required buffer sizes can be up to 96K! */
  xsemids = (结构体 semid_ds *) malloc (大小 (结构体 semid_ds)
					* seminfo.semmni);
  如果 (!xsemids)
    返回 0;
  /* buf size = sizeof headline + 96 bytes per semaphore entry. */
  buf = (字符 *) malloc (大小 (SEM_HEADLINE) + seminfo.semmni * 96);
  如果 (!buf)
    {
      free (xsemids);
      返回 0;
    }

  字符 *bufptr = stpcpy (buf, SEM_HEADLINE);
  semun.buf = xsemids;
  semctl (seminfo.semmni, 0, IPC_INFO, semun);
  循环 (整数 i = 0; i < seminfo.semmni; i++)
    {
      如果 ((xsemids[i].sem_perm.mode & SEM_ALLOC) != 0)
	{
	  bufptr += sprintf (bufptr,
		    "%10llu %10u %5o %10d %5u %5u %5u %5u %10ld %10ld\n",
		    xsemids[i].sem_perm.key,
		    IXSEQ_TO_IPCID(i, xsemids[i].sem_perm),
		    xsemids[i].sem_perm.mode,
		    xsemids[i].sem_nsems,
		    (无符号) xsemids[i].sem_perm.uid,
		    (无符号) xsemids[i].sem_perm.gid,
		    (无符号) xsemids[i].sem_perm.cuid,
		    (无符号) xsemids[i].sem_perm.cgid,
		    xsemids[i].sem_otime,
		    xsemids[i].sem_ctime);
	}
    }

  off_t size = bufptr - buf;
  destbuf = (字符 *) crealloc_abort (destbuf, size);
  memcpy (destbuf, buf, size);
  free (buf);
  free (xsemids);
  返回 size;
}

#undef SEM_HEADLINE

#define SHM_HEADLINE "       key      shmid perms       size  cpid  lpid nattch   uid   gid  cuid  cgid      atime      dtime      ctime\n"

静态 off_t
格式化procsysvipc共享内存 (空 *, 字符 *&destbuf)
{
  字符 *buf;
  结构体 shminfo shminfo;
  结构体 shmid_ds *xshmids;

  shmctl (0, IPC_INFO, (结构体 shmid_ds *) &shminfo);
  /* Don't use tmp_pathbuf.  The required buffer sizes can be up to 120K! */
  xshmids = (结构体 shmid_ds *) malloc (大小 (结构体 shmid_ds)
					* shminfo.shmmni);
  如果 (!xshmids)
    返回 0;
  /* buf size = sizeof headline + 120 bytes per shmem entry. */
  buf = (字符 *) malloc (大小 (SHM_HEADLINE) + shminfo.shmmni * 120);
  如果 (!buf)
    {
      free (xshmids);
      返回 0;
    }

  字符 *bufptr = stpcpy (buf, SHM_HEADLINE);
  shmctl (shminfo.shmmni, IPC_INFO, (结构体 shmid_ds *) xshmids);
  循环 (整数 i = 0; i < shminfo.shmmni; i++)
    {
      如果 (xshmids[i].shm_perm.mode & 0x0800)
	{
	  bufptr += sprintf (bufptr,
		    "%10llu %10u %5o %10u %5d %5d %6u %5u %5u %5u %5u "
		    "%10ld %10ld %10ld\n",
		    xshmids[i].shm_perm.key,
		    IXSEQ_TO_IPCID(i, xshmids[i].shm_perm),
		    xshmids[i].shm_perm.mode,
		    xshmids[i].shm_segsz,
		    xshmids[i].shm_cpid,
		    xshmids[i].shm_lpid,
		    xshmids[i].shm_nattch,
		    (无符号) xshmids[i].shm_perm.uid,
		    (无符号) xshmids[i].shm_perm.gid,
		    (无符号) xshmids[i].shm_perm.cuid,
		    (无符号) xshmids[i].shm_perm.cgid,
		    xshmids[i].shm_atime,
		    xshmids[i].shm_dtime,
		    xshmids[i].shm_ctime);
		    }
	  }

  off_t size = bufptr - buf;
  destbuf = (字符 *) crealloc_abort (destbuf, size);
  memcpy (destbuf, buf, size);
  free (buf);
  free (xshmids);
  返回 size;
}

#undef SHM_HEADLINE
