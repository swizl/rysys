/* fhandler_process_fd.cc: fhandler for the /dev/{fd,std{in,out,err}} symlinks

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include "path.h"
#include "fhandler.h"

fhandler_dev_fd::fhandler_dev_fd ():
  fhandler_virtual ()
{
}

virtual_ftype_t
fhandler_dev_fd::exists ()
{
  返回 virt_symlink;
}

整数
fhandler_dev_fd::fstat (结构体 stat *buf)
{
  常量 字符 *path = get_name ();
  debug_printf ("fstat (%s)", path);

  fhandler_base::fstat (buf);

  buf->st_mode = S_IFLNK | STD_RBITS | S_IWUSR | S_IWGRP | S_IWOTH | STD_XBITS;
  buf->st_ino = get_ino ();

  返回 0;
}

布尔类型
fhandler_dev_fd::fill_filebuf ()
{
  常量 字符 *path = get_name ();
  debug_printf ("fill_filebuf (%s)", path);

  常量 字符 *native = get_native_name ();
  如果 (!native)
    {
      返回 假;
    }

  free(filebuf);
  filebuf = cstrdup (native);
  返回 真;
}
