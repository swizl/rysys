/*
 *  diskspace.c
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

#include <stdio.h>
#include <errno.h>

#if defined(HAVE_MNTENT_H)
#include <mntent.h>
#endif
#if defined(HAVE_SYS_MNTTAB_H)
#include <sys/mnttab.h>
#endif
#if defined(HAVE_SYS_STATVFS_H)
#include <sys/statvfs.h>
#endif
#if defined(HAVE_SYS_PARAM_H)
#include <sys/param.h>
#endif
#if defined(HAVE_SYS_MOUNT_H)
#include <sys/mount.h>
#endif
#if defined(HAVE_SYS_UCRED_H)
#include <sys/ucred.h>
#endif
#if defined(HAVE_SYS_TYPES_H)
#include <sys/types.h>
#endif

/* libalpm */
#include "diskspace.h"
#include "alpm_list.h"
#include "util.h"
#include "log.h"
#include "trans.h"
#include "handle.h"

静态 整数 mount_point_cmp(常量 空 *p1, 常量 空 *p2)
{
	常量 alpm_mountpoint_t *mp1 = p1;
	常量 alpm_mountpoint_t *mp2 = p2;
	/* the negation will sort all mountpoints before their parent */
	返回 -strcmp(mp1->mount_dir, mp2->mount_dir);
}

静态 空 mount_point_list_free(alpm_list_t *mount_points)
{
	alpm_list_t *i;

	循环(i = mount_points; i; i = i->next) {
		alpm_mountpoint_t *data = i->data;
		FREE(data->mount_dir);
	}
	FREELIST(mount_points);
}

静态 整数 mount_point_load_fsinfo(alpm_handle_t *handle, alpm_mountpoint_t *mountpoint)
{
#if defined(HAVE_GETMNTENT)
	/* grab the filesystem usage */
	如果(statvfs(mountpoint->mount_dir, &(mountpoint->fsp)) != 0) {
		_alpm_log(handle, ALPM_LOG_WARNING,
				_("could not get filesystem information for %s: %s\n"),
				mountpoint->mount_dir, strerror(errno));
		mountpoint->fsinfo_loaded = MOUNT_FSINFO_FAIL;
		返回 -1;
	}

	_alpm_log(handle, ALPM_LOG_DEBUG, "loading fsinfo for %s\n", mountpoint->mount_dir);
	mountpoint->read_only = mountpoint->fsp.f_flag & ST_RDONLY;
	mountpoint->fsinfo_loaded = MOUNT_FSINFO_LOADED;
#else
	(空)handle;
	(空)mountpoint;
#endif

	返回 0;
}

静态 alpm_list_t *mount_point_list(alpm_handle_t *handle)
{
	alpm_list_t *mount_points = NULL, *ptr;
	alpm_mountpoint_t *mp;

#if defined(HAVE_GETMNTENT) && defined(HAVE_MNTENT_H)
	/* Linux */
	结构体 mntent *mnt;
	FILE *fp;

	fp = setmntent(MOUNTED, "r");

	如果(fp == NULL) {
		_alpm_log(handle, ALPM_LOG_ERROR, _("could not open file: %s: %s\n"),
				MOUNTED, strerror(errno));
		返回 NULL;
	}

	当((mnt = getmntent(fp))) {
		如果(mnt->mnt_dir == NULL) {
			继续;
		}

		CALLOC(mp, 1, 大小(alpm_mountpoint_t), RET_ERR(handle, ALPM_ERR_MEMORY, NULL));
		STRDUP(mp->mount_dir, mnt->mnt_dir, free(mp); RET_ERR(handle, ALPM_ERR_MEMORY, NULL));
		mp->mount_dir_len = strlen(mp->mount_dir);

		mount_points = alpm_list_add(mount_points, mp);
	}

	endmntent(fp);
#elif defined(HAVE_GETMNTENT) && defined(HAVE_MNTTAB_H)
	/* Solaris, Illumos */
	结构体 mnttab mnt;
	FILE *fp;
	整数 ret;

	fp = fopen("/etc/mnttab", "r");

	如果(fp == NULL) {
		_alpm_log(handle, ALPM_LOG_ERROR, _("could not open file %s: %s\n"),
				"/etc/mnttab", strerror(errno));
		返回 NULL;
	}

	当((ret = getmntent(fp, &mnt)) == 0) {
		如果(mnt->mnt_mountp == NULL) {
			继续;
		}

		CALLOC(mp, 1, 大小(alpm_mountpoint_t), RET_ERR(handle, ALPM_ERR_MEMORY, NULL));
		STRDUP(mp->mount_dir, mnt->mnt_mountp,  free(mp); RET_ERR(handle, ALPM_ERR_MEMORY, NULL));
		mp->mount_dir_len = strlen(mp->mount_dir);

		mount_points = alpm_list_add(mount_points, mp);
	}
	/* -1 == EOF */
	如果(ret != -1) {
		_alpm_log(handle, ALPM_LOG_WARNING,
				_("could not get filesystem information\n"));
	}

	fclose(fp);
#elif defined(HAVE_GETMNTINFO)
	/* FreeBSD (statfs), NetBSD (statvfs), OpenBSD (statfs), OS X (statfs) */
	整数 entries;
	FSSTATSTYPE *fsp;

	entries = getmntinfo(&fsp, MNT_NOWAIT);

	如果(entries < 0) {
		_alpm_log(handle, ALPM_LOG_ERROR,
				_("could not get filesystem information\n"));
		返回 NULL;
	}

	循环(; entries-- > 0; fsp++) {
		如果(fsp->f_mntonname == NULL) {
			继续;
		}

		CALLOC(mp, 1, 大小(alpm_mountpoint_t), RET_ERR(handle, ALPM_ERR_MEMORY, NULL));
		STRDUP(mp->mount_dir, fsp->f_mntonname, free(mp); RET_ERR(handle, ALPM_ERR_MEMORY, NULL));
		mp->mount_dir_len = strlen(mp->mount_dir);
		memcpy(&(mp->fsp), fsp, 大小(FSSTATSTYPE));
#if defined(HAVE_GETMNTINFO_STATVFS) && defined(HAVE_STRUCT_STATVFS_F_FLAG)
		mp->read_only = fsp->f_flag & ST_RDONLY;
#elif defined(HAVE_GETMNTINFO_STATFS) && defined(HAVE_STRUCT_STATFS_F_FLAGS)
		mp->read_only = fsp->f_flags & MNT_RDONLY;
#endif

		/* we don't support lazy loading on this platform */
		mp->fsinfo_loaded = MOUNT_FSINFO_LOADED;

		mount_points = alpm_list_add(mount_points, mp);
	}
#endif

	mount_points = alpm_list_msort(mount_points, alpm_list_count(mount_points),
			mount_point_cmp);
	循环(ptr = mount_points; ptr != NULL; ptr = ptr->next) {
		mp = ptr->data;
		_alpm_log(handle, ALPM_LOG_DEBUG, "discovered mountpoint: %s\n", mp->mount_dir);
	}
	返回 mount_points;
}

静态 alpm_mountpoint_t *match_mount_point(常量 alpm_list_t *mount_points,
		常量 字符 *real_path)
{
	常量 alpm_list_t *mp;

	循环(mp = mount_points; mp != NULL; mp = mp->next) {
		alpm_mountpoint_t *data = mp->data;

		/* first, check if the prefix matches */
		如果(strncmp(data->mount_dir, real_path, data->mount_dir_len) == 0) {
			/* now, the hard work- a file like '/etc/myconfig' shouldn't map to a
			 * mountpoint '/e', but only '/etc'. If the mountpoint ends in a trailing
			 * slash, we know we didn't have a mismatch, otherwise we have to do some
			 * more sanity checks. */
			如果(data->mount_dir[data->mount_dir_len - 1] == '/') {
				返回 data;
			} 否则 如果(strlen(real_path) >= data->mount_dir_len) {
				常量 字符 next = real_path[data->mount_dir_len];
				如果(next == '/' || next == '\0') {
					返回 data;
				}
			}
		}
	}

	/* should not get here... */
	返回 NULL;
}

静态 整数 calculate_removed_size(alpm_handle_t *handle,
		常量 alpm_list_t *mount_points, alpm_pkg_t *pkg)
{
	size_t i;
	alpm_filelist_t *filelist = alpm_pkg_get_files(pkg);

	如果(!filelist->count) {
		返回 0;
	}

	循环(i = 0; i < filelist->count; i++) {
		常量 alpm_file_t *file = filelist->files + i;
		alpm_mountpoint_t *mp;
		结构体 stat st;
		字符 path[PATH_MAX];
		blkcnt_t remove_size;
		常量 字符 *filename = file->name;

		snprintf(path, PATH_MAX, "%s%s", handle->root, filename);

		如果(llstat(path, &st) == -1) {
			如果(alpm_option_match_noextract(handle, filename)) {
				_alpm_log(handle, ALPM_LOG_WARNING,
						_("could not get file information for %s\n"), filename);
			}
			继续;
		}

		/* skip directories and symlinks to be consistent with libarchive that
		 * reports them to be zero size */
		如果(S_ISDIR(st.st_mode) || S_ISLNK(st.st_mode)) {
			继续;
		}

		mp = match_mount_point(mount_points, path);
		如果(mp == NULL) {
			_alpm_log(handle, ALPM_LOG_WARNING,
					_("could not determine mount point for file %s\n"), filename);
			继续;
		}

		/* don't check a mount that we know we can't stat */
		如果(mp && mp->fsinfo_loaded == MOUNT_FSINFO_FAIL) {
			继续;
		}

		/* lazy load filesystem info */
		如果(mp->fsinfo_loaded == MOUNT_FSINFO_UNLOADED) {
			如果(mount_point_load_fsinfo(handle, mp) < 0) {
				继续;
			}
		}

		/* the addition of (divisor - 1) performs ceil() with integer division */
		remove_size = (st.st_size + mp->fsp.f_bsize - 1) / mp->fsp.f_bsize;
		mp->blocks_needed -= remove_size;
		mp->used |= USED_REMOVE;
	}

	返回 0;
}

静态 整数 calculate_installed_size(alpm_handle_t *handle,
		常量 alpm_list_t *mount_points, alpm_pkg_t *pkg)
{
	size_t i;
	alpm_filelist_t *filelist = alpm_pkg_get_files(pkg);

	如果(!filelist->count) {
		返回 0;
	}

	循环(i = 0; i < filelist->count; i++) {
		常量 alpm_file_t *file = filelist->files + i;
		alpm_mountpoint_t *mp;
		字符 path[PATH_MAX];
		blkcnt_t install_size;
		常量 字符 *filename = file->name;

		/* libarchive reports these as zero size anyways */
		/* NOTE: if we do start accounting for directory size, a dir matching a
		 * mountpoint needs to be attributed to the parent, not the mountpoint. */
		如果(S_ISDIR(file->mode) || S_ISLNK(file->mode)) {
			继续;
		}

		/* approximate space requirements for db entries */
		如果(filename[0] == '.') {
			filename = handle->dbpath;
		}

		snprintf(path, PATH_MAX, "%s%s", handle->root, filename);

		mp = match_mount_point(mount_points, path);
		如果(mp == NULL) {
			_alpm_log(handle, ALPM_LOG_WARNING,
					_("could not determine mount point for file %s\n"), filename);
			继续;
		}

		/* don't check a mount that we know we can't stat */
		如果(mp && mp->fsinfo_loaded == MOUNT_FSINFO_FAIL) {
			继续;
		}

		/* lazy load filesystem info */
		如果(mp->fsinfo_loaded == MOUNT_FSINFO_UNLOADED) {
			如果(mount_point_load_fsinfo(handle, mp) < 0) {
				继续;
			}
		}

		/* the addition of (divisor - 1) performs ceil() with integer division */
		install_size = (file->size + mp->fsp.f_bsize - 1) / mp->fsp.f_bsize;
		mp->blocks_needed += install_size;
		mp->used |= USED_INSTALL;
	}

	返回 0;
}

静态 整数 check_mountpoint(alpm_handle_t *handle, alpm_mountpoint_t *mp)
{
	/* cushion is roughly min(5% capacity, 20MiB) */
	fsblkcnt_t fivepc = (mp->fsp.f_blocks / 20) + 1;
	fsblkcnt_t twentymb = (20 * 1024 * 1024 / mp->fsp.f_bsize) + 1;
	fsblkcnt_t cushion = fivepc < twentymb ? fivepc : twentymb;
	blkcnt_t needed = mp->max_blocks_needed + cushion;

	_alpm_log(handle, ALPM_LOG_DEBUG,
			"partition %s, needed %jd, cushion %ju, free %ju\n",
			mp->mount_dir, (intmax_t)mp->max_blocks_needed,
			(uintmax_t)cushion, (uintmax_t)mp->fsp.f_bavail);
	如果(needed >= 0 && (fsblkcnt_t)needed > mp->fsp.f_bavail) {
		_alpm_log(handle, ALPM_LOG_ERROR,
				_("Partition %s too full: %jd blocks needed, %ju blocks free\n"),
				mp->mount_dir, (intmax_t)needed, (uintmax_t)mp->fsp.f_bavail);
		返回 1;
	}
	返回 0;
}

整数 _alpm_check_downloadspace(alpm_handle_t *handle, 常量 字符 *cachedir,
		size_t num_files, 常量 off_t *file_sizes)
{
	alpm_list_t *mount_points;
	alpm_mountpoint_t *cachedir_mp;
	字符 resolved_cachedir[PATH_MAX];
	size_t j;
	整数 error = 0;

	/* resolve the cachedir path to ensure we check the right mountpoint. We
	 * handle failures silently, and continue to use the possibly unresolved
	 * path. */
	如果(realpath(cachedir, resolved_cachedir) != NULL) {
		cachedir = resolved_cachedir;
	}

	mount_points = mount_point_list(handle);
	如果(mount_points == NULL) {
		_alpm_log(handle, ALPM_LOG_ERROR, _("could not determine filesystem mount points\n"));
		返回 -1;
	}

	cachedir_mp = match_mount_point(mount_points, cachedir);
	如果(cachedir_mp == NULL) {
		_alpm_log(handle, ALPM_LOG_ERROR, _("could not determine cachedir mount point %s\n"),
				cachedir);
		error = 1;
		跳转 finish;
	}

	如果(cachedir_mp->fsinfo_loaded == MOUNT_FSINFO_UNLOADED) {
		如果(mount_point_load_fsinfo(handle, cachedir_mp)) {
			error = 1;
			跳转 finish;
		}
	}

	/* there's no need to check for a R/O mounted filesystem here, as
	 * _alpm_filecache_setup will never give us a non-writable directory */

	/* round up the size of each file to the nearest block and accumulate */
	循环(j = 0; j < num_files; j++) {
		cachedir_mp->max_blocks_needed += (file_sizes[j] + cachedir_mp->fsp.f_bsize + 1) /
			cachedir_mp->fsp.f_bsize;
	}

	如果(check_mountpoint(handle, cachedir_mp)) {
		error = 1;
	}

finish:
	mount_point_list_free(mount_points);

	如果(error) {
		RET_ERR(handle, ALPM_ERR_DISK_SPACE, -1);
	}

	返回 0;
}

整数 _alpm_check_diskspace(alpm_handle_t *handle)
{
	alpm_list_t *mount_points, *i;
	alpm_mountpoint_t *root_mp;
	size_t replaces = 0, current = 0, numtargs;
	整数 error = 0;
	alpm_list_t *targ;
	alpm_trans_t *trans = handle->trans;

	numtargs = alpm_list_count(trans->add);
	mount_points = mount_point_list(handle);
	如果(mount_points == NULL) {
		_alpm_log(handle, ALPM_LOG_ERROR, _("could not determine filesystem mount points\n"));
		返回 -1;
	}
	root_mp = match_mount_point(mount_points, handle->root);
	如果(root_mp == NULL) {
		_alpm_log(handle, ALPM_LOG_ERROR, _("could not determine root mount point %s\n"),
				handle->root);
		error = 1;
		跳转 finish;
	}

	replaces = alpm_list_count(trans->remove);
	如果(replaces) {
		numtargs += replaces;
		循环(targ = trans->remove; targ; targ = targ->next, current++) {
			alpm_pkg_t *local_pkg;
			整数 percent = (current * 100) / numtargs;
			PROGRESS(handle, ALPM_PROGRESS_DISKSPACE_START, "", percent,
					numtargs, current);

			local_pkg = targ->data;
			calculate_removed_size(handle, mount_points, local_pkg);
		}
	}

	循环(targ = trans->add; targ; targ = targ->next, current++) {
		alpm_pkg_t *pkg, *local_pkg;
		整数 percent = (current * 100) / numtargs;
		PROGRESS(handle, ALPM_PROGRESS_DISKSPACE_START, "", percent,
				numtargs, current);

		pkg = targ->data;
		/* is this package already installed? */
		local_pkg = _alpm_db_get_pkgfromcache(handle->db_local, pkg->name);
		如果(local_pkg) {
			calculate_removed_size(handle, mount_points, local_pkg);
		}
		calculate_installed_size(handle, mount_points, pkg);

		循环(i = mount_points; i; i = i->next) {
			alpm_mountpoint_t *data = i->data;
			如果(data->blocks_needed > data->max_blocks_needed) {
				data->max_blocks_needed = data->blocks_needed;
			}
		}
	}

	PROGRESS(handle, ALPM_PROGRESS_DISKSPACE_START, "", 100,
			numtargs, current);

	循环(i = mount_points; i; i = i->next) {
		alpm_mountpoint_t *data = i->data;
		如果(data->used && data->read_only) {
			_alpm_log(handle, ALPM_LOG_ERROR, _("Partition %s is mounted read only\n"),
					data->mount_dir);
			error = 1;
		} 否则 如果(data->used & USED_INSTALL && check_mountpoint(handle, data)) {
			error = 1;
		}
	}

finish:
	mount_point_list_free(mount_points);

	如果(error) {
		RET_ERR(handle, ALPM_ERR_DISK_SPACE, -1);
	}

	返回 0;
}
