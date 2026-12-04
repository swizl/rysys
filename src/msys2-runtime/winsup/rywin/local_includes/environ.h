/* environ.h: Declarations for environ manipulation

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

/* Initialize the environment */
空 environ_init (字符 **, 整数);

/* The structure below is used to control conversion to/from posix-style
   file specs.  Currently, only PATH and HOME are converted, but PATH
   needs to use a "convert path list" function while HOME needs a simple
   "convert to posix/win32".  */
结构体 win_env
  {
    常量 字符 *name;
    size_t namelen;
    字符 *posix;
    字符 *native;
    ssize_t (*toposix) (常量 空 *, 空 *, size_t);
    ssize_t (*towin32) (常量 空 *, 空 *, size_t);
    布尔类型 immediate, skip_if_empty;
    空 add_cache (常量 字符 *in_posix, 常量 字符 *in_native = NULL);
    常量 字符 * get_native () 常量 {返回 native ? native + namelen : NULL;}
    常量 字符 * get_posix () 常量 {返回 posix ? posix : NULL;}
    结构体 win_env& 运算符 = (结构体 win_env& x);
    空 reset () {native = posix = NULL;}
    ~win_env ();
  };

win_env *getwinenv (常量 字符 *name, 常量 字符 *posix = NULL, win_env * = NULL);
字符 *getwinenveq (常量 字符 *name, size_t len, 整数);

字符 **build_env (常量 字符 * 常量 *envp, PWCHAR &envblock,
			  整数 &envc, 布尔类型 need_envblock, HANDLE new_token, 布尔类型 keep_posix);

字符 **win32env_to_cygenv (PWCHAR rawenv, 布尔类型 posify);

#define ENV_CVT -1
