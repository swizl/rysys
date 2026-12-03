/* fhandler/dev_disk.cc: fhandler for the /dev/disk/by-id/... symlinks.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include "path.h"
#include "fhandler.h"
#include "tls_pbuf.h"
#include <storduid.h>
#include <wctype.h>
#include <winioctl.h>

/* Replace invalid characters.  Optionally remove leading and trailing
   characters.  Return remaining string length. */
模板 <类型名 char_type, 类型名 func_type>
静态 整数
清理字符串 (char_type *s, char_type leading, char_type trailing,
		 char_type replace, func_type valid)
{
  整数 first = 0;
  如果 (leading)
    当 (s[first] == leading)
      first++;
  整数 len = -1, i;
  循环 (i = 0; s[first + i]; i++)
    {
      char_type c = s[first + i];
      如果 (c != trailing)
	len = -1;
      否则 如果 (len < 0)
	len = i;
      如果 (!valid (c))
	c = replace;
      否则 如果 (!first)
	继续;
      s[i] = c;
    }
  如果 (len < 0)
    len = i;
  s[len] = (char_type) 0;
  返回 len;
}

/* Variant for device identify strings. */
静态 整数
清理标识字符串 (字符 *s)
{
  返回 清理字符串 (s, ' ', ' ', '_', [] (字符 c) -> 布尔类型
    {
      返回 (('0' <= c && c <= '9') || c == '.' || c == '-'
	      || ('A' <= c && c <= 'Z') || ('a' <= c && c <= 'z'));
    }
  );
}

/* Variant for volume labels. */
静态 整数
清理标签字符串 (WCHAR *s)
{
  /* Linux does not skip leading spaces. */
  返回 清理字符串 (s, L'\0', L' ', L'_', [] (WCHAR c) -> 布尔类型
    {
      /* Labels may contain characters not allowed in filenames.  Also
         replace '#' to avoid that duplicate markers introduce new
	 duplicates.  Linux replaces spaces with \x20 which is not an
	 option here. */
      返回 !(c == L'/' || c == L'\\' || c == L'#');
    }
  );
}

/* Fetch storage properties and create the ID string.
   returns: 1: success, 0: device ignored, -1: IoControl error. */
静态 整数
存储属性转标识名 (HANDLE devhdl, 常量 UNICODE_STRING *upath,
		     字符 *ioctl_buf, 字符 (& name)[NAME_MAX + 1])
{
  DWORD bytes_read;
  STORAGE_PROPERTY_QUERY descquery =
    { StorageDeviceProperty, PropertyStandardQuery, { 0 } };
  如果 (!DeviceIoControl (devhdl, IOCTL_STORAGE_QUERY_PROPERTY,
			&descquery, 大小 (descquery),
			ioctl_buf, NT_MAX_PATH,
			&bytes_read, 空指针))
    {
      __seterrno_from_win_error (GetLastError ());
      debug_printf ("DeviceIoControl (%S, IOCTL_STORAGE_QUERY_PROPERTY,"
		    " {StorageDeviceProperty}): %E", upath);
      返回 -1;
    }

  常量 STORAGE_DEVICE_DESCRIPTOR *desc =
    重新解释转换<常量 STORAGE_DEVICE_DESCRIPTOR *>(ioctl_buf);
  整数 vendor_len = 0, product_len = 0, serial_len = 0;
  如果 (desc->VendorIdOffset)
    vendor_len = 清理标识字符串 (ioctl_buf + desc->VendorIdOffset);
  如果 (desc->ProductIdOffset)
    product_len = 清理标识字符串 (ioctl_buf + desc->ProductIdOffset);
  如果 (desc->SerialNumberOffset)
    serial_len = 清理标识字符串 (ioctl_buf + desc->SerialNumberOffset);

  /* Ignore drive if information is empty or too long (should not happen). */
  如果 (!((vendor_len || product_len) && (20/*bustype*/ + vendor_len + 1 +
      product_len + 1 + serial_len + 1 + 34/*hash*/ + 1 + 10/*partN*/
      < (整数) 大小 (name))))
    返回 0;

  /* Translate bus types. */
  常量 字符 *bus;
  开关 (desc->BusType)
    {
      情况 BusTypeAta:     bus = "ata-"; 中断;
      情况 BusTypeFibre:   bus = "fibre-"; 中断;
      情况 BusTypeNvme:    bus = "nvme-"; 中断;
      情况 BusTypeRAID:    bus = "raid-"; 中断;
      情况 BusTypeSas:     bus = "sas-"; 中断;
      情况 BusTypeSata:    bus = "sata-"; 中断;
      情况 BusTypeScsi:    bus = "scsi-"; 中断;
      情况 BusTypeUsb:     bus = "usb-"; 中断;
      情况 BusTypeVirtual: bus = "virtual-"; 中断;
      默认:             bus = 空指针; 中断;
    }

  /* Create "BUSTYPE-[VENDOR_]PRODUCT[_SERIAL]" string. */
  字符 * cp = name;
  如果 (bus)
    cp = stpcpy (cp, bus);
  否则
    cp += __small_sprintf (cp, "bustype%02_y-", desc->BusType);

  如果 (vendor_len)
    cp = stpcpy (cp, ioctl_buf + desc->VendorIdOffset);
  如果 (product_len)
    {
      如果 (vendor_len)
	cp = stpcpy (cp, "_");
      cp = stpcpy (cp, ioctl_buf + desc->ProductIdOffset);
    }
  如果 (serial_len)
    {
      cp = stpcpy (cp, "_");
      cp = stpcpy (cp, ioctl_buf + desc->SerialNumberOffset);
    }

  /* Add hash if information is too short (e.g. missing serial number). */
  布尔类型 add_hash = !(4 <= vendor_len + product_len && 4 <= serial_len);
  debug_printf ("%S: bustype: %02_y, add_hash: %d, id: '%s' '%s' '%s' ",
		upath, (无符号) desc->BusType, (整数) add_hash,
		(vendor_len ? ioctl_buf + desc->VendorIdOffset : ""),
		(product_len ? ioctl_buf + desc->ProductIdOffset : ""),
		(serial_len ? ioctl_buf + desc->SerialNumberOffset : ""));
  如果 (!add_hash)
    返回 1;

  /* The call below also returns the STORAGE_DEVICE_DESCRIPTOR used above.
     MSDN documentation for STORAGE_DEVICE_UNIQUE_IDENTIFIER says:
     "The device descriptor contains IDs that are extracted from non-VPD
     inquiry data."  This may mean that the serial number (part of
     SCSI/SAS VPD data) may not always be provided.  Therefore a separate
     call to retrieve STORAGE_DEVICE_DESCRIPTOR only is done above. */
  STORAGE_PROPERTY_QUERY idquery =
    { StorageDeviceUniqueIdProperty, PropertyStandardQuery, { 0 } };
  如果 (!DeviceIoControl (devhdl, IOCTL_STORAGE_QUERY_PROPERTY,
			&idquery, 大小 (idquery),
			ioctl_buf, NT_MAX_PATH,
			&bytes_read, 空指针))
    {
      __seterrno_from_win_error (GetLastError ());
      debug_printf ("DeviceIoControl (%S, IOCTL_STORAGE_QUERY_PROPERTY,"
		    " {StorageDeviceUniqueIdProperty}): %E", upath);
      返回 -1;
    }

  /* Utilize the DUID as defined by MSDN to generate a hash. */
  常量 STORAGE_DEVICE_UNIQUE_IDENTIFIER *id =
    重新解释转换<常量 STORAGE_DEVICE_UNIQUE_IDENTIFIER *>(ioctl_buf);
  debug_printf ("STORAGE_DEVICE_UNIQUE_IDENTIFIER.Size: %u", id->Size);

   __int128 hash = 0;
   循环 (ULONG i = 0; i < id->Size; i++)
      hash = ioctl_buf[i] + (hash << 6) + (hash << 16) - hash;
  __small_sprintf (cp, "_%016_Y%016_X", (无符号 长整型 长整型) (hash >> 64),
		   (无符号 长整型 长整型) hash);
  返回 1;
}

/* ("HarddiskN", PART_NUM) -> "\\\\?\\Volume{GUID}\\" */
静态 布尔类型
分区转卷路径 (常量 UNICODE_STRING *drive_uname, DWORD part_num,
		      WCHAR (& volpath)[MAX_PATH])
{
  WCHAR gpath[MAX_PATH];
  __small_swprintf (gpath, L"\\\\?\\GLOBALROOT\\Device\\%S\\Partition%u\\",
		    drive_uname, part_num);
  如果 (!GetVolumeNameForVolumeMountPointW (gpath, volpath, 大小(volpath)))
    {
      debug_printf ("GetVolumeNameForVolumeMountPointW(%W): %E", gpath);
      返回 假;
    }
  debug_printf ("%W -> %W", gpath, volpath);
  返回 真;
}

/* ("HarddiskN", PART_NUM) -> "x" */
静态 布尔类型
分区转盘符(常量 UNICODE_STRING *drive_uname, DWORD part_num,
		   WCHAR *w_buf, 字符 *name)
{
  WCHAR volpath[MAX_PATH];
  如果 (!分区转卷路径 (drive_uname, part_num, volpath))
    返回 假;

  DWORD len;
  如果 (!GetVolumePathNamesForVolumeNameW (volpath, w_buf, NT_MAX_PATH, &len))
    {
      debug_printf ("GetVolumePathNamesForVolumeNameW(%W): %E", volpath);
      返回 假;
    }
  debug_printf ("%W -> '%W'%s", volpath, w_buf,
		(w_buf[0] && wcschr (w_buf, L'\0')[1] ? ", ..." : ""));

  /* Find first "X:\\", skip if not found.
     FIXME: Support multiple drive letters. */
  WCHAR *p;
  循环 (p = w_buf; ; p = wcschr (p, L'\0') + 1)
    {
	如果 (!*p)
	  返回 假;
	如果 (L'A' <= p[0] && p[0] <= L'Z' && p[1] == L':' && p[2] == L'\\' && !p[3])
	  中断;
    }
  name[0] = (p[0] - L'A') + 'a';
  name[1] = '\0';
  返回 真;
}

/* ("HarddiskN", PART_NUM) -> "VOLUME_GUID" */
静态 布尔类型
分区转卷UUID(常量 UNICODE_STRING *drive_uname, DWORD part_num,
		     字符 *name)
{
  WCHAR volpath[MAX_PATH];
  如果 (!分区转卷路径 (drive_uname, part_num, volpath))
    返回 假;

  /* Skip if not "\\\\?\\Volume{GUID}...". */
  静态 常量 WCHAR prefix[] = L"\\\\?\\Volume{";
  常量 size_t prefix_len = 大小 (prefix) / 大小(WCHAR) - 1, uuid_len = 36;
  如果 (!(!wcsncmp (volpath, prefix, prefix_len)
      && volpath[prefix_len + uuid_len] == L'}'))
    返回 假;

  /* Extract GUID. */
  volpath[prefix_len + uuid_len] = 0;
  __small_sprintf (name, "%W", volpath + prefix_len);

  如果 (!strncmp (name + 9, "0000-0000-00", 12) && !strcmp (name + 32, "0000"))
    {
      /* MBR "GUID": Use same SERIAL-OFFSET format as in by-partuuid directory.
         SERIAL-0000-0000-009a-785634120000 -> SERIAL-123456789a00 */
      循环 (整数 i = 9, j = 30; i < 19; i += 2, j -= 2)
	{
	  如果 (j == 22) // name[j + 1] == '-'
	    j--;
	  name[i] = name[j];
	  name[i + 1] = name[j + 1];
	}
      name[21] = '\0';
    }
  返回 真;
}

/* ("HarddiskN", PART_NUM) -> "VOLUME_LABEL" or "VOLUME_SERIAL" */
静态 布尔类型
分区转标签或UUID(布尔类型 uuid, 常量 UNICODE_STRING *drive_uname,
			   DWORD part_num, 字符 *ioctl_buf, 字符 *name)
{
  WCHAR wpath[MAX_PATH];
  /* Trailing backslash is required. */
  size_t len = __small_swprintf (wpath, L"\\Device\\%S\\Partition%u\\",
				 drive_uname, part_num);
  len *= 大小 (WCHAR);
  UNICODE_STRING upath = {(USHORT) len, (USHORT) (len + 1), wpath};
  OBJECT_ATTRIBUTES attr;
  InitializeObjectAttributes (&attr, &upath, OBJ_CASE_INSENSITIVE, 空指针,
			      空指针);
  IO_STATUS_BLOCK io;
  HANDLE volhdl;
  NTSTATUS status = NtOpenFile (&volhdl, READ_CONTROL, &attr, &io,
				FILE_SHARE_VALID_FLAGS, 0);
  如果 (!NT_SUCCESS (status))
    {
      /* Fails with STATUS_UNRECOGNIZED_VOLUME (0xC000014F) if the
         partition/filesystem type is unsupported. */
      debug_printf ("NtOpenFile(%S), status %y", upath, status);
      返回 假;
    }

  /* Check for possible 64-bit NTFS serial number first. */
  DWORD bytes_read;
  常量 NTFS_VOLUME_DATA_BUFFER *nvdb =
    重新解释转换<常量 NTFS_VOLUME_DATA_BUFFER *>(ioctl_buf);
  如果 (uuid && DeviceIoControl (volhdl, FSCTL_GET_NTFS_VOLUME_DATA, 空指针, 0,
			       ioctl_buf, NT_MAX_PATH, &bytes_read, 空指针))
    {
      /* Print without any separator as on Linux. */
      __small_sprintf (name, "%016X", nvdb->VolumeSerialNumber.QuadPart);
      NtClose(volhdl);
      返回 真;
    }

  /* Get label and 32-bit serial number. */
  status = NtQueryVolumeInformationFile (volhdl, &io, ioctl_buf,
					 NT_MAX_PATH, FileFsVolumeInformation);
  NtClose(volhdl);
  如果 (!NT_SUCCESS (status))
    {
      debug_printf ("NtQueryVolumeInformationFile(%S), status %y", upath,
		    status);
      返回 假;
    }

  FILE_FS_VOLUME_INFORMATION *ffvi =
    重新解释转换<FILE_FS_VOLUME_INFORMATION *>(ioctl_buf);
  如果 (uuid)
    /* Print with separator as on Linux. */
    __small_sprintf (name, "%04x-%04x", ffvi->VolumeSerialNumber >> 16,
		     ffvi->VolumeSerialNumber & 0xffff);
  否则
    {
      /* Label is not null terminated. */
      ffvi->VolumeLabel[ffvi->VolumeLabelLength / 大小(WCHAR)] = L'\0';
      整数 len = 清理标签字符串 (ffvi->VolumeLabel);
      如果 (!len)
	返回 假;
      __small_sprintf (name, "%W", ffvi->VolumeLabel);
    }
  返回 真;
}

结构体 by_id_entry
{
  字符 name[NAME_MAX + 1];
  u_int8_t drive;
  u_int8_t part;
};

静态 整数
按标识比较名称 (常量 空 *a, 常量 空 *b)
{
  常量 by_id_entry *ap = 重新解释转换<常量 by_id_entry *>(a);
  常量 by_id_entry *bp = 重新解释转换<常量 by_id_entry *>(b);
  返回 strcmp (ap->name, bp->name);
}

静态 整数
按标识比较盘符分区 (常量 空 *a, 常量 空 *b)
{
  常量 by_id_entry *ap = 重新解释转换<常量 by_id_entry *>(a);
  常量 by_id_entry *bp = 重新解释转换<常量 by_id_entry *>(b);
  整数 cmp = strcmp (ap->name, bp->name);
  如果 (cmp)
    返回 cmp;
  cmp = ap->drive - bp->drive;
  如果 (cmp)
    返回 cmp;
  返回 ap->part - bp->part;
}

静态 by_id_entry *
按标识重分配 (by_id_entry *p, size_t n)
{
  空 *p2 = realloc (p, n * 大小 (*p));
  如果 (!p2)
    free (p);
  返回 重新解释转换<by_id_entry *>(p2);
}

静态 布尔类型
格式化分区UUID (字符 *name, 常量 PARTITION_INFORMATION_EX *pix)
{
  常量 GUID *guid;
  开关 (pix->PartitionStyle)
    {
      情况 PARTITION_STYLE_MBR: guid = &pix->Mbr.PartitionId; 中断;
      情况 PARTITION_STYLE_GPT: guid = &pix->Gpt.PartitionId; 中断;
      默认: 返回 假;
    }

  如果 (pix->PartitionStyle == PARTITION_STYLE_MBR && !guid->Data2
      && !guid->Data3 && !guid->Data4[6] && !guid->Data4[7])
      /* MBR "GUID": SERIAL-0000-0000-00NN-NNNNNNN00000
	 Byte offset in LE order -----^^^^-^^^^^^^
	 Print as: SERIAL-OFFSET */
    __small_sprintf(name,
		    "%08_x-%02_x%02_x%02_x%02_x%02_x%02_x",
		    guid->Data1, guid->Data4[5], guid->Data4[4], guid->Data4[3],
		    guid->Data4[2], guid->Data4[1], guid->Data4[0]);
  否则
    __small_sprintf(name,
		    "%08_x-%04_x-%04_x-%02_x%02_x-%02_x%02_x%02_x%02_x%02_x%02_x",
		    guid->Data1, guid->Data2, guid->Data3,
		    guid->Data4[0], guid->Data4[1], guid->Data4[2], guid->Data4[3],
		    guid->Data4[4], guid->Data4[5], guid->Data4[6], guid->Data4[7]);

   返回 真;
}

/* Create sorted name -> drive mapping table. Must be freed by caller. */
静态 整数
取按标识表 (by_id_entry * &table, fhandler_dev_disk::dev_disk_location loc)
{
  table = 空指针;

  /* Open \Device object directory. */
  宽字符 wpath[MAX_PATH] = L"\\Device";
  UNICODE_STRING upath = {14, 16, wpath};
  OBJECT_ATTRIBUTES attr;
  InitializeObjectAttributes (&attr, &upath, OBJ_CASE_INSENSITIVE, 空指针, 空指针);
  HANDLE dirhdl;
  NTSTATUS status = NtOpenDirectoryObject (&dirhdl, DIRECTORY_QUERY, &attr);
  如果 (!NT_SUCCESS (status))
    {
      debug_printf ("NtOpenDirectoryObject, status %y", status);
      __seterrno_from_nt_status (status);
      返回 -1;
    }

  /* Limit disk and partition numbers like fhandler_dev::readdir (). */
  常量 无符号 max_drive_num = 127, max_part_num = 63;

  无符号 alloc_size = 0, table_size = 0;
  tmp_pathbuf tp;
  字符 *ioctl_buf = tp.c_get ();
  字符 *ioctl_buf2 = (loc == fhandler_dev_disk::disk_by_label
		      || loc == fhandler_dev_disk::disk_by_uuid ?
		      tp.c_get () : 空指针);
  WCHAR *w_buf = (loc == fhandler_dev_disk::disk_by_drive ?
		  tp.w_get () : 空指针);
  DIRECTORY_BASIC_INFORMATION *dbi_buf =
    重新解释转换<DIRECTORY_BASIC_INFORMATION *>(tp.w_get ());

  /* Traverse \Device directory ... */
  布尔类型 errno_set = 假;
  HANDLE devhdl = 空指针;
  BOOLEAN restart = TRUE;
  布尔类型 last_run = 假;
  ULONG context = 0;
  当 (!last_run)
    {
      如果 (devhdl)
	{
	  /* Close handle from previous run. */
	  NtClose(devhdl);
	  devhdl = 空指针;
	}

      status = NtQueryDirectoryObject (dirhdl, dbi_buf, 65536, FALSE, restart,
				       &context, 空指针);
      如果 (!NT_SUCCESS (status))
	{
	  __seterrno_from_nt_status (status);
	  errno_set = 真;
	  debug_printf ("NtQueryDirectoryObject, status %y", status);
	  中断;
	}
      如果 (status != STATUS_MORE_ENTRIES)
	last_run = 真;
      restart = FALSE;
      循环 (常量 DIRECTORY_BASIC_INFORMATION *dbi = dbi_buf;
	   dbi->ObjectName.Length > 0;
	   dbi++)
	{
	  /* ... and check for a "Harddisk[0-9]*" entry. */
	  如果 (dbi->ObjectName.Length < 9 * 大小 (WCHAR)
	      || wcsncasecmp (dbi->ObjectName.Buffer, L"Harddisk", 8) != 0
	      || !iswdigit (dbi->ObjectName.Buffer[8]))
	    继续;
	  /* Got it.  Now construct the path to the entire disk, which is
	     "\\Device\\HarddiskX\\Partition0", and open the disk with
	     minimum permissions. */
	  无符号 长整型 drive_num = wcstoul (dbi->ObjectName.Buffer + 8,
					     空指针, 10);
	  如果 (drive_num > max_drive_num)
	    继续;
	  wcscpy (wpath, dbi->ObjectName.Buffer);
	  PWCHAR wpart = wpath + dbi->ObjectName.Length / 大小 (WCHAR);
	  wcpcpy (wpart, L"\\Partition0");
	  upath.Length = dbi->ObjectName.Length + 22;
	  upath.MaximumLength = upath.Length + 大小 (WCHAR);
	  InitializeObjectAttributes (&attr, &upath, OBJ_CASE_INSENSITIVE,
				      dirhdl, 空指针);
	  /* SYNCHRONIZE access is required for IOCTL_STORAGE_QUERY_PROPERTY
	     for drives behind some drivers (nvmestor.sys). */
	  IO_STATUS_BLOCK io;
	  status = NtOpenFile (&devhdl, READ_CONTROL | SYNCHRONIZE, &attr, &io,
			       FILE_SHARE_VALID_FLAGS, 0);
	  如果 (!NT_SUCCESS (status))
	    {
	      devhdl = 空指针;
	      __seterrno_from_nt_status (status);
	      errno_set = 真;
	      debug_printf ("NtOpenFile(%S), status %y", &upath, status);
	      继续;
	    }

	  /* Add table space for drive, partitions and end marker. */
	  如果 (alloc_size <= table_size + max_part_num)
	    {
	      alloc_size = table_size + max_part_num + 8;
	      table = 按标识重分配 (table, alloc_size);
	      如果 (!table)
		{
		  NtClose (devhdl);
		  NtClose (dirhdl);
		  返回 -1;
		}
	    }

	  常量 字符 *drive_name = "";
	  如果 (loc == fhandler_dev_disk::disk_by_id)
	    {
	      /* Fetch storage properties and create the ID string. */
	      整数 rc = 存储属性转标识名 (devhdl, &upath, ioctl_buf,
					    table[table_size].name);
	      如果 (rc <= 0)
		{
		  如果 (rc < 0)
		    errno_set = 真;
		  继续;
		}
	      drive_name = table[table_size].name;
	      table[table_size].drive = drive_num;
	      table[table_size].part = 0;
	      table_size++;
	    }

	  /* Fetch drive layout info to information of all partitions on disk. */
	  DWORD bytes_read;
	  如果 (!DeviceIoControl (devhdl, IOCTL_DISK_GET_DRIVE_LAYOUT_EX, 空指针, 0,
			       ioctl_buf, NT_MAX_PATH, &bytes_read, 空指针))
	    {
	      __seterrno_from_win_error (GetLastError ());
	      errno_set = 真;
	      debug_printf ("DeviceIoControl(%S, "
			    "IOCTL_DISK_GET_DRIVE_LAYOUT_EX): %E", &upath);
	      继续;
	    }

	  /* Loop over partitions. */
	  常量 DRIVE_LAYOUT_INFORMATION_EX *dlix =
	    重新解释转换<常量 DRIVE_LAYOUT_INFORMATION_EX *>(ioctl_buf);
	  循环 (DWORD i = 0; i < dlix->PartitionCount; i++)
	    {
	      常量 PARTITION_INFORMATION_EX *pix = &dlix->PartitionEntry[i];
	      DWORD part_num = pix->PartitionNumber;
	      /* A partition number of 0 denotes an extended partition or a
		 filler entry as described in
		 fhandler_dev_floppy::lock_partition.  Just skip. */
	      如果 (part_num == 0)
		继续;
	      如果 (part_num > max_part_num)
		中断;

	      字符 *name = table[table_size].name;
	      开关 (loc)
		{
		  情况 fhandler_dev_disk::disk_by_drive:
		    如果 (!分区转盘符 (&dbi->ObjectName, part_num, w_buf, name))
		      继续;
		    中断;

		  情况 fhandler_dev_disk::disk_by_id:
		    __small_sprintf (name, "%s-part%u", drive_name, part_num);
		    中断;

		  情况 fhandler_dev_disk::disk_by_label:
		    如果 (!分区转标签或UUID (假, &dbi->ObjectName,
						     part_num, ioctl_buf2, name))
		      继续;
		    中断;

		  情况 fhandler_dev_disk::disk_by_partuuid:
		    如果 (!格式化分区UUID (name, pix))
		      继续;
		    中断;

		  情况 fhandler_dev_disk::disk_by_uuid:
		    如果 (!分区转标签或UUID (真, &dbi->ObjectName,
						     part_num, ioctl_buf2, name))
		      继续;
		    中断;

		  情况 fhandler_dev_disk::disk_by_voluuid:
		    如果 (!分区转卷UUID (&dbi->ObjectName, part_num, name))
		      继续;
		    中断;

		  默认: 继续; /* Should not happen. */
		}
	      table[table_size].drive = drive_num;
	      table[table_size].part = part_num;
	      table_size++;
	    }
	}
    }
  如果 (devhdl)
    NtClose(devhdl);
  NtClose (dirhdl);

  如果 (!table_size && table)
    {
      free (table);
      table = 空指针;
    }
  如果 (!table)
    返回 (errno_set ? -1 : 0);

  /* Sort by {name, drive, part} to ensure stable sort order. */
  qsort (table, table_size, 大小 (*table), 按标识比较盘符分区);
  /* Mark duplicate names. */
  循环 (无符号 i = 0; i < table_size; i++)
    {
      无符号 j = i + 1;
      当 (j < table_size && !strcmp (table[i].name, table[j].name))
	j++;
      如果 (j == i + 1)
	继续;
      /* Duplicate(s) found, append "#N" to all entries.  This never
	 introduces new duplicates because '#' never occurs in the
	 original names. */
      debug_printf ("mark duplicates %u-%u of '%s'", i, j - 1, table[i].name);
      size_t len = strlen (table[i].name);
      循环 (无符号 k = i; k < j; k++)
	__small_sprintf (table[k].name + len, "#%u", k - i);
    }

  debug_printf ("table_size: %d", table_size);
  返回 table_size;
}

常量 字符 dev_disk[] = "/dev/disk";
常量 size_t dev_disk_len = 大小 (dev_disk) - 1;
静态 常量 字符 by_drive[] = "/by-drive";
常量 size_t by_drive_len = 大小(by_drive) - 1;

/* Keep this in sync with enum fhandler_dev_disk::dev_disk_location starting
   at disk_by_drive. */
静态 常量 字符 * 常量 by_dir_names[] {
  "/by-drive", "/by-id", "/by-label",
  "/by-partuuid", "/by-uuid", "/by-voluuid"
};
常量 size_t by_dir_names_size = 大小(by_dir_names) / 大小(by_dir_names[0]);
断言((size_t) fhandler_dev_disk::disk_by_drive + by_dir_names_size - 1
	      == (size_t) fhandler_dev_disk::disk_by_voluuid);

fhandler_dev_disk::fhandler_dev_disk ():
  fhandler_virtual (),
  loc (unknown_loc),
  loc_is_link (假),
  drive_from_id (-1),
  part_from_id (0)
{
}

空
fhandler_dev_disk::init_dev_disk ()
{
  如果 (loc != unknown_loc)
    返回;

  /* Determine location. */
  常量 字符 *path = get_name ();
  size_t dirlen = 0;
  loc = invalid_loc; // "/dev/disk/invalid"
  如果 (!path_prefix_p (dev_disk, path, dev_disk_len, 假))
    ; // should not happen
  否则 如果 (!path[dev_disk_len])
    loc = disk_dir; // "/dev/disk"
  否则
    循环 (size_t i = 0; i < by_dir_names_size; i++)
      {
	常量 字符 *dir = by_dir_names[i];
	size_t len = strlen(dir);
	如果 (path_prefix_p (dir, path + dev_disk_len, len, 假))
	  {
	    loc = (dev_disk_location) (disk_by_drive + i); // "/dev/disk/by-..."
	    dirlen = dev_disk_len + len;
	    中断;
	  }
      }

  loc_is_link = 假;
  如果 (dirlen)
    {
      如果 (!path[dirlen])
	; // "/dev/disk/by-..."
      否则 如果 (!strchr (path + dirlen + 1, '/'))
	loc_is_link = 真; // "/dev/disk/by-.../LINK"
      否则
	loc = invalid_loc; // "/dev/disk/by-.../dir/invalid"
    }

  debug_printf ("%s: loc %d, loc_is_link %d", path, (整数) loc, (整数) loc_is_link);

  /* Done if directory or invalid. */
  如果 (!loc_is_link)
    返回;

  /* Check whether "/dev/disk/by-.../LINK" exists. */
  by_id_entry *table;
  整数 table_size = 取按标识表 (table, loc);
  如果 (!table)
    {
      loc = invalid_loc;
      返回;
    }

  by_id_entry key;
  strcpy (key.name, path + dirlen + 1);
  常量 空 *found = bsearch (&key, table, table_size, 大小 (*table),
			       按标识比较名称);
  如果 (found)
    {
      /* Preserve drive and partition numbers for fillbuf (). */
      常量 by_id_entry *e = 重新解释转换<常量 by_id_entry *>(found);
      drive_from_id = e->drive;
      part_from_id = e->part;
    }
  否则
    loc = invalid_loc;
  free (table);
}

virtual_ftype_t
fhandler_dev_disk::exists ()
{
  debug_printf ("exists (%s)", get_name ());
  ensure_inited ();
  如果 (loc == invalid_loc)
    返回 virt_none;
  否则 如果 (loc_is_link)
    返回 virt_symlink;
  否则
    返回 virt_directory;
}

整数
fhandler_dev_disk::fstat (结构体 stat *buf)
{
  debug_printf ("fstat (%s)", get_name ());
  ensure_inited ();
  如果 (loc == invalid_loc)
    {
      set_errno (ENOENT);
      返回 -1;
    }

  fhandler_base::fstat (buf);
  buf->st_mode = (loc_is_link ? S_IFLNK | S_IWUSR | S_IWGRP | S_IWOTH
		  : S_IFDIR) | STD_RBITS | STD_XBITS;
  buf->st_ino = get_ino ();
  返回 0;
}

静态 内联 by_id_entry **
目录标识表 (DIR *dir)
{
  返回 重新解释转换<by_id_entry **>(&dir->__d_internal);
}

DIR *
fhandler_dev_disk::opendir (整数 fd)
{
  ensure_inited ();
  如果 (loc_is_link)
    {
      set_errno (ENOTDIR);
      返回 空指针;
    }

  by_id_entry *table = 空指针;
  如果 (loc != disk_dir)
    {
      整数 table_size = 取按标识表 (table, loc);
      如果 (table_size < 0)
	返回 空指针; /* errno is set. */
      如果 (table)
	{
	  /* Shrink to required table_size. */
	  table = 按标识重分配 (table, table_size + 1);
	  如果 (!table)
	    返回 空指针; /* Should not happen. */
	  /* Mark end of table for readdir (). */
	  table[table_size].name[0] = '\0';
	}
    }

  DIR *dir = fhandler_virtual::opendir (fd);
  如果 (!dir)
    {
      free (table);
      返回 空指针;
    }
  dir->__flags = dirent_saw_dot | dirent_saw_dot_dot;
  *目录标识表 (dir) = table;
  返回 dir;
}

整数
fhandler_dev_disk::closedir (DIR *dir)
{
  free (*目录标识表 (dir));
  返回 fhandler_virtual::closedir (dir);
}

整数
fhandler_dev_disk::readdir (DIR *dir, dirent *de)
{
  整数 res;
  如果 (dir->__d_position < 2)
    {
      de->d_name[0] = '.';
      de->d_name[1] = (dir->__d_position ? '.' : '\0');
      de->d_name[2] = '\0';
      de->d_type = DT_DIR;
      dir->__d_position++;
      res = 0;
    }
  否则 如果 (loc == disk_dir && dir->__d_position < 2 + (整数) by_dir_names_size)
    {
      strcpy (de->d_name, by_dir_names[dir->__d_position - 2] + 1);
      de->d_type = DT_DIR;
      dir->__d_position++;
      res = 0;
    }
  否则 如果 (*目录标识表 (dir))
    {
      常量 字符 *name = (*目录标识表 (dir))[dir->__d_position - 2].name;
      如果 (name[0])
	{
	  strcpy (de->d_name, name);
	  de->d_type = DT_LNK;
	  dir->__d_position++;
	  res = 0;
	}
      否则
	res = ENMFILE;
    }
  否则
    res = ENMFILE;

  syscall_printf ("%d = readdir(%p, %p) (%s)", res, dir, de,
		  (!res ? de->d_name : ""));
  返回 res;
}

整数
fhandler_dev_disk::open (整数 flags, mode_t mode)
{
  ensure_inited ();
  整数 err = 0;
  如果 (!fhandler_virtual::open (flags, mode))
    err = -1;
  /* else if (loc_is_link) {} */ /* should not happen. */
  否则 如果 (loc != invalid_loc)
    {
      如果 ((flags & (O_CREAT | O_EXCL)) == (O_CREAT | O_EXCL))
	err = EEXIST;
      否则 如果 (flags & O_WRONLY)
	err = EISDIR;
      否则
	diropen = 真;
    }
  否则
    {
      如果 (flags & O_CREAT)
	err = EROFS;
      否则
	err = ENOENT;
    }

  整数 res;
  如果 (!err)
    {
      nohandle (真);
      set_open_status ();
      res = 1;
    }
  否则
    {
      如果 (err > 0)
	set_errno (err);
      res = 0;
    }

  syscall_printf ("%d = fhandler_dev_disk::open(%y, 0%o)", res, flags, mode);
  返回 res;
}

布尔类型
fhandler_dev_disk::fill_filebuf ()
{
  debug_printf ("fill_filebuf (%s)", get_name ());
  ensure_inited ();
  如果 (!(loc_is_link && drive_from_id >= 0))
    返回 假;

  字符 buf[32];
  整数 len;
  如果 (drive_from_id + 'a' <= 'z')
    len = __small_sprintf (buf, "../../sd%c", drive_from_id + 'a');
  否则
    len = __small_sprintf (buf, "../../sd%c%c",
			   drive_from_id / ('z' - 'a' + 1) - 1 + 'a',
			   drive_from_id % ('z' - 'a' + 1) + 'a');
  如果 (part_from_id)
    __small_sprintf (buf + len, "%d", part_from_id);

  如果 (filebuf)
    cfree (filebuf);
  filebuf = cstrdup (buf);
  返回 真;
}
