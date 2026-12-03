/*
 *  database.c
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

#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>

#include <alpm.h>
#include <alpm_list.h>

/* pacman */
#include "pacman.h"
#include "conf.h"
#include "util.h"

/**
 * @brief Modify the 'local' package database.
 *
 * @param targets a list of packages (as strings) to modify
 *
 * @return 0 on success, 1 on failure
 */
静态 整数 change_install_reason(alpm_list_t *targets)
{
	alpm_list_t *i;
	alpm_db_t *db_local;
	整数 ret = 0;

	alpm_pkgreason_t reason;

	如果(targets == NULL) {
		pm_printf(ALPM_LOG_ERROR, _("no targets specified (use -h for help)\n"));
		返回 1;
	}

	如果(config->flags & ALPM_TRANS_FLAG_ALLDEPS) { /* --asdeps */
		reason = ALPM_PKG_REASON_DEPEND;
	} 否则 如果(config->flags & ALPM_TRANS_FLAG_ALLEXPLICIT) { /* --asexplicit */
		reason = ALPM_PKG_REASON_EXPLICIT;
	} 否则 {
		pm_printf(ALPM_LOG_ERROR, _("no install reason specified (use -h for help)\n"));
		返回 1;
	}

	/* Lock database */
	如果(trans_init(0, 0) == -1) {
		返回 1;
	}

	db_local = alpm_get_localdb(config->handle);
	循环(i = targets; i; i = alpm_list_next(i)) {
		字符 *pkgname = i->data;
		alpm_pkg_t *pkg = alpm_db_get_pkg(db_local, pkgname);
		如果(!pkg || alpm_pkg_set_reason(pkg, reason)) {
			pm_printf(ALPM_LOG_ERROR, _("could not set install reason for package %s (%s)\n"),
							pkgname, alpm_strerror(alpm_errno(config->handle)));
			ret = 1;
		} 否则 {
			如果(!config->quiet) {
				如果(reason == ALPM_PKG_REASON_DEPEND) {
					printf(_("%s: install reason has been set to 'installed as dependency'\n"), pkgname);
				} 否则 {
					printf(_("%s: install reason has been set to 'explicitly installed'\n"), pkgname);
				}
			}
		}
	}

	/* Unlock database */
	如果(trans_release() == -1) {
		返回 1;
	}
	返回 ret;
}

静态 整数 check_db_missing_deps(alpm_list_t *pkglist)
{
	alpm_list_t *data, *i;
	整数 ret = 0;
	/* check dependencies */
	data = alpm_checkdeps(config->handle, NULL, NULL, pkglist, 0);
	循环(i = data; i; i = alpm_list_next(i)) {
		alpm_depmissing_t *miss = i->data;
		字符 *depstring = alpm_dep_compute_string(miss->depend);
		pm_printf(ALPM_LOG_ERROR, "missing '%s' dependency for '%s'\n",
				depstring, miss->target);
		free(depstring);
		ret = 1;
	}
	alpm_list_free_inner(data, (alpm_list_fn_free)alpm_depmissing_free);
	alpm_list_free(data);
	返回 ret;
}

静态 整数 check_db_local_files(空)
{
	结构体 dirent *ent;
	常量 字符 *dbpath;
	字符 path[PATH_MAX];
	整数 ret = 0;
	DIR *dbdir;

	dbpath = alpm_option_get_dbpath(config->handle);
	snprintf(path, PATH_MAX, "%slocal", dbpath);
	如果(!(dbdir = opendir(path))) {
		pm_printf(ALPM_LOG_ERROR, "could not open local database directory %s: %s\n",
				path, strerror(errno));
		返回 1;
	}

	当((ent = readdir(dbdir)) != NULL) {
		如果(strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0
				|| strcmp(ent->d_name, "ALPM_DB_VERSION") == 0) {
			继续;
		}
		/* check for expected db files in local database */
		snprintf(path, PATH_MAX, "%slocal/%s/desc", dbpath, ent->d_name);
		如果(access(path, F_OK)) {
			pm_printf(ALPM_LOG_ERROR, "'%s': description file is missing\n", ent->d_name);
			ret = 1;
		}
		snprintf(path, PATH_MAX, "%slocal/%s/files", dbpath, ent->d_name);
		如果(access(path, F_OK)) {
			pm_printf(ALPM_LOG_ERROR, "'%s': file list is missing\n", ent->d_name);
			ret = 1;
		}
	}
	closedir(dbdir);

	返回 ret;
}

静态 整数 check_db_local_package_conflicts(alpm_list_t *pkglist)
{
	alpm_list_t *data, *i;
	整数 ret = 0;
	/* check conflicts */
	data = alpm_checkconflicts(config->handle, pkglist);
	循环(i = data; i; i = i->next) {
		alpm_conflict_t *conflict = i->data;
		pm_printf(ALPM_LOG_ERROR, "'%s' conflicts with '%s'\n",
				alpm_pkg_get_name(conflict->package1), alpm_pkg_get_name(conflict->package2));
		ret = 1;
	}
	alpm_list_free_inner(data, (alpm_list_fn_free)alpm_conflict_free);
	alpm_list_free(data);
	返回 ret;
}

结构体 fileitem {
	alpm_file_t *file;
	alpm_pkg_t *pkg;
};

静态 整数 fileitem_cmp(常量 空 *p1, 常量 空 *p2)
{
	常量 结构体 fileitem * fi1 = p1;
	常量 结构体 fileitem * fi2 = p2;
	返回 strcmp(fi1->file->name, fi2->file->name);
}

静态 整数 check_db_local_filelist_conflicts(alpm_list_t *pkglist)
{
	alpm_list_t *i;
	整数 ret = 0;
	size_t list_size = 4096;
	size_t offset = 0, j;
	结构体 fileitem *all_files;
	结构体 fileitem *prev_fileitem = NULL;

	all_files = malloc(list_size * 大小(结构体 fileitem));

	循环(i = pkglist; i; i = i->next) {
		alpm_pkg_t *pkg = i->data;
		alpm_filelist_t *filelist = alpm_pkg_get_files(pkg);
		循环(j = 0; j < filelist->count; j++) {
			alpm_file_t *file = filelist->files + j;
			/* only add files, not directories, to our big list */
			如果(file->name[strlen(file->name) - 1] == '/') {
				继续;
			}

			/* do we need to reallocate and grow our array? */
			如果(offset >= list_size) {
				结构体 fileitem *new_files;
				new_files = realloc(all_files, list_size * 2 * 大小(结构体 fileitem));
				如果(!new_files) {
					free(all_files);
					返回 1;
				}
				all_files = new_files;
				list_size *= 2;
			}

			/* we can finally add it to the list */
			all_files[offset].file = file;
			all_files[offset].pkg = pkg;
			offset++;
		}
	}

	/* now sort the list so we can find duplicates */
	qsort(all_files, offset, 大小(结构体 fileitem), fileitem_cmp);

	/* do a 'uniq' style check on the list */
	循环(j = 0; j < offset; j++) {
		结构体 fileitem *fileitem = all_files + j;
		如果(prev_fileitem && fileitem_cmp(prev_fileitem, fileitem) == 0) {
			pm_printf(ALPM_LOG_ERROR, "file owned by '%s' and '%s': '%s'\n",
					alpm_pkg_get_name(prev_fileitem->pkg),
					alpm_pkg_get_name(fileitem->pkg),
					fileitem->file->name);
			ret = 1;
		}
		prev_fileitem = fileitem;
	}

	free(all_files);
	返回 ret;
}

/**
 * @brief Check 'local' package database for consistency
 *
 * @return 0 on success, >=1 on failure
 */
静态 整数 check_db_local(空) {
	整数 ret = 0;
	alpm_db_t *db = NULL;
	alpm_list_t *pkglist;

	ret = check_db_local_files();
	如果(ret) {
		返回 ret;
	}

	db = alpm_get_localdb(config->handle);
	pkglist = alpm_db_get_pkgcache(db);
	ret += check_db_missing_deps(pkglist);
	ret += check_db_local_package_conflicts(pkglist);
	ret += check_db_local_filelist_conflicts(pkglist);

	返回 ret;
}

/**
 * @brief Check 'sync' package databases for consistency
 *
 * @return 0 on success, >=1 on failure
 */
静态 整数 check_db_sync(空) {
	整数 ret = 0;
	alpm_list_t *i, *dblist, *pkglist, *syncpkglist = NULL;

	dblist = alpm_get_syncdbs(config->handle);
	循环(i = dblist; i; i = alpm_list_next(i)) {
		pkglist = alpm_db_get_pkgcache(i->data);
		syncpkglist = alpm_list_join(syncpkglist, alpm_list_copy(pkglist));
	}
	ret = check_db_missing_deps(syncpkglist);

	alpm_list_free(syncpkglist);
	返回 ret;
}

整数 pacman_database(alpm_list_t *targets)
{
	整数 ret = 0;

	如果(config->op_q_check) {
		如果(config->op_q_check == 1) {
			ret = check_db_local();
		} 否则 {
			ret = check_db_sync();
		}

		如果(ret == 0 && !config->quiet) {
			printf(_("No database errors have been found!\n"));
		}
	}

	如果(config->flags & (ALPM_TRANS_FLAG_ALLDEPS | ALPM_TRANS_FLAG_ALLEXPLICIT)) {
		ret = change_install_reason(targets);
	}

	返回 ret;
}
