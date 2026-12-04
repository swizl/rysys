/* nfs.h

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#define NFS_ACT_ON_LINK "NfsActOnLink"
#define NFS_SYML_TARGET "NfsSymlinkTargetName"
#define NFS_V3_ATTR     "NfsV3Attributes"

/* NFS datastructures per RFC 1813, as returned by SFU NFS. */

枚举 ftype3 {
  NF3REG    = 1,
  NF3DIR    = 2,
  NF3BLK    = 3,
  NF3CHR    = 4,
  NF3LNK    = 5,
  NF3SOCK   = 6,
  NF3FIFO   = 7
};

#pragma pack (push, 4)
结构体 nfs_timestruc_t
{
  int32_t  tv_sec;
  uint32_t tv_nsec;
};

结构体 fattr3 {
  uint32_t type;
  uint32_t mode;
  uint32_t nlink;
  uint32_t uid;
  uint32_t gid;
  uint32_t filler1;
  uint64_t size;
  uint64_t used;
  结构体
    {
      uint32_t specdata1;
      uint32_t specdata2;
    } rdev;
  uint64_t fsid;
  uint64_t fileid;
  结构体 nfs_timestruc_t atime;
  结构体 nfs_timestruc_t mtime;
  结构体 nfs_timestruc_t ctime;
};
#pragma pack (pop)

结构体 nfs_aol_ffei_t {
  ULONG NextEntryOffset;
  UCHAR Flags;
  UCHAR EaNameLength;
  USHORT EaValueLength;
  CHAR EaName[大小 (NFS_ACT_ON_LINK)];
};
外部 结构体 nfs_aol_ffei_t nfs_aol_ffei;

外部 uint32_t nfs_type_mapping[];

外部 NTSTATUS nfs_fetch_fattr3 (HANDLE h, fattr3 *fattr_buf);
