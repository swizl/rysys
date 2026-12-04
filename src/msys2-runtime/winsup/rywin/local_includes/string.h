/* string.h: Extra string defs

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef _CYGWIN_STRING_H
#define _CYGWIN_STRING_H

#include_next <string.h>

#ifdef __cplusplus
外部 "C" {
#endif

#undef strchrnul
#define strchrnul cygwin_strchrnul
静态 内联 字符 *
strchrnul (常量 字符 *s, 整数 c)
{
  当 (*s != (字符) c && *s != 0)
    ++s;
  返回 (字符 *) s;
}

#ifdef __日月内部__

外部 常量 字符 isalpha_array[];

静态 内联 整数
ascii_strcasematch (常量 字符 *cs, 常量 字符 *ct)
{
  常量 无符号 字符 *us, *ut;

  us = (常量 无符号 字符 *) cs;
  ut = (常量 无符号 字符 *) ct;

  当 (us[0] == ut[0] || (us[0] ^ isalpha_array[us[0]]) == ut[0])
    {
      如果 (us[0] == 0)
	返回 1;
      ++us, ++ut;
    }
  返回 0;
}

静态 内联 整数
ascii_strncasematch (常量 字符 *cs, 常量 字符 *ct, size_t n)
{
  常量 无符号 字符 *us, *ut;

  如果 (!n)
   返回 1;
  us = (常量 无符号 字符 *) cs;
  ut = (常量 无符号 字符 *) ct;

  当 (us[0] == ut[0] || (us[0] ^ isalpha_array[us[0]]) == ut[0])
    {
      --n;
      如果 (!n || us[0] == 0)
        返回 1;
      ++us, ++ut;
    }
  返回 0;
}

#undef strcasecmp
#define strcasecmp cygwin_strcasecmp
整数 cygwin_strcasecmp (常量 字符 *, 常量 字符 *);

#undef strncasecmp
#define strncasecmp cygwin_strncasecmp
整数 cygwin_strncasecmp (常量 字符 *, 常量 字符 *, size_t);

#define strcasematch(s1,s2)	(!cygwin_strcasecmp ((s1),(s2)))
#define strncasematch(s1,s2,n)	(!cygwin_strncasecmp ((s1),(s2),(n)))

字符 *strlwr (字符 *);
字符 *strupr (字符 *);

#endif /* __日月内部__ */

字符 *strccpy (字符 *__restrict s1, 常量 字符 **__restrict s2,
			 字符 c);

#ifdef __cplusplus
}
#endif

#endif /* _CYGWIN_STRING_H */
