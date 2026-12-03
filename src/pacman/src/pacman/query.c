/*
 *  query.c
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

#include <stdlib.h>
#include <stdio.h>
#include <stdint.h>
#include <limits.h>
#include <sys/stat.h>
#include <unistd.h>
#include <errno.h>

#include <alpm.h>
#include <alpm_list.h>

/* pacman */
#include "pacman.h"
#include "package.h"
#include "check.h"
#include "conf.h"
#include "util.h"

#define LOCAL_PREFIX "local/"

/* check if filename exists in PATH */
静态 整数 search_path(字符 **filename, 结构体 stat *bufptr)
{
	字符 *envpath, *envpathsplit, *path, *fullname;
	size_t flen;

	如果((envpath = getenv("PATH")) == NULL) {
		返回 -1;
	}
	如果((envpath = envpathsplit = strdup(envpath)) == NULL) {
		返回 -1;
	}

	flen = strlen(*filename);

	当((path = strsep(&envpathsplit, ":")) != NULL) {
		size_t plen = strlen(path);

		/* strip the trailing slash if one exists */
		当(path[plen - 1] == '/') {
			path[--plen] = '\0';
		}

		fullname = malloc(plen + flen + 2);
		如果(!fullname) {
			free(envpath);
			返回 -1;
		}
		sprintf(fullname, "%s/%s", path, *filename);

		如果(lstat(fullname, bufptr) == 0) {
			free(*filename);
			*filename = fullname;
			free(envpath);
			返回 0;
		}
		free(fullname);
	}
	free(envpath);
	返回 -1;
}

静态 空 print_query_fileowner(常量 字符 *filename, alpm_pkg_t *info)
{
	如果(!config->quiet) {
		常量 colstr_t *colstr = &config->colstr;
		printf(_("%s is owned by %s%s %s%s%s\n"), filename, colstr->title,
				alpm_pkg_get_name(info), colstr->version, alpm_pkg_get_version(info),
				colstr->nocolor);
	} 否则 {
		printf("%s\n", alpm_pkg_get_name(info));
	}
}

/** Resolve the canonicalized absolute path of a symlink.
 * @param path path to resolve
 * @param resolved_path destination for the resolved path, will be malloc'd if
 * NULL
 * @return the resolved path
 */
静态 字符 *lrealpath(常量 字符 *path, 字符 *resolved_path)
{
	常量 字符 *bname = mbasename(path);
	字符 *rpath = NULL, *dname = NULL;
	整数 success = 0;

	如果(strcmp(bname, ".") == 0 || strcmp(bname, "..") == 0) {
		/* the entire path needs to be resolved */
		返回 realpath(path, resolved_path);
	}

	如果(!(dname = mdirname(path))) {
		跳转 cleanup;
	}
	如果(!(rpath = realpath(dname, NULL))) {
		跳转 cleanup;
	}
	如果(!resolved_path) {
		如果(!(resolved_path = malloc(strlen(rpath) + strlen(bname) + 2))) {
			跳转 cleanup;
		}
	}

	strcpy(resolved_path, rpath);
	如果(resolved_path[strlen(resolved_path) - 1] != '/') {
		strcat(resolved_path, "/");
	}
	strcat(resolved_path, bname);
	success = 1;

cleanup:
	free(dname);
	free(rpath);

	返回 (success ? resolved_path : NULL);
}

静态 整数 query_fileowner(alpm_list_t *targets)
{
	整数 ret = 0;
	常量 字符 *root = alpm_option_get_root(config->handle);
	size_t rootlen = strlen(root);
	alpm_list_t *t;
	alpm_db_t *db_local;
	alpm_list_t *packages;

	/* This code is here for safety only */
	如果(targets == NULL) {
		pm_printf(ALPM_LOG_ERROR, _("no file was specified for --owns\n"));
		返回 1;
	}

	db_local = alpm_get_localdb(config->handle);
	packages = alpm_db_get_pkgcache(db_local);

	循环(t = targets; t; t = alpm_list_next(t)) {
		字符 *filename = NULL;
		字符 rpath[PATH_MAX], *rel_path;
		结构体 stat buf;
		alpm_list_t *i;
		size_t len;
		无符号 整数 found = 0;
		整数 is_dir = 0, is_missing = 0;

		如果((filename = strdup(t->data)) == NULL) {
			跳转 targcleanup;
		}

		如果(strcmp(filename, "") == 0) {
			pm_printf(ALPM_LOG_ERROR, _("empty string passed to file owner query\n"));
			跳转 targcleanup;
		}

		/* trailing '/' causes lstat to dereference directory symlinks */
		len = strlen(filename) - 1;
		当(len > 0 && filename[len] == '/') {
			filename[len--] = '\0';
			/* If a non-dir file exists, S_ISDIR will correct this later. */
			is_dir = 1;
		}

		如果(lstat(filename, &buf) == -1) {
			is_missing = 1;
			/* if it is not a path but a program name, then check in PATH */
			如果 ((strchr(filename, '/') == NULL) && (search_path(&filename, &buf) == 0)) {
				is_missing = 0;
			}
		}

		如果(!lrealpath(filename, rpath)) {
			/* Can't canonicalize path, try to proceed anyway */
			strcpy(rpath, filename);
		}

		如果(strncmp(rpath, root, rootlen) != 0) {
			/* file is outside root, we know nothing can own it */
			pm_printf(ALPM_LOG_ERROR, _("No package owns %s\n"), filename);
			跳转 targcleanup;
		}

		rel_path = rpath + rootlen;

		如果((is_missing && is_dir) || (!is_missing && (is_dir = S_ISDIR(buf.st_mode)))) {
			size_t rlen = strlen(rpath);
			如果(rlen + 2 >= PATH_MAX) {
					pm_printf(ALPM_LOG_ERROR, _("path too long: %s/\n"), rpath);
					跳转 targcleanup;
			}
			strcat(rpath + rlen, "/");
		}

		循环(i = packages; i && (!found || is_dir); i = alpm_list_next(i)) {
			如果(alpm_filelist_contains(alpm_pkg_get_files(i->data), rel_path)) {
				print_query_fileowner(rpath, i->data);
				found = 1;
			}
		}
		如果(!found) {
			pm_printf(ALPM_LOG_ERROR, _("No package owns %s\n"), filename);
		}

targcleanup:
		如果(!found) {
			ret++;
		}
		free(filename);
	}

	返回 ret;
}

/* search the local database for a matching package */
静态 整数 query_search(alpm_list_t *targets)
{
	alpm_db_t *db_local = alpm_get_localdb(config->handle);
	整数 ret = dump_pkg_search(db_local, targets, 0);
	如果(ret == -1) {
		alpm_errno_t err = alpm_errno(config->handle);
		pm_printf(ALPM_LOG_ERROR, "search failed: %s\n", alpm_strerror(err));
		返回 1;
	}

	返回 ret;

}

静态 无符号 短整型 pkg_get_locality(alpm_pkg_t *pkg)
{
	常量 字符 *pkgname = alpm_pkg_get_name(pkg);
	alpm_list_t *j;
	alpm_list_t *sync_dbs = alpm_get_syncdbs(config->handle);

	循环(j = sync_dbs; j; j = alpm_list_next(j)) {
		如果(alpm_db_get_pkg(j->data, pkgname)) {
			返回 PKG_LOCALITY_NATIVE;
		}
	}
	返回 PKG_LOCALITY_FOREIGN;
}

静态 整数 is_unrequired(alpm_pkg_t *pkg, 无符号 短整型 level)
{
	alpm_list_t *requiredby = alpm_pkg_compute_requiredby(pkg);
	如果(requiredby == NULL) {
		如果(level == 1) {
			requiredby = alpm_pkg_compute_optionalfor(pkg);
		}
		如果(requiredby == NULL) {
			返回 1;
		}
	}
	FREELIST(requiredby);
	返回 0;
}

静态 整数 filter(alpm_pkg_t *pkg)
{
	/* check if this package was explicitly installed */
	如果(config->op_q_explicit &&
			alpm_pkg_get_reason(pkg) != ALPM_PKG_REASON_EXPLICIT) {
		返回 0;
	}
	/* check if this package was installed as a dependency */
	如果(config->op_q_deps &&
			alpm_pkg_get_reason(pkg) != ALPM_PKG_REASON_DEPEND) {
		返回 0;
	}
	/* check if this pkg is or isn't in a sync DB */
	如果(config->op_q_locality && config->op_q_locality != pkg_get_locality(pkg)) {
		返回 0;
	}
	/* check if this pkg is unrequired */
	如果(config->op_q_unrequired && !is_unrequired(pkg, config->op_q_unrequired)) {
		返回 0;
	}
	/* check if this pkg is outdated */
	如果(config->op_q_upgrade && (alpm_sync_get_new_version(pkg,
					alpm_get_syncdbs(config->handle)) == NULL)) {
		返回 0;
	}
	返回 1;
}

静态 整数 display(alpm_pkg_t *pkg)
{
	整数 ret = 0;

	如果(config->op_q_info) {
		dump_pkg_full(pkg, config->op_q_info > 1);
	}
	如果(config->op_q_list) {
		dump_pkg_files(pkg, config->quiet);
	}
	如果(config->op_q_changelog) {
		dump_pkg_changelog(pkg);
	}
	如果(config->op_q_check) {
		如果(config->op_q_check == 1) {
			ret = check_pkg_fast(pkg);
		} 否则 {
			ret = check_pkg_full(pkg);
		}
	}
	如果(!config->op_q_info && !config->op_q_list
			&& !config->op_q_changelog && !config->op_q_check) {
		如果(!config->quiet) {
			常量 colstr_t *colstr = &config->colstr;
			printf("%s%s %s%s%s", colstr->title, alpm_pkg_get_name(pkg),
					colstr->version, alpm_pkg_get_version(pkg), colstr->nocolor);

			如果(config->op_q_upgrade) {
				整数 usage;
				alpm_pkg_t *newpkg = alpm_sync_get_new_version(pkg, alpm_get_syncdbs(config->handle));
				alpm_db_t *db = alpm_pkg_get_db(newpkg);
				alpm_db_get_usage(db, &usage);
				
				printf(" -> %s%s%s", colstr->version, alpm_pkg_get_version(newpkg), colstr->nocolor);

				如果(alpm_pkg_should_ignore(config->handle, pkg) || !(usage & ALPM_DB_USAGE_UPGRADE)) {
					printf(" %s", _("[ignored]"));
				}
			}

			printf("\n");
		} 否则 {
			printf("%s\n", alpm_pkg_get_name(pkg));
		}
	}
	返回 ret;
}

静态 整数 query_group(alpm_list_t *targets)
{
	alpm_list_t *i, *j;
	常量 字符 *grpname = NULL;
	整数 ret = 0;
	alpm_db_t *db_local = alpm_get_localdb(config->handle);

	如果(targets == NULL) {
		循环(j = alpm_db_get_groupcache(db_local); j; j = alpm_list_next(j)) {
			alpm_group_t *grp = j->data;
			常量 alpm_list_t *p;

			循环(p = grp->packages; p; p = alpm_list_next(p)) {
				alpm_pkg_t *pkg = p->data;
				如果(!filter(pkg)) {
					继续;
				}
				printf("%s %s\n", grp->name, alpm_pkg_get_name(pkg));
			}
		}
	} 否则 {
		循环(i = targets; i; i = alpm_list_next(i)) {
			alpm_group_t *grp;
			grpname = i->data;
			grp = alpm_db_get_group(db_local, grpname);
			如果(grp) {
				常量 alpm_list_t *p;
				循环(p = grp->packages; p; p = alpm_list_next(p)) {
					如果(!filter(p->data)) {
						继续;
					}
					如果(!config->quiet) {
						printf("%s %s\n", grpname,
								alpm_pkg_get_name(p->data));
					} 否则 {
						printf("%s\n", alpm_pkg_get_name(p->data));
					}
				}
			} 否则 {
				pm_printf(ALPM_LOG_ERROR, _("group '%s' was not found\n"), grpname);
				ret++;
			}
		}
	}
	返回 ret;
}

整数 pacman_query(alpm_list_t *targets)
{
	整数 ret = 0;
	整数 match = 0;
	alpm_list_t *i;
	alpm_pkg_t *pkg = NULL;
	alpm_db_t *db_local;

	/* First: operations that do not require targets */

	/* search for a package */
	如果(config->op_q_search) {
		ret = query_search(targets);
		返回 ret;
	}

	/* looking for groups */
	如果(config->group) {
		ret = query_group(targets);
		返回 ret;
	}

	如果(config->op_q_locality || config->op_q_upgrade) {
		如果(check_syncdbs(1, 1)) {
			返回 1;
		}
	}

	db_local = alpm_get_localdb(config->handle);

	/* operations on all packages in the local DB
	 * valid: no-op (plain -Q), list, info, check
	 * invalid: isfile, owns */
	如果(targets == NULL) {
		如果(config->op_q_isfile || config->op_q_owns) {
			pm_printf(ALPM_LOG_ERROR, _("no targets specified (use -h for help)\n"));
			返回 1;
		}

		循环(i = alpm_db_get_pkgcache(db_local); i; i = alpm_list_next(i)) {
			pkg = i->data;
			如果(filter(pkg)) {
				整数 value = display(pkg);
				如果(value != 0) {
					ret = 1;
				}
				match = 1;
			}
		}
		如果(!match) {
			ret = 1;
		}
		返回 ret;
	}

	/* Second: operations that require target(s) */

	/* determine the owner of a file */
	如果(config->op_q_owns) {
		ret = query_fileowner(targets);
		返回 ret;
	}

	/* operations on named packages in the local DB
	 * valid: no-op (plain -Q), list, info, check */
	循环(i = targets; i; i = alpm_list_next(i)) {
		常量 字符 *strname = i->data;

		如果(config->op_q_isfile) {
			alpm_pkg_load(config->handle, strname, 1, 0, &pkg);

			如果(pkg == NULL) {
				pm_printf(ALPM_LOG_ERROR,
						_("could not load package '%s': %s\n"), strname,
						alpm_strerror(alpm_errno(config->handle)));
			}
		} 否则 {
			/* strip leading part of "local/pkgname" */
			如果(strncmp(strname, LOCAL_PREFIX, strlen(LOCAL_PREFIX)) == 0) {
				strname += strlen(LOCAL_PREFIX);
			}

			pkg = alpm_db_get_pkg(db_local, strname);
			如果(pkg == NULL) {
				pkg = alpm_find_satisfier(alpm_db_get_pkgcache(db_local), strname);
			}

			如果(pkg == NULL) {
				pm_printf(ALPM_LOG_ERROR,
						_("package '%s' was not found\n"), strname);
				如果(!config->op_q_isfile && access(strname, R_OK) == 0) {
					pm_printf(ALPM_LOG_WARNING,
							_("'%s' is a file, you might want to use %s.\n"),
							strname, "-p/--file");
				}
			}
		}

		如果(pkg == NULL) {
			ret = 1;
			继续;
		}

		如果(filter(pkg)) {
			整数 value = display(pkg);
			如果(value != 0) {
				ret = 1;
			}
			match = 1;
		}

		如果(config->op_q_isfile) {
			alpm_pkg_free(pkg);
			pkg = NULL;
		}
	}

	如果(!match) {
		ret = 1;
	}

	返回 ret;
}
