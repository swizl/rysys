/*
 *  be_sync.c : backend for sync databases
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

#include <errno.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <limits.h>
#include <unistd.h>

/* libarchive */
#include <archive.h>
#include <archive_entry.h>

/* libalpm */
#include "util.h"
#include "log.h"
#include "libarchive-compat.h"
#include "alpm.h"
#include "alpm_list.h"
#include "package.h"
#include "handle.h"
#include "deps.h"
#include "dload.h"
#include "filelist.h"

静态 字符 *get_sync_dir(alpm_handle_t *handle)
{
	size_t len = strlen(handle->dbpath) + 6;
	字符 *syncpath;
	结构体 stat buf;

	MALLOC(syncpath, len, RET_ERR(handle, ALPM_ERR_MEMORY, NULL));
	sprintf(syncpath, "%s%s", handle->dbpath, "sync/");

	如果(stat(syncpath, &buf) != 0) {
		_alpm_log(handle, ALPM_LOG_DEBUG, "database dir '%s' does not exist, creating it\n",
				syncpath);
		如果(_alpm_makepath(syncpath) != 0) {
			free(syncpath);
			RET_ERR(handle, ALPM_ERR_SYSTEM, NULL);
		}
	} 否则 如果(!S_ISDIR(buf.st_mode)) {
		_alpm_log(handle, ALPM_LOG_WARNING, _("removing invalid file: %s\n"), syncpath);
		如果(unlink(syncpath) != 0 || _alpm_makepath(syncpath) != 0) {
			free(syncpath);
			RET_ERR(handle, ALPM_ERR_SYSTEM, NULL);
		}
	}

	返回 syncpath;
}

静态 整数 sync_db_validate(alpm_db_t *db)
{
	整数 siglevel;
	常量 字符 *dbpath;

	如果(db->status & DB_STATUS_VALID || db->status & DB_STATUS_MISSING) {
		返回 0;
	}
	如果(db->status & DB_STATUS_INVALID) {
		db->handle->pm_errno = ALPM_ERR_DB_INVALID_SIG;
		返回 -1;
	}

	dbpath = _alpm_db_path(db);
	如果(!dbpath) {
		/* pm_errno set in _alpm_db_path() */
		返回 -1;
	}

	/* we can skip any validation if the database doesn't exist */
	如果(_alpm_access(db->handle, NULL, dbpath, R_OK) != 0 && errno == ENOENT) {
		alpm_event_database_missing_t event = {
			.type = ALPM_EVENT_DATABASE_MISSING,
			.dbname = db->treename
		};
		db->status &= ~DB_STATUS_EXISTS;
		db->status |= DB_STATUS_MISSING;
		EVENT(db->handle, &event);
		跳转 valid;
	}
	db->status |= DB_STATUS_EXISTS;
	db->status &= ~DB_STATUS_MISSING;

	/* this takes into account the default verification level if UNKNOWN
	 * was assigned to this db */
	siglevel = alpm_db_get_siglevel(db);

	如果(siglevel & ALPM_SIG_DATABASE) {
		整数 retry, ret;
		做 {
			retry = 0;
			alpm_siglist_t *siglist;
			ret = _alpm_check_pgp_helper(db->handle, dbpath, NULL,
					siglevel & ALPM_SIG_DATABASE_OPTIONAL, siglevel & ALPM_SIG_DATABASE_MARGINAL_OK,
					siglevel & ALPM_SIG_DATABASE_UNKNOWN_OK, &siglist);
			如果(ret) {
				retry = _alpm_process_siglist(db->handle, db->treename, siglist,
						siglevel & ALPM_SIG_DATABASE_OPTIONAL, siglevel & ALPM_SIG_DATABASE_MARGINAL_OK,
						siglevel & ALPM_SIG_DATABASE_UNKNOWN_OK);
			}
			alpm_siglist_cleanup(siglist);
			free(siglist);
		} 当(retry);

		如果(ret) {
			db->status &= ~DB_STATUS_VALID;
			db->status |= DB_STATUS_INVALID;
			db->handle->pm_errno = ALPM_ERR_DB_INVALID_SIG;
			返回 1;
		}
	}

valid:
	db->status |= DB_STATUS_VALID;
	db->status &= ~DB_STATUS_INVALID;
	返回 0;
}

整数 SYMEXPORT alpm_db_update(alpm_handle_t *handle, alpm_list_t *dbs, 整数 force) {
	字符 *syncpath;
	常量 字符 *dbext = handle->dbext;
	alpm_list_t *i;
	整数 ret = -1;
	mode_t oldmask;
	alpm_list_t *payloads = NULL;
	alpm_event_t event;

	/* Sanity checks */
	CHECK_HANDLE(handle, 返回 -1);
	ASSERT(dbs != NULL, 返回 -1);
	handle->pm_errno = ALPM_ERR_OK;

	syncpath = get_sync_dir(handle);
	ASSERT(syncpath != NULL, 返回 -1);

	/* make sure we have a sane umask */
	oldmask = umask(0022);

	/* attempt to grab a lock */
	如果(_alpm_handle_lock(handle)) {
		GOTO_ERR(handle, ALPM_ERR_HANDLE_LOCK, cleanup);
	}

	循环(i = dbs; i; i = i->next) {
		alpm_db_t *db = i->data;
		整数 dbforce = force;
		结构体 dload_payload *payload = NULL;
		size_t len;
		整数 siglevel;

		如果(!(db->usage & ALPM_DB_USAGE_SYNC)) {
			继续;
		}

		ASSERT(db != handle->db_local, GOTO_ERR(handle, ALPM_ERR_WRONG_ARGS, cleanup));
		ASSERT(db->servers != NULL, GOTO_ERR(handle, ALPM_ERR_SERVER_NONE, cleanup));

		/* force update of invalid databases to fix potential mismatched database/signature */
		如果(db->status & DB_STATUS_INVALID) {
			dbforce = 1;
		}

		siglevel = alpm_db_get_siglevel(db);

		CALLOC(payload, 1, 大小(*payload), GOTO_ERR(handle, ALPM_ERR_MEMORY, cleanup));
		payload->servers = db->servers;
		/* print server + filename into a buffer */
		len = strlen(db->treename) + strlen(dbext) + 1;
		MALLOC(payload->filepath, len,
			FREE(payload); GOTO_ERR(handle, ALPM_ERR_MEMORY, cleanup));
		snprintf(payload->filepath, len, "%s%s", db->treename, dbext);
		payload->handle = handle;
		payload->force = dbforce;
		payload->unlink_on_fail = 1;
		payload->download_signature = (siglevel & ALPM_SIG_DATABASE);
		payload->signature_optional = (siglevel & ALPM_SIG_DATABASE_OPTIONAL);
		/* set hard upper limit of 128 MiB */
		payload->max_size = 128 * 1024 * 1024;
		payloads = alpm_list_add(payloads, payload);
	}
	如果(payloads == NULL) {
		ret = 0;
		跳转 cleanup;
	}

	event.type = ALPM_EVENT_DB_RETRIEVE_START;
	EVENT(handle, &event);
	ret = _alpm_download(handle, payloads, syncpath);
	如果(ret < 0) {
		event.type = ALPM_EVENT_DB_RETRIEVE_FAILED;
		EVENT(handle, &event);
		跳转 cleanup;
	}
	event.type = ALPM_EVENT_DB_RETRIEVE_DONE;
	EVENT(handle, &event);

	循环(i = dbs; i; i = i->next) {
		alpm_db_t *db = i->data;
		如果(!(db->usage & ALPM_DB_USAGE_SYNC)) {
			继续;
		}

		/* Cache needs to be rebuilt */
		_alpm_db_free_pkgcache(db);

		/* clear all status flags regarding validity/existence */
		db->status &= ~DB_STATUS_VALID;
		db->status &= ~DB_STATUS_INVALID;
		db->status &= ~DB_STATUS_EXISTS;
		db->status &= ~DB_STATUS_MISSING;

		/* if the download failed skip validation to preserve the download error */
		如果(sync_db_validate(db) != 0) {
			_alpm_log(handle, ALPM_LOG_DEBUG, "failed to validate db: %s\n",
					db->treename);
			/* pm_errno should be set */
			ret = -1;
		}
	}

cleanup:
	_alpm_handle_unlock(handle);

	如果(ret == -1) {
		/* pm_errno was set by the download code */
		_alpm_log(handle, ALPM_LOG_DEBUG, "failed to sync dbs: %s\n",
				alpm_strerror(handle->pm_errno));
	} 否则 {
		handle->pm_errno = ALPM_ERR_OK;
	}

	如果(payloads) {
		alpm_list_free_inner(payloads, (alpm_list_fn_free)_alpm_dload_payload_reset);
		FREELIST(payloads);
	}
	free(syncpath);
	umask(oldmask);
	返回 ret;
}

/* Forward decl so I don't reorganize the whole file right now */
静态 整数 sync_db_read(alpm_db_t *db, 结构体 archive *archive,
		结构体 archive_entry *entry, alpm_pkg_t **likely_pkg);

静态 整数 _sync_get_validation(alpm_pkg_t *pkg)
{
	如果(pkg->validation) {
		返回 pkg->validation;
	}

	如果(pkg->md5sum) {
		pkg->validation |= ALPM_PKG_VALIDATION_MD5SUM;
	}
	如果(pkg->sha256sum) {
		pkg->validation |= ALPM_PKG_VALIDATION_SHA256SUM;
	}
	如果(pkg->base64_sig) {
		pkg->validation |= ALPM_PKG_VALIDATION_SIGNATURE;
	}

	如果(!pkg->validation) {
		pkg->validation |= ALPM_PKG_VALIDATION_NONE;
	}

	返回 pkg->validation;
}

/** Package sync operations struct accessor. We implement this as a method
 * because we want to reuse the majority of the default_pkg_ops struct and
 * add only a few operations of our own on top.
 */
静态 常量 结构体 pkg_operations *get_sync_pkg_ops(空)
{
	静态 结构体 pkg_operations sync_pkg_ops;
	静态 整数 sync_pkg_ops_initalized = 0;
	如果(!sync_pkg_ops_initalized) {
		sync_pkg_ops = default_pkg_ops;
		sync_pkg_ops.get_validation = _sync_get_validation;
		sync_pkg_ops_initalized = 1;
	}
	返回 &sync_pkg_ops;
}

静态 alpm_pkg_t *load_pkg_for_entry(alpm_db_t *db, 常量 字符 *entryname,
		常量 字符 **entry_filename, alpm_pkg_t *likely_pkg)
{
	字符 *pkgname = NULL, *pkgver = NULL;
	无符号 长整型 pkgname_hash;
	alpm_pkg_t *pkg;

	/* get package and db file names */
	如果(entry_filename) {
		字符 *fname = strrchr(entryname, '/');
		如果(fname) {
			*entry_filename = fname + 1;
		} 否则 {
			*entry_filename = NULL;
		}
	}
	如果(_alpm_splitname(entryname, &pkgname, &pkgver, &pkgname_hash) != 0) {
		_alpm_log(db->handle, ALPM_LOG_ERROR,
				_("invalid name for database entry '%s'\n"), entryname);
		返回 NULL;
	}

	如果(likely_pkg && pkgname_hash == likely_pkg->name_hash
			&& strcmp(likely_pkg->name, pkgname) == 0) {
		pkg = likely_pkg;
	} 否则 {
		pkg = _alpm_pkghash_find(db->pkgcache, pkgname);
	}
	如果(pkg == NULL) {
		pkg = _alpm_pkg_new();
		如果(pkg == NULL) {
			RET_ERR(db->handle, ALPM_ERR_MEMORY, NULL);
		}

		pkg->name = pkgname;
		pkg->version = pkgver;
		pkg->name_hash = pkgname_hash;

		pkg->origin = ALPM_PKG_FROM_SYNCDB;
		pkg->origin_data.db = db;
		pkg->ops = get_sync_pkg_ops();
		pkg->handle = db->handle;

		如果(_alpm_pkg_check_meta(pkg) != 0) {
			_alpm_pkg_free(pkg);
			RET_ERR(db->handle, ALPM_ERR_PKG_INVALID, NULL);
		}

		/* add to the collection */
		_alpm_log(db->handle, ALPM_LOG_FUNCTION, "adding '%s' to package cache for db '%s'\n",
				pkg->name, db->treename);
		如果(_alpm_pkghash_add(&db->pkgcache, pkg) == NULL) {
			_alpm_pkg_free(pkg);
			RET_ERR(db->handle, ALPM_ERR_MEMORY, NULL);
		}
	} 否则 {
		free(pkgname);
		free(pkgver);
	}

	返回 pkg;
}

/* This function doesn't work as well as one might think, as size of database
 * entries varies considerably. Adding signatures nearly doubles the size of a
 * single entry. These  current values are heavily influenced by Arch Linux;
 * databases with a single signature per package. */
静态 size_t estimate_package_count(结构体 stat *st, 结构体 archive *archive)
{
	整数 per_package;

	开关(_alpm_archive_filter_code(archive)) {
		情况 ARCHIVE_COMPRESSION_NONE:
			per_package = 3015;
			中断;
		情况 ARCHIVE_COMPRESSION_GZIP:
		情况 ARCHIVE_COMPRESSION_COMPRESS:
			per_package = 464;
			中断;
		情况 ARCHIVE_COMPRESSION_BZIP2:
			per_package = 394;
			中断;
		情况 ARCHIVE_COMPRESSION_LZMA:
		情况 ARCHIVE_COMPRESSION_XZ:
			per_package = 400;
			中断;
#ifdef ARCHIVE_COMPRESSION_UU
		情况 ARCHIVE_COMPRESSION_UU:
			per_package = 3015 * 4 / 3;
			中断;
#endif
		默认:
			/* assume it is at least somewhat compressed */
			per_package = 500;
	}

	返回 (size_t)((st->st_size / per_package) + 1);
}

静态 整数 sync_db_populate(alpm_db_t *db)
{
	常量 字符 *dbpath;
	size_t est_count, count;
	整数 fd;
	整数 ret = 0;
	整数 archive_ret;
	结构体 stat buf;
	结构体 archive *archive;
	结构体 archive_entry *entry;
	alpm_pkg_t *pkg = NULL;

	如果(db->status & DB_STATUS_INVALID) {
		RET_ERR(db->handle, ALPM_ERR_DB_INVALID, -1);
	}
	如果(db->status & DB_STATUS_MISSING) {
		RET_ERR(db->handle, ALPM_ERR_DB_NOT_FOUND, -1);
	}
	dbpath = _alpm_db_path(db);
	如果(!dbpath) {
		/* pm_errno set in _alpm_db_path() */
		返回 -1;
	}

	fd = _alpm_open_archive(db->handle, dbpath, &buf,
			&archive, ALPM_ERR_DB_OPEN);
	如果(fd < 0) {
		db->status &= ~DB_STATUS_VALID;
		db->status |= DB_STATUS_INVALID;
		返回 -1;
	}
	est_count = estimate_package_count(&buf, archive);

	/* currently only .files dbs contain file lists - make flexible when required*/
	如果(strcmp(db->handle->dbext, ".files") == 0) {
		/* files databases are about four times larger on average */
		est_count /= 4;
	}

	db->pkgcache = _alpm_pkghash_create(est_count);
	如果(db->pkgcache == NULL) {
		ret = -1;
		GOTO_ERR(db->handle, ALPM_ERR_MEMORY, cleanup);
	}

	当((archive_ret = archive_read_next_header(archive, &entry)) == ARCHIVE_OK) {
		mode_t mode = archive_entry_mode(entry);
		如果(!S_ISDIR(mode)) {
			/* we have desc or depends - parse it */
			如果(sync_db_read(db, archive, entry, &pkg) != 0) {
				_alpm_log(db->handle, ALPM_LOG_ERROR,
						_("could not parse package description file '%s' from db '%s'\n"),
						archive_entry_pathname(entry), db->treename);
				ret = -1;
			}
		}
	}
	/* the db file was successfully read, but contained errors */
	如果(ret == -1) {
		db->status &= ~DB_STATUS_VALID;
		db->status |= DB_STATUS_INVALID;
		_alpm_db_free_pkgcache(db);
		GOTO_ERR(db->handle, ALPM_ERR_DB_INVALID, cleanup);
	}
	/* reading the db file failed */
	如果(archive_ret != ARCHIVE_EOF) {
		_alpm_log(db->handle, ALPM_LOG_ERROR, _("could not read db '%s' (%s)\n"),
				db->treename, archive_error_string(archive));
		_alpm_db_free_pkgcache(db);
		ret = -1;
		GOTO_ERR(db->handle, ALPM_ERR_LIBARCHIVE, cleanup);
	}

	count = alpm_list_count(db->pkgcache->list);
	如果(count > 0) {
		db->pkgcache->list = alpm_list_msort(db->pkgcache->list,
				count, _alpm_pkg_cmp);
	}
	_alpm_log(db->handle, ALPM_LOG_DEBUG,
			"added %zu packages to package cache for db '%s'\n",
			count, db->treename);

cleanup:
	_alpm_archive_read_free(archive);
	如果(fd >= 0) {
		close(fd);
	}
	返回 ret;
}

/* This function validates %FILENAME%. filename must be between 3 and
 * PATH_MAX characters and cannot be contain a path */
静态 整数 _alpm_validate_filename(alpm_db_t *db, 常量 字符 *pkgname,
		常量 字符 *filename)
{
	size_t len = strlen(filename);

	如果(filename[0] == '.') {
		errno = EINVAL;
		_alpm_log(db->handle, ALPM_LOG_ERROR, _("%s database is inconsistent: filename "
					"of package %s is illegal\n"), db->treename, pkgname);
		返回 -1;
	} 否则 如果(memchr(filename, '/', len) != NULL) {
		errno = EINVAL;
		_alpm_log(db->handle, ALPM_LOG_ERROR, _("%s database is inconsistent: filename "
					"of package %s is illegal\n"), db->treename, pkgname);
		返回 -1;
	} 否则 如果(len > PATH_MAX) {
		errno = EINVAL;
		_alpm_log(db->handle, ALPM_LOG_ERROR, _("%s database is inconsistent: filename "
					"of package %s is too long\n"), db->treename, pkgname);
		返回 -1;
	}

	返回 0;
}

#define READ_NEXT() do { \
	if(_alpm_archive_fgets(archive, &buf) != ARCHIVE_OK) goto error; \
	line = buf.line; \
	_alpm_strip_newline(line, buf.real_line_size); \
} while(0)

#define READ_AND_STORE(f) do { \
	READ_NEXT(); \
	STRDUP(f, line, goto error); \
} while(0)

#define READ_AND_STORE_ALL(f) do { \
	char *linedup; \
	if(_alpm_archive_fgets(archive, &buf) != ARCHIVE_OK) goto error; \
	if(_alpm_strip_newline(buf.line, buf.real_line_size) == 0) break; \
	STRDUP(linedup, buf.line, goto error); \
	f = alpm_list_add(f, linedup); \
} while(1) /* note the while(1) and not (0) */

#define READ_AND_SPLITDEP(f) do { \
	if(_alpm_archive_fgets(archive, &buf) != ARCHIVE_OK) goto error; \
	if(_alpm_strip_newline(buf.line, buf.real_line_size) == 0) break; \
	f = alpm_list_add(f, alpm_dep_from_string(line)); \
} while(1) /* note the while(1) and not (0) */

静态 整数 sync_db_read(alpm_db_t *db, 结构体 archive *archive,
		结构体 archive_entry *entry, alpm_pkg_t **likely_pkg)
{
	常量 字符 *entryname, *filename;
	alpm_pkg_t *pkg;
	结构体 archive_read_buffer buf = {0};

	entryname = archive_entry_pathname(entry);
	如果(entryname == NULL) {
		_alpm_log(db->handle, ALPM_LOG_DEBUG,
				"invalid archive entry provided to _alpm_sync_db_read, skipping\n");
		返回 -1;
	}

	_alpm_log(db->handle, ALPM_LOG_FUNCTION, "loading package data from archive entry %s\n",
			entryname);

	/* 512K for a line length seems reasonable */
	buf.max_line_size = 512 * 1024;

	pkg = load_pkg_for_entry(db, entryname, &filename, *likely_pkg);

	如果(pkg == NULL) {
		_alpm_log(db->handle, ALPM_LOG_DEBUG,
				"entry %s could not be loaded into %s sync database\n",
				entryname, db->treename);
		返回 -1;
	}

	如果(filename == NULL) {
		/* A file exists outside of a subdirectory. This isn't a read error, so return
		 * success and try to continue on. */
		_alpm_log(db->handle, ALPM_LOG_WARNING, _("unknown database file: %s\n"),
				entryname);
		返回 0;
	}

	如果(strcmp(filename, "desc") == 0 || strcmp(filename, "depends") == 0
			|| strcmp(filename, "files") == 0) {
		整数 ret;
		当((ret = _alpm_archive_fgets(archive, &buf)) == ARCHIVE_OK) {
			字符 *line = buf.line;
			如果(_alpm_strip_newline(line, buf.real_line_size) == 0) {
				/* length of stripped line was zero */
				继续;
			}

			如果(strcmp(line, "%NAME%") == 0) {
				READ_NEXT();
				如果(strcmp(line, pkg->name) != 0) {
					_alpm_log(db->handle, ALPM_LOG_ERROR, _("%s database is inconsistent: name "
								"mismatch on package %s\n"), db->treename, pkg->name);
				}
			} 否则 如果(strcmp(line, "%VERSION%") == 0) {
				READ_NEXT();
				如果(strcmp(line, pkg->version) != 0) {
					_alpm_log(db->handle, ALPM_LOG_ERROR, _("%s database is inconsistent: version "
								"mismatch on package %s\n"), db->treename, pkg->name);
				}
			} 否则 如果(strcmp(line, "%FILENAME%") == 0) {
				READ_AND_STORE(pkg->filename);
				如果(_alpm_validate_filename(db, pkg->name, pkg->filename) < 0) {
					返回 -1;
				}
			} 否则 如果(strcmp(line, "%BASE%") == 0) {
				READ_AND_STORE(pkg->base);
			} 否则 如果(strcmp(line, "%DESC%") == 0) {
				READ_AND_STORE(pkg->desc);
			} 否则 如果(strcmp(line, "%GROUPS%") == 0) {
				READ_AND_STORE_ALL(pkg->groups);
			} 否则 如果(strcmp(line, "%URL%") == 0) {
				READ_AND_STORE(pkg->url);
			} 否则 如果(strcmp(line, "%LICENSE%") == 0) {
				READ_AND_STORE_ALL(pkg->licenses);
			} 否则 如果(strcmp(line, "%ARCH%") == 0) {
				READ_AND_STORE(pkg->arch);
			} 否则 如果(strcmp(line, "%BUILDDATE%") == 0) {
				READ_NEXT();
				pkg->builddate = _alpm_parsedate(line);
			} 否则 如果(strcmp(line, "%PACKAGER%") == 0) {
				READ_AND_STORE(pkg->packager);
			} 否则 如果(strcmp(line, "%CSIZE%") == 0) {
				READ_NEXT();
				pkg->size = _alpm_strtoofft(line);
			} 否则 如果(strcmp(line, "%ISIZE%") == 0) {
				READ_NEXT();
				pkg->isize = _alpm_strtoofft(line);
			} 否则 如果(strcmp(line, "%MD5SUM%") == 0) {
				READ_AND_STORE(pkg->md5sum);
			} 否则 如果(strcmp(line, "%SHA256SUM%") == 0) {
				READ_AND_STORE(pkg->sha256sum);
			} 否则 如果(strcmp(line, "%PGPSIG%") == 0) {
				READ_AND_STORE(pkg->base64_sig);
			} 否则 如果(strcmp(line, "%REPLACES%") == 0) {
				READ_AND_SPLITDEP(pkg->replaces);
			} 否则 如果(strcmp(line, "%DEPENDS%") == 0) {
				READ_AND_SPLITDEP(pkg->depends);
			} 否则 如果(strcmp(line, "%OPTDEPENDS%") == 0) {
				READ_AND_SPLITDEP(pkg->optdepends);
			} 否则 如果(strcmp(line, "%MAKEDEPENDS%") == 0) {
				READ_AND_SPLITDEP(pkg->makedepends);
			} 否则 如果(strcmp(line, "%CHECKDEPENDS%") == 0) {
				READ_AND_SPLITDEP(pkg->checkdepends);
			} 否则 如果(strcmp(line, "%CONFLICTS%") == 0) {
				READ_AND_SPLITDEP(pkg->conflicts);
			} 否则 如果(strcmp(line, "%PROVIDES%") == 0) {
				READ_AND_SPLITDEP(pkg->provides);
			} 否则 如果(strcmp(line, "%FILES%") == 0) {
				/* TODO: this could lazy load if there is future demand */
				size_t files_count = 0, files_size = 0;
				alpm_file_t *files = NULL;

				当(1) {
					如果(_alpm_archive_fgets(archive, &buf) != ARCHIVE_OK) {
						跳转 error;
					}
					line = buf.line;
					如果(_alpm_strip_newline(line, buf.real_line_size) == 0) {
						中断;
					}

					如果(!_alpm_greedy_grow((空 **)&files, &files_size,
								(files_count ? (files_count + 1) * 大小(alpm_file_t) : 8 * 大小(alpm_file_t)))) {
						跳转 error;
					}
					STRDUP(files[files_count].name, line, 跳转 error);
					files_count++;
				}
				/* attempt to hand back any memory we don't need */
				如果(files_count > 0) {
					REALLOC(files, 大小(alpm_file_t) * files_count, (空)0);
				} 否则 {
					FREE(files);
				}
				pkg->files.count = files_count;
				pkg->files.files = files;
				_alpm_filelist_sort(&pkg->files);
			} 否则 如果(strcmp(line, "%DATA%") == 0) {
				alpm_list_t *i, *lines = NULL;
				READ_AND_STORE_ALL(lines);
				循环(i = lines; i; i = i->next) {
					alpm_pkg_xdata_t *pd = _alpm_pkg_parse_xdata(i->data);
					如果(pd == NULL || !alpm_list_append(&pkg->xdata, pd)) {
						_alpm_pkg_xdata_free(pd);
						FREELIST(lines);
						跳转 error;
					}
				}
				FREELIST(lines);
			} 否则 {
				_alpm_log(db->handle, ALPM_LOG_WARNING, _("%s: unknown key '%s' in local database\n"), pkg->name, line);
				alpm_list_t *lines = NULL;
				READ_AND_STORE_ALL(lines);
				FREELIST(lines);
			}
		}
		如果(ret != ARCHIVE_EOF) {
			跳转 error;
		}
		*likely_pkg = pkg;
	} 否则 {
		/* unknown database file */
		_alpm_log(db->handle, ALPM_LOG_DEBUG, "unknown database file: %s\n", filename);
	}

	返回 0;

error:
	_alpm_log(db->handle, ALPM_LOG_DEBUG, "error parsing database file: %s\n", filename);
	返回 -1;
}

结构体 db_operations sync_db_ops = {
	.validate         = sync_db_validate,
	.populate         = sync_db_populate,
	.unregister       = _alpm_db_unregister,
};

alpm_db_t *_alpm_db_register_sync(alpm_handle_t *handle, 常量 字符 *treename,
		整数 level)
{
	alpm_db_t *db;

	_alpm_log(handle, ALPM_LOG_DEBUG, "registering sync database '%s'\n", treename);

#ifndef HAVE_LIBGPGME
	如果(level != 0 && level != ALPM_SIG_USE_DEFAULT) {
		RET_ERR(handle, ALPM_ERR_MISSING_CAPABILITY_SIGNATURES, NULL);
	}
#endif

	db = _alpm_db_new(treename, 0);
	如果(db == NULL) {
		RET_ERR(handle, ALPM_ERR_DB_CREATE, NULL);
	}
	db->ops = &sync_db_ops;
	db->handle = handle;
	db->siglevel = level;

	sync_db_validate(db);

	handle->dbs_sync = alpm_list_add(handle->dbs_sync, db);
	返回 db;
}
