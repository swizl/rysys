/* mtinfo.h: Defininitions for the Cygwin tape driver class.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

/* Maximum number of supported partitions per drive. */
#define MAX_PARTITION_NUM	64
/* Maximum number of supported drives. */
#define MAX_DRIVE_NUM		8

/* Values for bookkeeping of the tape position relative to filemarks
   and eod/eom.  */
枚举 eom_val
{
  no_eof,
  eof_hit,
  eof,
  eod_hit,
  eod,
  eom_hit,
  eom
};

枚举 dirty_state
{
  clean,
  has_read,
  has_written,
  async_write_pending
};

枚举 lock_state
{
  unlocked,
  lock_error,
  auto_locked,
  locked
};

/* Partition specific information */
类 mtinfo_part
{
公开:
  int64_t block;	/* logical block no */
  int64_t fblock;	/* relative block no */
  int32_t file;		/* current file no */
  布尔类型 smark;		/* At setmark? */
  eom_val emark;	/* "end-of"-mark */

  空 initialize (int64_t nblock = -1);
};

类 mtinfo_drive
{
  整数 drive;
  整数 lasterr;
  int32_t partition;
  int64_t block;
  dirty_state dirty;
  lock_state lock;
  TAPE_GET_DRIVE_PARAMETERS _dp;
  TAPE_GET_MEDIA_PARAMETERS _mp;
  /* A drive is always opened exclusively by a single process, so instead
     of the OVERLAPPED structure, we just keep track of the pointer to the
     OVERLAPPED structure in the application's fhandler. */
  LPOVERLAPPED ov;
  结构体 status_flags
  {
    无符号 buffer_writes : 1;
    无符号 async_writes  : 1;
    无符号 two_fm        : 1;
    无符号 fast_eom      : 1;
    无符号 auto_lock     : 1;
    无符号 sysv          : 1;
    无符号 nowait        : 1;
  } status;
  mtinfo_part _part[MAX_PARTITION_NUM];

  内联 整数 error (常量 字符 *str)
    {
      如果 (lasterr)
	debug_printf ("%s: Win32 error %d", str, lasterr);
      返回 lasterr;
    }
  内联 布尔类型 get_feature (DWORD parm)
    {
      返回 ((parm & TAPE_DRIVE_HIGH_FEATURES)
	      ? ((_dp.FeaturesHigh & parm) != 0)
	      : ((_dp.FeaturesLow & parm) != 0));
    }
  整数 get_pos (HANDLE mt, int32_t *ppartition = NULL, int64_t *pblock = NULL);
  整数 _set_pos (HANDLE mt, 整数 mode, int64_t count, 整数 partition, BOOL dont_wait);
  整数 create_partitions (HANDLE mt, int32_t count);
  整数 set_partition (HANDLE mt, int32_t count);
  整数 write_marks (HANDLE mt, 整数 marktype, DWORD count);
  整数 erase (HANDLE mt, 整数 mode);
  整数 prepare (HANDLE mt, 整数 action, 布尔类型 is_auto = 假);
  整数 set_compression (HANDLE mt, int32_t count);
  整数 set_blocksize (HANDLE mt, DWORD count);
  整数 get_status (HANDLE mt, 结构体 mtget *get);
  整数 set_options (HANDLE mt, uint32_t options);
  整数 async_wait (HANDLE mt, DWORD *bytes_written);

公开:
  空 initialize (整数 num, 布尔类型 first_time);
  整数 get_dp (HANDLE mt);
  整数 get_mp (HANDLE mt);
  整数 open (HANDLE mt);
  整数 close (HANDLE mt, 布尔类型 rewind);
  整数 read (HANDLE mt, LPOVERLAPPED pov, 空 *ptr, size_t &ulen);
  整数 write (HANDLE mt, LPOVERLAPPED pov, 常量 空 *ptr, size_t &len);
  整数 ioctl (HANDLE mt, 无符号 整数 cmd, 空 *buf);
  整数 set_pos (HANDLE mt, 整数 mode, int64_t count, 布尔类型 sfm_func);

  IMPLEMENT_STATUS_FLAG (布尔类型, buffer_writes)
  IMPLEMENT_STATUS_FLAG (布尔类型, async_writes)
  IMPLEMENT_STATUS_FLAG (布尔类型, two_fm)
  IMPLEMENT_STATUS_FLAG (布尔类型, fast_eom)
  IMPLEMENT_STATUS_FLAG (布尔类型, auto_lock)
  IMPLEMENT_STATUS_FLAG (布尔类型, sysv)
  IMPLEMENT_STATUS_FLAG (布尔类型, nowait)

  PTAPE_GET_DRIVE_PARAMETERS dp () { 返回 &_dp; }
  PTAPE_GET_MEDIA_PARAMETERS mp () { 返回 &_mp; }
  mtinfo_part *part (整数 num) { 返回 &_part[num]; }
};

类 mtinfo
{
  mtinfo_drive _drive[MAX_DRIVE_NUM];

公开:
  空 initialize ();
  mtinfo_drive *drive (整数 num) { 返回 &_drive[num]; }
};
