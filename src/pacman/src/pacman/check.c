/*
 *  check.c
 *
 *  Copyright (c) 2012-2024 Pacman Development Team <pacman-dev@lists.archlinux.org>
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
#include <string.h>
#include <errno.h>

/* pacman */
#include "check.h"
#include "conf.h"
#include "util.h"

静态 整数 check_file_exists(常量 字符 *pkgname, 字符 *filepath, size_t rootlen,
		结构体 stat *st)
{
	/* use lstat to prevent errors from symlinks */
	如果(llstat(filepath, st) != 0) {
		如果(alpm_option_match_noextract(config->handle, filepath + rootlen) == 0) {
			/* NoExtract */
			返回 -1;
		} 否则 {
			如果(config->quiet) {
				printf("%s %s\n", pkgname, filepath);
			} 否则 {
				pm_printf(ALPM_LOG_WARNING, "%s: %s (%s)\n",
						pkgname, filepath, strerror(errno));
			}
			返回 1;
		}
	}

	返回 0;
}

静态 整数 check_file_type(常量 字符 *pkgname, 常量 字符 *filepath,
		结构体 stat *st, 结构体 archive_entry *entry)
{
	mode_t archive_type = archive_entry_filetype(entry);
	mode_t file_type = st->st_mode;

	如果((archive_type == AE_IFREG && !S_ISREG(file_type)) ||
			(archive_type == AE_IFDIR && !S_ISDIR(file_type)) ||
			(archive_type == AE_IFLNK && !S_ISLNK(file_type))) {
		如果(config->quiet) {
			printf("%s %s\n", pkgname, filepath);
		} 否则 {
			pm_printf(ALPM_LOG_WARNING, _("%s: %s (File type mismatch)\n"),
					pkgname, filepath);
		}
		返回 1;
	}

	返回 0;
}

静态 整数 check_file_permissions(常量 字符 *pkgname, 常量 字符 *filepath,
		结构体 stat *st, 结构体 archive_entry *entry)
{
	整数 errors = 0;
	mode_t fsmode;

	/* uid */
	如果(st->st_uid != archive_entry_uid(entry)) {
		errors++;
		如果(!config->quiet) {
			pm_printf(ALPM_LOG_WARNING, _("%s: %s (UID mismatch)\n"),
					pkgname, filepath);
		}
	}

	/* gid */
	如果(st->st_gid != archive_entry_gid(entry)) {
		errors++;
		如果(!config->quiet) {
			pm_printf(ALPM_LOG_WARNING, _("%s: %s (GID mismatch)\n"),
					pkgname, filepath);
		}
	}

	/* mode */
	fsmode = st->st_mode & (S_ISUID | S_ISGID | S_ISVTX | S_IRWXU | S_IRWXG | S_IRWXO);
	如果(fsmode != (~AE_IFMT & archive_entry_mode(entry))) {
		errors++;
		如果(!config->quiet) {
			pm_printf(ALPM_LOG_WARNING, _("%s: %s (Permissions mismatch)\n"),
					pkgname, filepath);
		}
	}

	返回 (errors != 0 ? 1 : 0);
}

静态 整数 check_file_time(常量 字符 *pkgname, 常量 字符 *filepath,
		结构体 stat *st, 结构体 archive_entry *entry, 整数 backup)
{
	如果(st->st_mtime != archive_entry_mtime(entry)) {
		如果(backup) {
			如果(!config->quiet) {
				printf("%s%s%s: ", config->colstr.title, _("backup file"),
						config->colstr.nocolor);
				printf(_("%s: %s (Modification time mismatch)\n"),
						pkgname, filepath);
			}
			返回 0;
		}
		如果(!config->quiet) {
			pm_printf(ALPM_LOG_WARNING, _("%s: %s (Modification time mismatch)\n"),
					pkgname, filepath);
		}
		返回 1;
	}

	返回 0;
}

静态 整数 check_file_link(常量 字符 *pkgname, 常量 字符 *filepath,
		结构体 stat *st, 结构体 archive_entry *entry)
{
	size_t length = st->st_size + 1;
	字符 link[length];

	如果(readlink(filepath, link, length) != st->st_size) {
		/* this should not happen */
		pm_printf(ALPM_LOG_ERROR, _("unable to read symlink contents: %s\n"), filepath);
		返回 1;
	}
	link[length - 1] = '\0';

	如果(strcmp(link, archive_entry_symlink(entry)) != 0) {
		如果(!config->quiet) {
			pm_printf(ALPM_LOG_WARNING, _("%s: %s (Symlink path mismatch)\n"),
					pkgname, filepath);
		}
		返回 1;
	}

	返回 0;
}

静态 整数 check_file_size(常量 字符 *pkgname, 常量 字符 *filepath,
		结构体 stat *st, 结构体 archive_entry *entry, 整数 backup)
{
	如果(st->st_size != archive_entry_size(entry)) {
		如果(backup) {
			如果(!config->quiet) {
				printf("%s%s%s: ", config->colstr.title, _("backup file"),
						config->colstr.nocolor);
				printf(_("%s: %s (Size mismatch)\n"),
						pkgname, filepath);
			}
			返回 0;
		}
		如果(!config->quiet) {
			pm_printf(ALPM_LOG_WARNING, _("%s: %s (Size mismatch)\n"),
					pkgname, filepath);
		}
		返回 1;
	}

	返回 0;
}

#if ARCHIVE_VERSION_NUMBER >= 3005000
静态 整数 check_file_cksum(常量 字符 *pkgname, 常量 字符 *filepath,
		整数 backup, 常量 字符 *cksum_name, 常量 字符 *cksum_calc, 常量 字符 *cksum_mtree)
{
	如果(!cksum_calc) {
		如果(!config->quiet) {
			pm_printf(ALPM_LOG_WARNING, _("%s: %s (failed to calculate %s checksum)\n"),
					pkgname, filepath, cksum_name);
		}
		返回 1;
	}

	如果(!cksum_mtree) {
		如果(!config->quiet) {
			pm_printf(ALPM_LOG_WARNING, _("%s: %s (%s checksum information not available)\n"),
					pkgname, filepath, cksum_name);
		}
		返回 1;
	}

	如果(strcmp(cksum_calc, cksum_mtree) != 0) {
		如果(backup) {
			如果(!config->quiet) {
				printf("%s%s%s: ", config->colstr.title, _("backup file"),
						config->colstr.nocolor);
				printf(_("%s: %s (%s checksum mismatch)\n"),
						pkgname, filepath, cksum_name);
			}
			返回 0;
		}
		如果(!config->quiet) {
			pm_printf(ALPM_LOG_WARNING, _("%s: %s (%s checksum mismatch)\n"),
					pkgname, filepath, cksum_name);
		}
		返回 1;
	}

	返回 0;
}
#endif

静态 整数 check_file_sha256sum(常量 字符 *pkgname, 常量 字符 *filepath,
		结构体 archive_entry *entry, 整数 backup)
{
	整数 errors = 0;
#if ARCHIVE_VERSION_NUMBER >= 3005000
	字符 *cksum_calc = alpm_compute_sha256sum(filepath);
	字符 *cksum_mtree = hex_representation(archive_entry_digest(entry,
													ARCHIVE_ENTRY_DIGEST_SHA256), 32);
	errors = check_file_cksum(pkgname, filepath, backup, "SHA256", cksum_calc,
									cksum_mtree);
	free(cksum_mtree);
	free(cksum_calc);
#endif
	返回 (errors != 0 ? 1 : 0);
}

/* Loop through the files of the package to check if they exist. */
整数 check_pkg_fast(alpm_pkg_t *pkg)
{
	常量 字符 *root, *pkgname;
	size_t errors = 0;
	size_t rootlen;
	字符 filepath[PATH_MAX];
	alpm_filelist_t *filelist;
	size_t i;

	root = alpm_option_get_root(config->handle);
	rootlen = strlen(root);
	如果(rootlen + 1 > PATH_MAX) {
		/* we are in trouble here */
		pm_printf(ALPM_LOG_ERROR, _("path too long: %s%s\n"), root, "");
		返回 1;
	}
	strcpy(filepath, root);

	pkgname = alpm_pkg_get_name(pkg);
	filelist = alpm_pkg_get_files(pkg);
	循环(i = 0; i < filelist->count; i++) {
		常量 alpm_file_t *file = filelist->files + i;
		结构体 stat st;
		整数 exists;
		常量 字符 *path = file->name;
		size_t plen = strlen(path);

		如果(rootlen + 1 + plen > PATH_MAX) {
			pm_printf(ALPM_LOG_WARNING, _("path too long: %s%s\n"), root, path);
			继续;
		}
		strcpy(filepath + rootlen, path);

		exists = check_file_exists(pkgname, filepath, rootlen, &st);
		如果(exists == 0) {
			整数 expect_dir = path[plen - 1] == '/' ? 1 : 0;
			整数 is_dir = S_ISDIR(st.st_mode) ? 1 : 0;
			如果(expect_dir != is_dir) {
				pm_printf(ALPM_LOG_WARNING, _("%s: %s (File type mismatch)\n"),
						pkgname, filepath);
				++errors;
			}
		} 否则 如果(exists == 1) {
			++errors;
		}
	}

	如果(!config->quiet) {
		printf(_n("%s: %jd total file, ", "%s: %jd total files, ",
					(无符号 长整型)filelist->count), pkgname, (intmax_t)filelist->count);
		printf(_n("%jd missing file\n", "%jd missing files\n",
					(无符号 长整型)errors), (intmax_t)errors);
	}

	返回 (errors != 0 ? 1 : 0);
}

/* Loop though files in a package and perform full file property checking. */
整数 check_pkg_full(alpm_pkg_t *pkg)
{
	常量 字符 *root, *pkgname;
	size_t errors = 0;
	size_t rootlen;
	结构体 archive *mtree;
	结构体 archive_entry *entry = NULL;
	size_t file_count = 0;
	常量 alpm_list_t *lp;

	root = alpm_option_get_root(config->handle);
	rootlen = strlen(root);
	如果(rootlen + 1 > PATH_MAX) {
		/* we are in trouble here */
		pm_printf(ALPM_LOG_ERROR, _("path too long: %s%s\n"), root, "");
		返回 1;
	}

	pkgname = alpm_pkg_get_name(pkg);
	mtree = alpm_pkg_mtree_open(pkg);
	如果(mtree == NULL) {
		/* TODO: check error to confirm failure due to no mtree file */
		如果(!config->quiet) {
			printf(_("%s: no mtree file\n"), pkgname);
		}
		返回 0;
	}

	当(alpm_pkg_mtree_next(pkg, mtree, &entry) == 0) {
		结构体 stat st;
		常量 字符 *path = archive_entry_pathname(entry);
		字符 filepath[PATH_MAX];
		整数 filepath_len;
		mode_t type;
		size_t file_errors = 0;
		整数 backup = 0;
		整数 exists;

		/* strip leading "./" from path entries */
		如果(path[0] == '.' && path[1] == '/') {
			path += 2;
		}

		如果(*path == '.') {
			常量 字符 *dbfile = NULL;

			如果(strcmp(path, ".INSTALL") == 0) {
				dbfile = "install";
			} 否则 如果(strcmp(path, ".CHANGELOG") == 0) {
				dbfile = "changelog";
			} 否则 {
				继续;
			}

			/* Do not append root directory as alpm_option_get_dbpath is already
			 * an absoute path */
			filepath_len = snprintf(filepath, PATH_MAX, "%slocal/%s-%s/%s",
					alpm_option_get_dbpath(config->handle),
					pkgname, alpm_pkg_get_version(pkg), dbfile);
			如果(filepath_len >= PATH_MAX) {
				pm_printf(ALPM_LOG_WARNING, _("path too long: %slocal/%s-%s/%s\n"),
						alpm_option_get_dbpath(config->handle),
						pkgname, alpm_pkg_get_version(pkg), dbfile);
				继续;
			}
		} 否则 {
			filepath_len = snprintf(filepath, PATH_MAX, "%s%s", root, path);
			如果(filepath_len >= PATH_MAX) {
				pm_printf(ALPM_LOG_WARNING, _("path too long: %s%s\n"), root, path);
				继续;
			}
		}

		file_count++;

		exists = check_file_exists(pkgname, filepath, rootlen, &st);
		如果(exists == 1) {
			errors++;
			继续;
		} 否则 如果(exists == -1) {
			/* NoExtract */
			继续;
		}

		type = archive_entry_filetype(entry);

		如果(type != AE_IFDIR && type != AE_IFREG && type != AE_IFLNK) {
			pm_printf(ALPM_LOG_WARNING, _("file type not recognized: %s%s\n"), root, path);
			继续;
		}

		如果(check_file_type(pkgname, filepath, &st, entry) == 1) {
			errors++;
			继续;
		}

		file_errors += check_file_permissions(pkgname, filepath, &st, entry);

		如果(type == AE_IFLNK) {
			file_errors += check_file_link(pkgname, filepath, &st, entry);
		}

		/* the following checks are expected to fail if a backup file has been
		   modified */
		循环(lp = alpm_pkg_get_backup(pkg); lp; lp = lp->next) {
			alpm_backup_t *bl = lp->data;

			如果(strcmp(path, bl->name) == 0) {
				backup = 1;
				中断;
			}
		}

		如果(type != AE_IFDIR) {
			/* file or symbolic link */
			file_errors += check_file_time(pkgname, filepath, &st, entry, backup);
		}

		如果(type == AE_IFREG) {
			file_errors += check_file_size(pkgname, filepath, &st, entry, backup);
			file_errors += check_file_sha256sum(pkgname, filepath, entry, backup);
		}

		如果(config->quiet && file_errors) {
			printf("%s %s\n", pkgname, filepath);
		}

		errors += (file_errors != 0 ? 1 : 0);
	}

	alpm_pkg_mtree_close(pkg, mtree);

	如果(!config->quiet) {
		printf(_n("%s: %jd total file, ", "%s: %jd total files, ",
					(无符号 长整型)file_count), pkgname, (intmax_t)file_count);
		printf(_n("%jd altered file\n", "%jd altered files\n",
					(无符号 长整型)errors), (intmax_t)errors);
	}

	返回 (errors != 0 ? 1 : 0);
}
