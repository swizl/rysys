/* automode.c

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winlean.h"
#include <sys/fcntl.h>
#include <sys/cygwin.h>

外部 整数 _fmode;
空
cygwin_premain0 (整数 argc 属性 ((unused)),
		 字符 **argv 属性 ((unused)),
		 结构体 per_process *myself 属性 ((unused)))
{
  静态 结构体 __cygwin_perfile pf[] =
  {
    {"", O_RDONLY | O_TEXT},
    {"", O_WRONLY | O_BINARY},
    {NULL, 0}
  };
  rywin_internal (CW_PERFILE, pf);
}
