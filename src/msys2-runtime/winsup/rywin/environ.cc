/* environ.cc: Cygwin-adopted functions from newlib to manipulate
   process's environment.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include <userenv.h>
#include <stdlib.h>
#include <wchar.h>
#include <wctype.h>
#include <ctype.h>
#include <locale.h>
#include <assert.h>
#include <sys/param.h>
#include <rywin/version.h>
#include "pinfo.h"
#include "perprocess.h"
#include "path.h"
#include "cygerrno.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#include "cygtls.h"
#include "tls_pbuf.h"
#include "registry.h"
#include "environ.h"
#include "child_info.h"
#include "shared_info.h"
#include "ntdll.h"

/* If this is not NULL, it points to memory allocated by us. */
静态 字符 **lastenviron;

/* Parse CYGWIN options */

静态 NO_COPY 布尔类型 export_settings = 假;
静态 布尔类型 emptyenvvalues = 真;

枚举 settings
  {
    isfunc,
    setdword,
    setbool,
    setnegbool,
    setbit
  };

/* When BUF is:
   null or empty: disables globbing
   "ignorecase": enables case-insensitive globbing
   anything else: enables case-sensitive globbing */
静态 空
glob_init (常量 字符 *buf)
{
  如果 (!buf || !*buf)
    {
      allow_glob = 假;
      ignore_case_with_glob = 假;
    }
  否则 如果 (ascii_strncasematch (buf, "ignorecase", 10))
    {
      allow_glob = 真;
      ignore_case_with_glob = 真;
    }
  否则
    {
      allow_glob = 真;
      ignore_case_with_glob = 假;
    }
}

静态 空
set_proc_retry (常量 字符 *buf)
{
  child_info::retry_count = strtoul (buf, NULL, 0);
}

静态 空
set_winsymlinks (常量 字符 *buf)
{
  如果 (!buf || !*buf)
    allow_winsymlinks = WSYM_lnk;
  否则 如果 (ascii_strncasematch (buf, "lnk", 3))
    allow_winsymlinks = WSYM_lnk;
  否则 如果 (ascii_strncasematch (buf, "sys", 3))
    allow_winsymlinks = WSYM_sysfile;
  /* Make sure to try native symlinks only on systems supporting them. */
  否则 如果 (ascii_strncasematch (buf, "native", 6))
    allow_winsymlinks = ascii_strcasematch (buf + 6, "strict")
			? WSYM_nativestrict : WSYM_native;
  否则 如果 (ascii_strncasematch (buf, "deepcopy", 8))
    allow_winsymlinks = WSYM_deepcopy;
  否则
    allow_winsymlinks = WSYM_sysfile;
}

/* The structure below is used to set up an array which is used to
   parse the CYGWIN environment variable or, if enabled, options from
   the registry.  */
静态 结构体 parse_thing
  {
    常量 字符 *name;
    联合体 parse_setting
      {
	布尔类型 *b;
	DWORD *x;
	整数 *i;
	空 (*func)(常量 字符 *);
      } setting;

    枚举 settings disposition;
    字符 *remember;
    联合体 parse_values
      {
	DWORD i;
	常量 字符 *s;
      } values[2];
  } known[] NO_COPY =
{
  {"disable_pcon", {&disable_pcon}, setbool, NULL, {{假}, {真}}},
  {"emptyenvvalues", {&emptyenvvalues}, setbool, NULL, {{假}, {真}}},
  {"enable_pcon", {&disable_pcon}, setnegbool, NULL, {{真}, {假}}},
  {"error_start", {func: error_start_init}, isfunc, NULL, {{0}, {0}}},
  {"export", {&export_settings}, setbool, NULL, {{假}, {真}}},
  {"glob", {func: glob_init}, isfunc, NULL, {{0}, {s: "normal"}}},
  {"nativeinnerlinks", {&nativeinnerlinks}, setbool, NULL, {{假}, {真}}},
  {"pipe_byte", {&pipe_byte}, setbool, NULL, {{假}, {真}}},
  {"proc_retry", {func: set_proc_retry}, isfunc, NULL, {{0}, {5}}},
  {"reset_com", {&reset_com}, setbool, NULL, {{假}, {真}}},
  {"wincmdln", {&wincmdln}, setbool, NULL, {{假}, {真}}},
  {"winjitdebug", {&winjitdebug}, setbool, NULL, {{假}, {真}}},
  {"winsymlinks", {func: set_winsymlinks}, isfunc, NULL, {{0}, {0}}},
  {NULL, {0}, setdword, 0, {{0}, {0}}}
};

/* Return a possibly-quoted token.
   Returns NULL when no more tokens available.  */
静态 字符 *
strbrk(字符 *&buf)
{
  buf += strspn(buf, " \t");
  如果 (!*buf)
    返回 NULL;
  字符 *tok = buf;
  字符 *sep = buf + strcspn(buf, " \t");
  字符 *quotestart = strchr(buf, '"');
  如果 (!quotestart || quotestart > sep)
    {
      buf = sep + !!*sep;	/* Don't point beyond EOS */
      quotestart = NULL;
    }
  否则
    {
      字符 *quote = quotestart;
      sep = NULL;
      当 (!sep)
	{
	  字符 *clquote = strchr (quote + 1, '"');
	  如果 (!clquote)
	    sep = strchr (quote, '\0');
	  否则 如果 (clquote[-1] != '\\')
	    sep = clquote;
	  否则
	    {
	      memmove (clquote - 1, clquote, 1 + strchr (clquote, '\0') - clquote);
	      quote = clquote - 1;
	    }
	}
      buf = sep + 1;
      memmove (quotestart, quotestart + 1, sep - quotestart);
      sep--;
    }
  *sep = '\0';
  返回 tok;
}


/* Parse a string of the form "something=stuff somethingelse=more-stuff",
   silently ignoring unknown "somethings".  */
静态 空
parse_options (常量 字符 *inbuf)
{
  整数 istrue;
  parse_thing *k;

  如果 (inbuf == NULL)
    {
      tmp_pathbuf tp;
      字符 *newbuf = tp.c_get ();
      newbuf[0] = '\0';
      循环 (k = known; k->name != NULL; k++)
	如果 (k->remember)
	  {
	    strcat (strcat (newbuf, " "), k->remember);
	    free (k->remember);
	    k->remember = NULL;
	  }

      如果 (export_settings)
	{
	  debug_printf ("%s", newbuf + 1);
#ifdef __日月系统__
	  setenv ("MSYS", newbuf + 1, 1);
#else
	  setenv ("CYGWIN", newbuf + 1, 1);
#endif
	}
      返回;
    }

  字符 *buf = strcpy ((字符 *) alloca (strlen (inbuf) + 1), inbuf);

  当 (字符 *p = strbrk (buf))
    {
      字符 *keyword_here = p;
      如果 (!(istrue = !ascii_strncasematch (p, "no", 2)))
	p += 2;
      否则 如果 (!(istrue = *p != '-'))
	p++;

      字符 ch, *eq;
      如果 ((eq = strchr (p, '=')) != NULL || (eq = strchr (p, ':')) != NULL)
	ch = *eq, *eq++ = '\0';
      否则
	ch = 0;

      循环 (parse_thing *k = known; k->name != NULL; k++)
	如果 (ascii_strcasematch (p, k->name))
	  {
	    开关 (k->disposition)
	      {
	      情况 isfunc:
		k->setting.func ((!eq || !istrue) ?  k->values[istrue].s : eq);
		debug_printf ("%s (called func)", k->name);
		中断;
	      情况 setdword:
		如果 (!istrue || !eq)
		  *k->setting.x = k->values[istrue].i;
		否则
		  *k->setting.x = strtol (eq, NULL, 0);
		debug_printf ("%s %u", k->name, *k->setting.x);
		中断;
	      情况 setbool:
		如果 (!istrue || !eq)
		  *k->setting.b = k->values[istrue].i;
		否则
		  *k->setting.b = !!strtol (eq, NULL, 0);
		debug_printf ("%s%s", *k->setting.b ? "" : "no", k->name);
		中断;
	      情况 setnegbool:
		如果 (!istrue || !eq)
		  *k->setting.b = k->values[istrue].i;
		否则
		  *k->setting.b = !strtol (eq, NULL, 0);
		debug_printf ("%s%s", !*k->setting.b ? "" : "no", k->name);
		中断;
	      情况 setbit:
		*k->setting.x &= ~k->values[istrue].i;
		如果 (istrue || (eq && strtol (eq, NULL, 0)))
		  *k->setting.x |= k->values[istrue].i;
		debug_printf ("%s %x", k->name, *k->setting.x);
		中断;
	      }

	    整数 n = 0;
	    如果 (eq)
	      {
		*--eq = ch;
		n = eq - p;
	      }
	    p = strdup (keyword_here);
	    如果 (n > 0)
	      p[n] = ':';
	    k->remember = p;
	    中断;
	  }
      }
  debug_printf ("returning");
}

/* Helper functions for the below environment variables which have to
   be converted Win32<->POSIX. */
外部 "C" ssize_t env_PATH_to_posix (常量 空 *, 空 *, size_t);

ssize_t
env_plist_to_posix (常量 空 *win32, 空 *posix, size_t size)
{
  返回 rywin_conv_path_list (CCP_WIN_A_TO_POSIX | CCP_RELATIVE, win32,
				posix, size);
}

ssize_t
env_plist_to_win32 (常量 空 *posix, 空 *win32, size_t size)
{
  返回 rywin_conv_path_list (CCP_POSIX_TO_WIN_A | CCP_RELATIVE, posix,
				win32, size);
}

ssize_t
env_path_to_posix (常量 空 *win32, 空 *posix, size_t size)
{
  返回 rywin_conv_path (CCP_WIN_A_TO_POSIX | CCP_ABSOLUTE, win32,
			   posix, size);
}

ssize_t
env_path_to_win32 (常量 空 *posix, 空 *win32, size_t size)
{
  返回 rywin_conv_path (CCP_POSIX_TO_WIN_A | CCP_ABSOLUTE, posix,
			   win32, size);
}

#define NL(x) x, (sizeof (x) - 1)
/* List of names which are converted from dos to unix
   on the way in and back again on the way out.

   PATH needs to be here because CreateProcess uses it and gdb uses
   CreateProcess.  HOME is here because most shells use it and would be
   confused by Windows style path names.  */
静态 win_env conv_envvars[] =
  {
    {NL ("PATH="), NULL, NULL, env_PATH_to_posix, env_plist_to_win32, 真},
    {NL ("HOME="), NULL, NULL, env_path_to_posix, env_path_to_win32, 假},
    {NL ("LD_LIBRARY_PATH="), NULL, NULL,
			       env_plist_to_posix, env_plist_to_win32, 真},
    {NL ("ORIGINAL_PATH="), NULL, NULL, env_PATH_to_posix, env_plist_to_win32, 真},
    {NL ("SHELL="), NULL, NULL, env_path_to_posix, env_path_to_win32, 真, 真},
    {NL ("TMPDIR="), NULL, NULL, env_path_to_posix, env_path_to_win32, 假},
    {NL ("TMP="), NULL, NULL, env_path_to_posix, env_path_to_win32, 假},
    {NL ("TEMP="), NULL, NULL, env_path_to_posix, env_path_to_win32, 假},
    {NULL, 0, NULL, NULL, 0, 0}
  };

#define WC ((unsigned char) 1)
/* Note:  You *must* fill in this array setting the ordinal value of the first
   character of the above environment variable names to 1.
   This table is intended to speed up lookup of these variables. */

静态 常量 无符号 字符 conv_start_chars[256] =
  {
    0,        0,        0,        0,        0,        0,        0,        0,
    0,        0,        0,        0,        0,        0,        0,        0,
    0,        0,        0,        0,        0,        0,        0,        0,
    0,        0,        0,        0,        0,        0,        0,        0,
    0,        0,        0,        0,        0,        0,        0,        0,
    0,        0,        0,        0,        0,        0,        0,        0,
    0,        0,        0,        0,        0,        0,        0,        0,
    0,        0,        0,        0,        0,        0,        0,        0,
/*            A         B         C         D         E         F         G */
    0,        0,        0,        0,        0,        0,        0,        0,
    /*  72 */
/*  H         I         J         K         L         M         N         O */
    WC,       0,        0,        0,        WC,       0,        0,        WC,
    /*  80 */
/*  P         Q         R         S         T         U         V         W */
    WC,       0,        0,        WC,       WC,       0,        0,        0,
    /*  88 */
/*  x         Y         Z                                                   */
    0,        0,        0,        0,        0,        0,        0,        0,
    /*  96 */
/*            a         b         c         d         e         f         g */
    0,        0,        0,        0,        0,        0,        0,        0,
    /* 104 */
/*  h         i         j         k         l         m         n         o */
    WC,       0,        0,        0,        WC,       0,        0,        0,
    /* 112 */
/*  p         q         r         s         t         u         v         w */
    WC,       0,        0,        0,        WC,       0,        0,        0,
  };

静态 内联 字符
match_first_char (常量 字符 *s, 无符号 字符 m)
{
  返回 conv_start_chars[*(无符号 字符 *)s] & m;
}

结构体 win_env&
win_env::运算符 = (结构体 win_env& x)
{
  name = x.name;
  namelen = x.namelen;
  toposix = x.toposix;
  towin32 = x.towin32;
  immediate = 假;
  skip_if_empty = x.skip_if_empty;
  返回 *这个;
}

win_env::~win_env ()
{
  如果 (posix)
    free (posix);
  如果 (native)
    free (native);
}

空
win_env::add_cache (常量 字符 *in_posix, 常量 字符 *in_native)
{
  posix = (字符 *) realloc (posix, strlen (in_posix) + 1);
  strcpy (posix, in_posix);
  如果 (in_native)
    {
      native = (字符 *) realloc (native, namelen + 1 + strlen (in_native));
      stpcpy (stpcpy (native, name), in_native);
    }
  否则 如果 (skip_if_empty && !*in_posix)
    native = (字符 *) calloc(1, 1);
  否则
    {
      tmp_pathbuf tp;
      字符 *buf = tp.c_get ();
      towin32 (in_posix, buf, NT_MAX_PATH);
      native = (字符 *) realloc (native, namelen + 1 + strlen (buf));
      stpcpy (stpcpy (native, name), buf);
    }
  如果 (immediate && cygwin_finished_initializing)
    {
      宽字符 s[sys_mbstowcs (NULL, 0, native) + 1];
      sys_mbstowcs (s, 大小 s, native);
      /* Hack. Relies on affected variables only having ASCII names. */
      s[namelen - 1] = L'\0';
      SetEnvironmentVariableW (s, s + namelen);
    }
  debug_printf ("posix %s", posix);
  debug_printf ("native %s", native);
}


/* Check for a "special" environment variable name.  *env is the pointer
  to the beginning of the environment variable name.  *in_posix is any
  known posix value for the environment variable. Returns a pointer to
  the appropriate conversion structure.  */
win_env *
getwinenv (常量 字符 *env, 常量 字符 *in_posix, win_env *temp)
{
  如果 (!match_first_char (env, WC))
    返回 NULL;

  循环 (整数 i = 0; conv_envvars[i].name != NULL; i++)
    如果 (strncmp (env, conv_envvars[i].name, conv_envvars[i].namelen) == 0)
      {
	win_env *we = conv_envvars + i;
	常量 字符 *val;
	如果 (!environ || !(val = in_posix ?: getenv (we->name)))
	  debug_printf ("can't set native for %s since no environ yet",
			we->name);
	否则 如果 (!we->posix || strcmp (val, we->posix) != 0)
	  {
	    如果 (temp)
	      {
		*temp = *we;
		we = temp;
	      }
	    we->add_cache (val);
	  }
	返回 we;
      }
  返回 NULL;
}

/* Convert windows path specs to POSIX, if appropriate.
 */
内联 静态 空
posify_maybe (字符 **here, 常量 字符 *value, 字符 *outenv)
{
  字符 *src = *here;
  win_env *conv;

  如果 (!(conv = getwinenv (src)))
    返回;

  整数 len = strcspn (src, "=") + 1;
  如果 (conv->skip_if_empty && !src[len])
    返回;

  /* Turn all the items from c:<foo>;<bar> into their
     mounted equivalents - if there is one.  */

  memcpy (outenv, src, len);
  字符 *newvalue = outenv + len;
  如果 (!conv->toposix (value, newvalue, NT_MAX_PATH - len) || errno != EIDRM)
    conv->add_cache (newvalue, *value != '/' ? value : NULL);
  否则
    {
      /* The conversion routine removed elements from a path list so we have
	 to recalculate the windows path to remove elements there, too. */
      tmp_pathbuf tp;
      字符 *cleanvalue = tp.c_get ();
      conv->towin32 (newvalue, cleanvalue, NT_MAX_PATH);
      conv->add_cache (newvalue, cleanvalue);
    }

  debug_printf ("env var converted to %s", outenv);
  *here = strdup (outenv);
  free (src);
}

/* Returns pointer to value associated with name, if any, else NULL.
  Sets offset to be the offset of the name/value combination in the
  environment array, for use by setenv(3) and unsetenv(3).
  Explicitly removes '=' in argument name.  */

静态 字符 *
my_findenv (常量 字符 *name, 整数 *offset)
{
  整数 len;
  字符 **p;
  常量 字符 *c;

  如果 (!environ)
    返回 NULL;

  c = name;
  len = 0;
  当 (*c && *c != '=')
    {
      c++;
      len++;
    }

  循环 (p = environ; *p; ++p)
    如果 (!strncmp (*p, name, len))
      如果 (*(c = *p + len) == '=')
	{
	  *offset = p - environ;
	  返回 (字符 *) (++c);
	}
  返回 NULL;
}

/* Primitive getenv before the environment is built.  */

静态 字符 *
getearly (常量 字符 * name, 整数 *)
{
  字符 *ret;
  字符 **ptr;
  整数 len;

  如果 (spawn_info && (ptr = spawn_info->moreinfo->envp))
    {
      len = strlen (name);
      循环 (; *ptr; ptr++)
	如果 (strncasematch (name, *ptr, len) && (*ptr)[len] == '=')
	  返回 *ptr + len + 1;
    }
  否则 如果 ((len = GetEnvironmentVariableA (name, NULL, 0))
	   && (ret = (字符 *) cmalloc_abort (HEAP_2_STR, len))
	   && GetEnvironmentVariableA (name, ret, len))
    返回 ret;

  返回 NULL;
}

静态 字符 * (*findenv_func)(常量 字符 *, 整数 *) = getearly;

/* Returns ptr to value associated with name, if any, else NULL.  */

外部 "C" 字符 *
getenv (常量 字符 *name)
{
  整数 offset;
  返回 findenv_func (name, &offset);
}

/* This function is required so that newlib uses the same environment
   as Cygwin. */
外部 "C" 字符 *
_getenv_r (结构体 _reent *, 常量 字符 *name)
{
  整数 offset;
  返回 findenv_func (name, &offset);
}

/* Like getenv, but returns NULL if effective and real UID/GIDs do not match */
外部 "C" 字符 *
secure_getenv (常量 字符 *name)
{
  整数 offset;
  如果 (cygheap->user.issetuid ())
    返回 NULL;
  返回 findenv_func (name, &offset);
}

/* Return number of environment entries, including terminating NULL. */
静态 整数
envsize (常量 字符 * 常量 *in_envp)
{
  常量 字符 * 常量 *envp;

  如果 (in_envp == NULL)
    返回 0;

  循环 (envp = in_envp; *envp; envp++)
    继续;
  返回 1 + envp - in_envp;
}

/* Takes similar arguments to setenv except that overwrite is
   either -1, 0, or 1.  0 or 1 signify that the function should
   perform similarly to setenv.  Otherwise putenv is assumed. */
静态 整数
_addenv (常量 字符 *name, 常量 字符 *value, 整数 overwrite)
{
  整数 issetenv = overwrite >= 0;
  整数 offset;
  字符 *p;

  无符号 整数 valuelen = strlen (value);
  如果 ((p = my_findenv (name, &offset)))
    {				/* Already exists. */
      如果 (!overwrite)		/* Ok to overwrite? */
	返回 0;		/* No.  Wanted to add new value.  FIXME: Right return value? */

      /* We've found the offset into environ.  If this is a setenv call and
	 there is room in the current environment entry then just overwrite it.
	 Otherwise handle this case below. */
      如果 (issetenv && strlen (p) >= valuelen)
	{
	  strcpy (p, value);
	  返回 0;
	}
    }
  否则
    {				/* Create new slot. */
      整数 sz = envsize (environ);

      /* If sz == 0, we need two new slots, one for the terminating NULL. */
      整数 newsz = sz == 0 ? 2 : sz + 1;
      整数 allocsz = newsz * 大小 (字符 *);

      offset = newsz - 2;

      /* Allocate space for additional element. */
      如果 (environ == lastenviron)
	lastenviron = environ = (字符 **) realloc (lastenviron,
							    allocsz);
      否则 如果 ((lastenviron = (字符 **) realloc (lastenviron, allocsz)) != NULL)
	environ = (字符 **) memcpy (lastenviron, environ,
					     sz * 大小 (字符 *));
      如果 (!lastenviron)
	{
#ifdef DEBUGGING
	  try_to_debug ();
#endif
	  返回 -1;				/* Oops.  No more memory. */
	}

      environ[offset + 1] = NULL;	/* NULL terminate. */
    }

  字符 *envhere;
  如果 (!issetenv)
    /* Not setenv. Just overwrite existing. */
    envhere = environ[offset] = (字符 *) name;
  否则
    {				/* setenv */
      /* Look for an '=' in the name and ignore anything after that if found. */
      循环 (p = (字符 *) name; *p && *p != '='; p++)
	继续;

      整数 namelen = p - name;	/* Length of name. */
      /* Allocate enough space for name + '=' + value + '\0' */
      envhere = environ[offset] = (字符 *) malloc (namelen + valuelen + 2);
      如果 (!envhere)
	返回 -1;		/* Oops.  No more memory. */

      /* Put name '=' value into current slot. */
      memcpy (envhere, name, namelen);
      envhere[namelen] = '=';
      strcpy (envhere + namelen + 1, value);
    }

  /* Update cygwin's cache, if appropriate */
  win_env *spenv;
  如果 ((spenv = getwinenv (envhere)))
    spenv->add_cache (value);
  如果 (strcmp (name, "MSYS") == 0)
    parse_options (value);

  返回 0;
}

/* Set an environment variable */
外部 "C" 整数
putenv (字符 *str)
{
  __try
    {
      如果 (*str)
	{
	  字符 *eq = strchr (str, '=');
	  如果 (eq)
	    返回 _addenv (str, eq + 1, -1);

	  /* Remove str from the environment. */
	  unsetenv (str);
	}
      返回 0;
    }
  __except (EFAULT) {}
  __endtry
  返回 -1;
}

/* Set the value of the environment variable "name" to be
   "value".  If overwrite is set, replace any current value.  */
外部 "C" 整数
setenv (常量 字符 *name, 常量 字符 *value, 整数 overwrite)
{
  __try
    {
      如果 (!name || !*name || strchr (name, '='))
	{
	  set_errno (EINVAL);
	  __leave;
	}
      返回 _addenv (name, value, !!overwrite);
    }
  __except (EFAULT) {}
  __endtry
  返回 -1;
}

/* Delete environment variable "name".  */
外部 "C" 整数
unsetenv (常量 字符 *name)
{
  字符 **e;
  整数 offset;

  __try
    {
      如果 (!name || *name == '\0' || strchr (name, '='))
	{
	  set_errno (EINVAL);
	  __leave;
	}

      当 (my_findenv (name, &offset))	/* if set multiple times */
	/* Move up the rest of the array */
	循环 (e = environ + offset; ; e++)
	  如果 (!(*e = *(e + 1)))
	    中断;

      返回 0;
    }
  __except (EFAULT) {}
  __endtry
  返回 -1;
}

/* Clear the environment.  */
外部 "C" 整数
clearenv (空)
{
  __try
    {
      如果 (environ == lastenviron)
	{
	  free (lastenviron);
	  lastenviron = NULL;
	}
      environ = NULL;
      返回 0;
    }
  __except (EFAULT) {}
  __endtry
  返回 -1;
}

/* Minimal list of Windows vars which must be converted to uppercase.
   Either for POSIX compatibility of for backward compatibility with
   existing applications. */
静态 结构体 renv {
	常量 字符 *name;
	常量 size_t namelen;
} renv_arr[] = {
	{ NL("COMMONPROGRAMFILES=") },		// 0
	{ NL("COMSPEC=") },
#ifdef __日月系统__
	{ NL("MSYSTEM=") },			// 2
#endif /* __日月系统__ */
	{ NL("PATH=") },			// 2
	{ NL("PROGRAMFILES=") },
	{ NL("SYSTEMDRIVE=") },			// 4
	{ NL("SYSTEMROOT=") },
	{ NL("TEMP=") },			// 6
	{ NL("TMP=") },
	{ NL("WINDIR=") }			// 8
};
#define RENV_SIZE (sizeof (renv_arr) / sizeof (renv_arr[0]))

/* Set of first characters of the above list of variables. */
静态 常量 字符 idx_arr[] =
#ifdef __日月系统__
	"CMPSTW";
#else
	"CPSTW";
#endif
/* Index into renv_arr at which the variables with this specific character
   starts. */
静态 常量 整数 start_at[] = {
#ifdef __日月系统__
				0, 2, 3, 5, 7, 9
#else
				0, 2, 4, 6, 8
#endif
								};

/* Turn environment variable part of a=b string into uppercase - for some
   environment variables only. */
静态 __inline__ 空
ucenv (字符 *p, 常量 字符 *eq)
{
  /* Hopefully as quickly as possible - only upper case specific set of important
     Windows variables. */
  字符 first = cyg_toupper (*p);
  常量 字符 *idx = strchr (idx_arr, first);
  如果 (idx)
    循环 (size_t i = start_at[idx - idx_arr];
	 i < RENV_SIZE && renv_arr[i].name[0] == first;
	 ++i)
      如果 (strncasematch (p, renv_arr[i].name, renv_arr[i].namelen))
	{
	  strncpy (p, renv_arr[i].name, renv_arr[i].namelen);
	  中断;
	}
}

/* Initialize the environ array.  Look for the CYGWIN environment variable and
   set appropriate options from it.  */
空
environ_init (字符 **envp, 整数 envc)
{
  PWCHAR rawenv;
  字符 *p;
  布尔类型 envp_passed_in;

  __try
    {
      如果 (!envp)
	envp_passed_in = 0;
      否则
	{
	  envc++;
	  envc *= 大小 (字符 *);
	  字符 **newenv = (字符 **) malloc (envc);
	  memcpy (newenv, envp, envc);
	  cfree (envp);

	  /* Older applications relied on the fact that cygwin malloced elements of the
	     environment list.  */
	  envp = newenv;
	  envp_passed_in = 1;
	  跳转 out;
	}

      rawenv = GetEnvironmentStringsW ();
      如果 (!rawenv)
	{
	  system_printf ("GetEnvironmentStrings returned NULL, %E");
	  返回;
	}
      debug_printf ("GetEnvironmentStrings returned %p", rawenv);

      lastenviron = envp = win32env_to_cygenv (rawenv, 真);

      FreeEnvironmentStringsW (rawenv);

    out:
      findenv_func = (字符 * (*)(常量 字符*, 整数*)) my_findenv;
      environ = envp;
      dumper_init ();
      如果 (envp_passed_in)
	{
#ifdef __日月系统__
	  p = getenv ("MSYS");
#else
	  p = getenv ("CYGWIN");
#endif
	  如果 (p)
	    parse_options (p);
	}
    }
  __except (NO_ERROR)
    {
      api_fatal ("internal error reading the windows environment "
		 "- too many environment variables?");
    }
  __endtry
}

整数 sawTERM = 0;

字符 **
win32env_to_cygenv (PWCHAR rawenv, 布尔类型 posify)
{
  tmp_pathbuf tp;
  字符 **envp;
  整数 envc;
  字符 *newp;
  整数 i;
  常量 字符 cygterm[] = "TERM=cygwin";
  常量 字符 xterm[] = "TERM=xterm-256color";
  字符 *tmpbuf = tp.t_get ();
  PWCHAR w;

  /* Allocate space for environment + trailing NULL + CYGWIN env. */
  envp = (字符 **) malloc ((4 + (envc = 100)) * 大小 (字符 *));

  /* Current directory information is recorded as variables of the
     form "=X:=X:\foo\bar; these must be changed into something legal
     (we could just ignore them but maybe an application will
     eventually want to use them).  */
  循环 (i = 0, w = rawenv; *w != L'\0'; w = wcschr (w, L'\0') + 1, i++)
    {
      sys_wcstombs_alloc_no_path (&newp, HEAP_NOTHEAP, w);
      如果 (i >= envc)
        envp = (字符 **) realloc (envp, (4 + (envc += 100)) * 大小 (字符 *));
      envp[i] = newp;
      如果 (*newp == '=')
        *newp = '!';
      字符 *eq = strchrnul (newp, '=');
      ucenv (newp, eq);    /* uppercase env vars which need it */
      如果 (*newp == 'T' && strncmp (newp, "TERM=", 5) == 0)
	    {
	      /* backwards compatibility: override TERM=msys by TERM=cygwin */
	      如果 (strcmp (newp + 5, "msys") == 0)
		{
		  free(newp);
		  i--;
		  继续;
		}
	      sawTERM = 1;
	    }
#ifdef __日月系统__
      否则 如果 (*newp == 'M' && strncmp (newp, "MSYS=", 5) == 0)
        parse_options (newp + 5);
#else
      否则 如果 (*newp == 'C' && strncmp (newp, "CYGWIN=", 7) == 0)
        parse_options (newp + 7);
#endif
      如果 (*eq && posify)
        posify_maybe (envp + i, *++eq ? eq : --eq, tmpbuf);
      debug_printf ("%p: %s", envp[i], envp[i]);
    }

  /* If console has 24 bit color capability, TERM=xterm-256color,
     otherwise, TERM=cygwin */
  如果 (!sawTERM)
    envp[i++] = strdup (wincap.has_con_24bit_colors () ? xterm : cygterm);

  envp[i] = NULL;
  返回 envp;
}

/* Function called by qsort to sort environment strings.  */
静态 整数
env_sort (常量 空 *a, 常量 空 *b)
{
  常量 字符 **p = (常量 字符 **) a;
  常量 字符 **q = (常量 字符 **) b;

  返回 strcmp (*p, *q);
}

字符 *
getwinenveq (常量 字符 *name, size_t namelen, 整数 x)
{
  WCHAR name0[namelen - 1];
  WCHAR valbuf[32768]; /* Max size of an env.var including trailing '\0'. */

  name0[sys_mbstowcs (name0, 大小 name0, name, namelen - 1)] = L'\0';
  整数 totlen = GetEnvironmentVariableW (name0, valbuf, 32768);
  如果 (totlen > 0)
    {
      totlen = sys_wcstombs_no_path (NULL, 0, valbuf) + 1;
      如果 (x == HEAP_1_STR)
	totlen += namelen;
      否则
	namelen = 0;
      字符 *p = (字符 *) cmalloc_abort ((cygheap_types) x, totlen);
      如果 (namelen)
	strcpy (p, name);
      sys_wcstombs_no_path (p + namelen, totlen, valbuf);
      debug_printf ("using value from GetEnvironmentVariable for '%W'", name0);
      返回 p;
    }

  debug_printf ("warning: %s not present in environment", name);
  返回 NULL;
}

结构体 spenv
{
  常量 字符 *name;
  size_t namelen;
  布尔类型 force_into_environment;	/* If true, always add to env if missing */
  布尔类型 add_if_exists;		/* if true, retrieve value from cache */
  常量 字符 * (cygheap_user::*from_cygheap) (常量 字符 *, size_t);

  字符 *retrieve (布尔类型, 常量 字符 * 常量 = NULL);
};

#define env_dontadd almost_null

/* Keep this list in upper case and sorted */
静态 NO_COPY spenv spenvs[] =
{
#ifdef DEBUGGING
  {NL ("CYGWIN_DEBUG="), 假, 真, NULL},
#endif
  {NL ("HOMEDRIVE="), 假, 假, &cygheap_user::env_homedrive},
  {NL ("HOMEPATH="), 假, 假, &cygheap_user::env_homepath},
  {NL ("LOGONSERVER="), 假, 假, &cygheap_user::env_logsrv},
  {NL ("PATH="), 假, 真, NULL},
  {NL ("MSYSTEM="), 真, 真, NULL},
  {NL ("SYSTEMDRIVE="), 假, 真, NULL},
  {NL ("SYSTEMROOT="), 真, 真, &cygheap_user::env_systemroot},
  {NL ("USERDOMAIN="), 假, 假, &cygheap_user::env_domain},
  {NL ("USERNAME="), 假, 假, &cygheap_user::env_name},
  {NL ("USERPROFILE="), 假, 假, &cygheap_user::env_userprofile},
  {NL ("WINDIR="), 真, 真, &cygheap_user::env_systemroot}
};

字符 *
spenv::retrieve (布尔类型 no_envblock, 常量 字符 *常量 env)
{
  如果 (env && !ascii_strncasematch (env, name, namelen))
    返回 NULL;

  debug_printf ("no_envblock %d", no_envblock);

  如果 (from_cygheap)
    {
      常量 字符 *p;
      如果 (env && !cygheap->user.issetuid ())
	{
	  debug_printf ("duping existing value for '%s'", name);
	  /* Don't really care what it's set to if we're calling a cygwin program */
	  返回 cstrdup1 (env);
	}

      /* Calculate (potentially) value for given environment variable.  */
      p = (cygheap->user.*from_cygheap) (name, namelen);
      如果 (!p || (no_envblock && !env) || (p == env_dontadd))
	返回 env_dontadd;
      字符 *s = (字符 *) cmalloc_abort (HEAP_1_STR, namelen + strlen (p) + 1);
      strcpy (s, name);
      strcpy (s + namelen, p);
      debug_printf ("using computed value for '%s'", name);
      返回 s;
    }

  如果 (env)
    返回 cstrdup1 (env);

  返回 getwinenveq (name, namelen, HEAP_1_STR);
}

静态 内联 整数
raise_envblock (整数 new_tl, PWCHAR &envblock, PWCHAR &s)
{
  整数 tl = new_tl + 100;
  PWCHAR new_envblock =
	    (PWCHAR) realloc (envblock, (2 + tl) * 大小 (WCHAR));
  /* If realloc moves the block, move `s' with it. */
  如果 (new_envblock != envblock)
    {
      s += new_envblock - envblock;
      envblock = new_envblock;
    }
  返回 tl;
}

#define SPENVS_SIZE (sizeof (spenvs) / sizeof (spenvs[0]))

整数
env_compare (常量 空 *key, 常量 空 *memb)
{
  常量 字符 *k = *(常量 字符 **) key;
  常量 字符 *m = *(常量 字符 **) memb;

  字符 *ke = strchr (k, '=');
  字符 *me = strchr (m, '=');
  如果 (ke == NULL || me == NULL)
    返回 strcasecmp (k, m);
  整数 ret = strncasecmp (k, m, MIN (ke - k, me - m));
  如果 (!ret)
    ret = (ke - k) - (me - m);
  返回 ret;
}

/* Create a Windows-style environment block, i.e. a typical character buffer
   filled with null terminated strings, terminated by double null characters.
   Converts environment variables noted in conv_envvars into win32 form
   prior to placing them in the string.

   If new_token is set, we're going to switch the user account in
   child_info_spawn::worker.  If so, we're also fetching the Windows default
   environment for the new user, and merge it into the environment we propage
   to the child. */
字符 **
build_env (常量 字符 * 常量 *envp, PWCHAR &envblock, 整数 &envc,
	   布尔类型 no_envblock, HANDLE new_token, 布尔类型 keep_posix)
{
  PWCHAR cwinenv = NULL;
  size_t winnum = 0;
  字符 **winenv = NULL;

  整数 len, n;
  常量 字符 * 常量 *srcp;
  字符 **dstp;
  布尔类型 saw_spenv[SPENVS_SIZE] = {0};

  静态 字符 *常量 empty_env[] = { NULL };

  debug_printf ("envp %p", envp);

  如果 (!envp)
    envp = empty_env;

  /* How many elements? */
  循环 (n = 0; envp[n]; n++)
    继续;

  /* Fetch windows env and convert to POSIX-style env. */
  如果 (new_token
      && CreateEnvironmentBlock ((LPVOID *) &cwinenv, new_token, FALSE))
    {
      PWCHAR var = cwinenv;
      当 (*var)
	{
	  ++winnum;
	  var = wcschr (var, L'\0') + 1;
	}
      winenv = (字符 **) calloc (winnum + 1, 大小 (字符 *));
      如果 (winenv)
	{
	  循环 (winnum = 0, var = cwinenv;
	       *var;
	       ++winnum, var = wcschr (var, L'\0') + 1)
	    sys_wcstombs_alloc_no_path (&winenv[winnum], HEAP_NOTHEAP, var);
	}
      DestroyEnvironmentBlock (cwinenv);
      /* Eliminate variables which are already available in envp, as well as
	 the small set of crucial variables needing POSIX conversion and
	 potentially collide.  The windows env is sorted, so we can use
	 bsearch.  We're doing this first step, so the following code doesn't
	 allocate too much memory. */
      如果 (winenv)
	{
	  循环 (srcp = envp; *srcp; srcp++)
	    {
	      字符 **elem = (字符 **) bsearch (srcp, winenv, winnum,
					       大小 *winenv, env_compare);
	      如果 (elem)
		{
		  free (*elem);
		  /* Use memmove to keep array sorted.
		     winnum - (elem - winenv) copies all elements following
		     elem, including the trailing NULL pointer. */
		  memmove (elem, elem + 1,
			   (winnum - (elem - winenv)) * 大小 *elem);
		  --winnum;
		}
	    }
	  循环 (字符 **elem = winenv; *elem; elem++)
	    {
	      如果 (match_first_char (*elem, WC))
		循环 (整数 i = 0; conv_envvars[i].name != NULL; i++)
		  如果 (strncmp (*elem, conv_envvars[i].name,
			       conv_envvars[i].namelen) == 0)
		    {
		      free (*elem);
		      memmove (elem, elem + 1,
			       (winnum - (elem - winenv)) * 大小 *elem);
		      --winnum;
		      --elem;
		    }
	    }
	}
    }

  /* Allocate a new "argv-style" environ list with room for extra stuff. */
  字符 **newenv = (字符 **) cmalloc_abort (HEAP_1_ARGV, 大小 (字符 *) *
				     (n + winnum + SPENVS_SIZE + 1));

  整数 tl = 0;
  字符 **pass_dstp;
#ifdef __日月系统__
  字符 *msys2_env_conv_excl_env = NULL;
  size_t msys2_env_conv_excl_count = 0;
#endif
  字符 **pass_env = (字符 **) alloca (大小 (字符 *)
				      * (n + winnum + SPENVS_SIZE + 1));
  /* Iterate over input list, generating a new environment list and refreshing
     "special" entries, if necessary. */
  循环 (srcp = envp, dstp = newenv, pass_dstp = pass_env; *srcp; srcp++)
    {
      布尔类型 calc_tl = !no_envblock;
#ifdef __日月系统__
      如果 (ascii_strncasematch(*srcp, "MSYS=", 5))
        {
          parse_options (*srcp + 5);
	}
      否则 如果 (!keep_posix)
        {
          /* Don't pass timezone environment to non-msys applications */
          如果 (ascii_strncasematch(*srcp, "TZ=", 3))
            {
              常量 字符 *v = *srcp + 3;
              如果 (*v == ':')
                跳转 next1;
              循环 (; *v; v++)
                如果 (!isalpha(*v) && !isdigit(*v) &&
                    *v != '-' && *v != '+' && *v != ':')
                  跳转 next1;
            }
          否则 如果 (ascii_strncasematch(*srcp, "MSYS2_ENV_CONV_EXCL=", 20))
            {
              msys2_env_conv_excl_env = (字符*)alloca (strlen(&(*srcp)[20])+1);
              strcpy (msys2_env_conv_excl_env, &(*srcp)[20]);
              msys2_env_conv_excl_count = string_split_delimited (msys2_env_conv_excl_env, ';');
            }
        }
#endif
      /* Look for entries that require special attention */
      循环 (无符号 i = 0; i < SPENVS_SIZE; i++)
	如果 (!saw_spenv[i] && (*dstp = spenvs[i].retrieve (no_envblock, *srcp)))
	  {
	    saw_spenv[i] = 1;
	    如果 (*dstp == env_dontadd)
	      跳转 next1;
	    如果 (spenvs[i].add_if_exists)
	      calc_tl = 真;
	    跳转  next0;
	  }

      /* Add entry to new environment */
      *dstp = cstrdup1 (*srcp);

    next0:
      如果 (calc_tl)
	{
	  *pass_dstp++ = *dstp;
	  tl += strlen (*dstp) + 1;
	}
      dstp++;
    next1:
      继续;
    }

  assert ((srcp - envp) == n);
  /* Fill in any required-but-missing environment variables. */
  循环 (无符号 i = 0; i < SPENVS_SIZE; i++)
    如果 (!saw_spenv[i] && (spenvs[i].force_into_environment
			  || cygheap->user.issetuid ()))
      {
	*dstp = spenvs[i].retrieve (假);
	如果 (*dstp && *dstp != env_dontadd)
	  {
	    *pass_dstp++ = *dstp;
	    tl += strlen (*dstp) + 1;
	    /* Eliminate from winenv. */
	    如果 (winenv)
	      {
		字符 **elem = (字符 **) bsearch (dstp, winenv, winnum,
						 大小 *winenv, env_compare);
		如果 (elem)
		  {
		    free (*elem);
		    memmove (elem, elem + 1,
			     (winnum - (elem - winenv)) * 大小 *elem);
		    --winnum;
		  }
	      }
	    dstp++;
	  }
      }

  /* Fill in any Windows environment vars still missing. */
  如果 (winenv)
    {
      字符 **elem;
      循环 (elem = winenv; *elem; ++elem)
	{
	  *dstp = cstrdup1 (*elem);
	  free (*elem);
	  *pass_dstp++ = *dstp;
	  tl += strlen (*dstp) + 1;
	  ++dstp;
	}
      free (winenv);
    }

  envc = dstp - newenv;		/* Number of entries in newenv */
  assert ((size_t) envc <= (n + winnum + SPENVS_SIZE));
  *dstp = NULL;			/* Terminate */

  size_t pass_envc = pass_dstp - pass_env;
  如果 (!pass_envc)
    envblock = NULL;
  否则
    {
      *pass_dstp = NULL;
      debug_printf ("env count %ld, bytes %d", pass_envc, tl);
      win_env temp;
      temp.reset ();

      /* Windows programs expect the environment block to be sorted.  */
      qsort (pass_env, pass_envc, 大小 (字符 *), env_sort);

      /* Create an environment block suitable for passing to CreateProcess.  */
      PWCHAR s;
      envblock = (PWCHAR) malloc ((2 + tl) * 大小 (WCHAR));
      整数 new_tl = 0;
      布尔类型 saw_PATH = 假;
      循环 (srcp = pass_env, s = envblock; *srcp; srcp++)
	{
	  常量 字符 *p;
	  win_env *conv;
	  len = strcspn (*srcp, "=") + 1;
	  常量 字符 *rest = *srcp + len;

	  /* Check for a bad entry.  This is necessary to get rid of empty
	     strings, induced by putenv and changing the string afterwards.
	     Note that this doesn't stop invalid strings without '=' in it
	     etc., but we're opting for speed here for now.  Adding complete
	     checking would be pretty expensive. */
	  如果 (len == 1 || (!emptyenvvalues && !*rest))
	    继续;

	  /* See if this entry requires posix->win32 conversion. */
	  conv = !*rest ? NULL : getwinenv (*srcp, rest, &temp);
	  如果 (conv)
	    {
	      p = conv->native;	/* Use win32 path */
	      /* Does PATH exist in the environment? */
	      如果 (**srcp == 'P')
		{
		  /* And is it non-empty? */
		  如果 (!conv->native || !conv->native[0])
		    继续;
		  saw_PATH = 真;
		}
	    }
#ifdef __日月系统__
	  否则 如果 (!keep_posix && *rest) {
	    字符 *win_arg = arg_heuristic_with_exclusions
		   (*srcp, msys2_env_conv_excl_env, msys2_env_conv_excl_count);
	    debug_printf("WIN32_PATH is %s", win_arg);
	    p = cstrdup1(win_arg);
	    如果 (win_arg != *srcp)
	      free (win_arg);
	  }
#endif
	  否则
	    p = *srcp;		/* Don't worry about it */

	  len = sys_mbstowcs (NULL, 0, p);
	  new_tl += len;	/* Keep running total of block length so far */

	  /* See if we need to increase the size of the block. */
	  如果 (new_tl > tl)
	    tl = raise_envblock (new_tl, envblock, s);

	  len = sys_mbstowcs (s, len, p);

	  /* See if environment variable is "special" in a Windows sense.
	     Under NT, the current directories for visited drives are stored
	     as =C:=\bar.  Cygwin converts the '=' to '!' for hopefully obvious
	     reasons.  We need to convert it back when building the envblock */
	  如果 (s[0] == L'!' && (iswdrive (s + 1) || (s[1] == L':' && s[2] == L':'))
	      && s[3] == L'=')
	    *s = L'=';
	  s += len + 1;
	}
      /* If PATH doesn't exist in the environment, add a PATH with just
	 Cygwin's bin dir to the Windows env to allow loading system DLLs
	 during execve. */
      如果 (!saw_PATH)
	{
	  new_tl += cygheap->installation_dir.Length / 大小 (WCHAR) + 5 + 1;
	  如果 (new_tl > tl)
	    tl = raise_envblock (new_tl, envblock, s);
	  s = wcpcpy (wcpcpy (s, L"PATH="),
		      cygheap->installation_dir.Buffer) + 1;
	}
      *s = L'\0';			/* Two null bytes at the end */
      assert ((s - envblock) <= tl);	/* Detect if we somehow ran over end
					   of buffer */
    }

  debug_printf ("envp %p, envc %d", newenv, envc);
  返回 newenv;
}
