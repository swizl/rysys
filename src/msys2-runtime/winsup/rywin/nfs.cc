/* nfs.cc

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include "sys/fcntl.h"
#include "nfs.h"
#include "ntdll.h"

结构体 nfs_aol_ffei_t nfs_aol_ffei = { 0, 0, 大小 (NFS_ACT_ON_LINK) - 1, 0,
				       NFS_ACT_ON_LINK };

uint32_t nfs_type_mapping[] = { 0, S_IFREG, S_IFDIR, S_IFBLK,
				S_IFCHR, S_IFLNK, S_IFSOCK, S_IFIFO };

NTSTATUS
nfs_fetch_fattr3 (HANDLE h, fattr3 *fattr_buf)
{
  结构体 {
    FILE_FULL_EA_INFORMATION ffei;
    字符 buf[大小 (NFS_V3_ATTR) + 大小 (fattr3)];
  } ffei_buf;
  结构体 {
     FILE_GET_EA_INFORMATION fgei;
     字符 buf[大小 (NFS_V3_ATTR)];
  } fgei_buf;
  NTSTATUS status;
  IO_STATUS_BLOCK io;

  fgei_buf.fgei.NextEntryOffset = 0;
  fgei_buf.fgei.EaNameLength = 大小 (NFS_V3_ATTR) - 1;
  stpcpy (fgei_buf.fgei.EaName, NFS_V3_ATTR);
  status = NtQueryEaFile (h, &io, &ffei_buf.ffei, 大小 ffei_buf, TRUE,
			  &fgei_buf.fgei, 大小 fgei_buf, NULL, TRUE);
  如果 (NT_SUCCESS (status))
    {
      fattr3 *nfs_attr = (fattr3 *) (ffei_buf.ffei.EaName
				     + ffei_buf.ffei.EaNameLength + 1);
      如果 (fattr_buf)
	memcpy (fattr_buf, nfs_attr, 大小 (fattr3));
    }
  返回 status;
}
