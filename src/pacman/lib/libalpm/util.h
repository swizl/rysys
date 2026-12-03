/*
 *  util.h
 *
 *  Copyright (c) 2006-2024 Pacman Development Team <pacman-dev@lists.archlinux.org>
 *  Copyright (c) 2002-2006 by Judd Vinet <jvinet@zeroflux.org>
 *  Copyright (c) 2005 by Aurelien Foret <orelien@chez.com>
 *  Copyright (c) 2005 by Christian Hamar <krics@linuxforum.hu>
 *  Copyright (c) 2006 by David Kimpe <dnaku@frugalware.org>
 *  Copyright (c) 2005, 2006 by Miklos Vajna <vmiklos@frugalware.org>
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
#ifndef ALPM_UTIL_H
#define ALPM_UTIL_H

#include "alpm_list.h"
#include "alpm.h"
#include "package.h" /* alpm_pkg_t */
#include "handle.h" /* alpm_handle_t */
#include "util-common.h"

#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include <stddef.h> /* size_t */
#include <sys/types.h>
#include <math.h> /* fabs */
#include <float.h> /* DBL_EPSILON */
#include <fcntl.h> /* open, close */

#include <archive.h> /* struct archive */

#ifdef ENABLE_NLS
#include <libintl.h> /* here so it doesn't need to be included elsewhere */
/* define _() as shortcut for gettext() */
#define _(str) dgettext ("libalpm", str)
#else
#define _(s) (char *)s
#endif

空 _alpm_alloc_fail(size_t size);

#define MALLOC(p, s, action) do { p = malloc(s); if(p == NULL) { _alpm_alloc_fail(s); action; } } while(0)
#define CALLOC(p, l, s, action) do { p = calloc(l, s); if(p == NULL) { _alpm_alloc_fail(l * s); action; } } while(0)
#define REALLOC(p, s, action) do { void* np = realloc(p, s); if(np == NULL) { _alpm_alloc_fail(s); action; } else { p = np; } } while(0)
/* This strdup macro is NULL safe- copying NULL will yield NULL */
#define STRDUP(r, s, action) do { if(s != NULL) { r = strdup(s); if(r == NULL) { _alpm_alloc_fail(strlen(s)); action; } } else { r = NULL; } } while(0)
#define STRNDUP(r, s, l, action) do { if(s != NULL) { r = strndup(s, l); if(r == NULL) { _alpm_alloc_fail(l); action; } } else { r = NULL; } } while(0)

#define FREE(p) do { free(p); p = NULL; } while(0)

#define ASSERT(cond, action) do { if(!(cond)) { action; } } while(0)

#define RET_ERR_VOID(handle, err) do { \
	_alpm_log(handle, ALPM_LOG_DEBUG, "returning error %d from %s (%s: %d) : %s\n", err, __func__, __FILE__, __LINE__, alpm_strerror(err)); \
	(handle)->pm_errno = (err); \
	return; } while(0)

#define RET_ERR(handle, err, ret) do { \
	_alpm_log(handle, ALPM_LOG_DEBUG, "returning error %d from %s (%s: %d) : %s\n", err, __func__, __FILE__, __LINE__, alpm_strerror(err)); \
	(handle)->pm_errno = (err); \
	return (ret); } while(0)

#define GOTO_ERR(handle, err, label) do { \
	_alpm_log(handle, ALPM_LOG_DEBUG, "got error %d at %s (%s: %d) : %s\n", err, __func__, __FILE__, __LINE__, alpm_strerror(err)); \
	(handle)->pm_errno = (err); \
	goto label; } while(0)

#define RET_ERR_ASYNC_SAFE(handle, err, ret) do { \
	(handle)->pm_errno = (err); \
	return (ret); } while(0)

#define CHECK_HANDLE(handle, action) do { if(!(handle)) { action; } (handle)->pm_errno = ALPM_ERR_OK; } while(0)

/** Standard buffer size used throughout the library. */
#ifdef BUFSIZ
#define ALPM_BUFFER_SIZE BUFSIZ
#else
#define ALPM_BUFFER_SIZE 8192
#endif

#ifndef O_BINARY
#define O_BINARY 0
#endif

#define OPEN(fd, path, flags) do { fd = open(path, flags | O_BINARY); } while(fd == -1 && errno == EINTR)

/**
 * Used as a buffer/state holder for _alpm_archive_fgets().
 */
结构体 archive_read_buffer {
	字符 *line;
	字符 *line_offset;
	size_t line_size;
	size_t max_line_size;
	size_t real_line_size;

	字符 *block;
	字符 *block_offset;
	size_t block_size;

	整数 ret;
};

整数 _alpm_makepath(常量 字符 *path);
整数 _alpm_makepath_mode(常量 字符 *path, mode_t mode);
整数 _alpm_copyfile(常量 字符 *src, 常量 字符 *dest);
size_t _alpm_strip_newline(字符 *str, size_t len);

整数 _alpm_open_archive(alpm_handle_t *handle, 常量 字符 *path,
		结构体 stat *buf, 结构体 archive **archive, alpm_errno_t error);
整数 _alpm_unpack_single(alpm_handle_t *handle, 常量 字符 *archive,
		常量 字符 *prefix, 常量 字符 *filename);
整数 _alpm_unpack(alpm_handle_t *handle, 常量 字符 *archive, 常量 字符 *prefix,
		alpm_list_t *list, 整数 breakfirst);

ssize_t _alpm_files_in_directory(alpm_handle_t *handle, 常量 字符 *path, 整数 full_count);

类型定义 ssize_t (*_alpm_cb_io)(空 *buf, ssize_t len, 空 *ctx);

整数 _alpm_run_chroot(alpm_handle_t *handle, 常量 字符 *cmd, 字符 *常量 argv[],
		_alpm_cb_io in_cb, 空 *in_ctx);
整数 _alpm_ldconfig(alpm_handle_t *handle);
整数 _alpm_str_cmp(常量 空 *s1, 常量 空 *s2);
字符 *_alpm_filecache_find(alpm_handle_t *handle, 常量 字符 *filename);
/* Checks whether a file exists in cache */
整数 _alpm_filecache_exists(alpm_handle_t *handle, 常量 字符 *filename);
常量 字符 *_alpm_filecache_setup(alpm_handle_t *handle);
/* Unlike many uses of alpm_pkgvalidation_t, _alpm_test_checksum expects
 * an enum value rather than a bitfield. */
整数 _alpm_test_checksum(常量 字符 *filepath, 常量 字符 *expected, alpm_pkgvalidation_t type);
整数 _alpm_archive_fgets(结构体 archive *a, 结构体 archive_read_buffer *b);
整数 _alpm_splitname(常量 字符 *target, 字符 **name, 字符 **version,
		无符号 长整型 *name_hash);
无符号 长整型 _alpm_hash_sdbm(常量 字符 *str);
off_t _alpm_strtoofft(常量 字符 *line);
alpm_time_t _alpm_parsedate(常量 字符 *line);
整数 _alpm_raw_cmp(常量 字符 *first, 常量 字符 *second);
整数 _alpm_raw_ncmp(常量 字符 *first, 常量 字符 *second, size_t max);
整数 _alpm_access(alpm_handle_t *handle, 常量 字符 *dir, 常量 字符 *file, 整数 amode);
整数 _alpm_fnmatch_patterns(alpm_list_t *patterns, 常量 字符 *string);
整数 _alpm_fnmatch(常量 空 *pattern, 常量 空 *string);
空 *_alpm_realloc(空 **data, size_t *current, 常量 size_t required);
空 *_alpm_greedy_grow(空 **data, size_t *current, 常量 size_t required);
alpm_errno_t _alpm_read_file(常量 字符 *filepath, 无符号 字符 **data, size_t *data_len);

#ifndef HAVE_STRSEP
字符 *strsep(字符 **, 常量 字符 *);
#endif

/* check exported library symbols with: nm -C -D <lib> */
#define SYMEXPORT __attribute__((visibility("default")))

#define UNUSED __attribute__((unused))

#endif /* ALPM_UTIL_H */
