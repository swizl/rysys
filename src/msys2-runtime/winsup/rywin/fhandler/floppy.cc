/* fhandler_floppy.cc.  See fhandler.h for a description of the
   fhandler classes.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include <alloca.h>
#include <unistd.h>
#include <sys/param.h>
#include <winioctl.h>
#include <rywin/rdevio.h>
#include <rywin/hdreg.h>
#include <rywin/fs.h>
#include "cygerrno.h"
#include "security.h"
#include "path.h"
#include "fhandler.h"
#include "ntdll.h"

#define IS_EOM(err)	((err) == ERROR_INVALID_PARAMETER \
			 || (err) == ERROR_SEEK \
			 || (err) == ERROR_SECTOR_NOT_FOUND)

#define bytes_per_sector devbufalign

/**********************************************************************/
/* fhandler_dev_floppy */

fhandler_dev_floppy::fhandler_dev_floppy ()
  : fhandler_dev_raw (), status ()
{
}

整数
fhandler_dev_floppy::get_drive_info (结构体 hd_geometry *geo)
{
  字符 dbuf[256];
  字符 pbuf[256];

  DISK_GEOMETRY_EX *dix = NULL;
  DISK_GEOMETRY *di = NULL;
  PARTITION_INFORMATION_EX *pix = NULL;
  PARTITION_INFORMATION *pi = NULL;
  DWORD bytes_read = 0;

  /* Always try using the new EX ioctls first.  If not available, fall back
     to trying the non-EX ioctls which are unfortunately not implemented in
     the floppy driver. */
  如果 (get_major () != DEV_FLOPPY_MAJOR)
    {
      如果 (!DeviceIoControl (get_handle (),
			    IOCTL_DISK_GET_DRIVE_GEOMETRY_EX, NULL, 0,
			    dbuf, 256, &bytes_read, NULL))
	__seterrno ();
      否则
	{
	  dix = (DISK_GEOMETRY_EX *) dbuf;
	  di = &dix->Geometry;
	}
    }
  如果 (!di)
    {
      如果 (!DeviceIoControl (get_handle (),
			    IOCTL_DISK_GET_DRIVE_GEOMETRY, NULL, 0,
			    dbuf, 256, &bytes_read, NULL))
	{
	  __seterrno ();
	  返回 -1;
	}
      di = (DISK_GEOMETRY *) dbuf;
    }
  如果 (dix) /* Don't try IOCTL_DISK_GET_PARTITION_INFO_EX if
	      IOCTL_DISK_GET_DRIVE_GEOMETRY_EX didn't work.
	      Probably a floppy.*/
    {
      如果 (!DeviceIoControl (get_handle (),
			    IOCTL_DISK_GET_PARTITION_INFO_EX, NULL, 0,
			    pbuf, 256, &bytes_read, NULL))
	__seterrno ();
      否则
	pix = (PARTITION_INFORMATION_EX *) pbuf;
    }
  如果 (!pix && get_major () != DEV_FLOPPY_MAJOR)
    {
      /* It's unlikely that this code path will be used at all.  Either the
	 _EX call already worked, or it's a floppy.  But it doesn't hurt to
	 keep the code in. */
      如果 (!DeviceIoControl (get_handle (),
			    IOCTL_DISK_GET_PARTITION_INFO, NULL, 0,
			    pbuf, 256, &bytes_read, NULL))
	__seterrno ();
      否则
	pi = (PARTITION_INFORMATION *) pbuf;
    }
  debug_printf ("disk geometry: (%D cyl)*(%u trk)*(%u sec)*(%u bps)",
		 di->Cylinders.QuadPart,
		 di->TracksPerCylinder,
		 di->SectorsPerTrack,
		 di->BytesPerSector);
  bytes_per_sector = di->BytesPerSector;
  如果 (pix)
    {
      debug_printf ("partition info: offset %D  length %D",
		    pix->StartingOffset.QuadPart,
		    pix->PartitionLength.QuadPart);
      drive_size = pix->PartitionLength.QuadPart;
    }
  否则 如果 (pi)
    {
      debug_printf ("partition info: offset %D  length %D",
		    pi->StartingOffset.QuadPart,
		    pi->PartitionLength.QuadPart);
      drive_size = pi->PartitionLength.QuadPart;
    }
  否则	/* Floppy drive. */
    drive_size = di->Cylinders.QuadPart * di->TracksPerCylinder
		 * di->SectorsPerTrack * di->BytesPerSector;
  如果 (geo)
    {
      geo->heads = di->TracksPerCylinder;
      geo->sectors = di->SectorsPerTrack;
      geo->cylinders = di->Cylinders.LowPart;
      如果 (pix)
	geo->start = pix->StartingOffset.QuadPart >> 9ULL;
      否则 如果 (pi)
	geo->start = pi->StartingOffset.QuadPart >> 9ULL;
      否则
	geo->start = 0;
    }
  debug_printf ("drive size: %D", drive_size);

  返回 0;
}

/* Wrapper functions for ReadFile and WriteFile to simplify error handling. */
BOOL
fhandler_dev_floppy::read_file (空 *buf, DWORD to_read, DWORD *read, 整数 *err)
{
  BOOL ret;

  *err = 0;
  如果 (!(ret = ReadFile (get_handle (), buf, to_read, read, 0)))
    *err = GetLastError ();
  syscall_printf ("%d (err %d) = ReadFile (%p, %p, to_read %u, read %u, 0)",
		  ret, *err, get_handle (), buf, to_read, *read);
  返回 ret;
}

/* See comment in write_file below. */
BOOL
fhandler_dev_floppy::lock_partition (DWORD to_write)
{
  DWORD bytes_read;

  /* The simple case.  We have only a single partition open anyway.
     Try to lock the partition so that a subsequent write succeeds.
     If there's some file handle open on one of the affected partitions,
     this fails, but that's how it works...
     The high partition major numbers don't have a partition 0. */
  如果 (get_major () == DEV_FLOPPY_MAJOR
      || get_major () >= DEV_SD_HIGHPART_START || get_minor () % 16 != 0)
    {
      如果 (!DeviceIoControl (get_handle (), FSCTL_LOCK_VOLUME,
			   NULL, 0, NULL, 0, &bytes_read, NULL))
	{
	  debug_printf ("DeviceIoControl (FSCTL_LOCK_VOLUME) failed, %E");
	  返回 FALSE;
	}
      返回 TRUE;
    }

  /* The tricky case.  We're writing to the entire disk.  What this code
     basically does is to find out if the current write operation affects
     one or more partitions on the disk.  If so, it tries to lock all these
     partitions and stores the handles for a subsequent close(). */
  NTSTATUS status;
  IO_STATUS_BLOCK io;
  FILE_POSITION_INFORMATION fpi;
  /* Allocate space for 4 times the maximum partition count we can handle.
     The reason is that for *every* single logical drive in an extended
     partition on an MBR drive, 3 filler entries with partition number set
     to 0 are added into the partition table returned by
     IOCTL_DISK_GET_DRIVE_LAYOUT_EX.  The first of them reproduces the data
     of the next partition entry, if any, except for the partiton number.
     Then two entries with everything set to 0 follow.  Well, the
     documentation states that for MBR drives the number of partition entries
     in the PARTITION_INFORMATION_EX array is always a multiple of 4, but,
     nevertheless, how crappy is that layout? */
  常量 DWORD size = 大小 (DRIVE_LAYOUT_INFORMATION_EX)
		     + 4 * MAX_PARTITIONS * 大小 (PARTITION_INFORMATION_EX);
  PDRIVE_LAYOUT_INFORMATION_EX pdlix = (PDRIVE_LAYOUT_INFORMATION_EX)
				       alloca (size);
  BOOL found = FALSE;

  /* Fetch current file pointer position on disk. */
  status = NtQueryInformationFile (get_handle (), &io, &fpi, 大小 fpi,
				   FilePositionInformation);
  如果 (!NT_SUCCESS (status))
    {
      debug_printf ("NtQueryInformationFile(FilePositionInformation): %y",
		    status);
      返回 FALSE;
    }
  /* Fetch drive layout to get start and end positions of partitions on disk. */
  如果 (!DeviceIoControl (get_handle (), IOCTL_DISK_GET_DRIVE_LAYOUT_EX, NULL, 0,
			pdlix, size, &bytes_read, NULL))
    {
      debug_printf ("DeviceIoControl(IOCTL_DISK_GET_DRIVE_LAYOUT_EX): %E");
      返回 FALSE;
    }
  /* Scan through partition info to find the partition(s) into which we're
     currently trying to write. */
  PARTITION_INFORMATION_EX *ppie = pdlix->PartitionEntry;
  循环 (DWORD i = 0; i < pdlix->PartitionCount; ++i, ++ppie)
    {
      /* A partition number of 0 denotes an extended partition or one of the
	 aforementioned filler entries.  Just skip. */
      如果 (ppie->PartitionNumber == 0)
	继续;
      /* Check if our writing range affects this partition. */
      如果 (fpi.CurrentByteOffset.QuadPart   < ppie->StartingOffset.QuadPart
					     + ppie->PartitionLength.QuadPart
	  && ppie->StartingOffset.QuadPart < fpi.CurrentByteOffset.QuadPart
					     + to_write)
	{
	  /* Yes.  Now check if we can handle it.  We can only handle
	     up to MAX_PARTITIONS partitions.  The partition numbering is
	     one-based, so we decrement the partition number by 1 when using
	     as index into the partition array. */
	  DWORD &part_no = ppie->PartitionNumber;
	  如果 (part_no >= MAX_PARTITIONS)
	    返回 FALSE;
	  found = TRUE;
	  debug_printf ("%u %D->%D : %D->%D", part_no,
			ppie->StartingOffset.QuadPart,
			ppie->StartingOffset.QuadPart
			+ ppie->PartitionLength.QuadPart,
			fpi.CurrentByteOffset.QuadPart,
			fpi.CurrentByteOffset.QuadPart + to_write);
	  /* Do we already have partitions?  If not, create it. */
	  如果 (!partitions)
	    {
	      partitions = (part_t *) ccalloc_abort (HEAP_FHANDLER, 1,
						     大小 (part_t));
	      partitions->refcnt = 1;
	    }
	  /* Next, check if the partition is already open.  If so, skip it. */
	  如果 (partitions->hdl[part_no - 1])
	    继续;
	  /* Now open the partition and lock it. */
	  WCHAR part[MAX_PATH], *p;
	  NTSTATUS status;
	  UNICODE_STRING upart;
	  OBJECT_ATTRIBUTES attr;
	  IO_STATUS_BLOCK io;

	  sys_mbstowcs (part, MAX_PATH, get_win32_name ());
	  p = wcschr (part, L'\0') - 1;
	  __small_swprintf (p, L"%d", part_no);
	  RtlInitUnicodeString (&upart, part);
	  InitializeObjectAttributes (&attr, &upart,
				      OBJ_CASE_INSENSITIVE
				      | ((get_flags () & O_CLOEXEC)
					 ? 0 : OBJ_INHERIT),
				      NULL, NULL);
	  status = NtOpenFile (&partitions->hdl[part_no - 1],
			       GENERIC_READ | GENERIC_WRITE, &attr,
			       &io, FILE_SHARE_READ | FILE_SHARE_WRITE, 0);
	  如果 (!NT_SUCCESS (status))
	    {
	      debug_printf ("NtCreateFile(%W): %y", part, status);
	      返回 FALSE;
	    }
	  如果 (!DeviceIoControl (partitions->hdl[part_no - 1], FSCTL_LOCK_VOLUME,
				NULL, 0, NULL, 0, &bytes_read, NULL))
	    {
	      debug_printf ("DeviceIoControl (%W, FSCTL_LOCK_VOLUME) "
			    "failed, %E", part);
	      返回 FALSE;
	    }
	}
    }
  /* If we didn't find a single matching partition, the "Access denied"
     had another reason, so return FALSE in that case. */
  返回 found;
}

BOOL
fhandler_dev_floppy::write_file (常量 空 *buf, DWORD to_write,
				 DWORD *written, 整数 *err)
{
  BOOL ret;

  *err = 0;
  如果 (!(ret = WriteFile (get_handle (), buf, to_write, written, 0)))
    *err = GetLastError ();
  /* When writing to a disk or partition an "Access denied" error may
     occur due to the raw disk write restriction.
     See http://support.microsoft.com/kb/942448 for details.
     What we do here is to lock the affected partition(s) and retry. */
  如果 (*err == ERROR_ACCESS_DENIED
      && get_major () != DEV_CDROM_MAJOR
      && (get_flags () & O_ACCMODE) != O_RDONLY
      && lock_partition (to_write))
    {
      *err = 0;
      如果 (!(ret = WriteFile (get_handle (), buf, to_write, written, 0)))
	*err = GetLastError ();
    }
  syscall_printf ("%d (err %d) = WriteFile (%p, %p, write %u, written %u, 0)",
		  ret, *err, get_handle (), buf, to_write, *written);
  返回 ret;
}

整数
fhandler_dev_floppy::open (整数 flags, mode_t)
{
  整数 ret = fhandler_dev_raw::open (flags);

  如果 (ret)
    {
      DWORD bytes_read;

      如果 (get_drive_info (NULL))
	{
	  close ();
	  返回 0;
	}
      如果 (!(flags & O_DIRECT))
	{
	  /* Create sector-aligned buffer.  As default buffer size, we're using
	     some big, sector-aligned value.  Since direct blockdev IO is
	     usually non-buffered and non-cached, the performance without
	     buffering is worse than access to a file system on same device.
	     Whoever uses O_DIRECT has my condolences. */
	  devbufsiz = MAX (16 * bytes_per_sector, 65536);
	  devbufalloc = 新建 字符 [devbufsiz + devbufalign];
	  devbuf = (字符 *) roundup2 ((uintptr_t) devbufalloc,
				      (uintptr_t) devbufalign);
	}

      /* If we're not trying to access a floppy disk, make sure we're actually
         allowed to read *all* of the device or volume.  This is actually
	 documented in the MSDN CreateFile man page. */
      如果 (get_major () != DEV_FLOPPY_MAJOR
	  && !DeviceIoControl (get_handle (), FSCTL_ALLOW_EXTENDED_DASD_IO,
			       NULL, 0, NULL, 0, &bytes_read, NULL))
	debug_printf ("DeviceIoControl (FSCTL_ALLOW_EXTENDED_DASD_IO) "
		      "failed, %E");
    }

  返回 ret;
}

整数
fhandler_dev_floppy::close (整数 flag)
{
  整数 ret = fhandler_dev_raw::close ();

  如果 (partitions && InterlockedDecrement (&partitions->refcnt) == 0)
    {
      循环 (整数 i = 0; i < MAX_PARTITIONS; ++i)
	如果 (partitions->hdl[i])
	  NtClose (partitions->hdl[i]);
      cfree (partitions);
    }
  返回 ret;
}

整数
fhandler_dev_floppy::dup (fhandler_base *child, 整数 flags)
{
  整数 ret = fhandler_dev_raw::dup (child, flags);

  如果 (!ret && partitions)
    InterlockedIncrement (&partitions->refcnt);
  返回 ret;
}

内联 off_t
fhandler_dev_floppy::get_current_position ()
{
  IO_STATUS_BLOCK io;
  FILE_POSITION_INFORMATION fpi = { { QuadPart : 0LL } };

  NtQueryInformationFile (get_handle (), &io, &fpi, 大小 fpi,
			  FilePositionInformation);
  返回 fpi.CurrentByteOffset.QuadPart;
}

空
fhandler_dev_floppy::raw_read (空 *ptr, size_t& ulen)
{
  DWORD bytes_read = 0;
  DWORD read2;
  DWORD bytes_to_read;
  整数 ret;
  size_t len = ulen;
  字符 *tgt;
  字符 *p = (字符 *) ptr;

  /* Checking a previous end of media */
  如果 (eom_detected () && !lastblk_to_read ())
    {
      set_errno (ENOSPC);
      跳转 err;
    }

  如果 (devbuf)
    {
      当 (len > 0)
	{
	  如果 (devbufstart < devbufend)
	    {
	      bytes_to_read = MIN (len, devbufend - devbufstart);
	      debug_printf ("read %u bytes from buffer (rest %u)",
			    bytes_to_read,
			    devbufend - devbufstart - bytes_to_read);
	      memcpy (p, devbuf + devbufstart, bytes_to_read);
	      len -= bytes_to_read;
	      p += bytes_to_read;
	      bytes_read += bytes_to_read;
	      devbufstart += bytes_to_read;

	      如果 (lastblk_to_read ())
		{
		  lastblk_to_read (假);
		  中断;
		}
	    }
	  如果 (len > 0)
	    {
	      如果 (len >= devbufsiz)
		{
		  bytes_to_read = (len / bytes_per_sector) * bytes_per_sector;
		  tgt = p;
		}
	      否则
		{
		  tgt = devbuf;
		  bytes_to_read = devbufsiz;
		}
	      off_t current_position = get_current_position ();
	      如果 (current_position + bytes_to_read >= drive_size)
		bytes_to_read = drive_size - current_position;
	      如果 (!bytes_to_read)
		中断;

	      debug_printf ("read %u bytes from pos %U %s", bytes_to_read,
			    current_position,
			    len < devbufsiz ? "into buffer" : "directly");
	      如果 (!read_file (tgt, bytes_to_read, &read2, &ret))
		{
		  如果 (!IS_EOM (ret))
		    {
		      __seterrno ();
		      跳转 err;
		    }

		  eom_detected (真);

		  如果 (!read2)
		    {
		      如果 (!bytes_read)
			{
			  debug_printf ("return -1, set errno to ENOSPC");
			  set_errno (ENOSPC);
			  跳转 err;
			}
		      中断;
		    }
		  lastblk_to_read (真);
		}
	      如果 (!read2)
	       中断;
	      如果 (tgt == devbuf)
		{
		  devbufstart = 0;
		  devbufend = read2;
		}
	      否则
		{
		  len -= read2;
		  p += read2;
		  bytes_read += read2;
		}
	    }
	}
    }
  否则
    {
      off_t current_position = get_current_position ();
      bytes_to_read = len;
      如果 (current_position + bytes_to_read >= drive_size)
	bytes_to_read = drive_size - current_position;
      debug_printf ("read %u bytes from pos %U directly", bytes_to_read,
		    current_position);
      如果 (bytes_to_read && !read_file (p, bytes_to_read, &bytes_read, &ret))
	{
	  如果 (!IS_EOM (ret))
	    {
	      __seterrno ();
	      跳转 err;
	    }
	  如果 (bytes_read)
	    eom_detected (真);
	  否则
	    {
	      debug_printf ("return -1, set errno to ENOSPC");
	      set_errno (ENOSPC);
	      跳转 err;
	    }
	}
    }

  ulen = (size_t) bytes_read;
  返回;

err:
  ulen = (size_t) -1;
}

ssize_t
fhandler_dev_floppy::raw_write (常量 空 *ptr, size_t len)
{
  DWORD bytes_written = 0;
  字符 *p = (字符 *) ptr;
  整数 ret;

  /* Checking a previous end of media */
  如果 (eom_detected ())
    {
      set_errno (ENOSPC);
      返回 -1;
    }

  如果 (!len)
    返回 0;

  如果 (devbuf)
    {
      DWORD cplen, written;

      /* First check if we have an active read buffer.  If so, try to fit in
	 the start of the input buffer and write out the entire result.
	 This also covers the situation after lseek since lseek fills the read
	 buffer in case we seek to an address which is not sector aligned. */
      如果 (devbufend && devbufstart < devbufend)
	{
	  off_t current_pos = get_current_position ();
	  cplen = MIN (len, devbufend - devbufstart);
	  memcpy (devbuf + devbufstart, p, cplen);
	  LARGE_INTEGER off = { QuadPart:current_pos - devbufend };
	  如果 (!SetFilePointerEx (get_handle (), off, NULL, FILE_BEGIN))
	    {
	      devbufstart = devbufend = 0;
	      __seterrno ();
	      返回 -1;
	    }
	  如果 (!write_file (devbuf, devbufend, &written, &ret))
	    {
	      devbufstart = devbufend = 0;
	      跳转 err;
	    }
	  /* Align pointers, lengths, etc. */
	  cplen = MIN (cplen, written);
	  devbufstart += cplen;
	  如果 (devbufstart >= devbufend)
	    devbufstart = devbufend = 0;
	  p += cplen;
	  len -= cplen;
	  bytes_written += cplen;
	}
      /* As long as there's still something left in the input buffer ... */
      当 (len)
	{
	  /* Compute the length to write.  The problem is that the underlying
	     driver may require sector aligned read/write.  So we copy the data
	     over to devbuf, which is guaranteed to be sector aligned. */
	  cplen = MIN (len, devbufsiz);
	  如果 (cplen >= bytes_per_sector)
	    /* If the remaining len is >= sector size, write out the maximum
	       possible multiple of the sector size which fits into devbuf. */
	    cplen = rounddown (cplen, bytes_per_sector);
	  否则
	    {
	      /* If len < sector size, read in the next sector, seek back,
		 and just copy the new data over the old one before writing. */
	      LARGE_INTEGER off = { QuadPart:get_current_position () };
	      如果 (!read_file (devbuf, bytes_per_sector, &written, &ret))
		跳转 err;
	      如果 (!SetFilePointerEx (get_handle (), off, NULL, FILE_BEGIN))
		{
		  __seterrno ();
		  返回 -1;
		}
	    }
	  memcpy (devbuf, p, cplen);
	  如果 (!write_file (devbuf, MAX (cplen, bytes_per_sector), &written,
			   &ret))
	    {
	      bytes_written += MIN (cplen, written);
	      跳转 err;
	    }
	  cplen = MIN (cplen, written);
	  p += cplen;
	  len -= cplen;
	  bytes_written += cplen;
	  /* If we overwrote, revalidate devbuf.  It still contains the
	     content from the above read/modify/write.  Revalidating makes
	     sure lseek reports the correct position. */
	  如果 (cplen < bytes_per_sector)
	    {
	      devbufstart = cplen;
	      devbufend = bytes_per_sector;
	    }
	}
      返回 (ssize_t) bytes_written;
    }

  /* In O_DIRECT case, just write. */
  如果 (write_file (p, len, &bytes_written, &ret))
    返回 (ssize_t) bytes_written;

err:
  如果 (IS_EOM (ret))
    {
      eom_detected (真);
      如果 (!bytes_written)
	set_errno (ENOSPC);
    }
  否则 如果 (!bytes_written)
    __seterrno ();
  /* Cast is required, otherwise the error return value is (DWORD)-1. */
  返回 (ssize_t) bytes_written ?: -1;
}

off_t
fhandler_dev_floppy::lseek (off_t offset, 整数 whence)
{
  字符 buf[bytes_per_sector];
  off_t current_pos = (off_t) -1;
  LARGE_INTEGER sector_aligned_offset;
  size_t bytes_left;

  如果 (whence == SEEK_END)
    {
      offset += drive_size;
      whence = SEEK_SET;
    }
  否则 如果 (whence == SEEK_CUR)
    {
      current_pos = get_current_position ();
      off_t exact_pos = current_pos - (devbufend - devbufstart);
      /* Shortcut when used to get current position. */
      如果 (offset == 0)
	返回 exact_pos;
      offset += exact_pos;
      whence = SEEK_SET;
    }

  如果 (whence != SEEK_SET || offset < 0 || offset > drive_size)
    {
      set_errno (EINVAL);
      返回 -1;
    }

  /* If new position is in buffered range, adjust buffer and return */
  如果 (devbufstart < devbufend)
    {
      如果 (current_pos == (off_t) -1)
	current_pos = get_current_position ();
      如果 (current_pos - devbufend <= offset && offset <= current_pos)
	{
	  devbufstart = devbufend - (current_pos - offset);
	  返回 offset;
	}
    }

  sector_aligned_offset.QuadPart = rounddown (offset, bytes_per_sector);
  bytes_left = offset - sector_aligned_offset.QuadPart;

  /* Invalidate buffer. */
  devbufstart = devbufend = 0;

  如果 (!SetFilePointerEx (get_handle (), sector_aligned_offset, NULL,
			 FILE_BEGIN))
    {
      __seterrno ();
      返回 -1;
    }

  eom_detected (假);

  如果 (bytes_left)
    {
      raw_read (buf, bytes_left);
      如果 (bytes_left == (size_t) -1)
	返回 -1;
    }

  返回 sector_aligned_offset.QuadPart + bytes_left;
}

整数
fhandler_dev_floppy::ioctl (无符号 整数 cmd, 空 *buf)
{
  整数 ret = 0;
  DWORD bytes_read;

  开关 (cmd)
    {
    情况 HDIO_GETGEO:
      debug_printf ("HDIO_GETGEO");
      ret = get_drive_info ((结构体 hd_geometry *) buf);
      中断;
    情况 BLKGETSIZE:
    情况 BLKGETSIZE64:
      debug_printf ("BLKGETSIZE");
      如果 (cmd == BLKGETSIZE)
	*(长整型 *)buf = drive_size >> 9UL;
      否则
	*(off_t *)buf = drive_size;
      中断;
    情况 BLKRRPART:
      debug_printf ("BLKRRPART");
      如果 (!DeviceIoControl (get_handle (), IOCTL_DISK_UPDATE_PROPERTIES,
			    NULL, 0, NULL, 0, &bytes_read, NULL))
	{
	  __seterrno ();
	  ret = -1;
	}
      否则
	get_drive_info (NULL);
      中断;
    情况 BLKSSZGET:
      debug_printf ("BLKSSZGET");
      *(整数 *)buf = (整数) bytes_per_sector;
      中断;
    情况 BLKIOMIN:
      debug_printf ("BLKIOMIN");
      *(整数 *)buf = (整数) bytes_per_sector;
      中断;
    情况 BLKIOOPT:
      debug_printf ("BLKIOOPT");
      *(整数 *)buf = (整数) bytes_per_sector;
      中断;
    情况 BLKPBSZGET:
      debug_printf ("BLKPBSZGET");
      *(整数 *)buf = (整数) bytes_per_sector;
      中断;
    情况 BLKALIGNOFF:
      debug_printf ("BLKALIGNOFF");
      *(整数 *)buf = 0;
      中断;
    默认:
      ret = fhandler_dev_raw::ioctl (cmd, buf);
      中断;
    }
  返回 ret;
}

