/* mb_glue.c -- musl 后端的公开多字节转换入口。

   取自 newlib/libc/stdlib/{mbrtowc,wcrtomb,mbtowc,wctomb}.c：
   newlib 引擎的 __MBTOWC/__WCTOMB 函数指针（含 __gbk_、__big5_ 等表）
   在 musl 后端继续生效，取代 musl 自带的 UTF-8 单实现。
   mbstate_t 布局已与 newlib 对齐（见 src/musl/include/alltypes.h.in）。 */

#include "newlib.h"
#include <sys/reent.h>
#include <wchar.h>
#include <stdlib.h>
#include <errno.h>
#include "local.h"

size_t
mbrtowc (wchar_t *__restrict pwc,
	const char *__restrict s,
	size_t n,
	mbstate_t *__restrict ps)
{
  int retval = 0;
  struct _reent *reent = _REENT;

  if (ps == NULL)
    {
      _REENT_CHECK_MISC (reent);
      ps = &(_REENT_MBRTOWC_STATE (reent));
    }

  if (s == NULL)
    retval = __MBTOWC (reent, NULL, "", 1, ps);
  else
    retval = __MBTOWC (reent, pwc, s, n, ps);

  if (retval == -1)
    {
      ps->__count = 0;
      _REENT_ERRNO (reent) = EILSEQ;
      return (size_t) (-1);
    }
  return (size_t) retval;
}

size_t
wcrtomb (char *__restrict s,
	wchar_t wc,
	mbstate_t *__restrict ps)
{
  int retval = 0;
  struct _reent *reent = _REENT;
  char buf[10];

  if (ps == NULL)
    {
      _REENT_CHECK_MISC (reent);
      ps = &(_REENT_WCRTOMB_STATE (reent));
    }

  if (s == NULL)
    retval = __WCTOMB (reent, buf, L'\0', ps);
  else
    retval = __WCTOMB (reent, s, wc, ps);

  if (retval == -1)
    {
      ps->__count = 0;
      _REENT_ERRNO (reent) = EILSEQ;
      return (size_t) (-1);
    }
  return (size_t) retval;
}

int
mbtowc (wchar_t *__restrict pwc,
	const char *__restrict s,
	size_t n)
{
  int retval = 0;
  struct _reent *reent = _REENT;
  mbstate_t *ps;

  _REENT_CHECK_MISC (reent);
  ps = &(_REENT_MBTOWC_STATE (reent));

  retval = __MBTOWC (reent, pwc, s, n, ps);

  if (retval < 0)
    {
      ps->__count = 0;
      return -1;
    }
  return retval;
}

int
wctomb (char *s, wchar_t wchar)
{
  struct _reent *reent = _REENT;

  _REENT_CHECK_MISC (reent);

  return __WCTOMB (reent, s, wchar, &(_REENT_WCTOMB_STATE (reent)));
}
