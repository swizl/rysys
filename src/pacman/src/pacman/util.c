/*
 *  util.c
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

#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <time.h>

#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <stdint.h> /* intmax_t */
#include <string.h>
#include <errno.h>
#include <dirent.h>
#include <unistd.h>
#include <limits.h>
#include <wchar.h>
#include <wctype.h>
#include <ctype.h>
#ifdef HAVE_TERMIOS_H
#include <termios.h> /* tcflush */
#endif

#include <alpm.h>
#include <alpm_list.h>

/* pacman */
#include "util.h"
#include "conf.h"
#include "callback.h"

静态 整数 cached_columns = -1;

结构体 table_cell_t {
	字符 *label;
	size_t len;
	整数 mode;
};

枚举 {
	CELL_NORMAL = 0,
	CELL_TITLE = (1 << 0),
	CELL_RIGHT_ALIGN = (1 << 1),
	CELL_FREE = (1 << 3)
};

#define PRINT_FORMAT_STRING(temp, format, func) \
	if(strstr(temp, format)) { \
		string = strreplace(temp, format, func(pkg)); \
		free(temp); \
		temp = string; \
	} \

#define PRINT_FORMAT_LIST(temp, format, func, extract) \
	if(strstr(temp, format)) { \
		alpm_list_t *lst = func(pkg); \
		char *cl = concat_list(lst, (formatfn)extract); \
		string = strreplace(temp, format, cl); \
		free(cl); \
		free(temp); \
		temp = string; \
	} \


整数 trans_init(整数 flags, 整数 check_valid)
{
	整数 ret;

	check_syncdbs(0, check_valid);

	ret = alpm_trans_init(config->handle, flags);
	如果(ret == -1) {
		trans_init_error();
		返回 -1;
	}
	返回 0;
}

空 trans_init_error(空)
{
	alpm_errno_t err = alpm_errno(config->handle);
	pm_printf(ALPM_LOG_ERROR, _("failed to init transaction (%s)\n"),
			alpm_strerror(err));
	如果(err == ALPM_ERR_HANDLE_LOCK) {
		常量 字符 *lockfile = alpm_option_get_lockfile(config->handle);
		pm_printf(ALPM_LOG_ERROR, _("could not lock database: %s\n"),
					strerror(errno));
		如果(access(lockfile, F_OK) == 0) {
			fprintf(stderr, _("  if you're sure a package manager is not already\n"
						"  running, you can remove %s\n"), lockfile);
		}
	}
}

整数 trans_release(空)
{
	如果(alpm_trans_release(config->handle) == -1) {
		pm_printf(ALPM_LOG_ERROR, _("failed to release transaction (%s)\n"),
				alpm_strerror(alpm_errno(config->handle)));
		返回 -1;
	}
	返回 0;
}

整数 needs_root(空)
{
	开关(config->op) {
		情况 PM_OP_DATABASE:
			返回 !config->op_q_check;
		情况 PM_OP_UPGRADE:
		情况 PM_OP_REMOVE:
			返回 !config->print;
		情况 PM_OP_SYNC:
			返回 (config->op_s_clean || config->op_s_sync ||
					(!config->group && !config->op_s_info && !config->op_q_list &&
					 !config->op_s_search && !config->print));
		情况 PM_OP_FILES:
			返回 config->op_s_sync;
		默认:
			返回 0;
	}
}

整数 check_syncdbs(size_t need_repos, 整数 check_valid)
{
	整数 ret = 0;
	alpm_list_t *i;
	alpm_list_t *sync_dbs = alpm_get_syncdbs(config->handle);

	如果(need_repos && sync_dbs == NULL) {
		pm_printf(ALPM_LOG_ERROR, _("no usable package repositories configured.\n"));
		返回 1;
	}

	如果(check_valid) {
		/* ensure all known dbs are valid */
		循环(i = sync_dbs; i; i = alpm_list_next(i)) {
			alpm_db_t *db = i->data;
			如果(alpm_db_get_valid(db)) {
				pm_printf(ALPM_LOG_ERROR, _("database '%s' is not valid (%s)\n"),
						alpm_db_get_name(db), alpm_strerror(alpm_errno(config->handle)));
				ret = 1;
			}
		}
	}
	返回 ret;
}

整数 sync_syncdbs(整数 level, alpm_list_t *syncs)
{
	整数 ret;
	整数 force = (level < 2 ? 0 : 1);

	multibar_move_completed_up(false);
	ret = alpm_db_update(config->handle, syncs, force);
	如果(ret < 0) {
		pm_printf(ALPM_LOG_ERROR, _("failed to synchronize all databases (%s)\n"),
			alpm_strerror(alpm_errno(config->handle)));
	}

	返回 (ret >= 0);
}

/* discard unhandled input on the terminal's input buffer */
静态 整数 flush_term_input(整数 fd)
{
#ifdef HAVE_TCFLUSH
	如果(isatty(fd)) {
		返回 tcflush(fd, TCIFLUSH);
	}
#endif

	/* fail silently */
	返回 0;
}

空 columns_cache_reset(空)
{
	cached_columns = -1;
}

静态 整数 getcols_fd(整数 fd)
{
	整数 width = -1;

	如果(!isatty(fd)) {
		返回 0;
	}

#if defined(TIOCGSIZE)
	结构体 ttysize win;
	如果(ioctl(fd, TIOCGSIZE, &win) == 0) {
		width = win.ts_cols;
	}
#elif defined(TIOCGWINSZ)
	结构体 winsize win;
	如果(ioctl(fd, TIOCGWINSZ, &win) == 0) {
		width = win.ws_col;
	}
#endif

	如果(width <= 0) {
		返回 -EIO;
	}

	返回 width;
}

无符号 短整型 getcols(空)
{
	常量 字符 *e;
	整数 c = -1;

	如果(cached_columns >= 0) {
		返回 cached_columns;
	}

	e = getenv("COLUMNS");
	如果(e && *e) {
		字符 *p = NULL;
		c = strtol(e, &p, 10);
		如果(*p != '\0') {
			c= -1;
		}
	}

	如果(c < 0) {
		c = getcols_fd(STDOUT_FILENO);
	}

	如果(c < 0) {
		c = 80;
	}

	cached_columns = c;
	返回 c;
}

/* does the same thing as 'rm -rf' */
整数 rmrf(常量 字符 *path)
{
	整数 errflag = 0;
	结构体 dirent *dp;
	DIR *dirp;

	如果(!unlink(path)) {
		返回 0;
	} 否则 {
		开关(errno) {
		情况 ENOENT:
			返回 0;
		情况 EPERM:
		情况 EISDIR:
			中断;
		默认:
			/* not a directory */
			返回 1;
		}

		dirp = opendir(path);
		如果(!dirp) {
			返回 1;
		}
		循环(dp = readdir(dirp); dp != NULL; dp = readdir(dirp)) {
			如果(strcmp(dp->d_name, "..") != 0 && strcmp(dp->d_name, ".") != 0) {
				字符 name[PATH_MAX];
				snprintf(name, PATH_MAX, "%s/%s", path, dp->d_name);
				errflag += rmrf(name);
			}
		}
		closedir(dirp);
		如果(rmdir(path)) {
			errflag++;
		}
		返回 errflag;
	}
}

/* output a string, but wrap words properly with a specified indentation
 */
空 indentprint(常量 字符 *str, 无符号 短整型 indent, 无符号 短整型 cols)
{
	wchar_t *wcstr;
	常量 wchar_t *p;
	size_t len, cidx;

	如果(!str) {
		返回;
	}

	/* if we're not a tty, or our tty is not wide enough that wrapping even makes
	 * sense, print without indenting */
	如果(cols == 0 || indent > cols) {
		fputs(str, stdout);
		返回;
	}

	len = strlen(str) + 1;
	wcstr = calloc(len, 大小(wchar_t));
	len = mbstowcs(wcstr, str, len);
	p = wcstr;
	cidx = indent;

	如果(!p || !len) {
		free(wcstr);
		返回;
	}

	当(*p) {
		如果(*p == L' ') {
			常量 wchar_t *q, *next;
			p++;
			如果(p == NULL || *p == L' ') 继续;
			next = wcschr(p, L' ');
			如果(next == NULL) {
				next = p + wcslen(p);
			}
			/* len captures # cols */
			len = 0;
			q = p;
			当(q < next) {
				len += wcwidth(*q++);
			}
			如果((len + 1) > (cols - cidx)) {
				/* wrap to a newline and reindent */
				printf("\n%-*s", (整数)indent, "");
				cidx = indent;
			} 否则 {
				printf(" ");
				cidx++;
			}
			继续;
		}
		printf("%lc", (wint_t)*p);
		cidx += wcwidth(*p);
		p++;
	}
	free(wcstr);
}

/* Replace all occurrences of 'needle' with 'replace' in 'str', returning
 * a new string (must be free'd) */
字符 *strreplace(常量 字符 *str, 常量 字符 *needle, 常量 字符 *replace)
{
	常量 字符 *p = NULL, *q = NULL;
	字符 *newstr = NULL, *newp = NULL;
	alpm_list_t *i = NULL, *list = NULL;
	size_t needlesz = strlen(needle), replacesz = strlen(replace);
	size_t newsz;

	如果(!str) {
		返回 NULL;
	}

	p = str;
	q = strstr(p, needle);
	当(q) {
		list = alpm_list_add(list, (字符 *)q);
		p = q + needlesz;
		q = strstr(p, needle);
	}

	/* no occurrences of needle found */
	如果(!list) {
		返回 strdup(str);
	}
	/* size of new string = size of old string + "number of occurrences of needle"
	 * x "size difference between replace and needle" */
	newsz = strlen(str) + 1 +
		alpm_list_count(list) * (replacesz - needlesz);
	newstr = calloc(newsz, 大小(字符));
	如果(!newstr) {
		返回 NULL;
	}

	p = str;
	newp = newstr;
	循环(i = list; i; i = alpm_list_next(i)) {
		q = i->data;
		如果(q > p) {
			/* add chars between this occurrence and last occurrence, if any */
			memcpy(newp, p, (size_t)(q - p));
			newp += q - p;
		}
		memcpy(newp, replace, replacesz);
		newp += replacesz;
		p = q + needlesz;
	}
	alpm_list_free(list);

	如果(*p) {
		/* add the rest of 'p' */
		strcpy(newp, p);
	}

	返回 newstr;
}

类型定义 字符 *(*formatfn)(空*);

静态 字符 *concat_list(alpm_list_t *lst, formatfn fn)
{
	字符 *output = NULL, *tmp = NULL;

	循环(alpm_list_t *i = lst; i; i = alpm_list_next(i)) {
		字符 *str = fn ? fn(i->data) : i->data;

		如果(str == NULL) {
			继续;
		}

		如果(tmp) {
			asprintf(&output, "%s %s", tmp, str);
			free(tmp);
		} 否则 {
			asprintf(&output, "%s", str);
		}
		tmp = output;

		如果(fn) {
			free(str);
		}
	}

	如果(!output) {
		asprintf(&output, "%s", "");
	}

	返回 output;
}

静态 size_t string_length(常量 字符 *s)
{
	size_t len;
	wchar_t *wcstr;

	如果(!s || s[0] == '\0') {
		返回 0;
	}
	如果(strchr(s, '\033')) {
		字符* replaced = malloc(大小(字符) * strlen(s));
		size_t iter = 0;
		循环(; *s; s++) {
			如果(*s == '\033' && *(s+1) == '[' && isdigit((无符号 字符)*(s+2))) {
				/* handle terminal colour escape sequences */
				常量 字符* t = s + 3;

				当(isdigit((无符号 字符)*t) || *t == ';') {
					t++;
				}

				如果(*t == 'm') {
					/* end of terminal colour sequence */
					s = t++;
					继续;
				}
			}

			replaced[iter] = *s;
			iter++;
		}
		replaced[iter] = '\0';
		len = iter;
		wcstr = calloc(len, 大小(wchar_t));
		len = mbstowcs(wcstr, replaced, len);
		len = wcswidth(wcstr, len);
		free(wcstr);
		free(replaced);
	} 否则 {
		/* len goes from # bytes -> # chars -> # cols */
		len = strlen(s) + 1;
		wcstr = calloc(len, 大小(wchar_t));
		len = mbstowcs(wcstr, s, len);
		len = wcswidth(wcstr, len);
		free(wcstr);
	}

	返回 len;
}

静态 空 add_table_cell(alpm_list_t **row, 字符 *label, 整数 mode)
{
	结构体 table_cell_t *cell = malloc(大小(结构体 table_cell_t));

	cell->label = label;
	cell->mode = mode;
	cell->len = string_length(label);

	*row = alpm_list_add(*row, cell);
}

静态 空 table_free_cell(空 *ptr)
{
	结构体 table_cell_t *cell = ptr;

	如果(cell) {
		如果(cell->mode & CELL_FREE) {
			free(cell->label);
		}
		free(cell);
	}
}

静态 空 table_free(alpm_list_t *headers, alpm_list_t *rows)
{
	alpm_list_t *i;

	alpm_list_free_inner(headers, table_free_cell);

	循环(i = rows; i; i = alpm_list_next(i)) {
		alpm_list_free_inner(i->data, table_free_cell);
		alpm_list_free(i->data);
	}

	alpm_list_free(headers);
	alpm_list_free(rows);
}

静态 空 add_transaction_sizes_row(alpm_list_t **rows, 字符 *label, off_t size)
{
	alpm_list_t *row = NULL;
	字符 *str;
	常量 字符 *units;
	双精度 s = humanize_size(size, 'M', 2, &units);
	pm_asprintf(&str, "%.2f %s", s, units);

	add_table_cell(&row, label, CELL_TITLE);
	add_table_cell(&row, str, CELL_RIGHT_ALIGN | CELL_FREE);

	*rows = alpm_list_add(*rows, row);
}

空 string_display(常量 字符 *title, 常量 字符 *string, 无符号 短整型 cols)
{
	如果(title) {
		printf("%s%s%s ", config->colstr.title, title, config->colstr.nocolor);
	}
	如果(string == NULL || string[0] == '\0') {
		printf(_("None"));
	} 否则 {
		/* compute the length of title + a space */
		size_t len = string_length(title) + 1;
		indentprint(string, (无符号 短整型)len, cols);
	}
	printf("\n");
}

静态 空 table_print_line(常量 alpm_list_t *line, 短整型 col_padding,
		size_t colcount, 常量 size_t *widths, 常量 整数 *has_data)
{
	size_t i;
	整数 need_padding = 0;
	常量 alpm_list_t *curcell;

	循环(i = 0, curcell = line; curcell && i < colcount;
			i++, curcell = alpm_list_next(curcell)) {
		常量 结构体 table_cell_t *cell = curcell->data;
		常量 字符 *str = (cell->label ? cell->label : "");
		整数 cell_width;

		如果(!has_data[i]) {
			继续;
		}

		/* calculate cell width, adjusting for multi-byte character strings */
		cell_width = (整数)widths[i] - string_length(str) + strlen(str);
		cell_width = cell->mode & CELL_RIGHT_ALIGN ? cell_width : -cell_width;

		如果(need_padding) {
			printf("%*s", col_padding, "");
		}

		如果(cell->mode & CELL_TITLE) {
			printf("%s%*s%s", config->colstr.title, cell_width, str, config->colstr.nocolor);
		} 否则 {
			printf("%*s", cell_width, str);
		}
		need_padding = 1;
	}

	printf("\n");
}


/**
 * Find the max string width of each column. Also determines whether values
 * exist in the column and sets the value in has_data accordingly.
 * @param header a list of header strings
 * @param rows a list of lists of rows as strings
 * @param padding the amount of padding between columns
 * @param totalcols the total number of columns in the header and each row
 * @param widths a pointer to store width data
 * @param has_data a pointer to store whether column has data
 *
 * @return the total width of the table; 0 on failure
 */
静态 size_t table_calc_widths(常量 alpm_list_t *header,
		常量 alpm_list_t *rows, 短整型 padding, size_t totalcols,
		size_t **widths, 整数 **has_data)
{
	常量 alpm_list_t *i;
	size_t curcol, totalwidth = 0, usefulcols = 0;
	size_t *colwidths;
	整数 *coldata;

	如果(totalcols <= 0) {
		返回 0;
	}

	colwidths = malloc(totalcols * 大小(size_t));
	coldata = calloc(totalcols, 大小(整数));
	如果(!colwidths || !coldata) {
		free(colwidths);
		free(coldata);
		返回 0;
	}
	/* header determines column count and initial values of longest_strs */
	循环(i = header, curcol = 0; i; i = alpm_list_next(i), curcol++) {
		常量 结构体 table_cell_t *row = i->data;
		colwidths[curcol] = row->len;
		/* note: header does not determine whether column has data */
	}

	/* now find the longest string in each column */
	循环(i = rows; i; i = alpm_list_next(i)) {
		/* grab first column of each row and iterate through columns */
		常量 alpm_list_t *j = i->data;
		循环(curcol = 0; j; j = alpm_list_next(j), curcol++) {
			常量 结构体 table_cell_t *cell = j->data;
			size_t str_len = cell ? cell->len : 0;

			如果(str_len > colwidths[curcol]) {
				colwidths[curcol] = str_len;
			}
			如果(str_len > 0) {
				coldata[curcol] = 1;
			}
		}
	}

	循环(i = header, curcol = 0; i; i = alpm_list_next(i), curcol++) {
		/* only include columns that have data */
		如果(coldata[curcol]) {
			usefulcols++;
			totalwidth += colwidths[curcol];
		}
	}

	/* add padding between columns */
	如果(usefulcols > 0) {
		totalwidth += padding * (usefulcols - 1);
	}

	*widths = colwidths;
	*has_data = coldata;
	返回 totalwidth;
}

/** Displays the list in table format
 *
 * @param header the column headers. column count is determined by the nr
 *               of headers
 * @param rows the rows to display as a list of lists of strings. the outer
 *             list represents the rows, the inner list the cells (= columns)
 * @param cols the number of columns available in the terminal
 * @return -1 if not enough terminal cols available, else 0
 */
静态 整数 table_display(常量 alpm_list_t *header,
		常量 alpm_list_t *rows, 无符号 短整型 cols)
{
	常量 无符号 短整型 padding = 2;
	常量 alpm_list_t *i, *first;
	size_t *widths = NULL, totalcols, totalwidth;
	整数 *has_data = NULL;
	整数 ret = 0;

	如果(rows == NULL) {
		返回 ret;
	}

	/* we want the first row. if no headers are provided, use the first
	 * entry of the rows array. */
	first = header ? header : rows->data;

	totalcols = alpm_list_count(first);
	totalwidth = table_calc_widths(first, rows, padding, totalcols,
			&widths, &has_data);
	/* return -1 if terminal is not wide enough */
	如果(cols && totalwidth > cols) {
		pm_printf(ALPM_LOG_WARNING,
				_("insufficient columns available for table display\n"));
		ret = -1;
		跳转 cleanup;
	}
	如果(!totalwidth || !widths || !has_data) {
		ret = -1;
		跳转 cleanup;
	}

	如果(header) {
		table_print_line(header, padding, totalcols, widths, has_data);
		printf("\n");
	}

	循环(i = rows; i; i = alpm_list_next(i)) {
		table_print_line(i->data, padding, totalcols, widths, has_data);
	}

cleanup:
	free(widths);
	free(has_data);
	返回 ret;
}

空 list_display(常量 字符 *title, 常量 alpm_list_t *list,
		无符号 短整型 maxcols)
{
	常量 alpm_list_t *i;
	size_t len = 0;

	如果(title) {
		len = string_length(title) + 1;
		printf("%s%s%s ", config->colstr.title, title, config->colstr.nocolor);
	}

	如果(!list) {
		printf("%s\n", _("None"));
	} 否则 {
		size_t cols = len;
		常量 字符 *str = list->data;
		fputs(str, stdout);
		cols += string_length(str);
		循环(i = alpm_list_next(list); i; i = alpm_list_next(i)) {
			str = i->data;
			size_t s = string_length(str);
			/* wrap only if we have enough usable column space */
			如果(maxcols > len && cols + s + 2 >= maxcols) {
				size_t j;
				cols = len;
				printf("\n");
				循环(j = 1; j <= len; j++) {
					printf(" ");
				}
			} 否则 如果(cols != len) {
				/* 2 spaces are added if this is not the first element on a line. */
				printf("  ");
				cols += 2;
			}
			fputs(str, stdout);
			cols += s;
		}
		putchar('\n');
	}
}

空 list_display_linebreak(常量 字符 *title, 常量 alpm_list_t *list,
		无符号 短整型 maxcols)
{
	无符号 短整型 len = 0;

	如果(title) {
		len = (无符号 短整型)string_length(title) + 1;
		printf("%s%s%s ", config->colstr.title, title, config->colstr.nocolor);
	}

	如果(!list) {
		printf("%s\n", _("None"));
	} 否则 {
		常量 alpm_list_t *i;
		/* Print the first element */
		indentprint((常量 字符 *)list->data, len, maxcols);
		printf("\n");
		/* Print the rest */
		循环(i = alpm_list_next(list); i; i = alpm_list_next(i)) {
			size_t j;
			循环(j = 1; j <= len; j++) {
				printf(" ");
			}
			indentprint((常量 字符 *)i->data, len, maxcols);
			printf("\n");
		}
	}
}

空 signature_display(常量 字符 *title, alpm_siglist_t *siglist,
		无符号 短整型 maxcols)
{
	无符号 短整型 len = 0;

	如果(title) {
		len = (无符号 短整型)string_length(title) + 1;
		printf("%s%s%s ", config->colstr.title, title, config->colstr.nocolor);
	}
	如果(siglist->count == 0) {
		printf(_("None"));
	} 否则 {
		size_t i;
		循环(i = 0; i < siglist->count; i++) {
			字符 *sigline;
			常量 字符 *status, *validity, *name;
			整数 ret;
			alpm_sigresult_t *result = siglist->results + i;
			/* Don't re-indent the first result */
			如果(i != 0) {
				size_t j;
				循环(j = 1; j <= len; j++) {
					printf(" ");
				}
			}
			开关(result->status) {
				情况 ALPM_SIGSTATUS_VALID:
					status = _("Valid");
					中断;
				情况 ALPM_SIGSTATUS_KEY_EXPIRED:
					status = _("Key expired");
					中断;
				情况 ALPM_SIGSTATUS_SIG_EXPIRED:
					status = _("Expired");
					中断;
				情况 ALPM_SIGSTATUS_INVALID:
					status = _("Invalid");
					中断;
				情况 ALPM_SIGSTATUS_KEY_UNKNOWN:
					status = _("Key unknown");
					中断;
				情况 ALPM_SIGSTATUS_KEY_DISABLED:
					status = _("Key disabled");
					中断;
				默认:
					status = _("Signature error");
					中断;
			}
			开关(result->validity) {
				情况 ALPM_SIGVALIDITY_FULL:
					validity = _("full trust");
					中断;
				情况 ALPM_SIGVALIDITY_MARGINAL:
					validity = _("marginal trust");
					中断;
				情况 ALPM_SIGVALIDITY_NEVER:
					validity = _("never trust");
					中断;
				情况 ALPM_SIGVALIDITY_UNKNOWN:
				默认:
					validity = _("unknown trust");
					中断;
			}
			name = result->key.uid ? result->key.uid : result->key.fingerprint;
			ret = pm_asprintf(&sigline, _("%s, %s from \"%s\""),
					status, validity, name);
			如果(ret == -1) {
				继续;
			}
			indentprint(sigline, len, maxcols);
			printf("\n");
			free(sigline);
		}
	}
}

/* creates a header row for use with table_display */
静态 alpm_list_t *create_verbose_header(size_t count)
{
	alpm_list_t *ret = NULL;

	字符 *header;
	pm_asprintf(&header, "%s (%zu)", _("Package"), count);

	add_table_cell(&ret, header, CELL_TITLE | CELL_FREE);
	add_table_cell(&ret, _("Old Version"), CELL_TITLE);
	add_table_cell(&ret, _("New Version"), CELL_TITLE);
	add_table_cell(&ret, _("Net Change"), CELL_TITLE);
	add_table_cell(&ret, _("Download Size"), CELL_TITLE);

	返回 ret;
}

/* returns package info as list of strings */
静态 alpm_list_t *create_verbose_row(pm_target_t *target)
{
	字符 *str;
	off_t size = 0;
	双精度 human_size;
	常量 字符 *label;
	alpm_list_t *ret = NULL;

	/* a row consists of the package name, */
	如果(target->install) {
		常量 alpm_db_t *db = alpm_pkg_get_db(target->install);
		如果(db) {
			pm_asprintf(&str, "%s/%s", alpm_db_get_name(db), alpm_pkg_get_name(target->install));
		} 否则 {
			pm_asprintf(&str, "%s", alpm_pkg_get_name(target->install));
		}
	} 否则 {
		pm_asprintf(&str, "%s", alpm_pkg_get_name(target->remove));
	}
	add_table_cell(&ret, str, CELL_NORMAL | CELL_FREE);

	/* old and new versions */
	pm_asprintf(&str, "%s",
			target->remove != NULL ? alpm_pkg_get_version(target->remove) : "");
	add_table_cell(&ret, str, CELL_NORMAL | CELL_FREE);

	pm_asprintf(&str, "%s",
			target->install != NULL ? alpm_pkg_get_version(target->install) : "");
	add_table_cell(&ret, str, CELL_NORMAL | CELL_FREE);

	/* and size */
	size -= target->remove ? alpm_pkg_get_isize(target->remove) : 0;
	size += target->install ? alpm_pkg_get_isize(target->install) : 0;
	human_size = humanize_size(size, 'M', 2, &label);
	pm_asprintf(&str, "%.2f %s", human_size, label);
	add_table_cell(&ret, str, CELL_RIGHT_ALIGN | CELL_FREE);

	size = target->install ? alpm_pkg_download_size(target->install) : 0;
	如果(size != 0) {
		human_size = humanize_size(size, 'M', 2, &label);
		pm_asprintf(&str, "%.2f %s", human_size, label);
	} 否则 {
		str = NULL;
	}
	add_table_cell(&ret, str, CELL_RIGHT_ALIGN | CELL_FREE);

	返回 ret;
}

/* prepare a list of pkgs to display */
静态 空 _display_targets(alpm_list_t *targets, 整数 verbose)
{
	字符 *str;
	off_t isize = 0, rsize = 0, dlsize = 0;
	无符号 短整型 cols;
	alpm_list_t *i, *names = NULL, *header = NULL, *rows = NULL;

	如果(!targets) {
		返回;
	}

	/* gather package info */
	循环(i = targets; i; i = alpm_list_next(i)) {
		pm_target_t *target = i->data;

		如果(target->install) {
			dlsize += alpm_pkg_download_size(target->install);
			isize += alpm_pkg_get_isize(target->install);
		}
		如果(target->remove) {
			/* add up size of all removed packages */
			rsize += alpm_pkg_get_isize(target->remove);
		}
	}

	/* form data for both verbose and non-verbose display */
	循环(i = targets; i; i = alpm_list_next(i)) {
		pm_target_t *target = i->data;

		如果(verbose) {
			rows = alpm_list_add(rows, create_verbose_row(target));
		}

		如果(target->install) {
			pm_asprintf(&str, "%s%s-%s%s", alpm_pkg_get_name(target->install), config->colstr.faint,
					alpm_pkg_get_version(target->install), config->colstr.nocolor);
		} 否则 如果(isize == 0) {
			pm_asprintf(&str, "%s%s-%s%s", alpm_pkg_get_name(target->remove), config->colstr.faint,
					alpm_pkg_get_version(target->remove), config->colstr.nocolor);
		} 否则 {
			pm_asprintf(&str, "%s%s-%s %s[%s]%s", alpm_pkg_get_name(target->remove), config->colstr.faint,
					alpm_pkg_get_version(target->remove), config->colstr.nocolor, _("removal"), config->colstr.nocolor);
		}
		names = alpm_list_add(names, str);
	}

	/* print to screen */
	pm_asprintf(&str, "%s (%zu)", _("Packages"), alpm_list_count(targets));
	printf("\n");

	cols = getcols();
	如果(verbose) {
		header = create_verbose_header(alpm_list_count(targets));
		如果(table_display(header, rows, cols) != 0) {
			/* fallback to list display if table wouldn't fit */
			list_display(str, names, cols);
		}
	} 否则 {
		list_display(str, names, cols);
	}
	printf("\n");

	table_free(header, rows);
	FREELIST(names);
	free(str);
	rows = NULL;

	如果(dlsize > 0 || config->op_s_downloadonly) {
		add_transaction_sizes_row(&rows, _("Total Download Size:"), dlsize);
	}
	如果(!config->op_s_downloadonly) {
		如果(isize > 0) {
			add_transaction_sizes_row(&rows, _("Total Installed Size:"), isize);
		}
		如果(rsize > 0 && isize == 0) {
			add_transaction_sizes_row(&rows, _("Total Removed Size:"), rsize);
		}
		/* only show this net value if different from raw installed size */
		如果(isize > 0 && rsize > 0) {
			add_transaction_sizes_row(&rows, _("Net Upgrade Size:"), isize - rsize);
		}
	}
	table_display(NULL, rows, cols);
	table_free(NULL, rows);
}

静态 整数 target_cmp(常量 空 *p1, 常量 空 *p2)
{
	常量 pm_target_t *targ1 = p1;
	常量 pm_target_t *targ2 = p2;
	/* explicit are always sorted after implicit (e.g. deps, pulled targets) */
	如果(targ1->is_explicit != targ2->is_explicit) {
		返回 targ1->is_explicit > targ2->is_explicit;
	}
	常量 字符 *name1 = targ1->install ?
		alpm_pkg_get_name(targ1->install) : alpm_pkg_get_name(targ1->remove);
	常量 字符 *name2 = targ2->install ?
		alpm_pkg_get_name(targ2->install) : alpm_pkg_get_name(targ2->remove);
	返回 strcmp(name1, name2);
}

静态 整数 pkg_cmp(常量 空 *p1, 常量 空 *p2)
{
	/* explicit cast due to (un)necessary removal of const */
	alpm_pkg_t *pkg1 = (alpm_pkg_t *)p1;
	alpm_pkg_t *pkg2 = (alpm_pkg_t *)p2;
	返回 strcmp(alpm_pkg_get_name(pkg1), alpm_pkg_get_name(pkg2));
}

空 display_targets(空)
{
	alpm_list_t *i, *targets = NULL;
	alpm_db_t *db_local = alpm_get_localdb(config->handle);

	循环(i = alpm_trans_get_add(config->handle); i; i = alpm_list_next(i)) {
		alpm_pkg_t *pkg = i->data;
		pm_target_t *targ = calloc(1, 大小(pm_target_t));
		如果(!targ) 返回;
		targ->install = pkg;
		targ->remove = alpm_db_get_pkg(db_local, alpm_pkg_get_name(pkg));
		如果(alpm_list_find(config->explicit_adds, pkg, pkg_cmp)) {
			targ->is_explicit = 1;
		}
		targets = alpm_list_add(targets, targ);
	}
	循环(i = alpm_trans_get_remove(config->handle); i; i = alpm_list_next(i)) {
		alpm_pkg_t *pkg = i->data;
		pm_target_t *targ = calloc(1, 大小(pm_target_t));
		如果(!targ) 返回;
		targ->remove = pkg;
		如果(alpm_list_find(config->explicit_removes, pkg, pkg_cmp)) {
			targ->is_explicit = 1;
		}
		targets = alpm_list_add(targets, targ);
	}

	targets = alpm_list_msort(targets, alpm_list_count(targets), target_cmp);
	_display_targets(targets, config->verbosepkglists);
	FREELIST(targets);
}

静态 off_t pkg_get_size(alpm_pkg_t *pkg)
{
	开关(config->op) {
		情况 PM_OP_SYNC:
			返回 alpm_pkg_download_size(pkg);
		情况 PM_OP_UPGRADE:
			返回 alpm_pkg_get_size(pkg);
		默认:
			返回 alpm_pkg_get_isize(pkg);
	}
}

静态 字符 *pkg_get_location(alpm_pkg_t *pkg)
{
	alpm_list_t *servers;
	字符 *string = NULL;
	开关(alpm_pkg_get_origin(pkg)) {
		情况 ALPM_PKG_FROM_SYNCDB:
			如果(alpm_pkg_download_size(pkg) == 0) {
				/* file is already in the package cache */
				alpm_list_t *i;
				常量 字符 *pkgfile = alpm_pkg_get_filename(pkg);
				字符 path[PATH_MAX];
				结构体 stat buf;

				循环(i = alpm_option_get_cachedirs(config->handle); i; i = i->next) {
					snprintf(path, PATH_MAX, "%s%s", (字符 *)i->data, pkgfile);
					如果(stat(path, &buf) == 0 && S_ISREG(buf.st_mode)) {
						pm_asprintf(&string, "file://%s", path);
						返回 string;
					}
				}
			}

			servers = alpm_db_get_servers(alpm_pkg_get_db(pkg));
			如果(servers) {
				pm_asprintf(&string, "%s/%s", (字符 *)(servers->data),
						alpm_pkg_get_filename(pkg));
				返回 string;
			}

			/* fallthrough - for theoretical serverless repos */
			属性((fallthrough));

		情况 ALPM_PKG_FROM_FILE:
			返回 strdup(alpm_pkg_get_filename(pkg));

		情况 ALPM_PKG_FROM_LOCALDB:
		默认:
			pm_asprintf(&string, "%s-%s", alpm_pkg_get_name(pkg), alpm_pkg_get_version(pkg));
			返回 string;
	}
}

/* a pow() implementation that is specialized for an integer base and small,
 * positive-only integer exponents. */
静态 双精度 simple_pow(整数 base, 整数 exp)
{
	双精度 result = 1.0;
	循环(; exp > 0; exp--) {
		result *= base;
	}
	返回 result;
}

/** Converts sizes in bytes into human readable units.
 *
 * @param bytes the size in bytes
 * @param target_unit '\0' or a short label. If equal to one of the short unit
 * labels ('B', 'K', ...) bytes is converted to target_unit; if '\0', the first
 * unit which will bring the value to below a threshold of 2048 will be chosen.
 * @param precision number of decimal places, ensures -0.00 gets rounded to
 * 0.00; -1 if no rounding desired
 * @param label will be set to the appropriate unit label
 *
 * @return the size in the appropriate unit
 */
双精度 humanize_size(off_t bytes, 常量 字符 target_unit, 整数 precision,
		常量 字符 **label)
{
	静态 常量 字符 *labels[] = {"B", "KiB", "MiB", "GiB",
		"TiB", "PiB", "EiB", "ZiB", "YiB"};
	静态 常量 整数 unitcount = ARRAYSIZE(labels);

	双精度 val = (双精度)bytes;
	整数 index;

	循环(index = 0; index < unitcount - 1; index++) {
		如果(target_unit != '\0' && labels[index][0] == target_unit) {
			中断;
		} 否则 如果(target_unit == '\0' && val <= 2048.0 && val >= -2048.0) {
			中断;
		}
		val /= 1024.0;
	}

	如果(label) {
		*label = labels[index];
	}

	/* do not display negative zeroes */
	如果(precision >= 0 && val < 0.0 &&
			val > (-0.5 / simple_pow(10, precision))) {
		val = 0.0;
	}

	返回 val;
}

空 print_packages(常量 alpm_list_t *packages)
{
	常量 alpm_list_t *i;
	如果(!config->print_format) {
		config->print_format = strdup("%l");
	}
	循环(i = packages; i; i = alpm_list_next(i)) {
		alpm_pkg_t *pkg = i->data;
		字符 *string = strdup(config->print_format);
		字符 *temp = string;
		/* %a : arch */
		如果(strstr(temp, "%a")) {
			常量 字符 *arch = alpm_pkg_get_arch(pkg);
			如果(arch == NULL) {
				arch = "";
			}
			string = strreplace(temp, "%a", arch);
			free(temp);
			temp = string;
		}
		/* %b : build date */
		如果(strstr(temp, "%b")) {
			字符 bdatestr[50] = "";
			time_t bdate = (time_t)alpm_pkg_get_builddate(pkg);
			如果(bdate != -1) {
				strftime(bdatestr, 50, "%c", localtime(&bdate));
				string = strreplace(temp, "%b", bdatestr);
				free(temp);
				temp = string;
			}
		}
		/* %d : description */
		PRINT_FORMAT_STRING(temp, "%d", alpm_pkg_get_desc)
		/* %e : pkgbase */
		PRINT_FORMAT_STRING(temp, "%e", alpm_pkg_get_base)
		/* %f : filename */
		PRINT_FORMAT_STRING(temp, "%f", alpm_pkg_get_filename)
		/* %g : base64 encoded PGP signature */
		PRINT_FORMAT_STRING(temp, "%g", alpm_pkg_get_base64_sig)
		/* %h : sha25sum */
		PRINT_FORMAT_STRING(temp, "%h", alpm_pkg_get_sha256sum)
		/* %n : pkgname */
		PRINT_FORMAT_STRING(temp, "%n", alpm_pkg_get_name)
		/* %p : packager */
		PRINT_FORMAT_STRING(temp, "%p", alpm_pkg_get_packager)
		/* %v : pkgver */
		PRINT_FORMAT_STRING(temp, "%v", alpm_pkg_get_version)
		/* %m : md5sum */
		PRINT_FORMAT_STRING(temp, "%m", alpm_pkg_get_md5sum)
		/* %l : location */
		如果(strstr(temp, "%l")) {
			字符 *pkgloc = pkg_get_location(pkg);
			string = strreplace(temp, "%l", pkgloc);
			free(pkgloc);
			free(temp);
			temp = string;
		}
		/* %r : repo */
		如果(strstr(temp, "%r")) {
			常量 字符 *repo = "local";
			alpm_db_t *db = alpm_pkg_get_db(pkg);
			如果(db) {
				repo = alpm_db_get_name(db);
			}
			string = strreplace(temp, "%r", repo);
			free(temp);
			temp = string;
		}
		/* %s : size */
		如果(strstr(temp, "%s")) {
			字符 *size;
			pm_asprintf(&size, "%jd", (intmax_t)pkg_get_size(pkg));
			string = strreplace(temp, "%s", size);
			free(size);
			free(temp);
			temp = string;
		}
		/* %u : url */
		PRINT_FORMAT_STRING(temp, "%u", alpm_pkg_get_url)
		/* %C : checkdepends */
		PRINT_FORMAT_LIST(temp, "%C", alpm_pkg_get_checkdepends, alpm_dep_compute_string)
		/* %D : depends */
		PRINT_FORMAT_LIST(temp, "%D", alpm_pkg_get_depends, alpm_dep_compute_string)
		/* %G : groups */
		PRINT_FORMAT_LIST(temp, "%G", alpm_pkg_get_groups, NULL)
		/* %H : conflicts */
		PRINT_FORMAT_LIST(temp, "%H", alpm_pkg_get_conflicts, alpm_dep_compute_string)
		/* %M : makedepends */
		PRINT_FORMAT_LIST(temp, "%M", alpm_pkg_get_makedepends, alpm_dep_compute_string)
		/* %O : optdepends */
		PRINT_FORMAT_LIST(temp, "%O", alpm_pkg_get_optdepends, alpm_dep_compute_string)
		/* %P : provides */
		PRINT_FORMAT_LIST(temp, "%P", alpm_pkg_get_provides, alpm_dep_compute_string)
		/* %R : replaces */
		PRINT_FORMAT_LIST(temp, "%R", alpm_pkg_get_replaces, alpm_dep_compute_string)
		/* %L : license */
		PRINT_FORMAT_LIST(temp, "%L", alpm_pkg_get_licenses, NULL)

		printf("%s\n", string);
		free(string);
	}
}

/**
 * Helper function for comparing depends using the alpm "compare func"
 * signature. The function descends through the structure in the following
 * comparison order: name, modifier (e.g., '>', '='), version, description.
 * @param d1 the first depend structure
 * @param d2 the second depend structure
 * @return -1, 0, or 1 if first is <, ==, or > second
 */
静态 整数 depend_cmp(常量 空 *d1, 常量 空 *d2)
{
	常量 alpm_depend_t *dep1 = d1;
	常量 alpm_depend_t *dep2 = d2;
	整数 ret;

	ret = strcmp(dep1->name, dep2->name);
	如果(ret == 0) {
		ret = dep1->mod - dep2->mod;
	}
	如果(ret == 0) {
		如果(dep1->version && dep2->version) {
			ret = strcmp(dep1->version, dep2->version);
		} 否则 如果(!dep1->version && dep2->version) {
			ret = -1;
		} 否则 如果(dep1->version && !dep2->version) {
			ret = 1;
		}
	}
	如果(ret == 0) {
		如果(dep1->desc && dep2->desc) {
			ret = strcmp(dep1->desc, dep2->desc);
		} 否则 如果(!dep1->desc && dep2->desc) {
			ret = -1;
		} 否则 如果(dep1->desc && !dep2->desc) {
			ret = 1;
		}
	}

	返回 ret;
}

静态 字符 *make_optstring(alpm_depend_t *optdep)
{
	alpm_db_t *localdb = alpm_get_localdb(config->handle);
	字符 *optstring = alpm_dep_compute_string(optdep);
	字符 *status = NULL;
	如果(alpm_find_satisfier(alpm_db_get_pkgcache(localdb), optstring)) {
		status = _(" [installed]");
	} 否则 如果(alpm_find_satisfier(alpm_trans_get_add(config->handle), optstring)) {
		status = _(" [pending]");
	}
	如果(status) {
		optstring = realloc(optstring, strlen(optstring) + strlen(status) + 1);
		strcpy(optstring + strlen(optstring), status);
	}
	返回 optstring;
}

空 display_new_optdepends(alpm_pkg_t *oldpkg, alpm_pkg_t *newpkg)
{
	alpm_list_t *i, *old, *new, *optdeps, *optstrings = NULL;

	old = alpm_pkg_get_optdepends(oldpkg);
	new = alpm_pkg_get_optdepends(newpkg);
	optdeps = alpm_list_diff(new, old, depend_cmp);

	/* turn optdepends list into a text list */
	循环(i = optdeps; i; i = alpm_list_next(i)) {
		alpm_depend_t *optdep = i->data;
		optstrings = alpm_list_add(optstrings, make_optstring(optdep));
	}

	如果(optstrings) {
		printf(_("New optional dependencies for %s\n"), alpm_pkg_get_name(newpkg));
		无符号 短整型 cols = getcols();
		list_display_linebreak("   ", optstrings, cols);
	}

	alpm_list_free(optdeps);
	FREELIST(optstrings);
}

空 display_optdepends(alpm_pkg_t *pkg)
{
	alpm_list_t *i, *optdeps, *optstrings = NULL;

	optdeps = alpm_pkg_get_optdepends(pkg);

	/* turn optdepends list into a text list */
	循环(i = optdeps; i; i = alpm_list_next(i)) {
		alpm_depend_t *optdep = i->data;
		optstrings = alpm_list_add(optstrings, make_optstring(optdep));
	}

	如果(optstrings) {
		printf(_("Optional dependencies for %s\n"), alpm_pkg_get_name(pkg));
		无符号 短整型 cols = getcols();
		list_display_linebreak("   ", optstrings, cols);
	}

	FREELIST(optstrings);
}

静态 空 display_repo_list(常量 字符 *dbname, alpm_list_t *list,
		无符号 短整型 cols)
{
	常量 字符 *prefix = "  ";
	常量 colstr_t *colstr = &config->colstr;

	colon_printf(_("Repository %s%s\n"), colstr->repo, dbname);
	list_display(prefix, list, cols);
}

空 select_display(常量 alpm_list_t *pkglist)
{
	常量 alpm_list_t *i;
	整数 nth = 1;
	alpm_list_t *list = NULL;
	字符 *string = NULL;
	常量 字符 *dbname = NULL;
	无符号 短整型 cols = getcols();

	循环(i = pkglist; i; i = i->next) {
		alpm_pkg_t *pkg = i->data;
		alpm_db_t *db = alpm_pkg_get_db(pkg);

		如果(!dbname) {
			dbname = alpm_db_get_name(db);
		}
		如果(strcmp(alpm_db_get_name(db), dbname) != 0) {
			display_repo_list(dbname, list, cols);
			FREELIST(list);
			dbname = alpm_db_get_name(db);
		}
		string = NULL;
		pm_asprintf(&string, "%d) %s", nth, alpm_pkg_get_name(pkg));
		list = alpm_list_add(list, string);
		nth++;
	}
	display_repo_list(dbname, list, cols);
	FREELIST(list);
}

静态 整数 parseindex(字符 *s, 整数 *val, 整数 min, 整数 max)
{
	字符 *endptr = NULL;
	整数 n = strtol(s, &endptr, 10);
	如果(*endptr == '\0') {
		如果(n < min || n > max) {
			pm_printf(ALPM_LOG_ERROR,
					_("invalid value: %d is not between %d and %d\n"),
					n, min, max);
			返回 -1;
		}
		*val = n;
		返回 0;
	} 否则 {
		pm_printf(ALPM_LOG_ERROR, _("invalid number: %s\n"), s);
		返回 -1;
	}
}

静态 整数 multiselect_parse(字符 *array, 整数 count, 字符 *response)
{
	字符 *str, *saveptr;

	循环(str = response; ; str = NULL) {
		整数 include = 1;
		整数 start, end;
		size_t len;
		字符 *ends = NULL;
		字符 *starts = strtok_r(str, " ,", &saveptr);

		如果(starts == NULL) {
			中断;
		}
		len = strtrim(starts);
		如果(len == 0) {
			继续;
		}

		如果(*starts == '^') {
			starts++;
			len--;
			include = 0;
		} 否则 如果(str) {
			/* if first token is including, we deselect all targets */
			memset(array, 0, count);
		}

		如果(len > 1) {
			/* check for range */
			字符 *p;
			如果((p = strchr(starts + 1, '-'))) {
				*p = 0;
				ends = p + 1;
			}
		}

		如果(parseindex(starts, &start, 1, count) != 0) {
			返回 -1;
		}

		如果(!ends) {
			array[start - 1] = include;
		} 否则 {
			如果(parseindex(ends, &end, start, count) != 0) {
				返回 -1;
			}
			做 {
				array[start - 1] = include;
			} 当(start++ < end);
		}
	}

	返回 0;
}

空 console_cursor_hide(空) {
	如果(isatty(fileno(stdout))) {
		printf(CURSOR_HIDE_ANSICODE);
	}
}

空 console_cursor_show(空) {
	如果(isatty(fileno(stdout))) {
		printf(CURSOR_SHOW_ANSICODE);

		/* We typically explicitly show the cursor either when we are
		 * getting input from stdin, or when we are in the process of
		 * exiting. In the former case, it's not guaranteed that the
		 * terminal will see the command before reading from stdin. In
		 * the latter case, we need to make sure that if we get a
		 * further TERM/INT after we return signal disposition to
		 * SIG_DFL, it doesn't leave the cursor invisible.
		 */
		fflush(stdout);
	}
}

字符 *safe_fgets_stdin(字符 *s, 整数 size)
{
	字符 *result;
	console_cursor_show();
	result = safe_fgets(s, size, stdin);
	console_cursor_hide();
	返回 result;
}

整数 multiselect_question(字符 *array, 整数 count)
{
	字符 *response, *lastchar;
	FILE *stream;
	size_t response_len = 64;

	如果(config->noconfirm) {
		stream = stdout;
	} 否则 {
		/* Use stderr so questions are always displayed when redirecting output */
		stream = stderr;
	}

	response = malloc(response_len);
	如果(!response) {
		返回 -1;
	}
	lastchar = response + response_len - 1;
	/* sentinel byte to later see if we filled up the entire string */
	*lastchar = 1;

	当(1) {
		memset(array, 1, count);

		fprintf(stream, "\n");
		fprintf(stream, _("Enter a selection (default=all)"));
		fprintf(stream, ": ");
		fflush(stream);

		如果(config->noconfirm) {
			fprintf(stream, "\n");
			中断;
		}

		flush_term_input(fileno(stdin));

		如果(safe_fgets_stdin(response, response_len)) {
			常量 size_t response_incr = 64;
			size_t len;
			/* handle buffer not being large enough to read full line case */
			当(*lastchar == '\0' && lastchar[-1] != '\n') {
				字符 *new_response;
				response_len += response_incr;
				new_response = realloc(response, response_len);
				如果(!new_response) {
					free(response);
					返回 -1;
				}
				response = new_response;
				lastchar = response + response_len - 1;
				/* sentinel byte */
				*lastchar = 1;
				如果(safe_fgets_stdin(response + response_len - response_incr - 1,
							response_incr + 1) == 0) {
					free(response);
					返回 -1;
				}
			}

			len = strtrim(response);
			如果(len > 0) {
				如果(multiselect_parse(array, count, response) == -1) {
					/* only loop if user gave an invalid answer */
					继续;
				}
			}
			中断;
		} 否则 {
			free(response);
			返回 -1;
		}
	}

	free(response);
	返回 0;
}

整数 select_question(整数 count)
{
	字符 response[32];
	FILE *stream;
	整数 preset = 1;

	如果(config->noconfirm) {
		stream = stdout;
	} 否则 {
		/* Use stderr so questions are always displayed when redirecting output */
		stream = stderr;
	}

	当(1) {
		fprintf(stream, "\n");
		fprintf(stream, _("Enter a number (default=%d)"), preset);
		fprintf(stream, ": ");
		fflush(stream);

		如果(config->noconfirm) {
			fprintf(stream, "\n");
			中断;
		}

		flush_term_input(fileno(stdin));

		如果(safe_fgets_stdin(response, 大小(response))) {
			size_t len = strtrim(response);
			如果(len > 0) {
				整数 n;
				如果(parseindex(response, &n, 1, count) != 0) {
					继续;
				}
				返回 (n - 1);
			}
		}
		中断;
	}

	返回 (preset - 1);
}

#define CMP(x, y) ((x) < (y) ? -1 : ((x) > (y) ? 1 : 0))

静态 整数 mbscasecmp(常量 字符 *s1, 常量 字符 *s2)
{
	size_t len1 = strlen(s1), len2 = strlen(s2);
	wchar_t c1, c2;
	常量 字符 *p1 = s1, *p2 = s2;
	mbstate_t ps1, ps2;
	memset(&ps1, 0, 大小(mbstate_t));
	memset(&ps2, 0, 大小(mbstate_t));
	当(*p1 && *p2) {
		size_t b1 = mbrtowc(&c1, p1, len1, &ps1);
		size_t b2 = mbrtowc(&c2, p2, len2, &ps2);
		如果(b1 == (size_t) -2 || b1 == (size_t) -1
				|| b2 == (size_t) -2 || b2 == (size_t) -1) {
			/* invalid multi-byte string, fall back to strcasecmp */
			返回 strcasecmp(p1, p2);
		}
		如果(b1 == 0 || b2 == 0) {
			返回 CMP(c1, c2);
		}
		c1 = towlower(c1);
		c2 = towlower(c2);
		如果(c1 != c2) {
			返回 CMP(c1, c2);
		}
		p1 += b1;
		p2 += b2;
		len1 -= b1;
		len2 -= b2;
	}
	返回 CMP(*p1, *p2);
}

/* presents a prompt and gets a Y/N answer */
属性((format(printf, 2, 0)))
静态 整数 question(短整型 preset, 常量 字符 *format, va_list args)
{
	字符 response[32];
	FILE *stream;
	整数 fd_in = fileno(stdin);

	如果(config->noconfirm) {
		stream = stdout;
	} 否则 {
		/* Use stderr so questions are always displayed when redirecting output */
		stream = stderr;
	}

	/* ensure all text makes it to the screen before we prompt the user */
	fflush(stdout);
	fflush(stderr);

	fputs(config->colstr.colon, stream);
	vfprintf(stream, format, args);

	如果(preset) {
		fprintf(stream, " %s ", _("[Y/n]"));
	} 否则 {
		fprintf(stream, " %s ", _("[y/N]"));
	}

	fputs(config->colstr.nocolor, stream);
	fflush(stream);

	如果(config->noconfirm) {
		fprintf(stream, "\n");
		返回 preset;
	}

	flush_term_input(fd_in);

	如果(safe_fgets_stdin(response, 大小(response))) {
		size_t len = strtrim(response);
		如果(len == 0) {
			返回 preset;
		}

		/* if stdin is piped, response does not get printed out, and as a result
		 * a \n is missing, resulting in broken output */
		如果(!isatty(fd_in)) {
			fprintf(stream, "%s\n", response);
		}

		如果(mbscasecmp(response, _("Y")) == 0 || mbscasecmp(response, _("YES")) == 0) {
			返回 1;
		} 否则 如果(mbscasecmp(response, _("N")) == 0 || mbscasecmp(response, _("NO")) == 0) {
			返回 0;
		}
	}
	返回 0;
}

整数 yesno(常量 字符 *format, ...)
{
	整数 ret;
	va_list args;

	va_start(args, format);
	ret = question(1, format, args);
	va_end(args);

	返回 ret;
}

整数 noyes(常量 字符 *format, ...)
{
	整数 ret;
	va_list args;

	va_start(args, format);
	ret = question(0, format, args);
	va_end(args);

	返回 ret;
}

整数 colon_printf(常量 字符 *fmt, ...)
{
	整数 ret;
	va_list args;

	va_start(args, fmt);
	fputs(config->colstr.colon, stdout);
	ret = vprintf(fmt, args);
	fputs(config->colstr.nocolor, stdout);
	va_end(args);

	fflush(stdout);
	返回 ret;
}

整数 pm_printf(alpm_loglevel_t level, 常量 字符 *format, ...)
{
	整数 ret;
	va_list args;

	/* print the message using va_arg list */
	va_start(args, format);
	ret = pm_vfprintf(stderr, level, format, args);
	va_end(args);

	返回 ret;
}

整数 pm_asprintf(字符 **string, 常量 字符 *format, ...)
{
	整数 ret = 0;
	va_list args;

	/* print the message using va_arg list */
	va_start(args, format);
	如果(vasprintf(string, format, args) == -1) {
		pm_printf(ALPM_LOG_ERROR, _("failed to allocate string\n"));
		ret = -1;
	}
	va_end(args);

	返回 ret;
}

整数 pm_sprintf(字符 **string, alpm_loglevel_t level, 常量 字符 *format, ...)
{
	整数 ret = 0;
	va_list args;

	/* print the message using va_arg list */
	va_start(args, format);
	ret = pm_vasprintf(string, level, format, args);
	va_end(args);

	返回 ret;
}

整数 pm_vasprintf(字符 **string, alpm_loglevel_t level, 常量 字符 *format, va_list args)
{
	整数 ret = 0;
	字符 *msg = NULL;

	/* if current logmask does not overlap with level, do not print msg */
	如果(!(config->logmask & level)) {
		返回 ret;
	}

	/* print the message using va_arg list */
	ret = vasprintf(&msg, format, args);

	/* print a prefix to the message */
	开关(level) {
		情况 ALPM_LOG_ERROR:
			pm_asprintf(string, "%s%s%s%s", config->colstr.err, _("error: "),
								config->colstr.nocolor, msg);
			中断;
		情况 ALPM_LOG_WARNING:
			pm_asprintf(string, "%s%s%s%s", config->colstr.warn, _("warning: "),
								config->colstr.nocolor, msg);
			中断;
		情况 ALPM_LOG_DEBUG:
			pm_asprintf(string, "debug: %s", msg);
			中断;
		情况 ALPM_LOG_FUNCTION:
			pm_asprintf(string, "function: %s", msg);
			中断;
		默认:
			pm_asprintf(string, "%s", msg);
			中断;
	}
	free(msg);

	返回 ret;
}

整数 pm_vfprintf(FILE *stream, alpm_loglevel_t level, 常量 字符 *format, va_list args)
{
	整数 ret = 0;

	/* if current logmask does not overlap with level, do not print msg */
	如果(!(config->logmask & level)) {
		返回 ret;
	}

#if defined(PACMAN_DEBUG)
	/* If debug is on, we'll timestamp the output */
	如果(config->logmask & ALPM_LOG_DEBUG) {
		time_t t;
		结构体 tm *tmp;
		字符 timestr[10] = {0};

		t = time(NULL);
		tmp = localtime(&t);
		strftime(timestr, 9, "%H:%M:%S", tmp);
		timestr[8] = '\0';

		fprintf(stream, "[%s] ", timestr);
	}
#endif

	/* print a prefix to the message */
	开关(level) {
		情况 ALPM_LOG_ERROR:
			fprintf(stream, "%s%s%s", config->colstr.err, _("error: "),
					config->colstr.nocolor);
			中断;
		情况 ALPM_LOG_WARNING:
			fprintf(stream, "%s%s%s", config->colstr.warn, _("warning: "),
					config->colstr.nocolor);
			中断;
		情况 ALPM_LOG_DEBUG:
			fprintf(stream, "debug: ");
			中断;
		情况 ALPM_LOG_FUNCTION:
			fprintf(stream, "function: ");
			中断;
		默认:
			中断;
	}

	/* print the message using va_arg list */
	ret = vfprintf(stream, format, args);
	返回 ret;
}

字符 *arg_to_string(整数 argc, 字符 *argv[])
{
	字符 *cl_text, *p;
	size_t size = 0;
	整数 i;
	循环(i = 0; i < argc; i++) {
		size += strlen(argv[i]) + 1;
	}
	如果(!size) {
		返回 NULL;
	}
	如果(!(cl_text = malloc(size))) {
		返回 NULL;
	}
	循环(p = cl_text, i = 0; i + 1 < argc; i++) {
		strcpy(p, argv[i]);
		p += strlen(argv[i]);
		*p++ = ' ';
	}
	strcpy(p, argv[i]);
	返回 cl_text;
}

/* Moves console cursor `lines` up */
空 console_cursor_move_up(无符号 整数 lines)
{
	printf("\x1B[%dF", lines);
}

/* Moves console cursor `lines` down */
空 console_cursor_move_down(无符号 整数 lines)
{
	printf("\x1B[%dE", lines);
}

/* Erases line from the current cursor position till the end of the line */
空 console_erase_line(空)
{
	printf("\x1B[K");
}
