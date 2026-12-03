/* scandir.cc

   Written by Corinna Vinschen <corinna.vinschen@cityweb.de>

   This file is part of Cygwin.

   This software is a copyrighted work licensed under the terms of the
   Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
   details. */

#include "winsup.h"
#include <dirent.h>
#include <stdlib.h>
#include "cygerrno.h"

外部 "C" 整数
alphasort (常量 结构体 dirent **a, 常量 结构体 dirent **b)
{
  返回 strcoll ((*a)->d_name, (*b)->d_name);
}

外部 "C" 整数
versionsort (常量 结构体 dirent **a, 常量 结构体 dirent **b)
{
  返回 strverscmp ((*a)->d_name, (*b)->d_name);
}

外部 "C" 整数
scandir (常量 字符 *dir,
	 结构体 dirent ***namelist,
	 整数 (*select) (常量 结构体 dirent *),
	 整数 (*compar) (常量 结构体 dirent **, 常量 结构体 dirent **))
{
  DIR *dirp;
  结构体 dirent *ent, *etmp, **nl = NULL, **ntmp;
  整数 count = 0;
  整数 allocated = 0;
  整数 err = 0;

  如果 (!(dirp = opendir (dir)))
    返回 -1;

  如果 (!compar)
    compar = alphasort;

  当 ((ent = readdir (dirp)))
    {
      如果 (!select || select (ent))
	{
	  如果 (count == allocated)
	    {

	      如果 (allocated == 0)
		allocated = 10;
	      否则
		allocated *= 2;

	      ntmp = (结构体 dirent **) realloc (nl, allocated * 大小 *nl);
	      如果 (!ntmp)
		{
		  err = ENOMEM;
		  中断;
		}
	      nl = ntmp;
	  }

	  如果 (!(etmp = (结构体 dirent *) malloc (大小 *ent)))
	    {
	      err = ENOMEM;
	      中断;
	    }
	  *etmp = *ent;
	  nl[count++] = etmp;
	}
    }

  如果 (err != 0)
    {
      closedir (dirp);
      如果 (nl)
	{
	  当 (count > 0)
	    free (nl[--count]);
	  free (nl);
	}
      /* Ignore errors from closedir() and what not else. */
      set_errno (err);
      返回 -1;
    }

  closedir (dirp);

  qsort (nl, count, 大小 *nl, (整数 (*)(常量 空 *, 常量 空 *)) compar);
  *namelist = nl;
  返回 count;
}
