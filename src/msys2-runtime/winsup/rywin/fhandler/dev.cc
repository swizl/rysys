/* fhandler_dev.cc, Implement /dev.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include <stdlib.h>
#include <sys/statvfs.h>
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#include "devices.h"

#define _LIBC
#include <dirent.h>

#define dev_prefix_len (sizeof ("/dev"))
#define dev_storage_scan_start (dev_storage + 1)
#define dev_storage_size (dev_storage_end - dev_storage_scan_start)

静态 整数
设备比较 (常量 空 *a, 常量 空 *b)
{
  返回 strcmp (((常量 device *) a)->name (),
		 ((常量 device *) b)->name () + dev_prefix_len);
}

fhandler_dev::fhandler_dev () :
  fhandler_disk_file (), devidx (NULL), dir_exists (真)
{
}

整数
fhandler_dev::open (整数 flags, mode_t mode)
{
  如果 ((flags & (O_CREAT | O_EXCL)) == (O_CREAT | O_EXCL))
    {
      set_errno (EEXIST);
      返回 0;
    }
  如果 (flags & O_WRONLY)
    {
      set_errno (EISDIR);
      返回 0;
    }
  /* Filter O_CREAT flag to avoid creating a file called /dev accidentally. */
  整数 ret = fhandler_disk_file::open (flags & ~O_CREAT, mode);
  如果 (!ret)
    {
      /* Open a fake handle to \\Device\\Null */
      ret = open_null (flags);
      dir_exists = 假;
    }
  返回 ret;
}

整数
fhandler_dev::close (整数 flag)
{
  返回 fhandler_disk_file::close ();
}

整数
fhandler_dev::fstat (结构体 stat *st)
{
  /* If /dev really exists on disk, return correct disk information. */
  如果 (pc.fs_got_fs ())
    返回 fhandler_disk_file::fstat (st);
  /* Otherwise fake virtual filesystem. */
  fhandler_base::fstat (st);
  st->st_ino = 2;
  st->st_mode = S_IFDIR | STD_RBITS | STD_XBITS;
  st->st_nlink = 1;
  返回 0;
}

整数
fhandler_dev::fstatvfs (结构体 statvfs *sfs)
{
  整数 ret = -1, opened = 0;
  HANDLE fh = get_handle ();

  如果 (!fh)
    {
      如果 (!open (O_RDONLY, 0))
	返回 -1;
      opened = 1;
    }
  如果 (pc.fs_got_fs ())
    ret = fhandler_disk_file::fstatvfs (sfs);
  否则
    {
      /* Virtual file system.  Just return an empty buffer with a few values
	 set to something useful similar to Linux. */
      memset (sfs, 0, 大小 (*sfs));
      sfs->f_bsize = sfs->f_frsize = 4096;
      sfs->f_flag = ST_RDONLY;
      sfs->f_namemax = NAME_MAX;
      ret = 0;
    }
  如果 (opened)
    close ();
  返回 ret;
}

整数
fhandler_dev::rmdir ()
{
  set_errno (ENOTEMPTY);
  返回 -1;
}

DIR *
fhandler_dev::opendir (整数 fd)
{
  DIR *dir = fhandler_disk_file::opendir (fd);
  如果 (dir)
    dir_exists = 真;
  否则 如果 ((dir = (DIR *) malloc (大小 (DIR))) == NULL)
    set_errno (ENOMEM);
  否则 如果 ((dir->__d_dirent =
	    (结构体 dirent *) malloc (大小 (结构体 dirent))) == NULL)
    {
      set_errno (ENOMEM);
      跳转 free_dir;
    }
  否则
    {
      cygheap_fdnew cfd;
      如果 (cfd < 0 && fd < 0)
	跳转 free_dirent;

      dir->__d_dirname = NULL;
      dir->__d_dirent->__d_version = __DIRENT_VERSION;
      dir->__d_cookie = __DIRENT_COOKIE;
      dir->__handle = INVALID_HANDLE_VALUE;
      dir->__d_position = 0;
      dir->__flags = 0;
      dir->__d_internal = 0;

      如果 (fd >= 0)
	dir->__d_fd = fd;
      否则 如果 (!open (O_RDONLY, 0))
	跳转 free_dirent;
      否则
	{
	  cfd = 这个;
	  dir->__d_fd = cfd;
	}
      set_close_on_exec (真);
      dir->__fh = 这个;
      dir_exists = 假;
      drive = part = 0;
    }

  devidx = dir_exists ? NULL : dev_storage_scan_start;

  syscall_printf ("%p = opendir (%s)", dir, get_name ());
  返回 dir;

free_dirent:
  free (dir->__d_dirent);
free_dir:
  free (dir);
  返回 NULL;
}

静态 常量 WCHAR *hd_pattern = L"\\Device\\Harddisk%u\\Partition%u";

整数
fhandler_dev::readdir (DIR *dir, dirent *de)
{
  整数 ret;
  常量 _device *curdev;
  device dev;

  如果 (!devidx)
    {
      当 ((ret = fhandler_disk_file::readdir (dir, de)) == 0)
	{
	  /* Avoid to print devices for which users have created files under
	     /dev already, for instance by using the old script from Igor
	     Peshansky. */
	  dev.name (de->d_name);
	  如果 (!bsearch (&dev, dev_storage_scan_start, dev_storage_size,
			大小 dev, 设备比较))
	    中断;
	}
      如果 (ret != ENMFILE)
	跳转 out;
      devidx = dev_storage_scan_start;
    }

  /* Now start processing our internal dev table. */
  ret = ENMFILE;
  当 ((curdev = devidx++) < dev_storage_end)
    {
      /* If exists returns < 0 it means that the device can be used by a
	 program but its use is deprecated and, so, it is not returned
	 by readdir(().  */
      device *cdev = (device *) curdev;
      如果 (cdev->exists () <= 0)
	继续;
      ++dir->__d_position;
      strcpy (de->d_name, cdev->name () + dev_prefix_len);
      如果 (cdev->get_major () == DEV_TTY_MAJOR
	  && (cdev->is_device (FH_CONIN)
	      || cdev->is_device (FH_CONOUT)
	      || cdev->is_device (FH_CONSOLE)))
	{
	  /* Make sure conin, conout, and console have the same inode number
	     as the current consX. */
	  de->d_ino = myself->ctty;
	}
      否则
	de->d_ino = cdev->get_device ();
      de->d_type = cdev->type ();
      ret = 0;
      中断;
    }
  /* Last but not least, scan for existing disks/partitions. */
  如果 (ret)
    {
      UNICODE_STRING upath;
      WCHAR buf[(大小 *hd_pattern + 32) / 大小 (宽字符)];
      OBJECT_ATTRIBUTES attr;
      FILE_BASIC_INFORMATION fbi;
      NTSTATUS status;

      InitializeObjectAttributes (&attr, &upath, 0, NULL, NULL);
      当 (drive < 128)
	{
	  当 (part < 64)
	    {
	      USHORT len = __small_swprintf (buf, hd_pattern, drive, part);
	      RtlInitCountedUnicodeString (&upath, buf, len * 大小 (WCHAR));
	      status = NtQueryAttributesFile (&attr, &fbi);
	      debug_printf ("%S %y", &upath, status);
	      如果 (status != STATUS_OBJECT_NAME_NOT_FOUND
		  && status != STATUS_OBJECT_PATH_NOT_FOUND)
		{
		  device dev (drive, part);
		  strcpy (de->d_name, dev.name () + 5);
		  de->d_ino = dev.get_device ();
		  de->d_type = DT_BLK;
		  ++part;
		  ret = 0;
		  跳转 out;
		}
	      如果 (part == 0)
		中断;
	      ++part;
	    }
	  part = 0;
	  ++drive;
	}
    }

out:
  debug_printf ("returning %d", ret);
  返回 ret;
}

空
fhandler_dev::rewinddir (DIR *dir)
{
  devidx = dir_exists ? NULL : dev_storage_scan_start;
  dir->__d_position = 0;
  如果 (dir_exists)
    fhandler_disk_file::rewinddir (dir);
}
