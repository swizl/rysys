/*
 *  callback.c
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

#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h> /* gettimeofday */
#include <sys/types.h> /* off_t */
#include <stdint.h> /* int64_t */
#include <time.h>
#include <unistd.h>
#include <wchar.h>
#include <limits.h> /* UINT_MAX */

#include <alpm.h>

/* pacman */
#include "pacman.h"
#include "callback.h"
#include "util.h"
#include "conf.h"

/* download progress bar */
静态 整数 total_enabled = 0;
静态 off_t list_total = 0.0;
静态 size_t list_total_pkgs = 0;
静态 结构体 pacman_progress_bar *totalbar;

/* delayed output during progress bar */
静态 整数 on_progress = 0;
静态 alpm_list_t *output = NULL;

/* update speed for the fill_progress based functions */
#define UPDATE_SPEED_MS 200

#if !defined(CLOCK_MONOTONIC_COARSE) && defined(CLOCK_MONOTONIC)
#define CLOCK_MONOTONIC_COARSE CLOCK_MONOTONIC
#endif

结构体 pacman_progress_bar {
	常量 字符 *filename;
	off_t xfered; /* Current amount of transferred data */
	off_t total_size;
	size_t downloaded;
	size_t howmany;
	uint64_t init_time; /* Time when this download started doing any progress */
	uint64_t sync_time; /* Last time we updated the bar info */
	off_t sync_xfered; /* Amount of transferred data at the `sync_time` timestamp. It can be
	                      smaller than `xfered` if we did not update bar UI for a while. */
	双精度 rate;
	无符号 整数 eta; /* ETA in seconds */
	bool completed; /* transfer is completed */
};

/* This datastruct represents the state of multiline progressbar UI */
结构体 pacman_multibar_ui {
	/* List of active downloads handled by multibar UI.
	 * Once the first download in the list is completed it is removed
	 * from this list and we never redraw it anymore.
	 * If the download is in this list, then the UI can redraw the progress bar or change
	 * the order of the bars (e.g. moving completed bars to the top of the list)
	 */
	alpm_list_t *active_downloads; /* List of type 'struct pacman_progress_bar' */

	/* Number of active download bars that multibar UI handles. */
	size_t active_downloads_num;

	/* Specifies whether a completed progress bar need to be reordered and moved
	 * to the top of the list.
	 */
	bool move_completed_up;

	/* Cursor position relative to the first active progress bar,
	 * e.g. 0 means the first active progress bar, active_downloads_num-1 means the last bar,
	 * active_downloads_num - is the line below all progress bars.
	 */
	整数 cursor_lineno;
};

结构体 pacman_multibar_ui multibar_ui = {0};

静态 整数 dload_progressbar_enabled(空);
静态 空 init_total_progressbar(空);
静态 空 update_bar_finalstats(结构体 pacman_progress_bar *bar);
静态 空 draw_pacman_progress_bar(结构体 pacman_progress_bar *bar);

空 multibar_move_completed_up(bool value) {
	multibar_ui.move_completed_up = value;
}

静态 int64_t get_time_ms(空)
{
#if defined(_POSIX_TIMERS) && (_POSIX_TIMERS > 0) && defined(CLOCK_MONOTONIC_COARSE)
	结构体 timespec ts = {0, 0};
	clock_gettime(CLOCK_MONOTONIC_COARSE, &ts);
	返回 (ts.tv_sec * 1000) + (ts.tv_nsec / 1000000);
#else
	/* darwin doesn't support clock_gettime, fallback to gettimeofday */
	结构体 timeval tv = {0, 0};
	gettimeofday(&tv, NULL);
	返回 (tv.tv_sec * 1000) + (tv.tv_usec / 1000);
#endif
}

/**
 * Silly little helper function, determines if the caller needs a visual update
 * since the last time this function was called.
 * This is made for the two progress bar functions, to prevent flicker.
 * @param first_call 1 on first call for initialization purposes, 0 otherwise
 * @return number of milliseconds since last call
 */
静态 int64_t get_update_timediff(整数 first_call)
{
	int64_t retval = 0;
	静态 int64_t last_time = 0;

	/* on first call, simply set the last time and return */
	如果(first_call) {
		last_time = get_time_ms();
	} 否则 {
		int64_t this_time = get_time_ms();
		retval = this_time - last_time;

		/* do not update last_time if interval was too short */
		如果(retval < 0 || retval >= UPDATE_SPEED_MS) {
			last_time = this_time;
		}
	}

	返回 retval;
}

/* refactored from cb_trans_progress */
静态 空 fill_progress(常量 整数 percent, 常量 整数 proglen)
{
	/* 8 = 1 space + 1 [ + 1 ] + 5 for percent */
	常量 整数 hashlen = proglen > 8 ? proglen - 8 : 0;
	常量 整数 hash = percent * hashlen / 100;
	整数 i;

	如果(hashlen > 0) {
		fputs(" [", stdout);
		循环(i = hashlen; i > 0; --i) {
			/* if special progress bar enabled */
			如果(config->chomp) {
				如果(i > hashlen - hash) {
					putchar('-');
				} 否则 如果(i == hashlen - hash) {
					如果(percent % 2 == 0) {
						fputs("\033[1;33mC\033[m", stdout);
					} 否则 {
						fputs("\033[1;33mc\033[m", stdout);
					}
				} 否则 如果(i % 3 == 0) {
					fputs("\033[0;37mo\033[m", stdout);
				} 否则 {
					fputs("\033[0;37m \033[m", stdout);
				}
			} /* else regular progress bar */
			否则 如果(i > hashlen - hash) {
				putchar('#');
			} 否则 {
				putchar('-');
			}
		}
		putchar(']');
	}
	/* print display percent after progress bar */
	/* 5 = 1 space + 3 digits + 1 % */
	如果(proglen >= 5) {
		printf(" %3d%%", percent);
	}

	putchar('\r');
	fflush(stdout);
}

静态 空 flush_output_list(空) {
	alpm_list_t *i = NULL;
	fflush(stdout);
	循环(i = output; i; i = i->next) {
		fputs((常量 字符 *)i->data, stderr);
	}
	fflush(stderr);
	FREELIST(output);
}

静态 整数 number_length(size_t n)
{
	整数 digits = 1;
	当((n /= 10)) {
		++digits;
	}

	返回 digits;
}

/* callback to handle messages/notifications from libalpm transactions */
空 cb_event(空 *ctx, alpm_event_t *event)
{
	(空)ctx;
	如果(config->print) {
		console_cursor_move_end();
		返回;
	}
	开关(event->type) {
		情况 ALPM_EVENT_HOOK_START:
			如果(event->hook.when == ALPM_HOOK_PRE_TRANSACTION) {
				colon_printf(_("Running pre-transaction hooks...\n"));
			} 否则 {
				colon_printf(_("Running post-transaction hooks...\n"));
			}
			中断;
		情况 ALPM_EVENT_HOOK_RUN_START:
			{
				alpm_event_hook_run_t *e = &event->hook_run;
				整数 digits = number_length(e->total);
				printf("(%*zu/%*zu) %s\n", digits, e->position,
						digits, e->total,
						e->desc ? e->desc : e->name);
			}
			中断;
		情况 ALPM_EVENT_CHECKDEPS_START:
			printf(_("checking dependencies...\n"));
			中断;
		情况 ALPM_EVENT_FILECONFLICTS_START:
			如果(config->noprogressbar) {
				printf(_("checking for file conflicts...\n"));
			}
			中断;
		情况 ALPM_EVENT_RESOLVEDEPS_START:
			printf(_("resolving dependencies...\n"));
			中断;
		情况 ALPM_EVENT_INTERCONFLICTS_START:
			printf(_("looking for conflicting packages...\n"));
			中断;
		情况 ALPM_EVENT_TRANSACTION_START:
			colon_printf(_("Processing package changes...\n"));
			中断;
		情况 ALPM_EVENT_PACKAGE_OPERATION_START:
			如果(config->noprogressbar) {
				alpm_event_package_operation_t *e = &event->package_operation;
				开关(e->operation) {
					情况 ALPM_PACKAGE_INSTALL:
						printf(_("installing %s...\n"), alpm_pkg_get_name(e->newpkg));
						中断;
					情况 ALPM_PACKAGE_UPGRADE:
						printf(_("upgrading %s...\n"), alpm_pkg_get_name(e->newpkg));
						中断;
					情况 ALPM_PACKAGE_REINSTALL:
						printf(_("reinstalling %s...\n"), alpm_pkg_get_name(e->newpkg));
						中断;
					情况 ALPM_PACKAGE_DOWNGRADE:
						printf(_("downgrading %s...\n"), alpm_pkg_get_name(e->newpkg));
						中断;
					情况 ALPM_PACKAGE_REMOVE:
						printf(_("removing %s...\n"), alpm_pkg_get_name(e->oldpkg));
						中断;
				}
			}
			中断;
		情况 ALPM_EVENT_PACKAGE_OPERATION_DONE:
			{
				alpm_event_package_operation_t *e = &event->package_operation;
				开关(e->operation) {
					情况 ALPM_PACKAGE_INSTALL:
						display_optdepends(e->newpkg);
						中断;
					情况 ALPM_PACKAGE_UPGRADE:
					情况 ALPM_PACKAGE_DOWNGRADE:
						display_new_optdepends(e->oldpkg, e->newpkg);
						中断;
					情况 ALPM_PACKAGE_REINSTALL:
					情况 ALPM_PACKAGE_REMOVE:
						中断;
				}
			}
			中断;
		情况 ALPM_EVENT_INTEGRITY_START:
			如果(config->noprogressbar) {
				printf(_("checking package integrity...\n"));
			}
			中断;
		情况 ALPM_EVENT_KEYRING_START:
			如果(config->noprogressbar) {
				printf(_("checking keyring...\n"));
			}
			中断;
		情况 ALPM_EVENT_KEY_DOWNLOAD_START:
			printf(_("downloading required keys...\n"));
			中断;
		情况 ALPM_EVENT_LOAD_START:
			如果(config->noprogressbar) {
				printf(_("loading package files...\n"));
			}
			中断;
		情况 ALPM_EVENT_SCRIPTLET_INFO:
			fputs(event->scriptlet_info.line, stdout);
			中断;
		情况 ALPM_EVENT_DB_RETRIEVE_START:
			on_progress = 1;
			中断;
		情况 ALPM_EVENT_PKG_RETRIEVE_START:
			colon_printf(_("Retrieving packages...\n"));
			on_progress = 1;
			list_total_pkgs = event->pkg_retrieve.num;
			list_total = event->pkg_retrieve.total_size;
			total_enabled = list_total && list_total_pkgs > 1 && dload_progressbar_enabled();

			如果(total_enabled) {
				init_total_progressbar();
			}
			中断;
		情况 ALPM_EVENT_DISKSPACE_START:
			如果(config->noprogressbar) {
				printf(_("checking available disk space...\n"));
			}
			中断;
		情况 ALPM_EVENT_OPTDEP_REMOVAL:
			{
				alpm_event_optdep_removal_t *e = &event->optdep_removal;
				字符 *dep_string = alpm_dep_compute_string(e->optdep);
				colon_printf(_("%s optionally requires %s\n"),
						alpm_pkg_get_name(e->pkg),
						dep_string);
				free(dep_string);
			}
			中断;
		情况 ALPM_EVENT_DATABASE_MISSING:
			如果(!config->op_s_sync) {
				pm_printf(ALPM_LOG_WARNING,
						"database file for '%s' does not exist (use '%s' to download)\n",
						event->database_missing.dbname,
						config->op == PM_OP_FILES ? "-Fy": "-Sy");
			}
			中断;
		情况 ALPM_EVENT_PACNEW_CREATED:
			{
				alpm_event_pacnew_created_t *e = &event->pacnew_created;
				如果(on_progress) {
					字符 *string = NULL;
					pm_sprintf(&string, ALPM_LOG_WARNING, _("%s installed as %s.pacnew\n"),
							e->file, e->file);
					如果(string != NULL) {
						output = alpm_list_add(output, string);
					}
				} 否则 {
					pm_printf(ALPM_LOG_WARNING, _("%s installed as %s.pacnew\n"),
							e->file, e->file);
				}
			}
			中断;
		情况 ALPM_EVENT_PACSAVE_CREATED:
			{
				alpm_event_pacsave_created_t *e = &event->pacsave_created;
				如果(on_progress) {
					字符 *string = NULL;
					pm_sprintf(&string, ALPM_LOG_WARNING, _("%s saved as %s.pacsave\n"),
							e->file, e->file);
					如果(string != NULL) {
						output = alpm_list_add(output, string);
					}
				} 否则 {
					pm_printf(ALPM_LOG_WARNING, _("%s saved as %s.pacsave\n"),
							e->file, e->file);
				}
			}
			中断;
		情况 ALPM_EVENT_DB_RETRIEVE_DONE:
		情况 ALPM_EVENT_DB_RETRIEVE_FAILED:
		情况 ALPM_EVENT_PKG_RETRIEVE_DONE:
		情况 ALPM_EVENT_PKG_RETRIEVE_FAILED:
			console_cursor_move_end();
			如果(total_enabled) {
				update_bar_finalstats(totalbar);
				draw_pacman_progress_bar(totalbar);
				free(totalbar);
				printf("\n");
			}
			total_enabled = 0;
			flush_output_list();
			on_progress = 0;
			中断;
		/* all the simple done events, with fallthrough for each */
		情况 ALPM_EVENT_FILECONFLICTS_DONE:
		情况 ALPM_EVENT_CHECKDEPS_DONE:
		情况 ALPM_EVENT_RESOLVEDEPS_DONE:
		情况 ALPM_EVENT_INTERCONFLICTS_DONE:
		情况 ALPM_EVENT_TRANSACTION_DONE:
		情况 ALPM_EVENT_INTEGRITY_DONE:
		情况 ALPM_EVENT_KEYRING_DONE:
		情况 ALPM_EVENT_KEY_DOWNLOAD_DONE:
		情况 ALPM_EVENT_LOAD_DONE:
		情况 ALPM_EVENT_DISKSPACE_DONE:
		情况 ALPM_EVENT_HOOK_DONE:
		情况 ALPM_EVENT_HOOK_RUN_DONE:
			/* nothing */
			中断;
	}
	fflush(stdout);
}

/* callback to handle questions from libalpm transactions (yes/no) */
空 cb_question(空 *ctx, alpm_question_t *question)
{
	(空)ctx;
	常量 colstr_t *colstr = &config->colstr;

	如果(config->print) {
		开关(question->type) {
			情况 ALPM_QUESTION_INSTALL_IGNOREPKG:
			情况 ALPM_QUESTION_REPLACE_PKG:
				question->any.answer = 1;
				中断;
			默认:
				question->any.answer = 0;
				中断;
		}
		返回;
	}
	开关(question->type) {
		情况 ALPM_QUESTION_INSTALL_IGNOREPKG:
			{
				alpm_question_install_ignorepkg_t *q = &question->install_ignorepkg;
				如果(!config->op_s_downloadonly) {
					q->install = yesno(_("%s is in IgnorePkg/IgnoreGroup. Install anyway?"),
							alpm_pkg_get_name(q->pkg));
				} 否则 {
					q->install = 1;
				}
			}
			中断;
		情况 ALPM_QUESTION_REPLACE_PKG:
			{
				alpm_question_replace_t *q = &question->replace;
				q->replace = yesno(_("Replace %s with %s/%s?"),
						alpm_pkg_get_name(q->oldpkg),
						alpm_db_get_name(q->newdb),
						alpm_pkg_get_name(q->newpkg));
			}
			中断;
		情况 ALPM_QUESTION_CONFLICT_PKG:
			{
				alpm_question_conflict_t *q = &question->conflict;
				/* print conflict only if it contains new information */
				如果(strcmp(alpm_pkg_get_name(q->conflict->package1), q->conflict->reason->name) == 0
						|| strcmp(alpm_pkg_get_name(q->conflict->package2), q->conflict->reason->name) == 0) {
					q->remove = noyes(_("%s-%s%s%s and %s-%s%s%s are in conflict. Remove %s?"),
							alpm_pkg_get_name(q->conflict->package1),
							colstr->faint,
							alpm_pkg_get_version(q->conflict->package1),
							colstr->nocolor,
							alpm_pkg_get_name(q->conflict->package2),
							colstr->faint,
							alpm_pkg_get_version(q->conflict->package2),
							colstr->nocolor,
							alpm_pkg_get_name(q->conflict->package2));
				} 否则 {
					q->remove = noyes(_("%s-%s%s%s and %s-%s%s%s are in conflict (%s). Remove %s?"),
							alpm_pkg_get_name(q->conflict->package1),
							colstr->faint,
							alpm_pkg_get_version(q->conflict->package1),
							colstr->nocolor,
							alpm_pkg_get_name(q->conflict->package2),
							colstr->faint,
							alpm_pkg_get_version(q->conflict->package2),
							colstr->nocolor,
							q->conflict->reason->name,
							alpm_pkg_get_name(q->conflict->package2));
				}
			}
			中断;
		情况 ALPM_QUESTION_REMOVE_PKGS:
			{
				alpm_question_remove_pkgs_t *q = &question->remove_pkgs;
				alpm_list_t *namelist = NULL, *i;
				size_t count = 0;
				循环(i = q->packages; i; i = i->next) {
					namelist = alpm_list_add(namelist,
							(字符 *)alpm_pkg_get_name(i->data));
					count++;
				}
				colon_printf(_n(
							"The following package cannot be upgraded due to unresolvable dependencies:\n",
							"The following packages cannot be upgraded due to unresolvable dependencies:\n",
							count));
				list_display("     ", namelist, getcols());
				printf("\n");
				q->skip = noyes(_n(
							"Do you want to skip the above package for this upgrade?",
							"Do you want to skip the above packages for this upgrade?",
							count));
				alpm_list_free(namelist);
			}
			中断;
		情况 ALPM_QUESTION_SELECT_PROVIDER:
			{
				alpm_question_select_provider_t *q = &question->select_provider;
				size_t count = alpm_list_count(q->providers);
				字符 *depstring = alpm_dep_compute_string(q->depend);
				colon_printf(_n("There is %zu provider available for %s\n",
						"There are %zu providers available for %s:\n", count),
						count, depstring);
				free(depstring);
				select_display(q->providers);
				q->use_index = select_question(count);
			}
			中断;
		情况 ALPM_QUESTION_CORRUPTED_PKG:
			{
				alpm_question_corrupted_t *q = &question->corrupted;
				q->remove = yesno(_("File %s is corrupted (%s).\n"
							"Do you want to delete it?"),
						q->filepath,
						alpm_strerror(q->reason));
			}
			中断;
		情况 ALPM_QUESTION_IMPORT_KEY:
			{
				alpm_question_import_key_t *q = &question->import_key;
				/* the uid is unknown with db signatures */
				如果 (q->uid == NULL) {
					q->import = yesno(_("Import PGP key %s?"),
							q->fingerprint);
				} 否则 {
					q->import = yesno(_("Import PGP key %s, \"%s\"?"),
							q->fingerprint, q->uid);
				}
			}
			中断;
	}
	如果(config->noask) {
		如果(config->ask & question->type) {
			/* inverse the default answer */
			question->any.answer = !question->any.answer;
		}
	}
}

/* callback to handle display of transaction progress */
空 cb_progress(空 *ctx, alpm_progress_t event, 常量 字符 *pkgname,
		整数 percent, size_t howmany, size_t current)
{
	静态 整数 prevpercent;
	静态 size_t prevcurrent;
	/* size of line to allocate for text printing (e.g. not progressbar) */
	整数 infolen;
	整数 digits, textlen;
	字符 *opr = NULL;
	/* used for wide character width determination and printing */
	整数 len, wclen, wcwid, padwid;
	wchar_t *wcstr;
	整数 has_pkgname = (pkgname && pkgname[0] != '\0' ? 1 : 0);

	常量 无符号 短整型 cols = getcols();

	(空)ctx;

	如果(config->noprogressbar || cols == 0) {
		返回;
	}

	如果(percent == 0) {
		get_update_timediff(1);
	} 否则 如果(percent == 100) {
		/* no need for timediff update, but unconditionally continue unless we
		 * already completed on a previous call */
		如果(prevpercent == 100) {
			返回;
		}
	} 否则 {
		如果(current != prevcurrent) {
			/* update always */
		} 否则 如果(has_pkgname || percent == prevpercent ||
				get_update_timediff(0) < UPDATE_SPEED_MS) {
			/* only update the progress bar when we have a package name, the
			 * percentage has changed, and it has been long enough. */
			返回;
		}
	}

	prevpercent = percent;
	prevcurrent = current;

	/* set text of message to display */
	开关(event) {
		情况 ALPM_PROGRESS_ADD_START:
			opr = _("installing");
			中断;
		情况 ALPM_PROGRESS_UPGRADE_START:
			opr = _("upgrading");
			中断;
		情况 ALPM_PROGRESS_DOWNGRADE_START:
			opr = _("downgrading");
			中断;
		情况 ALPM_PROGRESS_REINSTALL_START:
			opr = _("reinstalling");
			中断;
		情况 ALPM_PROGRESS_REMOVE_START:
			opr = _("removing");
			中断;
		情况 ALPM_PROGRESS_CONFLICTS_START:
			opr = _("checking for file conflicts");
			中断;
		情况 ALPM_PROGRESS_DISKSPACE_START:
			opr = _("checking available disk space");
			中断;
		情况 ALPM_PROGRESS_INTEGRITY_START:
			opr = _("checking package integrity");
			中断;
		情况 ALPM_PROGRESS_KEYRING_START:
			opr = _("checking keys in keyring");
			中断;
		情况 ALPM_PROGRESS_LOAD_START:
			opr = _("loading package files");
			中断;
		默认:
			返回;
	}

	infolen = cols * 6 / 10;
	如果(infolen < 50) {
		infolen = 50;
	}

	/* find # of digits in package counts to scale output */
	digits = number_length(howmany);

	/* determine room left for non-digits text [not ( 1/12) part] */
	textlen = infolen - 3 /* (/) */ - (2 * digits) - 1 /* space */;

	/* In order to deal with characters from all locales, we have to worry
	 * about wide characters and their column widths. A lot of stuff is
	 * done here to figure out the actual number of screen columns used
	 * by the output, and then pad it accordingly so we fill the terminal.
	 */
	/* len = opr len + pkgname len (if available) + space + null */
	len = strlen(opr) + (has_pkgname ? strlen(pkgname) + 1 : 0) + 1;
	wcstr = calloc(len, 大小(wchar_t));
	/* print our strings to the alloc'ed memory */
#if defined(HAVE_SWPRINTF)
	如果(has_pkgname) {
		wclen = swprintf(wcstr, len, L"%s %s", opr, pkgname);
	} 否则 {
		wclen = swprintf(wcstr, len, L"%s", opr);
	}
#else
	/* because the format string was simple, we can easily do this without
	 * using swprintf, although it is probably not as safe/fast. The max
	 * chars we can copy is decremented each time by subtracting the length
	 * of the already printed/copied wide char string. */
	wclen = mbstowcs(wcstr, opr, len);
	如果(has_pkgname) {
		wclen += mbstowcs(wcstr + wclen, " ", len - wclen);
		wclen += mbstowcs(wcstr + wclen, pkgname, len - wclen);
	}
#endif
	wcwid = wcswidth(wcstr, wclen);
	padwid = textlen - wcwid;
	/* if padwid is < 0, we need to trim the string so padwid = 0 */
	如果(padwid < 0) {
		整数 i = textlen - 3;
		wchar_t *p = wcstr;
		/* grab the max number of char columns we can fill */
		当(i > wcwidth(*p)) {
			i -= wcwidth(*p);
			p++;
		}
		/* then add the ellipsis and fill out any extra padding */
		wcscpy(p, L"...");
		padwid = i;

	}

	printf("(%*zu/%*zu) %ls%-*s", digits, current,
			digits, howmany, wcstr, padwid, "");

	free(wcstr);

	/* call refactored fill progress function */
	fill_progress(percent, cols - infolen);

	如果(percent == 100) {
		putchar('\n');
		flush_output_list();
		on_progress = 0;
	} 否则 {
		on_progress = 1;
	}
}

静态 整数 dload_progressbar_enabled(空)
{
	返回 !config->noprogressbar && (getcols() != 0);
}

/* Goto the line that corresponds to num-th active download */
静态 空 console_cursor_goto_bar(整数 num)
{
	如果(num > multibar_ui.cursor_lineno) {
		console_cursor_move_down(num - multibar_ui.cursor_lineno);
	} 否则 如果(num < multibar_ui.cursor_lineno) {
		console_cursor_move_up(multibar_ui.cursor_lineno - num);
	}
	multibar_ui.cursor_lineno = num;
}

/* Goto the line *after* the last active progress bar */
空 console_cursor_move_end(空)
{
	console_cursor_goto_bar(multibar_ui.active_downloads_num);
}

/* Returns true if element with the specified name is found, false otherwise */
静态 bool find_bar_for_filename(常量 字符 *filename, 整数 *index, 结构体 pacman_progress_bar **bar)
{
	整数 i = 0;
	alpm_list_t *listitem = multibar_ui.active_downloads;
	循环(; listitem; listitem = listitem->next, i++) {
		结构体 pacman_progress_bar *b = listitem->data;
		如果 (strcmp(b->filename, filename) == 0) {
			/* we found a progress bar with the given name */
			*index = i;
			*bar = b;
			返回 true;
		}
	}

	返回 false;
}

静态 空 init_total_progressbar(空)
{
	totalbar = calloc(1, 大小(结构体 pacman_progress_bar));
	assert(totalbar);
	totalbar->filename = _("Total");
	totalbar->init_time = get_time_ms();
	totalbar->total_size = list_total;
	totalbar->howmany = list_total_pkgs;
	totalbar->rate = 0.0;
}

静态 字符 *clean_filename(常量 字符 *filename)
{
	字符 *p;
	字符 *fname = strdup(filename);
	/* strip package or DB extension for cleaner look */
	如果((p = strstr(fname, ".pkg")) || (p = strstr(fname, ".db")) || (p = strstr(fname, ".files"))) {
		fname[p - fname] = '\0';
	}

	返回 fname;
}

静态 空 draw_pacman_progress_bar(结构体 pacman_progress_bar *bar)
{
	整数 infolen, len;
	整数 filenamelen;
	字符 *fname;
	/* used for wide character width determination and printing */
	整数 wclen, wcwid, padwid;
	wchar_t *wcfname;
	无符号 整数 eta_h = 0, eta_m = 0, eta_s = bar->eta;
	双精度 rate_human, xfered_human;
	常量 字符 *rate_label, *xfered_label;
	整数 file_percent = 0;

	常量 无符号 短整型 cols = getcols();

	如果(bar->total_size) {
		file_percent = (bar->sync_xfered * 100) / bar->total_size;
	} 否则 {
		file_percent = 100;
	}

	/* fix up time for display */
	eta_h = eta_s / 3600;
	eta_s -= eta_h * 3600;
	eta_m = eta_s / 60;
	eta_s -= eta_m * 60;

	fname = clean_filename(bar->filename);

	如果(bar->howmany > 0) {
		短整型 digits = number_length(bar->howmany);
		// fname + digits +  ( /) + \0
		size_t needed = strlen(fname) + (digits * 2) + 4 + 1;
		字符 *name = malloc(needed);
		sprintf(name, "%s (%*zu/%*zu)", fname, digits, bar->downloaded, digits, bar->howmany);
		free(fname);
		fname = name;
	}

	len = strlen(fname);
	infolen = cols * 6 / 10;
	如果(infolen < 50) {
		infolen = 50;
	}

	/* 1 space + filenamelen + 1 space + 6 for size + 1 space + 3 for label +
	 * + 2 spaces + 4 for rate + 1 space + 3 for label + 2 for /s + 1 space +
	 * 5 for eta, gives us the magic 30 */
	filenamelen = infolen - 30;

	/* In order to deal with characters from all locales, we have to worry
	 * about wide characters and their column widths. A lot of stuff is
	 * done here to figure out the actual number of screen columns used
	 * by the output, and then pad it accordingly so we fill the terminal.
	 */
	/* len = filename len + null */
	wcfname = calloc(len + 1, 大小(wchar_t));
	wclen = mbstowcs(wcfname, fname, len);
	wcwid = wcswidth(wcfname, wclen);
	padwid = filenamelen - wcwid;
	/* if padwid is < 0, we need to trim the string so padwid = 0 */
	如果(padwid < 0) {
		整数 i = filenamelen - 3;
		wchar_t *wcp = wcfname;
		/* grab the max number of char columns we can fill */
		当(wcwidth(*wcp) < i) {
			i -= wcwidth(*wcp);
			wcp++;
		}
		/* then add the ellipsis and fill out any extra padding */
		wcscpy(wcp, L"...");
		padwid = i;

	}

	rate_human = humanize_size((off_t)bar->rate, '\0', -1, &rate_label);
	xfered_human = humanize_size(bar->sync_xfered, '\0', -1, &xfered_label);

	printf(" %ls%-*s ", wcfname, padwid, "");
	/* We will show 1.62 MiB/s, 11.6 MiB/s, but 116 KiB/s and 1116 KiB/s */
	如果(rate_human < 9.995) {
		printf("%6.1f %3s  %4.2f %3s/s ",
				xfered_human, xfered_label, rate_human, rate_label);
	} 否则 如果(rate_human < 99.95) {
		printf("%6.1f %3s  %4.1f %3s/s ",
				xfered_human, xfered_label, rate_human, rate_label);
	} 否则 {
		printf("%6.1f %3s  %4.f %3s/s ",
				xfered_human, xfered_label, rate_human, rate_label);
	}
	如果(eta_h == 0) {
		printf("%02u:%02u", eta_m, eta_s);
	} 否则 如果(eta_h == 1 && eta_m < 40) {
		printf("%02u:%02u", eta_m + 60, eta_s);
	} 否则 {
		fputs("--:--", stdout);
	}

	free(fname);
	free(wcfname);

	fill_progress(file_percent, cols - infolen);
	返回;
}

静态 空 dload_init_event(常量 字符 *filename, alpm_download_event_init_t *data)
{
	(空)data;
	字符 *cleaned_filename = clean_filename(filename);

	如果(!dload_progressbar_enabled()) {
		printf(_(" %s downloading...\n"), cleaned_filename);
		free(cleaned_filename);
		返回;
	}

	结构体 pacman_progress_bar *bar = calloc(1, 大小(结构体 pacman_progress_bar));
	assert(bar);
	bar->filename = filename;
	bar->init_time = get_time_ms();
	bar->rate = 0.0;
	multibar_ui.active_downloads = alpm_list_add(multibar_ui.active_downloads, bar);

	console_cursor_move_end();
	printf(" %s\n", cleaned_filename);
	multibar_ui.cursor_lineno++;
	multibar_ui.active_downloads_num++;

	如果(total_enabled) {
		/* redraw the total download progress bar */
		draw_pacman_progress_bar(totalbar);
		printf("\n");
		multibar_ui.cursor_lineno++;
	}

	free(cleaned_filename);
}

/* Update progress bar rate/eta stats.
 * Returns true if the bar redraw is required, false otherwise
 */
静态 bool update_bar_stats(结构体 pacman_progress_bar *bar)
{
	int64_t timediff;
	off_t last_chunk_amount;
	双精度 last_chunk_rate;
	int64_t curr_time = get_time_ms();

	/* compute current average values */
	timediff = curr_time - bar->sync_time;

	如果(timediff < UPDATE_SPEED_MS) {
		/* return if the calling interval was too short */
		返回 false;
	}
	last_chunk_amount = bar->xfered - bar->sync_xfered;
	bar->sync_xfered = bar->xfered;
	bar->sync_time = curr_time;

	last_chunk_rate = (双精度)last_chunk_amount * 1000 / timediff;
	/* average rate to reduce jumpiness */
	bar->rate = (last_chunk_rate + 2 * bar->rate) / 3;
	如果(bar->rate > 0.0) {
		bar->eta = (bar->total_size - bar->sync_xfered) / bar->rate;
	} 否则 {
		bar->eta = UINT_MAX;
	}

	返回 true;
}

静态 空 update_bar_finalstats(结构体 pacman_progress_bar *bar)
{
	int64_t timediff;

	/* compute final values */
	bar->xfered = bar->total_size;
	bar->sync_xfered = bar->total_size;
	timediff = get_time_ms() - bar->init_time;

	/* if transfer was too fast, treat it as a 1ms transfer, for the sake
	* of the rate calculation */
	如果(timediff < 1)
		timediff = 1;

	bar->rate = (双精度)bar->total_size * 1000 / timediff;
	/* round elapsed time (in ms) to the nearest second */
	bar->eta = (无符号 整数)(timediff + 500) / 1000;
}

/* Handles download progress event */
静态 空 dload_progress_event(常量 字符 *filename, alpm_download_event_progress_t *data)
{
	整数 index;
	结构体 pacman_progress_bar *bar;
	bool ok;
	off_t last_chunk_amount;

	如果(!dload_progressbar_enabled()) {
		返回;
	}

	ok = find_bar_for_filename(filename, &index, &bar);
	assert(ok);

	/* Total size is received after the download starts. */
	last_chunk_amount = data->downloaded - bar->xfered;
	bar->xfered = data->downloaded;
	bar->total_size = data->total;

	如果(update_bar_stats(bar)) {
		console_cursor_goto_bar(index);
		draw_pacman_progress_bar(bar);
	}

	如果(total_enabled) {
		totalbar->xfered += last_chunk_amount;
		如果(update_bar_stats(totalbar)) {
			console_cursor_move_end();
			draw_pacman_progress_bar(totalbar);
		}
	}

	fflush(stdout);
}

/* download retried */
静态 空 dload_retry_event(常量 字符 *filename, alpm_download_event_retry_t *data) {
	如果(!dload_progressbar_enabled()) {
		返回;
	}

	整数 index;
	结构体 pacman_progress_bar *bar;
	bool ok = find_bar_for_filename(filename, &index, &bar);
	assert(ok);

	如果(!data->resume) {
		如果(total_enabled) {
			/* note total download does not reflect partial downloads that are restarted */
			totalbar->xfered -= bar->xfered;
		}
	}

	bar->xfered = 0;
	bar->total_size = 0;
	bar->init_time = get_time_ms();
	bar->sync_time = 0;
	bar->sync_xfered = 0;
	bar->rate = 0.0;
	bar->eta = 0.0;
}


/* download completed */
静态 空 dload_complete_event(常量 字符 *filename, alpm_download_event_completed_t *data)
{
	整数 index;
	结构体 pacman_progress_bar *bar;
	bool ok;

	如果(!dload_progressbar_enabled()) {
		返回;
	}

	如果(total_enabled) {
		totalbar->downloaded++;
	}

	ok = find_bar_for_filename(filename, &index, &bar);
	assert(ok);
	bar->completed = true;

	/* This may not have been initialized if the download finished before
	 * an alpm_download_event_progress_t event happened */
	bar->total_size = data->total;

	如果(data->result == 1) {
		console_cursor_goto_bar(index);
		字符 *cleaned_filename = clean_filename(filename);
		printf(_(" %s is up to date"), cleaned_filename);
		free(cleaned_filename);
		/* The line contains text from previous status. Erase these leftovers. */
		console_erase_line();
	} 否则 如果(data->result == 0) {
		update_bar_finalstats(bar);

		如果(multibar_ui.move_completed_up && index != 0) {
			/* If this item completed then move it to the top.
			 * Swap 0-th bar data with `index`-th one
			 */
			结构体 pacman_progress_bar *former_topbar = multibar_ui.active_downloads->data;
			alpm_list_t *baritem = alpm_list_nth(multibar_ui.active_downloads, index);
			multibar_ui.active_downloads->data = bar;
			baritem->data = former_topbar;

			console_cursor_goto_bar(index);
			draw_pacman_progress_bar(former_topbar);

			index = 0;
		}

		console_cursor_goto_bar(index);
		draw_pacman_progress_bar(bar);
	} 否则 {
		console_cursor_goto_bar(index);
		printf(_(" %s failed to download"), bar->filename);
		console_erase_line();
	}
	fflush(stdout);

	/* If the first bar is completed then there is no reason to keep it
	 * in the list as we are not going to redraw it anymore.
	 */
	当(multibar_ui.active_downloads) {
		alpm_list_t *head = multibar_ui.active_downloads;
		结构体 pacman_progress_bar *j = head->data;
		如果(j->completed) {
			multibar_ui.cursor_lineno--;
			multibar_ui.active_downloads_num--;
			multibar_ui.active_downloads = alpm_list_remove_item(
				multibar_ui.active_downloads, head);
			free(head);
			free(j);
		} 否则 {
			中断;
		}
	}
}

静态 整数 strendswith(常量 字符 *haystack, 常量 字符 *needle)
{
	size_t hlen = strlen(haystack), nlen = strlen(needle);
	返回 hlen >= nlen && strcmp(haystack + hlen - nlen, needle) == 0;
}

/* Callback to handle display of download progress */
空 cb_download(空 *ctx, 常量 字符 *filename, alpm_download_event_type_t event, 空 *data)
{
	(空)ctx;

	/* do not print signature files progress bar */
	如果(strendswith(filename, ".sig")) {
		返回;
	}

	如果(event == ALPM_DOWNLOAD_INIT) {
		dload_init_event(filename, data);
	} 否则 如果(event == ALPM_DOWNLOAD_PROGRESS) {
		dload_progress_event(filename, data);
	} 否则 如果(event == ALPM_DOWNLOAD_RETRY) {
		dload_retry_event(filename, data);
	} 否则 如果(event == ALPM_DOWNLOAD_COMPLETED) {
		dload_complete_event(filename, data);
	} 否则 {
		pm_printf(ALPM_LOG_ERROR, _("unknown callback event type %d for %s\n"),
				event, filename);
	}
}

/* Callback to handle notifications from the library */
空 cb_log(空 *ctx, alpm_loglevel_t level, 常量 字符 *fmt, va_list args)
{
	(空)ctx;
	如果(!fmt || strlen(fmt) == 0) {
		返回;
	}

	如果(on_progress) {
		字符 *string = NULL;
		pm_vasprintf(&string, level, fmt, args);
		如果(string != NULL) {
			output = alpm_list_add(output, string);
		}
	} 否则 {
		pm_vfprintf(stderr, level, fmt, args);
	}
}
