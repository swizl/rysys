/* fhandler_dev_zero.cc: code to access /dev/zero

   Written by DJ Delorie (dj@cygnus.com)

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include "security.h"
#include "cygerrno.h"
#include "path.h"
#include "fhandler.h"

fhandler_dev_zero::fhandler_dev_zero ()
  : fhandler_base ()
{
}

ssize_t
fhandler_dev_zero::write (常量 空 *, size_t len)
{
  如果 (get_device () == FH_FULL)
    {
      set_errno (ENOSPC);
      返回 -1;
    }
  返回 len;
}

空
fhandler_dev_zero::read (空 *ptr, size_t& len)
{
  memset (ptr, 0, len);
}
