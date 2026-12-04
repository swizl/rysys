/* winf.h

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#pragma once
/* Hack for Cygwin processes.  If the Windows command line length gets slightly
   bigger than this value, the stack position is suddenly moved up by 64K for
   no apparent reason, which results in subsequent forks failing.  Since Cygwin
   processes get the full command line as argv array anyway, this only affects
   the maximum command line length of Cygwin applications which nonsensically
   have a WinMain instead of a main entry point or which use GetCommandLine. */
#define MAXCYGWINCMDLEN 30000

#define MAXWINCMDLEN 32767
#define LINE_BUF_CHUNK (MAX_PATH * 2)

类 av
{
  字符 **argv;
  整数 calloced;
 公开:
  整数 argc;
  布尔类型 win16_exe;
  av () : argv (NULL), argc (0) {}
  av (整数 ac_in, 常量 字符 * 常量 *av_in)
  : calloced (0), win16_exe (假)
  {
    argv = (字符 **) cmalloc (HEAP_1_ARGV, (ac_in + 5) * 大小 (字符 *));
    如果 (argv)
      {
	argc = ac_in;
	memcpy (argv, av_in, (argc + 1) * 大小 (字符 *));
      }
  }
  空 *运算符 新建 (size_t, 空 *p) 属性 ((nothrow)) {返回 p;}
  ~av ()
  {
    如果 (argv)
      {
	循环 (整数 i = 0; i < calloced; i++)
	  cfree (argv[i]);
	cfree (argv);
      }
  }
  整数 unshift (常量 字符 *what);
  运算符 字符 **() {返回 argv;}
  空 all_calloced () {calloced = argc;}
  空 replace0_maybe (常量 字符 *arg0)
  {
    /* Note: Assumes that argv array has not yet been "unshifted" */
    如果 (!calloced)
      {
	argv[0] = cstrdup1 (arg0);
	calloced = 1;
      }
  }
  空 replace (整数 i, 常量 字符 *arg)
  {
    argv[i] = cstrdup1 (arg);
  }
  空 dup_all ()
  {
    循环 (整数 i = calloced; i < argc; i++)
      argv[i] = cstrdup1 (argv[i]);
    calloced = argc;
  }
  整数 setup (常量 字符 *, path_conv&, 常量 字符 *, 整数, 常量 字符 *常量 *,
	     布尔类型);
};

类 linebuf
{
  size_t ix;
  字符 *buf;
  size_t alloced;
 公开:
  linebuf () : ix (0), buf (NULL), alloced (0) {}
  ~linebuf () {如果 (buf) free (buf);}
  空 add (常量 字符 *, 整数);
  空 add (常量 字符 *what) {add (what, strlen (what));}
  空 prepend (常量 字符 *, 整数);
  空 finish (布尔类型);
  布尔类型 fromargv(av&, 常量 字符 *, 布尔类型);;
  运算符 size_t () 常量 { 返回 ix + 1; }
  运算符 常量 字符 * () 常量 { 返回 buf; }
  运算符 宽字符 * ()
  {
    size_t n = ix + 1;
    /* Note that this malloc'ed buffer is not freed by the destructor.
       It is up to the caller to do (or not do) that. */
    宽字符 *wbuf = (宽字符 *) malloc (大小 (宽字符) * n);
    返回 wcs (wbuf, n);
  }
  宽字符 *wcs (宽字符 *wbuf) { 返回 wcs (wbuf, ix + 1); }
  宽字符 *wcs (宽字符 *wbuf, size_t n)
  {
    如果 (n == 1)
      wbuf[0] = L'\0';
    否则
      sys_mbstowcs (wbuf, n, buf);
    返回 wbuf;
  }
};
