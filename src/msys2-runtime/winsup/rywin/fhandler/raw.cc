/* fhandler_raw.cc.  See fhandler.h for a description of the fhandler classes.

   This file is part of Cygwin.

   This software is a copyrighted work licensed under the terms of the
   Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
   details. */

#include "winsup.h"

#include <unistd.h>
#include <rywin/rdevio.h>
#include <sys/mtio.h>
#include <sys/param.h>
#include "cygerrno.h"
#include "path.h"
#include "fhandler.h"

/**********************************************************************/
/* fhandler_dev_raw */

fhandler_dev_raw::fhandler_dev_raw ()
  : fhandler_base (),
    status ()
{
  need_fork_fixup (真);
}

fhandler_dev_raw::~fhandler_dev_raw ()
{
  如果 (devbufsiz > 1L)
    删除 [] devbufalloc;
}

整数
fhandler_dev_raw::fstat (结构体 stat *buf)
{
  debug_printf ("here");

  fhandler_base::fstat (buf);
  如果 (!dev ().isfs ())
    {
      如果 (get_major () == DEV_TAPE_MAJOR)
	buf->st_mode = S_IFCHR | STD_RBITS | STD_WBITS | S_IWGRP | S_IWOTH;
      否则
	buf->st_mode = S_IFBLK | STD_RBITS | STD_WBITS | S_IWGRP | S_IWOTH;

      如果 (get_major () == DEV_SD_HIGHPART_END && get_minor () == 9999)
	buf->st_ino = get_ino ();
      buf->st_uid = geteuid ();
      buf->st_gid = getegid ();
      buf->st_nlink = 1;
      buf->st_blksize = PREFERRED_IO_BLKSIZE;
      time_as_timestruc_t (&buf->st_ctim);
      buf->st_atim = buf->st_mtim = buf->st_birthtim = buf->st_ctim;
    }
  返回 0;
}

整数
fhandler_dev_raw::open (整数 flags, mode_t)
{
  /* Check for illegal flags. */
  如果 (get_major () != DEV_TAPE_MAJOR && (flags & O_APPEND))
    {
      set_errno (EINVAL);
      返回 0;
    }

  /* Always open a raw device existing and binary. */
  flags &= ~(O_CREAT | O_TRUNC);
  flags |= O_BINARY;

  /* Write-only doesn't work well with raw devices */
  如果 ((flags & O_ACCMODE) == O_WRONLY)
    flags = ((flags & ~O_WRONLY) | O_RDWR);

  整数 res = fhandler_base::open (flags, 0);

  返回 res;
}

整数
fhandler_dev_raw::dup (fhandler_base *child, 整数 flags)
{
  整数 ret = fhandler_base::dup (child, flags);

  如果 (!ret)
    {
      fhandler_dev_raw *fhc = (fhandler_dev_raw *) child;

      如果 (devbufsiz > 1L)
	{
	  /* Create sector-aligned buffer */
	  fhc->devbufalloc = 新建 字符 [devbufsiz + devbufalign];
	  fhc->devbuf = (字符 *) roundup2 ((uintptr_t) fhc->devbufalloc,
					   (uintptr_t) devbufalign);
	}
      fhc->devbufstart = 0;
      fhc->devbufend = 0;
      fhc->lastblk_to_read (假);
    }
  返回 ret;
}

空
fhandler_dev_raw::fixup_after_fork (HANDLE parent)
{
  fhandler_base::fixup_after_fork (parent);
  devbufstart = 0;
  devbufend = 0;
  lastblk_to_read (假);
}

空
fhandler_dev_raw::fixup_after_exec ()
{
  如果 (!close_on_exec ())
    {
      如果 (devbufsiz > 1L)
	{
	  /* Create sector-aligned buffer */
	  devbufalloc = 新建 字符 [devbufsiz + devbufalign];
	  devbuf = (字符 *) roundup2 ((uintptr_t) devbufalloc,
				      (uintptr_t) devbufalign);
	}
      devbufstart = 0;
      devbufend = 0;
      lastblk_to_read (假);
    }
}

整数
fhandler_dev_raw::ioctl (无符号 整数 cmd, 空 *buf)
{
  整数 ret = NO_ERROR;

  如果 (cmd == RDIOCDOP)
    {
      结构体 rdop *op = (结构体 rdop *) buf;

      如果 (!op)
	ret = ERROR_INVALID_PARAMETER;
      否则
	开关 (op->rd_op)
	  {
	  情况 RDSETBLK:
	    如果 (get_major () == DEV_TAPE_MAJOR)
	      {
		结构体 mtop mop;

		mop.mt_op = MTSETBLK;
		mop.mt_count = op->rd_parm;
		ret = ioctl (MTIOCTOP, &mop);
	      }
	    否则 如果 ((op->rd_parm <= 1 && get_major () != DEV_TAPE_MAJOR)
		     || (op->rd_parm > 1 && (op->rd_parm % devbufalign))
		     || (get_flags () & O_DIRECT))
	      /* The conditions for a valid parameter are:
		 - The new size is either 0 or 1, both indicating unbuffered
		   I/O, and the device is a tape device.
		 - Or, the new buffersize must be a multiple of the
		   required buffer alignment.
		 - In the O_DIRECT case, the whole request is invalid. */
	      ret = ERROR_INVALID_PARAMETER;
	    否则 如果 (!devbuf || op->rd_parm != devbufsiz)
	      {
		字符 *buf = NULL;
		off_t curpos = lseek (0, SEEK_CUR);

		如果 (op->rd_parm > 1L)
		  buf = 新建 字符 [op->rd_parm + devbufalign];

		如果 (devbufsiz > 1L)
		  删除 [] devbufalloc;

		devbufalloc = buf;
		devbuf = (字符 *) roundup2 ((uintptr_t) buf,
					    (uintptr_t) devbufalign);
		devbufsiz = op->rd_parm ?: 1L;
		devbufstart = devbufend = 0;
		lseek (curpos, SEEK_SET);
	      }
	    中断;
	  默认:
	    中断;
	  }
    }
  否则 如果 (cmd == RDIOCGET)
    {
      结构体 rdget *get = (结构体 rdget *) buf;

      如果 (!get)
	ret = ERROR_INVALID_PARAMETER;
      否则
	get->bufsiz = devbufsiz;
    }
  否则
    返回 fhandler_base::ioctl (cmd, buf);

  如果 (ret != NO_ERROR)
    {
      SetLastError (ret);
      __seterrno ();
      返回 -1;
    }
  返回 0;
}
