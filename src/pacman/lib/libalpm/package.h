/*
 *  package.h
 *
 *  Copyright (c) 2006-2024 Pacman Development Team <pacman-dev@lists.archlinux.org>
 *  Copyright (c) 2002-2006 by Judd Vinet <jvinet@zeroflux.org>
 *  Copyright (c) 2005 by Aurelien Foret <orelien@chez.com>
 *  Copyright (c) 2006 by David Kimpe <dnaku@frugalware.org>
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
#ifndef ALPM_PACKAGE_H
#define ALPM_PACKAGE_H

#include <sys/types.h> /* off_t */

/* libarchive */
#include <archive.h>
#include <archive_entry.h>

#include "alpm.h"
#include "backup.h"
#include "db.h"
#include "signing.h"

/** Package operations struct. This struct contains function pointers to
 * all methods used to access data in a package to allow for things such
 * as lazy package initialization (such as used by the file backend). Each
 * backend is free to define a struct containing pointers to a specific
 * implementation of these methods. Some backends may find using the
 * defined default_pkg_ops struct to work just fine for their needs.
 */
结构体 pkg_operations {
	常量 字符 *(*get_base) (alpm_pkg_t *);
	常量 字符 *(*get_desc) (alpm_pkg_t *);
	常量 字符 *(*get_url) (alpm_pkg_t *);
	alpm_time_t (*get_builddate) (alpm_pkg_t *);
	alpm_time_t (*get_installdate) (alpm_pkg_t *);
	常量 字符 *(*get_packager) (alpm_pkg_t *);
	常量 字符 *(*get_arch) (alpm_pkg_t *);
	off_t (*get_isize) (alpm_pkg_t *);
	alpm_pkgreason_t (*get_reason) (alpm_pkg_t *);
	整数 (*get_validation) (alpm_pkg_t *);
	整数 (*has_scriptlet) (alpm_pkg_t *);

	alpm_list_t *(*get_licenses) (alpm_pkg_t *);
	alpm_list_t *(*get_groups) (alpm_pkg_t *);
	alpm_list_t *(*get_depends) (alpm_pkg_t *);
	alpm_list_t *(*get_optdepends) (alpm_pkg_t *);
	alpm_list_t *(*get_checkdepends) (alpm_pkg_t *);
	alpm_list_t *(*get_makedepends) (alpm_pkg_t *);
	alpm_list_t *(*get_conflicts) (alpm_pkg_t *);
	alpm_list_t *(*get_provides) (alpm_pkg_t *);
	alpm_list_t *(*get_replaces) (alpm_pkg_t *);
	alpm_filelist_t *(*get_files) (alpm_pkg_t *);
	alpm_list_t *(*get_backup) (alpm_pkg_t *);

	alpm_list_t *(*get_xdata) (alpm_pkg_t *);

	空 *(*changelog_open) (alpm_pkg_t *);
	size_t (*changelog_read) (空 *, size_t, 常量 alpm_pkg_t *, 空 *);
	整数 (*changelog_close) (常量 alpm_pkg_t *, 空 *);

	结构体 archive *(*mtree_open) (alpm_pkg_t *);
	整数 (*mtree_next) (常量 alpm_pkg_t *, 结构体 archive *, 结构体 archive_entry **);
	整数 (*mtree_close) (常量 alpm_pkg_t *, 结构体 archive *);

	整数 (*force_load) (alpm_pkg_t *);
};

/** The standard package operations struct. get fields directly from the
 * struct itself with no abstraction layer or any type of lazy loading.
 * The actual definition is in package.c so it can have access to the
 * default accessor functions which are defined there.
 */
外部 常量 结构体 pkg_operations default_pkg_ops;

结构体 _alpm_pkg_t {
	无符号 长整型 name_hash;
	字符 *filename;
	字符 *base;
	字符 *name;
	字符 *version;
	字符 *desc;
	字符 *url;
	字符 *packager;
	字符 *md5sum;
	字符 *sha256sum;
	字符 *base64_sig;
	字符 *arch;

	alpm_time_t builddate;
	alpm_time_t installdate;

	off_t size;
	off_t isize;
	off_t download_size;

	alpm_handle_t *handle;

	alpm_list_t *licenses;
	alpm_list_t *replaces;
	alpm_list_t *groups;
	alpm_list_t *backup;
	alpm_list_t *depends;
	alpm_list_t *optdepends;
	alpm_list_t *checkdepends;
	alpm_list_t *makedepends;
	alpm_list_t *conflicts;
	alpm_list_t *provides;
	alpm_list_t *removes; /* in transaction targets only */
	alpm_pkg_t *oldpkg; /* in transaction targets only */

	常量 结构体 pkg_operations *ops;

	alpm_filelist_t files;

	/* origin == PKG_FROM_FILE, use pkg->origin_data.file
	 * origin == PKG_FROM_*DB, use pkg->origin_data.db */
	联合体 {
		alpm_db_t *db;
		字符 *file;
	} origin_data;

	alpm_pkgfrom_t origin;
	alpm_pkgreason_t reason;
	整数 scriptlet;

	alpm_list_t *xdata;

	/* Bitfield from alpm_dbinfrq_t */
	整数 infolevel;
	/* Bitfield from alpm_pkgvalidation_t */
	整数 validation;
};

alpm_file_t *_alpm_file_copy(alpm_file_t *dest, 常量 alpm_file_t *src);

alpm_pkg_t *_alpm_pkg_new(空);
整数 _alpm_pkg_dup(alpm_pkg_t *pkg, alpm_pkg_t **new_ptr);
空 _alpm_pkg_free(alpm_pkg_t *pkg);
空 _alpm_pkg_free_trans(alpm_pkg_t *pkg);

整数 _alpm_pkg_validate_internal(alpm_handle_t *handle,
		常量 字符 *pkgfile, alpm_pkg_t *syncpkg, 整数 level,
		alpm_siglist_t **sigdata, 整数 *validation);
alpm_pkg_t *_alpm_pkg_load_internal(alpm_handle_t *handle,
		常量 字符 *pkgfile, 整数 full);

整数 _alpm_pkg_cmp(常量 空 *p1, 常量 空 *p2);
整数 _alpm_pkg_compare_versions(alpm_pkg_t *local_pkg, alpm_pkg_t *pkg);

alpm_pkg_xdata_t *_alpm_pkg_parse_xdata(常量 字符 *string);
空 _alpm_pkg_xdata_free(alpm_pkg_xdata_t *pd);

整数 _alpm_pkg_check_meta(alpm_pkg_t *pkg);

#endif /* ALPM_PACKAGE_H */
