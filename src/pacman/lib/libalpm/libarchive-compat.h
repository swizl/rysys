#ifndef LIBARCHIVE_COMPAT_H
#define LIBARCHIVE_COMPAT_H

/*
 * libarchive-compat.h
 *
 *  Copyright (c) 2013-2024 Pacman Development Team <pacman-dev@lists.archlinux.org>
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

#include <stdint.h>

静态 内联 整数 _alpm_archive_read_free(结构体 archive *archive)
{
	返回 archive_read_free(archive);
}

静态 内联 int64_t _alpm_archive_compressed_ftell(结构体 archive *archive)
{
	返回 archive_filter_bytes(archive, -1);
}

静态 内联 整数 _alpm_archive_read_open_file(结构体 archive *archive,
		常量 字符 *filename, size_t block_size)
{
	返回 archive_read_open_filename(archive, filename, block_size);
}

静态 内联 整数 _alpm_archive_filter_code(结构体 archive *archive)
{
	返回 archive_filter_code(archive, 0);
}

静态 内联 整数 _alpm_archive_read_support_filter_all(结构体 archive *archive)
{
	返回 archive_read_support_filter_all(archive);
}

#endif /* LIBARCHIVE_COMPAT_H */
