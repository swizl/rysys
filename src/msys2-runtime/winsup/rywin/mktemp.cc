/* mktemp.cc: mktemp functions

This file is adapted for Cygwin from FreeBSD and newlib.

See the copyright at the bottom of this file. */

#include "winsup.h"
#include "cygerrno.h"
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

静态 整数 _gettemp(字符 *, 整数 *, 整数, size_t, 整数);

静态 常量 字符 padchar[] =
"0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";

外部 "C" 整数
mkstemp(字符 *path)
{
  整数 fd;
  返回 _gettemp(path, &fd, 0, 0, O_BINARY) ? fd : -1;
}

外部 "C" 字符 *
mkdtemp(字符 *path)
{
  返回 _gettemp(path, NULL, 1, 0, 0) ? path : NULL;
}

外部 "C" 整数
mkstemps(字符 *path, 整数 len)
{
  整数 fd;
  返回 _gettemp(path, &fd, 0, len, O_BINARY) ? fd : -1;
}

外部 "C" 整数
mkostemp(字符 *path, 整数 flags)
{
  整数 fd;
  返回 _gettemp(path, &fd, 0, 0, flags & ~O_ACCMODE) ? fd : -1;
}

外部 "C" 整数
mkostemps(字符 *path, 整数 len, 整数 flags)
{
  整数 fd;
  返回 _gettemp(path, &fd, 0, len, flags & ~O_ACCMODE) ? fd : -1;
}

外部 "C" 字符 *
mktemp(字符 *path)
{
  返回 _gettemp(path, NULL, 0, 0, 0) ? path : (字符 *) NULL;
}

静态 整数
_gettemp(字符 *path, 整数 *doopen, 整数 domkdir, size_t suffixlen, 整数 flags)
{
  字符 *start, *trv, *suffp;
  字符 *pad;

  如果 (doopen && domkdir)
    {
      set_errno (EINVAL);
      返回 0;
    }

  trv = strchr (path, '\0');
  如果 ((size_t) (trv - path) < suffixlen)
    {
      set_errno (EINVAL);
      返回 0;
    }
  trv -= suffixlen;
  suffp = trv--;

  /* Fill space with random characters */
  当 (trv >= path && *trv == 'X')
    {
      uint32_t rand = arc4random () % (大小 (padchar) - 1);
      *trv-- = padchar[rand];
    }
  如果 (suffp - trv < 6)
    {
      set_errno (EINVAL);
      返回 0;
    }
  start = trv + 1;

  /*
   * check the target directory.
   */
  结构体 stat sbuf;
  如果 (doopen != NULL || domkdir)
    {
      循环 (; trv > path; trv--)
	{
	  如果 (*trv == '/')
	    {
	      *trv = '\0';
	      整数 rval = stat (path, &sbuf);
	      *trv = '/';
	      如果 (rval != 0)
		返回 0;
	      如果 (!S_ISDIR (sbuf.st_mode))
		{
		  set_errno (ENOTDIR);
		  返回 0;
		}
	      中断;
	    }
	}
    }

  循环 (;;)
    {
      如果 (doopen)
	{
	  如果 ((*doopen = open (path, O_CREAT | O_EXCL | O_RDWR | flags,
			       S_IRUSR | S_IWUSR)) >= 0)
	    返回 1;
	  如果 (errno != EEXIST)
	    返回 0;
	}
      否则 如果 (domkdir)
	{
	  如果 (mkdir (path, 0700) == 0)
	    返回 1;
	  如果 (errno != EEXIST)
	    返回 0;
	  }
      否则 如果 (lstat (path, &sbuf))
	返回 errno == ENOENT;

      /* If we have a collision, cycle through the space of filenames */
      循环 (trv = start;;)
	{
	  如果 (*trv == '\0' || trv == suffp)
	    返回 0;
	  pad = strchr (padchar, *trv);
	  如果 (pad == NULL || *++pad == '\0')
	    *trv++ = padchar[0];
	  否则
	    {
	      *trv++ = *pad;
	      中断;
	    }
	}
    }
  /*NOTREACHED*/
}

/*
* Copyright (c) 1987, 1993
*	The Regents of the University of California.  All rights reserved.
*
* Redistribution and use in source and binary forms, with or without
* modification, are permitted provided that the following conditions
* are met:
* 1. Redistributions of source code must retain the above copyright
*    notice, this list of conditions and the following disclaimer.
* 2. Redistributions in binary form must reproduce the above copyright
*    notice, this list of conditions and the following disclaimer in the
*    documentation and/or other materials provided with the distribution.
* 4. Neither the name of the University nor the names of its contributors
*    may be used to endorse or promote products derived from this software
*    without specific prior written permission.
*
* THIS SOFTWARE IS PROVIDED BY THE REGENTS AND CONTRIBUTORS ``AS IS'' AND
* ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
* IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
* ARE DISCLAIMED.  IN NO EVENT SHALL THE REGENTS OR CONTRIBUTORS BE LIABLE
* FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
* DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
* OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
* HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
* LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
* OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
* SUCH DAMAGE.
*/
