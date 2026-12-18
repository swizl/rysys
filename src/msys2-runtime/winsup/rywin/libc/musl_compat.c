/* musl_compat.c -- musl 后端下 winsup 导出 ABI 仍需要的 newlib 兼容符号。

   rywin.din 导出的不少符号原本由 newlib libc.a/libm.a 提供，musl 没有对应物。
   这里给出最小但语义正确的实现（或等价转发），保证 M5 链接与导出 ABI 不变。
   仅当构建清单 musl兼容层=开 时参与编译。 */

#define _GNU_SOURCE 1

#include <sys/reent.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <wchar.h>
#include <ctype.h>
#include <locale.h>
#include <math.h>
#include <complex.h>
#include <fenv.h>
#include <errno.h>
#include <signal.h>

/* ------------------------------------------------------------------ */
/* fortify（newlib 的 ssp 重定向目标）                                  */
/* ------------------------------------------------------------------ */

空
__chk_fail (空)
{
  abort ();
}

空 *
__memcpy_chk (空 *d, 常量 空 *s, size_t n, size_t dl)
{
  如果 (n > dl)
    __chk_fail ();
  返回 memcpy (d, s, n);
}

空 *
__memmove_chk (空 *d, 空 *s, size_t n, size_t dl)
{
  如果 (n > dl)
    __chk_fail ();
  返回 memmove (d, s, n);
}

空 *
__mempcpy_chk (空 *d, 常量 空 *s, size_t n, size_t dl)
{
  如果 (n > dl)
    __chk_fail ();
  返回 mempcpy (d, s, n);
}

空 *
__memset_chk (空 *d, 整数 c, size_t n, size_t dl)
{
  如果 (n > dl)
    __chk_fail ();
  返回 memset (d, c, n);
}

字符 *
__stpcpy_chk (字符 *d, 常量 字符 *s, size_t dl)
{
  如果 (strlen (s) >= dl)
    __chk_fail ();
  返回 stpcpy (d, s);
}

字符 *
__stpncpy_chk (字符 *d, 常量 字符 *s, size_t n, size_t dl)
{
  如果 (n > dl)
    __chk_fail ();
  返回 stpncpy (d, s, n);
}

字符 *
__strcat_chk (字符 *d, 常量 字符 *s, size_t dl)
{
  如果 (strlen (d) + strlen (s) >= dl)
    __chk_fail ();
  返回 strcat (d, s);
}

字符 *
__strcpy_chk (字符 *d, 常量 字符 *s, size_t dl)
{
  如果 (strlen (s) >= dl)
    __chk_fail ();
  返回 strcpy (d, s);
}

字符 *
__strncat_chk (字符 *d, 常量 字符 *s, size_t n, size_t dl)
{
  如果 (strlen (d) + strnlen (s, n) >= dl)
    __chk_fail ();
  返回 strncat (d, s, n);
}

字符 *
__strncpy_chk (字符 *d, 常量 字符 *s, size_t n, size_t dl)
{
  如果 (n > dl)
    __chk_fail ();
  返回 strncpy (d, s, n);
}

整数
__sprintf_chk (字符 *s, 整数 flag, size_t slen, 常量 字符 *fmt, ...)
{
  va_list ap;
  整数 r;

  (空) flag;
  va_start (ap, fmt);
  r = vsnprintf (s, slen, fmt, ap);
  va_end (ap);
  如果 (r < 0 || (size_t) r >= slen)
    __chk_fail ();
  返回 r;
}

整数
__vsprintf_chk (字符 *s, 整数 flag, size_t slen, 常量 字符 *fmt, va_list ap)
{
  整数 r;

  (空) flag;
  r = vsnprintf (s, slen, fmt, ap);
  如果 (r < 0 || (size_t) r >= slen)
    __chk_fail ();
  返回 r;
}

整数
__snprintf_chk (字符 *s, size_t maxlen, 整数 flag, size_t slen,
		常量 字符 *fmt, ...)
{
  va_list ap;
  整数 r;

  (空) flag;
  如果 (maxlen > slen)
    __chk_fail ();
  va_start (ap, fmt);
  r = vsnprintf (s, maxlen, fmt, ap);
  va_end (ap);
  返回 r;
}

整数
__vsnprintf_chk (字符 *s, size_t maxlen, 整数 flag, size_t slen,
		 常量 字符 *fmt, va_list ap)
{
  (空) flag;
  如果 (maxlen > slen)
    __chk_fail ();
  返回 vsnprintf (s, maxlen, fmt, ap);
}

字符 *
__gets_chk (字符 *buf, size_t size)
{
  size_t i = 0;
  整数 c;

  当 ((c = getchar ()) != EOF && c != '\n')
    {
      如果 (i + 1 >= size)
	__chk_fail ();
      buf[i++] = (字符) c;
    }
  buf[i] = '\0';
  返回 i || c != EOF ? buf : NULL;
}

/* ------------------------------------------------------------------ */
/* newlib stdio 内部入口（winsup 头里仍声明，外部程序也可能调用）          */
/* ------------------------------------------------------------------ */

整数
__srget (FILE *f)
{
  返回 getc (f);
}

整数
__srget_r (结构体 _reent *r, FILE *f)
{
  (空) r;
  返回 getc (f);
}

整数
__swbuf (整数 c, FILE *f)
{
  返回 putc (c, f);
}

整数
__swbuf_r (结构体 _reent *r, 整数 c, FILE *f)
{
  (空) r;
  返回 putc (c, f);
}

空
__fp_lock_all (空)
{
}

空
__fp_unlock_all (空)
{
}

ssize_t
__getline (字符 **lineptr, size_t *n, FILE *stream)
{
  返回 getline (lineptr, n, stream);
}

整数
fcloseall (空)
{
  /* musl 不维护全局 FILE 链，无法逐个关闭；保持旧 ABI 返回 0。 */
  返回 0;
}

整数
_fscanf_r (结构体 _reent *r, FILE *f, 常量 字符 *fmt, ...)
{
  va_list ap;
  整数 ret;

  (空) r;
  va_start (ap, fmt);
  ret = vfscanf (f, fmt, ap);
  va_end (ap);
  返回 ret;
}

整数
fiprintf (FILE *f, 常量 字符 *fmt, ...)
{
  va_list ap;
  整数 ret;

  va_start (ap, fmt);
  ret = vfprintf (f, fmt, ap);
  va_end (ap);
  返回 ret;
}

整数
iprintf (常量 字符 *fmt, ...)
{
  va_list ap;
  整数 ret;

  va_start (ap, fmt);
  ret = vfprintf (stdout, fmt, ap);
  va_end (ap);
  返回 ret;
}

整数
siprintf (字符 *s, 常量 字符 *fmt, ...)
{
  va_list ap;
  整数 ret;

  va_start (ap, fmt);
  ret = vsprintf (s, fmt, ap);
  va_end (ap);
  返回 ret;
}

整数
vfiprintf (FILE *f, 常量 字符 *fmt, va_list ap)
{
  返回 vfprintf (f, fmt, ap);
}

字符 *
vasnprintf (字符 *buf, size_t *lenp, 常量 字符 *fmt, va_list ap)
{
  va_list ap2;
  整数 r;
  size_t need;

  va_copy (ap2, ap);
  r = vsnprintf (buf, lenp && buf ? *lenp : 0, fmt, ap2);
  va_end (ap2);
  如果 (r < 0)
    返回 NULL;
  need = (size_t) r + 1;
  如果 (buf && lenp && need <= *lenp)
    {
      *lenp = need;
      返回 buf;
    }
  {
    字符 *p = malloc (need);
    如果 (!p)
      返回 NULL;
    vsnprintf (p, need, fmt, ap);
    free (buf);
    如果 (lenp)
      *lenp = need;
    返回 p;
  }
}

字符 *
asnprintf (字符 *buf, size_t *lenp, 常量 字符 *fmt, ...)
{
  va_list ap;
  字符 *ret;

  va_start (ap, fmt);
  ret = vasnprintf (buf, lenp, fmt, ap);
  va_end (ap);
  返回 ret;
}

结构体 funopen_cb
{
  空 *cookie;
  整数 (*readfn) (空 *, 字符 *, 整数);
  整数 (*writefn) (空 *, 常量 字符 *, 整数);
  long long (*seekfn) (空 *, long long, 整数);
  整数 (*closefn) (空 *);
};

静态 ssize_t
funopen_read (空 *c, 字符 *buf, size_t n)
{
  结构体 funopen_cb *cb = (结构体 funopen_cb *) c;

  返回 cb->readfn ? cb->readfn (cb->cookie, buf, (整数) n) : -1;
}

静态 ssize_t
funopen_write (空 *c, 常量 字符 *buf, size_t n)
{
  结构体 funopen_cb *cb = (结构体 funopen_cb *) c;

  返回 cb->writefn ? cb->writefn (cb->cookie, buf, (整数) n) : -1;
}

静态 整数
funopen_seek (空 *c, off_t *off, 整数 whence)
{
  结构体 funopen_cb *cb = (结构体 funopen_cb *) c;
  long long r;

  如果 (!cb->seekfn)
    返回 -1;
  r = cb->seekfn (cb->cookie, (long long) *off, whence);
  如果 (r < 0)
    返回 -1;
  *off = (off_t) r;
  返回 0;
}

静态 整数
funopen_close (空 *c)
{
  结构体 funopen_cb *cb = (结构体 funopen_cb *) c;
  整数 r = cb->closefn ? cb->closefn (cb->cookie) : 0;

  free (cb);
  返回 r;
}

FILE *
funopen (常量 空 *cookie,
	 整数 (*readfn) (空 *, 字符 *, 整数),
	 整数 (*writefn) (空 *, 常量 字符 *, 整数),
	 long long (*seekfn) (空 *, long long, 整数),
	 整数 (*closefn) (空 *))
{
  cookie_io_functions_t io;
  结构体 funopen_cb *cb = malloc (大小 (*cb));

  如果 (!cb)
    返回 NULL;
  cb->cookie = (空 *) cookie;
  cb->readfn = readfn;
  cb->writefn = writefn;
  cb->seekfn = seekfn;
  cb->closefn = closefn;
  io.read = funopen_read;
  io.write = funopen_write;
  io.seek = funopen_seek;
  io.close = funopen_close;
  {
    FILE *f = fopencookie (cb, "r+", io);
    如果 (!f)
      free (cb);
    返回 f;
  }
}

/* ------------------------------------------------------------------ */
/* 数值转换（newlib 扩展）                                              */
/* ------------------------------------------------------------------ */

浮点
atoff (常量 字符 *s)
{
  返回 strtof (s, NULL);
}

静态 字符 *
ecvt_impl (双精度 value, 整数 ndigit, 整数 *decpt, 整数 *sign, 字符 *buf)
{
  字符 tmp[64];
  字符 *p, *q;
  整数 e;

  如果 (ndigit < 1)
    ndigit = 1;
  如果 (ndigit > 40)
    ndigit = 40;
  snprintf (tmp, 大小 tmp, "%.*e", ndigit - 1, value);

  p = tmp;
  *sign = 0;
  如果 (*p == '-')
    {
      *sign = 1;
      p++;
    }
  否则 如果 (*p == '+')
    p++;

  q = buf;
  *q++ = *p++;
  如果 (*p == '.')
    {
      p++;
      当 (*p && *p != 'e' && (q - buf) < ndigit)
	*q++ = *p++;
    }
  当 ((q - buf) < ndigit)
    *q++ = '0';
  *q = '\0';

  e = atoi (strchr (tmp, 'e') ? strchr (tmp, 'e') + 1 : "0");
  *decpt = e + 1;
  返回 buf;
}

字符 *
ecvtbuf (双精度 value, 整数 ndigit, 整数 *decpt, 整数 *sign, 字符 *buf)
{
  返回 ecvt_impl (value, ndigit, decpt, sign, buf);
}

字符 *
fcvtbuf (双精度 value, 整数 ndigit, 整数 *decpt, 整数 *sign, 字符 *buf)
{
  字符 tmp[64];
  整数 e, total;

  如果 (ndigit < 0)
    ndigit = 0;
  snprintf (tmp, 大小 tmp, "%.0e", value);
  e = atoi (strchr (tmp, 'e') ? strchr (tmp, 'e') + 1 : "0");
  total = e + 1 + ndigit;
  如果 (total < 1)
    total = 1;
  如果 (total > 40)
    total = 40;
  返回 ecvt_impl (value, total, decpt, sign, buf);
}

字符 *
ecvtf (浮点 value, 整数 ndigit, 整数 *decpt, 整数 *sign)
{
  静态 字符 buf[64];

  返回 ecvt_impl ((双精度) value, ndigit, decpt, sign, buf);
}

字符 *
fcvtf (浮点 value, 整数 ndigit, 整数 *decpt, 整数 *sign)
{
  静态 字符 buf[64];

  返回 fcvtbuf ((双精度) value, ndigit, decpt, sign, buf);
}

字符 *
gcvtf (浮点 value, 整数 ndigit, 字符 *buf)
{
  snprintf (buf, 64, "%.*g", ndigit, (双精度) value);
  返回 buf;
}

/* ------------------------------------------------------------------ */
/* 杂项                                                                 */
/* ------------------------------------------------------------------ */

结构体 on_exit_node
{
  空 (*fn) (整数, 空 *);
  空 *arg;
  结构体 on_exit_node *next;
};

静态 结构体 on_exit_node *on_exit_list;
静态 整数 on_exit_registered;

静态 空
on_exit_run (空)
{
  结构体 on_exit_node *n = on_exit_list;

  当 (n)
    {
      结构体 on_exit_node *next = n->next;
      n->fn (0, n->arg);
      free (n);
      n = next;
    }
  on_exit_list = NULL;
}

整数
on_exit (空 (*fn) (整数, 空 *), 空 *arg)
{
  结构体 on_exit_node *n = malloc (大小 (*n));

  如果 (!n)
    返回 -1;
  n->fn = fn;
  n->arg = arg;
  n->next = on_exit_list;
  on_exit_list = n;
  如果 (!on_exit_registered)
    {
      on_exit_registered = 1;
      atexit (on_exit_run);
    }
  返回 0;
}

整数
rpmatch (常量 字符 *response)
{
  如果 (!response)
    返回 -1;
  如果 (*response == 'y' || *response == 'Y')
    返回 1;
  如果 (*response == 'n' || *response == 'N')
    返回 0;
  返回 -1;
}

/* newlib 的 BSD 风格 qsort_r（thunk 在比较函数之前）。 */
结构体 bsd_qsort_thunk
{
  整数 (*cmp) (空 *, 常量 空 *, 常量 空 *);
  空 *arg;
};

静态 整数
bsd_qsort_tramp (常量 空 *a, 常量 空 *b, 空 *p)
{
  结构体 bsd_qsort_thunk *t = (结构体 bsd_qsort_thunk *) p;

  返回 t->cmp (t->arg, a, b);
}

空
__bsd_qsort_r (空 *base, size_t n, size_t size, 空 *arg,
	       整数 (*cmp) (空 *, 常量 空 *, 常量 空 *))
{
  结构体 bsd_qsort_thunk t = { cmp, arg };

  qsort_r (base, n, size, bsd_qsort_tramp, &t);
}

/* newlib <stdlib.h> 的 BSD 随机函数；底层用 winsup 的 getentropy。 */
外部 整数 getentropy (空 *, size_t);

空
arc4random_buf (空 *buf, size_t n)
{
  无符号 字符 *p = (无符号 字符 *) buf;

  当 (n)
    {
      size_t c = n > 256 ? 256 : n;

      如果 (getentropy (p, c))
	memset (p, 0, c);
      p += c;
      n -= c;
    }
}

无符号 整数
arc4random (空)
{
  无符号 整数 r;

  arc4random_buf (&r, 大小 r);
  返回 r;
}

无符号 整数
arc4random_uniform (无符号 整数 upper)
{
  无符号 整数 r, min;

  如果 (upper < 2)
    返回 0;
  min = (0u - upper) % upper;
  做
    arc4random_buf (&r, 大小 r);
  当 (r < min);
  返回 r % upper;
}

静态 常量 字符 *常量 信号名[] = {
  "EXIT", "HUP", "INT", "QUIT", "ILL", "TRAP", "ABRT", "EMT", "FPE",
  "KILL", "BUS", "SEGV", "SYS", "PIPE", "ALRM", "TERM", "USR1", "USR2",
  "CHLD", "PWR", "WINCH", "URG", "POLL", "STOP", "TSTP", "CONT", "TTIN",
  "TTOU", "VTALRM", "PROF", "XCPU", "XFSZ", NULL
};

静态 常量 整数 信号号[] = {
  0, SIGHUP, SIGINT, SIGQUIT, SIGILL, SIGTRAP, SIGABRT, 7, SIGFPE,
  SIGKILL, SIGBUS, SIGSEGV, SIGSYS, SIGPIPE, SIGALRM, SIGTERM, SIGUSR1,
  SIGUSR2, SIGCHLD, 20, SIGWINCH, SIGURG, SIGPOLL, SIGSTOP, SIGTSTP,
  SIGCONT, SIGTTIN, SIGTTOU, SIGVTALRM, SIGPROF, SIGXCPU, SIGXFSZ, -1
};

整数
sig2str (整数 signum, 字符 *str)
{
  整数 i;

  循环 (i = 0; 信号名[i]; i++)
    如果 (信号号[i] == signum)
      {
	strcpy (str, 信号名[i]);
	返回 0;
      }
  返回 -1;
}

整数
str2sig (常量 字符 *str, 整数 *pnum)
{
  整数 i;

  如果 (!str || !*str)
    返回 -1;
  如果 (*str >= '0' && *str <= '9')
    {
      字符 *end;
      长整型 v = strtol (str, &end, 10);

      如果 (*end)
	返回 -1;
      *pnum = (整数) v;
      返回 0;
    }
  如果 (!strncmp (str, "SIG", 3))
    str += 3;
  循环 (i = 0; 信号名[i]; i++)
    如果 (!strcmp (str, 信号名[i]))
      {
	*pnum = 信号号[i];
	返回 0;
      }
  返回 -1;
}

size_t
wcslcpy (wchar_t *dst, 常量 wchar_t *src, size_t siz)
{
  size_t n = wcslen (src);

  如果 (siz)
    {
      size_t c = n < siz - 1 ? n : siz - 1;
      wmemcpy (dst, src, c);
      dst[c] = L'\0';
    }
  返回 n;
}

size_t
wcslcat (wchar_t *dst, 常量 wchar_t *src, size_t siz)
{
  size_t d = wcslen (dst);
  size_t s = wcslen (src);

  如果 (d < siz)
    {
      size_t c = s < siz - d - 1 ? s : siz - d - 1;
      wmemcpy (dst + d, src, c);
      dst[d + c] = L'\0';
    }
  返回 d + s;
}

整数
fls (整数 i)
{
  如果 (i == 0)
    返回 0;
  返回 (sizeof (i) * 8 - __builtin_clz ((无符号 整数) i));
}

整数
flsl (长整型 i)
{
  如果 (i == 0)
    返回 0;
  返回 (sizeof (i) * 8 - __builtin_clzl ((无符号 长整型) i));
}

整数
flsll (long long i)
{
  如果 (i == 0)
    返回 0;
  返回 (sizeof (i) * 8 - __builtin_clzll ((无符号 long long) i));
}

空 *
rawmemchr (常量 空 *s, 整数 c)
{
  常量 无符号 字符 *p = (常量 无符号 字符 *) s;

  当 (*p != (无符号 字符) c)
    p++;
  返回 (空 *) p;
}

字符 *
strnstr (常量 字符 *s, 常量 字符 *find, size_t slen)
{
  size_t flen;

  如果 (!*find)
    返回 (字符 *) s;
  flen = strlen (find);
  当 (slen >= flen && *s)
    {
      如果 (!memcmp (s, find, flen))
	返回 (字符 *) s;
      s++;
      slen--;
    }
  返回 NULL;
}

整数
timingsafe_bcmp (常量 空 *b1, 常量 空 *b2, size_t n)
{
  常量 无符号 字符 *p1 = (常量 无符号 字符 *) b1;
  常量 无符号 字符 *p2 = (常量 无符号 字符 *) b2;
  无符号 字符 r = 0;

  当 (n--)
    r |= *p1++ ^ *p2++;
  返回 r != 0;
}

整数
timingsafe_memcmp (常量 空 *b1, 常量 空 *b2, size_t n)
{
  常量 无符号 字符 *p1 = (常量 无符号 字符 *) b1;
  常量 无符号 字符 *p2 = (常量 无符号 字符 *) b2;
  无符号 字符 gt = 0, eq = 1;

  当 (n--)
    {
      无符号 字符 c1 = *p1++, c2 = *p2++;

      gt |= (c1 > c2) & eq;
      eq &= (c1 == c2);
    }
  返回 gt ? 1 : (eq ? 0 : -1);
}

整数
isascii_l (整数 c, locale_t loc)
{
  (空) loc;
  返回 c >= 0 && c < 128;
}

整数
toascii_l (整数 c, locale_t loc)
{
  (空) loc;
  返回 c & 0x7f;
}

/* ------------------------------------------------------------------ */
/* locale 变体：musl 没有 *_l，忽略 locale 直接调用基础实现               */
/* ------------------------------------------------------------------ */

长整型
strtol_l (常量 字符 *nptr, 字符 **endptr, 整数 base, locale_t loc)
{
  (空) loc;
  返回 strtol (nptr, endptr, base);
}

无符号 长整型
strtoul_l (常量 字符 *nptr, 字符 **endptr, 整数 base, locale_t loc)
{
  (空) loc;
  返回 strtoul (nptr, endptr, base);
}

long long
strtoll_l (常量 字符 *nptr, 字符 **endptr, 整数 base, locale_t loc)
{
  (空) loc;
  返回 strtoll (nptr, endptr, base);
}

无符号 long long
strtoull_l (常量 字符 *nptr, 字符 **endptr, 整数 base, locale_t loc)
{
  (空) loc;
  返回 strtoull (nptr, endptr, base);
}

长整型
wcstol_l (常量 wchar_t *nptr, wchar_t **endptr, 整数 base, locale_t loc)
{
  (空) loc;
  返回 wcstol (nptr, endptr, base);
}

无符号 长整型
wcstoul_l (常量 wchar_t *nptr, wchar_t **endptr, 整数 base, locale_t loc)
{
  (空) loc;
  返回 wcstoul (nptr, endptr, base);
}

long long
wcstoll_l (常量 wchar_t *nptr, wchar_t **endptr, 整数 base, locale_t loc)
{
  (空) loc;
  返回 wcstoll (nptr, endptr, base);
}

无符号 long long
wcstoull_l (常量 wchar_t *nptr, wchar_t **endptr, 整数 base, locale_t loc)
{
  (空) loc;
  返回 wcstoull (nptr, endptr, base);
}

双精度
wcstod_l (常量 wchar_t *nptr, wchar_t **endptr, locale_t loc)
{
  (空) loc;
  返回 wcstod (nptr, endptr);
}

浮点
wcstof_l (常量 wchar_t *nptr, wchar_t **endptr, locale_t loc)
{
  (空) loc;
  返回 wcstof (nptr, endptr);
}

long double
wcstold_l (常量 wchar_t *nptr, wchar_t **endptr, locale_t loc)
{
  (空) loc;
  返回 wcstold (nptr, endptr);
}

/* ------------------------------------------------------------------ */
/* math 兼容                                                            */
/* ------------------------------------------------------------------ */

整数
__fpclassifyd (双精度 x)
{
  返回 __fpclassify (x);
}

整数
__signbitd (双精度 x)
{
  返回 __signbit (x);
}

双精度
gamma (双精度 x)
{
  返回 lgamma (x);
}

双精度
gamma_r (双精度 x, 整数 *signgamp)
{
  返回 lgamma_r (x, signgamp);
}

浮点
gammaf (浮点 x)
{
  返回 lgammaf (x);
}

浮点
gammaf_r (浮点 x, 整数 *signgamp)
{
  返回 lgammaf_r (x, signgamp);
}

双精度 complex
clog10 (双精度 complex z)
{
  返回 clog (z) / log (10.0);
}

浮点 complex
clog10f (浮点 complex z)
{
  返回 clogf (z) / logf (10.0f);
}

双精度
infinity (空)
{
  返回 (双精度) INFINITY;
}

浮点
infinityf (空)
{
  返回 INFINITY;
}

/* ------------------------------------------------------------------ */
/* fenv 扩展（newlib libm/machine/shared_x86 的 GNU 扩展）               */
/* ------------------------------------------------------------------ */

/* x86 fenv_t 布局（与 musl x86_64 bits/fenv.h 一致）。 */
静态 常量 fenv_t fe_dfl_env_obj = {
  .__control_word = 0x037f,
  .__mxcsr = 0x1f80
};

静态 常量 fenv_t fe_nomask_env_obj = {
  .__control_word = 0x0340,
  .__mxcsr = 0x0000
};

常量 fenv_t *_fe_dfl_env = &fe_dfl_env_obj;
常量 fenv_t *_fe_nomask_env = &fe_nomask_env_obj;

#define FE_CW_ROUND_MASK 0x0c00
#define FE_CW_PREC_MASK  0x0300
#define FE_CW_PREC_SHIFT 8
#define FE_SSE_SHIFT     7

整数
fegetexcept (空)
{
  无符号 short cw;

  __asm__ volatile ("fnstcw %0" : "=m" (cw));
  返回 (~cw) & FE_ALL_EXCEPT;
}

整数
feenableexcept (整数 excepts)
{
  无符号 short cw, old_cw;
  无符号 整数 mxcsr = 0;

  如果 (excepts & ~FE_ALL_EXCEPT)
    返回 -1;

  __asm__ volatile ("fnstcw %0" : "=m" (old_cw));
  __asm__ volatile ("stmxcsr %0" : "=m" (mxcsr));
  cw = old_cw & ~excepts;
  mxcsr &= ~((无符号 整数) excepts << FE_SSE_SHIFT);
  __asm__ volatile ("fldcw %0" : : "m" (cw));
  __asm__ volatile ("ldmxcsr %0" : : "m" (mxcsr));
  返回 (~old_cw) & FE_ALL_EXCEPT;
}

整数
fedisableexcept (整数 excepts)
{
  无符号 short cw, old_cw;
  无符号 整数 mxcsr = 0;

  如果 (excepts & ~FE_ALL_EXCEPT)
    返回 -1;

  __asm__ volatile ("fnstcw %0" : "=m" (old_cw));
  __asm__ volatile ("stmxcsr %0" : "=m" (mxcsr));
  cw = old_cw | excepts;
  mxcsr |= (无符号 整数) excepts << FE_SSE_SHIFT;
  __asm__ volatile ("fldcw %0" : : "m" (cw));
  __asm__ volatile ("ldmxcsr %0" : : "m" (mxcsr));
  返回 (~old_cw) & FE_ALL_EXCEPT;
}

整数
fegetprec (空)
{
  无符号 short cw;

  __asm__ volatile ("fnstcw %0" : "=m" (cw));
  返回 (cw & FE_CW_PREC_MASK) >> FE_CW_PREC_SHIFT;
}

整数
fesetprec (整数 prec)
{
  无符号 short cw;

  如果 (prec < 0 || prec > 3)
    返回 0;
  __asm__ volatile ("fnstcw %0" : "=m" (cw));
  cw = (cw & ~FE_CW_PREC_MASK) | ((无符号 short) prec << FE_CW_PREC_SHIFT);
  __asm__ volatile ("fldcw %0" : : "m" (cw));
  返回 1;
}

/* ------------------------------------------------------------------ */
/* dbm（newlib ndbm 的兼容占位；M5 只保证 ABI 符号存在）                  */
/* ------------------------------------------------------------------ */

类型定义 结构体
{
  空 *dptr;
  整数 dsize;
} ry_datum;

类型定义 空 DBM;

整数
dbm_clearerr (DBM *db)
{
  (空) db;
  返回 0;
}

空
dbm_close (DBM *db)
{
  (空) db;
}

整数
dbm_delete (DBM *db, ry_datum key)
{
  (空) db;
  (空) key;
  errno = ENOSYS;
  返回 -1;
}

整数
dbm_error (DBM *db)
{
  (空) db;
  返回 0;
}

ry_datum
dbm_fetch (DBM *db, ry_datum key)
{
  ry_datum r = { NULL, 0 };

  (空) db;
  (空) key;
  errno = ENOSYS;
  返回 r;
}

ry_datum
dbm_firstkey (DBM *db)
{
  ry_datum r = { NULL, 0 };

  (空) db;
  errno = ENOSYS;
  返回 r;
}

ry_datum
dbm_nextkey (DBM *db)
{
  ry_datum r = { NULL, 0 };

  (空) db;
  errno = ENOSYS;
  返回 r;
}

DBM *
dbm_open (常量 字符 *file, 整数 flags, mode_t mode)
{
  (空) file;
  (空) flags;
  (空) mode;
  errno = ENOSYS;
  返回 NULL;
}

整数
dbm_store (DBM *db, ry_datum key, ry_datum content, 整数 flags)
{
  (空) db;
  (空) key;
  (空) content;
  (空) flags;
  errno = ENOSYS;
  返回 -1;
}

整数
dbm_dirfno (DBM *db)
{
  (空) db;
  返回 -1;
}
