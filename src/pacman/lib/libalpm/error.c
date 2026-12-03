/*
 *  error.c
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

#ifdef HAVE_LIBCURL
#include <curl/curl.h>
#endif

/* libalpm */
#include "util.h"
#include "alpm.h"
#include "handle.h"

alpm_errno_t SYMEXPORT alpm_errno(alpm_handle_t *handle)
{
	返回 handle->pm_errno;
}

常量 字符 SYMEXPORT *alpm_strerror(alpm_errno_t err)
{
	开关(err) {
		/* System */
		情况 ALPM_ERR_MEMORY:
			返回 _("out of memory!");
		情况 ALPM_ERR_SYSTEM:
			返回 _("unexpected system error");
		情况 ALPM_ERR_BADPERMS:
			返回 _("permission denied");
		情况 ALPM_ERR_NOT_A_FILE:
			返回 _("could not find or read file");
		情况 ALPM_ERR_NOT_A_DIR:
			返回 _("could not find or read directory");
		情况 ALPM_ERR_WRONG_ARGS:
			返回 _("wrong or NULL argument passed");
		情况 ALPM_ERR_DISK_SPACE:
			返回 _("not enough free disk space");
		/* Interface */
		情况 ALPM_ERR_HANDLE_NULL:
			返回 _("library not initialized");
		情况 ALPM_ERR_HANDLE_NOT_NULL:
			返回 _("library already initialized");
		情况 ALPM_ERR_HANDLE_LOCK:
			返回 _("unable to lock database");
		/* Databases */
		情况 ALPM_ERR_DB_OPEN:
			返回 _("could not open database");
		情况 ALPM_ERR_DB_CREATE:
			返回 _("could not create database");
		情况 ALPM_ERR_DB_NULL:
			返回 _("database not initialized");
		情况 ALPM_ERR_DB_NOT_NULL:
			返回 _("database already registered");
		情况 ALPM_ERR_DB_NOT_FOUND:
			返回 _("could not find database");
		情况 ALPM_ERR_DB_INVALID:
			返回 _("invalid or corrupted database");
		情况 ALPM_ERR_DB_INVALID_SIG:
			返回 _("invalid or corrupted database (PGP signature)");
		情况 ALPM_ERR_DB_VERSION:
			返回 _("database is incorrect version");
		情况 ALPM_ERR_DB_WRITE:
			返回 _("could not update database");
		情况 ALPM_ERR_DB_REMOVE:
			返回 _("could not remove database entry");
		/* Servers */
		情况 ALPM_ERR_SERVER_BAD_URL:
			返回 _("invalid url for server");
		情况 ALPM_ERR_SERVER_NONE:
			返回 _("no servers configured for repository");
		/* Transactions */
		情况 ALPM_ERR_TRANS_NOT_NULL:
			返回 _("transaction already initialized");
		情况 ALPM_ERR_TRANS_NULL:
			返回 _("transaction not initialized");
		情况 ALPM_ERR_TRANS_DUP_TARGET:
			返回 _("duplicate target");
		情况 ALPM_ERR_TRANS_DUP_FILENAME:
			返回 _("duplicate filename");
		情况 ALPM_ERR_TRANS_NOT_INITIALIZED:
			返回 _("transaction not initialized");
		情况 ALPM_ERR_TRANS_NOT_PREPARED:
			返回 _("transaction not prepared");
		情况 ALPM_ERR_TRANS_ABORT:
			返回 _("transaction aborted");
		情况 ALPM_ERR_TRANS_TYPE:
			返回 _("operation not compatible with the transaction type");
		情况 ALPM_ERR_TRANS_NOT_LOCKED:
			返回 _("transaction commit attempt when database is not locked");
		情况 ALPM_ERR_TRANS_HOOK_FAILED:
			返回 _("failed to run transaction hooks");
		/* Packages */
		情况 ALPM_ERR_PKG_NOT_FOUND:
			返回 _("could not find or read package");
		情况 ALPM_ERR_PKG_IGNORED:
			返回 _("operation cancelled due to ignorepkg");
		情况 ALPM_ERR_PKG_INVALID:
			返回 _("invalid or corrupted package");
		情况 ALPM_ERR_PKG_INVALID_CHECKSUM:
			返回 _("invalid or corrupted package (checksum)");
		情况 ALPM_ERR_PKG_INVALID_SIG:
			返回 _("invalid or corrupted package (PGP signature)");
		情况 ALPM_ERR_PKG_MISSING_SIG:
			返回 _("package missing required signature");
		情况 ALPM_ERR_PKG_OPEN:
			返回 _("cannot open package file");
		情况 ALPM_ERR_PKG_CANT_REMOVE:
			返回 _("cannot remove all files for package");
		情况 ALPM_ERR_PKG_INVALID_NAME:
			返回 _("package filename is not valid");
		情况 ALPM_ERR_PKG_INVALID_ARCH:
			返回 _("package architecture is not valid");
		/* Signatures */
		情况 ALPM_ERR_SIG_MISSING:
			返回 _("missing PGP signature");
		情况 ALPM_ERR_SIG_INVALID:
			返回 _("invalid PGP signature");
		/* Dependencies */
		情况 ALPM_ERR_UNSATISFIED_DEPS:
			返回 _("could not satisfy dependencies");
		情况 ALPM_ERR_CONFLICTING_DEPS:
			返回 _("conflicting dependencies");
		情况 ALPM_ERR_FILE_CONFLICTS:
			返回 _("conflicting files");
		/* Miscellaenous */
		情况 ALPM_ERR_RETRIEVE:
			返回 _("failed to retrieve some files");
		情况 ALPM_ERR_INVALID_REGEX:
			返回 _("invalid regular expression");
		/* Errors from external libraries- our own wrapper error */
		情况 ALPM_ERR_LIBARCHIVE:
			/* it would be nice to use archive_error_string() here, but that
			 * requires the archive struct, so we can't. Just use a generic
			 * error string instead. */
			返回 _("libarchive error");
		情况 ALPM_ERR_LIBCURL:
			返回 _("download library error");
		情况 ALPM_ERR_GPGME:
			返回 _("gpgme error");
		情况 ALPM_ERR_EXTERNAL_DOWNLOAD:
			返回 _("error invoking external downloader");
		/* Missing compile-time features */
		情况 ALPM_ERR_MISSING_CAPABILITY_SIGNATURES:
				返回 _("compiled without signature support");
		/* Unknown error! */
		默认:
			返回 _("unexpected error");
	}
}
