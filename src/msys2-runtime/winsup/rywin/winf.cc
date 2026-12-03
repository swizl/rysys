/* winf.cc

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include <stdlib.h>
#include "cygerrno.h"
#include "security.h"
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#include "tls_pbuf.h"
#include "winf.h"
#include "sys/cygwin.h"

空
linebuf::finish (布尔类型 cmdlenoverflow_ok)
{
  如果 (!ix)
    add ("", 1);
  否则
    {
      如果 (ix-- > MAXCYGWINCMDLEN && cmdlenoverflow_ok)
	ix = MAXCYGWINCMDLEN - 1;
      buf[ix] = '\0';
    }
}

空
linebuf::add (常量 字符 *what, 整数 len)
{
  size_t newix = ix + len;
  如果 (newix >= alloced || !buf)
    {
      alloced += LINE_BUF_CHUNK + newix;
      buf = (字符 *) realloc (buf, alloced + 1);
    }
  memcpy (buf + ix, what, len);
  ix = newix;
  buf[ix] = '\0';
}

空
linebuf::prepend (常量 字符 *what, 整数 len)
{
  整数 buflen;
  size_t newix;
  如果 ((newix = ix + len) >= alloced)
    {
      alloced += LINE_BUF_CHUNK + newix;
      buf = (字符 *) realloc (buf, alloced + 1);
      buf[ix] = '\0';
    }
  如果 ((buflen = strlen (buf)))
      memmove (buf + len, buf, buflen + 1);
  否则
      buf[newix] = '\0';
  memcpy (buf, what, len);
  ix = newix;
}

布尔类型
linebuf::fromargv (av& newargv, 常量 字符 *real_path, 布尔类型 cmdlenoverflow_ok)
{
  布尔类型 success = 真;
  循环 (整数 i = 0; i < newargv.argc; i++)
    {
      字符 *p = NULL;
      常量 字符 *a;

      a = i ? newargv[i] : (字符 *) real_path;
      整数 len = strlen (a);
      如果 (len != 0 && !strpbrk (a, " \t\n\r\""))
	add (a, len);
      否则
	{
	  add ("\"", 1);
	  /* Handle embedded special characters " and \.
	     A " is always preceded by a \.
	     A \ is not special unless it precedes a ".  If it does,
	     then all preceding \'s must be doubled to avoid having
	     the Windows command line parser interpret the \ as quoting
	     the ".  This rule applies to a string of \'s before the end
	     of the string, since cygwin/windows uses a " to delimit the
	     argument. */
	  循环 (; (p = strpbrk (a, "\"\\")); a = ++p)
	    {
	      add (a, p - a);
	      /* Find length of string of backslashes */
	      整数 n = strspn (p, "\\");
	      如果 (!n)
		add ("\\\"", 2);	/* No backslashes, so it must be a ".
					       The " has to be protected with a backslash. */
	      否则
		{
		  add (p, n);	/* Add the run of backslashes */
		  /* Need to double up all of the preceding
		     backslashes if they precede a quote or EOS. */
		  如果 (!p[n] || p[n] == '"')
		    add (p, n);
		  p += n - 1;		/* Point to last backslash */
		}
	    }
	  如果 (*a)
	    add (a);
	  add ("\"", 1);
	}
      add (" ", 1);
    }

  finish (cmdlenoverflow_ok);

  如果 (ix >= MAXWINCMDLEN)
    {
      debug_printf ("command line too long (>32K), return E2BIG");
      set_errno (E2BIG);
      success = 假;
    }

  返回 success;
}

整数
av::unshift (常量 字符 *what)
{
  字符 **av;
  av = (字符 **) crealloc (argv, (argc + 2) * 大小 (字符 *));
  如果 (!av)
    返回 0;

  argv = av;
  memmove (argv + 1, argv, (argc + 1) * 大小 (字符 *));
  *argv = cstrdup1 (what);
  calloced++;
  argc++;
  返回 1;
}
