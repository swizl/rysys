/*
 * Copyright (c) 2010, 2011, 2012, 2013 Corinna Vinschen
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <getopt.h>
#include <string.h>
#include <wchar.h>
#include <wctype.h>
#include <locale.h>
#include <langinfo.h>
#include <limits.h>
#include <sys/cygwin.h>
#include <rywin/version.h>
#include <windows.h>

#define LOCALE_ALIAS		"/usr/share/locale/locale.alias"
#define LOCALE_ALIAS_LINE_LEN	255

静态 空 属性 ((不返回))
用法 ()
{
  printf (
"Usage: %1$s [-amvhV]\n"
"   or: %1$s [-ck] NAME\n"
"   or: %1$s [-iusfnU]\n"
"\n"
"Get locale-specific information.\n"
"\n"
"System information:\n"
"\n"
"  -a, --all-locales    List all available supported locales\n"
"  -m, --charmaps       List all available character maps\n"
"  -v, --verbose        More verbose output\n"
"\n"
"Modify output format:\n"
"\n"
"  -c, --category-name  List information about given category NAME\n"
"  -k, --keyword-name   Print information about given keyword NAME\n"
"\n"
"Default locale information:\n"
"\n"
"  -i, --input          Print current input locale\n"
"  -u, --user           Print locale of user's default UI language\n"
"  -s, --system         Print locale of system default UI language\n"
"  -f, --format         Print locale of user's regional format settings\n"
"                       (time, numeric & monetary)\n"
"  -n, --no-unicode     Print system default locale for non-Unicode programs\n"
"  -U, --utf            Attach \".UTF-8\" to the result\n"
"\n"
"Other options:\n"
"\n"
"  -h, --help           This text\n"
"  -V, --version        Print program version and exit\n\n",
  program_invocation_short_name);
  exit (0);
}

空
打印版本 ()
{
  printf ("locale (cygwin) %d.%d.%d\n",
	  CYGWIN_VERSION_DLL_MAJOR / 1000,
	  CYGWIN_VERSION_DLL_MAJOR % 1000,
	  CYGWIN_VERSION_DLL_MINOR);
}

结构体 option longopts[] = {
  {"all-locales", no_argument, NULL, 'a'},
  {"category-name", no_argument, NULL, 'c'},
  {"format", no_argument, NULL, 'f'},
  {"help", no_argument, NULL, 'h'},
  {"input", no_argument, NULL, 'i'},
  {"keyword-name", no_argument, NULL, 'k'},
  {"charmaps", no_argument, NULL, 'm'},
  {"no-unicode", no_argument, NULL, 'n'},
  {"system", no_argument, NULL, 's'},
  {"user", no_argument, NULL, 'u'},
  {"utf", no_argument, NULL, 'U'},
  {"verbose", no_argument, NULL, 'v'},
  {"version", no_argument, NULL, 'V'},
  {0, no_argument, NULL, 0}
};
常量 字符 *opts = "acfhikmnsuUvV";

整数
取区域设置 (PWCHAR loc_name, 宽字符 *iso639, 宽字符 *iso3166,
	   宽字符 *iso15924 = NULL)
{
  宽字符 *cp;

  /* Skip language-only locales, e. g. "en" */
  如果 (!(cp = wcschr (loc_name, L'-')))
    返回 0;
  ++cp;
  /* Script inside?  Scripts are Upper/Lower, e. g. "Latn" */
  如果 (iswupper (cp[0]) && iswlower (cp[1]))
    {
      宽字符 *cp2;

      /* Skip language-Script locales, missing country  */
      如果 (!(cp2 = wcschr (cp + 2, L'-')))
	返回 0;
      /* Otherwise, store in iso15924 */
      如果 (iso15924)
	wcpcpy (wcpncpy (iso15924, cp, cp2 - cp), L";");
    }
  cp = wcsrchr (loc_name, L'-');
  如果 (cp)
    {
      /* Skip numeric iso3166 country name. */
      如果 (iswdigit (cp[1]))
	返回 0;
      /* Special case postfix after iso3166 country name: ca-ES-valencia.
	 Use the postfix thingy as script so it will become a @modifier */
      如果 (iswlower (cp[1]))
	wcpcpy (iso15924, cp + 1);
    }

  如果 (!GetLocaleInfoEx (loc_name, LOCALE_SISO639LANGNAME, iso639, 10))
    返回 0;
  GetLocaleInfoEx (loc_name, LOCALE_SISO3166CTRYNAME, iso3166, 10);
  返回 1;
}

类型定义 结构体 {
  常量 字符 *name;
  常量 宽字符 *language;
  常量 宽字符 *territory;
  常量 字符 *codeset;
  布尔类型 alias;
} loc_t;
loc_t *locale;
size_t loc_max;
size_t loc_num;

空
打印区域 (整数 verbose, loc_t *locale)
{
  静态 常量 字符 *kernel32;
  静态 常量 字符 *cygwin1;

  如果 (verbose
      && (!strcmp (locale->name, "C") || !strcmp (locale->name, "POSIX")))
    返回;
  如果 (!kernel32)
    {
      WCHAR dllpathbuf[PATH_MAX];
      HMODULE dll;

      dll = GetModuleHandleW (L"kernel32.dll");
      如果 (GetModuleFileNameW (dll, dllpathbuf, PATH_MAX))
	kernel32 = (常量 字符 *) rywin_create_path (CCP_WIN_W_TO_POSIX,
						      dllpathbuf);
      如果 (!kernel32)
	kernel32 = "kernel32.dll";
      dll = GetModuleHandleW (L"cygwin1.dll");
      如果 (GetModuleFileNameW (dll, dllpathbuf, PATH_MAX))
	cygwin1 = (常量 字符 *) rywin_create_path (CCP_WIN_W_TO_POSIX,
						     dllpathbuf);
      如果 (!cygwin1)
	cygwin1 = "cygwin1.dll";
    }
  如果 (verbose)
    {
      printf ("locale: %-15s ", locale->name);
      printf ("archive: %s\n",
	      locale->alias ? LOCALE_ALIAS
			    : !strcmp (locale->name, "C.utf8") ? cygwin1
							       : kernel32);
      puts ("-------------------------------------------------------------------------------");
      printf (" language | %ls\n", locale->language);
      printf ("territory | %ls\n", locale->territory);
      printf ("  codeset | %s\n\n", locale->codeset);
    }
  否则
    printf ("%s\n", locale->name);
}

整数
比较区域 (常量 空 *a, 常量 空 *b)
{
  常量 loc_t *la = (常量 loc_t *) a;
  常量 loc_t *lb = (常量 loc_t *) b;
  返回 strcmp (la->name, lb->name);
}

size_t
添加区域 (常量 字符 *name, 常量 字符 *codeset, 常量 宽字符 *language, 常量 宽字符 *territory,
	    布尔类型 alias = 假)
{
  locale_t loc;

  如果 (loc_num >= loc_max)
    {
      loc_t *tmp = (loc_t *) realloc (locale, (loc_max + 32) * 大小 (loc_t));
      如果 (!tmp)
	{
	  fprintf (stderr, "Out of memory!\n");
	  exit (1);
	}
      locale = tmp;
      loc_max += 32;
    }
  locale[loc_num].name = strdup (name);
  locale[loc_num].language = wcsdup (language);
  locale[loc_num].territory = wcsdup (territory);
  loc = newlocale (LC_CTYPE_MASK, name, (locale_t) 0);
  locale[loc_num].codeset = strdup (nl_langinfo_l (CODESET, loc));
  freelocale (loc);
  locale[loc_num].alias = alias;
  返回 loc_num++;
}

空
添加区域别名 ()
{
  字符 alias_buf[LOCALE_ALIAS_LINE_LEN + 1], *c;
  常量 字符 *alias, *replace;
  字符 orig_locale[32];
  loc_t search, *loc;
  size_t orig_loc_num = loc_num;
  locale_t sysloc;

  FILE *fp = fopen (LOCALE_ALIAS, "rt");
  如果 (!fp)
    返回;
  strcpy (orig_locale, setlocale (LC_CTYPE, NULL));
  当 (fgets (alias_buf, LOCALE_ALIAS_LINE_LEN + 1, fp))
    {
      alias_buf[LOCALE_ALIAS_LINE_LEN] = '\0';
      c = strrchr (alias_buf, '\n');
      如果 (c)
	*c = '\0';
      c = alias_buf;
      c += strspn (c, " \t");
      如果 (!*c || *c == '#')
	继续;
      alias = c;
      c += strcspn (c, " \t");
      *c++ = '\0';
      c += strspn (c, " \t");
      如果 (*c == '#')
	继续;
      replace = c;
      c += strcspn (c, " \t");
      *c++ = '\0';
      c = strchr (replace, '.');
      如果 (c)
	*c = '\0';
      /* Ignore "ja_JP" and "ko_KR" locales from here, they are in the Windows
	 DB anyway. */
      如果 (!strcmp (alias, "ja_JP") || !strcmp (alias, "ko_KR"))
	继续;
      search.name = replace;
      loc = (loc_t *) bsearch (&search, locale, orig_loc_num, 大小 (loc_t),
			       比较区域);

      sysloc = newlocale (LC_CTYPE_MASK, alias, (locale_t) 0);
      添加区域 (alias, nl_langinfo_l (CODESET, sysloc),
		  loc ? loc->language : L"", loc ? loc->territory : L"", 真);
      freelocale (sysloc);
    }
  fclose (fp);
}

空
打印全部区域 (整数 verbose)
{
  FILE *fp = fopen ("/proc/locales", "r");
  字符 line[80];

  如果 (!fp)
    {
      fprintf (stderr, "%s: can't open /proc/locales, old Cygwin DLL?\n",
	       program_invocation_short_name);
      返回;
    }
  /* Skip header line */
  fgets (line, 80, fp);
  当 (fgets (line, 80, fp))
    {
      字符 *posix_loc;
      字符 *codeset;
      字符 *win_loc;
      字符 *nl;
      宽字符 win_locale[32];
      宽字符 language[64] = { 0 };
      宽字符 country[64] = { 0 };

      nl = strchr (line, '\n');
      如果 (nl)
	*nl = '\0';
      posix_loc = line;
      codeset = strchr (posix_loc, '\t');
      如果 (!codeset)
	继续;
      *codeset = '\0';
      当 (*++codeset == '\t')
	;
      win_loc = strchr (codeset, '\t');
      如果 (win_loc)
	{
	  *win_loc = '\0';
	  当 (*++win_loc == '\t')
	    ;
	  如果 (win_loc[0])
	    {
	      mbstowcs (win_locale, win_loc, 32);
	      GetLocaleInfoEx (win_locale, LOCALE_SENGLISHLANGUAGENAME,
			       language, 64);
	      GetLocaleInfoEx (win_locale, LOCALE_SENGLISHCOUNTRYNAME,
			       country, 64);
	    }
	}
      添加区域 (posix_loc, codeset, language, country);
    }
  fclose (fp);
  /* First sort allows add_locale_alias_locales to bsearch in locales. */
  qsort (locale, loc_num, 大小 (loc_t), 比较区域);
  添加区域别名 ();
  qsort (locale, loc_num, 大小 (loc_t), 比较区域);
  循环 (size_t i = 0; i < loc_num; ++i)
    打印区域 (verbose, &locale[i]);
}

空
打印字符映射 ()
{
  FILE *fp = fopen ("/proc/codesets", "r");
  字符 line[80];

  如果 (!fp)
    {
      fprintf (stderr, "%s: can't open /proc/codesets, old Cygwin DLL?\n",
	       program_invocation_short_name);
      返回;
    }
  当 (fgets (line, 80, fp))
    fputs (line, stdout);
  fclose (fp);
}

空
打印整数值 (整数 key, 常量 字符 *name, 整数 value)
{
  如果 (key)
    printf ("%s=", name);
  printf ("%d", value == CHAR_MAX ? -1 : value);
  fputc ('\n', stdout);
}

空
打印字符串值 (整数 key, 常量 字符 *name, 常量 字符 *value)
{
  如果 (key)
    printf ("%s=\"", name);
  fputs (value, stdout);
  如果 (key)
    fputc ('"', stdout);
  fputc ('\n', stdout);
}

空
打印分隔串 (整数 key, 常量 字符 *name, 常量 字符 *value)
{
  字符 *c;

  如果 (key)
    printf ("%s=", name);
  当 (value && *value)
    {
      如果 (key)
	fputc ('"', stdout);
      c = strchr (value, ';');
      如果 (!c)
	{
	  fputs (value, stdout);
	  value = NULL;
	}
      否则
	{
	  printf ("%.*s", (整数) (c - value), value);
	  value = c + 1;
	}
      如果 (key)
	fputc ('"', stdout);
      如果 (value && *value)
	fputc (';', stdout);
    }
  fputc ('\n', stdout);
}

空
打印字符串列表 (整数 key, 常量 字符 *name, 整数 from, 整数 to)
{
  如果 (key)
    printf ("%s=\"", name);
  循环 (整数 i = from; i <= to; ++i)
    printf ("%s%s", i > from ? ";" : "", nl_langinfo (i));
  如果 (key)
    fputc ('"', stdout);
  fputc ('\n', stdout);
}

空
打印分组 (整数 key, 常量 字符 *name, 常量 字符 *grouping)
{
  如果 (key)
    printf ("%s=", name);
  循环 (常量 字符 *g = grouping; *g; ++g)
    printf ("%s%d", g > grouping ? ";" : "", *g == CHAR_MAX ? -1 : *g);
  fputc ('\n', stdout);
}

枚举 type_t
{
  is_string_fake,
  is_grouping,
  is_string,
  is_mstrings,
  is_sepstrings,
  is_int,
  is_wchar,
  is_end
};

结构体 lc_names_t
{
  常量 字符 *name;
  type_t      type;
  size_t      fromval;
  size_t      toval;
};

常量 字符 *fake_string[] = {
 "upper;lower;alpha;digit;xdigit;space;print;graph;blank;cntrl;punct;alnum",
 "upper\";\"lower\";\"alpha\";\"digit\";\"xdigit\";\"space\";\"print\";\"graph\";\"blank\";\"cntrl\";\"punct\";\"alnum",
 "toupper;tolower",
 "toupper\";\"tolower"
};

lc_names_t lc_ctype_names[] =
{
  { "ctype-class-names",	 is_string_fake, 0,			 0 },
  { "ctype-map-names",		 is_string_fake, 2,			 0 },
  { "ctype-outdigit0_mb",	 is_string,	_NL_CTYPE_OUTDIGIT0_MB,  0 },
  { "ctype-outdigit1_mb",	 is_string,	_NL_CTYPE_OUTDIGIT1_MB,  0 },
  { "ctype-outdigit2_mb",	 is_string,	_NL_CTYPE_OUTDIGIT2_MB,  0 },
  { "ctype-outdigit3_mb",	 is_string,	_NL_CTYPE_OUTDIGIT3_MB,  0 },
  { "ctype-outdigit4_mb",	 is_string,	_NL_CTYPE_OUTDIGIT4_MB,  0 },
  { "ctype-outdigit5_mb",	 is_string,	_NL_CTYPE_OUTDIGIT5_MB,  0 },
  { "ctype-outdigit6_mb",	 is_string,	_NL_CTYPE_OUTDIGIT6_MB,  0 },
  { "ctype-outdigit7_mb",	 is_string,	_NL_CTYPE_OUTDIGIT7_MB,  0 },
  { "ctype-outdigit8_mb",	 is_string,	_NL_CTYPE_OUTDIGIT8_MB,  0 },
  { "ctype-outdigit9_mb",	 is_string,	_NL_CTYPE_OUTDIGIT9_MB,  0 },
  { "ctype-outdigit0_wc",	 is_wchar,	_NL_CTYPE_OUTDIGIT0_WC,  0 },
  { "ctype-outdigit1_wc",	 is_wchar,	_NL_CTYPE_OUTDIGIT1_WC,  0 },
  { "ctype-outdigit2_wc",	 is_wchar,	_NL_CTYPE_OUTDIGIT2_WC,  0 },
  { "ctype-outdigit3_wc",	 is_wchar,	_NL_CTYPE_OUTDIGIT3_WC,  0 },
  { "ctype-outdigit4_wc",	 is_wchar,	_NL_CTYPE_OUTDIGIT4_WC,  0 },
  { "ctype-outdigit5_wc",	 is_wchar,	_NL_CTYPE_OUTDIGIT5_WC,  0 },
  { "ctype-outdigit6_wc",	 is_wchar,	_NL_CTYPE_OUTDIGIT6_WC,  0 },
  { "ctype-outdigit7_wc",	 is_wchar,	_NL_CTYPE_OUTDIGIT7_WC,  0 },
  { "ctype-outdigit8_wc",	 is_wchar,	_NL_CTYPE_OUTDIGIT8_WC,  0 },
  { "ctype-outdigit9_wc",	 is_wchar,	_NL_CTYPE_OUTDIGIT9_WC,  0 },
  { "charmap",			 is_string,	CODESET,		 0 },
  { "ctype-mb-cur-max",		 is_int,	_NL_CTYPE_MB_CUR_MAX,	 0 },
  { NULL,			 is_end,	0,			 0 }
};

lc_names_t lc_numeric_names[] =
{
  { "decimal_point",		 is_string,	RADIXCHAR,		 0 },
  { "thousands_sep",		 is_string,	THOUSEP,		 0 },
  { "grouping",			 is_grouping,	_NL_NUMERIC_GROUPING,	 0 },
  { "numeric-decimal-point-wc",	 is_wchar,	_NL_NUMERIC_DECIMAL_POINT_WC, 0 },
  { "numeric-thousands-sep-wc",	 is_wchar,	_NL_NUMERIC_THOUSANDS_SEP_WC, 0 },
  { "numeric-codeset",		 is_string,	_NL_NUMERIC_CODESET,	 0 },
  { NULL,			 is_end,	0,			 0 }
};

lc_names_t lc_time_names[] =
{
  { "abday",			 is_mstrings,	ABDAY_1,	 ABDAY_7  },
  { "day",			 is_mstrings,	DAY_1,		 DAY_7    },
  { "abmon",			 is_mstrings,	ABMON_1,	 ABMON_12 },
  { "mon",			 is_mstrings,	MON_1,		 MON_12   },
  { "am_pm",			 is_mstrings,	AM_STR,		 PM_STR   },
  { "d_t_fmt",			 is_string,	D_T_FMT,		0 },
  { "d_fmt",			 is_string,	D_FMT,			0 },
  { "t_fmt",			 is_string,	T_FMT,			0 },
  { "t_fmt_ampm",		 is_string,	T_FMT_AMPM,		0 },
  { "era",			 is_sepstrings,	ERA,			0 },
  { "era_d_fmt",		 is_string,	ERA_D_FMT,		0 },
  { "alt_digits",		 is_sepstrings,ALT_DIGITS,		0 },
  { "era_d_t_fmt",		 is_string,	ERA_D_T_FMT,		0 },
  { "era_t_fmt",		 is_string,	ERA_T_FMT,		0 },
  { "date_fmt",			 is_string,	_DATE_FMT,		0 },
  { "time-codeset",		 is_string,	_NL_TIME_CODESET,	0 },
  { NULL,			 is_end,	0,			0 }
};

lc_names_t lc_collate_names[] =
{
  { "collate-codeset",		 is_string,	_NL_COLLATE_CODESET,	0 },
  { NULL,			 is_end,	0,			0 }
};

lc_names_t lc_monetary_names[] =
{
  { "int_curr_symbol",		 is_string,	_NL_MONETARY_INT_CURR_SYMBOL, 0 },
  { "currency_symbol",		 is_string,	_NL_MONETARY_CURRENCY_SYMBOL, 0 },
  { "mon_decimal_point",	 is_string,	_NL_MONETARY_MON_DECIMAL_POINT, 0 },
  { "mon_thousands_sep",	 is_string,	_NL_MONETARY_MON_THOUSANDS_SEP, 0 },
  { "mon_grouping",		 is_grouping,	_NL_MONETARY_MON_GROUPING, 0 },
  { "positive_sign",		 is_string,	_NL_MONETARY_POSITIVE_SIGN, 0 },
  { "negative_sign",		 is_string,	_NL_MONETARY_NEGATIVE_SIGN, 0 },
  { "int_frac_digits",		 is_int,	_NL_MONETARY_INT_FRAC_DIGITS, 0 },
  { "frac_digits",		 is_int,	_NL_MONETARY_FRAC_DIGITS,   0 },
  { "p_cs_precedes",		 is_int,	_NL_MONETARY_P_CS_PRECEDES, 0 },
  { "p_sep_by_space",		 is_int,	_NL_MONETARY_P_SEP_BY_SPACE, 0 },
  { "n_cs_precedes",		 is_int,	_NL_MONETARY_N_CS_PRECEDES, 0 },
  { "n_sep_by_space",		 is_int,	_NL_MONETARY_N_SEP_BY_SPACE, 0 },
  { "p_sign_posn",		 is_int,	_NL_MONETARY_P_SIGN_POSN,   0 },
  { "n_sign_posn",		 is_int,	_NL_MONETARY_N_SIGN_POSN,   0 },
  { "int_p_cs_precedes",	 is_int,	_NL_MONETARY_INT_P_CS_PRECEDES, 0 },
  { "int_p_sep_by_space",	 is_int,	_NL_MONETARY_INT_P_SEP_BY_SPACE,0 },
  { "int_n_cs_precedes",	 is_int,	_NL_MONETARY_INT_N_CS_PRECEDES, 0 },
  { "int_n_sep_by_space",	 is_int,	_NL_MONETARY_INT_N_SEP_BY_SPACE,0 },
  { "int_p_sign_posn",		 is_int,	_NL_MONETARY_INT_P_SIGN_POSN, 0 },
  { "int_n_sign_posn",		 is_int,	_NL_MONETARY_INT_N_SIGN_POSN, 0 },
  { "monetary-decimal-point-wc", is_wchar,	_NL_MONETARY_WMON_DECIMAL_POINT, 0 },
  { "monetary-thousands-sep-wc", is_wchar,	_NL_MONETARY_WMON_THOUSANDS_SEP, 0 },
  { "monetary-codeset",		 is_string,	_NL_MONETARY_CODESET,	   0 },
  { NULL,			 is_end,	0,			   0 }
};

lc_names_t lc_messages_names[] =
{
  { "yesexpr",			 is_string,	YESEXPR,		0 },
  { "noexpr",			 is_string,	NOEXPR,			0 },
  { "yesstr",			 is_string,	YESSTR,			0 },
  { "nostr",			 is_string,	NOSTR,			0 },
  { "messages-codeset",		 is_string,	_NL_MESSAGES_CODESET,	0 },
  { NULL,			 is_end,	0,			0 }
};

空
打印区域信息 (整数 cat, 整数 key, 常量 字符 *category, 常量 字符 *name,
	  lc_names_t *lc_name)
{
  如果 (cat)
    printf ("%s\n", category);
  循环 (lc_names_t *lc = lc_name; lc->type != is_end; ++lc)
    如果 (!name || !strcmp (name, lc->name))
      开关 (lc->type)
	{
	情况 is_string_fake:
	  打印字符串值 (key, lc->name, fake_string[lc->fromval + key]);
	  中断;
	情况 is_grouping:
	  打印分组 (key, lc->name, nl_langinfo (lc->fromval));
	  中断;
	情况 is_string:
	  打印字符串值 (key, lc->name, nl_langinfo (lc->fromval));
	  中断;
	情况 is_sepstrings:
	  打印分隔串 (key, lc->name, nl_langinfo (lc->fromval));
	  中断;
	情况 is_mstrings:
	  打印字符串列表 (key, lc->name, lc->fromval, lc->toval);
	  中断;
	情况 is_int:
	  打印整数值 (key, lc->name, (整数) *nl_langinfo (lc->fromval));
	  中断;
	情况 is_wchar:
	  打印整数值 (key, lc->name,
			   *(宽字符 *) nl_langinfo (lc->fromval));
	  中断;
	默认:
	  中断;
	}
}

结构体 cat_t
{
  常量 字符 *category;
  整数 lc_cat;
  lc_names_t *lc_names;
} categories[] =
{
  { "LC_CTYPE",    LC_CTYPE,    lc_ctype_names    },
  { "LC_NUMERIC",  LC_NUMERIC,  lc_numeric_names  },
  { "LC_TIME",     LC_TIME,     lc_time_names     },
  { "LC_COLLATE",  LC_COLLATE,  lc_collate_names  },
  { "LC_MONETARY", LC_MONETARY, lc_monetary_names },
  { "LC_MESSAGES", LC_MESSAGES, lc_messages_names },
  { NULL,	   0,		NULL		  }
};

空
打印名称 (整数 cat, 整数 key, 常量 字符 *name)
{
  结构体 cat_t *c;
  lc_names_t *lc;

  循环 (c = categories; c->category; ++c)
    如果 (!strcmp (name, c->category))
      {
	打印区域信息 (cat, key, c->category, NULL, c->lc_names);
	返回;
      }
  循环 (c = categories; c->category; ++c)
    循环 (lc = c->lc_names; lc->type != is_end; ++lc)
      如果 (!strcmp (name, lc->name))
      {
	打印区域信息 (cat, key, c->category, lc->name, lc);
	返回;
      }
}

空
打印区域信息 ()
{
  printf ("LANG=%s\n", getenv ("LANG") ?: "");
  printf ("LC_CTYPE=\"%s\"\n", setlocale (LC_CTYPE, NULL));
  printf ("LC_NUMERIC=\"%s\"\n", setlocale (LC_NUMERIC, NULL));
  printf ("LC_TIME=\"%s\"\n", setlocale (LC_TIME, NULL));
  printf ("LC_COLLATE=\"%s\"\n", setlocale (LC_COLLATE, NULL));
  printf ("LC_MONETARY=\"%s\"\n", setlocale (LC_MONETARY, NULL));
  printf ("LC_MESSAGES=\"%s\"\n", setlocale (LC_MESSAGES, NULL));
  printf ("LC_ALL=%s\n", getenv ("LC_ALL") ?: "");
}

整数
main (整数 argc, 字符 **argv)
{
  整数 opt;
  宽字符 loc_name[256] = { 0 };
  整数 all = 0;
  整数 cat = 0;
  整数 key = 0;
  整数 maps = 0;
  整数 verbose = 0;
  常量 字符 *utf = "";

  setlocale (LC_ALL, "");
  当 ((opt = getopt_long (argc, argv, opts, longopts, NULL)) != -1)
    开关 (opt)
      {
      情况 'a':
	all = 1;
	中断;
      情况 'c':
	cat = 1;
	中断;
      情况 'k':
	key = 1;
	中断;
      情况 'm':
	maps = 1;
	中断;
      情况 'i':
	GetLocaleInfoW ((UINT_PTR) GetKeyboardLayout (0) & 0xffff, LOCALE_SNAME,
			loc_name, 256);
	中断;
      情况 's':
	GetLocaleInfoW (GetSystemDefaultUILanguage (), LOCALE_SNAME,
			loc_name, 256);
	中断;
      情况 'u':
	GetLocaleInfoW (GetUserDefaultUILanguage (), LOCALE_SNAME,
			loc_name, 256);
	中断;
      情况 'f':
	GetUserDefaultLocaleName (loc_name, 256);
	中断;
      情况 'n':
	GetSystemDefaultLocaleName (loc_name, 256);
	中断;
      情况 'U':
	utf = ".UTF-8";
	中断;
      情况 'v':
	verbose = 1;
	中断;
      情况 'h':
	用法 ();
      情况 'V':
	打印版本 ();
	返回 0;
      默认:
	fprintf (stderr, "Try `%s --help' for more information.\n",
		 program_invocation_short_name);
	返回 1;
      }
  如果 (all)
    打印全部区域 (verbose);
  否则 如果 (maps)
    打印字符映射 ();
  否则 如果 (loc_name[0])
    {
      宽字符 iso639[10];
      宽字符 iso3166[10];

      如果 (取区域设置 (loc_name, iso639, iso3166, NULL))
	printf ("%ls_%ls%s", iso639, iso3166, utf);
    }
  否则 如果 (optind < argc)
    当 (optind < argc)
      打印名称 (cat, key, argv[optind++]);
  否则
    打印区域信息 ();
  返回 0;
}
