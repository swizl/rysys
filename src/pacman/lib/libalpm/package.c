/*
 *  package.c
 *
 *  Copyright (c) 2006-2024 Pacman Development Team <pacman-dev@lists.archlinux.org>
 *  Copyright (c) 2002-2006 by Judd Vinet <jvinet@zeroflux.org>
 *  Copyright (c) 2005 by Aurelien Foret <orelien@chez.com>
 *  Copyright (c) 2005, 2006 by Christian Hamar <krics@linuxforum.hu>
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

#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

/* libalpm */
#include "package.h"
#include "alpm_list.h"
#include "log.h"
#include "util.h"
#include "db.h"
#include "handle.h"
#include "deps.h"

整数 SYMEXPORT alpm_pkg_free(alpm_pkg_t *pkg)
{
	ASSERT(pkg != NULL, 返回 -1);

	/* Only free packages loaded in user space */
	如果(pkg->origin == ALPM_PKG_FROM_FILE) {
		_alpm_pkg_free(pkg);
	}

	返回 0;
}

整数 SYMEXPORT alpm_pkg_checkmd5sum(alpm_pkg_t *pkg)
{
	字符 *fpath;
	整数 retval;

	ASSERT(pkg != NULL, 返回 -1);
	pkg->handle->pm_errno = ALPM_ERR_OK;
	/* We only inspect packages from sync repositories */
	ASSERT(pkg->origin == ALPM_PKG_FROM_SYNCDB,
			RET_ERR(pkg->handle, ALPM_ERR_WRONG_ARGS, -1));

	fpath = _alpm_filecache_find(pkg->handle, pkg->filename);

	retval = _alpm_test_checksum(fpath, pkg->md5sum, ALPM_PKG_VALIDATION_MD5SUM);

	FREE(fpath);

	如果(retval == 1) {
		pkg->handle->pm_errno = ALPM_ERR_PKG_INVALID;
		retval = -1;
	}

	返回 retval;
}

/* Default package accessor functions. These will get overridden by any
 * backend logic that needs lazy access, such as the local database through
 * a lazy-load cache. However, the defaults will work just fine for fully-
 * populated package structures. */
静态 常量 字符 *_pkg_get_base(alpm_pkg_t *pkg)        { 返回 pkg->base; }
静态 常量 字符 *_pkg_get_desc(alpm_pkg_t *pkg)        { 返回 pkg->desc; }
静态 常量 字符 *_pkg_get_url(alpm_pkg_t *pkg)         { 返回 pkg->url; }
静态 alpm_time_t _pkg_get_builddate(alpm_pkg_t *pkg)   { 返回 pkg->builddate; }
静态 alpm_time_t _pkg_get_installdate(alpm_pkg_t *pkg) { 返回 pkg->installdate; }
静态 常量 字符 *_pkg_get_packager(alpm_pkg_t *pkg)    { 返回 pkg->packager; }
静态 常量 字符 *_pkg_get_arch(alpm_pkg_t *pkg)        { 返回 pkg->arch; }
静态 off_t _pkg_get_isize(alpm_pkg_t *pkg)             { 返回 pkg->isize; }
静态 alpm_pkgreason_t _pkg_get_reason(alpm_pkg_t *pkg) { 返回 pkg->reason; }
静态 整数 _pkg_get_validation(alpm_pkg_t *pkg) { 返回 pkg->validation; }
静态 整数 _pkg_has_scriptlet(alpm_pkg_t *pkg)           { 返回 pkg->scriptlet; }

静态 alpm_list_t *_pkg_get_licenses(alpm_pkg_t *pkg)   { 返回 pkg->licenses; }
静态 alpm_list_t *_pkg_get_groups(alpm_pkg_t *pkg)     { 返回 pkg->groups; }
静态 alpm_list_t *_pkg_get_depends(alpm_pkg_t *pkg)    { 返回 pkg->depends; }
静态 alpm_list_t *_pkg_get_optdepends(alpm_pkg_t *pkg) { 返回 pkg->optdepends; }
静态 alpm_list_t *_pkg_get_checkdepends(alpm_pkg_t *pkg) { 返回 pkg->checkdepends; }
静态 alpm_list_t *_pkg_get_makedepends(alpm_pkg_t *pkg) { 返回 pkg->makedepends; }
静态 alpm_list_t *_pkg_get_conflicts(alpm_pkg_t *pkg)  { 返回 pkg->conflicts; }
静态 alpm_list_t *_pkg_get_provides(alpm_pkg_t *pkg)   { 返回 pkg->provides; }
静态 alpm_list_t *_pkg_get_replaces(alpm_pkg_t *pkg)   { 返回 pkg->replaces; }
静态 alpm_filelist_t *_pkg_get_files(alpm_pkg_t *pkg)  { 返回 &(pkg->files); }
静态 alpm_list_t *_pkg_get_backup(alpm_pkg_t *pkg)     { 返回 pkg->backup; }
静态 alpm_list_t *_pkg_get_xdata(alpm_pkg_t *pkg)      { 返回 pkg->xdata; }

静态 空 *_pkg_changelog_open(alpm_pkg_t UNUSED *pkg)
{
	返回 NULL;
}

静态 size_t _pkg_changelog_read(空 UNUSED *ptr, size_t UNUSED size,
		常量 alpm_pkg_t UNUSED *pkg, UNUSED 空 *fp)
{
	返回 0;
}

静态 整数 _pkg_changelog_close(常量 alpm_pkg_t UNUSED *pkg,
		空 UNUSED *fp)
{
	返回 EOF;
}

静态 结构体 archive *_pkg_mtree_open(alpm_pkg_t UNUSED *pkg)
{
	返回 NULL;
}

静态 整数 _pkg_mtree_next(常量 alpm_pkg_t UNUSED *pkg,
		结构体 archive UNUSED *archive, 结构体 archive_entry UNUSED **entry)
{
	返回 -1;
}

静态 整数 _pkg_mtree_close(常量 alpm_pkg_t UNUSED *pkg,
		结构体 archive UNUSED *archive)
{
	返回 -1;
}

静态 整数 _pkg_force_load(alpm_pkg_t UNUSED *pkg) { 返回 0; }

/** The standard package operations struct. Get fields directly from the
 * struct itself with no abstraction layer or any type of lazy loading.
 */
常量 结构体 pkg_operations default_pkg_ops = {
	.get_base        = _pkg_get_base,
	.get_desc        = _pkg_get_desc,
	.get_url         = _pkg_get_url,
	.get_builddate   = _pkg_get_builddate,
	.get_installdate = _pkg_get_installdate,
	.get_packager    = _pkg_get_packager,
	.get_arch        = _pkg_get_arch,
	.get_isize       = _pkg_get_isize,
	.get_reason      = _pkg_get_reason,
	.get_validation  = _pkg_get_validation,
	.has_scriptlet   = _pkg_has_scriptlet,

	.get_licenses    = _pkg_get_licenses,
	.get_groups      = _pkg_get_groups,
	.get_depends     = _pkg_get_depends,
	.get_optdepends  = _pkg_get_optdepends,
	.get_checkdepends = _pkg_get_checkdepends,
	.get_makedepends = _pkg_get_makedepends,
	.get_conflicts   = _pkg_get_conflicts,
	.get_provides    = _pkg_get_provides,
	.get_replaces    = _pkg_get_replaces,
	.get_files       = _pkg_get_files,
	.get_backup      = _pkg_get_backup,
	.get_xdata       = _pkg_get_xdata,

	.changelog_open  = _pkg_changelog_open,
	.changelog_read  = _pkg_changelog_read,
	.changelog_close = _pkg_changelog_close,

	.mtree_open      = _pkg_mtree_open,
	.mtree_next      = _pkg_mtree_next,
	.mtree_close     = _pkg_mtree_close,

	.force_load      = _pkg_force_load,
};

/* Public functions for getting package information. These functions
 * delegate the hard work to the function callbacks attached to each
 * package, which depend on where the package was loaded from. */
常量 字符 SYMEXPORT *alpm_pkg_get_filename(alpm_pkg_t *pkg)
{
	ASSERT(pkg != NULL, 返回 NULL);
	pkg->handle->pm_errno = ALPM_ERR_OK;
	返回 pkg->filename;
}

常量 字符 SYMEXPORT *alpm_pkg_get_base(alpm_pkg_t *pkg)
{
	ASSERT(pkg != NULL, 返回 NULL);
	pkg->handle->pm_errno = ALPM_ERR_OK;
	返回 pkg->ops->get_base(pkg);
}

alpm_handle_t SYMEXPORT *alpm_pkg_get_handle(alpm_pkg_t *pkg)
{
	ASSERT(pkg != NULL, 返回 NULL);
	返回 pkg->handle;
}

常量 字符 SYMEXPORT *alpm_pkg_get_name(alpm_pkg_t *pkg)
{
	ASSERT(pkg != NULL, 返回 NULL);
	pkg->handle->pm_errno = ALPM_ERR_OK;
	返回 pkg->name;
}

常量 字符 SYMEXPORT *alpm_pkg_get_version(alpm_pkg_t *pkg)
{
	ASSERT(pkg != NULL, 返回 NULL);
	pkg->handle->pm_errno = ALPM_ERR_OK;
	返回 pkg->version;
}

alpm_pkgfrom_t SYMEXPORT alpm_pkg_get_origin(alpm_pkg_t *pkg)
{
	ASSERT(pkg != NULL, 返回 -1);
	pkg->handle->pm_errno = ALPM_ERR_OK;
	返回 pkg->origin;
}

常量 字符 SYMEXPORT *alpm_pkg_get_desc(alpm_pkg_t *pkg)
{
	ASSERT(pkg != NULL, 返回 NULL);
	pkg->handle->pm_errno = ALPM_ERR_OK;
	返回 pkg->ops->get_desc(pkg);
}

常量 字符 SYMEXPORT *alpm_pkg_get_url(alpm_pkg_t *pkg)
{
	ASSERT(pkg != NULL, 返回 NULL);
	pkg->handle->pm_errno = ALPM_ERR_OK;
	返回 pkg->ops->get_url(pkg);
}

alpm_time_t SYMEXPORT alpm_pkg_get_builddate(alpm_pkg_t *pkg)
{
	ASSERT(pkg != NULL, 返回 -1);
	pkg->handle->pm_errno = ALPM_ERR_OK;
	返回 pkg->ops->get_builddate(pkg);
}

alpm_time_t SYMEXPORT alpm_pkg_get_installdate(alpm_pkg_t *pkg)
{
	ASSERT(pkg != NULL, 返回 -1);
	pkg->handle->pm_errno = ALPM_ERR_OK;
	返回 pkg->ops->get_installdate(pkg);
}

常量 字符 SYMEXPORT *alpm_pkg_get_packager(alpm_pkg_t *pkg)
{
	ASSERT(pkg != NULL, 返回 NULL);
	pkg->handle->pm_errno = ALPM_ERR_OK;
	返回 pkg->ops->get_packager(pkg);
}

常量 字符 SYMEXPORT *alpm_pkg_get_md5sum(alpm_pkg_t *pkg)
{
	ASSERT(pkg != NULL, 返回 NULL);
	pkg->handle->pm_errno = ALPM_ERR_OK;
	返回 pkg->md5sum;
}

常量 字符 SYMEXPORT *alpm_pkg_get_sha256sum(alpm_pkg_t *pkg)
{
	ASSERT(pkg != NULL, 返回 NULL);
	pkg->handle->pm_errno = ALPM_ERR_OK;
	返回 pkg->sha256sum;
}

常量 字符 SYMEXPORT *alpm_pkg_get_base64_sig(alpm_pkg_t *pkg)
{
	ASSERT(pkg != NULL, 返回 NULL);
	pkg->handle->pm_errno = ALPM_ERR_OK;
	返回 pkg->base64_sig;
}

整数 SYMEXPORT alpm_pkg_get_sig(alpm_pkg_t *pkg, 无符号 字符 **sig, size_t *sig_len)
{
	ASSERT(pkg != NULL, 返回 -1);

	如果(pkg->base64_sig) {
		整数 ret = alpm_decode_signature(pkg->base64_sig, sig, sig_len);
		如果(ret != 0) {
			RET_ERR(pkg->handle, ALPM_ERR_SIG_INVALID, -1);
		}
		返回 0;
	} 否则 {
		字符 *pkgpath = NULL, *sigpath = NULL;
		alpm_errno_t err;
		整数 ret = -1;

		pkgpath = _alpm_filecache_find(pkg->handle, pkg->filename);
		如果(!pkgpath) {
			GOTO_ERR(pkg->handle, ALPM_ERR_PKG_NOT_FOUND, cleanup);
		}
		sigpath = _alpm_sigpath(pkg->handle, pkgpath);
		如果(!sigpath || _alpm_access(pkg->handle, NULL, sigpath, R_OK)) {
			GOTO_ERR(pkg->handle, ALPM_ERR_SIG_MISSING, cleanup);
		}
		err = _alpm_read_file(sigpath, sig, sig_len);
		如果(err == ALPM_ERR_OK) {
			_alpm_log(pkg->handle, ALPM_LOG_DEBUG, "found detached signature %s with size %ld\n",
				sigpath, *sig_len);
		} 否则 {
			GOTO_ERR(pkg->handle, err, cleanup);
		}
		ret = 0;
cleanup:
		FREE(pkgpath);
		FREE(sigpath);
		返回 ret;
	}
}

常量 字符 SYMEXPORT *alpm_pkg_get_arch(alpm_pkg_t *pkg)
{
	ASSERT(pkg != NULL, 返回 NULL);
	pkg->handle->pm_errno = ALPM_ERR_OK;
	返回 pkg->ops->get_arch(pkg);
}

off_t SYMEXPORT alpm_pkg_get_size(alpm_pkg_t *pkg)
{
	ASSERT(pkg != NULL, 返回 -1);
	pkg->handle->pm_errno = ALPM_ERR_OK;
	返回 pkg->size;
}

off_t SYMEXPORT alpm_pkg_get_isize(alpm_pkg_t *pkg)
{
	ASSERT(pkg != NULL, 返回 -1);
	pkg->handle->pm_errno = ALPM_ERR_OK;
	返回 pkg->ops->get_isize(pkg);
}

alpm_pkgreason_t SYMEXPORT alpm_pkg_get_reason(alpm_pkg_t *pkg)
{
	ASSERT(pkg != NULL, 返回 -1);
	pkg->handle->pm_errno = ALPM_ERR_OK;
	返回 pkg->ops->get_reason(pkg);
}

整数 SYMEXPORT alpm_pkg_get_validation(alpm_pkg_t *pkg)
{
	ASSERT(pkg != NULL, 返回 -1);
	pkg->handle->pm_errno = ALPM_ERR_OK;
	返回 pkg->ops->get_validation(pkg);
}

alpm_list_t SYMEXPORT *alpm_pkg_get_licenses(alpm_pkg_t *pkg)
{
	ASSERT(pkg != NULL, 返回 NULL);
	pkg->handle->pm_errno = ALPM_ERR_OK;
	返回 pkg->ops->get_licenses(pkg);
}

alpm_list_t SYMEXPORT *alpm_pkg_get_groups(alpm_pkg_t *pkg)
{
	ASSERT(pkg != NULL, 返回 NULL);
	pkg->handle->pm_errno = ALPM_ERR_OK;
	返回 pkg->ops->get_groups(pkg);
}

alpm_list_t SYMEXPORT *alpm_pkg_get_depends(alpm_pkg_t *pkg)
{
	ASSERT(pkg != NULL, 返回 NULL);
	pkg->handle->pm_errno = ALPM_ERR_OK;
	返回 pkg->ops->get_depends(pkg);
}

alpm_list_t SYMEXPORT *alpm_pkg_get_optdepends(alpm_pkg_t *pkg)
{
	ASSERT(pkg != NULL, 返回 NULL);
	pkg->handle->pm_errno = ALPM_ERR_OK;
	返回 pkg->ops->get_optdepends(pkg);
}

alpm_list_t SYMEXPORT *alpm_pkg_get_checkdepends(alpm_pkg_t *pkg)
{
	ASSERT(pkg != NULL, 返回 NULL);
	pkg->handle->pm_errno = ALPM_ERR_OK;
	返回 pkg->ops->get_checkdepends(pkg);
}

alpm_list_t SYMEXPORT *alpm_pkg_get_makedepends(alpm_pkg_t *pkg)
{
	ASSERT(pkg != NULL, 返回 NULL);
	pkg->handle->pm_errno = ALPM_ERR_OK;
	返回 pkg->ops->get_makedepends(pkg);
}

alpm_list_t SYMEXPORT *alpm_pkg_get_conflicts(alpm_pkg_t *pkg)
{
	ASSERT(pkg != NULL, 返回 NULL);
	pkg->handle->pm_errno = ALPM_ERR_OK;
	返回 pkg->ops->get_conflicts(pkg);
}

alpm_list_t SYMEXPORT *alpm_pkg_get_provides(alpm_pkg_t *pkg)
{
	ASSERT(pkg != NULL, 返回 NULL);
	pkg->handle->pm_errno = ALPM_ERR_OK;
	返回 pkg->ops->get_provides(pkg);
}

alpm_list_t SYMEXPORT *alpm_pkg_get_replaces(alpm_pkg_t *pkg)
{
	ASSERT(pkg != NULL, 返回 NULL);
	pkg->handle->pm_errno = ALPM_ERR_OK;
	返回 pkg->ops->get_replaces(pkg);
}

alpm_filelist_t SYMEXPORT *alpm_pkg_get_files(alpm_pkg_t *pkg)
{
	ASSERT(pkg != NULL, 返回 NULL);
	pkg->handle->pm_errno = ALPM_ERR_OK;
	返回 pkg->ops->get_files(pkg);
}

alpm_list_t SYMEXPORT *alpm_pkg_get_backup(alpm_pkg_t *pkg)
{
	ASSERT(pkg != NULL, 返回 NULL);
	pkg->handle->pm_errno = ALPM_ERR_OK;
	返回 pkg->ops->get_backup(pkg);
}

alpm_db_t SYMEXPORT *alpm_pkg_get_db(alpm_pkg_t *pkg)
{
	/* Sanity checks */
	ASSERT(pkg != NULL, 返回 NULL);
	ASSERT(pkg->origin != ALPM_PKG_FROM_FILE, 返回 NULL);
	pkg->handle->pm_errno = ALPM_ERR_OK;

	返回 pkg->origin_data.db;
}

空 SYMEXPORT *alpm_pkg_changelog_open(alpm_pkg_t *pkg)
{
	ASSERT(pkg != NULL, 返回 NULL);
	pkg->handle->pm_errno = ALPM_ERR_OK;
	返回 pkg->ops->changelog_open(pkg);
}

size_t SYMEXPORT alpm_pkg_changelog_read(空 *ptr, size_t size,
		常量 alpm_pkg_t *pkg, 空 *fp)
{
	ASSERT(pkg != NULL, 返回 0);
	pkg->handle->pm_errno = ALPM_ERR_OK;
	返回 pkg->ops->changelog_read(ptr, size, pkg, fp);
}

整数 SYMEXPORT alpm_pkg_changelog_close(常量 alpm_pkg_t *pkg, 空 *fp)
{
	ASSERT(pkg != NULL, 返回 -1);
	pkg->handle->pm_errno = ALPM_ERR_OK;
	返回 pkg->ops->changelog_close(pkg, fp);
}

结构体 archive SYMEXPORT *alpm_pkg_mtree_open(alpm_pkg_t * pkg)
{
	ASSERT(pkg != NULL, 返回 NULL);
	pkg->handle->pm_errno = ALPM_ERR_OK;
	返回 pkg->ops->mtree_open(pkg);
}

整数 SYMEXPORT alpm_pkg_mtree_next(常量 alpm_pkg_t * pkg, 结构体 archive *archive,
	结构体 archive_entry **entry)
{
	ASSERT(pkg != NULL, 返回 -1);
	pkg->handle->pm_errno = ALPM_ERR_OK;
	返回 pkg->ops->mtree_next(pkg, archive, entry);
}

整数 SYMEXPORT alpm_pkg_mtree_close(常量 alpm_pkg_t * pkg, 结构体 archive *archive)
{
	ASSERT(pkg != NULL, 返回 -1);
	pkg->handle->pm_errno = ALPM_ERR_OK;
	返回 pkg->ops->mtree_close(pkg, archive);
}

整数 SYMEXPORT alpm_pkg_has_scriptlet(alpm_pkg_t *pkg)
{
	ASSERT(pkg != NULL, 返回 -1);
	pkg->handle->pm_errno = ALPM_ERR_OK;
	返回 pkg->ops->has_scriptlet(pkg);
}

alpm_list_t SYMEXPORT *alpm_pkg_get_xdata(alpm_pkg_t *pkg)
{
	ASSERT(pkg != NULL, 返回 NULL);
	pkg->handle->pm_errno = ALPM_ERR_OK;
	返回 pkg->ops->get_xdata(pkg);
}

静态 空 find_requiredby(alpm_pkg_t *pkg, alpm_db_t *db, alpm_list_t **reqs,
		整数 optional)
{
	常量 alpm_list_t *i;
	pkg->handle->pm_errno = ALPM_ERR_OK;

	循环(i = _alpm_db_get_pkgcache(db); i; i = i->next) {
		alpm_pkg_t *cachepkg = i->data;
		alpm_list_t *j;

		如果(optional == 0) {
			j = alpm_pkg_get_depends(cachepkg);
		} 否则 {
			j = alpm_pkg_get_optdepends(cachepkg);
		}

		循环(; j; j = j->next) {
			如果(_alpm_depcmp(pkg, j->data)) {
				常量 字符 *cachepkgname = cachepkg->name;
				如果(alpm_list_find_str(*reqs, cachepkgname) == NULL) {
					*reqs = alpm_list_add(*reqs, strdup(cachepkgname));
				}
			}
		}
	}
}

静态 alpm_list_t *compute_requiredby(alpm_pkg_t *pkg, 整数 optional)
{
	常量 alpm_list_t *i;
	alpm_list_t *reqs = NULL;
	alpm_db_t *db;

	ASSERT(pkg != NULL, 返回 NULL);
	pkg->handle->pm_errno = ALPM_ERR_OK;

	如果(pkg->origin == ALPM_PKG_FROM_FILE) {
		/* The sane option; search locally for things that require this. */
		find_requiredby(pkg, pkg->handle->db_local, &reqs, optional);
	} 否则 {
		/* We have a DB package. if it is a local package, then we should
		 * only search the local DB; else search all known sync databases. */
		db = pkg->origin_data.db;
		如果(db->status & DB_STATUS_LOCAL) {
			find_requiredby(pkg, db, &reqs, optional);
		} 否则 {
			循环(i = pkg->handle->dbs_sync; i; i = i->next) {
				db = i->data;
				find_requiredby(pkg, db, &reqs, optional);
			}
			reqs = alpm_list_msort(reqs, alpm_list_count(reqs), _alpm_str_cmp);
		}
	}
	返回 reqs;
}

alpm_list_t SYMEXPORT *alpm_pkg_compute_requiredby(alpm_pkg_t *pkg)
{
	返回 compute_requiredby(pkg, 0);
}

alpm_list_t SYMEXPORT *alpm_pkg_compute_optionalfor(alpm_pkg_t *pkg)
{
	返回 compute_requiredby(pkg, 1);
}

alpm_file_t *_alpm_file_copy(alpm_file_t *dest,
		常量 alpm_file_t *src)
{
	STRDUP(dest->name, src->name, 返回 NULL);
	dest->size = src->size;
	dest->mode = src->mode;

	返回 dest;
}

alpm_pkg_t *_alpm_pkg_new(空)
{
	alpm_pkg_t *pkg;

	CALLOC(pkg, 1, 大小(alpm_pkg_t), 返回 NULL);

	返回 pkg;
}

静态 alpm_list_t *list_depdup(alpm_list_t *old)
{
	alpm_list_t *i, *new = NULL;
	循环(i = old; i; i = i->next) {
		new = alpm_list_add(new, _alpm_dep_dup(i->data));
	}
	返回 new;
}

/**
 * Duplicate a package data struct.
 * @param pkg the package to duplicate
 * @param new_ptr location to store duplicated package pointer
 * @return 0 on success, -1 on fatal error, 1 on non-fatal error
 */
整数 _alpm_pkg_dup(alpm_pkg_t *pkg, alpm_pkg_t **new_ptr)
{
	alpm_pkg_t *newpkg;
	alpm_list_t *i;
	整数 ret = 0;

	如果(!pkg || !pkg->handle) {
		返回 -1;
	}

	如果(!new_ptr) {
		RET_ERR(pkg->handle, ALPM_ERR_WRONG_ARGS, -1);
	}

	如果(pkg->ops->force_load(pkg)) {
		_alpm_log(pkg->handle, ALPM_LOG_WARNING,
				_("could not fully load metadata for package %s-%s\n"),
				pkg->name, pkg->version);
		ret = 1;
		pkg->handle->pm_errno = ALPM_ERR_PKG_INVALID;
	}

	CALLOC(newpkg, 1, 大小(alpm_pkg_t), 跳转 cleanup);

	newpkg->name_hash = pkg->name_hash;
	STRDUP(newpkg->filename, pkg->filename, 跳转 cleanup);
	STRDUP(newpkg->base, pkg->base, 跳转 cleanup);
	STRDUP(newpkg->name, pkg->name, 跳转 cleanup);
	STRDUP(newpkg->version, pkg->version, 跳转 cleanup);
	STRDUP(newpkg->desc, pkg->desc, 跳转 cleanup);
	STRDUP(newpkg->url, pkg->url, 跳转 cleanup);
	newpkg->builddate = pkg->builddate;
	newpkg->installdate = pkg->installdate;
	STRDUP(newpkg->packager, pkg->packager, 跳转 cleanup);
	STRDUP(newpkg->md5sum, pkg->md5sum, 跳转 cleanup);
	STRDUP(newpkg->sha256sum, pkg->sha256sum, 跳转 cleanup);
	STRDUP(newpkg->arch, pkg->arch, 跳转 cleanup);
	newpkg->size = pkg->size;
	newpkg->isize = pkg->isize;
	newpkg->scriptlet = pkg->scriptlet;
	newpkg->reason = pkg->reason;
	newpkg->validation = pkg->validation;

	newpkg->licenses   = alpm_list_strdup(pkg->licenses);
	newpkg->replaces   = list_depdup(pkg->replaces);
	newpkg->groups     = alpm_list_strdup(pkg->groups);
	循环(i = pkg->backup; i; i = i->next) {
		newpkg->backup = alpm_list_add(newpkg->backup, _alpm_backup_dup(i->data));
	}
	newpkg->depends    = list_depdup(pkg->depends);
	newpkg->optdepends = list_depdup(pkg->optdepends);
	newpkg->conflicts  = list_depdup(pkg->conflicts);
	newpkg->provides   = list_depdup(pkg->provides);

	如果(pkg->files.count) {
		size_t filenum;
		size_t len = 大小(alpm_file_t) * pkg->files.count;
		MALLOC(newpkg->files.files, len, 跳转 cleanup);
		循环(filenum = 0; filenum < pkg->files.count; filenum++) {
			如果(!_alpm_file_copy(newpkg->files.files + filenum,
						pkg->files.files + filenum)) {
				跳转 cleanup;
			}
		}
		newpkg->files.count = pkg->files.count;
	}

	/* internal */
	newpkg->infolevel = pkg->infolevel;
	newpkg->origin = pkg->origin;
	如果(newpkg->origin == ALPM_PKG_FROM_FILE) {
		STRDUP(newpkg->origin_data.file, pkg->origin_data.file, 跳转 cleanup);
	} 否则 {
		newpkg->origin_data.db = pkg->origin_data.db;
	}
	newpkg->ops = pkg->ops;
	newpkg->handle = pkg->handle;

	*new_ptr = newpkg;
	返回 ret;

cleanup:
	_alpm_pkg_free(newpkg);
	RET_ERR(pkg->handle, ALPM_ERR_MEMORY, -1);
}

静态 空 free_deplist(alpm_list_t *deps)
{
	alpm_list_free_inner(deps, (alpm_list_fn_free)alpm_dep_free);
	alpm_list_free(deps);
}

alpm_pkg_xdata_t *_alpm_pkg_parse_xdata(常量 字符 *string)
{
	alpm_pkg_xdata_t *pd;
	常量 字符 *sep;
	如果(string == NULL || (sep = strchr(string, '=')) == NULL) {
		返回 NULL;
	}

	CALLOC(pd, 1, 大小(alpm_pkg_xdata_t), 返回 NULL);
	STRNDUP(pd->name, string, sep - string, FREE(pd); 返回 NULL);
	STRDUP(pd->value, sep + 1, FREE(pd->name); FREE(pd); 返回 NULL);

	返回 pd;
}

空 _alpm_pkg_xdata_free(alpm_pkg_xdata_t *pd)
{
	如果(pd) {
		free(pd->name);
		free(pd->value);
		free(pd);
	}
}

空 _alpm_pkg_free(alpm_pkg_t *pkg)
{
	如果(pkg == NULL) {
		返回;
	}

	FREE(pkg->filename);
	FREE(pkg->base);
	FREE(pkg->name);
	FREE(pkg->version);
	FREE(pkg->desc);
	FREE(pkg->url);
	FREE(pkg->packager);
	FREE(pkg->md5sum);
	FREE(pkg->sha256sum);
	FREE(pkg->base64_sig);
	FREE(pkg->arch);

	FREELIST(pkg->licenses);
	free_deplist(pkg->replaces);
	FREELIST(pkg->groups);
	如果(pkg->files.count) {
		size_t i;
		循环(i = 0; i < pkg->files.count; i++) {
			FREE(pkg->files.files[i].name);
		}
		free(pkg->files.files);
	}
	alpm_list_free_inner(pkg->backup, (alpm_list_fn_free)_alpm_backup_free);
	alpm_list_free(pkg->backup);
	alpm_list_free_inner(pkg->xdata, (alpm_list_fn_free)_alpm_pkg_xdata_free);
	alpm_list_free(pkg->xdata);
	free_deplist(pkg->depends);
	free_deplist(pkg->optdepends);
	free_deplist(pkg->checkdepends);
	free_deplist(pkg->makedepends);
	free_deplist(pkg->conflicts);
	free_deplist(pkg->provides);
	alpm_list_free(pkg->removes);
	_alpm_pkg_free(pkg->oldpkg);

	如果(pkg->origin == ALPM_PKG_FROM_FILE) {
		FREE(pkg->origin_data.file);
	}
	FREE(pkg);
}

/* This function should be used when removing a target from upgrade/sync target list
 * Case 1: If pkg is a loaded package file (ALPM_PKG_FROM_FILE), it will be freed.
 * Case 2: If pkg is a pkgcache entry (ALPM_PKG_FROM_CACHE), it won't be freed,
 *         only the transaction specific fields of pkg will be freed.
 */
空 _alpm_pkg_free_trans(alpm_pkg_t *pkg)
{
	如果(pkg == NULL) {
		返回;
	}

	如果(pkg->origin == ALPM_PKG_FROM_FILE) {
		_alpm_pkg_free(pkg);
		返回;
	}

	alpm_list_free(pkg->removes);
	pkg->removes = NULL;
	_alpm_pkg_free(pkg->oldpkg);
	pkg->oldpkg = NULL;
}

/* Is spkg an upgrade for localpkg? */
整数 _alpm_pkg_compare_versions(alpm_pkg_t *spkg, alpm_pkg_t *localpkg)
{
	返回 alpm_pkg_vercmp(spkg->version, localpkg->version);
}

/* Helper function for comparing packages
 */
整数 _alpm_pkg_cmp(常量 空 *p1, 常量 空 *p2)
{
	常量 alpm_pkg_t *pkg1 = p1;
	常量 alpm_pkg_t *pkg2 = p2;
	返回 strcmp(pkg1->name, pkg2->name);
}

/* Test for existence of a package in a alpm_list_t*
 * of alpm_pkg_t*
 */
alpm_pkg_t SYMEXPORT *alpm_pkg_find(alpm_list_t *haystack, 常量 字符 *needle)
{
	alpm_list_t *lp;
	无符号 长整型 needle_hash;

	如果(needle == NULL || haystack == NULL) {
		返回 NULL;
	}

	needle_hash = _alpm_hash_sdbm(needle);

	循环(lp = haystack; lp; lp = lp->next) {
		alpm_pkg_t *info = lp->data;

		如果(info) {
			如果(info->name_hash != needle_hash) {
				继续;
			}

			/* finally: we had hash match, verify string match */
			如果(strcmp(info->name, needle) == 0) {
				返回 info;
			}
		}
	}
	返回 NULL;
}

整数 SYMEXPORT alpm_pkg_should_ignore(alpm_handle_t *handle, alpm_pkg_t *pkg)
{
	alpm_list_t *groups = NULL;

	/* first see if the package is ignored */
	如果(alpm_list_find(handle->ignorepkg, pkg->name, _alpm_fnmatch)) {
		返回 1;
	}

	/* next see if the package is in a group that is ignored */
	循环(groups = alpm_pkg_get_groups(pkg); groups; groups = groups->next) {
		字符 *grp = groups->data;
		如果(alpm_list_find(handle->ignoregroup, grp, _alpm_fnmatch)) {
			返回 1;
		}
	}

	返回 0;
}

/* check that package metadata meets our requirements */
整数 _alpm_pkg_check_meta(alpm_pkg_t *pkg)
{
	字符 *c;
	整数 error_found = 0;

#define EPKGMETA(error) do { \
	error_found = -1; \
	_alpm_log(pkg->handle, ALPM_LOG_ERROR, error, pkg->name, pkg->version); \
} while(0)

	/* sanity check */
	如果(pkg->handle == NULL) {
		返回 -1;
	}

	/* immediate bail if package doesn't have name or version */
	如果(pkg->name == NULL || pkg->name[0] == '\0'
			|| pkg->version == NULL || pkg->version[0] == '\0') {
		_alpm_log(pkg->handle, ALPM_LOG_ERROR,
				_("invalid package metadata (name or version missing)"));
		返回 -1;
	}

	如果(pkg->name[0] == '-' || pkg->name[0] == '.') {
		EPKGMETA(_("invalid metadata for package %s-%s "
					"(package name cannot start with '.' or '-')\n"));
	}
	如果(_alpm_fnmatch(pkg->name, "[![:alnum:]+_.@-]") == 0) {
		EPKGMETA(_("invalid metadata for package %s-%s "
					"(package name contains invalid characters)\n"));
	}

	/* multiple '-' in pkgver can cause local db entries for different packages
	 * to overlap (e.g. foo-1=2-3 and foo=1-2-3 both give foo-1-2-3) */
	如果((c = strchr(pkg->version, '-')) && (strchr(c + 1, '-'))) {
		EPKGMETA(_("invalid metadata for package %s-%s "
					"(package version contains invalid characters)\n"));
	}
	如果(strchr(pkg->version, '/')) {
		EPKGMETA(_("invalid metadata for package %s-%s "
					"(package version contains invalid characters)\n"));
	}

	/* local db entry is <pkgname>-<pkgver> */
	如果(strlen(pkg->name) + strlen(pkg->version) + 1 > NAME_MAX) {
		EPKGMETA(_("invalid metadata for package %s-%s "
					"(package name and version too long)\n"));
	}

#undef EPKGMETA

	返回 error_found;
}
