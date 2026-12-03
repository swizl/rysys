/*
 *  sync.c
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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <unistd.h>
#include <errno.h>
#include <dirent.h>
#include <sys/stat.h>
#include <fnmatch.h>

#include <alpm.h>
#include <alpm_list.h>

/* pacman */
#include "pacman.h"
#include "util.h"
#include "package.h"
#include "callback.h"
#include "conf.h"

静态 整数 unlink_verbose(常量 字符 *pathname, 整数 ignore_missing)
{
	整数 ret = unlink(pathname);
	如果(ret) {
		如果(ignore_missing && errno == ENOENT) {
			ret = 0;
		} 否则 {
			pm_printf(ALPM_LOG_ERROR, _("could not remove %s: %s\n"),
					pathname, strerror(errno));
		}
	}
	返回 ret;
}

静态 整数 sync_cleandb(常量 字符 *dbpath)
{
	DIR *dir;
	结构体 dirent *ent;
	alpm_list_t *syncdbs;
	整数 ret = 0;

	dir = opendir(dbpath);
	如果(dir == NULL) {
		pm_printf(ALPM_LOG_ERROR, _("could not access database directory\n"));
		返回 1;
	}

	syncdbs = alpm_get_syncdbs(config->handle);

	rewinddir(dir);
	/* step through the directory one file at a time */
	当((ent = readdir(dir)) != NULL) {
		字符 path[PATH_MAX];
		结构体 stat buf;
		整数 found = 0;
		常量 字符 *dname = ent->d_name;
		字符 *dbname;
		size_t len;
		alpm_list_t *i;

		如果(strcmp(dname, ".") == 0 || strcmp(dname, "..") == 0) {
			继续;
		}

		/* build the full path */
		len = snprintf(path, PATH_MAX, "%s%s", dbpath, dname);
		如果(len > PATH_MAX) {
			pm_printf(ALPM_LOG_ERROR, _("could not remove %s%s: path exceeds PATH_MAX\n"),
					dbpath, dname);
		}

		/* remove all non-skipped directories and non-database files */
		如果(stat(path, &buf) == -1) {
			pm_printf(ALPM_LOG_ERROR, _("could not remove %s: %s\n"),
					path, strerror(errno));
		}
		如果(S_ISDIR(buf.st_mode)) {
			如果(rmrf(path)) {
				pm_printf(ALPM_LOG_ERROR, _("could not remove %s: %s\n"),
						path, strerror(errno));
			}
			继续;
		}

		len = strlen(dname);
		如果(len > 3 && strcmp(dname + len - 3, ".db") == 0) {
			dbname = strndup(dname, len - 3);
		} 否则 如果(len > 7 && strcmp(dname + len - 7, ".db.sig") == 0) {
			dbname = strndup(dname, len - 7);
		} 否则 如果(len > 6 && strcmp(dname + len - 6, ".files") == 0) {
			dbname = strndup(dname, len - 6);
		} 否则 如果(len > 10 && strcmp(dname + len - 10, ".files.sig") == 0) {
			dbname = strndup(dname, len - 10);
		} 否则 {
			ret += unlink_verbose(path, 0);
			继续;
		}

		循环(i = syncdbs; i && !found; i = alpm_list_next(i)) {
			alpm_db_t *db = i->data;
			found = !strcmp(dbname, alpm_db_get_name(db));
		}

		/* We have a file that doesn't match any syncdb. */
		如果(!found) {
			ret += unlink_verbose(path, 0);
		}

		free(dbname);
	}
	closedir(dir);
	返回 ret;
}

静态 整数 sync_cleandb_all(空)
{
	常量 字符 *dbpath;
	字符 *syncdbpath;
	整数 ret = 0;

	dbpath = alpm_option_get_dbpath(config->handle);
	printf(_("Database directory: %s\n"), dbpath);
	如果(!yesno(_("Do you want to remove unused repositories?"))) {
		返回 0;
	}
	printf(_("removing unused sync repositories...\n"));

	如果(asprintf(&syncdbpath, "%s%s", dbpath, "sync/") < 0) {
		ret += 1;
		返回 ret;
	}
	ret += sync_cleandb(syncdbpath);
	free(syncdbpath);

	返回 ret;
}

静态 整数 sync_cleancache(整数 level)
{
	alpm_list_t *i;
	alpm_list_t *sync_dbs = alpm_get_syncdbs(config->handle);
	alpm_db_t *db_local = alpm_get_localdb(config->handle);
	alpm_list_t *cachedirs = alpm_option_get_cachedirs(config->handle);
	整数 ret = 0;

	如果(!config->cleanmethod) {
		/* default to KeepInstalled if user did not specify */
		config->cleanmethod = PM_CLEAN_KEEPINST;
	}

	如果(level == 1) {
		printf(_("Packages to keep:\n"));
		如果(config->cleanmethod & PM_CLEAN_KEEPINST) {
			printf(_("  All locally installed packages\n"));
		}
		如果(config->cleanmethod & PM_CLEAN_KEEPCUR) {
			printf(_("  All current sync database packages\n"));
		}
	}
	printf("\n");

	循环(i = cachedirs; i; i = alpm_list_next(i)) {
		常量 字符 *cachedir = i->data;
		DIR *dir;
		结构体 dirent *ent;

		printf(_("Cache directory: %s\n"), (常量 字符 *)i->data);

		如果(level == 1) {
			如果(!yesno(_("Do you want to remove all other packages from cache?"))) {
				printf("\n");
				继续;
			}
			printf(_("removing old packages from cache...\n"));
		} 否则 {
			如果(!noyes(_("Do you want to remove ALL files from cache?"))) {
				printf("\n");
				继续;
			}
			printf(_("removing all files from cache...\n"));
		}

		dir = opendir(cachedir);
		如果(dir == NULL) {
			pm_printf(ALPM_LOG_ERROR,
					_("could not access cache directory %s\n"), cachedir);
			ret++;
			继续;
		}

		rewinddir(dir);
		/* step through the directory one file at a time */
		当((ent = readdir(dir)) != NULL) {
			字符 path[PATH_MAX];
			整数 delete = 1;
			alpm_pkg_t *localpkg = NULL, *pkg = NULL;
			常量 字符 *local_name, *local_version;
			size_t len;

			如果(strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) {
				继续;
			}

			如果(level <= 1) {
				静态 常量 字符 *常量 glob_skips[] = {
					/* skip signature files - they are removed with their package file */
					"*.sig",
					/* skip package databases within the cache directory */
					"*.db*", "*.files*",
					/* skip source packages within the cache directory */
					"*.src.tar.*"
				};
				size_t j;

				循环(j = 0; j < ARRAYSIZE(glob_skips); j++) {
					如果(fnmatch(glob_skips[j], ent->d_name, 0) == 0) {
						delete = 0;
						中断;
					}
				}
				如果(delete == 0) {
					继续;
				}
			}

			/* build the full filepath */
			len=snprintf(path, PATH_MAX, "%s%s", cachedir, ent->d_name);
			如果(len > PATH_MAX) {
				pm_printf(ALPM_LOG_ERROR, _("skipping %s%s: path exceeds PATH_MAX\n"),
						cachedir, ent->d_name);
				继续;
			}

			/* short circuit for removing all files from cache */
			如果(level > 1) {
				ret += unlink_verbose(path, 0);
				继续;
			}

			/* attempt to load the file as a package. if we cannot load the file,
			 * simply skip it and move on. we don't need a full load of the package,
			 * just the metadata. */
			如果(alpm_pkg_load(config->handle, path, 0, 0, &localpkg) != 0) {
				pm_printf(ALPM_LOG_DEBUG, "skipping %s, could not load as package\n",
						path);
				继续;
			}
			local_name = alpm_pkg_get_name(localpkg);
			local_version = alpm_pkg_get_version(localpkg);

			如果(config->cleanmethod & PM_CLEAN_KEEPINST) {
				/* check if this package is in the local DB */
				pkg = alpm_db_get_pkg(db_local, local_name);
				如果(pkg != NULL && alpm_pkg_vercmp(local_version,
							alpm_pkg_get_version(pkg)) == 0) {
					/* package was found in local DB and version matches, keep it */
					pm_printf(ALPM_LOG_DEBUG, "package %s-%s found in local db\n",
							local_name, local_version);
					delete = 0;
				}
			}
			如果(config->cleanmethod & PM_CLEAN_KEEPCUR) {
				alpm_list_t *j;
				/* check if this package is in a sync DB */
				循环(j = sync_dbs; j && delete; j = alpm_list_next(j)) {
					alpm_db_t *db = j->data;
					pkg = alpm_db_get_pkg(db, local_name);
					如果(pkg != NULL && alpm_pkg_vercmp(local_version,
								alpm_pkg_get_version(pkg)) == 0) {
						/* package was found in a sync DB and version matches, keep it */
						pm_printf(ALPM_LOG_DEBUG, "package %s-%s found in sync db\n",
								local_name, local_version);
						delete = 0;
					}
				}
			}
			/* free the local file package */
			alpm_pkg_free(localpkg);

			如果(delete) {
				size_t pathlen = strlen(path);
				ret += unlink_verbose(path, 0);
				/* unlink a signature file if present too */
				如果(PATH_MAX - 5 >= pathlen) {
					strcpy(path + pathlen, ".sig");
					ret += unlink_verbose(path, 1);
				}
			}
		}
		closedir(dir);
		printf("\n");
	}

	返回 ret;
}

/* search the sync dbs for a matching package */
静态 整数 sync_search(alpm_list_t *syncs, alpm_list_t *targets)
{
	alpm_list_t *i;
	整数 found = 0;

	循环(i = syncs; i; i = alpm_list_next(i)) {
		alpm_db_t *db = i->data;
		整数 ret = dump_pkg_search(db, targets, 1);

		如果(ret == -1) {
			alpm_errno_t err = alpm_errno(config->handle);
			pm_printf(ALPM_LOG_ERROR, "search failed: %s\n", alpm_strerror(err));
			返回 1;
		}

		found += !ret;
	}

	返回 (found == 0);
}

静态 整数 sync_group(整数 level, alpm_list_t *syncs, alpm_list_t *targets)
{
	alpm_list_t *i, *j, *k, *s = NULL;
	整数 ret = 0;

	如果(targets) {
		size_t found;
		循环(i = targets; i; i = alpm_list_next(i)) {
			found = 0;
			常量 字符 *grpname = i->data;
			循环(j = syncs; j; j = alpm_list_next(j)) {
				alpm_db_t *db = j->data;
				alpm_group_t *grp = alpm_db_get_group(db, grpname);

				如果(grp) {
					found++;
					/* get names of packages in group */
					循环(k = grp->packages; k; k = alpm_list_next(k)) {
						如果(!config->quiet) {
							printf("%s %s\n", grpname,
									alpm_pkg_get_name(k->data));
						} 否则 {
							printf("%s\n", alpm_pkg_get_name(k->data));
						}
					}
				}
			}
			如果(!found) {
				ret = 1;
			}
		}
	} 否则 {
		ret = 1;
		循环(i = syncs; i; i = alpm_list_next(i)) {
			alpm_db_t *db = i->data;

			循环(j = alpm_db_get_groupcache(db); j; j = alpm_list_next(j)) {
				alpm_group_t *grp = j->data;
				ret = 0;

				如果(level > 1) {
					循环(k = grp->packages; k; k = alpm_list_next(k)) {
						printf("%s %s\n", grp->name,
								alpm_pkg_get_name(k->data));
					}
				} 否则 {
					/* print grp names only, no package names */
					如果(!alpm_list_find_str (s, grp->name)) {
						s = alpm_list_add (s, grp->name);
						printf("%s\n", grp->name);
					}
				}
			}
		}
		alpm_list_free(s);
	}

	返回 ret;
}

静态 整数 sync_info(alpm_list_t *syncs, alpm_list_t *targets)
{
	alpm_list_t *i, *j, *k;
	整数 ret = 0;

	如果(targets) {
		循环(i = targets; i; i = alpm_list_next(i)) {
			常量 字符 *target = i->data;
			字符 *name = strdup(target);
			字符 *repo, *pkgstr;
			整数 foundpkg = 0, founddb = 0;

			pkgstr = strchr(name, '/');
			如果(pkgstr) {
				repo = name;
				*pkgstr = '\0';
				++pkgstr;
			} 否则 {
				repo = NULL;
				pkgstr = name;
			}

			循环(j = syncs; j; j = alpm_list_next(j)) {
				alpm_db_t *db = j->data;
				如果(repo && strcmp(repo, alpm_db_get_name(db)) != 0) {
					继续;
				}
				founddb = 1;

				循环(k = alpm_db_get_pkgcache(db); k; k = alpm_list_next(k)) {
					alpm_pkg_t *pkg = k->data;

					如果(strcmp(alpm_pkg_get_name(pkg), pkgstr) == 0) {
						dump_pkg_full(pkg, config->op_s_info > 1);
						foundpkg = 1;
						中断;
					}
				}
			}

			如果(!founddb) {
				pm_printf(ALPM_LOG_ERROR,
						_("repository '%s' does not exist\n"), repo);
				ret++;
			}
			如果(!foundpkg) {
				pm_printf(ALPM_LOG_ERROR,
						_("package '%s' was not found\n"), target);
				ret++;
			}
			free(name);
		}
	} 否则 {
		循环(i = syncs; i; i = alpm_list_next(i)) {
			alpm_db_t *db = i->data;

			循环(j = alpm_db_get_pkgcache(db); j; j = alpm_list_next(j)) {
				alpm_pkg_t *pkg = j->data;
				dump_pkg_full(pkg, config->op_s_info > 1);
			}
		}
	}

	返回 ret;
}

静态 整数 sync_list(alpm_list_t *syncs, alpm_list_t *targets)
{
	alpm_list_t *i, *j, *ls = NULL;
	alpm_db_t *db_local = alpm_get_localdb(config->handle);
	整数 ret = 0;

	如果(targets) {
		循环(i = targets; i; i = alpm_list_next(i)) {
			常量 字符 *repo = i->data;
			alpm_db_t *db = NULL;

			循环(j = syncs; j; j = alpm_list_next(j)) {
				alpm_db_t *d = j->data;

				如果(strcmp(repo, alpm_db_get_name(d)) == 0) {
					db = d;
					中断;
				}
			}

			如果(db == NULL) {
				pm_printf(ALPM_LOG_ERROR,
					_("repository \"%s\" was not found.\n"), repo);
				ret = 1;
			}

			ls = alpm_list_add(ls, db);
		}
	} 否则 {
		ls = syncs;
	}

	循环(i = ls; i; i = alpm_list_next(i)) {
		alpm_db_t *db = i->data;

		循环(j = alpm_db_get_pkgcache(db); j; j = alpm_list_next(j)) {
			alpm_pkg_t *pkg = j->data;

			如果(!config->quiet) {
				常量 colstr_t *colstr = &config->colstr;
				printf("%s%s %s%s %s%s%s", colstr->repo, alpm_db_get_name(db),
						colstr->title, alpm_pkg_get_name(pkg),
						colstr->version, alpm_pkg_get_version(pkg), colstr->nocolor);
				print_installed(db_local, pkg);
				printf("\n");
			} 否则 {
				printf("%s\n", alpm_pkg_get_name(pkg));
			}
		}
	}

	如果(targets) {
		alpm_list_free(ls);
	}

	返回 ret;
}

静态 alpm_db_t *get_db(常量 字符 *dbname)
{
	alpm_list_t *i;
	循环(i = alpm_get_syncdbs(config->handle); i; i = i->next) {
		alpm_db_t *db = i->data;
		如果(strcmp(alpm_db_get_name(db), dbname) == 0) {
			返回 db;
		}
	}
	返回 NULL;
}

静态 整数 process_pkg(alpm_pkg_t *pkg)
{
	整数 ret = alpm_add_pkg(config->handle, pkg);

	如果(ret == -1) {
		alpm_errno_t err = alpm_errno(config->handle);
		pm_printf(ALPM_LOG_ERROR, "'%s': %s\n", alpm_pkg_get_name(pkg), alpm_strerror(err));
		返回 1;
	}
	config->explicit_adds = alpm_list_add(config->explicit_adds, pkg);
	返回 0;
}

静态 整数 group_exists(alpm_list_t *dbs, 常量 字符 *name)
{
	alpm_list_t *i;
	循环(i = dbs; i; i = i->next) {
		alpm_db_t *db = i->data;

		如果(alpm_db_get_group(db, name)) {
			返回 1;
		}
	}

	返回 0;
}

静态 整数 process_group(alpm_list_t *dbs, 常量 字符 *group, 整数 error)
{
	整数 ret = 0;
	alpm_list_t *i;
	alpm_list_t *pkgs = alpm_find_group_pkgs(dbs, group);
	整数 count = alpm_list_count(pkgs);

	如果(!count) {
		如果(group_exists(dbs, group)) {
			返回 0;
		}

		pm_printf(ALPM_LOG_ERROR, _("target not found: %s\n"), group);
		返回 1;
	}

	如果(error) {
		/* we already know another target errored. there is no reason to prompt the
		 * user here; we already validated the group name so just move on since we
		 * won't actually be installing anything anyway. */
		跳转 cleanup;
	}

	如果(config->print == 0) {
		字符 *array = malloc(count);
		整数 n = 0;
		常量 colstr_t *colstr = &config->colstr;
		colon_printf(_n("There is %d member in group %s%s%s:\n",
				"There are %d members in group %s%s%s:\n", count),
				count, colstr->groups, group, colstr->title);
		select_display(pkgs);
		如果(!array) {
			ret = 1;
			跳转 cleanup;
		}
		如果(multiselect_question(array, count)) {
			ret = 1;
			free(array);
			跳转 cleanup;
		}
		循环(i = pkgs, n = 0; i; i = alpm_list_next(i)) {
			alpm_pkg_t *pkg = i->data;

			如果(array[n++] == 0) {
				继续;
			}

			如果(process_pkg(pkg) == 1) {
				ret = 1;
				free(array);
				跳转 cleanup;
			}
		}
		free(array);
	} 否则 {
		循环(i = pkgs; i; i = alpm_list_next(i)) {
			alpm_pkg_t *pkg = i->data;

			如果(process_pkg(pkg) == 1) {
				ret = 1;
				跳转 cleanup;
			}
		}
	}

cleanup:
	alpm_list_free(pkgs);
	返回 ret;
}

静态 整数 process_targname(alpm_list_t *dblist, 常量 字符 *targname,
		整数 error)
{
	alpm_pkg_t *pkg = alpm_find_dbs_satisfier(config->handle, dblist, targname);

	/* skip ignored packages when user says no */
	如果(alpm_errno(config->handle) == ALPM_ERR_PKG_IGNORED) {
			pm_printf(ALPM_LOG_WARNING, _("skipping target: %s\n"), targname);
			返回 0;
	}

	如果(pkg) {
		返回 process_pkg(pkg);
	}
	/* fallback on group */
	返回 process_group(dblist, targname, error);
}

静态 整数 process_target(常量 字符 *target, 整数 error)
{
	/* process targets */
	字符 *targstring = strdup(target);
	字符 *targname = strchr(targstring, '/');
	整数 ret = 0;
	alpm_list_t *dblist;

	如果(targname && targname != targstring) {
		alpm_db_t *db;
		常量 字符 *dbname;
		整数 usage;

		*targname = '\0';
		targname++;
		dbname = targstring;
		db = get_db(dbname);
		如果(!db) {
			pm_printf(ALPM_LOG_ERROR, _("database not found: %s\n"),
					dbname);
			ret = 1;
			跳转 cleanup;
		}

		/* explicitly mark this repo as valid for installs since
		 * a repo name was given with the target */
		alpm_db_get_usage(db, &usage);
		alpm_db_set_usage(db, usage|ALPM_DB_USAGE_INSTALL);

		dblist = alpm_list_add(NULL, db);
		ret = process_targname(dblist, targname, error);
		alpm_list_free(dblist);

		/* restore old usage so we don't possibly disturb later
		 * targets */
		alpm_db_set_usage(db, usage);
	} 否则 {
		targname = targstring;
		dblist = alpm_get_syncdbs(config->handle);
		ret = process_targname(dblist, targname, error);
	}

cleanup:
	free(targstring);
	如果(ret && access(target, R_OK) == 0) {
		pm_printf(ALPM_LOG_WARNING,
				_("'%s' is a file, did you mean %s instead of %s?\n"),
				target, "-U/--upgrade", "-S/--sync");
	}
	返回 ret;
}

静态 整数 sync_trans(alpm_list_t *targets)
{
	整数 retval = 0;
	alpm_list_t *i;

	/* Step 1: create a new transaction... */
	如果(trans_init(config->flags, 1) == -1) {
		返回 1;
	}

	/* process targets */
	循环(i = targets; i; i = alpm_list_next(i)) {
		常量 字符 *targ = i->data;
		如果(process_target(targ, retval) == 1) {
			retval = 1;
		}
	}

	如果(retval) {
		trans_release();
		返回 retval;
	}

	如果(config->op_s_upgrade) {
		如果(!config->print) {
			colon_printf(_("Starting full system upgrade...\n"));
			alpm_logaction(config->handle, PACMAN_CALLER_PREFIX,
					"starting full system upgrade\n");
		}
		如果(alpm_sync_sysupgrade(config->handle, config->op_s_upgrade >= 2) == -1) {
			pm_printf(ALPM_LOG_ERROR, "%s\n", alpm_strerror(alpm_errno(config->handle)));
			trans_release();
			返回 1;
		}
	}

	返回 sync_prepare_execute();
}

静态 空 print_broken_dep(alpm_depmissing_t *miss)
{
	字符 *depstring = alpm_dep_compute_string(miss->depend);
	alpm_list_t *trans_add = alpm_trans_get_add(config->handle);
	alpm_pkg_t *pkg;
	如果(miss->causingpkg == NULL) {
		/* package being installed/upgraded has unresolved dependency */
		colon_printf(_("unable to satisfy dependency '%s' required by %s\n"),
				depstring, miss->target);
	} 否则 如果((pkg = alpm_pkg_find(trans_add, miss->causingpkg))) {
		/* upgrading a package breaks a local dependency */
		colon_printf(_("installing %s (%s) breaks dependency '%s' required by %s\n"),
				miss->causingpkg, alpm_pkg_get_version(pkg), depstring, miss->target);
	} 否则 {
		/* removing a package breaks a local dependency */
		colon_printf(_("removing %s breaks dependency '%s' required by %s\n"),
				miss->causingpkg, depstring, miss->target);
	}
	free(depstring);
}

整数 sync_prepare_execute(空)
{
	alpm_list_t *i, *packages, *data = NULL;
	整数 retval = 0;

	/* Step 2: "compute" the transaction based on targets and flags */
	如果(alpm_trans_prepare(config->handle, &data) == -1) {
		alpm_errno_t err = alpm_errno(config->handle);
		pm_printf(ALPM_LOG_ERROR, _("failed to prepare transaction (%s)\n"),
		        alpm_strerror(err));
		开关(err) {
			情况 ALPM_ERR_PKG_INVALID_ARCH:
				循环(i = data; i; i = alpm_list_next(i)) {
					字符 *pkg = i->data;
					colon_printf(_("package %s does not have a valid architecture\n"), pkg);
					free(pkg);
				}
				中断;
			情况 ALPM_ERR_UNSATISFIED_DEPS:
				循环(i = data; i; i = alpm_list_next(i)) {
					print_broken_dep(i->data);
					alpm_depmissing_free(i->data);
				}
				中断;
			情况 ALPM_ERR_CONFLICTING_DEPS:
				循环(i = data; i; i = alpm_list_next(i)) {
					alpm_conflict_t *conflict = i->data;
					/* only print reason if it contains new information */
					如果(conflict->reason->mod == ALPM_DEP_MOD_ANY) {
						colon_printf(_("%s-%s and %s-%s are in conflict\n"),
								alpm_pkg_get_name(conflict->package1),
								alpm_pkg_get_version(conflict->package1),
								alpm_pkg_get_name(conflict->package2),
								alpm_pkg_get_version(conflict->package2));
					} 否则 {
						字符 *reason = alpm_dep_compute_string(conflict->reason);
						colon_printf(_("%s-%s and %s-%s are in conflict (%s)\n"),
								alpm_pkg_get_name(conflict->package1),
								alpm_pkg_get_version(conflict->package1),
								alpm_pkg_get_name(conflict->package2),
								alpm_pkg_get_version(conflict->package2),
								reason);
						free(reason);
					}
					alpm_conflict_free(conflict);
				}
				中断;
			默认:
				中断;
		}
		retval = 1;
		跳转 cleanup;
	}

	packages = alpm_trans_get_add(config->handle);
	如果(packages == NULL) {
		/* nothing to do: just exit without complaining */
		如果(!config->print) {
			printf(_(" there is nothing to do\n"));
		}
		跳转 cleanup;
	}

	/* Step 3: actually perform the operation */
	如果(config->print) {
		print_packages(packages);
		跳转 cleanup;
	}

	display_targets();
	printf("\n");

	整数 confirm;
	如果(config->op_s_downloadonly) {
		confirm = yesno(_("Proceed with download?"));
	} 否则 {
		confirm = yesno(_("Proceed with installation?"));
	}
	如果(!confirm) {
		retval = 1;
		跳转 cleanup;
	}

	multibar_move_completed_up(true);
	如果(alpm_trans_commit(config->handle, &data) == -1) {
		alpm_errno_t err = alpm_errno(config->handle);
		pm_printf(ALPM_LOG_ERROR, _("failed to commit transaction (%s)\n"),
		        alpm_strerror(err));
		开关(err) {
			情况 ALPM_ERR_FILE_CONFLICTS:
				循环(i = data; i; i = alpm_list_next(i)) {
					alpm_fileconflict_t *conflict = i->data;
					开关(conflict->type) {
						情况 ALPM_FILECONFLICT_TARGET:
							fprintf(stderr, _("%s exists in both '%s' and '%s'\n"),
									conflict->file, conflict->target, conflict->ctarget);
							中断;
						情况 ALPM_FILECONFLICT_FILESYSTEM:
							如果(conflict->ctarget[0]) {
								fprintf(stderr, _("%s: %s exists in filesystem (owned by %s)\n"),
										conflict->target, conflict->file, conflict->ctarget);
							} 否则 {
								fprintf(stderr, _("%s: %s exists in filesystem\n"),
										conflict->target, conflict->file);
							}
							中断;
					}
					alpm_fileconflict_free(conflict);
				}
				中断;
			情况 ALPM_ERR_PKG_INVALID:
			情况 ALPM_ERR_PKG_INVALID_CHECKSUM:
			情况 ALPM_ERR_PKG_INVALID_SIG:
				循环(i = data; i; i = alpm_list_next(i)) {
					字符 *filename = i->data;
					fprintf(stderr, _("%s is invalid or corrupted\n"), filename);
					free(filename);
				}
				中断;
			默认:
				中断;
		}
		/* TODO: stderr? */
		printf(_("Errors occurred, no packages were upgraded.\n"));
		retval = 1;
		跳转 cleanup;
	}

	/* Step 4: release transaction resources */
cleanup:
	alpm_list_free(data);
	如果(trans_release() == -1) {
		retval = 1;
	}

	返回 retval;
}

整数 pacman_sync(alpm_list_t *targets)
{
	alpm_list_t *sync_dbs = NULL;

	/* clean the cache */
	如果(config->op_s_clean) {
		整数 ret = 0;

		如果(trans_init(0, 0) == -1) {
			返回 1;
		}

		ret += sync_cleancache(config->op_s_clean);
		ret += sync_cleandb_all();

		如果(trans_release() == -1) {
			ret++;
		}

		返回 ret;
	}

	如果(check_syncdbs(1, 0)) {
		返回 1;
	}

	sync_dbs = alpm_get_syncdbs(config->handle);

	如果(config->op_s_sync) {
		/* grab a fresh package list */
		colon_printf(_("Synchronizing package databases...\n"));
		alpm_logaction(config->handle, PACMAN_CALLER_PREFIX,
				"synchronizing package lists\n");
		如果(!sync_syncdbs(config->op_s_sync, sync_dbs)) {
			返回 1;
		}
	}

	如果(check_syncdbs(1, 1)) {
		返回 1;
	}

	/* search for a package */
	如果(config->op_s_search) {
		返回 sync_search(sync_dbs, targets);
	}

	/* look for groups */
	如果(config->group) {
		返回 sync_group(config->group, sync_dbs, targets);
	}

	/* get package info */
	如果(config->op_s_info) {
		返回 sync_info(sync_dbs, targets);
	}

	/* get a listing of files in sync DBs */
	如果(config->op_q_list) {
		返回 sync_list(sync_dbs, targets);
	}

	如果(targets == NULL) {
		如果(config->op_s_upgrade) {
			/* proceed */
		} 否则 如果(config->op_s_sync) {
			返回 0;
		} 否则 {
			/* don't proceed here unless we have an operation that doesn't require a
			 * target list */
			pm_printf(ALPM_LOG_ERROR, _("no targets specified (use -h for help)\n"));
			返回 1;
		}
	}

	返回 sync_trans(targets);
}
