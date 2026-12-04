/* dlfcn.h

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef _DLFCN_H
#define _DLFCN_H

#include <sys/cdefs.h>
#include <limits.h>

#ifdef __cplusplus
外部 "C" {
#endif

/* declarations used for dynamic linking support routines */
外部 空 *dlopen (常量 字符 *, 整数);
外部 空 *dlsym (空 *, 常量 字符 *);
外部 整数 dlclose (空 *);
外部 字符 *dlerror (空);

/* specific to CYGWIN */
#define FORK_RELOAD	1
#define FORK_NO_RELOAD	0

外部 空 dlfork (整数);

/* following doesn't exist in Win32 API .... */
#define RTLD_DEFAULT    NULL

/* valid values for mode argument to dlopen */
#define RTLD_LOCAL	0	/* Symbols in this dlopen'ed obj are not     */
				/* visible to other dlopen'ed objs.          */
#define RTLD_LAZY	1	/* Lazy function call binding.               */
#define RTLD_NOW	2	/* Immediate function call binding.          */
#define RTLD_GLOBAL	4	/* Symbols in this dlopen'ed obj are visible */
				/* to other dlopen'ed objs.                  */
/* Non-standard GLIBC extensions */
#define RTLD_NODELETE	8	/* Don't unload lib in dlcose.               */
#define RTLD_NOLOAD    16	/* Don't load lib, just return handle if lib */
				/* is already loaded, NULL otherwise.        */
#define RTLD_DEEPBIND  32	/* Place lookup scope so that this lib is    */
				/* preferred over global scope.  */


#if __GNU_VISIBLE
类型定义 结构体 Dl_info Dl_info;

结构体 Dl_info
{
   字符        dli_fname[PATH_MAX];  /* Filename of defining object */
   空       *dli_fbase;            /* Load address of that object */
   常量 字符 *dli_sname;            /* Name of nearest lower symbol */
   空       *dli_saddr;            /* Exact value of nearest symbol */
};

外部 整数 dladdr (常量 空 *addr, Dl_info *info);
#endif

#ifdef __cplusplus
}
#endif

#endif /* _DLFCN_H */
