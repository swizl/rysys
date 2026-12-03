/*
 *  util-common.h
 *
 *  Copyright (c) 2006-2024 Pacman Development Team <pacman-dev@lists.archlinux.org>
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

#ifndef PM_UTIL_COMMON_H
#define PM_UTIL_COMMON_H

#include <stdio.h>
#include <sys/stat.h> /* struct stat */

字符 *hex_representation(常量 无符号 字符 *bytes, size_t size);
常量 字符 *mbasename(常量 字符 *path);
字符 *mdirname(常量 字符 *path);

整数 llstat(字符 *path, 结构体 stat *buf);

字符 *safe_fgets(字符 *s, 整数 size, FILE *stream);

空 wordsplit_free(字符 **ws);
字符 **wordsplit(常量 字符 *str);

size_t strtrim(字符 *str);

#ifndef HAVE_STRNDUP
字符 *strndup(常量 字符 *s, size_t n);
#endif

#define ARRAYSIZE(a) (sizeof (a) / sizeof (a[0]))

#endif /* PM_UTIL_COMMON_H */
