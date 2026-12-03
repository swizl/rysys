/* regtool.cc

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <ctype.h>
#include <wchar.h>
#include <getopt.h>
#include <locale.h>
#include <windows.h>
#include <sys/cygwin.h>
#include <rywin/version.h>

#define DEFAULT_KEY_SEPARATOR '\\'

#define REG_AUTO -1

整数 value_type = REG_AUTO;

字符 key_sep = DEFAULT_KEY_SEPARATOR;

#define LIST_KEYS	0x01
#define LIST_VALS	0x02
#define LIST_ALL	(LIST_KEYS | LIST_VALS)

静态 字符 *prog_name;

静态 结构体 option longopts[] =
{
  {"binary", no_argument, NULL, 'b' },
  {"dword", no_argument, NULL, 'd' },
  {"dword-be", no_argument, NULL, 'D' },
  {"expand-string", no_argument, NULL, 'e' },
  {"force", no_argument, NULL, 'f' },
  {"help", no_argument, NULL, 'h' },
  {"integer", no_argument, NULL, 'i' },
  {"keys", no_argument, NULL, 'k'},
  {"list", no_argument, NULL, 'l'},
  {"multi-string", no_argument, NULL, 'm'},
  {"none", no_argument, NULL, 'n' },
  {"postfix", no_argument, NULL, 'p'},
  {"quiet", no_argument, NULL, 'q'},
  {"qword", no_argument, NULL, 'Q' },
  {"string", no_argument, NULL, 's'},
  {"verbose", no_argument, NULL, 'v'},
  {"version", no_argument, NULL, 'V'},
  {"wow64", no_argument, NULL, 'w'},
  {"wow32", no_argument, NULL, 'W'},
  {"hex", no_argument, NULL, 'x'},
  {"key-separator", required_argument, NULL, 'K'},
  {NULL, 0, NULL, 0}
};

静态 字符 opts[] = "bdDefhiklmnpqQsvVwWxK:";

常量 字符 *types[] =
{
  "REG_NONE",
  "REG_SZ",
  "REG_EXPAND_SZ",
  "REG_BINARY",
  "REG_DWORD",
  "REG_DWORD_BIG_ENDIAN",
  "REG_LINK",
  "REG_MULTI_SZ",
  "REG_RESOURCE_LIST",
  "REG_FULL_RESOURCE_DESCRIPTOR",
  "REG_RESOURCE_REQUIREMENTS_LIST",
  "REG_QWORD",
};

整数 listwhat = 0;
整数 postfix = 0;
整数 verbose = 0;
整数 quiet = 0;
整数 hex = 0;
DWORD wow64 = 0;
DWORD restore_flags = 0;
字符 **argv;

HKEY key;
宽字符 *value;

静态 空 属性 ((不返回))
用法 (FILE *where = stderr)
{
  fprintf (where, ""
  "Usage: %s [OPTION] ACTION KEY [data...]\n"
  "\n"
  "View or edit the Win32 registry\n"
  "\n", prog_name);
  如果 (where == stdout)
    {
      fprintf (where, ""
      "Actions:\n"
      "\n"
      " add KEY\\SUBKEY             add new SUBKEY\n"
      " check KEY                  exit 0 if KEY exists, 1 if not\n"
      " get KEY\\VALUE              prints VALUE to stdout\n"
      " list KEY                   list SUBKEYs and VALUEs\n"
      " remove KEY                 remove KEY\n"
      " set KEY\\VALUE [data ...]   set VALUE\n"
      " unset KEY\\VALUE            removes VALUE from KEY\n"
      " load KEY\\SUBKEY PATH       load hive from PATH into new SUBKEY\n"
      " unload KEY\\SUBKEY          unload hive and remove SUBKEY\n"
      " save KEY\\SUBKEY PATH       save SUBKEY into new file PATH\n"
      " restore KEY\\SUBKEY PATH    restore SUBKEY from file PATH\n"
      "\n");
      fprintf (where, ""
      "Options for 'list' action:\n"
      "\n"
      " -k, --keys           print only KEYs\n"
      " -l, --list           print only VALUEs\n"
      " -p, --postfix        like ls -p, appends '\\' postfix to KEY names\n"
      "\n"
      "Options for 'get' action:\n"
      "\n"
      " -b, --binary         print data as printable hex bytes\n"
      " -n, --none           print data as stream of bytes as stored in registry\n"
      " -x, --hex            print numerical data as hex numbers\n"
      "\n"
      "Options for 'set' action:\n"
      "\n"
      " -b, --binary         set type to REG_BINARY (hex args or '-')\n"
      " -d, --dword          set type to REG_DWORD\n"
      " -D, --dword-be       set type to REG_DWORD_BIG_ENDIAN\n"
      " -e, --expand-string  set type to REG_EXPAND_SZ\n"
      " -i, --integer        set type to REG_DWORD\n"
      " -m, --multi-string   set type to REG_MULTI_SZ\n"
      " -n, --none           set type to REG_NONE\n"
      " -Q, --qword          set type to REG_QWORD\n"
      " -s, --string         set type to REG_SZ\n"
      "\n"
      "Options for 'set' and 'unset' Actions:\n"
      "\n"
      " -K<c>, --key-separator[=]<c>  set key-value separator to <c> instead of '\\'\n"
      "\n"
      "Options for 'restore' action:\n"
      "\n"
      " -f, --force    restore even if open handles exist at or beneath the location\n"
      "                in the registry hierarchy to which KEY\\SUBKEY points\n"
      "\n"
      "Other Options:\n"
      "\n"
      " -h, --help     output usage information and exit\n"
      " -q, --quiet    no error output, just nonzero return if KEY/VALUE missing\n"
      " -v, --verbose  verbose output, including VALUE contents when applicable\n"
      " -w, --wow64    access 64 bit registry view\n"
      " -W, --wow32    access 32 bit registry view\n"
      " -V, --version  output version information and exit\n"
      "\n");
      fprintf (where, ""
      "KEY is in the format [host]\\prefix\\KEY\\KEY\\VALUE, where host is optional\n"
      "remote host in either \\\\hostname or hostname: format and prefix is any of:\n"
      "  root     HKCR  HKEY_CLASSES_ROOT (local only)\n"
      "  config   HKCC  HKEY_CURRENT_CONFIG (local only)\n"
      "  user     HKCU  HKEY_CURRENT_USER (local only)\n"
      "  machine  HKLM  HKEY_LOCAL_MACHINE\n"
      "  users    HKU   HKEY_USERS\n"
      "\n"
      "You can use forward slash ('/') as a separator instead of backslash, in\n"
      "that case backslash is treated as an escape character.\n"
      "You can also supply the registry path prefix /proc/registry{,32,64}/ to\n"
      "use path completion.\n");
      fprintf (where, ""
      "Example:\n"
      "%s list '/HKLM/SOFTWARE/Classes/MIME/Database/Content Type/audio\\/wav'\n\n", prog_name);
    }
  如果 (where == stderr)
    fprintf (where,
    "ACTION is one of add, check, get, list, remove, set, unset, load, unload, save\n"
    "\n"
    "Try `%s --help' for more information.\n", prog_name);
  exit (where == stderr ? 1 : 0);
}

静态 空
打印版本 ()
{
  printf ("regtool (cygwin) %d.%d.%d\n"
	  "Registry tool\n"
	  "Copyright (C) 2000 - %s Cygwin Authors\n"
	  "This is free software; see the source for copying conditions.  There is NO\n"
	  "warranty; not even for MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.\n",
	  CYGWIN_VERSION_DLL_MAJOR / 1000,
	  CYGWIN_VERSION_DLL_MAJOR % 1000,
	  CYGWIN_VERSION_DLL_MINOR,
	  strrchr (__DATE__, ' ') + 1);
}

空
失败 (无符号 整数 rv)
{
  宽字符 *buf;

  如果 (!quiet)
    {
      FormatMessageW (FORMAT_MESSAGE_ALLOCATE_BUFFER
		      | FORMAT_MESSAGE_FROM_SYSTEM,
		      0, rv, 0, (WCHAR *)& buf, 0, 0);
      fprintf (stderr, "Error (%d): %ls\n", rv, buf);
      LocalFree (buf);
    }
  exit (1);
}

静态 结构体
{
  常量 字符 *string;
  HKEY key;
} wkprefixes[] =
{
  {"root", HKEY_CLASSES_ROOT},
  {"HKCR", HKEY_CLASSES_ROOT},
  {"HKEY_CLASSES_ROOT", HKEY_CLASSES_ROOT},
  {"config", HKEY_CURRENT_CONFIG},
  {"HKCC", HKEY_CURRENT_CONFIG},
  {"HKEY_CURRENT_CONFIG", HKEY_CURRENT_CONFIG},
  {"user", HKEY_CURRENT_USER},
  {"HKCU", HKEY_CURRENT_USER},
  {"HKEY_CURRENT_USER", HKEY_CURRENT_USER},
  {"machine", HKEY_LOCAL_MACHINE},
  {"HKLM", HKEY_LOCAL_MACHINE},
  {"HKEY_LOCAL_MACHINE", HKEY_LOCAL_MACHINE},
  {"users", HKEY_USERS},
  {"HKU", HKEY_USERS},
  {"HKEY_USERS", HKEY_USERS},
  {0, 0}
};

空
翻译 (字符 *key)
{
#define isodigit(c) (strchr("01234567", c))
#define tooct(c)    ((c)-'0')
#define tohex(c)    (strchr(_hs,tolower(c))-_hs)
  静态 字符 _hs[] = "0123456789abcdef";

  字符 *d = key;
  字符 *s = key;
  字符 c;

  当 (*s)
    {
      如果 (*s == '\\')
	开关 (*++s)
	  {
	  情况 'a':
	    *d++ = '\007';
	    中断;
	  情况 'b':
	    *d++ = '\b';
	    中断;
	  情况 'e':
	    *d++ = '\033';
	    中断;
	  情况 'f':
	    *d++ = '\f';
	    中断;
	  情况 'n':
	    *d++ = '\n';
	    中断;
	  情况 'r':
	    *d++ = '\r';
	    中断;
	  情况 't':
	    *d++ = '\t';
	    中断;
	  情况 'v':
	    *d++ = '\v';
	    中断;
	  情况 '0':
	  情况 '1':
	  情况 '2':
	  情况 '3':
	  情况 '4':
	  情况 '5':
	  情况 '6':
	  情况 '7':
	    c = tooct (*s);
	    如果 (isodigit (s[1]))
	      {
		c = (c << 3) | tooct (*++s);
		如果 (isodigit (s[1]))
		  c = (c << 3) | tooct (*++s);
	      }
	    *d++ = c;
	    中断;
	  情况 'x':
	    如果 (!isxdigit (s[1]))
	      c = '0';
	    否则
	      {
		c = tohex (*++s);
		如果 (isxdigit (s[1]))
		  c = (c << 4) | tohex (*++s);
	      }
	    *d++ = c;
	    中断;
	  默认:		/* before non-special char: just add the char */
	    *d++ = *s;
	    中断;
	  }
      否则 如果 (*s == '/')
	*d++ = '\\';
      否则
	*d++ = *s;
      ++s;
    }
  *d = '\0';
}

空
查找键 (整数 howmanyparts, REGSAM access, 整数 option = 0)
{
  HKEY base;
  整数 rv;
  字符 *n = argv[0], *e, *h, c;
  字符* host = NULL;
  整数 i;
  size_t len;

  如果 (*n == '/')
    翻译 (n);
  如果 (*n != '\\')
    {
      /* expect host:/key/value format */
      host = (字符*) malloc (strlen (n) + 1);
      host[0] = host [1] = '\\';
      循环 (e = n, h = host + 2; *e && *e != ':'; e++, h++)
	*h = *e;
      *h = 0;
      n = e + 1;
      如果 (*n == '/')
	翻译 (n);
    }
  否则 如果 (n[0] == '\\' && n[1] == '\\')
    {
      /* expect //host/key/value format */
      host = (字符*) malloc (strlen (n) + 1);
      host[0] = host[1] = '\\';
      循环 (e = n + 2, h = host + 2; *e && *e != '\\'; e++, h++)
	*h = *e;
      *h = 0;
      n = e;
    }
  否则 如果 (strncmp ("\\proc\\registry", n, strlen ("\\proc\\registry")) == 0)
    {
      /* skip /proc/registry{,32,64}/ prefix */
      n += strlen ("\\proc\\registry");
      如果 (strncmp ("64", n, strlen ("64")) == 0)
        n += strlen ("64");
      否则 如果 (strncmp ("32", n, strlen ("32")) == 0)
        n += strlen ("32");
    }
  当 (*n != '\\')
    n++;
  *n++ = 0;
  循环 (e = n; *e && *e != '\\'; e++);
  c = *e;
  *e = 0;
  循环 (i = 0; wkprefixes[i].string; i++)
    如果 (strcmp (wkprefixes[i].string, n) == 0)
      中断;
  如果 (!wkprefixes[i].string)
    {
      fprintf (stderr, "Unknown key prefix.  Valid prefixes are:\n");
      循环 (i = 0; wkprefixes[i].string; i++)
	fprintf (stderr, "\t%s\n", wkprefixes[i].string);
      exit (1);
    }

  n = e;
  *e = c;
  当 (*n && *n == '\\')
    n++;
  e = n + strlen (n);
  如果 (howmanyparts > 1)
    {
      当 (n < e && *e != key_sep)
	e--;
      如果 (*e != key_sep)
	{
	  key = wkprefixes[i].key;
	  如果 (value)
	    free (value);
	  len = mbstowcs (NULL, n, 0) + 1;
	  value = (宽字符 *) malloc (len * 大小 (宽字符));
	  mbstowcs (value, n, len);
	  返回;
	}
      否则
	{
	  *e = 0;
	  如果 (value)
	    free (value);
	  len = mbstowcs (NULL, e + 1, 0) + 1;
	  value = (宽字符 *) malloc (len * 大小 (宽字符));
	  mbstowcs (value, e + 1, len);
	}
    }
  如果 (host)
    {
      rv = RegConnectRegistry (host, wkprefixes[i].key, &base);
      如果 (rv != ERROR_SUCCESS)
	失败 (rv);
      free (host);
    }
  否则
    base = wkprefixes[i].key;

  如果 (n[0] == 0)
    key = base;
  否则
    {
      len = mbstowcs (NULL, n, 0) + 1;
      宽字符 name[len];
      mbstowcs (name, n, len);
      如果 (access)
	{
	  rv = RegOpenKeyExW (base, name, 0, access | wow64, &key);
	  如果 (option && (rv == ERROR_SUCCESS || rv == ERROR_ACCESS_DENIED))
	    {
	      /* reopen with desired option due to missing option support in
		 RegOpenKeyE */
	      /* FIXME: may create the key in rare cases (e.g. access denied
		 in parent) */
	      HKEY key2;
	      如果 (RegCreateKeyExW (base, name, 0, NULL, option, access | wow64,
				  NULL, &key2, NULL)
		  == ERROR_SUCCESS)
		{
		  如果 (rv == ERROR_SUCCESS)
		    RegCloseKey (key);
		  key = key2;
		  rv = ERROR_SUCCESS;
		}
	    }
	  如果 (rv != ERROR_SUCCESS)
	    失败 (rv);
	}
      否则 如果 (argv[1])
	{
	  ssize_t len = rywin_conv_path (CCP_POSIX_TO_WIN_W, argv[1], NULL, 0);
	  宽字符 win32_path[len];
	  rywin_conv_path (CCP_POSIX_TO_WIN_W, argv[1], win32_path, len);
	  rv = RegLoadKeyW (base, name, win32_path);
	  如果 (rv != ERROR_SUCCESS)
	    失败 (rv);
	  如果 (verbose)
	    printf ("key %ls loaded from file %ls\n", name, win32_path);
	}
      否则
	{
	  rv = RegUnLoadKeyW (base, name);
	  如果 (rv != ERROR_SUCCESS)
	    失败 (rv);
	  如果 (verbose)
	    printf ("key %ls unloaded\n", name);
	}
    }
}


整数
命令列表 ()
{
  DWORD num_subkeys, maxsubkeylen, num_values, maxvalnamelen, maxvaluelen;
  DWORD maxclasslen;
  宽字符 *subkey_name, *value_name, *class_name, *vd;
  无符号 字符 *value_data;
  DWORD i, j, m, n, t;
  整数 v;

  查找键 (1, KEY_READ);
  RegQueryInfoKeyW (key, 0, 0, 0, &num_subkeys, &maxsubkeylen, &maxclasslen,
		    &num_values, &maxvalnamelen, &maxvaluelen, 0, 0);

  subkey_name = (宽字符 *) malloc ((maxsubkeylen + 1) * 大小 (宽字符));
  class_name = (宽字符 *) malloc ((maxclasslen + 1) * 大小 (宽字符));
  value_name = (宽字符 *) malloc ((maxvalnamelen + 1) * 大小 (宽字符));
  value_data = (无符号 字符 *) malloc (maxvaluelen + 1);

  如果 (!listwhat)
    listwhat = LIST_ALL;

  如果 (listwhat & LIST_KEYS)
    循环 (i = 0; i < num_subkeys; i++)
      {
	m = (maxsubkeylen + 1) * 大小 (宽字符);
	n = (maxclasslen + 1) * 大小 (宽字符);
	RegEnumKeyExW (key, i, subkey_name, &m, 0, class_name, &n, 0);
	printf ("%ls", subkey_name);
	如果 (postfix || verbose)
	  fputc (key_sep, stdout);

	如果 (verbose)
	  printf (" (%ls)", class_name);

	puts ("");
      }

  如果 (listwhat & LIST_VALS)
    循环 (i = 0; i < num_values; i++)
      {
	m = (maxvalnamelen + 1) * 大小 (宽字符);
	n = maxvaluelen + 1;
	RegEnumValueW (key, i, value_name, &m, 0, &t, (BYTE *) value_data, &n);
	value_data[n] = 0;
	如果 (!verbose)
	  printf ("%ls\n", value_name);
	否则
	  {
	    printf ("%ls (%s) = ", value_name, types[t]);
	    开关 (t)
	      {
	      情况 REG_NONE:
	      情况 REG_BINARY:
		循环 (j = 0; j < 8 && j < n; j++)
		  printf ("%02x ", value_data[j]);
		printf ("\n");
		中断;
	      情况 REG_DWORD:
		printf ("0x%08x (%u)\n", *(无符号 整数 *) value_data,
			*(无符号 整数 *) value_data);
		中断;
	      情况 REG_DWORD_BIG_ENDIAN:
		v = ((value_data[0] << 24)
		     | (value_data[1] << 16)
		     | (value_data[2] << 8)
		     | (value_data[3]));
		printf ("0x%08x (%d)\n", v, v);
		中断;
	      情况 REG_QWORD:
		printf ("0x%016llx (%llu)\n",
			*(无符号 长整型 长整型 *) value_data,
			*(无符号 长整型 长整型 *) value_data);
		中断;
	      情况 REG_EXPAND_SZ:
	      情况 REG_SZ:
	      情况 REG_LINK:
		printf ("\"%ls\"\n", (宽字符 *) value_data);
		中断;
	      情况 REG_MULTI_SZ:
		vd = (宽字符 *) value_data;
		当 (vd && *vd)
		  {
		    printf ("\"%ls\"", vd);
		    vd = vd + wcslen (vd) + 1;
		    如果 (*vd)
		      printf (", ");
		  }
		printf ("\n");
		中断;
	      默认:
		printf ("?\n");
		中断;
	      }
	  }
      }
  返回 0;
}

整数
命令添加 ()
{
  查找键 (2, KEY_ALL_ACCESS);
  HKEY newkey;
  DWORD newtype;
  整数 rv = RegCreateKeyExW (key, value, 0, NULL, REG_OPTION_NON_VOLATILE,
			    KEY_ALL_ACCESS | wow64, 0, &newkey, &newtype);
  如果 (rv != ERROR_SUCCESS)
    失败 (rv);

  如果 (verbose)
    {
      如果 (newtype == REG_OPENED_EXISTING_KEY)
	printf ("Key %ls already exists\n", value);
      否则
	printf ("Key %ls created\n", value);
    }
  返回 0;
}

整数
命令删除 ()
{
  DWORD rv;

  查找键 (2, KEY_ALL_ACCESS);
  如果 (wow64)
    rv = RegDeleteKeyExW (key, value, wow64, 0);
  否则
    rv = RegDeleteKeyW (key, value);
  如果 (rv != ERROR_SUCCESS)
    失败 (rv);
  如果 (verbose)
    printf ("subkey %ls deleted\n", value);
  返回 0;
}

整数
命令检查 ()
{
  查找键 (1, KEY_READ);
  如果 (verbose)
    printf ("key %s exists\n", argv[0]);
  返回 0;
}

整数
命令设置 ()
{
  整数 i, n, max_n;
  DWORD v, rv;
  无符号 长整型 长整型 llval;
  字符 *a = argv[1], *data = 0;
  查找键 (2, KEY_ALL_ACCESS);

  如果 (!a)
    用法 ();
  如果 (value_type == REG_AUTO)
    {
      字符 *e;
      llval = strtoull (a, &e, 0);
      如果 (a[0] == '%')
	value_type = REG_EXPAND_SZ;
      否则 如果 (a[0] && !*e)
	value_type = llval > 0xffffffffULL ? REG_QWORD : REG_DWORD;
      否则 如果 (argv[2])
	value_type = REG_MULTI_SZ;
      否则
	value_type = REG_SZ;
    }

  开关 (value_type)
    {
    情况 REG_NONE:
    情况 REG_BINARY:
      循环 (n = 0; argv[n+1]; n++)
	;
      如果 (n == 1 && strcmp (argv[1], "-") == 0)
	{ /* read from stdin */
	  i = n = 0;
	  循环 (;;)
	    {
	      如果 (i <= n)
		{
		  i = n + BUFSIZ;
		  data = (字符 *) realloc (data, i);
		}
	      整数 r = fread (data+n, 1, i-n, stdin);
	      如果 (r <= 0)
		中断;
	      n += r;
	    }
	}
      否则 如果 (n > 0)
	{ /* parse hex from argv */
	  data = (字符 *) malloc (n);
	  循环 (i = 0; i < n; i++)
	    {
	      字符 *e;
	      errno = 0;
	      v = strtoul (argv[i+1], &e, 16);
	      如果 (errno || v > 0xff || *e)
		{
		  fprintf (stderr, "Invalid hex constant `%s'\n", argv[i+1]);
		  exit (1);
		}
	      data[i] = (字符) v;
	    }
	}
      rv = RegSetValueExW (key, value, 0, value_type, (常量 BYTE *) data, n);
      中断;
    情况 REG_DWORD:
      v = strtoul (a, 0, 0);
      rv = RegSetValueExW (key, value, 0, REG_DWORD, (常量 BYTE *) &v,
			  大小 (v));
      中断;
    情况 REG_DWORD_BIG_ENDIAN:
      v = strtoul (a, 0, 0);
      v = (((v & 0xff) << 24)
	   | ((v & 0xff00) << 8)
	   | ((v & 0xff0000) >> 8)
	   | ((v & 0xff000000) >> 24));
      rv = RegSetValueExW (key, value, 0, REG_DWORD_BIG_ENDIAN,
			  (常量 BYTE *) &v, 大小 (v));
      中断;
    情况 REG_QWORD:
      llval = strtoul (a, 0, 0);
      rv = RegSetValueExW (key, value, 0, REG_QWORD, (常量 BYTE *) &llval,
			  大小 (llval));
      中断;
    情况 REG_SZ:
    情况 REG_EXPAND_SZ:
      {
	n = mbstowcs (NULL, a, 0);
	宽字符 w[n + 1];
	mbstowcs (w, a, n + 1);
	rv = RegSetValueExW (key, value, 0, value_type,
			     (常量 BYTE *) w, (n + 1) * 大小 (宽字符));
      }
      中断;
    情况 REG_MULTI_SZ:
      循环 (i = 1, max_n = 1; argv[i]; i++)
	max_n += mbstowcs (NULL, argv[i], 0) + 1;
      data = (字符 *) malloc (max_n * 大小 (宽字符));
      循环 (i = 1, n = 0; argv[i]; i++)
	n += mbstowcs ((宽字符 *) data + n, argv[i], max_n - n) + 1;
      ((宽字符 *)data)[n] = L'\0';
      rv = RegSetValueExW (key, value, 0, REG_MULTI_SZ, (常量 BYTE *) data,
			   (n + 1) * 大小 (宽字符));
      中断;
    情况 REG_AUTO:
      rv = ERROR_SUCCESS;
      中断;
    默认:
      rv = ERROR_INVALID_CATEGORY;
      中断;
    }

  如果 (data)
    free(data);

  如果 (rv != ERROR_SUCCESS)
    失败 (rv);

  返回 0;
}

整数
命令取消设置 ()
{
  查找键 (2, KEY_ALL_ACCESS);
  DWORD rv = RegDeleteValueW (key, value);
  如果 (rv != ERROR_SUCCESS)
    失败 (rv);
  如果 (verbose)
    printf ("value %ls deleted\n", value);
  返回 0;
}

整数
命令获取 ()
{
  查找键 (2, KEY_READ);
  DWORD vtype, dsize, rv;
  PBYTE data;
  宽字符 *vd;

  rv = RegQueryValueExW (key, value, 0, &vtype, 0, &dsize);
  如果 (rv != ERROR_SUCCESS)
    失败 (rv);
  data = (PBYTE) malloc (dsize + 1);
  rv = RegQueryValueExW (key, value, 0, &vtype, data, &dsize);
  如果 (rv != ERROR_SUCCESS)
    失败 (rv);
  如果 (value_type == REG_BINARY)
    {
      循环 (无符号 i = 0; i < dsize; i++)
	printf ("%02x%c", (无符号 字符)data[i],
	  (i < dsize-1 ? ' ' : '\n'));
    }
  否则 如果 (value_type == REG_NONE)
    fwrite (data, dsize, 1, stdout);
  否则
    开关 (vtype)
      {
      情况 REG_NONE:
      情况 REG_BINARY:
	fwrite (data, dsize, 1, stdout);
	中断;
      情况 REG_DWORD:
	printf (hex ? "0x%08x\n" : "%u\n", *(无符号 整数 *) data);
	中断;
      情况 REG_DWORD_BIG_ENDIAN:
	rv = ((data[0] << 24)
	      | (data[1] << 16)
	      | (data[2] << 8)
	      | (data[3]));
	printf (hex ? "0x%08x\n" : "%u\n", (无符号 整数) rv);
	中断;
      情况 REG_QWORD:
	printf (hex ? "0x%016llx\n" : "%llu\n", *(无符号 长整型 长整型 *) data);
	中断;
      情况 REG_SZ:
      情况 REG_LINK:
	printf ("%ls\n", (宽字符 *) data);
	中断;
      情况 REG_EXPAND_SZ:
	如果 (value_type == REG_EXPAND_SZ)	// hack
	  {
	    宽字符 *buf;
	    DWORD bufsize;
	    bufsize = ExpandEnvironmentStringsW ((宽字符 *) data, 0, 0);
	    buf = (宽字符 *) malloc (bufsize + 1);
	    ExpandEnvironmentStringsW ((宽字符 *) data, buf, bufsize + 1);
	    free (data);
	    data = (PBYTE) buf;
	  }
	printf ("%ls\n", (宽字符 *) data);
	中断;
      情况 REG_MULTI_SZ:
	vd = (宽字符 *) data;
	当 (vd && *vd)
	  {
	    printf ("%ls\n", vd);
	    vd = vd + wcslen (vd) + 1;
	  }
	中断;
      }
  返回 0;
}

整数
命令加载 ()
{
  如果 (!argv[1])
    用法 ();
  查找键 (1, 0);
  返回 0;
}

整数
命令卸载 ()
{
  如果 (argv[1])
    用法 ();
  查找键 (1, 0);
  返回 0;
}

整数
命令保存 ()
{
  如果 (!argv[1])
    用法 ();
  /* REG_OPTION_BACKUP_RESTORE is necessary to save /HKLM/SECURITY */
  查找键 (1, KEY_QUERY_VALUE, REG_OPTION_BACKUP_RESTORE);
  ssize_t len = rywin_conv_path (CCP_POSIX_TO_WIN_W, argv[1], NULL, 0);
  宽字符 win32_path[len];
  rywin_conv_path (CCP_POSIX_TO_WIN_W, argv[1], win32_path, len);
  DWORD rv = RegSaveKeyW (key, win32_path, NULL);
  如果 (rv != ERROR_SUCCESS)
    失败 (rv);
  如果 (verbose)
    printf ("key saved to %ls\n", win32_path);
  返回 0;
}

整数
命令恢复 ()
{
  如果 (!argv[1])
    用法 ();
  /* REG_OPTION_BACKUP_RESTORE is necessary to restore /HKLM/SECURITY */
  查找键 (1, KEY_ALL_ACCESS, REG_OPTION_BACKUP_RESTORE);
  ssize_t len = rywin_conv_path (CCP_POSIX_TO_WIN_W, argv[1], NULL, 0);
  宽字符 win32_path[len];
  rywin_conv_path (CCP_POSIX_TO_WIN_W, argv[1], win32_path, len);
  DWORD rv = RegRestoreKeyW (key, win32_path, restore_flags);
  如果 (rv != ERROR_SUCCESS)
    失败 (rv);
  如果 (verbose)
    printf ("key saved to %ls\n", win32_path);
  返回 0;
}

静态 结构体
{
  常量 字符 *name;
  整数 (*func) ();
} commands[] =
{
  {"list", 命令列表},
  {"add", 命令添加},
  {"remove", 命令删除},
  {"check", 命令检查},
  {"set", 命令设置},
  {"unset", 命令取消设置},
  {"get", 命令获取},
  {"load", 命令加载},
  {"unload", 命令卸载},
  {"save", 命令保存},
  {"restore", 命令恢复},
  {0, 0}
};

整数
main (整数 argc, 字符 **_argv)
{
  整数 g;

  setlocale (LC_ALL, "");

  prog_name = program_invocation_short_name;

  当 ((g = getopt_long (argc, _argv, opts, longopts, NULL)) != EOF)
    开关 (g)
	{
	情况 'b':
	  value_type = REG_BINARY;
	  中断;
	情况 'd':
	  value_type = REG_DWORD;
	  中断;
	情况 'D':
	  value_type = REG_DWORD_BIG_ENDIAN;
	  中断;
	情况 'e':
	  value_type = REG_EXPAND_SZ;
	  中断;
	情况 'f':
	  restore_flags = REG_FORCE_RESTORE;
	  中断;
	情况 'k':
	  listwhat |= LIST_KEYS;
	  中断;
	情况 'h':
	  用法 (stdout);
	情况 'i':
	  value_type = REG_DWORD;
	  中断;
	情况 'l':
	  listwhat |= LIST_VALS;
	  中断;
	情况 'm':
	  value_type = REG_MULTI_SZ;
	  中断;
	情况 'n':
	  value_type = REG_NONE;
	  中断;
	情况 'p':
	  postfix++;
	  中断;
	情况 'q':
	  quiet++;
	  中断;
	情况 'Q':
	  value_type = REG_QWORD;
	  中断;
	情况 's':
	  value_type = REG_SZ;
	  中断;
	情况 'v':
	  verbose++;
	  中断;
	情况 'V':
	  打印版本 ();
	  exit (0);
	情况 'w':
	  wow64 = KEY_WOW64_64KEY;
	  中断;
	情况 'W':
	  wow64 = KEY_WOW64_32KEY;
	  中断;
	情况 'x':
	  hex++;
	  中断;
	情况 'K':
	  key_sep = *optarg;
	  中断;
	默认 :
	  fprintf (stderr, "Try `%s --help' for more information.\n",
		   prog_name);
	  返回 1;
	}

  如果 ((_argv[optind] == NULL) || (_argv[optind+1] == NULL))
    用法 ();

  argv = _argv + optind;
  整数 i;
  循环 (i = 0; commands[i].name; i++)
    如果 (strcmp (commands[i].name, argv[0]) == 0)
      {
	argv++;
	返回 commands[i].func ();
      }
  用法 ();
}
