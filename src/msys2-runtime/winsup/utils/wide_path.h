/* wide_path.h  -- Define class wide_path to convert multibyte win32 path
		   to wchar_t Win32 path including long path prefix if
		   necessary.

   This file is part of Cygwin.

   This software is a copyrighted work licensed under the terms of the
   Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
   details. */

#include <stdlib.h>
#include <wchar.h>

类 wide_path
{
  宽字符 *wp;

公开:
  wide_path () : wp (NULL) {}
  wide_path (常量 字符 *mb_path, 布尔类型 do_prefix = 真)
  {
    整数 len = mbstowcs (NULL, mb_path, 0) + 1;
    wp = (宽字符 *) malloc ((len + 6) * 大小 (宽字符));
    宽字符 *wp_p = wp;
    如果 (do_prefix && len >= MAX_PATH && strncmp (mb_path, "\\\\?\\", 4) != 0)
      {
	wcscpy (wp_p, L"\\\\?\\");
	wp_p += 4;
	如果 (strncmp (mb_path, "\\\\", 2) == 0)
	  {
	    wcscpy (wp_p, L"UNC");
	    wp_p += 3;
	    ++mb_path;
	    --len;
	  }
      }
    mbstowcs (wp_p, mb_path, len);
  }
  ~wide_path () { 如果 (wp) free (wp); }
  运算符 常量 宽字符 *() 常量 { 返回 wp; }
};
