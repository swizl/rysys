/* posix_ipc.cc: POSIX IPC API for Cygwin.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include "shared_info.h"
#include "thread.h"
#include "path.h"
#include "cygtls.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#include "sigproc.h"
#include "ntdll.h"
#include "tls_pbuf.h"
#include <io.h>
#include <sys/mman.h>
#include <sys/param.h>
#include <stdlib.h>
#include <unistd.h>
#include <mqueue.h>
#include <semaphore.h>

/* The prefix_len is the length of the path prefix including trailing "/"
   (or "/sem." for semaphores) as well as the trailing NUL. */
静态 结构体
{
  常量 字符 *prefix;
  常量 size_t prefix_len;
  常量 字符 *description;
} ipc_names[] = {
  { "/dev/shm", 10, "POSIX shared memory object" },
  { "/dev/mqueue", 13, "POSIX message queue" },
  { "/dev/shm", 14, "POSIX semaphore" }
};

枚举 ipc_type_t
{
  shmem,
  mqueue,
  semaphore
};

静态 布尔类型
check_path (字符 *res_name, ipc_type_t type, 常量 字符 *name, size_t len)
{
  /* Note that we require the existance of the appropriate /dev subdirectories
     for POSIX IPC object support, similar to Linux (which supports the
     directories, but doesn't require to mount them).  We don't create
     these directory here, that's the task of the installer.  But we check
     for existance and give ample warning. */
  path_conv path (ipc_names[type].prefix, PC_SYM_NOFOLLOW);
  如果 (path.error || !path.exists () || !path.isdir ())
    {
      small_printf (
	"Warning: '%s' does not exists or is not a directory.\n\n"
	"%ss require the existance of this directory.\n"
	"Create the directory '%s' and set the permissions to 01777.\n"
	"For instance on the command line: mkdir -m 01777 %s\n",
	ipc_names[type].prefix, ipc_names[type].description,
	ipc_names[type].prefix, ipc_names[type].prefix);
      set_errno (EINVAL);
      返回 假;
    }
  /* Apart from handling backslash like slash, the naming rules are identical
     to Linux, including the names and requirements for subdirectories, if
     the name contains further slashes. */
  /* Name must not be empty and has to start with a slash (or backslash) */
  如果 (!name || !strchr ("/\\", name[0]))
    {
      debug_printf ("Invalid %s name '%s'", ipc_names[type].description, name);
      set_errno (EINVAL);
      返回 假;
    }
  /* Name must not consist of just a single slash (or backslash) */
  如果 (!name[1])
    {
      debug_printf ("Invalid %s name '%s'", ipc_names[type].description, name);
      set_errno (ENOENT);
      返回 假;
    }
  /* Name must not contain slashes after the leading one */
  如果 (strpbrk (name + 1, "/\\"))
    {
      debug_printf ("Invalid %s name '%s'", ipc_names[type].description, name);
      set_errno (EACCES);
      返回 假;
    }
  /* Length must be less than or equal to NAME_MAX, or NAME_MAX - 4 in
     case of semaphores, due to the leading "sem." prefix */
  如果 (len > NAME_MAX - (type == semaphore ? strlen ("sem.") : 0))
    {
      debug_printf ("%s name '%s' too long", ipc_names[type].description, name);
      set_errno (ENAMETOOLONG);
      返回 假;
    }
  __small_sprintf (res_name, "%s/%s%s", ipc_names[type].prefix,
					type == semaphore ? "sem." : "",
					name + 1);
  返回 真;
}

类 ipc_flock
{
  结构体 flock fl;

公开:
  ipc_flock () { memset (&fl, 0, 大小 fl); }

  整数 lock (整数 fd, size_t size)
  {
    fl.l_type = F_WRLCK;
    fl.l_whence = SEEK_SET;
    fl.l_start = 0;
    fl.l_len = size;
    返回 fcntl (fd, F_SETLKW, &fl);
  }
  整数 unlock (整数 fd)
  {
    如果 (!fl.l_len)
      返回 0;
    fl.l_type = F_UNLCK;
    返回 fcntl (fd, F_SETLKW, &fl);
  }
};

/* POSIX shared memory object implementation. */

外部 "C" 整数
shm_open (常量 字符 *name, 整数 oflag, mode_t mode)
{
  size_t len = strlen (name);
  字符 shmname[ipc_names[shmem].prefix_len + len];

  如果 (!check_path (shmname, shmem, name, len))
    返回 -1;

  /* Check for valid flags. */
  如果 (((oflag & O_ACCMODE) != O_RDONLY && (oflag & O_ACCMODE) != O_RDWR)
      || (oflag & ~(O_ACCMODE | O_CREAT | O_EXCL | O_TRUNC)))
    {
      debug_printf ("Invalid oflag 0%o", oflag);
      set_errno (EINVAL);
      返回 -1;
    }

  返回 open (shmname, oflag | O_CLOEXEC, mode & 0777);
}

外部 "C" 整数
shm_unlink (常量 字符 *name)
{
  size_t len = strlen (name);
  字符 shmname[ipc_names[shmem].prefix_len + len];

  如果 (!check_path (shmname, shmem, name, len))
    返回 -1;

  返回 unlink (shmname);
}

/* The POSIX message queue implementation is based on W. Richard STEVENS
   implementation, just tweaked for Cygwin.  The main change is
   the usage of Windows mutexes and events instead of using the pthread
   synchronization objects.  The pathname is massaged so that the
   files are created under /dev/mqueue.  mq_timedsend and mq_timedreceive
   are implemented additionally. */

外部 "C" mqd_t
mq_open (常量 字符 *name, 整数 oflag, ...)
{
  va_list ap;
  mode_t mode = 0;
  fhandler_mqueue *fh = NULL;
  结构体 mq_attr *attr = NULL;

  size_t len = strlen (name);
  字符 mqname[ipc_names[mqueue].prefix_len + len];

  如果 (!check_path (mqname, mqueue, name, len))
    返回 (mqd_t) -1;

  __try
    {
      如果 (oflag & O_CREAT)
	{
	  va_start (ap, oflag);		/* init ap to final named argument */
	  mode = va_arg (ap, mode_t) & ~S_IXUSR;
	  attr = va_arg (ap, 结构体 mq_attr *);
	  va_end (ap);
	}

      /* Create file descriptor for mqueue */
      cygheap_fdnew fd;

      如果 (fd < 0)
	__leave;
      fh = (fhandler_mqueue *) build_fh_name (mqname,
					      PC_OPEN | PC_POSIX
					      | PC_SYM_NOFOLLOW | PC_NULLEMPTY,
					      NULL);
      如果 (!fh)
	__leave;

      如果 (fh->mq_open (oflag, mode, attr))
	{
	  fd = fh;
	  返回 (mqd_t) fd;
	}
    }
  __except (EFAULT) {}
  __endtry
  如果 (fh)
    删除 fh;
  返回 (mqd_t) -1;
}

外部 "C" 整数
mq_getattr (mqd_t mqd, 结构体 mq_attr *mqstat)
{
  整数 ret = -1;

  cygheap_fdget fd ((整数) mqd);
  如果 (fd >= 0)
    {
      fhandler_mqueue *fh = fd->is_mqueue ();
      如果 (!fh)
        set_errno (EBADF);
      否则
        ret = fh->mq_getattr (mqstat);
    }
  返回 ret;
}

外部 "C" 整数
mq_setattr (mqd_t mqd, 常量 结构体 mq_attr *mqstat, 结构体 mq_attr *omqstat)
{
  整数 ret = -1;

  cygheap_fdget fd ((整数) mqd);
  如果 (fd >= 0)
    {
      fhandler_mqueue *fh = fd->is_mqueue ();
      如果 (!fh)
        set_errno (EBADF);
      否则
        ret = fh->mq_setattr (mqstat, omqstat);
    }
  返回 ret;
}

外部 "C" 整数
mq_notify (mqd_t mqd, 常量 结构体 sigevent *notification)
{
  整数 ret = -1;

  cygheap_fdget fd ((整数) mqd);
  如果 (fd >= 0)
    {
      fhandler_mqueue *fh = fd->is_mqueue ();
      如果 (!fh)
        set_errno (EBADF);
      否则
        ret = fh->mq_notify (notification);
    }
  返回 ret;
}

外部 "C" 整数
mq_timedsend (mqd_t mqd, 常量 字符 *ptr, size_t len, 无符号 整数 prio,
	      常量 结构体 timespec *abstime)
{
  整数 ret = -1;

  cygheap_fdget fd ((整数) mqd);
  如果 (fd >= 0)
    {
      fhandler_mqueue *fh = fd->is_mqueue ();
      如果 (!fh)
        set_errno (EBADF);
      否则
        ret = fh->mq_timedsend (ptr, len, prio, abstime);
    }
  返回 ret;
}

外部 "C" 整数
mq_send (mqd_t mqd, 常量 字符 *ptr, size_t len, 无符号 整数 prio)
{
  返回 mq_timedsend (mqd, ptr, len, prio, NULL);
}

外部 "C" ssize_t
mq_timedreceive (mqd_t mqd, 字符 *ptr, size_t maxlen, 无符号 整数 *priop,
	     常量 结构体 timespec *abstime)
{
  整数 ret = -1;

  cygheap_fdget fd ((整数) mqd);
  如果 (fd >= 0)
    {
      fhandler_mqueue *fh = fd->is_mqueue ();
      如果 (!fh)
        set_errno (EBADF);
      否则
        ret = fh->mq_timedrecv (ptr, maxlen, priop, abstime);
    }
  返回 ret;
}

外部 "C" ssize_t
mq_receive (mqd_t mqd, 字符 *ptr, size_t maxlen, 无符号 整数 *priop)
{
  返回 mq_timedreceive (mqd, ptr, maxlen, priop, NULL);
}

外部 "C" 整数
mq_close (mqd_t mqd)
{
  __try
    {
      cygheap_fdget fd ((整数) mqd, 真);
      如果 (fd < 0 || !fd->is_mqueue ())
        {
          set_errno (EBADF);
          __leave;
        }

      如果 (mq_notify (mqd, NULL))        /* unregister calling process */
        __leave;

      fd->close ();
      fd.release ();
      返回 0;
    }
  __except (EBADF) {}
  __endtry
  返回 -1;
}

外部 "C" 整数
mq_unlink (常量 字符 *name)
{
  size_t len = strlen (name);
  字符 mqname[ipc_names[mqueue].prefix_len + len];

  如果 (!check_path (mqname, mqueue, name, len))
    返回 -1;
  如果 (unlink (mqname) == -1)
    返回 -1;
  返回 0;
}

/* POSIX named semaphore implementation.  Loosely based on Richard W. STEPHENS
   implementation as far as sem_open is concerned, but under the hood using
   the already existing semaphore class in thread.cc.  Using a file backed
   solution allows to implement kernel persistent named semaphores.  */

#define	 MAX_TRIES	10	/* for waiting for initialization */

结构体 sem_finfo
{
  无符号 整数       value;
  无符号 长整型 长整型 hash;
  LUID               luid;
};

外部 "C" sem_t *
sem_open (常量 字符 *name, 整数 oflag, ...)
{
  整数 i, fd = -1, created = 0;
  va_list ap;
  mode_t mode = 0;
  无符号 整数 value = 0;
  结构体 stat statbuff;
  sem_t *sem = SEM_FAILED;
  sem_finfo sf;
  布尔类型 wasopen = 假;
  ipc_flock file;

  size_t len = strlen (name);
  字符 semname[ipc_names[semaphore].prefix_len + len];

  如果 (!check_path (semname, semaphore, name, len))
    返回 SEM_FAILED;

  __try
    {
      oflag &= (O_CREAT | O_EXCL);

    again:
      如果 (oflag & O_CREAT)
	{
	  va_start (ap, oflag);		/* init ap to final named argument */
	  mode = va_arg (ap, mode_t) & ~S_IXUSR;
	  value = va_arg (ap, 无符号 整数);
	  va_end (ap);

	  /* Open and specify O_EXCL and user-execute */
	  fd = open (semname, oflag | O_EXCL | O_RDWR | O_CLOEXEC,
		     mode | S_IXUSR);
	  如果 (fd < 0)
	    {
	      如果 (errno == EEXIST && (oflag & O_EXCL) == 0)
		跳转 exists;		/* already exists, OK */
	      返回 SEM_FAILED;
	    }
	  created = 1;
	  /* First one to create the file initializes it. */
	  NtAllocateLocallyUniqueId (&sf.luid);
	  sf.value = value;
	  sf.hash = hash_path_name (0, semname);
	  如果 (write (fd, &sf, 大小 sf) != 大小 sf)
	    __leave;
	  sem = semaphore::open (sf.hash, sf.luid, fd, oflag, mode, value,
				 wasopen);
	  如果 (sem == SEM_FAILED)
	    __leave;
	  /* Initialization complete, turn off user-execute bit */
	  如果 (fchmod (fd, mode) == -1)
	    __leave;
	  /* Don't close (fd); */
	  返回 sem;
	}

    exists:
      /* Open the file and fetch the semaphore name. */
      如果 ((fd = open (semname, O_RDWR | O_CLOEXEC)) < 0)
	{
	  如果 (errno == ENOENT && (oflag & O_CREAT))
	    跳转 again;
	  __leave;
	}
      /* Make certain initialization is complete */
      循环 (i = 0; i < MAX_TRIES; i++)
	{
	  如果 (stat (semname, &statbuff) == -1)
	    {
	      如果 (errno == ENOENT && (oflag & O_CREAT))
		{
		  close (fd);
		  fd = -1;
		  跳转 again;
		}
	      __leave;
	    }
	  如果 ((statbuff.st_mode & S_IXUSR) == 0)
	    中断;
	  sleep (1);
	}
      如果 (i == MAX_TRIES)
	{
	  set_errno (ETIMEDOUT);
	  __leave;
	}
      如果 (file.lock (fd, 大小 sf))
	__leave;
      如果 (read (fd, &sf, 大小 sf) != 大小 sf)
	__leave;
      sem = semaphore::open (sf.hash, sf.luid, fd, oflag, mode, sf.value,
			     wasopen);
      file.unlock (fd);
      如果 (sem == SEM_FAILED)
	__leave;
      /* If wasopen is set, the semaphore was already opened and we already have
	 an open file descriptor pointing to the file.  This means, we have to
	 close the file descriptor created in this call.  It won't be stored
	 anywhere anyway. */
      如果 (wasopen)
	close (fd);
      返回 sem;
    }
  __except (EFAULT) {}
  __endtry
  /* Don't let following function calls change errno */
  save_errno save;

  如果 (fd >= 0)
    file.unlock (fd);
  如果 (created)
    unlink (semname);
  如果 (sem != SEM_FAILED)
    semaphore::close (sem);
  如果 (fd >= 0)
    close (fd);
  返回 SEM_FAILED;
}

外部 "C" off_t lseek (整数, off_t, 整数);

整数
_sem_close (sem_t *sem, 布尔类型 do_close)
{
  sem_finfo sf;
  整数 fd, ret = -1;
  ipc_flock file;

  如果 (semaphore::getinternal (sem, &fd, &sf.hash, &sf.luid, &sf.value) == -1)
    返回 -1;
  如果 (!file.lock (fd, 大小 sf)
      && lseek (fd, 0LL, SEEK_SET) != (off_t) -1
      && write (fd, &sf, 大小 sf) == 大小 sf)
    ret = do_close ? semaphore::close (sem) : 0;

  /* Don't let following function calls change errno */
  save_errno save;
  file.unlock (fd);
  close (fd);

  返回 ret;
}

外部 "C" 整数
sem_close (sem_t *sem)
{
  返回 _sem_close (sem, 真);
}

外部 "C" 整数
sem_unlink (常量 字符 *name)
{
  size_t len = strlen (name);
  字符 semname[ipc_names[semaphore].prefix_len + len];

  如果 (!check_path (semname, semaphore, name, len))
    返回 -1;
  如果 (unlink (semname) == -1)
    返回 -1;
  返回 0;
}

外部 "C" 整数
sem_init (sem_t * sem, 整数 pshared, 无符号 整数 value)
{
  返回 semaphore::init (sem, pshared, value);
}

外部 "C" 整数
sem_destroy (sem_t * sem)
{
  返回 semaphore::destroy (sem);
}

外部 "C" 整数
sem_wait (sem_t * sem)
{
  返回 semaphore::wait (sem);
}

外部 "C" 整数
sem_trywait (sem_t * sem)
{
  返回 semaphore::trywait (sem);
}

外部 "C" 整数
sem_clockwait (sem_t * sem, clockid_t clock_id, 常量 结构体 timespec *abstime)
{
  返回 semaphore::clockwait (sem, clock_id, abstime);
}

外部 "C" 整数
sem_timedwait (sem_t * sem, 常量 结构体 timespec *abstime)
{
  返回 semaphore::clockwait (sem, CLOCK_REALTIME, abstime);
}

外部 "C" 整数
sem_post (sem_t *sem)
{
  返回 semaphore::post (sem);
}

外部 "C" 整数
sem_getvalue (sem_t * sem, 整数 *sval)
{
  返回 semaphore::getvalue (sem, sval);
}
