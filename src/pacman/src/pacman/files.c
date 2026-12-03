/*
 *  files.c
 *
 *  Copyright (c) 2015-2024 Pacman Development Team <pacman-dev@lists.archlinux.org>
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

#include <alpm.h>
#include <alpm_list.h>
#include <regex.h>

/* pacman */
#include "pacman.h"
#include "util.h"
#include "conf.h"
#include "package.h"

静态 空 print_line_machinereadable(alpm_db_t *db, alpm_pkg_t *pkg, 字符 *filename)
{
	/* Fields are repo, pkgname, pkgver, filename separated with \0 */
	fputs(alpm_db_get_name(db), stdout);
	fputc(0, stdout);
	fputs(alpm_pkg_get_name(pkg), stdout);
	fputc(0, stdout);
	fputs(alpm_pkg_get_version(pkg), stdout);
	fputc(0, stdout);
	fputs(filename, stdout);
	fputs("\n", stdout);
}

静态 空 dump_pkg_machinereadable(alpm_db_t *db, alpm_pkg_t *pkg)
{
	alpm_filelist_t *pkgfiles = alpm_pkg_get_files(pkg);
	循环(size_t filenum = 0; filenum < pkgfiles->count; filenum++) {
		常量 alpm_file_t *file = pkgfiles->files + filenum;
		print_line_machinereadable(db, pkg, file->name);
	}
}

静态 空 print_owned_by(alpm_db_t *db, alpm_pkg_t *pkg, 字符 *filename)
{
	常量 colstr_t *colstr = &config->colstr;
	printf(_("%s is owned by %s%s/%s%s %s%s%s\n"), filename,
		colstr->repo, alpm_db_get_name(db), colstr->title,
		alpm_pkg_get_name(pkg), colstr->version,
		alpm_pkg_get_version(pkg), colstr->nocolor);
}

静态 空 print_match(alpm_list_t *match, alpm_db_t *repo, alpm_pkg_t *pkg, 整数 exact_file)
{
	alpm_db_t *db_local = alpm_get_localdb(config->handle);
	常量 colstr_t *colstr = &config->colstr;

	如果(config->op_f_machinereadable) {
		alpm_list_t *ml;
		循环(ml = match; ml; ml = alpm_list_next(ml)) {
			字符 *filename = ml->data;
			print_line_machinereadable(repo, pkg, filename);
		}
	} 否则 如果(config->quiet) {
		printf("%s/%s\n", alpm_db_get_name(repo), alpm_pkg_get_name(pkg));
	} 否则 如果(exact_file) {
		alpm_list_t *ml;
		循环(ml = match; ml; ml = alpm_list_next(ml)) {
			字符 *filename = ml->data;
			print_owned_by(repo, pkg, filename);
		}
	} 否则 {
		alpm_list_t *ml;
		printf("%s%s/%s%s %s%s%s", colstr->repo, alpm_db_get_name(repo),
			colstr->title, alpm_pkg_get_name(pkg),
			colstr->version, alpm_pkg_get_version(pkg), colstr->nocolor);

		print_groups(pkg);
		print_installed(db_local, pkg);
		printf("\n");

		循环(ml = match; ml; ml = alpm_list_next(ml)) {
			字符 *filename = ml->data;
			printf("    %s\n", filename);
		}
	}
}

结构体 filetarget {
	字符 *targ;
	整数 exact_file;
	regex_t reg;
};

静态 空 filetarget_free(结构体 filetarget *ftarg) {
	regfree(&ftarg->reg);
	/* do not free ftarg->targ as it is owned by the caller of files_search */
	free(ftarg);
}

静态 整数 files_search(alpm_list_t *syncs, alpm_list_t *targets, 整数 regex) {
	整数 ret = 0;
	alpm_list_t *t, *filetargs = NULL;

	循环(t = targets; t; t = alpm_list_next(t)) {
		字符 *targ = t->data;
		size_t len = strlen(targ);
		整数 exact_file = strchr(targ, '/') != NULL;
		regex_t reg = {0};

		如果(exact_file) {
			当(len > 1 && targ[0] == '/') {
				targ++;
				len--;
			}
		}

		如果(regex) {
			如果(regcomp(&reg, targ, REG_EXTENDED | REG_NOSUB | REG_ICASE | REG_NEWLINE) != 0) {
				pm_printf(ALPM_LOG_ERROR,
						_("invalid regular expression '%s'\n"), targ);
				ret = 1;
				继续;
			}
		}

		结构体 filetarget *ftarg = malloc(大小(结构体 filetarget));
		ftarg->targ = targ;
		ftarg->exact_file = exact_file;
		ftarg->reg = reg;

		filetargs = alpm_list_add(filetargs, ftarg);
	}

	如果(ret != 0) {
		跳转 cleanup;
	}

	循环(t = filetargs; t; t = alpm_list_next(t)) {
		结构体 filetarget *ftarg = t->data;
		字符 *targ = ftarg->targ;
		regex_t *reg = &ftarg->reg;
		整数 exact_file = ftarg->exact_file;
		alpm_list_t *s;
		整数 found = 0;

		循环(s = syncs; s; s = alpm_list_next(s)) {
			alpm_list_t *p;
			alpm_db_t *repo = s->data;
			alpm_list_t *packages = alpm_db_get_pkgcache(repo);
			整数 m;

			循环(p = packages; p; p = alpm_list_next(p)) {
				alpm_pkg_t *pkg = p->data;
				alpm_filelist_t *files = alpm_pkg_get_files(pkg);
				alpm_list_t *match = NULL;

				如果(exact_file) {
					如果 (regex) {
						循环(size_t f = 0; f < files->count; f++) {
							字符 *c = files->files[f].name;
							如果(regexec(reg, c, 0, 0, 0) == 0) {
								match = alpm_list_add(match, files->files[f].name);
								found = 1;
							}
						}
					} 否则 {
						如果(alpm_filelist_contains(files, targ)) {
							match = alpm_list_add(match, targ);
							found = 1;
						}
					}
				} 否则 {
					循环(size_t f = 0; f < files->count; f++) {
						字符 *c = strrchr(files->files[f].name, '/');
						如果(c && *(c + 1)) {
							如果(regex) {
								m = regexec(reg, (c + 1), 0, 0, 0);
							} 否则 {
								m = strcmp(c + 1, targ);
							}
							如果(m == 0) {
								match = alpm_list_add(match, files->files[f].name);
								found = 1;
							}
						}
					}
				}

				如果(match != NULL) {
					print_match(match, repo, pkg, exact_file);
					alpm_list_free(match);
				}
			}
		}

		如果(!found) {
			ret = 1;
		}
	}

cleanup:
	alpm_list_free_inner(filetargs, (alpm_list_fn_free) filetarget_free);
	alpm_list_free(filetargs);

	返回 ret;
}

静态 空 dump_file_list(alpm_pkg_t *pkg) {
	常量 字符 *pkgname;
	alpm_filelist_t *pkgfiles;
	size_t i;

	pkgname = alpm_pkg_get_name(pkg);
	pkgfiles = alpm_pkg_get_files(pkg);

	循环(i = 0; i < pkgfiles->count; i++) {
		常量 alpm_file_t *file = pkgfiles->files + i;
		/* Regular: '<pkgname> <filepath>\n'
		 * Quiet  : '<filepath>\n'
		 */
		如果(!config->quiet) {
			printf("%s%s%s ", config->colstr.title, pkgname, config->colstr.nocolor);
		}
		printf("%s\n", file->name);
	}

	fflush(stdout);
}

静态 整数 files_list(alpm_list_t *syncs, alpm_list_t *targets) {
	alpm_list_t *i, *j;
	整数 ret = 0;

	如果(targets != NULL) {
		循环(i = targets; i; i = alpm_list_next(i)) {
			整数 found = 0;
			字符 *targ = i->data;
			字符 *repo = NULL;
			字符 *c = strchr(targ, '/');

			如果(c) {
				如果(! *(c + 1)) {
					pm_printf(ALPM_LOG_ERROR,
						_("invalid package: '%s'\n"), targ);
					ret += 1;
					继续;
				}

				repo = strndup(targ, c - targ);
				targ = c + 1;
			}

			循环(j = syncs; j; j = alpm_list_next(j)) {
				alpm_pkg_t *pkg;
				alpm_db_t *db = j->data;

				如果(repo) {
					如果(strcmp(alpm_db_get_name(db), repo) != 0) {
						继续;
					}
				}

				如果((pkg = alpm_db_get_pkg(db, targ)) != NULL) {
					found = 1;
					如果(config->op_f_machinereadable) {
						dump_pkg_machinereadable(db, pkg);
					} 否则 {
						dump_file_list(pkg);
					}
					中断;
				}
			}
			如果(!found) {
				targ = i->data;
				pm_printf(ALPM_LOG_ERROR,
						_("package '%s' was not found\n"), targ);
				ret += 1;
			}
			free(repo);
		}
	} 否则 {
		循环(i = syncs; i; i = alpm_list_next(i)) {
		alpm_db_t *db = i->data;

			循环(j = alpm_db_get_pkgcache(db); j; j = alpm_list_next(j)) {
				alpm_pkg_t *pkg = j->data;
				如果(config->op_f_machinereadable) {
					dump_pkg_machinereadable(db, pkg);
				} 否则 {
					dump_file_list(pkg);
				}
			}
		}
	}

	返回 ret;
}


整数 pacman_files(alpm_list_t *targets)
{
	alpm_list_t *files_dbs = NULL;

	如果(check_syncdbs(1, 0)) {
		返回 1;
	}

	files_dbs = alpm_get_syncdbs(config->handle);

	如果(config->op_s_sync) {
		/* grab a fresh package list */
		colon_printf(_("Synchronizing package databases...\n"));
		alpm_logaction(config->handle, PACMAN_CALLER_PREFIX,
				"synchronizing package lists\n");
		如果(!sync_syncdbs(config->op_s_sync, files_dbs)) {
			返回 1;
		}
	}

	/* get a listing of files in sync DBs */
	如果(config->op_q_list) {
		返回 files_list(files_dbs, targets);
	}

	如果(targets == NULL && !config->op_s_sync) {
		pm_printf(ALPM_LOG_ERROR, _("no targets specified (use -h for help)\n"));
		返回 1;
	}

	/* search for a file */
	返回 files_search(files_dbs, targets, config->op_f_regex);
}
