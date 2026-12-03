/* glob_pattern_p.c

   int glob_pattern_p (__const char *__pattern, int __quote)

   Return nonzero if PATTERN contains any metacharacters.
   Metacharacters can be quoted with backslashes if QUOTE is nonzero.

   This function is not part of the interface specified by POSIX.2
   but several programs want to use it.  */

#include <string.h>

外部 "C" {

整数 glob_pattern_p (常量 字符 *pattern, 整数 quote)
{
  常量 字符 *quote_chars = "\\?*[]";
  如果 (!quote)
    quote_chars++;
  当 ((pattern = strpbrk (pattern, quote_chars)) != NULL)
    如果 (*pattern == '\\')
      pattern++;
    否则
      返回 真;
  返回 假;
}

} /* extern "C" */
