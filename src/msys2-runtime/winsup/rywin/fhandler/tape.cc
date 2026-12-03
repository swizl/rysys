/* fhandler_tape.cc.  See fhandler.h for a description of the fhandler
   classes.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include "cygtls.h"
#include <stdlib.h>
#include <sys/mtio.h>
#include <sys/param.h>
#include <devioctl.h>
#include <ntddstor.h>
#include "security.h"
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#include "shared_info.h"
#include "sigproc.h"
#include "child_info.h"

/* Media changes and bus resets are sometimes reported and the function
   hasn't been executed.  We repeat all functions which return with one
   of these error codes. */
#define TAPE_FUNC(func) while ((lasterr = (func)) == ERROR_MEDIA_CHANGED) \
			  { \
			    initialize (drive, false); \
			    part (partition)->initialize (0); \
			  }

/* Certain tape drives (known example: QUANTUM_ULTRIUM-HH6) return
   ERROR_NOT_READY rather than ERROR_NO_MEDIA_IN_DRIVE if no media
   is in the drive.  Convert this to the only sane error code. */
#define GET_TAPE_STATUS(_h) ({ \
				int _err = GetTapeStatus (_h); \
				if (_err == ERROR_NOT_READY) \
				  _err = ERROR_NO_MEDIA_IN_DRIVE; \
				_err; \
			   })

#define IS_BOT(err) ((err) == ERROR_BEGINNING_OF_MEDIA)

#define IS_EOF(err) ((err) == ERROR_FILEMARK_DETECTED \
		     || (err) == ERROR_SETMARK_DETECTED)

#define IS_SM(err)  ((err) == ERROR_SETMARK_DETECTED)

#define IS_EOD(err) ((err) == ERROR_END_OF_MEDIA \
		     || (err) == ERROR_EOM_OVERFLOW \
		     || (err) == ERROR_NO_DATA_DETECTED)

#define IS_EOM(err) ((err) == ERROR_END_OF_MEDIA \
		     || (err) == ERROR_EOM_OVERFLOW)

/**********************************************************************/
/* mtinfo_part */

空
mtinfo_part::initialize (int64_t nblock)
{
  block = nblock;
  如果 (block == 0)
    file = fblock = 0;
  否则
    file = fblock = -1;
  smark = 假;
  emark = no_eof;
}

/**********************************************************************/
/* mtinfo_drive */

空
mtinfo_drive::initialize (整数 num, 布尔类型 first_time)
{
  drive = num;
  partition = 0;
  block = -1;
  lock = unlocked;
  如果 (first_time)
    {
      buffer_writes (真);
      async_writes (假);
      two_fm (假);
      fast_eom (假);
      auto_lock (假);
      sysv (假);
      nowait (假);
    }
  循环 (整数 i = 0; i < MAX_PARTITION_NUM; ++i)
    part (i)->initialize ();
}

整数
mtinfo_drive::get_dp (HANDLE mt)
{
  DWORD len = 大小 _dp;
  TAPE_FUNC (GetTapeParameters (mt, GET_TAPE_DRIVE_INFORMATION, &len, &_dp));
  返回 error ("get_dp");
}

整数
mtinfo_drive::get_mp (HANDLE mt)
{
  DWORD len = 大小 _mp;
  TAPE_FUNC (GetTapeParameters (mt, GET_TAPE_MEDIA_INFORMATION, &len, &_mp));
  /* See GET_TAPE_STATUS comment. */
  如果 (lasterr == ERROR_NOT_READY)
    lasterr = ERROR_NO_MEDIA_IN_DRIVE;
  返回 error ("get_mp");
}

整数
mtinfo_drive::open (HANDLE mt)
{
  /* First access after opening the device can return BUS RESET, but we
     need the drive parameters, so just try again. */
  当 (get_dp (mt) == ERROR_BUS_RESET)
    ;
  get_mp (mt);
  get_pos (mt);
  如果 (partition < MAX_PARTITION_NUM && part (partition)->block != block)
    part (partition)->initialize (block);
  /* The following rewind in position 0 solves a problem which appears
   * in case of multi volume archives (at least on NT4): The last ReadFile
   * on the previous medium returns ERROR_NO_DATA_DETECTED.  After media
   * change, all subsequent ReadFile calls return ERROR_NO_DATA_DETECTED,
   * too.  The call to set_pos apparently reset some internal flags.
   * FIXME:  Is that really true or based on a misinterpretation? */
  如果 (!block)
    {
      debug_printf ("rewind in position 0");
      set_pos (mt, TAPE_REWIND, 0, 假);
    }
  返回 error ("open");
}

整数
mtinfo_drive::close (HANDLE mt, 布尔类型 rewind)
{
  lasterr = 0;
  如果 (GET_TAPE_STATUS (mt) == ERROR_NO_MEDIA_IN_DRIVE)
    dirty = clean;
  如果 (dirty >= has_written)
    {
      /* If an async write is still pending, wait for completion. */
      如果 (dirty == async_write_pending)
	lasterr = async_wait (mt, NULL);
      如果 (!lasterr)
	{
	  /* if last operation was writing, write a filemark */
	  debug_printf ("writing filemark");
	  write_marks (mt, TAPE_FILEMARKS, two_fm () ? 2 : 1);
	  如果 (two_fm () && !lasterr && !rewind) /* Backspace over 2nd fmark. */
	    {
	      set_pos (mt, TAPE_SPACE_FILEMARKS, -1, 假);
	      如果 (!lasterr)
		part (partition)->fblock = 0; /* That's obvious, isn't it? */
	    }
	}
    }
  否则 如果 (dirty == has_read && !rewind)
    {
      如果 (sysv ())
	{
	  /* Under SYSV semantics, the tape is moved past the next file mark
	     after read. */
	  如果 (part (partition)->emark == no_eof)
	    set_pos (mt, TAPE_SPACE_FILEMARKS, 1, 假);
	  否则 如果 (part (partition)->emark == eof_hit)
	    part (partition)->emark = eof;
	}
      否则
	{
	  /* Under BSD semantics, we must check if the filemark has been
	     inadvertendly crossed.  If so cross the filemark backwards
	     and position the tape right before EOF. */
	  如果 (part (partition)->emark == eof_hit)
	    set_pos (mt, TAPE_SPACE_FILEMARKS, -1, 假);
	}
    }
  如果 (rewind)
    {
      debug_printf ("rewinding");
      set_pos (mt, TAPE_REWIND, 0, 假);
    }
  如果 (auto_lock () && lock == auto_locked)
    prepare (mt, TAPE_UNLOCK);
  dirty = clean;
  返回 error ("close");
}

整数
mtinfo_drive::read (HANDLE mt, LPOVERLAPPED pov, 空 *ptr, size_t &ulen)
{
  BOOL ret;
  DWORD bytes_read = 0;

  如果 (GET_TAPE_STATUS (mt) == ERROR_NO_MEDIA_IN_DRIVE)
    返回 lasterr = ERROR_NO_MEDIA_IN_DRIVE;
  如果 (lasterr == ERROR_BUS_RESET)
    {
      ulen = 0;
      跳转 out;
    }
  /* If an async write is still pending, wait for completion. */
  如果 (dirty == async_write_pending)
    lasterr = async_wait (mt, NULL);
  dirty = clean;
  如果 (part (partition)->emark == eof_hit)
    {
      part (partition)->emark = eof;
      lasterr = ulen = 0;
      跳转 out;
    }
  否则 如果 (part (partition)->emark == eod_hit)
    {
      part (partition)->emark = eod;
      lasterr = ulen = 0;
      跳转 out;
    }
  否则 如果 (part (partition)->emark == eod)
    {
      lasterr = ERROR_NO_DATA_DETECTED;
      ulen = (size_t) -1;
      跳转 out;
    }
  否则 如果 (part (partition)->emark == eom_hit)
    {
      part (partition)->emark = eom;
      lasterr = ulen = 0;
      跳转 out;
    }
  否则 如果 (part (partition)->emark == eom)
    {
      lasterr = ERROR_END_OF_MEDIA;
      ulen = (size_t) -1;
      跳转 out;
    }
  part (partition)->smark = 假;
  如果 (auto_lock () && lock < auto_locked)
    prepare (mt, TAPE_LOCK, 真);
  ov = pov;
  ov->Offset = ov->OffsetHigh = 0;
  ret = ReadFile (mt, ptr, ulen, &bytes_read, ov);
  lasterr = ret ? 0 : GetLastError ();
  如果 (lasterr == ERROR_IO_PENDING)
    lasterr = async_wait (mt, &bytes_read);
  ulen = (size_t) bytes_read;
  如果 (bytes_read > 0)
    {
      int32_t blocks_read = mp ()->BlockSize == 0
			    ? 1 : howmany (bytes_read, mp ()->BlockSize);
      block += blocks_read;
      part (partition)->block += blocks_read;
      如果 (part (partition)->fblock >= 0)
	part (partition)->fblock += blocks_read;
    }
  如果 (IS_EOF (lasterr))
    {
      block++;
      part (partition)->block++;
      如果 (part (partition)->file >= 0)
	part (partition)->file++;
      part (partition)->fblock = 0;
      part (partition)->smark = IS_SM (lasterr);
      part (partition)->emark = bytes_read > 0 ? eof_hit : eof;
      lasterr = 0;
    }
  否则 如果 (IS_EOD (lasterr))
    {
      如果 (part (partition)->emark == eof)
	part (partition)->emark = IS_EOM (lasterr) ? eom : eod;
      否则
	{
	  part (partition)->emark = IS_EOM (lasterr) ? eom_hit : eod_hit;
	  lasterr = 0;
	}
    }
  否则
    {
      part (partition)->emark = no_eof;
      /* This happens if the buffer is too small when in variable block
	 size mode.  Linux returns ENOMEM here.  We're doing the same. */
      如果 (lasterr == ERROR_MORE_DATA)
	lasterr = ERROR_NOT_ENOUGH_MEMORY;
    }
  如果 (!lasterr)
    dirty = has_read;
out:
  返回 error ("read");
}

整数
mtinfo_drive::async_wait (HANDLE mt, DWORD *bytes_written)
{
  DWORD written;

  布尔类型 ret = GetOverlappedResult (mt, ov, &written, TRUE);
  如果 (bytes_written)
    *bytes_written = written;
  返回 ret ? 0 : GetLastError ();
}

整数
mtinfo_drive::write (HANDLE mt, LPOVERLAPPED pov, 常量 空 *ptr, size_t &len)
{
  BOOL ret;
  DWORD bytes_written = 0;
  整数 async_err = 0;

  如果 (GET_TAPE_STATUS (mt) == ERROR_NO_MEDIA_IN_DRIVE)
    返回 lasterr = ERROR_NO_MEDIA_IN_DRIVE;
  如果 (lasterr == ERROR_BUS_RESET)
    {
      len = 0;
      返回 error ("write");
    }
  如果 (dirty == async_write_pending)
    async_err = async_wait (mt, &bytes_written);
  dirty = clean;
  part (partition)->smark = 假;
  如果 (auto_lock () && lock < auto_locked)
    prepare (mt, TAPE_LOCK, 真);
  ov = pov;
  ov->Offset = ov->OffsetHigh = 0;
  ret = WriteFile (mt, ptr, len, &bytes_written, ov);
  lasterr = ret ? 0: GetLastError ();
  如果 (lasterr == ERROR_IO_PENDING)
    {
      如果 (async_writes () && mp ()->BlockSize == 0)
	dirty = async_write_pending;
      否则
	/* Wait for completion if a non-async write. */
	lasterr = async_wait (mt, &bytes_written);
    }
  len = (size_t) bytes_written;
  如果 (bytes_written > 0)
    {
      int32_t blocks_written = mp ()->BlockSize == 0
			       ? 1 : howmany (bytes_written, mp ()->BlockSize);
      block += blocks_written;
      part (partition)->block += blocks_written;
      如果 (part (partition)->fblock >= 0)
	part (partition)->fblock += blocks_written;
    }
  如果 (!lasterr && async_err)
    lasterr = async_err;
  如果 (lasterr == ERROR_EOM_OVERFLOW)
    part (partition)->emark = eom;
  否则 如果 (lasterr == ERROR_END_OF_MEDIA)
    ; // FIXME?: part (partition)->emark = eom_hit;
  否则
    {
      part (partition)->emark = no_eof;
      如果 (!lasterr)
	dirty = has_written;
      否则 如果 (lasterr == ERROR_IO_PENDING)
	dirty = async_write_pending;
    }
  返回 error ("write");
}

整数
mtinfo_drive::get_pos (HANDLE mt, int32_t *ppartition, int64_t *pblock)
{
  DWORD p;
  ULARGE_INTEGER b;

  TAPE_FUNC (GetTapePosition (mt, TAPE_LOGICAL_POSITION, &p,
			      &b.LowPart, &b.HighPart));
  如果 (lasterr == ERROR_INVALID_FUNCTION)
    TAPE_FUNC (GetTapePosition (mt, TAPE_ABSOLUTE_POSITION, &p,
				&b.LowPart, &b.HighPart));
  如果 (!lasterr)
    {
      如果 (p > 0)
	partition = (int32_t) p - 1;
      block = (int64_t) b.QuadPart;
      如果 (ppartition)
	*ppartition= partition;
      如果 (pblock)
	*pblock = block;
    }
  否则
    {
      partition = 0;
      block = -1;
    }
  返回 error ("get_pos");
}

整数
mtinfo_drive::_set_pos (HANDLE mt, 整数 mode, int64_t count, 整数 partition,
			BOOL dont_wait)
{
  /* If an async write is still pending, wait for completion. */
  如果 (dirty == async_write_pending)
    lasterr = async_wait (mt, NULL);
  dirty = clean;
  LARGE_INTEGER c = { QuadPart:count };
  TAPE_FUNC (SetTapePosition (mt, mode, partition, c.LowPart, c.HighPart,
			      dont_wait));
  返回 lasterr;
}

整数
mtinfo_drive::set_pos (HANDLE mt, 整数 mode, int64_t count, 布尔类型 sfm_func)
{
  整数 err = 0;
  int64_t undone = count;
  BOOL dont_wait = FALSE;

  开关 (mode)
    {
      情况 TAPE_SPACE_RELATIVE_BLOCKS:
      情况 TAPE_SPACE_FILEMARKS:
      情况 TAPE_SPACE_SETMARKS:
	如果 (!count)
	  {
	    lasterr = 0;
	    跳转 out;
	  }
	中断;
      情况 TAPE_ABSOLUTE_BLOCK:
      情况 TAPE_LOGICAL_BLOCK:
      情况 TAPE_REWIND:
	dont_wait = nowait () ? TRUE : FALSE;
	中断;
    }
  如果 (mode == TAPE_SPACE_FILEMARKS)
    {
      当 (!err && undone > 0)
	如果 (!(err = _set_pos (mt, mode, 1, 0, FALSE)) || IS_SM (err))
	  --undone;
      当 (!err && undone < 0)
	如果 (!(err = _set_pos (mt, mode, -1, 0, FALSE)) || IS_SM (err))
	  ++undone;
    }
  否则
    err = _set_pos (mt, mode, count, 0, dont_wait);
  开关 (mode)
    {
      情况 TAPE_ABSOLUTE_BLOCK:
      情况 TAPE_LOGICAL_BLOCK:
	get_pos (mt);
	part (partition)->initialize (block);
	中断;
      情况 TAPE_REWIND:
	如果 (!err)
	  {
	    block = 0;
	    part (partition)->initialize (0);
	  }
	否则
	  {
	    get_pos (mt);
	    part (partition)->initialize (block);
	  }
	中断;
      情况 TAPE_SPACE_END_OF_DATA:
	get_pos (mt);
	part (partition)->initialize (block);
	part (partition)->emark = IS_EOM (err) ? eom : eod;
	中断;
      情况 TAPE_SPACE_FILEMARKS:
	如果 (!err || IS_SM (err))
	  {
	    get_pos (mt);
	    part (partition)->block = block;
	    如果 (count > 0)
	      {
		如果 (part (partition)->file >= 0)
		  part (partition)->file += count - undone;
		part (partition)->fblock = 0;
		part (partition)->smark = IS_SM (err);
	      }
	    否则
	      {
		如果 (part (partition)->file >= 0)
		  part (partition)->file += count - undone;
		part (partition)->fblock = -1;
		part (partition)->smark = 假;
	      }
	    如果 (sfm_func)
	      err = set_pos (mt, mode, count > 0 ? -1 : 1, 假);
	    否则
	      part (partition)->emark = count > 0 ? eof : no_eof;
	  }
	否则 如果 (IS_EOD (err))
	  {
	    get_pos (mt);
	    part (partition)->block = block;
	    如果 (part (partition)->file >= 0)
	      part (partition)->file += count - undone;
	    part (partition)->fblock = -1;
	    part (partition)->smark = 假;
	    part (partition)->emark = IS_EOM (err) ? eom : eod;
	  }
	否则 如果 (IS_BOT (err))
	  {
	    block = 0;
	    part (partition)->initialize (0);
	  }
	否则
	  {
	    get_pos (mt);
	    part (partition)->initialize (block);
	  }
	中断;
      情况 TAPE_SPACE_RELATIVE_BLOCKS:
	如果 (!err)
	  {
	    block += count;
	    part (partition)->block += count;
	    如果 (part (partition)->fblock >= 0)
	      part (partition)->fblock += count;
	    part (partition)->smark = 假;
	    part (partition)->emark = no_eof;
	  }
	否则 如果 (IS_EOF (err))
	  {
	    get_pos (mt);
	    part (partition)->block = block;
	    如果 (part (partition)->file >= 0)
	      part (partition)->file += count > 0 ? 1 : -1;
	    part (partition)->fblock = count > 0 ? 0 : -1;
	    part (partition)->smark = (count > 0 && IS_SM (err));
	    part (partition)->emark = count > 0 ? eof : no_eof;
	  }
	否则 如果 (IS_EOD (err))
	  {
	    get_pos (mt);
	    part (partition)->fblock = block - part (partition)->block;
	    part (partition)->block = block;
	    part (partition)->smark = 假;
	    part (partition)->emark = IS_EOM (err) ? eom : eod;
	  }
	否则 如果 (IS_BOT (err))
	  {
	    block = 0;
	    part (partition)->initialize (0);
	  }
	中断;
      情况 TAPE_SPACE_SETMARKS:
	get_pos (mt);
	part (partition)->block = block;
	如果 (!err)
	  {
	    part (partition)->file = -1;
	    part (partition)->fblock = -1;
	    part (partition)->smark = 真;
	  }
	中断;
    }
  lasterr = err;
out:
  返回 error ("set_pos");
}

整数
mtinfo_drive::create_partitions (HANDLE mt, int32_t count)
{
  如果 (dp ()->MaximumPartitionCount <= 1)
    返回 ERROR_INVALID_PARAMETER;
  如果 (set_pos (mt, TAPE_REWIND, 0, 假))
    跳转 out;
  partition = 0;
  part (partition)->initialize (0);
  debug_printf ("Format tape with %s partition(s)", count <= 0 ? "one" : "two");
  如果 (get_feature (TAPE_DRIVE_INITIATOR))
    {
      TAPE_FUNC (CreateTapePartition (mt, TAPE_INITIATOR_PARTITIONS,
				      count <= 0 ? 0 : 2, (DWORD) count));
    }
  否则 如果 (get_feature (TAPE_DRIVE_SELECT))
    {
      TAPE_FUNC (CreateTapePartition (mt, TAPE_SELECT_PARTITIONS,
				      count <= 0 ? 0 : 2, 0));
    }
  否则 如果 (get_feature (TAPE_DRIVE_FIXED))
    {
      /* This is supposed to work for Tandberg SLR drivers up to version
	 1.6 which missed to set the TAPE_DRIVE_INITIATOR flag.  According
	 to Tandberg, CreateTapePartition(TAPE_FIXED_PARTITIONS) apparently
	 does not ignore the dwCount parameter.  Go figure! */
      TAPE_FUNC (CreateTapePartition (mt, TAPE_FIXED_PARTITIONS,
				      count <= 0 ? 0 : 2, (DWORD) count));
    }
  否则
    lasterr = ERROR_INVALID_PARAMETER;
out:
  返回 error ("partition");
}

整数
mtinfo_drive::set_partition (HANDLE mt, int32_t count)
{
  如果 (count < 0 || (uint32_t) count >= MAX_PARTITION_NUM)
    lasterr = ERROR_INVALID_PARAMETER;
  否则 如果 ((DWORD) count >= dp ()->MaximumPartitionCount)
    lasterr = ERROR_IO_DEVICE;
  否则
    {
      uint64_t part_block = part (count)->block >= 0 ? part (count)->block : 0;
      整数 err = _set_pos (mt, TAPE_LOGICAL_BLOCK, part_block, count + 1, FALSE);
      如果 (err)
	{
	  int64_t sav_block = block;
	  int32_t sav_partition = partition;
	  get_pos (mt);
	  如果 (sav_partition != partition)
	    {
	      如果 (partition < MAX_PARTITION_NUM
		  && part (partition)->block != block)
		part (partition)->initialize (block);
	    }
	  否则 如果 (sav_block != block && partition < MAX_PARTITION_NUM)
	    part (partition)->initialize (block);
	  lasterr = err;
	}
      否则
	{
	  partition = count;
	  如果 (part (partition)->block == -1)
	    part (partition)->initialize (0);
	}
    }
  返回 error ("set_partition");
}

整数
mtinfo_drive::write_marks (HANDLE mt, 整数 marktype, DWORD count)
{
  /* If an async write is still pending, wait for completion. */
  如果 (dirty == async_write_pending)
    {
      lasterr = async_wait (mt, NULL);
      dirty = has_written;
    }
  如果 (marktype != TAPE_SETMARKS)
    dirty = clean;
  如果 (marktype == TAPE_FILEMARKS
      && !get_feature (TAPE_DRIVE_WRITE_FILEMARKS))
    {
      如果 (get_feature (TAPE_DRIVE_WRITE_LONG_FMKS))
	marktype = TAPE_LONG_FILEMARKS;
      否则
	marktype = TAPE_SHORT_FILEMARKS;
    }
  TAPE_FUNC (WriteTapemark (mt, marktype, count, FALSE));
  整数 err = lasterr;
  如果 (!err)
    {
      block += count;
      part (partition)->block += count;
      如果 (part (partition)->file >= 0)
	part (partition)->file += count;
      part (partition)->fblock = 0;
      part (partition)->emark = eof;
      part (partition)->smark = (marktype == TAPE_SETMARKS);
    }
  否则
    {
      int64_t sav_block = block;
      int32_t sav_partition = partition;
      get_pos (mt);
      如果 (sav_partition != partition)
	{
	  如果 (partition < MAX_PARTITION_NUM
	      && part (partition)->block != block)
	    part (partition)->initialize (block);
	}
      否则 如果 (sav_block != block && partition < MAX_PARTITION_NUM)
	part (partition)->initialize (block);
      lasterr = err;
    }
  返回 error ("write_marks");
}

整数
mtinfo_drive::erase (HANDLE mt, 整数 mode)
{
  开关 (mode)
    {
      情况 TAPE_ERASE_SHORT:
	如果 (!get_feature (TAPE_DRIVE_ERASE_SHORT))
	  mode = TAPE_ERASE_LONG;
	中断;
      情况 TAPE_ERASE_LONG:
	如果 (!get_feature (TAPE_DRIVE_ERASE_LONG))
	  mode = TAPE_ERASE_SHORT;
	中断;
    }
  TAPE_FUNC (EraseTape (mt, mode, nowait () ? TRUE : FALSE));
  part (partition)->initialize (0);
  返回 error ("erase");
}

整数
mtinfo_drive::prepare (HANDLE mt, 整数 action, 布尔类型 is_auto)
{
  BOOL dont_wait = FALSE;

  /* If an async write is still pending, wait for completion. */
  如果 (dirty == async_write_pending)
    lasterr = async_wait (mt, NULL);
  dirty = clean;
  如果 (action == TAPE_UNLOAD || action == TAPE_LOAD || action == TAPE_TENSION)
    dont_wait = nowait () ? TRUE : FALSE;
  TAPE_FUNC (PrepareTape (mt, action, dont_wait));
  /* Reset buffer after all successful preparations but lock and unlock. */
  开关 (action)
    {
      情况 TAPE_FORMAT:
      情况 TAPE_UNLOAD:
      情况 TAPE_LOAD:
	initialize (drive, 假);
	中断;
      情况 TAPE_TENSION:
	part (partition)->initialize (0);
	中断;
      情况 TAPE_LOCK:
	lock = lasterr ? lock_error : is_auto ? auto_locked : locked;
	中断;
      情况 TAPE_UNLOCK:
	lock = lasterr ? lock_error : unlocked;
	中断;
    }
  返回 error ("prepare");
}

整数
mtinfo_drive::set_compression (HANDLE mt, int32_t count)
{
  如果 (!get_feature (TAPE_DRIVE_SET_COMPRESSION))
    返回 ERROR_INVALID_PARAMETER;
  TAPE_SET_DRIVE_PARAMETERS sdp =
    {
      dp ()->ECC,
      (BOOLEAN) (count ? TRUE : FALSE),
      dp ()->DataPadding,
      dp ()->ReportSetmarks,
      dp ()->EOTWarningZoneSize
    };
  TAPE_FUNC (SetTapeParameters (mt, SET_TAPE_DRIVE_INFORMATION, &sdp));
  整数 err = lasterr;
  如果 (!err)
    dp ()->Compression = sdp.Compression;
  否则
    get_dp (mt);
  lasterr = err;
  返回 error ("set_compression");
}

整数
mtinfo_drive::set_blocksize (HANDLE mt, DWORD count)
{
  TAPE_SET_MEDIA_PARAMETERS smp = {count};
  TAPE_FUNC (SetTapeParameters (mt, SET_TAPE_MEDIA_INFORMATION, &smp));
  /* Make sure to update blocksize info! */
  返回 lasterr ? error ("set_blocksize") : get_mp (mt);
}

整数
mtinfo_drive::get_status (HANDLE mt, 结构体 mtget *get)
{
  整数 notape = 0;
  DWORD tstat;

  如果 (!get)
    返回 ERROR_INVALID_PARAMETER;

  tstat = GET_TAPE_STATUS (mt);
  DWORD mpstat = (DWORD) get_mp (mt);

  debug_printf ("GetTapeStatus: %u, get_mp: %d", tstat, mpstat);

  如果 (tstat == ERROR_NO_MEDIA_IN_DRIVE || mpstat == ERROR_NO_MEDIA_IN_DRIVE)
    notape = 1;

  memset (get, 0, 大小 *get);

  get->mt_type = MT_ISUNKNOWN;

  如果 (!notape && get_feature (TAPE_DRIVE_SET_BLOCK_SIZE))
    get->mt_dsreg = (mp ()->BlockSize << MT_ST_BLKSIZE_SHIFT)
		    & MT_ST_BLKSIZE_MASK;
  否则
    get->mt_dsreg = (dp ()->DefaultBlockSize << MT_ST_BLKSIZE_SHIFT)
		    & MT_ST_BLKSIZE_MASK;

  DWORD size = 大小 (GET_MEDIA_TYPES) + 10 * 大小 (DEVICE_MEDIA_INFO);
  空 *buf = alloca (size);
  如果 (DeviceIoControl (mt, IOCTL_STORAGE_GET_MEDIA_TYPES_EX,
		       NULL, 0, buf, size, &size, NULL)
      || GetLastError () == ERROR_MORE_DATA)
    {
      PGET_MEDIA_TYPES gmt = (PGET_MEDIA_TYPES) buf;
      循环 (DWORD i = 0; i < gmt->MediaInfoCount; ++i)
	{
	  PDEVICE_MEDIA_INFO dmi = &gmt->MediaInfo[i];
	  get->mt_type = dmi->DeviceSpecific.TapeInfo.MediaType;
#define TINFO DeviceSpecific.TapeInfo
	  如果 (dmi->TINFO.MediaCharacteristics & MEDIA_CURRENTLY_MOUNTED)
	    {
	      get->mt_type = dmi->DeviceSpecific.TapeInfo.MediaType;
	      如果 (dmi->TINFO.BusType == BusTypeScsi)
		get->mt_dsreg |=
		  (dmi->TINFO.BusSpecificData.ScsiInformation.DensityCode
		   << MT_ST_DENSITY_SHIFT)
		  & MT_ST_DENSITY_MASK;
	      中断;
	    }
#undef TINFO
	}
    }

  如果 (!notape)
    {
      get->mt_resid = (partition & 0xffff)
		      | ((mp ()->PartitionCount & 0xffff) << 16);
      get->mt_fileno = part (partition)->file;
      get->mt_blkno = part (partition)->fblock;

      如果 (get->mt_blkno != 0)
	/* nothing to do */;
      否则 如果 (get->mt_fileno == 0)
	get->mt_gstat |= GMT_BOT (-1);
      否则
	get->mt_gstat |= GMT_EOF (-1);
      如果 (part (partition)->emark >= eod_hit)
	get->mt_gstat |= GMT_EOD (-1);
      如果 (part (partition)->emark >= eom_hit)
	get->mt_gstat |= GMT_EOT (-1);

      如果 (part (partition)->smark)
	get->mt_gstat |= GMT_SM (-1);

      get->mt_gstat |= GMT_ONLINE (-1);

      如果 (mp ()->WriteProtected)
	get->mt_gstat |= GMT_WR_PROT (-1);

      get->mt_capacity = mp ()->Capacity.QuadPart;
      get->mt_remaining = mp ()->Remaining.QuadPart;
  }

  如果 (notape)
    get->mt_gstat |= GMT_DR_OPEN (-1);

  如果 (buffer_writes ())
    get->mt_gstat |= GMT_IM_REP_EN (-1);	/* TODO: Async writes */

  如果 (tstat == ERROR_DEVICE_REQUIRES_CLEANING)
    get->mt_gstat |= GMT_CLN (-1);

  /* Cygwin specials: */
  如果 (dp ()->ReportSetmarks)
    get->mt_gstat |= GMT_REP_SM (-1);
  如果 (dp ()->DataPadding)
    get->mt_gstat |= GMT_PADDING (-1);
  如果 (dp ()->ECC)
    get->mt_gstat |= GMT_HW_ECC (-1);
  如果 (dp ()->Compression)
    get->mt_gstat |= GMT_HW_COMP (-1);
  如果 (two_fm ())
    get->mt_gstat |= GMT_TWO_FM (-1);
  如果 (fast_eom ())
    get->mt_gstat |= GMT_FAST_MTEOM (-1);
  如果 (auto_lock ())
    get->mt_gstat |= GMT_AUTO_LOCK (-1);
  如果 (sysv ())
    get->mt_gstat |= GMT_SYSV (-1);
  如果 (nowait ())
    get->mt_gstat |= GMT_NOWAIT (-1);
  如果 (async_writes ())
    get->mt_gstat |= GMT_ASYNC (-1);

  get->mt_erreg = 0;				/* FIXME: No softerr counting */

  get->mt_minblksize = dp ()->MinimumBlockSize;
  get->mt_maxblksize = dp ()->MaximumBlockSize;
  get->mt_defblksize = dp ()->DefaultBlockSize;
  get->mt_featureslow = dp ()->FeaturesLow;
  get->mt_featureshigh = dp ()->FeaturesHigh;
  get->mt_eotwarningzonesize = dp ()->EOTWarningZoneSize;

  返回 0;
}

整数
mtinfo_drive::set_options (HANDLE mt, uint32_t options)
{
  uint32_t what = (options & MT_ST_OPTIONS);
  布尔类型 call_setparams = 假;
  布尔类型 set;
  TAPE_SET_DRIVE_PARAMETERS sdp =
    {
      dp ()->ECC,
      dp ()->Compression,
      dp ()->DataPadding,
      dp ()->ReportSetmarks,
      dp ()->EOTWarningZoneSize
    };

  lasterr = 0;
  开关 (what)
    {
      情况 0:
	如果 (options == 0 || options == 1)
	  {
	    buffer_writes ((options == 1));
	  }
	中断;
      情况 MT_ST_BOOLEANS:
	buffer_writes (!!(options & MT_ST_BUFFER_WRITES));
	async_writes (!!(options & MT_ST_ASYNC_WRITES));
	two_fm (!!(options & MT_ST_TWO_FM));
	fast_eom (!!(options & MT_ST_FAST_MTEOM));
	auto_lock (!!(options & MT_ST_AUTO_LOCK));
	sysv (!!(options & MT_ST_SYSV));
	nowait (!!(options & MT_ST_NOWAIT));
	如果 (get_feature (TAPE_DRIVE_SET_ECC))
	  sdp.ECC = !!(options & MT_ST_ECC);
	如果 (get_feature (TAPE_DRIVE_SET_PADDING))
	  sdp.DataPadding = !!(options & MT_ST_PADDING);
	如果 (get_feature (TAPE_DRIVE_SET_REPORT_SMKS))
	  sdp.ReportSetmarks = !!(options & MT_ST_REPORT_SM);
	如果 (sdp.ECC != dp ()->ECC || sdp.DataPadding != dp ()->DataPadding
	    || sdp.ReportSetmarks != dp ()->ReportSetmarks)
	  call_setparams = 真;
	中断;
      情况 MT_ST_SETBOOLEANS:
      情况 MT_ST_CLEARBOOLEANS:
	set = (what == MT_ST_SETBOOLEANS);
	如果 (options & MT_ST_BUFFER_WRITES)
	  buffer_writes (set);
	如果 (options & MT_ST_ASYNC_WRITES)
	  async_writes (set);
	如果 (options & MT_ST_TWO_FM)
	  two_fm (set);
	如果 (options & MT_ST_FAST_MTEOM)
	  fast_eom (set);
	如果 (options & MT_ST_AUTO_LOCK)
	  auto_lock (set);
	如果 (options & MT_ST_SYSV)
	  sysv (set);
	如果 (options & MT_ST_NOWAIT)
	  nowait (set);
	如果 (options & MT_ST_ECC)
	  sdp.ECC = set;
	如果 (options & MT_ST_PADDING)
	  sdp.DataPadding = set;
	如果 (options & MT_ST_REPORT_SM)
	  sdp.ReportSetmarks = set;
	如果 (sdp.ECC != dp ()->ECC || sdp.DataPadding != dp ()->DataPadding
	    || sdp.ReportSetmarks != dp ()->ReportSetmarks)
	  call_setparams = 真;
	中断;
      情况 MT_ST_EOT_WZ_SIZE:
	如果 (get_feature (TAPE_DRIVE_SET_EOT_WZ_SIZE))
	  {
	    sdp.EOTWarningZoneSize = (options & ~MT_ST_OPTIONS);
	    如果 (sdp.EOTWarningZoneSize != dp ()->EOTWarningZoneSize)
	      call_setparams = 真;
	  }
	中断;
    }
  如果 (call_setparams)
    {
      TAPE_FUNC (SetTapeParameters (mt, SET_TAPE_DRIVE_INFORMATION, &sdp));
      整数 err = lasterr;
      如果 (!err)
	{
	  dp ()->ECC = sdp.ECC;
	  dp ()->DataPadding = sdp.DataPadding;
	  dp ()->ReportSetmarks = sdp.ReportSetmarks;
	}
      否则
	get_dp (mt);
      lasterr = err;
    }
  返回 error ("set_options");
}

整数
mtinfo_drive::ioctl (HANDLE mt, 无符号 整数 cmd, 空 *buf)
{
  __try
    {
      如果 (cmd == MTIOCTOP)
	{
	  结构体 mtop *op = (结构体 mtop *) buf;
	  如果 (lasterr == ERROR_BUS_RESET)
	    {
	      /* If a bus reset occurs, block further access to this device
		 until the user rewinds, unloads or in any other way tries
		 to maintain a well-known tape position. */
	      如果 (op->mt_op != MTREW && op->mt_op != MTOFFL
		  && op->mt_op != MTRETEN && op->mt_op != MTERASE
		  && op->mt_op != MTSEEK && op->mt_op != MTEOM)
		返回 ERROR_BUS_RESET;
	      /* Try to maintain last lock state after bus reset. */
	      如果 (lock >= auto_locked && PrepareTape (mt, TAPE_LOCK, FALSE))
		{
		  debug_printf ("Couldn't relock drive after bus reset.");
		  lock = unlocked;
		}
	    }
	  开关 (op->mt_op)
	    {
	      情况 MTRESET:
		中断;
	      情况 MTFSF:
		set_pos (mt, TAPE_SPACE_FILEMARKS, op->mt_count, 假);
		中断;
	      情况 MTBSF:
		set_pos (mt, TAPE_SPACE_FILEMARKS, -op->mt_count, 假);
		中断;
	      情况 MTFSR:
		set_pos (mt, TAPE_SPACE_RELATIVE_BLOCKS, op->mt_count, 假);
		中断;
	      情况 MTBSR:
		set_pos (mt, TAPE_SPACE_RELATIVE_BLOCKS, -op->mt_count, 假);
		中断;
	      情况 MTWEOF:
		write_marks (mt, TAPE_FILEMARKS, op->mt_count);
		中断;
	      情况 MTREW:
		set_pos (mt, TAPE_REWIND, 0, 假);
		中断;
	      情况 MTOFFL:
	      情况 MTUNLOAD:
		prepare (mt, TAPE_UNLOAD);
		中断;
	      情况 MTNOP:
		lasterr = 0;
		中断;
	      情况 MTRETEN:
		如果 (!get_feature (TAPE_DRIVE_TENSION))
		  lasterr = ERROR_INVALID_PARAMETER;
		否则 如果 (!set_pos (mt, TAPE_REWIND, 0, 假))
		  prepare (mt, TAPE_TENSION);
		中断;
	      情况 MTBSFM:
		set_pos (mt, TAPE_SPACE_FILEMARKS, -op->mt_count, 真);
		中断;
	      情况 MTFSFM:
		set_pos (mt, TAPE_SPACE_FILEMARKS, op->mt_count, 真);
		中断;
	      情况 MTEOM:
		如果 (fast_eom () && get_feature (TAPE_DRIVE_END_OF_DATA))
		  set_pos (mt, TAPE_SPACE_END_OF_DATA, 0, 假);
		否则
		  set_pos (mt, TAPE_SPACE_FILEMARKS, 32767, 假);
		中断;
	      情况 MTERASE:
		erase (mt, TAPE_ERASE_LONG);
		中断;
	      情况 MTRAS1:
	      情况 MTRAS2:
	      情况 MTRAS3:
		lasterr = ERROR_INVALID_PARAMETER;
		中断;
	      情况 MTSETBLK:
		如果 (!get_feature (TAPE_DRIVE_SET_BLOCK_SIZE))
		  {
		    lasterr = ERROR_INVALID_PARAMETER;
		    中断;
		  }
		如果 ((DWORD) op->mt_count == mp ()->BlockSize)
		  {
		    /* Nothing has changed. */
		    lasterr = 0;
		    中断;
		  }
		如果 ((op->mt_count == 0 && !get_feature (TAPE_DRIVE_VARIABLE_BLOCK))
		    || (op->mt_count > 0
			&& ((DWORD) op->mt_count < dp ()->MinimumBlockSize
			    || (DWORD) op->mt_count > dp ()->MaximumBlockSize)))
		  {
		    lasterr = ERROR_INVALID_PARAMETER;
		    中断;
		  }
		如果 (set_blocksize (mt, op->mt_count)
		    && lasterr == ERROR_INVALID_FUNCTION)
		  lasterr = ERROR_INVALID_BLOCK_LENGTH;
		中断;
	      情况 MTSEEK:
		如果 (get_feature (TAPE_DRIVE_LOGICAL_BLK))
		  set_pos (mt, TAPE_LOGICAL_BLOCK, op->mt_count, 假);
		否则 如果 (!get_pos (mt))
		  set_pos (mt, TAPE_SPACE_RELATIVE_BLOCKS,
			   op->mt_count - block, 假);
		中断;
	      情况 MTTELL:
		如果 (!get_pos (mt))
		  op->mt_count = (整数) block;
		中断;
	      情况 MTFSS:
		set_pos (mt, TAPE_SPACE_SETMARKS, op->mt_count, 假);
		中断;
	      情况 MTBSS:
		set_pos (mt, TAPE_SPACE_SETMARKS, -op->mt_count, 假);
		中断;
	      情况 MTWSM:
		write_marks (mt, TAPE_SETMARKS, op->mt_count);
		中断;
	      情况 MTLOCK:
		prepare (mt, TAPE_LOCK);
		中断;
	      情况 MTUNLOCK:
		prepare (mt, TAPE_UNLOCK);
		中断;
	      情况 MTLOAD:
		prepare (mt, TAPE_LOAD);
		中断;
	      情况 MTCOMPRESSION:
		set_compression (mt, op->mt_count);
		中断;
	      情况 MTSETPART:
		set_partition (mt, op->mt_count);
		中断;
	      情况 MTMKPART:
		create_partitions (mt, op->mt_count);
		中断;
	      情况 MTSETDRVBUFFER:
		set_options (mt, op->mt_count);
		中断;
	      情况 MTSETDENSITY:
	      默认:
		lasterr = ERROR_INVALID_PARAMETER;
		中断;
	    }
	}
      否则 如果 (cmd == MTIOCGET)
	get_status (mt, (结构体 mtget *) buf);
      否则 如果 (cmd == MTIOCPOS && !get_pos (mt))
	((结构体 mtpos *) buf)->mt_blkno = (长整型) block;
    }
  __except (NO_ERROR)
    {
      lasterr = ERROR_NOACCESS;
    }
  __endtry
  返回 lasterr;
}

/**********************************************************************/
/* mtinfo */

空
mtinfo::initialize ()
{
  循环 (无符号 i = 0; i < MAX_DRIVE_NUM; ++i)
    drive (i)->initialize (i, 真);
}

/**********************************************************************/
/* fhandler_dev_tape */

#define mt	(cygwin_shared->mt)

#define lock(err_ret_val) if (!_lock (false)) return (err_ret_val);

内联 布尔类型
fhandler_dev_tape::_lock (布尔类型 cancelable)
{
  /* O_NONBLOCK is only valid in a read or write call.  Only those are
     cancelable. */
  DWORD timeout = cancelable && is_nonblocking () ? 0 : INFINITE;
  开关 (cygwait (mt_mtx, timeout,
		   cw_sig | cw_sig_restart | cw_cancel | cw_cancel_self))
    {
    情况 WAIT_OBJECT_0:
      返回 真;
    情况 WAIT_TIMEOUT:
      set_errno (EAGAIN);
      返回 假;
    默认:
      __seterrno ();
      返回 假;
    }
}

内联 整数
fhandler_dev_tape::unlock (整数 ret)
{
  ReleaseMutex (mt_mtx);
  返回 ret;
}

fhandler_dev_tape::fhandler_dev_tape ()
  : fhandler_dev_raw ()
{
  debug_printf ("unit: %d", dev ().get_minor ());
}

整数
fhandler_dev_tape::open (整数 flags, mode_t)
{
  整数 ret;

  如果 (driveno () >= MAX_DRIVE_NUM)
    {
      set_errno (ENOENT);
      返回 0;
    }
  如果 (!(mt_mtx = CreateMutex (&sec_all, !!(flags & O_CLOEXEC), NULL)))
    {
      __seterrno ();
      返回 0;
    }

  /* The O_SYNC flag is not supported by the tape driver.  Use the
     MT_ST_BUFFER_WRITES and MT_ST_ASYNC_WRITES flags in the drive
     settings instead.  In turn, the MT_ST_BUFFER_WRITES is translated
     into O_SYNC, which controls the FILE_WRITE_THROUGH flag in the
     NtCreateFile call in fhandler_base::open. */
  flags &= ~O_SYNC;
  如果 (!mt.drive (driveno ())->buffer_writes ())
    flags |= O_SYNC;

  ret = fhandler_dev_raw::open (flags);
  如果 (ret)
    {
      mt.drive (driveno ())->open (get_handle ());

      /* In append mode, seek to beginning of next filemark */
      如果 (flags & O_APPEND)
	mt.drive (driveno ())->set_pos (get_handle (),
					 TAPE_SPACE_FILEMARKS, 1, 真);

      如果 (!(flags & O_DIRECT))
	{
	  devbufsiz = mt.drive (driveno ())->dp ()->MaximumBlockSize;
	  devbufalign = 1;
	  devbufalloc = devbuf = 新建 字符 [devbufsiz];
	}
    }
  否则
    ReleaseMutex (mt_mtx);
  返回 ret;
}

整数
fhandler_dev_tape::close (整数 flag)
{
  整数 ret = 0;
  整数 cret = 0;

  如果 (!have_execed)
    {
      lock (-1);
      ret = mt.drive (driveno ())->close (get_handle (), is_rewind_device ());
      如果 (ret)
	__seterrno_from_win_error (ret);
      cret = fhandler_dev_raw::close ();
      unlock (0);
    }
  如果 (ov.hEvent)
    CloseHandle (ov.hEvent);
  CloseHandle (mt_mtx);
  返回 ret ? -1 : cret;
}

空
fhandler_dev_tape::raw_read (空 *ptr, size_t &ulen)
{
  字符 *buf = (字符 *) ptr;
  size_t len = ulen;
  size_t block_size;
  size_t bytes_to_read;
  size_t bytes_read = 0;
  整数 ret = 0;

  如果 (lastblk_to_read ())
    {
      lastblk_to_read (假);
      ulen = 0;
      返回;
    }
  如果 (!_lock (真))
    {
      ulen = (size_t) -1;
      返回;
    }
  block_size = mt.drive (driveno ())->mp ()->BlockSize;
  如果 (devbuf)
    {
      如果 (devbufend > devbufstart)
	{
	  bytes_to_read = MIN (len, devbufend - devbufstart);
	  debug_printf ("read %lu bytes from buffer (rest %lu)",
			bytes_to_read, devbufend - devbufstart - bytes_to_read);
	  memcpy (buf, devbuf + devbufstart, bytes_to_read);
	  len -= bytes_to_read;
	  bytes_read += bytes_to_read;
	  buf += bytes_to_read;
	  devbufstart += bytes_to_read;
	  如果 (devbufstart == devbufend)
	    devbufstart = devbufend = 0;
	  /* If a switch to variable block_size occured, just return the buffer
	     remains until the buffer is empty, then proceed with usual variable
	     block size handling (one block per read call). */
	  如果 (!block_size)
	    len = 0;
	}
      如果 (len > 0)
	{
	  如果 (!ov.hEvent
	      && !(ov.hEvent = CreateEvent (&sec_none, TRUE, FALSE, NULL)))
	    debug_printf ("Creating event failed, %E");
	  size_t block_fit = !block_size ? len : rounddown(len,  block_size);
	  如果 (block_fit)
	    {
	      debug_printf ("read %lu bytes from tape (rest %lu)",
			    block_fit, len - block_fit);
	      ret = mt.drive (driveno ())->read (get_handle (), &ov, buf,
						 block_fit);
	      如果 (ret)
		__seterrno_from_win_error (ret);
	      否则 如果 (block_fit)
		{
		  len -= block_fit;
		  bytes_read += block_fit;
		  buf += block_fit;
		  /* Only one block in each read call, please. */
		  如果 (!block_size)
		    len = 0;
		}
	      否则 {
		len = 0;
		如果 (bytes_read)
		  lastblk_to_read (真);
	      }
	    }
	  如果 (!ret && len > 0)
	    {
	      debug_printf ("read %lu bytes from tape (one block)", block_size);
	      ret = mt.drive (driveno ())->read (get_handle (), &ov, devbuf,
						 block_size);
	      如果 (ret)
		__seterrno_from_win_error (ret);
	      否则 如果 (block_size)
		{
		  devbufstart = len;
		  devbufend = block_size;
		  bytes_read += len;
		  memcpy (buf, devbuf, len);
		}
	      否则 如果 (bytes_read)
		lastblk_to_read (真);
	    }
	}
    }
  否则
    {
      如果 (!ov.hEvent
	  && !(ov.hEvent = CreateEvent (&sec_none, TRUE, FALSE, NULL)))
	debug_printf ("Creating event failed, %E");
      bytes_read = ulen;
      ret = mt.drive (driveno ())->read (get_handle (), &ov, ptr, bytes_read);
    }
  ulen = (ret ? (size_t) -1 : bytes_read);
  unlock ();
}

ssize_t
fhandler_dev_tape::raw_write (常量 空 *ptr, size_t len)
{
  如果 (!_lock (真))
    返回 -1;
  如果 (!ov.hEvent && !(ov.hEvent = CreateEvent (&sec_none, TRUE, FALSE, NULL)))
    debug_printf ("Creating event failed, %E");
  整数 ret = mt.drive (driveno ())->write (get_handle (), &ov, ptr, len);
  如果 (ret)
    __seterrno_from_win_error (ret);
  返回 unlock (ret ? -1 : (整数) len);
}

off_t
fhandler_dev_tape::lseek (off_t offset, 整数 whence)
{
#if 1
  /* On Linux lseek on tapes is a no-op.  For now, let's keep the old code
     intact but commented out, should incompatibilities arise. */
  返回 0;
#else
  结构体 mtop op;
  结构体 mtpos pos;
  DWORD block_size;
  off_t ret = ILLEGAL_SEEK;

  lock (ILLEGAL_SEEK);

  debug_printf ("lseek (%s, %D, %d)", get_name (), offset, whence);

  block_size = mt.drive (driveno ())->mp ()->BlockSize;
  如果 (block_size == 0)
    {
      set_errno (EIO);
      跳转 out;
    }

  如果 (ioctl (MTIOCPOS, &pos))
    跳转 out;

  开关 (whence)
    {
      情况 SEEK_END:
	op.mt_op = MTFSF;
	op.mt_count = 1;
	如果 (ioctl (MTIOCTOP, &op))
	  跳转 out;
	中断;
      情况 SEEK_SET:
	如果 (whence == SEEK_SET && offset < 0)
	  {
	    set_errno (EINVAL);
	    跳转 out;
	  }
	中断;
      情况 SEEK_CUR:
	中断;
      默认:
	set_errno (EINVAL);
	跳转 out;
    }

  op.mt_op = MTFSR;
  op.mt_count = offset / block_size
		- (whence == SEEK_SET ? pos.mt_blkno : 0);

  如果 (op.mt_count < 0)
    {
      op.mt_op = MTBSR;
      op.mt_count = -op.mt_count;
    }

  如果 (ioctl (MTIOCTOP, &op) || ioctl (MTIOCPOS, &pos))
    跳转 out;

  ret = pos.mt_blkno * block_size;

out:
  返回 unlock (ret);
#endif
}

整数
fhandler_dev_tape::fstat (结构体 stat *buf)
{
  整数 ret;

  如果 (driveno () >= MAX_DRIVE_NUM)
    {
      set_errno (ENOENT);
      返回 -1;
    }
  如果 (!(ret = fhandler_base::fstat (buf)))
    buf->st_blocks = 0;
  返回 ret;
}

整数
fhandler_dev_tape::dup (fhandler_base *child, 整数 flags)
{
  lock (-1);
  fhandler_dev_tape *fh = (fhandler_dev_tape *) child;
  如果 (!DuplicateHandle (GetCurrentProcess (), mt_mtx,
			GetCurrentProcess (), &fh->mt_mtx,
			0, TRUE, DUPLICATE_SAME_ACCESS))
    {
      debug_printf ("dup(%s) failed, mutex handle %p, %E",
		    get_name (), mt_mtx);
      __seterrno ();
      返回 unlock (-1);
    }
  fh->ov.hEvent = NULL;
  如果 (ov.hEvent &&
      !DuplicateHandle (GetCurrentProcess (), ov.hEvent,
			GetCurrentProcess (), &fh->ov.hEvent,
			0, TRUE, DUPLICATE_SAME_ACCESS))
    {
      debug_printf ("dup(%s) failed, event handle %p, %E",
		    get_name (), ov.hEvent);
      __seterrno ();
      返回 unlock (-1);
    }
  返回 unlock (fhandler_dev_raw::dup (child, flags));
}

空
fhandler_dev_tape::fixup_after_fork (HANDLE parent)
{
  fhandler_dev_raw::fixup_after_fork (parent);
  fork_fixup (parent, mt_mtx, "mt_mtx");
  如果 (ov.hEvent)
    fork_fixup (parent, ov.hEvent, "ov.hEvent");
}

空
fhandler_dev_tape::set_close_on_exec (布尔类型 val)
{
  fhandler_dev_raw::set_close_on_exec (val);
  set_no_inheritance (mt_mtx, val);
  如果 (ov.hEvent)
    set_no_inheritance (ov.hEvent, val);
}

整数
fhandler_dev_tape::ioctl (无符号 整数 cmd, 空 *buf)
{
  整数 ret = 0;
  lock (-1);
  如果 (cmd == MTIOCTOP || cmd == MTIOCGET || cmd == MTIOCPOS)
    {
      ret = mt.drive (driveno ())->ioctl (get_handle (), cmd, buf);
      如果 (ret)
	__seterrno_from_win_error (ret);
      返回 unlock (ret ? -1 : 0);
    }
  返回 unlock (fhandler_dev_raw::ioctl (cmd, buf));
}
