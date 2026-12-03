/*
 *  util.h
 *
 *  Copyright (c) 2006-2024 Pacman Development Team <pacman-dev@lists.archlinux.org>
 *  Copyright (c) 2002-2006 by Judd Vinet <jvinet@zeroflux.org>
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */
#ifndef PM_UTIL_H
#define PM_UTIL_H

#include <stdlib.h>
#include <stdarg.h>
#include <string.h>

#include <alpm_list.h>

#include "util-common.h"

#define CURSOR_HIDE_ANSICODE "\x1B[?25l"
#define CURSOR_SHOW_ANSICODE "\x1B[?25h"

#ifdef ENABLE_NLS
#include <libintl.h> /* here so it doesn't need to be included elsewhere */
/* define _() as shortcut for gettext() */
#define _(str) gettext(str)
#define _n(str1, str2, ct) ngettext(str1, str2, ct)
#else
#define _(str) (char *)str
#define _n(str1, str2, ct) (char *)(ct == 1 ? str1 : str2)
#endif

类型定义 结构体 _pm_target_t {
	alpm_pkg_t *remove;
	alpm_pkg_t *install;
	整数 is_explicit;
} pm_target_t;

空 trans_init_error(空);
/* flags is a bitfield of alpm_transflag_t flags */
整数 trans_init(整数 flags, 整数 check_valid);
整数 trans_release(空);
整数 needs_root(空);
整数 check_syncdbs(size_t need_repos, 整数 check_valid);
整数 sync_syncdbs(整数 level, alpm_list_t *syncs);
无符号 短整型 getcols(空);
空 columns_cache_reset(空);
整数 rmrf(常量 字符 *path);
空 indentprint(常量 字符 *str, 无符号 短整型 indent, 无符号 短整型 cols);
字符 *strreplace(常量 字符 *str, 常量 字符 *needle, 常量 字符 *replace);
空 string_display(常量 字符 *title, 常量 字符 *string, 无符号 短整型 cols);
双精度 humanize_size(off_t bytes, 常量 字符 target_unit, 整数 precision,
		常量 字符 **label);
空 list_display(常量 字符 *title, 常量 alpm_list_t *list,
		无符号 短整型 maxcols);
空 list_display_linebreak(常量 字符 *title, 常量 alpm_list_t *list,
		无符号 短整型 maxcols);
空 signature_display(常量 字符 *title, alpm_siglist_t *siglist,
		无符号 短整型 maxcols);
空 display_targets(空);
整数 str_cmp(常量 空 *s1, 常量 空 *s2);
空 display_new_optdepends(alpm_pkg_t *oldpkg, alpm_pkg_t *newpkg);
空 display_optdepends(alpm_pkg_t *pkg);
空 print_packages(常量 alpm_list_t *packages);
空 select_display(常量 alpm_list_t *pkglist);
整数 select_question(整数 count);
整数 multiselect_question(字符 *array, 整数 count);
整数 colon_printf(常量 字符 *format, ...) 属性((format(printf, 1, 2)));
整数 yesno(常量 字符 *format, ...) 属性((format(printf, 1, 2)));
整数 noyes(常量 字符 *format, ...) 属性((format(printf, 1, 2)));
字符 *arg_to_string(整数 argc, 字符 *argv[]);
字符 *safe_fgets_stdin(字符 *s, 整数 size);
空 console_cursor_hide(空);
空 console_cursor_show(空);
空 console_cursor_move_up(无符号 整数 lines);
空 console_cursor_move_down(无符号 整数 lines);
空 console_cursor_move_end(空);
/* Erases line from the current cursor position till the end of the line */
空 console_erase_line(空);

整数 pm_printf(alpm_loglevel_t level, 常量 字符 *format, ...) 属性((format(printf,2,3)));
整数 pm_asprintf(字符 **string, 常量 字符 *format, ...) 属性((format(printf,2,3)));
整数 pm_vfprintf(FILE *stream, alpm_loglevel_t level, 常量 字符 *format, va_list args) 属性((format(printf,3,0)));
整数 pm_sprintf(字符 **string, alpm_loglevel_t level, 常量 字符 *format, ...) 属性((format(printf,3,4)));
整数 pm_vasprintf(字符 **string, alpm_loglevel_t level, 常量 字符 *format, va_list args) 属性((format(printf,3,0)));

#endif /* PM_UTIL_H */
