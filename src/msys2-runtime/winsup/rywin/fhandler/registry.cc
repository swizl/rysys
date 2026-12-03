/* fhandler_registry.cc: fhandler for /proc/registry virtual filesystem

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

/* FIXME: Access permissions are ignored at the moment.  */

#include "winsup.h"
#include <stdlib.h>
#include "cygerrno.h"
#include "security.h"
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#include "child_info.h"

#define _LIBC
#include <dirent.h>

/* If this bit is set in __d_position then we are enumerating values,
 * else sub-keys. keeping track of where we are is horribly messy
 * the bottom 16 bits are the absolute position and the top 15 bits
 * make up the value index if we are enuerating values.
 */
静态 常量 __int32_t REG_ENUM_VALUES_MASK = 0x8000000;
静态 常量 __int32_t REG_POSITION_MASK = 0xffff;

/* These key paths are used below whenever we return key information.
   The problem is UAC virtualization when running an admin account with
   restricted rights.  In that case the subkey "Classes" in the VirtualStore
   points to the HKEY_CLASSES_ROOT key again.  If "Classes" is handled as a
   normal subdirectory, applications recursing throught the directory
   hirarchy will invariably run into an infinite recursion.  What we do here
   is to handle the "Classes" subkey as a symlink to HKEY_CLASSES_ROOT.  This
   avoids the infinite recursion, unless the application blindly follows
   symlinks pointing to directories, in which case it's their own fault. */
#define VIRT_CLASSES_KEY_PREFIX "/VirtualStore/MACHINE/SOFTWARE"
#define VIRT_CLASSES_KEY_SUFFIX "Classes"
#define VIRT_CLASSES_KEY VIRT_CLASSES_KEY_PREFIX "/" VIRT_CLASSES_KEY_SUFFIX
#define VIRT_CLASSES_LINKTGT "/proc/registry/HKEY_CLASSES_ROOT"

/* List of root keys in /proc/registry.
 * Possibly we should filter out those not relevant to the flavour of Windows
 * Cygwin is running on.
 */
静态 常量 字符 *registry_listing[] =
{
  ".",
  "..",
  "HKEY_CLASSES_ROOT",
  "HKEY_CURRENT_CONFIG",
  "HKEY_CURRENT_USER",
  "HKEY_LOCAL_MACHINE",
  "HKEY_USERS",
  "HKEY_PERFORMANCE_DATA",
  NULL
};

静态 常量 HKEY registry_keys[] =
{
  (HKEY) INVALID_HANDLE_VALUE,
  (HKEY) INVALID_HANDLE_VALUE,
  HKEY_CLASSES_ROOT,
  HKEY_CURRENT_CONFIG,
  HKEY_CURRENT_USER,
  HKEY_LOCAL_MACHINE,
  HKEY_USERS,
  HKEY_PERFORMANCE_DATA
};

静态 常量 整数 ROOT_KEY_COUNT = 大小 (registry_keys) / 大小 (HKEY);

/* Make sure to access the correct per-user HKCR and HKCU hives, even if
   the current user is only impersonated in another user's session. */
静态 HKEY
取主键句柄 (整数 idx) /* idx *must* be valid */
{
  HKEY key;

  如果 (registry_keys[idx] == HKEY_CLASSES_ROOT)
    {
      如果 (RegOpenUserClassesRoot (cygheap->user.issetuid ()
				  ? cygheap->user.imp_token () : hProcToken,
				  0, KEY_READ, &key) == ERROR_SUCCESS)
	返回 key;
    }
  否则 如果 (registry_keys[idx] == HKEY_CURRENT_USER)
    {
      如果 (RegOpenCurrentUser (KEY_READ, &key) == ERROR_SUCCESS)
	返回 key;
    }
  否则 如果 (registry_keys[idx] == HKEY_CURRENT_CONFIG)
    {
      如果 (RegOpenKeyExW (HKEY_LOCAL_MACHINE,
		       L"System\\CurrentControlSet\\Hardware Profiles\\Current",
		       0, KEY_READ, &key) == ERROR_SUCCESS)
	返回 key;
    }
  /* Unfortunately there's no way to generate a valid OS registry key for
     the other root keys.  HKEY_USERS and HKEY_LOCAL_MACHINE are file
     handles internally, HKEY_PERFORMANCE_DATA is just a bad hack and
     no registry key at all. */
  返回 registry_keys[idx];
}

/* These get added to each subdirectory in /proc/registry.
 * If we wanted to implement writing, we could maybe add a '.writable' entry or
 * suchlike.
 */
静态 常量 字符 *special_dot_files[] =
{
  ".",
  "..",
  NULL
};

静态 常量 整数 SPECIAL_DOT_FILE_COUNT =
  (大小 (special_dot_files) / 大小 (常量 字符 *)) - 1;

/* Value names for HKEY_PERFORMANCE_DATA.
 *
 * CAUTION: Never call RegQueryValueEx (HKEY_PERFORMANCE_DATA, "Add", ...).
 * It WRITES data and may destroy the perfc009.dat file.  Same applies to
 * name prefixes "Ad" and "A".
 */
静态 常量 字符 * 常量 perf_data_files[] =
{
  "@",
  "Costly",
  "Global"
};

静态 常量 整数 PERF_DATA_FILE_COUNT =
  大小 (perf_data_files) / 大小 (perf_data_files[0]);

静态 HKEY 打开键 (常量 字符 *name, REGSAM access, DWORD wow64, 布尔类型 isValue);

/* Return true if char must be encoded.
 */
静态 内联 布尔类型
需编码 (宽字符 c)
{
  返回 (iswdirsep (c) || c == L':' || c == L'%');
}

/* Encode special chars in registry key or value name.
 * Returns 0: success, -1: error.
 */
静态 整数
编码注册名 (字符 *dst, 常量 宽字符 *src, 布尔类型 add_val)
{
  整数 di = 0;
  如果 (!src[0])
    dst[di++] = '@'; // Default value.
  否则
    循环 (整数 si = 0; src[si]; si++)
      {
	宽字符 c = src[si];
	如果 (需编码 (c) ||
	    (si == 0 && ((c == L'.'
			  && (!src[1] || (src[1] == L'.' && !src[2])))
			 || (c == L'@' && !src[1]))))
	  {
	    如果 (di + 3 >= NAME_MAX + 1)
	      返回 -1;
	    __small_sprintf (dst + di, "%%%02x", c);
	    di += 3;
	  }
	否则
	  di += sys_wcstombs (dst + di, NAME_MAX + 1 - di, &c, 1);
      }

  如果 (add_val)
    {
      如果 (di + 4 >= NAME_MAX + 1)
	返回 -1;
      memcpy (dst + di, "%val", 4);
      di += 4;
    }

  dst[di] = 0;
  返回 0;
}

/* Decode special chars in registry key or value name.
 * Returns 0: success, 1: "%val" detected, -1: error.
 */
静态 整数
解码注册名 (宽字符 *wdst, 常量 字符 *src, 整数 len = -1)
{
  如果 (len < 0)
    len = strlen (src);
  字符 dst[len + 1];
  整数 res = 0;

  如果 (len > 4 && !memcmp (src + len - 4, "%val", 4))
    {
      len -= 4;
      res = 1;
    }

  整数 di = 0;
  如果 (len == 1 && src[0] == '@')
    ; // Default value.
  否则
    循环 (整数 si = 0; si < len; si++)
      {
	字符 c = src[si];
	如果 (c == '%')
	  {
	    如果 (si + 2 >= len)
	      返回 -1;
	    字符 s[] = {src[si+1], src[si+2], '\0'};
	    字符 *p;
	    c = strtoul (s, &p, 16);
	    如果 (!(需编码 ((宽字符) c) ||
		  (si == 0 && ((c == '.' && (len == 3 || (src[3] == '.' && len == 4))) ||
			       (c == '@' && len == 3)))))
	      返回 -1;
	    dst[di++] = c;
	    si += 2;
	  }
	否则
	  dst[di++] = c;
      }

  dst[di] = 0;
  sys_mbstowcs (wdst, NAME_MAX + 1, dst);
  返回 res;
}


/* Hash table to limit calls to key_exists ().
 */
类 __DIR_hash
{
公开:
  __DIR_hash ()
    {
      memset (table, 0, 大小(table));
    }

  空 set (无符号 h)
    {
      table [(h >> 3) & (HASH_SIZE - 1)] |= (1 << (h & 0x3));
    }

  布尔类型 is_set (无符号 h) 常量
    {
      返回 (table [(h >> 3) & (HASH_SIZE - 1)] & (1 << (h & 0x3))) != 0;
    }

私有:
  枚举 { HASH_SIZE = 1024 };
  无符号 字符 table[HASH_SIZE];
};

#define d_hash(d)	((__DIR_hash *) (d)->__d_internal)


/* Return true if subkey NAME exists in key PARENT.
 */
静态 布尔类型
键存在 (HKEY parent, 常量 宽字符 *name, DWORD wow64)
{
  HKEY hKey = (HKEY) INVALID_HANDLE_VALUE;
  LONG error = RegOpenKeyExW (parent, name, 0, KEY_READ | wow64, &hKey);
  如果 (error == ERROR_SUCCESS)
    RegCloseKey (hKey);

  返回 (error == ERROR_SUCCESS || error == ERROR_ACCESS_DENIED);
}

静态 size_t
宽字符转多字节 (字符 *dst, size_t len, 常量 宽字符 *src, size_t nwc)
{
  size_t siz, sum = 0;
  常量 宽字符 *nsrc;

  当 (nwc)
    {
      siz = sys_wcstombs (dst, len, src, nwc) + 1;
      sum += siz;
      如果 (dst)
	{
	  dst += siz;
	  len -= siz;
	}
      nsrc = wcschr (src, L'\0') + 1;
      如果 ((size_t) (nsrc - src) >= nwc)
	中断;
      nwc -= nsrc - src;
      src = nsrc;
      如果 (*src == L'\0')
	{
	  如果 (dst)
	    *dst++ = '\0';
	  ++sum;
	  中断;
	}
    }
  返回 sum;
}

virtual_ftype_t
fhandler_registry::exists ()
{
  virtual_ftype_t file_type = virt_none;
  整数 index = 0, pathlen;
  DWORD buf_size = NAME_MAX + 1;
  LONG error;
  宽字符 buf[buf_size];
  常量 字符 *file;
  HKEY hKey = (HKEY) INVALID_HANDLE_VALUE;

  常量 字符 *path = get_name ();
  debug_printf ("exists (%s)", path);
  path += proc_len + prefix_len + 1;
  如果 (*path)
    path++;
  否则
    {
      file_type = virt_rootdir;
      跳转 out;
    }
  pathlen = strlen (path);
  file = path + pathlen - 1;
  如果 (isdirsep (*file) && pathlen > 1)
    file--;
  当 (!isdirsep (*file))
    file--;
  file++;

  如果 (file == path)
    {
      循环 (整数 i = 0; registry_listing[i]; i++)
	如果 (path_prefix_p (registry_listing[i], path,
			   strlen (registry_listing[i]), 真))
	  {
	    file_type = virt_directory;
	    中断;
	  }
    }
  否则
    {
      宽字符 dec_file[NAME_MAX + 1];

      整数 val_only = 解码注册名 (dec_file, file);
      如果 (val_only < 0)
	跳转 out;

      如果 (!val_only)
	hKey = 打开键 (path, KEY_READ, wow64, 假);
      如果 (hKey != (HKEY) INVALID_HANDLE_VALUE)
	{
	  如果 (!strcasecmp (path + strlen (path)
			   - 大小 (VIRT_CLASSES_KEY) + 1,
			   VIRT_CLASSES_KEY))
	    file_type = virt_symlink;
	  否则
	    file_type = virt_directory;
	}
      否则
	{
	  /* Key does not exist or open failed with EACCES,
	     enumerate subkey and value names of parent key.  */
	  hKey = 打开键 (path, KEY_READ, wow64, 真);
	  如果 (hKey == (HKEY) INVALID_HANDLE_VALUE)
	    返回 virt_none;

	  如果 (hKey == HKEY_PERFORMANCE_DATA)
	    {
	      /* RegEnumValue () returns garbage for this key.
		 RegQueryValueEx () returns a PERF_DATA_BLOCK even
		 if a value does not contain any counter objects.
		 So allow access to the generic names and to
		 (blank separated) lists of counter numbers.
		 Never allow access to "Add", see above comment.  */
	      循环 (整数 i = 0; i < PERF_DATA_FILE_COUNT
			      && file_type == virt_none; i++)
		{
		  如果 (strcasematch (perf_data_files[i], file))
		    file_type = virt_file;
		}
	      如果 (file_type == virt_none && !file[strspn (file, " 0123456789")])
		file_type = virt_file;
	      跳转 out;
	    }

	  如果 (!val_only && dec_file[0])
	    {
	      当 (ERROR_SUCCESS ==
		     (error = RegEnumKeyExW (hKey, index++, buf, &buf_size,
					     NULL, NULL, NULL, NULL))
		     || (error == ERROR_MORE_DATA))
		{
		  如果 (!wcscasecmp (buf, dec_file))
		    {
		      file_type = virt_directory;
		      跳转 out;
		    }
		    buf_size = NAME_MAX + 1;
		}
	      如果 (error != ERROR_NO_MORE_ITEMS)
		{
		  seterrno_from_win_error (__FILE__, __LINE__, error);
		  跳转 out;
		}
	      index = 0;
	      buf_size = NAME_MAX + 1;
	    }

	  当 (ERROR_SUCCESS ==
		 (error = RegEnumValueW (hKey, index++, buf, &buf_size,
					 NULL, NULL, NULL, NULL))
		 || (error == ERROR_MORE_DATA))
	    {
	      如果 (!wcscasecmp (buf, dec_file))
		{
		  file_type = virt_file;
		  跳转 out;
		}
	      buf_size = NAME_MAX + 1;
	    }
	  如果 (error != ERROR_NO_MORE_ITEMS)
	    {
	      seterrno_from_win_error (__FILE__, __LINE__, error);
	      跳转 out;
	    }
	}
    }
out:
  如果 (hKey != (HKEY) INVALID_HANDLE_VALUE)
    RegCloseKey (hKey);
  返回 file_type;
}

空
fhandler_registry::set_name (path_conv &in_pc)
{
  如果 (strncasematch (in_pc.get_posix (), "/proc/registry32", 16))
    {
      wow64 = KEY_WOW64_32KEY;
      prefix_len += 2;
    }
  否则 如果 (strncasematch (in_pc.get_posix (), "/proc/registry64", 16))
    prefix_len += 2;
  fhandler_base::set_name (in_pc);
}

fhandler_registry::fhandler_registry ():
fhandler_proc ()
{
  wow64 = 0;
  prefix_len = 大小 ("registry") - 1;
}

整数
fhandler_registry::fstat (结构体 stat *buf)
{
  fhandler_base::fstat (buf);
  buf->st_mode &= ~_IFMT & NO_W;
  virtual_ftype_t file_type = exists ();
  开关 (file_type)
    {
    情况 virt_none:
      set_errno (ENOENT);
      返回 -1;
    情况 virt_symlink:
      buf->st_mode |= S_IFLNK | S_IRWXU | S_IRWXG | S_IRWXO;
      中断;
    情况 virt_directory:
      buf->st_mode |= S_IFDIR | S_IXUSR | S_IXGRP | S_IXOTH;
      中断;
    情况 virt_rootdir:
      buf->st_mode |= S_IFDIR | S_IXUSR | S_IXGRP | S_IXOTH;
      buf->st_nlink = ROOT_KEY_COUNT;
      中断;
    默认:
    情况 virt_file:
      buf->st_mode |= S_IFREG;
      buf->st_mode &= NO_X;
      中断;
    }
  如果 (file_type != virt_none && file_type != virt_rootdir)
    {
      HKEY hKey;
      常量 字符 *path = get_name () + proc_len + prefix_len + 2;
      hKey =
	打开键 (path, STANDARD_RIGHTS_READ | KEY_QUERY_VALUE, wow64,
		  virt_ftype_isfile (file_type) ? 真 : 假);

      如果 (hKey == HKEY_PERFORMANCE_DATA)
	/* RegQueryInfoKey () always returns write time 0,
	   RegQueryValueEx () does not return required buffer size.  */
	;
      否则 如果 (hKey != (HKEY) INVALID_HANDLE_VALUE)
	{
	  FILETIME ftLastWriteTime;
	  DWORD subkey_count;
	  如果 (ERROR_SUCCESS ==
	      RegQueryInfoKeyW (hKey, NULL, NULL, NULL, &subkey_count, NULL,
				NULL, NULL, NULL, NULL, NULL, &ftLastWriteTime))
	    {
	      to_timestruc_t ((PLARGE_INTEGER) &ftLastWriteTime, &buf->st_mtim);
	      buf->st_ctim = buf->st_birthtim = buf->st_mtim;
	      time_as_timestruc_t (&buf->st_atim);
	      如果 (virt_ftype_isdir (file_type))
		buf->st_nlink = subkey_count + 2;
	      否则
		{
		  整数 pathlen = strlen (path);
		  常量 字符 *value_name = path + pathlen - 1;
		  如果 (isdirsep (*value_name) && pathlen > 1)
		    value_name--;
		  当 (!isdirsep (*value_name))
		    value_name--;
		  value_name++;
		  宽字符 dec_value_name[NAME_MAX + 1];
		  DWORD dwSize = 0;
		  DWORD type;
		  如果 (解码注册名 (dec_value_name, value_name) >= 0
		      && RegQueryValueExW (hKey, dec_value_name, NULL, &type,
					   NULL, &dwSize) == ERROR_SUCCESS
		      && (type == REG_SZ || type == REG_EXPAND_SZ
			  || type == REG_MULTI_SZ || type == REG_LINK))
		    {
		      PBYTE tmpbuf = (PBYTE) malloc (dwSize);
		      如果 (!tmpbuf
			  || RegQueryValueExW (hKey, dec_value_name,
					       NULL, NULL, tmpbuf, &dwSize)
			     != ERROR_SUCCESS)
			buf->st_size = dwSize / 大小 (宽字符);
		      否则 如果 (type == REG_MULTI_SZ)
			buf->st_size = 宽字符转多字节 (NULL, 0,
						     (宽字符 *) tmpbuf,
						     dwSize / 大小 (宽字符));
		      否则
			buf->st_size = sys_wcstombs (NULL, 0,
						     (宽字符 *) tmpbuf,
						     dwSize / 大小 (宽字符))
				       + 1;
		      如果 (tmpbuf)
			free (tmpbuf);
		    }
		  否则
		    buf->st_size = dwSize;
		}
	      uid_t uid;
	      gid_t gid;
	      如果 (get_reg_attribute (hKey, buf->st_mode, &uid, &gid) == 0)
		{
		  buf->st_uid = uid;
		  buf->st_gid = gid;
		  buf->st_mode &= ~(S_IWUSR | S_IWGRP | S_IWOTH);
		  如果 (virt_ftype_isdir (file_type))
		    buf->st_mode |= S_IFDIR;
		  否则
		    buf->st_mode &= NO_X;
		}
	    }
	  RegCloseKey (hKey);
	}
      否则
	{
	  /* Here's the problem:  If we can't open the key, we don't know
	     nothing at all about the key/value.  It's only clear that
	     the current user has no read access.  At this point it's
	     rather unlikely that the user has write or execute access
	     and it's also rather unlikely that the user is the owner.
	     Therefore it's probably most safe to assume unknown ownership
	     and no permissions for nobody. */
	  buf->st_uid = ILLEGAL_UID;
	  buf->st_gid = ILLEGAL_GID;
	  buf->st_mode &= ~0777;
	}
    }
  返回 0;
}

DIR *
fhandler_registry::opendir (整数 fd)
{
  /* Skip fhandler_proc::opendir, which allocates dir->_d_handle for its
     own devilish purposes... */
  返回 fhandler_virtual::opendir (fd);
}

整数
fhandler_registry::readdir (DIR *dir, dirent *de)
{
  DWORD buf_size = NAME_MAX + 1;
  宽字符 buf[buf_size];
  常量 字符 *path = dir->__d_dirname + proc_len + 1 + prefix_len;
  LONG error;
  整数 res = ENMFILE;

  dir->__flags |= dirent_saw_dot | dirent_saw_dot_dot;
  如果 (*path == 0)
    {
      如果 (dir->__d_position >= ROOT_KEY_COUNT)
	跳转 out;
      strcpy (de->d_name, registry_listing[dir->__d_position++]);
      res = 0;
      跳转 out;
    }
  如果 (dir->__handle == INVALID_HANDLE_VALUE)
    {
      如果 (dir->__d_position != 0)
	跳转 out;
      dir->__handle = 打开键 (path + 1, KEY_READ, wow64, 假);
      如果 (dir->__handle == INVALID_HANDLE_VALUE)
	跳转 out;
      dir->__d_internal = (uintptr_t) 新建 __DIR_hash ();
    }
  如果 (dir->__d_position < SPECIAL_DOT_FILE_COUNT)
    {
      strcpy (de->d_name, special_dot_files[dir->__d_position++]);
      res = 0;
      跳转 out;
    }
  如果 ((HKEY) dir->__handle == HKEY_PERFORMANCE_DATA)
    {
      /* RegEnumValue () returns garbage for this key,
	 simulate only a minimal listing of the generic names.  */
      如果 (dir->__d_position >= SPECIAL_DOT_FILE_COUNT + PERF_DATA_FILE_COUNT)
	跳转 out;
      strcpy (de->d_name, perf_data_files[dir->__d_position - SPECIAL_DOT_FILE_COUNT]);
      dir->__d_position++;
      res = 0;
      跳转 out;
    }

retry:
  如果 (dir->__d_position & REG_ENUM_VALUES_MASK)
    /* For the moment, the type of key is ignored here. when write access is added,
     * maybe add an extension for the type of each value?
     */
    error = RegEnumValueW ((HKEY) dir->__handle,
			   (dir->__d_position & ~REG_ENUM_VALUES_MASK) >> 16,
			   buf, &buf_size, NULL, NULL, NULL, NULL);
  否则
    error =
      RegEnumKeyExW ((HKEY) dir->__handle, dir->__d_position -
		     SPECIAL_DOT_FILE_COUNT, buf, &buf_size,
		     NULL, NULL, NULL, NULL);
  如果 (error == ERROR_NO_MORE_ITEMS
      && (dir->__d_position & REG_ENUM_VALUES_MASK) == 0)
    {
      /* If we're finished with sub-keys, start on values under this key.  */
      dir->__d_position |= REG_ENUM_VALUES_MASK;
      buf_size = NAME_MAX + 1;
      跳转 retry;
    }
  如果 (error != ERROR_SUCCESS && error != ERROR_MORE_DATA)
    {
      删除 d_hash (dir);
      RegCloseKey ((HKEY) dir->__handle);
      dir->__handle = INVALID_HANDLE_VALUE;
      如果 (error != ERROR_NO_MORE_ITEMS)
	seterrno_from_win_error (__FILE__, __LINE__, error);
      跳转 out;
    }

  /* We get here if `buf' contains valid data.  */
  dir->__d_position++;
  如果 (dir->__d_position & REG_ENUM_VALUES_MASK)
    dir->__d_position += 0x10000;

  {
    /* Append "%val" if value name is identical to a previous key name.  */
    无符号 h = hash_path_name (1, buf);
    布尔类型 add_val = 假;
    如果 (! (dir->__d_position & REG_ENUM_VALUES_MASK))
      d_hash (dir)->set (h);
    否则 如果 (d_hash (dir)->is_set (h)
	     && 键存在 ((HKEY) dir->__handle, buf, wow64))
      add_val = 真;

    如果 (编码注册名 (de->d_name, buf, add_val))
      {
	buf_size = NAME_MAX + 1;
	跳转 retry;
      }
  }

  如果 (dir->__d_position & REG_ENUM_VALUES_MASK)
    de->d_type = DT_REG;
  否则 如果 (!strcasecmp (de->d_name, "Classes")
	   && !strcasecmp (path + strlen (path)
			   - 大小 (VIRT_CLASSES_KEY_PREFIX) + 1,
			   VIRT_CLASSES_KEY_PREFIX))
    de->d_type = DT_LNK;
  否则
    de->d_type = DT_DIR;

  res = 0;
out:
  syscall_printf ("%d = readdir(%p, %p)", res, dir, de);
  返回 res;
}

长整型
fhandler_registry::telldir (DIR * dir)
{
  返回 dir->__d_position & REG_POSITION_MASK;
}

空
fhandler_registry::seekdir (DIR * dir, 长整型 loc)
{
  /* Unfortunately cannot simply set __d_position due to transition from sub-keys to
   * values.
   */
  rewinddir (dir);
  当 (loc > (dir->__d_position & REG_POSITION_MASK))
    如果 (readdir (dir, dir->__d_dirent))
      中断;
}

空
fhandler_registry::rewinddir (DIR * dir)
{
  如果 (dir->__handle != INVALID_HANDLE_VALUE)
    {
      删除 d_hash (dir);
      RegCloseKey ((HKEY) dir->__handle);
      dir->__handle = INVALID_HANDLE_VALUE;
    }
  dir->__d_position = 0;
  dir->__flags = dirent_saw_dot | dirent_saw_dot_dot;
}

整数
fhandler_registry::closedir (DIR * dir)
{
  整数 res = 0;
  如果 (dir->__handle != INVALID_HANDLE_VALUE)
    {
      删除 d_hash (dir);
      如果 (RegCloseKey ((HKEY) dir->__handle) != ERROR_SUCCESS)
	{
	  __seterrno ();
	  res = -1;
	}
    }
  syscall_printf ("%d = closedir(%p)", res, dir);
  返回 0;
}

整数
fhandler_registry::open (整数 flags, mode_t mode)
{
  整数 pathlen;
  常量 字符 *file;
  HKEY handle = (HKEY) INVALID_HANDLE_VALUE;

  整数 res = fhandler_virtual::open (flags, mode);
  如果 (!res)
    跳转 out;

  常量 字符 *path;
  path = get_name () + proc_len + 1 + prefix_len;
  如果 (!*path)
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
	  /* Marking as nohandle allows to call dup. */
	  nohandle (真);
	  跳转 success;
	}
    }
  path++;
  pathlen = strlen (path);
  file = path + pathlen - 1;
  如果 (isdirsep (*file) && pathlen > 1)
    file--;
  当 (!isdirsep (*file))
    file--;
  file++;

  如果 (file == path)
    {
      循环 (整数 i = 0; registry_listing[i]; i++)
	如果 (path_prefix_p (registry_listing[i], path,
			   strlen (registry_listing[i]), 真))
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
		set_handle (取主键句柄 (i));
		/* Marking as nohandle allows to call dup on pseudo registry
		   handles. */
		如果 (get_handle () >= HKEY_CLASSES_ROOT)
		  nohandle (真);
		diropen = 真;
		跳转 success;
	      }
	  }

      如果 (flags & O_CREAT)
	{
	  set_errno (EROFS);
	  res = 0;
	}
      否则
	{
	  set_errno (ENOENT);
	  res = 0;
	}
      跳转 out;
    }

  如果 (flags & O_WRONLY)
    {
      set_errno (EROFS);
      res = 0;
      跳转 out;
    }
  否则
    {
      宽字符 dec_file[NAME_MAX + 1];
      整数 val_only = 解码注册名 (dec_file, file);
      如果 (val_only < 0)
	{
	  set_errno (EINVAL);
	  res = 0;
	  跳转 out;
	}

      如果 (!val_only)
	handle = 打开键 (path, KEY_READ, wow64, 假);
      如果 (handle == (HKEY) INVALID_HANDLE_VALUE)
	{
	  如果 (val_only || get_errno () != EACCES)
	    handle = 打开键 (path, KEY_READ, wow64, 真);
	  如果 (handle == (HKEY) INVALID_HANDLE_VALUE)
	    {
	      res = 0;
	      跳转 out;
	    }
	}
      否则
	diropen = 真;

      set_handle (handle);
      set_close_on_exec (!!(flags & O_CLOEXEC));
      value_name = cwcsdup (dec_file);

      如果 (!diropen && !fill_filebuf ())
	{
	  RegCloseKey (handle);
	  res = 0;
	  跳转 out;
	}

      如果 (flags & O_APPEND)
	position = filesize;
      否则
	position = 0;
  }

success:
  res = 1;
  set_flags ((flags & ~O_TEXT) | O_BINARY);
  set_open_status ();
out:
  syscall_printf ("%d = fhandler_registry::open(%p, 0%o)", res, flags, mode);
  返回 res;
}

整数
fhandler_registry::close (整数 flag)
{
  整数 res = fhandler_virtual::close ();
  如果 (res != 0)
    返回 res;
  HKEY handle = (HKEY) get_handle ();
  如果 (handle != (HKEY) INVALID_HANDLE_VALUE && handle < HKEY_CLASSES_ROOT)
    {
      如果 (RegCloseKey (handle) != ERROR_SUCCESS)
	{
	  __seterrno ();
	  res = -1;
	}
    }
  如果 (!have_execed && value_name)
    {
      cfree (value_name);
      value_name = NULL;
    }
  返回 res;
}

布尔类型
fhandler_registry::fill_filebuf ()
{
  DWORD type, size;
  LONG error;
  HKEY handle = (HKEY) get_handle ();
  size_t bufalloc;

  如果 (handle != HKEY_PERFORMANCE_DATA)
    {
      error = RegQueryValueExW (handle, value_name, NULL, &type, NULL, &size);
      如果 (error != ERROR_SUCCESS)
	{
	  如果 (error == ERROR_INVALID_HANDLE
	      && !strcasecmp (get_name () + strlen (get_name ())
			      - 大小 (VIRT_CLASSES_KEY) + 1,
			      VIRT_CLASSES_KEY))
	    {
	      filesize = 大小 (VIRT_CLASSES_LINKTGT);
	      filebuf = (字符 *) cmalloc_abort (HEAP_BUF, filesize);
	      strcpy (filebuf, VIRT_CLASSES_LINKTGT);
	      返回 真;
	    }
	  如果 (error != ERROR_FILE_NOT_FOUND)
	    {
	      seterrno_from_win_error (__FILE__, __LINE__, error);
	      返回 假;
	    }
	  跳转 value_not_found;
	}
      PBYTE tmpbuf = (PBYTE) cmalloc_abort (HEAP_BUF, size);
      error =
	RegQueryValueExW (handle, value_name, NULL, NULL, tmpbuf, &size);
      如果 (error != ERROR_SUCCESS)
	{
	  seterrno_from_win_error (__FILE__, __LINE__, error);
	  返回 真;
	}
      如果 (type == REG_SZ || type == REG_EXPAND_SZ || type == REG_LINK)
	bufalloc = sys_wcstombs (NULL, 0, (宽字符 *) tmpbuf,
				 size / 大小 (宽字符)) + 1;
      否则 如果 (type == REG_MULTI_SZ)
	bufalloc = 宽字符转多字节 (NULL, 0, (宽字符 *) tmpbuf,
				   size / 大小 (宽字符));
      否则
	bufalloc = size;
      filebuf = (字符 *) cmalloc_abort (HEAP_BUF, bufalloc);
      如果 (type == REG_SZ || type == REG_EXPAND_SZ || type == REG_LINK)
	sys_wcstombs (filebuf, bufalloc, (宽字符 *) tmpbuf,
		      size / 大小 (宽字符));
      否则 如果 (type == REG_MULTI_SZ)
	宽字符转多字节 (filebuf, bufalloc, (宽字符 *) tmpbuf,
			size / 大小 (宽字符));
      否则
	memcpy (filebuf, tmpbuf, bufalloc);
      filesize = bufalloc;
    }
  否则
    {
      bufalloc = 0;
      做
	{
	  bufalloc += 16 * 1024;
	  filebuf = (字符 *) crealloc_abort (filebuf, bufalloc);
	  size = bufalloc;
	  error = RegQueryValueExW (handle, value_name, NULL, &type,
				    (PBYTE) filebuf, &size);
	  如果 (error != ERROR_SUCCESS && error != ERROR_MORE_DATA)
	    {
	      seterrno_from_win_error (__FILE__, __LINE__, error);
	      返回 假;
	    }
	}
      当 (error == ERROR_MORE_DATA);
      filesize = size;
      /* RegQueryValueEx () opens HKEY_PERFORMANCE_DATA.  */
      RegCloseKey (handle);
    }
  返回 真;
value_not_found:
  DWORD buf_size = NAME_MAX + 1;
  宽字符 buf[buf_size];
  整数 index = 0;
  当 (ERROR_SUCCESS ==
	 (error = RegEnumKeyExW (handle, index++, buf, &buf_size, NULL, NULL,
				 NULL, NULL)) || (error == ERROR_MORE_DATA))
    {
      如果 (!wcscasecmp (buf, value_name))
	{
	  set_errno (EISDIR);
	  返回 假;
	}
      buf_size = NAME_MAX + 1;
    }
  如果 (error != ERROR_NO_MORE_ITEMS)
    {
      seterrno_from_win_error (__FILE__, __LINE__, error);
      返回 假;
    }
  set_errno (ENOENT);
  返回 假;
}

/* Auxillary member function to open registry keys.  */
静态 HKEY
打开键 (常量 字符 *name, REGSAM access, DWORD wow64, 布尔类型 isValue)
{
  HKEY hKey = (HKEY) INVALID_HANDLE_VALUE;
  HKEY hParentKey = (HKEY) INVALID_HANDLE_VALUE;
  布尔类型 parentOpened = 假;
  宽字符 component[NAME_MAX + 1];

  当 (*name)
    {
      常量 字符 *anchor = name;
      当 (*name && !isdirsep (*name))
	name++;
      整数 val_only = 解码注册名 (component, anchor, name - anchor);
      如果 (val_only < 0)
	{
	  set_errno (EINVAL);
	  如果 (parentOpened)
	    RegCloseKey (hParentKey);
	  hKey = (HKEY) INVALID_HANDLE_VALUE;
	  中断;
	}
      如果 (*name)
	name++;
      如果 (*name == 0 && isValue == 真)
	中断;

      如果 (val_only || !component[0] || hKey == HKEY_PERFORMANCE_DATA)
	{
	  set_errno (ENOENT);
	  如果 (parentOpened)
	    RegCloseKey (hParentKey);
	  hKey = (HKEY) INVALID_HANDLE_VALUE;
	  中断;
	}

      如果 (hParentKey != (HKEY) INVALID_HANDLE_VALUE)
	{
	  REGSAM effective_access = KEY_READ;
	  如果 ((strchr (name, '/') == NULL && isValue == 真) || *name == 0)
	    effective_access = access;
	  LONG error = RegOpenKeyExW (hParentKey, component, 0,
				      effective_access | wow64, &hKey);
	  如果 (error == ERROR_ACCESS_DENIED) /* Try opening with backup intent */
	    error = RegCreateKeyExW (hParentKey, component, 0, NULL,
				     REG_OPTION_BACKUP_RESTORE,
				     effective_access | wow64, NULL,
				     &hKey, NULL);
	  如果 (parentOpened)
	    RegCloseKey (hParentKey);
	  如果 (error != ERROR_SUCCESS)
	    {
	      hKey = (HKEY) INVALID_HANDLE_VALUE;
	      seterrno_from_win_error (__FILE__, __LINE__, error);
	      返回 hKey;
	    }
	  hParentKey = hKey;
	  parentOpened = 真;
	}
      否则
	{
	  循环 (整数 i = 0; registry_listing[i]; i++)
	    如果 (strncasematch (anchor, registry_listing[i], name - anchor - 1))
	      hKey = 取主键句柄 (i);
	  如果 (hKey == (HKEY) INVALID_HANDLE_VALUE)
	    返回 hKey;
	  hParentKey = hKey;
	}
    }
  返回 hKey;
}

整数
fhandler_registry::dup (fhandler_base *child, 整数 flags)
{
  debug_printf ("here");
  fhandler_registry *fhs = (fhandler_registry *) child;

  整数 ret = fhandler_virtual::dup (fhs, flags);
  /* Pseudo registry handles can't be duplicated using DuplicateHandle.
     Therefore those fhandlers are marked with the nohandle flag.  This
     allows fhandler_base::dup to succeed as usual for nohandle fhandlers.
     Here we just have to fix up by copying the pseudo handle value. */
  如果 ((HKEY) get_handle () >= HKEY_CLASSES_ROOT)
    fhs->set_handle (get_handle ());
  如果 (value_name)
    fhs->value_name = cwcsdup (value_name);
  返回 ret;
}
