/* cygwin/hdreg.h
   Written by Chris January <chris@atomice.net>

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef _CYGWIN_HDREG_H_
#define _CYGWIN_HDREG_H_

结构体 hd_geometry {
  无符号 字符 heads;
  无符号 字符 sectors;
  无符号 短整型 cylinders;
  无符号 长整型 start;
};

#define HDIO_GETGEO                     0x301

#endif
