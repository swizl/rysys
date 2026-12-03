/* Initial implementation:
   Copyright (c) 2002 Robert Drehmel
   All rights reserved.

   As long as the above copyright statement and this notice remain
   unchanged, you can do what ever you want with this file.  */

#include <stdint.h>	/* for uint8_t */
#include <string.h>	/* for memcpy () prototype */

静态 空 *线性查找工作 (常量 空 *, 常量 空 *, size_t *, size_t,
		    整数 (*) (常量 空 *, 常量 空 *), 整数);

外部 "C" 空 *
lsearch (常量 空 *key, 空 *base, size_t *nelp, size_t width,
	       整数 (*compar) (常量 空 *, 常量 空 *))
{
  返回 线性查找工作 (key, base, nelp, width, compar, 1);
}

外部 "C" 空 *
lfind (常量 空 *key, 常量 空 *base, size_t *nelp, size_t width,
	     整数 (*compar) (常量 空 *, 常量 空 *))
{
  返回 线性查找工作 (key, base, nelp, width, compar, 0);
}

静态 空 *
线性查找工作 (常量 空 *key, 常量 空 *base, size_t *nelp, size_t width,
       整数 (*compar) (常量 空 *, 常量 空 *), 整数 addelem)
{
  uint8_t *ep, *endp;

  /*  Cast to an integer value first to avoid the warning for removing
     'const' via a cast.  */
  ep = (uint8_t *) (uintptr_t)base;
  循环 (endp = (uint8_t *) (ep + width * *nelp); ep < endp; ep += width)
    如果 (compar (key, ep) == 0)
      返回 ep;

  /* lfind () shall return when the key was not found. */
  如果 (!addelem)
    返回 NULL;

  /* lsearch () adds the key to the end of the table and increments
     the number of elements.  */
  memcpy (endp, key, width);
  ++*nelp;

  返回 endp;
}
