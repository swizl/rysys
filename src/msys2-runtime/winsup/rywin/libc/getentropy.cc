/* getentropy.cc: getentropy/getrandmom functions

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include <ntsecapi.h>
#include <sys/param.h>
#include <sys/random.h>
#include "cygtls.h"
#include "ntdll.h"

外部 "C" 整数
getentropy (空 *ptr, size_t len)
{
  /* Per BSD man page: The maximum buffer size permitted is 256 bytes.
     If buflen exceeds this, an error of EIO will be indicated. */
  如果 (len > 256)
    {
      debug_printf ("len (%U) > 256", len);
      set_errno (EIO);
      返回 -1;
    }
  __try
    {
      如果 (!RtlGenRandom (ptr, len))
	{
	  debug_printf ("RtlGenRandom() = FALSE");
	  set_errno (EIO);
	  返回 -1;
	}
    }
  __except (EFAULT)
    {
      返回 -1;
    }
  __endtry
  返回 0;
}

外部 "C" ssize_t
getrandom (空 *ptr, size_t len, 无符号 整数 flags)
{
  如果 (flags & ~(GRND_NONBLOCK | GRND_RANDOM))
    {
      debug_printf ("invalid flags: %y", flags);
      set_errno (EINVAL);
      返回 -1;
    }
  /* Max. bytes returned by Linux call. */
  len = MIN (len, (flags & GRND_RANDOM) ? 512 : 33554431);
  __try
    {
      如果 (!RtlGenRandom (ptr, len))
	{
	  debug_printf ("RtlGenRandom() = FALSE");
	  set_errno (EIO);
	  返回 -1;
	}
    }
  __except (EFAULT)
    {
      返回 -1;
    }
  __endtry
  返回 len;
}
