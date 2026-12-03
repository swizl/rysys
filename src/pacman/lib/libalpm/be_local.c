/*
 *  be_local.c : backend for the local database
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

#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <string.h>
#include <stdint.h> /* intmax_t */
#include <sys/stat.h>
#include <dirent.h>
#include <limits.h> /* PATH_MAX */

/* libarchive */
#include <archive.h>
#include <archive_entry.h>

/* libalpm */
#include "db.h"
#include "alpm_list.h"
#include "libarchive-compat.h"
#include "log.h"
#include "util.h"
#include "alpm.h"
#include "handle.h"
#include "package.h"
#include "deps.h"
#include "filelist.h"

/* local database format version */
size_t ALPM_LOCAL_DB_VERSION = 9;

静态 整数 local_db_read(alpm_pkg_t *info, 整数 inforeq);

#define LAZY_LOAD(info) \
	do { \
		if(!(pkg->infolevel & info)) { \
			local_db_read(pkg, info); \
		} \
	} while(0)


/* Cache-specific accessor functions. These implementations allow for lazy
 * loading by the files backend when a data member is actually needed
 * rather than loading all pieces of information when the package is first
 * initialized.
 */

静态 常量 字符 *_cache_get_base(alpm_pkg_t *pkg)
{
	LAZY_LOAD(INFRQ_DESC);
	返回 pkg->base;
}

静态 常量 字符 *_cache_get_desc(alpm_pkg_t *pkg)
{
	LAZY_LOAD(INFRQ_DESC);
	返回 pkg->desc;
}

静态 常量 字符 *_cache_get_url(alpm_pkg_t *pkg)
{
	LAZY_LOAD(INFRQ_DESC);
	返回 pkg->url;
}

静态 alpm_time_t _cache_get_builddate(alpm_pkg_t *pkg)
{
	LAZY_LOAD(INFRQ_DESC);
	返回 pkg->builddate;
}

静态 alpm_time_t _cache_get_installdate(alpm_pkg_t *pkg)
{
	LAZY_LOAD(INFRQ_DESC);
	返回 pkg->installdate;
}

静态 常量 字符 *_cache_get_packager(alpm_pkg_t *pkg)
{
	LAZY_LOAD(INFRQ_DESC);
	返回 pkg->packager;
}

静态 常量 字符 *_cache_get_arch(alpm_pkg_t *pkg)
{
	LAZY_LOAD(INFRQ_DESC);
	返回 pkg->arch;
}

静态 off_t _cache_get_isize(alpm_pkg_t *pkg)
{
	LAZY_LOAD(INFRQ_DESC);
	返回 pkg->isize;
}

静态 alpm_pkgreason_t _cache_get_reason(alpm_pkg_t *pkg)
{
	LAZY_LOAD(INFRQ_DESC);
	返回 pkg->reason;
}

静态 整数 _cache_get_validation(alpm_pkg_t *pkg)
{
	LAZY_LOAD(INFRQ_DESC);
	返回 pkg->validation;
}

静态 alpm_list_t *_cache_get_licenses(alpm_pkg_t *pkg)
{
	LAZY_LOAD(INFRQ_DESC);
	返回 pkg->licenses;
}

静态 alpm_list_t *_cache_get_groups(alpm_pkg_t *pkg)
{
	LAZY_LOAD(INFRQ_DESC);
	返回 pkg->groups;
}

静态 整数 _cache_has_scriptlet(alpm_pkg_t *pkg)
{
	LAZY_LOAD(INFRQ_SCRIPTLET);
	返回 pkg->scriptlet;
}

静态 alpm_list_t *_cache_get_depends(alpm_pkg_t *pkg)
{
	LAZY_LOAD(INFRQ_DESC);
	返回 pkg->depends;
}

静态 alpm_list_t *_cache_get_optdepends(alpm_pkg_t *pkg)
{
	LAZY_LOAD(INFRQ_DESC);
	返回 pkg->optdepends;
}

静态 alpm_list_t *_cache_get_makedepends(alpm_pkg_t *pkg)
{
	LAZY_LOAD(INFRQ_DESC);
	返回 pkg->makedepends;
}

静态 alpm_list_t *_cache_get_checkdepends(alpm_pkg_t *pkg)
{
	LAZY_LOAD(INFRQ_DESC);
	返回 pkg->checkdepends;
}

静态 alpm_list_t *_cache_get_conflicts(alpm_pkg_t *pkg)
{
	LAZY_LOAD(INFRQ_DESC);
	返回 pkg->conflicts;
}

静态 alpm_list_t *_cache_get_provides(alpm_pkg_t *pkg)
{
	LAZY_LOAD(INFRQ_DESC);
	返回 pkg->provides;
}

静态 alpm_list_t *_cache_get_replaces(alpm_pkg_t *pkg)
{
	LAZY_LOAD(INFRQ_DESC);
	返回 pkg->replaces;
}

静态 alpm_filelist_t *_cache_get_files(alpm_pkg_t *pkg)
{
	LAZY_LOAD(INFRQ_FILES);
	返回 &(pkg->files);
}

静态 alpm_list_t *_cache_get_backup(alpm_pkg_t *pkg)
{
	LAZY_LOAD(INFRQ_FILES);
	返回 pkg->backup;
}

静态 alpm_list_t *_cache_get_xdata(alpm_pkg_t *pkg)
{
	LAZY_LOAD(INFRQ_DESC);
	返回 pkg->xdata;
}

/**
 * Open a package changelog for reading. Similar to fopen in functionality,
 * except that the returned 'file stream' is from the database.
 * @param pkg the package (from db) to read the changelog
 * @return a 'file stream' to the package changelog
 */
静态 空 *_cache_changelog_open(alpm_pkg_t *pkg)
{
	alpm_db_t *db = alpm_pkg_get_db(pkg);
	字符 *clfile = _alpm_local_db_pkgpath(db, pkg, "changelog");
	FILE *f = fopen(clfile, "r");
	free(clfile);
	返回 f;
}

/**
 * Read data from an open changelog 'file stream'. Similar to fread in
 * functionality, this function takes a buffer and amount of data to read.
 * @param ptr a buffer to fill with raw changelog data
 * @param size the size of the buffer
 * @param pkg the package that the changelog is being read from
 * @param fp a 'file stream' to the package changelog
 * @return the number of characters read, or 0 if there is no more data
 */
静态 size_t _cache_changelog_read(空 *ptr, size_t size,
		常量 alpm_pkg_t UNUSED *pkg, 空 *fp)
{
	返回 fread(ptr, 1, size, (FILE *)fp);
}

/**
 * Close a package changelog for reading. Similar to fclose in functionality,
 * except that the 'file stream' is from the database.
 * @param pkg the package that the changelog was read from
 * @param fp a 'file stream' to the package changelog
 * @return whether closing the package changelog stream was successful
 */
静态 整数 _cache_changelog_close(常量 alpm_pkg_t UNUSED *pkg, 空 *fp)
{
	返回 fclose((FILE *)fp);
}

/**
 * Open a package mtree file for reading.
 * @param pkg the local package to read the changelog of
 * @return a archive structure for the package mtree file
 */
静态 结构体 archive *_cache_mtree_open(alpm_pkg_t *pkg)
{
	结构体 archive *mtree;

	alpm_db_t *db = alpm_pkg_get_db(pkg);
	字符 *mtfile = _alpm_local_db_pkgpath(db, pkg, "mtree");

	如果(access(mtfile, F_OK) != 0) {
		/* there is no mtree file for this package */
		跳转 error;
	}

	如果((mtree = archive_read_new()) == NULL) {
		GOTO_ERR(pkg->handle, ALPM_ERR_LIBARCHIVE, error);
	}

	_alpm_archive_read_support_filter_all(mtree);
	archive_read_support_format_mtree(mtree);

	如果(_alpm_archive_read_open_file(mtree, mtfile, ALPM_BUFFER_SIZE)) {
		_alpm_log(pkg->handle, ALPM_LOG_ERROR, _("error while reading file %s: %s\n"),
					mtfile, archive_error_string(mtree));
		_alpm_archive_read_free(mtree);
		GOTO_ERR(pkg->handle, ALPM_ERR_LIBARCHIVE, error);
	}

	free(mtfile);
	返回 mtree;

error:
	free(mtfile);
	返回 NULL;
}

/**
 * Read next entry from a package mtree file.
 * @param pkg the package that the mtree file is being read from
 * @param archive the archive structure reading from the mtree file
 * @param entry an archive_entry to store the entry header information
 * @return 0 on success, 1 if end of archive is reached, -1 otherwise.
 */
静态 整数 _cache_mtree_next(常量 alpm_pkg_t UNUSED *pkg,
		结构体 archive *mtree, 结构体 archive_entry **entry)
{
	整数 ret;
	ret = archive_read_next_header(mtree, entry);

	开关(ret) {
		情况 ARCHIVE_OK:
			返回 0;
			中断;
		情况 ARCHIVE_EOF:
			返回 1;
			中断;
		默认:
			中断;
	}

	返回 -1;
}

/**
 * Close a package mtree file for reading.
 * @param pkg the package that the mtree file was read from
 * @param mtree the archive structure use for reading from the mtree file
 * @return whether closing the package changelog stream was successful
 */
静态 整数 _cache_mtree_close(常量 alpm_pkg_t UNUSED *pkg,
		结构体 archive *mtree)
{
	返回 _alpm_archive_read_free(mtree);
}

静态 整数 _cache_force_load(alpm_pkg_t *pkg)
{
	返回 local_db_read(pkg, INFRQ_ALL);
}


/** The local database operations struct. Get package fields through
 * lazy accessor methods that handle any backend loading and caching
 * logic.
 */
静态 常量 结构体 pkg_operations local_pkg_ops = {
	.get_base = _cache_get_base,
	.get_desc = _cache_get_desc,
	.get_url = _cache_get_url,
	.get_builddate = _cache_get_builddate,
	.get_installdate = _cache_get_installdate,
	.get_packager = _cache_get_packager,
	.get_arch = _cache_get_arch,
	.get_isize = _cache_get_isize,
	.get_reason = _cache_get_reason,
	.get_validation = _cache_get_validation,
	.has_scriptlet = _cache_has_scriptlet,
	.get_licenses = _cache_get_licenses,
	.get_groups = _cache_get_groups,
	.get_depends = _cache_get_depends,
	.get_optdepends = _cache_get_optdepends,
	.get_makedepends = _cache_get_makedepends,
	.get_checkdepends = _cache_get_checkdepends,
	.get_conflicts = _cache_get_conflicts,
	.get_provides = _cache_get_provides,
	.get_replaces = _cache_get_replaces,
	.get_files = _cache_get_files,
	.get_backup = _cache_get_backup,
	.get_xdata = _cache_get_xdata,

	.changelog_open = _cache_changelog_open,
	.changelog_read = _cache_changelog_read,
	.changelog_close = _cache_changelog_close,

	.mtree_open = _cache_mtree_open,
	.mtree_next = _cache_mtree_next,
	.mtree_close = _cache_mtree_close,

	.force_load = _cache_force_load,
};

静态 整数 checkdbdir(alpm_db_t *db)
{
	结构体 stat buf;
	常量 字符 *path = _alpm_db_path(db);

	如果(stat(path, &buf) != 0) {
		_alpm_log(db->handle, ALPM_LOG_DEBUG, "database dir '%s' does not exist, creating it\n",
				path);
		如果(_alpm_makepath(path) != 0) {
			RET_ERR(db->handle, ALPM_ERR_SYSTEM, -1);
		}
	} 否则 如果(!S_ISDIR(buf.st_mode)) {
		_alpm_log(db->handle, ALPM_LOG_WARNING, _("removing invalid database: %s\n"), path);
		如果(unlink(path) != 0 || _alpm_makepath(path) != 0) {
			RET_ERR(db->handle, ALPM_ERR_SYSTEM, -1);
		}
	}
	返回 0;
}

静态 整数 is_dir(常量 字符 *path, 结构体 dirent *entry)
{
#ifdef HAVE_STRUCT_DIRENT_D_TYPE
	如果(entry->d_type != DT_UNKNOWN) {
		返回 (entry->d_type == DT_DIR);
	}
#endif
	{
		字符 buffer[PATH_MAX];
		结构体 stat sbuf;

		snprintf(buffer, PATH_MAX, "%s/%s", path, entry->d_name);

		如果(!stat(buffer, &sbuf)) {
			返回 S_ISDIR(sbuf.st_mode);
		}
	}

	返回 0;
}

静态 整数 local_db_add_version(alpm_db_t UNUSED *db, 常量 字符 *dbpath)
{
	字符 dbverpath[PATH_MAX];
	FILE *dbverfile;

	snprintf(dbverpath, PATH_MAX, "%sALPM_DB_VERSION", dbpath);

	dbverfile = fopen(dbverpath, "w");

	如果(dbverfile == NULL) {
		返回 1;
	}

	fprintf(dbverfile, "%zu\n", ALPM_LOCAL_DB_VERSION);
	fclose(dbverfile);

	返回 0;
}

静态 整数 local_db_create(alpm_db_t *db, 常量 字符 *dbpath)
{
	如果(mkdir(dbpath, 0755) != 0) {
		_alpm_log(db->handle, ALPM_LOG_ERROR, _("could not create directory %s: %s\n"),
				dbpath, strerror(errno));
		RET_ERR(db->handle, ALPM_ERR_DB_CREATE, -1);
	}
	如果(local_db_add_version(db, dbpath) != 0) {
		返回 1;
	}

	返回 0;
}

静态 整数 local_db_validate(alpm_db_t *db)
{
	结构体 dirent *ent = NULL;
	常量 字符 *dbpath;
	DIR *dbdir;
	字符 dbverpath[PATH_MAX];
	FILE *dbverfile;
	整数 t;
	size_t version;

	如果(db->status & DB_STATUS_VALID) {
		返回 0;
	}
	如果(db->status & DB_STATUS_INVALID) {
		返回 -1;
	}

	dbpath = _alpm_db_path(db);
	如果(dbpath == NULL) {
		RET_ERR(db->handle, ALPM_ERR_DB_OPEN, -1);
	}

	dbdir = opendir(dbpath);
	如果(dbdir == NULL) {
		如果(errno == ENOENT) {
			/* local database dir doesn't exist yet - create it */
			如果(local_db_create(db, dbpath) == 0) {
				db->status |= DB_STATUS_VALID;
				db->status &= ~DB_STATUS_INVALID;
				db->status |= DB_STATUS_EXISTS;
				db->status &= ~DB_STATUS_MISSING;
				返回 0;
			} 否则 {
				db->status &= ~DB_STATUS_EXISTS;
				db->status |= DB_STATUS_MISSING;
				/* pm_errno is set by local_db_create */
				返回 -1;
			}
		} 否则 {
			RET_ERR(db->handle, ALPM_ERR_DB_OPEN, -1);
		}
	}
	db->status |= DB_STATUS_EXISTS;
	db->status &= ~DB_STATUS_MISSING;

	snprintf(dbverpath, PATH_MAX, "%sALPM_DB_VERSION", dbpath);

	如果((dbverfile = fopen(dbverpath, "r")) == NULL) {
		/* create dbverfile if local database is empty - otherwise version error */
		当((ent = readdir(dbdir)) != NULL) {
			常量 字符 *name = ent->d_name;
			如果(strcmp(name, ".") == 0 || strcmp(name, "..") == 0) {
				继续;
			} 否则 {
				跳转 version_error;
			}
		}

		如果(local_db_add_version(db, dbpath) != 0) {
			跳转 version_error;
		}
		跳转 version_latest;
	}

	t = fscanf(dbverfile, "%zu", &version);
	fclose(dbverfile);

	如果(t != 1) {
		跳转 version_error;
	}

	如果(version != ALPM_LOCAL_DB_VERSION) {
		跳转 version_error;
	}

version_latest:
	closedir(dbdir);
	db->status |= DB_STATUS_VALID;
	db->status &= ~DB_STATUS_INVALID;
	返回 0;

version_error:
	closedir(dbdir);
	db->status &= ~DB_STATUS_VALID;
	db->status |= DB_STATUS_INVALID;
	db->handle->pm_errno = ALPM_ERR_DB_VERSION;
	返回 -1;
}

静态 整数 local_db_populate(alpm_db_t *db)
{
	size_t est_count;
	size_t count = 0;
	结构体 stat buf;
	结构体 dirent *ent = NULL;
	常量 字符 *dbpath;
	DIR *dbdir;

	如果(db->status & DB_STATUS_INVALID) {
		RET_ERR(db->handle, ALPM_ERR_DB_INVALID, -1);
	}
	如果(db->status & DB_STATUS_MISSING) {
		RET_ERR(db->handle, ALPM_ERR_DB_NOT_FOUND, -1);
	}

	dbpath = _alpm_db_path(db);
	如果(dbpath == NULL) {
		/* pm_errno set in _alpm_db_path() */
		返回 -1;
	}

	dbdir = opendir(dbpath);
	如果(dbdir == NULL) {
		RET_ERR(db->handle, ALPM_ERR_DB_OPEN, -1);
	}
	如果(fstat(dirfd(dbdir), &buf) != 0) {
		RET_ERR(db->handle, ALPM_ERR_DB_OPEN, -1);
	}
	db->status |= DB_STATUS_EXISTS;
	db->status &= ~DB_STATUS_MISSING;
	如果(buf.st_nlink >= 2) {
		est_count = buf.st_nlink;
	} 否则 {
		/* Some filesystems don't subscribe to the two-implicit links school of
		 * thought, e.g. BTRFS, HFS+. See
		 * http://kerneltrap.org/mailarchive/linux-btrfs/2010/1/23/6723483/thread
		 */
		est_count = 0;
		当(readdir(dbdir) != NULL) {
			est_count++;
		}
		rewinddir(dbdir);
	}
	如果(est_count >= 2) {
		/* subtract the '.' and '..' pointers to get # of children */
		est_count -= 2;
	}

	db->pkgcache = _alpm_pkghash_create(est_count);
	如果(db->pkgcache == NULL){
		closedir(dbdir);
		RET_ERR(db->handle, ALPM_ERR_MEMORY, -1);
	}

	当((ent = readdir(dbdir)) != NULL) {
		常量 字符 *name = ent->d_name;

		alpm_pkg_t *pkg;

		如果(strcmp(name, ".") == 0 || strcmp(name, "..") == 0) {
			继续;
		}
		如果(!is_dir(dbpath, ent)) {
			继续;
		}

		pkg = _alpm_pkg_new();
		如果(pkg == NULL) {
			closedir(dbdir);
			RET_ERR(db->handle, ALPM_ERR_MEMORY, -1);
		}
		/* split the db entry name */
		如果(_alpm_splitname(name, &(pkg->name), &(pkg->version),
					&(pkg->name_hash)) != 0) {
			_alpm_log(db->handle, ALPM_LOG_ERROR, _("invalid name for database entry '%s'\n"),
					name);
			_alpm_pkg_free(pkg);
			继续;
		}

		/* duplicated database entries are not allowed */
		如果(_alpm_pkghash_find(db->pkgcache, pkg->name)) {
			_alpm_log(db->handle, ALPM_LOG_ERROR, _("duplicated database entry '%s'\n"), pkg->name);
			_alpm_pkg_free(pkg);
			继续;
		}

		pkg->origin = ALPM_PKG_FROM_LOCALDB;
		pkg->origin_data.db = db;
		pkg->ops = &local_pkg_ops;
		pkg->handle = db->handle;

		/* explicitly read with only 'BASE' data, accessors will handle the rest */
		如果(local_db_read(pkg, INFRQ_BASE) == -1) {
			_alpm_log(db->handle, ALPM_LOG_ERROR, _("corrupted database entry '%s'\n"), name);
			_alpm_pkg_free(pkg);
			继续;
		}

		/* treat local metadata errors as warning-only,
		 * they are already installed and otherwise they can't be operated on */
		_alpm_pkg_check_meta(pkg);

		/* add to the collection */
		_alpm_log(db->handle, ALPM_LOG_FUNCTION, "adding '%s' to package cache for db '%s'\n",
				pkg->name, db->treename);
		如果(_alpm_pkghash_add(&db->pkgcache, pkg) == NULL) {
			_alpm_pkg_free(pkg);
			RET_ERR(db->handle, ALPM_ERR_MEMORY, -1);
		}
		count++;
	}

	closedir(dbdir);
	如果(count > 0) {
		db->pkgcache->list = alpm_list_msort(db->pkgcache->list, count, _alpm_pkg_cmp);
	}
	_alpm_log(db->handle, ALPM_LOG_DEBUG, "added %zu packages to package cache for db '%s'\n",
			count, db->treename);

	返回 0;
}

静态 alpm_pkgreason_t _read_pkgreason(alpm_handle_t *handle, 常量 字符 *pkgname, 常量 字符 *line) {
	如果(strcmp(line, "0") == 0) {
		返回 ALPM_PKG_REASON_EXPLICIT;
	} 否则 如果(strcmp(line, "1") == 0) {
		返回 ALPM_PKG_REASON_DEPEND;
	} 否则 {
		_alpm_log(handle, ALPM_LOG_ERROR, _("unknown install reason for package %s: %s\n"), pkgname, line);
		返回 ALPM_PKG_REASON_UNKNOWN;
	}
}

/* Note: the return value must be freed by the caller */
字符 *_alpm_local_db_pkgpath(alpm_db_t *db, alpm_pkg_t *info,
		常量 字符 *filename)
{
	size_t len;
	字符 *pkgpath;
	常量 字符 *dbpath;

	dbpath = _alpm_db_path(db);
	len = strlen(dbpath) + strlen(info->name) + strlen(info->version) + 3;
	len += filename ? strlen(filename) : 0;
	MALLOC(pkgpath, len, RET_ERR(db->handle, ALPM_ERR_MEMORY, NULL));
	sprintf(pkgpath, "%s%s-%s/%s", dbpath, info->name, info->version,
			filename ? filename : "");
	返回 pkgpath;
}

#define READ_NEXT() do { \
	if(safe_fgets(line, sizeof(line), fp) == NULL && !feof(fp)) goto error; \
	_alpm_strip_newline(line, 0); \
} while(0)

#define READ_AND_STORE(f) do { \
	READ_NEXT(); \
	STRDUP(f, line, goto error); \
} while(0)

#define READ_AND_STORE_ALL(f) do { \
	char *linedup; \
	if(safe_fgets(line, sizeof(line), fp) == NULL) {\
		if(!feof(fp)) goto error; else break; \
	} \
	if(_alpm_strip_newline(line, 0) == 0) break; \
	STRDUP(linedup, line, goto error); \
	f = alpm_list_add(f, linedup); \
} while(1) /* note the while(1) and not (0) */

#define READ_AND_SPLITDEP(f) do { \
	if(safe_fgets(line, sizeof(line), fp) == NULL) {\
		if(!feof(fp)) goto error; else break; \
	} \
	if(_alpm_strip_newline(line, 0) == 0) break; \
	f = alpm_list_add(f, alpm_dep_from_string(line)); \
} while(1) /* note the while(1) and not (0) */

静态 整数 local_db_read(alpm_pkg_t *info, 整数 inforeq)
{
	FILE *fp = NULL;
	字符 line[1024] = {0};
	alpm_db_t *db = info->origin_data.db;

	/* bitmask logic here:
	 * infolevel: 00001111
	 * inforeq:   00010100
	 * & result:  00000100
	 * == to inforeq? nope, we need to load more info. */
	如果((info->infolevel & inforeq) == inforeq) {
		/* already loaded all of this info, do nothing */
		返回 0;
	}

	如果(info->infolevel & INFRQ_ERROR) {
		/* We've encountered an error loading this package before. Don't attempt
		 * repeated reloads, just give up. */
		返回 -1;
	}

	_alpm_log(db->handle, ALPM_LOG_FUNCTION,
			"loading package data for %s : level=0x%x\n",
			info->name, inforeq);

	/* DESC */
	如果(inforeq & INFRQ_DESC && !(info->infolevel & INFRQ_DESC)) {
		字符 *path = _alpm_local_db_pkgpath(db, info, "desc");
		如果(!path || (fp = fopen(path, "r")) == NULL) {
			_alpm_log(db->handle, ALPM_LOG_ERROR, _("could not open file %s: %s\n"), path, strerror(errno));
			free(path);
			跳转 error;
		}
		free(path);
		当(!feof(fp)) {
			如果(safe_fgets(line, 大小(line), fp) == NULL && !feof(fp)) {
				跳转 error;
			}
			如果(_alpm_strip_newline(line, 0) == 0) {
				/* length of stripped line was zero */
				继续;
			}
			如果(strcmp(line, "%NAME%") == 0) {
				READ_NEXT();
				如果(strcmp(line, info->name) != 0) {
					_alpm_log(db->handle, ALPM_LOG_ERROR, _("%s database is inconsistent: name "
								"mismatch on package %s\n"), db->treename, info->name);
				}
			} 否则 如果(strcmp(line, "%VERSION%") == 0) {
				READ_NEXT();
				如果(strcmp(line, info->version) != 0) {
					_alpm_log(db->handle, ALPM_LOG_ERROR, _("%s database is inconsistent: version "
								"mismatch on package %s\n"), db->treename, info->name);
				}
			} 否则 如果(strcmp(line, "%BASE%") == 0) {
				READ_AND_STORE(info->base);
			} 否则 如果(strcmp(line, "%DESC%") == 0) {
				READ_AND_STORE(info->desc);
			} 否则 如果(strcmp(line, "%GROUPS%") == 0) {
				READ_AND_STORE_ALL(info->groups);
			} 否则 如果(strcmp(line, "%URL%") == 0) {
				READ_AND_STORE(info->url);
			} 否则 如果(strcmp(line, "%LICENSE%") == 0) {
				READ_AND_STORE_ALL(info->licenses);
			} 否则 如果(strcmp(line, "%ARCH%") == 0) {
				READ_AND_STORE(info->arch);
			} 否则 如果(strcmp(line, "%BUILDDATE%") == 0) {
				READ_NEXT();
				info->builddate = _alpm_parsedate(line);
			} 否则 如果(strcmp(line, "%INSTALLDATE%") == 0) {
				READ_NEXT();
				info->installdate = _alpm_parsedate(line);
			} 否则 如果(strcmp(line, "%PACKAGER%") == 0) {
				READ_AND_STORE(info->packager);
			} 否则 如果(strcmp(line, "%REASON%") == 0) {
				READ_NEXT();
				info->reason = _read_pkgreason(db->handle, info->name, line);
			} 否则 如果(strcmp(line, "%VALIDATION%") == 0) {
				alpm_list_t *i, *v = NULL;
				READ_AND_STORE_ALL(v);
				循环(i = v; i; i = alpm_list_next(i))
				{
					如果(strcmp(i->data, "none") == 0) {
						info->validation |= ALPM_PKG_VALIDATION_NONE;
					} 否则 如果(strcmp(i->data, "md5") == 0) {
						info->validation |= ALPM_PKG_VALIDATION_MD5SUM;
					} 否则 如果(strcmp(i->data, "sha256") == 0) {
						info->validation |= ALPM_PKG_VALIDATION_SHA256SUM;
					} 否则 如果(strcmp(i->data, "pgp") == 0) {
						info->validation |= ALPM_PKG_VALIDATION_SIGNATURE;
					} 否则 {
						_alpm_log(db->handle, ALPM_LOG_WARNING,
								_("unknown validation type for package %s: %s\n"),
								info->name, (常量 字符 *)i->data);
					}
				}
				FREELIST(v);
			} 否则 如果(strcmp(line, "%SIZE%") == 0) {
				READ_NEXT();
				info->isize = _alpm_strtoofft(line);
			} 否则 如果(strcmp(line, "%REPLACES%") == 0) {
				READ_AND_SPLITDEP(info->replaces);
			} 否则 如果(strcmp(line, "%DEPENDS%") == 0) {
				READ_AND_SPLITDEP(info->depends);
			} 否则 如果(strcmp(line, "%OPTDEPENDS%") == 0) {
				READ_AND_SPLITDEP(info->optdepends);
			} 否则 如果(strcmp(line, "%MAKEDEPENDS%") == 0) {
				READ_AND_SPLITDEP(info->makedepends);
			} 否则 如果(strcmp(line, "%CHECKDEPENDS%") == 0) {
				READ_AND_SPLITDEP(info->checkdepends);
			} 否则 如果(strcmp(line, "%CONFLICTS%") == 0) {
				READ_AND_SPLITDEP(info->conflicts);
			} 否则 如果(strcmp(line, "%PROVIDES%") == 0) {
				READ_AND_SPLITDEP(info->provides);
			} 否则 如果(strcmp(line, "%XDATA%") == 0) {
				alpm_list_t *i, *lines = NULL;
				READ_AND_STORE_ALL(lines);
				循环(i = lines; i; i = i->next) {
					alpm_pkg_xdata_t *pd = _alpm_pkg_parse_xdata(i->data);
					如果(pd == NULL || !alpm_list_append(&info->xdata, pd)) {
						_alpm_pkg_xdata_free(pd);
						FREELIST(lines);
						跳转 error;
					}
				}
				FREELIST(lines);
			} 否则 {
				_alpm_log(db->handle, ALPM_LOG_WARNING, _("%s: unknown key '%s' in sync database\n"), info->name, line);
				alpm_list_t *lines = NULL;
				READ_AND_STORE_ALL(lines);
				FREELIST(lines);
			}
		}
		fclose(fp);
		fp = NULL;
		info->infolevel |= INFRQ_DESC;
	}

	/* FILES */
	如果(inforeq & INFRQ_FILES && !(info->infolevel & INFRQ_FILES)) {
		字符 *path = _alpm_local_db_pkgpath(db, info, "files");
		如果(!path || (fp = fopen(path, "r")) == NULL) {
			_alpm_log(db->handle, ALPM_LOG_ERROR, _("could not open file %s: %s\n"), path, strerror(errno));
			free(path);
			跳转 error;
		}
		free(path);
		当(safe_fgets(line, 大小(line), fp)) {
			_alpm_strip_newline(line, 0);
			如果(strcmp(line, "%FILES%") == 0) {
				size_t files_count = 0, files_size = 0, len;
				alpm_file_t *files = NULL;

				当(safe_fgets(line, 大小(line), fp) &&
						(len = _alpm_strip_newline(line, 0))) {
					如果(!_alpm_greedy_grow((空 **)&files, &files_size,
								(files_count ? (files_count + 1) * 大小(alpm_file_t) : 8 * 大小(alpm_file_t)))) {
						跳转 nomem;
					}
					/* since we know the length of the file string already,
					 * we can do malloc + memcpy rather than strdup */
					len += 1;
					MALLOC(files[files_count].name, len, 跳转 nomem);
					memcpy(files[files_count].name, line, len);
					files_count++;
				}
				/* attempt to hand back any memory we don't need */
				如果(files_count > 0) {
					REALLOC(files, 大小(alpm_file_t) * files_count, (空)0);
				} 否则 {
					FREE(files);
				}
				info->files.count = files_count;
				info->files.files = files;
				_alpm_filelist_sort(&info->files);
				继续;
nomem:
				当(files_count > 0) {
					FREE(files[--files_count].name);
				}
				FREE(files);
				跳转 error;
			} 否则 如果(strcmp(line, "%BACKUP%") == 0) {
				当(safe_fgets(line, 大小(line), fp) && _alpm_strip_newline(line, 0)) {
					alpm_backup_t *backup;
					CALLOC(backup, 1, 大小(alpm_backup_t), 跳转 error);
					如果(_alpm_split_backup(line, &backup)) {
						FREE(backup);
						跳转 error;
					}
					info->backup = alpm_list_add(info->backup, backup);
				}
			}
		}
		fclose(fp);
		fp = NULL;
		info->infolevel |= INFRQ_FILES;
	}

	/* INSTALL */
	如果(inforeq & INFRQ_SCRIPTLET && !(info->infolevel & INFRQ_SCRIPTLET)) {
		字符 *path = _alpm_local_db_pkgpath(db, info, "install");
		如果(access(path, F_OK) == 0) {
			info->scriptlet = 1;
		}
		free(path);
		info->infolevel |= INFRQ_SCRIPTLET;
	}

	返回 0;

error:
	info->infolevel |= INFRQ_ERROR;
	如果(fp) {
		fclose(fp);
	}
	返回 -1;
}

整数 _alpm_local_db_prepare(alpm_db_t *db, alpm_pkg_t *info)
{
	mode_t oldmask;
	整数 retval = 0;
	字符 *pkgpath;

	如果(checkdbdir(db) != 0) {
		返回 -1;
	}

	oldmask = umask(0000);
	pkgpath = _alpm_local_db_pkgpath(db, info, NULL);

	如果((retval = mkdir(pkgpath, 0755)) != 0) {
		_alpm_log(db->handle, ALPM_LOG_ERROR, _("could not create directory %s: %s\n"),
				pkgpath, strerror(errno));
	}

	free(pkgpath);
	umask(oldmask);

	返回 retval;
}

静态 空 write_deps(FILE *fp, 常量 字符 *header, alpm_list_t *deplist)
{
	alpm_list_t *lp;
	如果(!deplist) {
		返回;
	}
	fputs(header, fp);
	fputc('\n', fp);
	循环(lp = deplist; lp; lp = lp->next) {
		字符 *depstring = alpm_dep_compute_string(lp->data);
		fputs(depstring, fp);
		fputc('\n', fp);
		free(depstring);
	}
	fputc('\n', fp);
}

整数 _alpm_local_db_write(alpm_db_t *db, alpm_pkg_t *info, 整数 inforeq)
{
	FILE *fp = NULL;
	mode_t oldmask;
	alpm_list_t *lp;
	整数 retval = 0;

	如果(db == NULL || info == NULL || !(db->status & DB_STATUS_LOCAL)) {
		返回 -1;
	}

	/* make sure we have a sane umask */
	oldmask = umask(0022);

	/* DESC */
	如果(inforeq & INFRQ_DESC) {
		字符 *path;
		_alpm_log(db->handle, ALPM_LOG_DEBUG,
				"writing %s-%s DESC information back to db\n",
				info->name, info->version);
		path = _alpm_local_db_pkgpath(db, info, "desc");
		如果(!path || (fp = fopen(path, "w")) == NULL) {
			_alpm_log(db->handle, ALPM_LOG_ERROR, _("could not open file %s: %s\n"),
					path, strerror(errno));
			retval = -1;
			free(path);
			跳转 cleanup;
		}
		free(path);
		fprintf(fp, "%%NAME%%\n%s\n\n"
						"%%VERSION%%\n%s\n\n", info->name, info->version);
		如果(info->base) {
			fprintf(fp, "%%BASE%%\n"
							"%s\n\n", info->base);
		}
		如果(info->desc) {
			fprintf(fp, "%%DESC%%\n"
							"%s\n\n", info->desc);
		}
		如果(info->url) {
			fprintf(fp, "%%URL%%\n"
							"%s\n\n", info->url);
		}
		如果(info->arch) {
			fprintf(fp, "%%ARCH%%\n"
							"%s\n\n", info->arch);
		}
		如果(info->builddate) {
			fprintf(fp, "%%BUILDDATE%%\n"
							"%jd\n\n", (intmax_t)info->builddate);
		}
		如果(info->installdate) {
			fprintf(fp, "%%INSTALLDATE%%\n"
							"%jd\n\n", (intmax_t)info->installdate);
		}
		如果(info->packager) {
			fprintf(fp, "%%PACKAGER%%\n"
							"%s\n\n", info->packager);
		}
		如果(info->isize) {
			/* only write installed size, csize is irrelevant once installed */
			fprintf(fp, "%%SIZE%%\n"
							"%jd\n\n", (intmax_t)info->isize);
		}
		如果(info->reason) {
			fprintf(fp, "%%REASON%%\n"
							"%u\n\n", info->reason);
		}
		如果(info->groups) {
			fputs("%GROUPS%\n", fp);
			循环(lp = info->groups; lp; lp = lp->next) {
				fputs(lp->data, fp);
				fputc('\n', fp);
			}
			fputc('\n', fp);
		}
		如果(info->licenses) {
			fputs("%LICENSE%\n", fp);
			循环(lp = info->licenses; lp; lp = lp->next) {
				fputs(lp->data, fp);
				fputc('\n', fp);
			}
			fputc('\n', fp);
		}
		如果(info->validation) {
			fputs("%VALIDATION%\n", fp);
			如果(info->validation & ALPM_PKG_VALIDATION_NONE) {
				fputs("none\n", fp);
			}
			如果(info->validation & ALPM_PKG_VALIDATION_MD5SUM) {
				fputs("md5\n", fp);
			}
			如果(info->validation & ALPM_PKG_VALIDATION_SHA256SUM) {
				fputs("sha256\n", fp);
			}
			如果(info->validation & ALPM_PKG_VALIDATION_SIGNATURE) {
				fputs("pgp\n", fp);
			}
			fputc('\n', fp);
		}

		write_deps(fp, "%REPLACES%", info->replaces);
		write_deps(fp, "%DEPENDS%", info->depends);
		write_deps(fp, "%OPTDEPENDS%", info->optdepends);
		write_deps(fp, "%CONFLICTS%", info->conflicts);
		write_deps(fp, "%PROVIDES%", info->provides);

		如果(info->xdata) {
			fputs("%XDATA%\n", fp);
			循环(lp = info->xdata; lp; lp = lp->next) {
				alpm_pkg_xdata_t *pd = lp->data;
				fprintf(fp, "%s=%s\n", pd->name, pd->value);
			}
			fputc('\n', fp);
		}

		fclose(fp);
		fp = NULL;
	}

	/* FILES */
	如果(inforeq & INFRQ_FILES) {
		字符 *path;
		_alpm_log(db->handle, ALPM_LOG_DEBUG,
				"writing %s-%s FILES information back to db\n",
				info->name, info->version);
		path = _alpm_local_db_pkgpath(db, info, "files");
		如果(!path || (fp = fopen(path, "w")) == NULL) {
			_alpm_log(db->handle, ALPM_LOG_ERROR, _("could not open file %s: %s\n"),
					path, strerror(errno));
			retval = -1;
			free(path);
			跳转 cleanup;
		}
		free(path);
		如果(info->files.count) {
			size_t i;
			fputs("%FILES%\n", fp);
			循环(i = 0; i < info->files.count; i++) {
				常量 alpm_file_t *file = info->files.files + i;
				fputs(file->name, fp);
				fputc('\n', fp);
			}
			fputc('\n', fp);
		}
		如果(info->backup) {
			fputs("%BACKUP%\n", fp);
			循环(lp = info->backup; lp; lp = lp->next) {
				常量 alpm_backup_t *backup = lp->data;
				fprintf(fp, "%s\t%s\n", backup->name, backup->hash);
			}
			fputc('\n', fp);
		}
		fclose(fp);
		fp = NULL;
	}

	/* INSTALL and MTREE */
	/* nothing needed here (automatically extracted) */

cleanup:
	umask(oldmask);
	返回 retval;
}

整数 _alpm_local_db_remove(alpm_db_t *db, alpm_pkg_t *info)
{
	整数 ret = 0;
	DIR *dirp;
	结构体 dirent *dp;
	字符 *pkgpath;
	size_t pkgpath_len;

	pkgpath = _alpm_local_db_pkgpath(db, info, NULL);
	如果(!pkgpath) {
		返回 -1;
	}
	pkgpath_len = strlen(pkgpath);

	dirp = opendir(pkgpath);
	如果(!dirp) {
		free(pkgpath);
		返回 -1;
	}
	/* go through the local DB entry, removing the files within, which we know
	 * are not nested directories of any kind. */
	循环(dp = readdir(dirp); dp != NULL; dp = readdir(dirp)) {
		如果(strcmp(dp->d_name, "..") != 0 && strcmp(dp->d_name, ".") != 0) {
			字符 name[PATH_MAX];
			如果(pkgpath_len + strlen(dp->d_name) + 2 > PATH_MAX) {
				/* file path is too long to remove, hmm. */
				ret = -1;
			} 否则 {
				sprintf(name, "%s/%s", pkgpath, dp->d_name);
				如果(unlink(name)) {
					ret = -1;
				}
			}
		}
	}
	closedir(dirp);

	/* after removing all enclosed files, we can remove the directory itself. */
	如果(rmdir(pkgpath)) {
		ret = -1;
	}
	free(pkgpath);
	返回 ret;
}

整数 SYMEXPORT alpm_pkg_set_reason(alpm_pkg_t *pkg, alpm_pkgreason_t reason)
{
	ASSERT(pkg != NULL, 返回 -1);
	ASSERT(pkg->origin == ALPM_PKG_FROM_LOCALDB,
			RET_ERR(pkg->handle, ALPM_ERR_WRONG_ARGS, -1));
	ASSERT(pkg->origin_data.db == pkg->handle->db_local,
			RET_ERR(pkg->handle, ALPM_ERR_WRONG_ARGS, -1));

	_alpm_log(pkg->handle, ALPM_LOG_DEBUG,
			"setting install reason %u for %s\n", reason, pkg->name);
	如果(alpm_pkg_get_reason(pkg) == reason) {
		/* we are done */
		返回 0;
	}
	/* set reason (in pkgcache) */
	pkg->reason = reason;
	/* write DESC */
	如果(_alpm_local_db_write(pkg->handle->db_local, pkg, INFRQ_DESC)) {
		RET_ERR(pkg->handle, ALPM_ERR_DB_WRITE, -1);
	}

	返回 0;
}

静态 常量 结构体 db_operations local_db_ops = {
	.validate         = local_db_validate,
	.populate         = local_db_populate,
	.unregister       = _alpm_db_unregister,
};

alpm_db_t *_alpm_db_register_local(alpm_handle_t *handle)
{
	alpm_db_t *db;

	_alpm_log(handle, ALPM_LOG_DEBUG, "registering local database\n");

	db = _alpm_db_new("local", 1);
	如果(db == NULL) {
		handle->pm_errno = ALPM_ERR_DB_CREATE;
		返回 NULL;
	}
	db->ops = &local_db_ops;
	db->handle = handle;
	db->usage = ALPM_DB_USAGE_ALL;

	如果(local_db_validate(db)) {
		/* pm_errno set in local_db_validate() */
		_alpm_db_free(db);
		返回 NULL;
	}

	handle->db_local = db;
	返回 db;
}
