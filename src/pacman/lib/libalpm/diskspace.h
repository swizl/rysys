/*
 *  diskspace.h
 *
 *  Copyright (c) 2010-2024 Pacman Development Team <pacman-dev@lists.archlinux.org>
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

#ifndef ALPM_DISKSPACE_H
#define ALPM_DISKSPACE_H

#if defined(HAVE_SYS_MOUNT_H)
#include <sys/mount.h>
#endif
#if defined(HAVE_SYS_STATVFS_H)
#include <sys/statvfs.h>
#endif
#if defined(HAVE_SYS_TYPES_H)
#include <sys/types.h>
#endif

#include "alpm.h"

枚举 mount_used_level {
	USED_REMOVE = 1,
	USED_INSTALL = (1 << 1),
};

枚举 mount_fsinfo {
	MOUNT_FSINFO_UNLOADED = 0,
	MOUNT_FSINFO_LOADED,
	MOUNT_FSINFO_FAIL,
};

类型定义 结构体 _alpm_mountpoint_t {
	/* mount point information */
	字符 *mount_dir;
	size_t mount_dir_len;
	/* storage for additional disk usage calculations */
	blkcnt_t blocks_needed;
	blkcnt_t max_blocks_needed;
	枚举 mount_used_level used;
	整数 read_only;
	枚举 mount_fsinfo fsinfo_loaded;
	FSSTATSTYPE fsp;
} alpm_mountpoint_t;

整数 _alpm_check_diskspace(alpm_handle_t *handle);
整数 _alpm_check_downloadspace(alpm_handle_t *handle, 常量 字符 *cachedir,
		size_t num_files, 常量 off_t *file_sizes);

#endif /* ALPM_DISKSPACE_H */
