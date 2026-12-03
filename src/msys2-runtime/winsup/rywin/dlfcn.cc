/* dlfcn.cc

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include <psapi.h>
#include <stdlib.h>
#include <dlfcn.h>
#include <ctype.h>
#include <wctype.h>
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#include "perprocess.h"
#include "cygtls.h"
#include "tls_pbuf.h"
#include "ntdll.h"
#include "shared_info.h"
#include "dll_init.h"
#include "pathfinder.h"

/* Dumb allocator using memory from tmp_pathbuf.w_get ().

   Does not reuse free'd memory areas.  Instead, memory
   is released when the tmp_pathbuf goes out of scope.

   ATTENTION: Requesting memory from an instance of tmp_pathbuf breaks
   when another instance on a newer stack frame has provided memory. */
类 tmp_pathbuf_allocator
  : 公开 allocator_interface
{
  tmp_pathbuf & tp_;
  联合体
    {
      PWCHAR wideptr;
      空 * voidptr;
      字符 * byteptr;
    }    freemem_;
  size_t freesize_;

  /* allocator_interface */
  虚函数 空 * alloc (size_t need)
  {
    如果 (need == 0)
      need = 1; /* GNU-ish */
    size_t chunksize = NT_MAX_PATH * 大小 (WCHAR);
    如果 (need > chunksize)
      api_fatal ("temporary buffer too small for %d bytes", need);
    如果 (need > freesize_)
      {
	/* skip remaining, use next chunk */
	freemem_.wideptr = tp_.w_get ();
	freesize_ = chunksize;
      }

    空 * ret = freemem_.voidptr;

    /* adjust remaining, aligned at 8 byte boundary */
    need = need + 7 - (need - 1) % 8;
    freemem_.byteptr += need;
    如果 (need > freesize_)
      freesize_ = 0;
    否则
      freesize_ -= need;

    返回 ret;
  }

  /* allocator_interface */
  虚函数 空 free (空 *)
  {
    /* no-op: released by tmp_pathbuf at end of scope */
  }

  tmp_pathbuf_allocator ();
  tmp_pathbuf_allocator (tmp_pathbuf_allocator 常量 &);
  tmp_pathbuf_allocator & 运算符 = (tmp_pathbuf_allocator 常量 &);

公开:
  /* use tmp_pathbuf of current stack frame */
  tmp_pathbuf_allocator (tmp_pathbuf & tp)
    : allocator_interface ()
    , tp_ (tp)
    , freemem_ ()
    , freesize_ (0)
  {}
};

静态 空
set_dl_error (常量 字符 *str)
{
  strcpy (_my_tls.locals.dl_buffer, strerror (get_errno ()));
  _my_tls.locals.dl_error = 1;
}

/* Identify basename and baselen within name,
   return true if there is a dir in name. */
静态 布尔类型
spot_basename (常量 字符 * &basename, 整数 &baselen, 常量 字符 * name)
{
  basename = strrchr (name, '/');
  basename = basename ? basename + 1 : name;
  baselen = name + strlen (name) - basename;
  返回 basename > name;
}

/* Setup basenames using basename and baselen,
   return true if basenames do have some suffix. */
静态 空
collect_basenames (pathfinder::basenamelist & basenames,
		   常量 字符 * basename, 整数 baselen)
{
  /* like strrchr (basename, '.'), but limited to baselen */
  常量 字符 *suffix = basename + baselen;
  当 (--suffix >= basename)
    如果 (*suffix == '.')
      中断;

  整数 suffixlen;
  如果 (suffix >= basename)
    suffixlen = basename + baselen - suffix;
  否则
    {
      suffixlen = 0;
      suffix = NULL;
    }

  字符 常量 * ext = "";
  /* Without some suffix, reserve space for a trailing dot to override
     GetModuleHandleExA's automatic adding of the ".dll" suffix. */
  整数 extlen = suffix ? 0 : 1;

  /* If we have the ".so" suffix, ... */
  如果 (suffixlen == 3 && !strncmp (suffix, ".so", 3))
    {
      /* ... keep the basename with original suffix, before ... */
      basenames.appendv (basename, baselen, NULL);
      /* ... replacing the ".so" with the ".dll" suffix. */
      baselen -= 3;
      ext = ".dll";
      extlen = 4;
    }
  /* If the basename starts with "lib", ... */
  如果 (!strncmp (basename, "lib", 3))
    {
#ifdef __日月系统__
      /* ... replace "lib" with "msys-", before ... */
      basenames.appendv ("msys-", 5, basename+3, baselen-3, ext, extlen, NULL);
#else
      /* ... replace "lib" with "cyg", before ... */
      basenames.appendv ("cyg", 3, basename+3, baselen-3, ext, extlen, NULL);
#endif
    }
  /* ... using original basename with new suffix. */
  basenames.appendv (basename, baselen, ext, extlen, NULL);
}

/* Identify dir of current executable into exedirbuf using wpathbuf buffer.
   Return length of exedirbuf on success, or zero on error. */
静态 整数
get_exedir (字符 * exedirbuf, 宽字符 * wpathbuf)
{
  /* Unless we have a special cygwin loader, there is no such thing like
     DT_RUNPATH on Windows we can use to search for dlls, except for the
     directory of the main executable. */
  *exedirbuf = '\0';

  宽字符 * wlastsep = wcpcpy (wpathbuf, global_progname);
  /* like wcsrchr(L'\\'), but we know the wcslen already */
  当 (--wlastsep > wpathbuf)
    如果 (*wlastsep == L'\\')
      中断;
  如果 (wlastsep <= wpathbuf)
    返回 0;
  *wlastsep = L'\0';

  如果 (mount_table->conv_to_posix_path (wpathbuf, exedirbuf, 0))
    返回 0;

  返回 strlen (exedirbuf);
}

外部 "C" 空 *
dlopen (常量 字符 *name, 整数 flags)
{
  空 *ret = NULL;

  做
    {
      如果 (name == NULL || *name == '\0')
	{
	  ret = (空 *) GetModuleHandle (NULL); /* handle for the current module */
	  如果 (!ret)
	    __seterrno ();
	  中断;
	}

      DWORD nodelete = (flags & RTLD_NODELETE) ? GET_MODULE_HANDLE_EX_FLAG_PIN
					       : 0;

      tmp_pathbuf tp; /* single one per stack frame */
      tmp_pathbuf_allocator allocator (tp);
      pathfinder::basenamelist basenames (allocator);

      常量 字符 *basename;
      整数 baselen;
      布尔类型 have_dir = spot_basename (basename, baselen, name);
      collect_basenames (basenames, basename, baselen);

      /* handle for the named library */
      path_conv real_filename;
      宽字符 *wpath = tp.w_get ();
      字符 *cpath = tp.c_get ();

      pathfinder finder (allocator, basenames); /* eats basenames */

      如果 (have_dir)
	{
	  整数 dirlen = basename - 1 - name;

	  /* if the specified dir is x/lib, and the current executable
	     dir is x/bin, do the /lib -> /bin mapping, which is the
	     same actually as adding the executable dir */
	  如果 (dirlen >= 4 && !strncmp (name + dirlen - 4, "/lib", 4))
	    {
	      整数 exedirlen = get_exedir (cpath, wpath);
	      如果 (exedirlen == dirlen &&
		  !strncmp (cpath, name, dirlen - 4) &&
		  !strcmp (cpath + dirlen - 4, "/bin"))
		finder.add_searchdir (cpath, exedirlen);
	    }

	  /* search the specified dir */
	  finder.add_searchdir (name, dirlen);
	}
      否则
	{
	  /* NOTE: The Windows loader (for linked dlls) does
	     not use the LD_LIBRARY_PATH environment variable. */
	  finder.add_envsearchpath ("LD_LIBRARY_PATH");

	  /* Finally we better have some fallback. */
	  finder.add_searchdir ("/usr/bin", 8);
	  finder.add_searchdir ("/usr/lib", 8);
	}

      /* now search the file system */
      如果 (!finder.find (pathfinder::
			exists_and_not_dir (real_filename,
					    PC_SYM_FOLLOW | PC_POSIX)))
	{
	  /* If nothing worked, create a relative path from the original
	     incoming filename and let LoadLibrary search for it using the
	     system default DLL search path. */
	  real_filename.check (name, PC_SYM_FOLLOW | PC_NOFULL | PC_NULLEMPTY);
	  如果 (real_filename.error)
	    中断;
	}

      real_filename.get_wide_win32_path (wpath);
      /* Check if the last path component contains a dot.  If so,
	 leave the filename alone.  Otherwise add a trailing dot
	 to override LoadLibrary's automatic adding of a ".dll" suffix. */
      宽字符 *last_bs = wcsrchr (wpath, L'\\') ?: wpath;
      如果 (last_bs && !wcschr (last_bs, L'.'))
	wcscat (last_bs, L".");

      如果 (flags & RTLD_NOLOAD)
	{
	  GetModuleHandleExW (nodelete, wpath, (HMODULE *) &ret);
	  如果 (ret)
	    中断;
	}

      ret = (空 *) LoadLibraryW (wpath);
      /* reference counting */
      如果 (ret)
	{
	  dll *d = dlls.find (ret, 真);
	  如果 (d)
	    {
	      /* count == INT_MIN is used to specify RTLD_NODELETE */
	      如果 (d->count == INT_MIN || nodelete)
		d->count = INT_MIN;
	      否则
		++d->count;
	    }
	  否则
	    {
	      /* All Cygwin DLLs loaded or linked into this process get a dll
	         record when they call dll_dllcrt0 on init.  So if we don't
		 find the dll it's a native DLL.  Add it as DLL_NATIVE.
		 Simply restore the LoadLibrary count after fork.  Don't care
		 where they are loaded to, don't try to fix up their data and
		 bss segments after fork, and don't run dtors. */
	      dlls.alloc ((HMODULE) ret, user_data, DLL_NATIVE);
	    }
	}

      如果 (ret && nodelete)
	GetModuleHandleExW (nodelete, wpath, (HMODULE *) &ret);

      如果 (!ret)
	__seterrno ();
    }
  当 (0);

  如果 (!ret)
    set_dl_error ("dlopen");
  debug_printf ("ret %p", ret);

  返回 ret;
}

外部 "C" 空 *
dlsym (空 *handle, 常量 字符 *name)
{
  空 *ret = NULL;

  如果 (handle == RTLD_DEFAULT)
    { /* search all modules */
      HMODULE *modules;
      tmp_pathbuf tp;
      DWORD size;

      modules = (HMODULE *) tp.w_get ();
      如果 (!EnumProcessModules (GetCurrentProcess (), modules,
			       2 * NT_MAX_PATH, &size))
	__seterrno ();
      否则
	循环 (uint32_t i = 0; i < size / 大小 (HMODULE); ++i)
	  如果 ((ret = (空 *) GetProcAddress (modules[i], name)))
	    中断;
    }
  否则
    {
      ret = (空 *) GetProcAddress ((HMODULE) handle, name);
      如果 (!ret)
	__seterrno ();
    }
  如果 (!ret)
    set_dl_error ("dlsym");
  debug_printf ("ret %p", ret);
  返回 ret;
}

外部 "C" 整数
dlclose (空 *handle)
{
  整数 ret = 0;
  如果 (handle != GetModuleHandle (NULL))
    {
      /* Reference counting.
	 count == INT_MIN is used to specify RTLD_NODELETE */
      dll *d = dlls.find (handle, 真);
      如果 (!d || (d->count <= 0 && d->count != INT_MIN))
	{
	  errno = ENOENT;
	  ret = -1;
	}
      否则 如果 (d->count != INT_MIN)
	{
	  --d->count;
	  /* Native DLLs don't call cygwin_detach_dll so they have to be
	     detached explicitely. */
	  如果 (d->type == DLL_NATIVE && d->count <= 0)
	    dlls.detach (handle);
	  如果 (!FreeLibrary ((HMODULE) handle))
	    {
	      __seterrno ();
	      ret = -1;
	    }
	}
    }
  如果 (ret)
    set_dl_error ("dlclose");
  返回 ret;
}

外部 "C" 字符 *
dlerror ()
{
  字符 *res;
  如果 (!_my_tls.locals.dl_error)
    res = NULL;
  否则
    {
      _my_tls.locals.dl_error = 0;
      res = _my_tls.locals.dl_buffer;
    }
  返回 res;
}

外部 "C" 整数
dladdr (常量 空 *addr, Dl_info *info)
{
  HMODULE hModule;
  BOOL ret = GetModuleHandleEx (GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT|
				GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
				(LPCSTR) addr,
				&hModule);
  如果 (!ret)
    返回 0;

  /* Module handle happens to be equal to it's base load address. */
  info->dli_fbase = hModule;

  /* Get the module filename.  This pathname may be in short-, long- or //?/
     format, depending on how it was specified when loaded, but we assume this
     is always an absolute pathname. */
  tmp_pathbuf tp;
  PWCHAR fname = tp.w_get ();
  DWORD length = GetModuleFileNameW (hModule, fname, NT_MAX_PATH);
  如果 ((length == 0) || (length == NT_MAX_PATH))
    返回 0;

  /* Convert to a cygwin pathname */
  断言 (大小 (info->dli_fname) == PATH_MAX);
  ssize_t conv = rywin_conv_path (CCP_WIN_W_TO_POSIX | CCP_ABSOLUTE, fname,
				   info->dli_fname, PATH_MAX);
  如果 (conv)
    返回 0;

  /* Always indicate no symbol matching addr could be found. */
  info->dli_sname = NULL;
  info->dli_saddr = NULL;

  返回 1;
}
