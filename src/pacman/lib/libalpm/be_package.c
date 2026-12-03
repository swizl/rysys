/*
 *  be_package.c : backend for packages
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
#include <string.h>
#include <errno.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <limits.h>

/* libarchive */
#include <archive.h>
#include <archive_entry.h>

/* libalpm */
#include "alpm_list.h"
#include "alpm.h"
#include "libarchive-compat.h"
#include "util.h"
#include "log.h"
#include "handle.h"
#include "package.h"
#include "deps.h"
#include "filelist.h"
#include "util.h"

结构体 package_changelog {
	结构体 archive *archive;
	整数 fd;
};

/**
 * Open a package changelog for reading. Similar to fopen in functionality,
 * except that the returned 'file stream' is from an archive.
 * @param pkg the package (file) to read the changelog
 * @return a 'file stream' to the package changelog
 */
静态 空 *_package_changelog_open(alpm_pkg_t *pkg)
{
	ASSERT(pkg != NULL, 返回 NULL);

	结构体 package_changelog *changelog;
	结构体 archive *archive;
	结构体 archive_entry *entry;
	常量 字符 *pkgfile = pkg->origin_data.file;
	结构体 stat buf;
	整数 fd;

	fd = _alpm_open_archive(pkg->handle, pkgfile, &buf,
			&archive, ALPM_ERR_PKG_OPEN);
	如果(fd < 0) {
		返回 NULL;
	}

	当(archive_read_next_header(archive, &entry) == ARCHIVE_OK) {
		常量 字符 *entry_name = archive_entry_pathname(entry);

		如果(strcmp(entry_name, ".CHANGELOG") == 0) {
			changelog = malloc(大小(结构体 package_changelog));
			如果(!changelog) {
				pkg->handle->pm_errno = ALPM_ERR_MEMORY;
				_alpm_archive_read_free(archive);
				close(fd);
				返回 NULL;
			}
			changelog->archive = archive;
			changelog->fd = fd;
			返回 changelog;
		}
	}
	/* we didn't find a changelog */
	_alpm_archive_read_free(archive);
	close(fd);
	errno = ENOENT;

	返回 NULL;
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
静态 size_t _package_changelog_read(空 *ptr, size_t size,
		常量 alpm_pkg_t UNUSED *pkg, 空 *fp)
{
	结构体 package_changelog *changelog = fp;
	ssize_t sret = archive_read_data(changelog->archive, ptr, size);
	/* Report error (negative values) */
	如果(sret < 0) {
		RET_ERR(pkg->handle, ALPM_ERR_LIBARCHIVE, 0);
	} 否则 {
		返回 (size_t)sret;
	}
}

/**
 * Close a package changelog for reading. Similar to fclose in functionality,
 * except that the 'file stream' is from an archive.
 * @param pkg the package (file) that the changelog was read from
 * @param fp a 'file stream' to the package changelog
 * @return whether closing the package changelog stream was successful
 */
静态 整数 _package_changelog_close(常量 alpm_pkg_t UNUSED *pkg, 空 *fp)
{
	整数 ret;
	结构体 package_changelog *changelog = fp;
	ret = _alpm_archive_read_free(changelog->archive);
	close(changelog->fd);
	free(changelog);
	返回 ret;
}

/** Package file operations struct accessor. We implement this as a method
 * because we want to reuse the majority of the default_pkg_ops struct and
 * add only a few operations of our own on top.
 */
静态 常量 结构体 pkg_operations *get_file_pkg_ops(空)
{
	静态 结构体 pkg_operations file_pkg_ops;
	静态 整数 file_pkg_ops_initialized = 0;
	如果(!file_pkg_ops_initialized) {
		file_pkg_ops = default_pkg_ops;
		file_pkg_ops.changelog_open  = _package_changelog_open;
		file_pkg_ops.changelog_read  = _package_changelog_read;
		file_pkg_ops.changelog_close = _package_changelog_close;
		file_pkg_ops_initialized = 1;
	}
	返回 &file_pkg_ops;
}

/**
 * Parses the package description file for a package into a alpm_pkg_t struct.
 * @param archive the archive to read from, pointed at the .PKGINFO entry
 * @param newpkg an empty alpm_pkg_t struct to fill with package info
 *
 * @return 0 on success, -1 on error
 */
静态 整数 parse_descfile(alpm_handle_t *handle, 结构体 archive *a, alpm_pkg_t *newpkg)
{
	字符 *ptr = NULL;
	字符 *key = NULL;
	整数 ret, linenum = 0;
	结构体 archive_read_buffer buf = {0};

	/* 512K for a line length seems reasonable */
	buf.max_line_size = 512 * 1024;

	/* loop until we reach EOF or other error */
	当((ret = _alpm_archive_fgets(a, &buf)) == ARCHIVE_OK) {
		size_t len = _alpm_strip_newline(buf.line, buf.real_line_size);

		linenum++;
		key = buf.line;
		如果(len == 0 || key[0] == '#') {
			继续;
		}
		/* line is always in this format: "key = value"
		 * we can be sure the " = " exists, so look for that */
		ptr = memchr(key, ' ', len);
		如果(!ptr || (size_t)(ptr - key + 2) > len || memcmp(ptr, " = ", 3) != 0) {
			_alpm_log(handle, ALPM_LOG_DEBUG,
					"%s: syntax error in description file line %d\n",
					newpkg->name ? newpkg->name : "error", linenum);
		} 否则 {
			/* NULL the end of the key portion, move ptr to start of value */
			*ptr = '\0';
			ptr += 3;
			如果(strcmp(key, "pkgname") == 0) {
				STRDUP(newpkg->name, ptr, 返回 -1);
				newpkg->name_hash = _alpm_hash_sdbm(newpkg->name);
			} 否则 如果(strcmp(key, "pkgbase") == 0) {
				STRDUP(newpkg->base, ptr, 返回 -1);
			} 否则 如果(strcmp(key, "pkgver") == 0) {
				STRDUP(newpkg->version, ptr, 返回 -1);
			} 否则 如果(strcmp(key, "basever") == 0) {
				/* not used atm */
			} 否则 如果(strcmp(key, "pkgdesc") == 0) {
				STRDUP(newpkg->desc, ptr, 返回 -1);
			} 否则 如果(strcmp(key, "group") == 0) {
				字符 *tmp = NULL;
				STRDUP(tmp, ptr, 返回 -1);
				newpkg->groups = alpm_list_add(newpkg->groups, tmp);
			} 否则 如果(strcmp(key, "url") == 0) {
				STRDUP(newpkg->url, ptr, 返回 -1);
			} 否则 如果(strcmp(key, "license") == 0) {
				字符 *tmp = NULL;
				STRDUP(tmp, ptr, 返回 -1);
				newpkg->licenses = alpm_list_add(newpkg->licenses, tmp);
			} 否则 如果(strcmp(key, "builddate") == 0) {
				newpkg->builddate = _alpm_parsedate(ptr);
			} 否则 如果(strcmp(key, "packager") == 0) {
				STRDUP(newpkg->packager, ptr, 返回 -1);
			} 否则 如果(strcmp(key, "arch") == 0) {
				STRDUP(newpkg->arch, ptr, 返回 -1);
			} 否则 如果(strcmp(key, "size") == 0) {
				/* size in the raw package is uncompressed (installed) size */
				newpkg->isize = _alpm_strtoofft(ptr);
			} 否则 如果(strcmp(key, "depend") == 0) {
				alpm_depend_t *dep = alpm_dep_from_string(ptr);
				newpkg->depends = alpm_list_add(newpkg->depends, dep);
			} 否则 如果(strcmp(key, "optdepend") == 0) {
				alpm_depend_t *optdep = alpm_dep_from_string(ptr);
				newpkg->optdepends = alpm_list_add(newpkg->optdepends, optdep);
			} 否则 如果(strcmp(key, "makedepend") == 0) {
				alpm_depend_t *makedep = alpm_dep_from_string(ptr);
				newpkg->makedepends = alpm_list_add(newpkg->makedepends, makedep);
			} 否则 如果(strcmp(key, "checkdepend") == 0) {
				alpm_depend_t *checkdep = alpm_dep_from_string(ptr);
				newpkg->checkdepends = alpm_list_add(newpkg->checkdepends, checkdep);
			} 否则 如果(strcmp(key, "conflict") == 0) {
				alpm_depend_t *conflict = alpm_dep_from_string(ptr);
				newpkg->conflicts = alpm_list_add(newpkg->conflicts, conflict);
			} 否则 如果(strcmp(key, "replaces") == 0) {
				alpm_depend_t *replace = alpm_dep_from_string(ptr);
				newpkg->replaces = alpm_list_add(newpkg->replaces, replace);
			} 否则 如果(strcmp(key, "provides") == 0) {
				alpm_depend_t *provide = alpm_dep_from_string(ptr);
				newpkg->provides = alpm_list_add(newpkg->provides, provide);
			} 否则 如果(strcmp(key, "backup") == 0) {
				alpm_backup_t *backup;
				CALLOC(backup, 1, 大小(alpm_backup_t), 返回 -1);
				STRDUP(backup->name, ptr, FREE(backup); 返回 -1);
				newpkg->backup = alpm_list_add(newpkg->backup, backup);
			} 否则 如果(strcmp(key, "xdata") == 0) {
				alpm_pkg_xdata_t *pd = _alpm_pkg_parse_xdata(ptr);
				如果(pd == NULL || !alpm_list_append(&newpkg->xdata, pd)) {
					_alpm_pkg_xdata_free(pd);
					返回 -1;
				}
			} 否则 {
				常量 字符 *pkgname = newpkg->name ? newpkg->name : "error";
				_alpm_log(handle, ALPM_LOG_WARNING, _("%s: unknown key '%s' in package description\n"), pkgname, key);
				_alpm_log(handle, ALPM_LOG_DEBUG, "%s: unknown key '%s' in description file line %d\n",
									pkgname, key, linenum);
			}
		}
	}
	如果(ret != ARCHIVE_EOF) {
		_alpm_log(handle, ALPM_LOG_DEBUG, "error parsing package descfile\n");
		返回 -1;
	}

	返回 0;
}

/**
 * Validate a package.
 * @param handle the context handle
 * @param pkgfile path to the package file
 * @param syncpkg package object to load verification data from (md5sum,
 * sha256sum, and/or base64 signature)
 * @param level the required level of signature verification
 * @param sigdata signature data from the package to pass back
 * @param validation successful validations performed on the package file
 * @return 0 if package is fully valid, -1 and pm_errno otherwise
 */
整数 _alpm_pkg_validate_internal(alpm_handle_t *handle,
		常量 字符 *pkgfile, alpm_pkg_t *syncpkg, 整数 level,
		alpm_siglist_t **sigdata, 整数 *validation)
{
	整数 has_sig;
	handle->pm_errno = ALPM_ERR_OK;

	如果(pkgfile == NULL || strlen(pkgfile) == 0) {
		RET_ERR(handle, ALPM_ERR_WRONG_ARGS, -1);
	}

	/* attempt to access the package file, ensure it exists */
	如果(_alpm_access(handle, NULL, pkgfile, R_OK) != 0) {
		如果(errno == ENOENT) {
			handle->pm_errno = ALPM_ERR_PKG_NOT_FOUND;
		} 否则 如果(errno == EACCES) {
			handle->pm_errno = ALPM_ERR_BADPERMS;
		} 否则 {
			handle->pm_errno = ALPM_ERR_PKG_OPEN;
		}
		返回 -1;
	}

	/* can we get away with skipping checksums? */
	has_sig = 0;
	如果(level & ALPM_SIG_PACKAGE) {
		如果(syncpkg && syncpkg->base64_sig) {
			has_sig = 1;
		} 否则 {
			字符 *sigpath = _alpm_sigpath(handle, pkgfile);
			如果(sigpath && !_alpm_access(handle, NULL, sigpath, R_OK)) {
				has_sig = 1;
			}
			free(sigpath);
		}
	}

	如果(syncpkg && (!has_sig || !syncpkg->base64_sig)) {
		如果(syncpkg->md5sum && !syncpkg->sha256sum) {
			_alpm_log(handle, ALPM_LOG_DEBUG, "md5sum: %s\n", syncpkg->md5sum);
			_alpm_log(handle, ALPM_LOG_DEBUG, "checking md5sum for %s\n", pkgfile);
			如果(_alpm_test_checksum(pkgfile, syncpkg->md5sum, ALPM_PKG_VALIDATION_MD5SUM) != 0) {
				RET_ERR(handle, ALPM_ERR_PKG_INVALID_CHECKSUM, -1);
			}
			如果(validation) {
				*validation |= ALPM_PKG_VALIDATION_MD5SUM;
			}
		}

		如果(syncpkg->sha256sum) {
			_alpm_log(handle, ALPM_LOG_DEBUG, "sha256sum: %s\n", syncpkg->sha256sum);
			_alpm_log(handle, ALPM_LOG_DEBUG, "checking sha256sum for %s\n", pkgfile);
			如果(_alpm_test_checksum(pkgfile, syncpkg->sha256sum, ALPM_PKG_VALIDATION_SHA256SUM) != 0) {
				RET_ERR(handle, ALPM_ERR_PKG_INVALID_CHECKSUM, -1);
			}
			如果(validation) {
				*validation |= ALPM_PKG_VALIDATION_SHA256SUM;
			}
		}
	}

	/* even if we don't have a sig, run the check code if level tells us to */
	如果(level & ALPM_SIG_PACKAGE) {
		常量 字符 *sig = syncpkg ? syncpkg->base64_sig : NULL;
		_alpm_log(handle, ALPM_LOG_DEBUG, "sig data: %s\n", sig ? sig : "<from .sig>");
		如果(!has_sig && !(level & ALPM_SIG_PACKAGE_OPTIONAL)) {
			handle->pm_errno = ALPM_ERR_PKG_MISSING_SIG;
			返回 -1;
		}
		如果(_alpm_check_pgp_helper(handle, pkgfile, sig,
					level & ALPM_SIG_PACKAGE_OPTIONAL, level & ALPM_SIG_PACKAGE_MARGINAL_OK,
					level & ALPM_SIG_PACKAGE_UNKNOWN_OK, sigdata)) {
			handle->pm_errno = ALPM_ERR_PKG_INVALID_SIG;
			返回 -1;
		}
		如果(validation && has_sig) {
			*validation |= ALPM_PKG_VALIDATION_SIGNATURE;
		}
	}

	如果(validation && !*validation) {
		*validation = ALPM_PKG_VALIDATION_NONE;
	}

	返回 0;
}

/**
 * Handle the existence of simple paths for _alpm_load_pkg_internal()
 * @param pkg package to change
 * @param path path to examine
 * @return 0 if path doesn't match any rule, 1 if it has been handled
 */
静态 整数 handle_simple_path(alpm_pkg_t *pkg, 常量 字符 *path)
{
	如果(strcmp(path, ".INSTALL") == 0) {
		pkg->scriptlet = 1;
		返回 1;
	} 否则 如果(*path == '.') {
		/* for now, ignore all files starting with '.' that haven't
		 * already been handled (for future possibilities) */
		返回 1;
	}

	返回 0;
}

/**
 * Add a file to the files list for pkg.
 *
 * @param pkg package to add the file to
 * @param files_size size of pkg->files.files
 * @param entry archive entry of the file to add to the list
 * @param path path of the file to be added
 * @return <0 on error, 0 on success
 */
静态 整数 add_entry_to_files_list(alpm_filelist_t *filelist,
		size_t *files_size, 结构体 archive_entry *entry, 常量 字符 *path)
{
	常量 size_t files_count = filelist->count;
	alpm_file_t *current_file;
	mode_t type;
	size_t pathlen;

	如果(!_alpm_greedy_grow((空 **)&filelist->files,
				files_size, (files_count + 1) * 大小(alpm_file_t))) {
		返回 -1;
	}

	type = archive_entry_filetype(entry);

	pathlen = strlen(path);

	current_file = filelist->files + files_count;

	/* mtree paths don't contain a tailing slash, those we get from
	 * the archive directly do (expensive way)
	 * Other code relies on it to detect directories so add it here.*/
	如果(type == AE_IFDIR && path[pathlen - 1] != '/') {
		/* 2 = 1 for / + 1 for \0 */
		字符 *newpath;
		MALLOC(newpath, pathlen + 2, 返回 -1);
		strcpy(newpath, path);
		newpath[pathlen] = '/';
		newpath[pathlen + 1] = '\0';
		current_file->name = newpath;
	} 否则 {
		STRDUP(current_file->name, path, 返回 -1);
	}
	current_file->size = archive_entry_size(entry);
	current_file->mode = archive_entry_mode(entry);
	filelist->count++;
	返回 0;
}

/**
 * Generate a new file list from an mtree file and add it to the package.
 * An existing file list will be free()d first.
 *
 * archive should point to an archive struct which is already at the
 * position of the mtree's header.
 *
 * @param handle
 * @param pkg package to add the file list to
 * @param archive archive containing the mtree
 * @return 0 on success, <0 on error
 */
静态 整数 build_filelist_from_mtree(alpm_handle_t *handle, alpm_pkg_t *pkg, 结构体 archive *archive)
{
	整数 ret = 0;
	size_t i;
	size_t mtree_maxsize = 0;
	size_t mtree_cursize = 0;
	size_t files_size = 0; /* we clean up the existing array so this is fine */
	字符 *mtree_data = NULL;
	结构体 archive *mtree;
	结构体 archive_entry *mtree_entry = NULL;
	alpm_filelist_t filelist = {0};

	_alpm_log(handle, ALPM_LOG_DEBUG,
			"found mtree for package %s, getting file list\n", pkg->filename);

	/* create a new archive to parse the mtree and load it from archive into memory */
	/* TODO: split this into a function */
	如果((mtree = archive_read_new()) == NULL) {
		GOTO_ERR(handle, ALPM_ERR_LIBARCHIVE, error);
	}

	_alpm_archive_read_support_filter_all(mtree);
	archive_read_support_format_mtree(mtree);

	/* TODO: split this into a function */
	当(1) {
		ssize_t size;

		如果(!_alpm_greedy_grow((空 **)&mtree_data, &mtree_maxsize, mtree_cursize + ALPM_BUFFER_SIZE)) {
			跳转 error;
		}

		size = archive_read_data(archive, mtree_data + mtree_cursize, ALPM_BUFFER_SIZE);

		如果(size < 0) {
			_alpm_log(handle, ALPM_LOG_DEBUG, _("error while reading package %s: %s\n"),
					pkg->filename, archive_error_string(archive));
			GOTO_ERR(handle, ALPM_ERR_LIBARCHIVE, error);
		}
		如果(size == 0) {
			中断;
		}

		mtree_cursize += size;
	}

	如果(archive_read_open_memory(mtree, mtree_data, mtree_cursize)) {
		_alpm_log(handle, ALPM_LOG_DEBUG,
				_("error while reading mtree of package %s: %s\n"),
				pkg->filename, archive_error_string(mtree));
		GOTO_ERR(handle, ALPM_ERR_LIBARCHIVE, error);
	}

	当((ret = archive_read_next_header(mtree, &mtree_entry)) == ARCHIVE_OK) {
		常量 字符 *path = archive_entry_pathname(mtree_entry);

		/* strip leading "./" from path entries */
		如果(path[0] == '.' && path[1] == '/') {
			path += 2;
		}

		如果(handle_simple_path(pkg, path)) {
			继续;
		}

		如果(add_entry_to_files_list(&filelist, &files_size, mtree_entry, path) < 0) {
			跳转 error;
		}
	}

	如果(ret != ARCHIVE_EOF && ret != ARCHIVE_OK) { /* An error occurred */
		_alpm_log(handle, ALPM_LOG_DEBUG, _("error while reading mtree of package %s: %s\n"),
				pkg->filename, archive_error_string(mtree));
		GOTO_ERR(handle, ALPM_ERR_LIBARCHIVE, error);
	}

	/* throw away any files we loaded directly from the archive */
	循环(i = 0; i < pkg->files.count; i++) {
		free(pkg->files.files[i].name);
	}
	free(pkg->files.files);

	/* copy over new filelist */
	memcpy(&pkg->files, &filelist, 大小(alpm_filelist_t));

	free(mtree_data);
	_alpm_archive_read_free(mtree);
	_alpm_log(handle, ALPM_LOG_DEBUG, "finished mtree reading for %s\n", pkg->filename);
	返回 0;
error:
	/* throw away any files we loaded from the mtree */
	循环(i = 0; i < filelist.count; i++) {
		free(filelist.files[i].name);
	}
	free(filelist.files);

	free(mtree_data);
	_alpm_archive_read_free(mtree);
	返回 -1;
}

/**
 * Load a package and create the corresponding alpm_pkg_t struct.
 * @param handle the context handle
 * @param pkgfile path to the package file
 * @param full whether to stop the load after metadata is read or continue
 * through the full archive
 */
alpm_pkg_t *_alpm_pkg_load_internal(alpm_handle_t *handle,
		常量 字符 *pkgfile, 整数 full)
{
	整数 ret, fd;
	整数 config = 0;
	整数 hit_mtree = 0;
	结构体 archive *archive;
	结构体 archive_entry *entry;
	alpm_pkg_t *newpkg;
	结构体 stat st;
	size_t files_size = 0;

	如果(pkgfile == NULL || strlen(pkgfile) == 0) {
		RET_ERR(handle, ALPM_ERR_WRONG_ARGS, NULL);
	}

	fd = _alpm_open_archive(handle, pkgfile, &st, &archive, ALPM_ERR_PKG_OPEN);
	如果(fd < 0) {
		如果(errno == ENOENT) {
			handle->pm_errno = ALPM_ERR_PKG_NOT_FOUND;
		} 否则 如果(errno == EACCES) {
			handle->pm_errno = ALPM_ERR_BADPERMS;
		} 否则 {
			handle->pm_errno = ALPM_ERR_PKG_OPEN;
		}
		返回 NULL;
	}

	newpkg = _alpm_pkg_new();
	如果(newpkg == NULL) {
		GOTO_ERR(handle, ALPM_ERR_MEMORY, error);
	}
	STRDUP(newpkg->filename, pkgfile, GOTO_ERR(handle, ALPM_ERR_MEMORY, error));
	newpkg->size = st.st_size;

	_alpm_log(handle, ALPM_LOG_DEBUG, "starting package load for %s\n", pkgfile);

	/* If full is false, only read through the archive until we find our needed
	 * metadata. If it is true, read through the entire archive, which serves
	 * as a verification of integrity and allows us to create the filelist. */
	当((ret = archive_read_next_header(archive, &entry)) == ARCHIVE_OK) {
		常量 字符 *entry_name = archive_entry_pathname(entry);

		如果(strcmp(entry_name, ".PKGINFO") == 0) {
			/* parse the info file */
			如果(parse_descfile(handle, archive, newpkg) != 0) {
				_alpm_log(handle, ALPM_LOG_ERROR, _("could not parse package description file in %s\n"),
						pkgfile);
				跳转 pkg_invalid;
			}
			如果(newpkg->name == NULL || strlen(newpkg->name) == 0) {
				_alpm_log(handle, ALPM_LOG_ERROR, _("missing package name in %s\n"), pkgfile);
				跳转 pkg_invalid;
			}
			如果(newpkg->version == NULL || strlen(newpkg->version) == 0) {
				_alpm_log(handle, ALPM_LOG_ERROR, _("missing package version in %s\n"), pkgfile);
				跳转 pkg_invalid;
			}
			如果(strchr(newpkg->version, '-') == NULL) {
				_alpm_log(handle, ALPM_LOG_ERROR, _("invalid package version in %s\n"), pkgfile);
				跳转 pkg_invalid;
			}
			config = 1;
			继续;
		} 否则 如果(full && strcmp(entry_name, ".MTREE") == 0) {
			/* building the file list: cheap way
			 * get the filelist from the mtree file rather than scanning
			 * the whole archive  */
			hit_mtree = build_filelist_from_mtree(handle, newpkg, archive) == 0;
			继续;
		} 否则 如果(handle_simple_path(newpkg, entry_name)) {
			继续;
		} 否则 如果(full && !hit_mtree) {
			/* building the file list: expensive way */
			如果(add_entry_to_files_list(&newpkg->files, &files_size, entry, entry_name) < 0) {
				跳转 error;
			}
		}

		如果(archive_read_data_skip(archive)) {
			_alpm_log(handle, ALPM_LOG_ERROR, _("error while reading package %s: %s\n"),
					pkgfile, archive_error_string(archive));
			GOTO_ERR(handle, ALPM_ERR_LIBARCHIVE, error);
		}

		/* if we are not doing a full read, see if we have all we need */
		如果((!full || hit_mtree) && config) {
			中断;
		}
	}

	如果(ret != ARCHIVE_EOF && ret != ARCHIVE_OK) { /* An error occurred */
		_alpm_log(handle, ALPM_LOG_ERROR, _("error while reading package %s: %s\n"),
				pkgfile, archive_error_string(archive));
		GOTO_ERR(handle, ALPM_ERR_LIBARCHIVE, error);
	}

	如果(!config) {
		_alpm_log(handle, ALPM_LOG_ERROR, _("missing package metadata in %s\n"), pkgfile);
		跳转 pkg_invalid;
	}

	/* internal fields for package struct */
	newpkg->origin = ALPM_PKG_FROM_FILE;
	STRDUP(newpkg->origin_data.file, pkgfile, 跳转 error);
	newpkg->ops = get_file_pkg_ops();
	newpkg->handle = handle;
	newpkg->infolevel = INFRQ_BASE | INFRQ_DESC | INFRQ_SCRIPTLET;
	newpkg->validation = ALPM_PKG_VALIDATION_NONE;

	如果(full) {
		如果(newpkg->files.files) {
			/* attempt to hand back any memory we don't need */
			REALLOC(newpkg->files.files, 大小(alpm_file_t) * newpkg->files.count, (空)0);
			/* "checking for conflicts" requires a sorted list, ensure that here */
			_alpm_log(handle, ALPM_LOG_DEBUG,
					"sorting package filelist for %s\n", pkgfile);

			_alpm_filelist_sort(&newpkg->files);
		}
		newpkg->infolevel |= INFRQ_FILES;
	}

	如果(_alpm_pkg_check_meta(newpkg) != 0) {
		跳转 pkg_invalid;
	}

	_alpm_archive_read_free(archive);
	close(fd);
	返回 newpkg;

pkg_invalid:
	handle->pm_errno = ALPM_ERR_PKG_INVALID;
error:
	_alpm_pkg_free(newpkg);
	_alpm_archive_read_free(archive);
	close(fd);

	返回 NULL;
}

/* adopted limit from repo-add */
#define MAX_SIGFILE_SIZE 16384

静态 整数 read_sigfile(常量 字符 *sigpath, 无符号 字符 **sig)
{
	结构体 stat st;
	FILE *fp;

	如果((fp = fopen(sigpath, "rb")) == NULL) {
		返回 -1;
	}

	如果(fstat(fileno(fp), &st) != 0 || st.st_size > MAX_SIGFILE_SIZE) {
		fclose(fp);
		返回 -1;
	}

	MALLOC(*sig, st.st_size, fclose(fp); 返回 -1);

	如果(fread(*sig, st.st_size, 1, fp) != 1) {
		free(*sig);
		fclose(fp);
		返回 -1;
	}

	fclose(fp);
	返回 st.st_size;
}

整数 SYMEXPORT alpm_pkg_load(alpm_handle_t *handle, 常量 字符 *filename, 整数 full,
		整数 level, alpm_pkg_t **pkg)
{
	整数 validation = 0;
	字符 *sigpath;
	alpm_pkg_t *pkg_temp;

	CHECK_HANDLE(handle, 返回 -1);
	ASSERT(pkg != NULL, RET_ERR(handle, ALPM_ERR_WRONG_ARGS, -1));

	sigpath = _alpm_sigpath(handle, filename);
	如果(sigpath && !_alpm_access(handle, NULL, sigpath, R_OK)) {
		如果(level & ALPM_SIG_PACKAGE) {
			alpm_list_t *keys = NULL;
			整数 fail = 0;
			无符号 字符 *sig = NULL;
			整数 len = read_sigfile(sigpath, &sig);

			如果(len == -1) {
				_alpm_log(handle, ALPM_LOG_ERROR,
					_("failed to read signature file: %s\n"), sigpath);
				free(sigpath);
				返回 -1;
			}

			如果(alpm_extract_keyid(handle, filename, sig, len, &keys) == 0) {
				alpm_list_t *k;
				循环(k = keys; k; k = k->next) {
					字符 *key = k->data;
					如果(_alpm_key_in_keychain(handle, key) == 0) {
						pkg_temp = _alpm_pkg_load_internal(handle, filename, full);
						如果(_alpm_key_import(handle, NULL, key) == -1) {
							fail = 1;
						}
						_alpm_pkg_free(pkg_temp);
					}
				}
				FREELIST(keys);
			}

			free(sig);

			如果(fail) {
				_alpm_log(handle, ALPM_LOG_ERROR, _("required key missing from keyring\n"));
				free(sigpath);
				返回 -1;
			}
		}
	}
	free(sigpath);

	如果(_alpm_pkg_validate_internal(handle, filename, NULL, level, NULL,
				&validation) == -1) {
		/* pm_errno is set by pkg_validate */
		返回 -1;
	}
	*pkg = _alpm_pkg_load_internal(handle, filename, full);
	如果(*pkg == NULL) {
		/* pm_errno is set by pkg_load */
		返回 -1;
	}
	(*pkg)->validation = validation;

	返回 0;
}
