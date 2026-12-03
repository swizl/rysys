/* path.cc

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

/* The purpose of this file is to hide all the details about accessing
   Cygwin's mount table, shortcuts, etc.  If the format or location of
   the mount table, or the shortcut format changes, this is the file to
   change to match it. */

#define str(a) #a
#define scat(a,b) str(a##b)
#include <windows.h>
#include <lmcons.h>
#include <stdio.h>
#include <stdlib.h>
#include <malloc.h>
#include <wchar.h>
#include "path.h"
#include <rywin/version.h>
#include <rywin/bits.h>
#include <sys/mount.h>
#define _NOMNTENT_MACROS
#include <mntent.h>
#ifdef FSTAB_ONLY
#include <sys/cygwin.h>
#endif

#ifndef FSTAB_ONLY
/* Used when treating / and \ as equivalent. */
#define isslash(ch) \
  ({ \
      char __c = (ch); \
      ((__c) == '/' || (__c) == '\\'); \
   })


静态 常量 GUID GUID_shortcut =
  {0x00021401L, 0, 0, {0xc0, 0, 0, 0, 0, 0, 0, 0x46}};

枚举 {
  WSH_FLAG_IDLIST = 0x01,	/* Contains an ITEMIDLIST. */
  WSH_FLAG_FILE = 0x02,		/* Contains a file locator element. */
  WSH_FLAG_DESC = 0x04,		/* Contains a description. */
  WSH_FLAG_RELPATH = 0x08,	/* Contains a relative path. */
  WSH_FLAG_WD = 0x10,		/* Contains a working dir. */
  WSH_FLAG_CMDLINE = 0x20,	/* Contains command line args. */
  WSH_FLAG_ICON = 0x40		/* Contains a custom icon. */
};

结构体 win_shortcut_hdr
  {
    DWORD size;		/* Header size in bytes.  Must contain 0x4c. */
    GUID magic;		/* GUID of shortcut files. */
    DWORD flags;	/* Content flags.  See above. */

    /* The next fields from attr to icon_no are always set to 0 in Cygwin
       and U/Win shortcuts. */
    DWORD attr;	/* Target file attributes. */
    FILETIME ctime;	/* These filetime items are never touched by the */
    FILETIME mtime;	/* system, apparently. Values don't matter. */
    FILETIME atime;
    DWORD filesize;	/* Target filesize. */
    DWORD icon_no;	/* Icon number. */

    DWORD run;		/* Values defined in winuser.h. Use SW_NORMAL. */
    DWORD hotkey;	/* Hotkey value. Set to 0.  */
    DWORD dummy[2];	/* Future extension probably. Always 0. */
  };

静态 布尔类型
比较快捷方式头 (win_shortcut_hdr *file_header)
{
  /* A Cygwin or U/Win shortcut only contains a description and a relpath.
     Cygwin shortcuts also might contain an ITEMIDLIST. The run type is
     always set to SW_NORMAL. */
  返回 file_header->size == 大小 (win_shortcut_hdr)
      && !memcmp (&file_header->magic, &GUID_shortcut, 大小 GUID_shortcut)
      && (file_header->flags & ~WSH_FLAG_IDLIST)
	 == (WSH_FLAG_DESC | WSH_FLAG_RELPATH)
      && file_header->run == SW_NORMAL;
}

整数
取字 (HANDLE fh, 整数 offset)
{
  无符号 短整型 rv;
  无符号 r;

  SetLastError(NO_ERROR);
  如果 (SetFilePointer (fh, offset, 0, FILE_BEGIN) == INVALID_SET_FILE_POINTER
      && GetLastError () != NO_ERROR)
    返回 -1;

  如果 (!ReadFile (fh, &rv, 2, (DWORD *) &r, 0))
    返回 -1;

  返回 rv;
}

/*
 * Check the value of GetLastError() to find out whether there was an error.
 */
整数
取双字 (HANDLE fh, 整数 offset)
{
  整数 rv;
  无符号 r;

  SetLastError(NO_ERROR);
  如果 (SetFilePointer (fh, offset, 0, FILE_BEGIN) == INVALID_SET_FILE_POINTER
      && GetLastError () != NO_ERROR)
    返回 -1;

  如果 (!ReadFile (fh, &rv, 4, (DWORD *) &r, 0))
    返回 -1;

  返回 rv;
}

#define EXE_MAGIC ((int)*(unsigned short *)"MZ")
#define SHORTCUT_MAGIC ((int)*(unsigned short *)"L\0")
#define SYMLINK_COOKIE "!<symlink>"
#define SYMLINK_MAGIC ((int)*(unsigned short *)SYMLINK_COOKIE)

布尔类型
是可执行文件 (HANDLE fh)
{
  整数 magic = 取字 (fh, 0x0);
  返回 magic == EXE_MAGIC;
}

布尔类型
是符号链接 (HANDLE fh)
{
  布尔类型 ret = 假;
  整数 magic = 取字 (fh, 0x0);
  如果 (magic != SHORTCUT_MAGIC && magic != SYMLINK_MAGIC)
    跳转 out;
  DWORD got;
  BY_HANDLE_FILE_INFORMATION local;
  如果 (!GetFileInformationByHandle (fh, &local))
    返回 假;
  如果 (magic == SHORTCUT_MAGIC)
    {
      DWORD size;
      如果 (!(local.dwFileAttributes & FILE_ATTRIBUTE_READONLY))
	跳转 out; /* Not a Cygwin symlink. */
      如果 ((size = GetFileSize (fh, NULL)) > 8192)
	跳转 out; /* Not a Cygwin symlink. */
      字符 buf[size];
      SetFilePointer (fh, 0, 0, FILE_BEGIN);
      如果 (!ReadFile (fh, buf, size, &got, 0))
	跳转 out;
      如果 (got != size || !比较快捷方式头 ((win_shortcut_hdr *) buf))
	跳转 out; /* Not a Cygwin symlink. */
      /* TODO: check for invalid path contents
	 (see symlink_info::check() in ../cygwin/path.cc) */
    }
  否则 /* magic == SYMLINK_MAGIC */
    {
      如果 (!(local.dwFileAttributes & FILE_ATTRIBUTE_SYSTEM))
	跳转 out; /* Not a Cygwin symlink. */
      字符 buf[大小 (SYMLINK_COOKIE) - 1];
      SetFilePointer (fh, 0, 0, FILE_BEGIN);
      如果 (!ReadFile (fh, buf, 大小 (buf), &got, 0))
	跳转 out;
      如果 (got != 大小 (buf) ||
	  memcmp (buf, SYMLINK_COOKIE, 大小 (buf)) != 0)
	跳转 out; /* Not a Cygwin symlink. */
    }
  ret = 真;
out:
  SetFilePointer (fh, 0, 0, FILE_BEGIN);
  返回 ret;
}

/* Assumes is_symlink(fh) is true */
布尔类型
readlink (HANDLE fh, 字符 *path, size_t maxlen)
{
  DWORD rv;
  字符 *buf, *cp;
  无符号 短整型 len;
  win_shortcut_hdr *file_header;
  BY_HANDLE_FILE_INFORMATION fi;

  如果 (!GetFileInformationByHandle (fh, &fi)
      || fi.nFileSizeHigh != 0
      || fi.nFileSizeLow > 4 * 65536)
    返回 假;

  buf = (字符 *) alloca (fi.nFileSizeLow + 1);
  file_header = (win_shortcut_hdr *) buf;

  如果 (!ReadFile (fh, buf, fi.nFileSizeLow, &rv, NULL)
      || rv != fi.nFileSizeLow)
    返回 假;

  如果 (fi.nFileSizeLow > 大小 (file_header)
      && 比较快捷方式头 (file_header))
    {
      cp = buf + 大小 (win_shortcut_hdr);
      如果 (file_header->flags & WSH_FLAG_IDLIST) /* Skip ITEMIDLIST */
	cp += *(无符号 短整型 *) cp + 2;
      如果 (!(len = *(无符号 短整型 *) cp))
	返回 假;
      cp += 2;
      /* Has appended full path?  If so, use it instead of description. */
      无符号 短整型 relpath_len = *(无符号 短整型 *) (cp + len);
      如果 (cp + len + 2 + relpath_len < buf + fi.nFileSizeLow)
	{
	  cp += len + 2 + relpath_len;
	  len = *(无符号 短整型 *) cp;
	  cp += 2;
	}
      如果 (*(PWCHAR) cp == 0xfeff)	/* BOM */
	{
	  size_t wlen = wcstombs (NULL, (宽字符 *) (cp + 2), 0);
	  如果 (wlen == (size_t) -1 || wlen + 1 > maxlen)
	    返回 假;
	  wcstombs (path, (宽字符 *) (cp + 2), wlen + 1);
	}
      否则 如果 ((size_t) (len + 1) > maxlen)
	返回 假;
      否则
	memcpy (path, cp, len);
      path[len] = '\0';
      返回 真;
    }
  否则 如果 (strncmp (buf, SYMLINK_COOKIE, strlen (SYMLINK_COOKIE)) == 0
	   && buf[fi.nFileSizeLow - 1] == '\0')
    {
      cp = buf + strlen (SYMLINK_COOKIE);
      如果 (*(PWCHAR) cp == 0xfeff)	/* BOM */
	{
	  size_t wlen = wcstombs (NULL, (宽字符 *) (cp + 2), 0);
	  如果 (wlen == (size_t) -1 || wlen + 1 > maxlen)
	    返回 假;
	  wcstombs (path, (宽字符 *) (cp + 2), wlen + 1);
	}
      否则 如果 (fi.nFileSizeLow - strlen (SYMLINK_COOKIE) > maxlen)
	返回 假;
      否则
	strcpy (path, cp);
      返回 真;
    }
  否则
    返回 假;
}
#endif /* !FSTAB_ONLY */

mnt_t mount_table[255];
整数 max_mount_entry;

内联 空
反转斜杠 (字符* name)
{
  当 ((name = strchr (name, '/')) != NULL)
    *name++ = '\\';
}

内联 字符 *
跳过空白 (字符 *in)
{
  当 (*in == ' ' || *in == '\t')
    ++in;
  返回 in;
}

内联 字符 *
找空白 (字符 *in)
{
  当 (*in && *in != ' ' && *in != '\t')
    ++in;
  返回 in;
}

内联 字符 *
转换fstab空格 (字符 *field)
{
  字符 *sp = field;
  当 ((sp = strstr (sp, "\\040")) != NULL)
    {
      *sp++ = ' ';
      memmove (sp, sp + 3, strlen (sp + 3) + 1);
    }
  返回 field;
}

#ifndef FSTAB_ONLY
静态 结构体 opt
{
  常量 字符 *name;
  无符号 val;
  布尔类型 clear;
} oopts[] =
{
  {"acl", MOUNT_NOACL, 1},
  {"auto", 0, 0},
  {"binary", MOUNT_TEXT, 1},
  {"cygexec", MOUNT_CYGWIN_EXEC, 0},
  {"dos", MOUNT_DOS, 0},
  {"exec", MOUNT_EXEC, 0},
  {"ihash", MOUNT_IHASH, 0},
  {"noacl", MOUNT_NOACL, 0},
  {"nosuid", 0, 0},
  {"notexec", MOUNT_NOTEXEC, 0},
  {"nouser", MOUNT_SYSTEM, 0},
  {"override", MOUNT_OVERRIDE, 0},
  {"posix=0", MOUNT_NOPOSIX, 0},
  {"posix=1", MOUNT_NOPOSIX, 1},
  {"text", MOUNT_TEXT, 0},
  {"user", MOUNT_SYSTEM, 1}
};

静态 布尔类型
读取标志 (字符 *options, 无符号 &flags)
{
  当 (*options)
    {
      字符 *p = strchr (options, ',');
      如果 (p)
	*p++ = '\0';
      否则
	p = strchr (options, '\0');

      循环 (opt *o = oopts;
	   o < (oopts + (大小 (oopts) / 大小 (oopts[0])));
	   o++)
	如果 (strcmp (options, o->name) == 0)
	  {
	    如果 (o->clear)
	      flags &= ~o->val;
	    否则
	      flags |= o->val;
	    跳转 gotit;
	  }
      返回 假;

    gotit:
      options = p;
    }
  返回 真;
}
#endif

布尔类型
解析fstab行 (mnt_t *m, 字符 *line, 布尔类型 user)
{
  字符 *native_path, *posix_path, *fs_type;

  /* First field: Native path. */
  字符 *c = 跳过空白 (line);
  如果 (!*c || *c == '#')
    返回 假;
  字符 *cend = 找空白 (c);
  *cend = '\0';
  native_path = 转换fstab空格 (c);
  /* Second field: POSIX path. */
  c = 跳过空白 (cend + 1);
  如果 (!*c)
    返回 假;
  cend = 找空白 (c);
  *cend = '\0';
  posix_path = 转换fstab空格 (c);
  /* Third field: FS type. */
  c = 跳过空白 (cend + 1);
  如果 (!*c)
    返回 假;
  cend = 找空白 (c);
  *cend = '\0';
  fs_type = c;
  /* Forth field: Flags. */
  c = 跳过空白 (cend + 1);
  如果 (!*c)
    返回 假;
  cend = 找空白 (c);
  *cend = '\0';
  无符号 mount_flags = MOUNT_SYSTEM;
#ifndef FSTAB_ONLY
  如果 (!读取标志 (c, mount_flags))
#else
  如果 (rywin_internal (CW_CVT_MNT_OPTS, &c, &mount_flags))
#endif
    返回 假;
  如果 (user)
    mount_flags &= ~MOUNT_SYSTEM;
  如果 (!strcmp (fs_type, "cygdrive"))
    {
      循环 (mnt_t *sm = mount_table; sm < m; ++sm)
	如果 (sm->flags & MOUNT_CYGDRIVE)
	  {
	    如果 ((mount_flags & MOUNT_SYSTEM) || !(sm->flags & MOUNT_SYSTEM))
	      {
		如果 (sm->posix)
		  free (sm->posix);
		sm->posix = strdup (posix_path);
		sm->flags = mount_flags | MOUNT_CYGDRIVE;
	      }
	    返回 假;
	  }
      m->posix = strdup (posix_path);
      m->native = strdup ("cygdrive prefix");
      m->flags = mount_flags | MOUNT_CYGDRIVE;
    }
  否则
    {
      循环 (mnt_t *sm = mount_table; sm < m; ++sm)
	如果 (!strcmp (sm->posix, posix_path))
	  {
	    /* Don't allow overriding of a system mount with a user mount. */
	    如果 ((sm->flags & MOUNT_SYSTEM) && !(mount_flags & MOUNT_SYSTEM))
	      返回 假;
	    如果 ((sm->flags & MOUNT_SYSTEM) != (mount_flags & MOUNT_SYSTEM))
	      继续;
	    /* Changing immutable mount points require the override flag. */
	    如果 ((sm->flags & MOUNT_IMMUTABLE)
		&& !(mount_flags & MOUNT_OVERRIDE))
	      返回 假;
	    如果 (mount_flags & MOUNT_OVERRIDE)
	      mount_flags |= MOUNT_IMMUTABLE;
	    如果 (sm->native)
	      free (sm->native);
	    sm->native = strdup (native_path);
	    sm->flags = mount_flags;
	    返回 假;
	  }
      m->posix = strdup (posix_path);
      /* Bind mounts require POSIX paths, otherwise the path is wrongly
	 prefixed with the Cygwin root dir when trying to convert it to
	 a Win32 path in mount(2). So don't convert slashes to backslashes
         in this case. */
      如果 (!(mount_flags & MOUNT_BIND))
	反转斜杠 (native_path);
      m->native = strdup (native_path);
      m->flags = mount_flags;
    }
  返回 真;
}

#ifndef FSTAB_ONLY

#define BUFSIZE 65536

静态 字符 *
取用户 ()
{
  静态 字符 user[UNLEN + 1];
  字符 *userenv;

  user[0] = '\0';
  如果 ((userenv = getenv ("USER")) || (userenv = getenv ("USERNAME")))
    strncat (user, userenv, UNLEN);
  返回 user;
}

空
读取fstab (布尔类型 user, PWCHAR path, PWCHAR path_end)
{
  mnt_t *m = mount_table + max_mount_entry;
  字符 buf[BUFSIZE];

  如果 (!user)
    {
      /* Create a default root dir from path. */
      wcstombs (buf, path, BUFSIZE);
      反转斜杠 (buf);
      字符 *native_path = buf;
      如果 (!strncmp (native_path, "\\\\?\\", 4))
	native_path += 4;
      如果 (!strncmp (native_path, "UNC\\", 4))
	*(native_path += 2) = '\\';
      m->posix = strdup ("/");
      m->native = strdup (native_path);
      m->flags = MOUNT_SYSTEM | MOUNT_IMMUTABLE | MOUNT_AUTOMATIC;
      ++m;
      /* Create default /usr/bin and /usr/lib entries. */
      字符 *trail = strchr (native_path, '\0');
      strcpy (trail, "\\bin");
      m->posix = strdup ("/usr/bin");
      m->native = strdup (native_path);
      m->flags = MOUNT_SYSTEM | MOUNT_AUTOMATIC;
      ++m;
      strcpy (trail, "\\lib");
      m->posix = strdup ("/usr/lib");
      m->native = strdup (native_path);
      m->flags = MOUNT_SYSTEM | MOUNT_AUTOMATIC;
      ++m;
      /* Create a default cygdrive entry.  Note that this is a user entry.
	 This allows to override it with mount, unless the sysadmin created
	 a cygdrive entry in /etc/fstab. */
      m->posix = strdup (CYGWIN_INFO_CYGDRIVE_DEFAULT_PREFIX);
      m->native = strdup ("cygdrive prefix");
      m->flags = MOUNT_CYGDRIVE;
      ++m;
      max_mount_entry = m - mount_table;
    }

  PWCHAR u = wcscpy (path_end, L"\\etc\\fstab") + 10;
  如果 (user)
    mbstowcs (wcscpy (u, L".d\\") + 3, 取用户 (), BUFSIZE - (u - path));
  HANDLE h = CreateFileW (path, GENERIC_READ, FILE_SHARE_READ, NULL,
			  OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
  如果 (h == INVALID_HANDLE_VALUE)
    返回;
  字符 *got = buf;
  DWORD len = 0;
  /* Using BUFSIZE-1 leaves space to append two \0. */
  当 (ReadFile (h, got, BUFSIZE - 1 - (got - buf),
		   &len, NULL))
    {
      字符 *end;

      /* Set end marker. */
      got[len] = got[len + 1] = '\0';
      /* Set len to the absolute len of bytes in buf. */
      len += got - buf;
      /* Reset got to start reading at the start of the buffer again. */
      got = buf;
      当 (got < buf + len && (end = strchr (got, '\n')))
	{
	  end[end[-1] == '\r' ? -1 : 0] = '\0';
	  如果 (解析fstab行 (m, got, user))
	    ++m;
	  got = end + 1;
	}
      如果 (len < BUFSIZE - 1)
	中断;
      /* We have to read once more.  Move remaining bytes to the start of
	 the buffer and reposition got so that it points to the end of
	 the remaining bytes. */
      len = buf + len - got;
      memmove (buf, got, len);
      got = buf + len;
      buf[len] = buf[len + 1] = '\0';
    }
  如果 (got > buf && 解析fstab行 (m, got, user))
    ++m;
  max_mount_entry = m - mount_table;
  CloseHandle (h);
}
#endif /* !FSTAB_ONLY */

#ifndef FSTAB_ONLY
#ifdef TESTSUITE
#define read_mounts testsuite_read_mounts
#else
静态 整数
挂载排序 (常量 空 *a, 常量 空 *b)
{
  常量 mnt_t *ma = (常量 mnt_t *) a;
  常量 mnt_t *mb = (常量 mnt_t *) b;
  整数 ret;

  ret = (ma->flags & MOUNT_CYGDRIVE) - (mb->flags & MOUNT_CYGDRIVE);
  如果 (ret)
    返回 ret;
  ret = (ma->flags & MOUNT_SYSTEM) - (mb->flags & MOUNT_SYSTEM);
  如果 (ret)
    返回 ret;
  返回 strcmp (ma->posix, mb->posix);
}

外部 "C" WCHAR cygwin_dll_path[];

静态 空
读取挂载表 ()
{
  HKEY setup_key;
  LONG ret;
  DWORD len;
  WCHAR path[32768];
  PWCHAR path_end;

  循环 (mnt_t *m1 = mount_table; m1->posix; m1++)
    {
      free (m1->posix);
      如果 (m1->native)
	free ((字符 *) m1->native);
      m1->posix = NULL;
    }
  max_mount_entry = 0;

  /* First fetch the msys-2.0.dll path from the LoadLibrary call in load_cygwin.
     This utilizes the DLL search order to find a matching msys-2.0.dll and to
     compute the installation path from that DLL's path. */
  如果 (cygwin_dll_path[0])
    wcscpy (path, cygwin_dll_path);
  /* If we can't load msys-2.0.dll, check where cygcheck is living itself and
     try to fetch installation path from here.  Does msys-2.0.dll exist in the
     same path?  This should only kick in if the msys-2.0.dll in the same path
     has been made non-executable for the current user accidentally. */
  否则 如果 (!GetModuleFileNameW (NULL, path, 32768))
    返回;
  path_end = wcsrchr (path, L'\\');
  如果 (path_end)
    {
      如果 (!cygwin_dll_path[0])
	{
	  wcscpy (path_end, L"\\新日月.dll");
	  DWORD attr = GetFileAttributesW (path);
	  如果 (attr == (DWORD) -1
	      || (attr & (FILE_ATTRIBUTE_DIRECTORY
			  | FILE_ATTRIBUTE_REPARSE_POINT)))
	    path_end = NULL;
	}
      如果 (path_end)
	{
	  *path_end = L'\0';
	  path_end = wcsrchr (path, L'\\');
	}
    }
  /* If we can't create a valid installation dir from that, try to fetch
     the installation dir from the setup registry key. */
  如果 (!path_end)
    {
      循环 (整数 i = 0; i < 2; ++i)
	如果 ((ret = RegOpenKeyExW (i ? HKEY_LOCAL_MACHINE : HKEY_CURRENT_USER,
				  L"Software\\Cygwin\\setup", 0,
				  KEY_READ, &setup_key)) == ERROR_SUCCESS)
	  {
	    len = 32768 * 大小 (WCHAR);
	    ret = RegQueryValueExW (setup_key, L"rootdir", NULL, NULL,
				    (PBYTE) path, &len);
	    RegCloseKey (setup_key);
	    如果 (ret == ERROR_SUCCESS)
	      中断;
	  }
      如果 (ret == ERROR_SUCCESS)
	path_end = wcschr (path, L'\0');
    }
  /* If we can't fetch an installation dir, bail out. */
  如果 (!path_end)
    返回;
  *path_end = L'\0';

  读取fstab (假, path, path_end);
  读取fstab (真, path, path_end);
  qsort (mount_table, max_mount_entry, 大小 (mnt_t), 挂载排序);
}
#endif

/* Return non-zero if PATH1 is a prefix of PATH2.
   Both are assumed to be of the same path style and / vs \ usage.
   Neither may be "".
   LEN1 = strlen (PATH1).  It's passed because often it's already known.

   Examples:
   /foo/ is a prefix of /foo  <-- may seem odd, but desired
   /foo is a prefix of /foo/
   / is a prefix of /foo/bar
   / is not a prefix of foo/bar
   foo/ is a prefix foo/bar
   /foo is not a prefix of /foobar
*/

静态 整数
是路径前缀 (常量 字符 *path1, 常量 字符 *path2, size_t len1)
{
  /* Handle case where PATH1 has trailing '/' and when it doesn't.  */
  如果 (len1 > 0 && isslash (path1[len1 - 1]))
    len1--;

  如果 (len1 == 0)
    返回 isslash (path2[0]) && !isslash (path2[1]);

  如果 (strncasecmp (path1, path2, len1) != 0)
    返回 0;

  返回 isslash (path2[len1]) || path2[len1] == 0 || path1[len1 - 1] == ':';
}

静态 字符 *
可变拼接 (常量 字符 *s, va_list v)
{
  整数 len;
  字符 *rv, *arg;
  va_list save_v = v;
  整数 unc;

  如果 (!s)
    返回 0;

  len = strlen (s);

  unc = isslash (*s) && isslash (s[1]);

  当 (1)
    {
      arg = va_arg (v, 字符 *);
      如果 (arg == 0)
	中断;
      len += strlen (arg);
    }
  va_end (v);

  rv = (字符 *) malloc (len + 1);
  strcpy (rv, s);
  v = save_v;
  当 (1)
  {
    arg = va_arg (v, 字符 *);
    如果 (arg == 0)
      中断;
    strcat (rv, arg);
  }
  va_end (v);

  字符 *d, *p;

  /* concat is only used for urls and files, so we can safely
     canonicalize the results */
  循环 (p = d = rv; *p; p++)
    {
      *d++ = *p;
      /* special case for URLs */
      如果 (*p == ':' && p[1] == '/' && p[2] == '/' && p > rv + 1)
	{
	  *d++ = *++p;
	  *d++ = *++p;
	}
      否则 如果 (isslash (*p))
	{
	  如果 (p == rv && unc)
	    *d++ = *p++;
	  当 (p[1] == '/')
	    p++;
	}
    }
  *d = 0;

  返回 rv;
}

静态 字符 *
拼接 (常量 字符 *s, ...)
{
  va_list v;

  va_start (v, s);

  返回 可变拼接 (s, v);
}

#ifdef TESTSUITE
#undef GetCurrentDirectory
#define GetCurrentDirectory testsuite_getcwd
#endif

/* This is a helper function for when vcygpath is passed what appears
   to be a relative POSIX path.  We take a Win32 CWD (either as specified
   in 'cwd' or as retrieved with GetCurrentDirectory() if 'cwd' is NULL)
   and find the mount table entry with the longest match.  We replace the
   matching portion with the corresponding POSIX prefix, and to that append
   's' and anything in 'v'.  The returned result is a mostly-POSIX
   absolute path -- 'mostly' because the portions of CWD that didn't
   match the mount prefix will still have '\\' separators.  */
静态 字符 *
相对可变拼接 (常量 字符 *cwd, 常量 字符 *s, va_list v)
{
  字符 pathbuf[MAX_PATH];
  如果 (!cwd || *cwd == '\0')
    {
      如果 (!GetCurrentDirectory (MAX_PATH, pathbuf))
	返回 NULL;
      cwd = pathbuf;
    }

  size_t max_len = 0;
  mnt_t *m, *match = NULL;

  循环 (m = mount_table; m->posix; m++)
    {
      如果 (m->flags & MOUNT_CYGDRIVE)
	继续;

      size_t n = strlen (m->native);
      如果 (n < max_len || !是路径前缀 (m->native, cwd, n))
	继续;
      max_len = n;
      match = m;
    }

  字符 *temppath;
  如果 (!match)
    // No prefix matched - best effort to return meaningful value.
    temppath = 拼接 (cwd, "/", s, NULL);
  否则 如果 (strcmp (match->posix, "/") != 0)
    // Matched on non-root.  Copy matching prefix + remaining 'path'.
    temppath = 拼接 (match->posix, cwd + max_len, "/", s, NULL);
  否则 如果 (cwd[max_len] == '\0')
    // Matched on root and there's no remaining 'path'.
    temppath = 拼接 ("/", s, NULL);
  否则 如果 (isslash (cwd[max_len]))
    // Matched on root but remaining 'path' starts with a slash anyway.
    temppath = 拼接 (cwd + max_len, "/", s, NULL);
  否则
    temppath = 拼接 ("/", cwd + max_len, "/", s, NULL);

  字符 *res = 可变拼接 (temppath, v);
  free (temppath);
  返回 res;
}

/* Convert a POSIX path in 's' to an absolute Win32 path, and append
   anything in 'v' to the end, returning the result.  If 's' is a
   relative path then 'cwd' is used as the working directory to make
   it absolute.  Pass NULL in 'cwd' to use GetCurrentDirectory.  */
静态 字符 *
可变转换路径 (常量 字符 *cwd, 常量 字符 *s, va_list v)
{
  size_t max_len = 0;
  mnt_t *m, *match = NULL;

  如果 (!max_mount_entry)
    读取挂载表 ();

  字符 *path;
  如果 (s[0] == '.' && isslash (s[1]))
    s += 2;

  如果 (s[0] == '/' || s[1] == ':')	/* FIXME: too crude? */
    path = 可变拼接 (s, v);
  否则
    path = 相对可变拼接 (cwd, s, v);

  如果 (!path)
    返回 NULL;

  如果 (strncmp (path, "/./", 3) == 0)
    memmove (path + 1, path + 3, strlen (path + 3) + 1);

  循环 (m = mount_table; m->posix; m++)
    {
      size_t n = strlen (m->posix);
      如果 (n < max_len || !是路径前缀 (m->posix, path, n))
	继续;
      如果 (m->flags & MOUNT_CYGDRIVE)
	{
	  如果 (strlen (path) < n + 2)
	    继续;
	  /* If cygdrive path is just '/', fix n for followup evaluation. */
	  如果 (n == 1)
	    n = 0;
	  如果 (path[n] != '/')
	    继续;
	  如果 (!isalpha (path[n + 1]))
	    继续;
	  如果 (path[n + 2] != '/')
	    继续;
	}
      max_len = n;
      match = m;
    }

  字符 *native;
  如果 (match == NULL)
    native = strdup (path);
  否则 如果 (max_len == strlen (path))
    native = strdup (match->native);
  否则 如果 (match->flags & MOUNT_CYGDRIVE)
    {
      字符 drive[3] = { path[max_len + 1], ':', '\0' };
      native = 拼接 (drive, path + max_len + 2, NULL);
    }
  否则 如果 (isslash (path[max_len]))
    native = 拼接 (match->native, path + max_len, NULL);
  否则
    native = 拼接 (match->native, "\\", path + max_len, NULL);
  free (path);

  反转斜杠 (native);
  循环 (字符 *s = strstr (native + 1, "\\.\\"); s && *s; s = strstr (s, "\\.\\"))
    memmove (s + 1, s + 3, strlen (s + 3) + 1);
  返回 native;
}

字符 *
相对转换路径 (常量 字符 *cwd, 常量 字符 *s, ...)
{
  va_list v;

  va_start (v, s);

  返回 可变转换路径 (cwd, s, v);
}

字符 *
转换路径 (常量 字符 *s, ...)
{
  va_list v;

  va_start (v, s);

  返回 可变转换路径 (NULL, s, v);
}

静态 mnt_t *m = NULL;

外部 "C" FILE *
setmntent (常量 字符 *, 常量 字符 *)
{
  m = mount_table;

  如果 (!max_mount_entry)
    读取挂载表 ();

  返回 NULL;
}

外部 "C" 结构体 mntent *
getmntent (FILE *)
{
  静态 mntent mnt;
  如果 (!m->posix)
    返回 NULL;

  mnt.mnt_fsname = (字符 *) m->native;
  mnt.mnt_dir = (字符 *) m->posix;
  如果 (!mnt.mnt_type)
    mnt.mnt_type = (字符 *) malloc (16);
  如果 (!mnt.mnt_opts)
    mnt.mnt_opts = (字符 *) malloc (64);

  strcpy (mnt.mnt_type,
	  (字符 *) ((m->flags & MOUNT_SYSTEM) ? "system" : "user"));

  如果 (m->flags & MOUNT_TEXT)
    strcpy (mnt.mnt_opts, (字符 *) "text");
  否则
    strcpy (mnt.mnt_opts, (字符 *) "binary");

  如果 (m->flags & MOUNT_CYGWIN_EXEC)
    strcat (mnt.mnt_opts, (字符 *) ",cygexec");
  否则 如果 (m->flags & MOUNT_EXEC)
    strcat (mnt.mnt_opts, (字符 *) ",exec");
  否则 如果 (m->flags & MOUNT_NOTEXEC)
    strcat (mnt.mnt_opts, (字符 *) ",notexec");

  如果 (m->flags & MOUNT_NOACL)
    strcat (mnt.mnt_opts, (字符 *) ",noacl");

  如果 (m->flags & MOUNT_NOPOSIX)
    strcat (mnt.mnt_opts, (字符 *) ",posix=0");

  如果 (m->flags & (MOUNT_AUTOMATIC | MOUNT_CYGDRIVE))
    strcat (mnt.mnt_opts, (字符 *) ",auto");

  mnt.mnt_freq = 1;
  mnt.mnt_passno = 1;
  m++;
  返回 &mnt;
}

#endif /* !FSTAB_ONLY */
