/* fhandler_random.cc: code to access /dev/random and /dev/urandom

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include <ntsecapi.h>
#include <unistd.h>
#include <sys/param.h>
#include "cygerrno.h"
#include "path.h"
#include "fhandler.h"
#include "sync.h"
#include "dtable.h"
#include "cygheap.h"
#include "child_info.h"

#define RANDOM   8
#define URANDOM  9

/* The system PRNG is reseeded after reading 128K bytes. */
#define RESEED_INTERVAL	(128 * 1024)

#define PSEUDO_MULTIPLIER       (6364136223846793005LL)
#define PSEUDO_SHIFTVAL		(21)

整数
fhandler_dev_random::pseudo_write (常量 空 *ptr, size_t len)
{
  /* Use buffer to mess up the pseudo random number generator. */
  循环 (size_t i = 0; i < len; ++i)
    pseudo = (pseudo + ((无符号 字符 *)ptr)[i]) * PSEUDO_MULTIPLIER + 1;
  返回 len;
}

ssize_t
fhandler_dev_random::write (常量 空 *ptr, size_t len)
{
  如果 (!len)
    返回 0;
  如果 (!ptr)
    {
      set_errno (EINVAL);
      返回 -1;
    }

  /* Limit len to a value <= 4096 since we don't want to overact.
     Copy to local buffer because RtlGenRandom violates const. */
  size_t limited_len = MIN (len, 4096);
  无符号 字符 buf[limited_len];

  /* Mess up system entropy source. Return error if device is /dev/random. */
  __try
    {
      memcpy (buf, ptr, limited_len);
      如果 (!RtlGenRandom (buf, limited_len) && dev () == FH_RANDOM)
	返回 -1;
      /* Mess up the pseudo random number generator. */
      pseudo_write (buf, limited_len);
    }
  __except (EFAULT)
    {
      len = -1;
    }
  __endtry
  /* Note that we return len, not limited_len.  No reason to confuse the
     caller... */
  返回 len;
}

整数
fhandler_dev_random::pseudo_read (空 *ptr, size_t len)
{
  /* Use pseudo random number generator as fallback entropy source.
     This multiplier was obtained from Knuth, D.E., "The Art of
     Computer Programming," Vol 2, Seminumerical Algorithms, Third
     Edition, Addison-Wesley, 1998, p. 106 (line 26) & p. 108 */
  循环 (size_t i = 0; i < len; ++i)
    {
      pseudo = pseudo * PSEUDO_MULTIPLIER + 1;
      ((无符号 字符 *)ptr)[i] = (pseudo >> PSEUDO_SHIFTVAL) & UCHAR_MAX;
    }
  返回 len;
}

空
fhandler_dev_random::read (空 *ptr, size_t& len)
{
  如果 (!len)
    返回;

  如果 (!ptr)
    {
      set_errno (EINVAL);
      len = (size_t) -1;
      返回;
    }

  __try
    {
      /* /dev/random has to provide high quality random numbers.  Therefore we
	 re-seed the system PRNG for each block of 512 bytes.  This results in
	 sufficiently random sequences, comparable to the Linux /dev/random. */
      如果 (dev () == FH_RANDOM)
	{
	  空 *dummy = malloc (RESEED_INTERVAL);
	  如果 (!dummy)
	    {
	      __seterrno ();
	      len = (size_t) -1;
	      返回;
	    }
	  循环 (size_t offset = 0; offset < len; offset += 512)
	    {
	      如果 (!RtlGenRandom (dummy, RESEED_INTERVAL) ||
		  !RtlGenRandom ((PBYTE) ptr + offset, len - offset))
		{
		  len = (size_t) -1;
		  中断;
		}
	    }
	  free (dummy);
	}

      /* If device is /dev/urandom, just use system RNG as is, with our own
	 PRNG as fallback. */
      否则 如果 (!RtlGenRandom (ptr, len))
	len = pseudo_read (ptr, len);
    }
  __except (EFAULT)
    {
      len = (size_t) -1;
    }
  __endtry
}
