/*
 *  pacman.c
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

/* special handling of package version for GIT */
#if defined(GIT_VERSION)
#undef PACKAGE_VERSION
#define PACKAGE_VERSION GIT_VERSION
#endif

#include <stdlib.h> /* atoi */
#include <stdio.h>
#include <ctype.h> /* isspace */
#include <limits.h>
#include <getopt.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/utsname.h> /* uname */
#include <locale.h> /* setlocale */
#include <errno.h>

/* alpm */
#include <alpm.h>
#include <alpm_list.h>

/* pacman */
#include "pacman.h"
#include "util.h"
#include "conf.h"
#include "sighandler.h"

/* list of targets specified on command line */
静态 alpm_list_t *pm_targets;

/* Used to sort the options in --help */
静态 整数 options_cmp(常量 空 *p1, 常量 空 *p2)
{
	常量 字符 *s1 = p1;
	常量 字符 *s2 = p2;

	如果(s1 == s2) 返回 0;
	如果(!s1) 返回 -1;
	如果(!s2) 返回 1;
	/* First skip all spaces in both strings */
	当(isspace((无符号 字符)*s1)) {
		s1++;
	}
	当(isspace((无符号 字符)*s2)) {
		s2++;
	}
	/* If we compare a long option (--abcd) and a short one (-a),
	 * the short one always wins */
	如果(*s1 == '-' && *s2 == '-') {
		s1++;
		s2++;
		如果(*s1 == '-' && *s2 == '-') {
			/* two long -> strcmp */
			s1++;
			s2++;
		} 否则 如果(*s2 == '-') {
			/* s1 short, s2 long */
			返回 -1;
		} 否则 如果(*s1 == '-') {
			/* s1 long, s2 short */
			返回 1;
		}
		/* two short -> strcmp */
	}

	返回 strcmp(s1, s2);
}

/** Display usage/syntax for the specified operation.
 * @param op     the operation code requested
 * @param myname basename(argv[0])
 */
静态 空 usage(整数 op, 常量 字符 * 常量 myname)
{
#define addlist(s) (list = alpm_list_add(list, s))
	alpm_list_t *list = NULL, *i;
	/* prefetch some strings for usage below, which moves a lot of calls
	 * out of gettext. */
	字符 常量 *常量 str_opt  = _("options");
	字符 常量 *常量 str_file = _("file(s)");
	字符 常量 *常量 str_pkg  = _("package(s)");
	字符 常量 *常量 str_usg  = _("usage");
	字符 常量 *常量 str_opr  = _("operation");

	/* please limit your strings to 80 characters in width */
	如果(op == PM_OP_MAIN) {
		printf("%s:  %s <%s> [...]\n", str_usg, myname, str_opr);
		printf(_("operations:\n"));
		printf("    %s {-h --help}\n", myname);
		printf("    %s {-V --version}\n", myname);
		printf("    %s {-D --database} <%s> <%s>\n", myname, str_opt, str_pkg);
		printf("    %s {-F --files}    [%s] [%s]\n", myname, str_opt, str_file);
		printf("    %s {-Q --query}    [%s] [%s]\n", myname, str_opt, str_pkg);
		printf("    %s {-R --remove}   [%s] <%s>\n", myname, str_opt, str_pkg);
		printf("    %s {-S --sync}     [%s] [%s]\n", myname, str_opt, str_pkg);
		printf("    %s {-T --deptest}  [%s] [%s]\n", myname, str_opt, str_pkg);
		printf("    %s {-U --upgrade}  [%s] <%s>\n", myname, str_opt, str_file);
		printf(_("\nuse '%s {-h --help}' with an operation for available options\n"),
				myname);
	} 否则 {
		如果(op == PM_OP_REMOVE) {
			printf("%s:  %s {-R --remove} [%s] <%s>\n", str_usg, myname, str_opt, str_pkg);
			printf("%s:\n", str_opt);
			addlist(_("  -c, --cascade        remove packages and all packages that depend on them\n"));
			addlist(_("  -n, --nosave         remove configuration files\n"));
			addlist(_("  -s, --recursive      remove unnecessary dependencies\n"
			          "                       (-ss includes explicitly installed dependencies)\n"));
			addlist(_("  -u, --unneeded       remove unneeded packages\n"));
		} 否则 如果(op == PM_OP_UPGRADE) {
			printf("%s:  %s {-U --upgrade} [%s] <%s>\n", str_usg, myname, str_opt, str_file);
			addlist(_("      --needed         do not reinstall up to date packages\n"));
			printf("%s:\n", str_opt);
		} 否则 如果(op == PM_OP_QUERY) {
			printf("%s:  %s {-Q --query} [%s] [%s]\n", str_usg, myname, str_opt, str_pkg);
			printf("%s:\n", str_opt);
			addlist(_("  -c, --changelog      view the changelog of a package\n"));
			addlist(_("  -d, --deps           list packages installed as dependencies [filter]\n"));
			addlist(_("  -e, --explicit       list packages explicitly installed [filter]\n"));
			addlist(_("  -g, --groups         view all members of a package group\n"));
			addlist(_("  -i, --info           view package information (-ii for backup files)\n"));
			addlist(_("  -k, --check          check that package files exist (-kk for file properties)\n"));
			addlist(_("  -l, --list           list the files owned by the queried package\n"));
			addlist(_("  -m, --foreign        list installed packages not found in sync db(s) [filter]\n"));
			addlist(_("  -n, --native         list installed packages only found in sync db(s) [filter]\n"));
			addlist(_("  -o, --owns <file>    query the package that owns <file>\n"));
			addlist(_("  -p, --file <package> query a package file instead of the database\n"));
			addlist(_("  -q, --quiet          show less information for query and search\n"));
			addlist(_("  -s, --search <regex> search locally-installed packages for matching strings\n"));
			addlist(_("  -t, --unrequired     list packages not (optionally) required by any\n"
			          "                       package (-tt to ignore optdepends) [filter]\n"));
			addlist(_("  -u, --upgrades       list outdated packages [filter]\n"));
		} 否则 如果(op == PM_OP_SYNC) {
			printf("%s:  %s {-S --sync} [%s] [%s]\n", str_usg, myname, str_opt, str_pkg);
			printf("%s:\n", str_opt);
			addlist(_("  -c, --clean          remove old packages from cache directory (-cc for all)\n"));
			addlist(_("  -g, --groups         view all members of a package group\n"
			          "                       (-gg to view all groups and members)\n"));
			addlist(_("  -i, --info           view package information (-ii for extended information)\n"));
			addlist(_("  -l, --list <repo>    view a list of packages in a repo\n"));
			addlist(_("  -q, --quiet          show less information for query and search\n"));
			addlist(_("  -s, --search <regex> search remote repositories for matching strings\n"));
			addlist(_("  -u, --sysupgrade     upgrade installed packages (-uu enables downgrades)\n"));
			addlist(_("  -y, --refresh        download fresh package databases from the server\n"
			          "                       (-yy to force a refresh even if up to date)\n"));
			addlist(_("      --needed         do not reinstall up to date packages\n"));
		} 否则 如果(op == PM_OP_DATABASE) {
			printf("%s:  %s {-D --database} <%s> <%s>\n", str_usg, myname, str_opt, str_pkg);
			printf("%s:\n", str_opt);
			addlist(_("      --asdeps         mark packages as non-explicitly installed\n"));
			addlist(_("      --asexplicit     mark packages as explicitly installed\n"));
			addlist(_("  -k, --check          test local database for validity (-kk for sync databases)\n"));
			addlist(_("  -q, --quiet          suppress output of success messages\n"));
		} 否则 如果(op == PM_OP_DEPTEST) {
			printf("%s:  %s {-T --deptest} [%s] [%s]\n", str_usg, myname, str_opt, str_pkg);
			printf("%s:\n", str_opt);
		} 否则 如果(op == PM_OP_FILES) {
			printf("%s:  %s {-F --files} [%s] [%s]\n", str_usg, myname, str_opt, str_file);
			printf("%s:\n", str_opt);
			addlist(_("  -l, --list           list the files owned by the queried package\n"));
			addlist(_("  -q, --quiet          show less information for query and search\n"));
			addlist(_("  -x, --regex          enable searching using regular expressions\n"));
			addlist(_("  -y, --refresh        download fresh package databases from the server\n"
			          "                       (-yy to force a refresh even if up to date)\n"));
			addlist(_("      --machinereadable\n"
			          "                       produce machine-readable output\n"));
		}
		开关(op) {
			情况 PM_OP_SYNC:
			情况 PM_OP_UPGRADE:
				addlist(_("  -w, --downloadonly   download packages but do not install/upgrade anything\n"));
				addlist(_("      --overwrite <glob>\n"
				          "                       overwrite conflicting files (can be used more than once)\n"));
				addlist(_("      --asdeps         install packages as non-explicitly installed\n"));
				addlist(_("      --asexplicit     install packages as explicitly installed\n"));
				addlist(_("      --ignore <pkg>   ignore a package upgrade (can be used more than once)\n"));
				addlist(_("      --ignoregroup <grp>\n"
				          "                       ignore a group upgrade (can be used more than once)\n"));
				属性((fallthrough));
			情况 PM_OP_REMOVE:
				addlist(_("  -d, --nodeps         skip dependency version checks (-dd to skip all checks)\n"));
				addlist(_("      --assume-installed <package=version>\n"
				          "                       add a virtual package to satisfy dependencies\n"));
				addlist(_("      --dbonly         only modify database entries, not package files\n"));
				addlist(_("      --noprogressbar  do not show a progress bar when downloading files\n"));
				addlist(_("      --noscriptlet    do not execute the install scriptlet if one exists\n"));
				addlist(_("  -p, --print          print the targets instead of performing the operation\n"));
				addlist(_("      --print-format <string>\n"
				          "                       specify how the targets should be printed\n"));
				中断;
		}

		addlist(_("  -b, --dbpath <path>  set an alternate database location\n"));
		addlist(_("  -r, --root <path>    set an alternate installation root\n"));
		addlist(_("  -v, --verbose        be verbose\n"));
		addlist(_("      --arch <arch>    set an alternate architecture\n"));
		addlist(_("      --sysroot        operate on a mounted guest system (root-only)\n"));
		addlist(_("      --cachedir <dir> set an alternate package cache location\n"));
		addlist(_("      --hookdir <dir>  set an alternate hook location\n"));
		addlist(_("      --color <when>   colorize the output\n"));
		addlist(_("      --config <path>  set an alternate configuration file\n"));
		addlist(_("      --debug          display debug messages\n"));
		addlist(_("      --gpgdir <path>  set an alternate home directory for GnuPG\n"));
		addlist(_("      --logfile <path> set an alternate log file\n"));
		addlist(_("      --noconfirm      do not ask for any confirmation\n"));
		addlist(_("      --confirm        always ask for confirmation\n"));
		addlist(_("      --disable-download-timeout\n"
		          "                       use relaxed timeouts for download\n"));
	}
	list = alpm_list_msort(list, alpm_list_count(list), options_cmp);
	循环(i = list; i; i = alpm_list_next(i)) {
		fputs((常量 字符 *)i->data, stdout);
	}
	alpm_list_free(list);
#undef addlist
}

/** Output pacman version and copyright.
 */
静态 空 version(空)
{
	printf("\n");
	printf(" .--.                  包管理 v%s - libalpm v%s\n", PACKAGE_VERSION, alpm_version());
	printf("/ _.-' .-.  .-.  .-.   Copyright (C) 2006-2024 Pacman Development Team\n");
	printf("\\  '-. '-'  '-'  '-'   Copyright (C) 2002-2006 Judd Vinet\n");
	printf(" '--'\n");
	printf(_("                       This program may be freely redistributed under\n"
	         "                       the terms of the GNU General Public License.\n"));
	printf("\n");
}

/** Sets up gettext localization. Safe to call multiple times.
 */
/* Inspired by the monotone function localize_monotone. */
#if defined(ENABLE_NLS)
静态 空 localize(空)
{
	静态 整数 init = 0;
	如果(!init) {
		setlocale(LC_ALL, "");
		bindtextdomain(PACKAGE, LOCALEDIR);
		textdomain(PACKAGE);
		init = 1;
	}
}
#endif

/** Set user agent environment variable.
 */
静态 空 setuseragent(空)
{
	字符 agent[100];
	结构体 utsname un;
	整数 len;

	uname(&un);
	len = snprintf(agent, 100, "riyue/%s (%s %s) libalpm/%s",
			PACKAGE_VERSION, un.sysname, un.machine, alpm_version());
	如果(len >= 100) {
		pm_printf(ALPM_LOG_WARNING, _("HTTP_USER_AGENT truncated\n"));
	}

	setenv("HTTP_USER_AGENT", agent, 0);
}

/** Free the resources.
 *
 * @param ret the return value
 */
静态 空 cleanup(整数 ret)
{
	console_cursor_show();
	remove_soft_interrupt_handler();
	如果(config) {
		/* free alpm library resources */
		如果(config->handle && alpm_release(config->handle) == -1) {
			pm_printf(ALPM_LOG_ERROR, "error releasing alpm library\n");
		}

		config_free(config);
		config = NULL;
	}

	/* free memory */
	FREELIST(pm_targets);
	exit(ret);
}

静态 空 invalid_opt(整数 used, 常量 字符 *opt1, 常量 字符 *opt2)
{
	如果(used) {
		pm_printf(ALPM_LOG_ERROR,
				_("invalid option: '%s' and '%s' may not be used together\n"),
				opt1, opt2);
		cleanup(1);
	}
}

静态 整数 parsearg_util_addlist(alpm_list_t **list)
{
	字符 *i, *save = NULL;

	循环(i = strtok_r(optarg, ",", &save); i; i = strtok_r(NULL, ",", &save)) {
		*list = alpm_list_add(*list, strdup(i));
	}

	返回 0;
}

/** Helper function for parsing operation from command-line arguments.
 * @param opt Keycode returned by getopt_long
 * @param dryrun If nonzero, application state is NOT changed
 * @return 0 if opt was handled, 1 if it was not handled
 */
静态 整数 parsearg_op(整数 opt, 整数 dryrun)
{
	开关(opt) {
		/* operations */
		情况 'D':
			如果(dryrun) 中断;
			config->op = (config->op != PM_OP_MAIN ? 0 : PM_OP_DATABASE); 中断;
		情况 'F':
			如果(dryrun) 中断;
			config->op = (config->op != PM_OP_MAIN ? 0 : PM_OP_FILES); 中断;
		情况 'Q':
			如果(dryrun) 中断;
			config->op = (config->op != PM_OP_MAIN ? 0 : PM_OP_QUERY); 中断;
		情况 'R':
			如果(dryrun) 中断;
			config->op = (config->op != PM_OP_MAIN ? 0 : PM_OP_REMOVE); 中断;
		情况 'S':
			如果(dryrun) 中断;
			config->op = (config->op != PM_OP_MAIN ? 0 : PM_OP_SYNC); 中断;
		情况 'T':
			如果(dryrun) 中断;
			config->op = (config->op != PM_OP_MAIN ? 0 : PM_OP_DEPTEST); 中断;
		情况 'U':
			如果(dryrun) 中断;
			config->op = (config->op != PM_OP_MAIN ? 0 : PM_OP_UPGRADE); 中断;
		情况 'V':
			如果(dryrun) 中断;
			config->version = 1; 中断;
		情况 'h':
			如果(dryrun) 中断;
			config->help = 1; 中断;
		默认:
			返回 1;
	}
	返回 0;
}

/** Helper functions for parsing command-line arguments.
 * @param opt Keycode returned by getopt_long
 * @return 0 on success, 1 on unkown option, 2 on invalid argument
 */
静态 整数 parsearg_global(整数 opt)
{
	开关(opt) {
		情况 OP_ARCH:
			config_add_architecture(strdup(optarg));
			中断;
		情况 OP_ASK:
			如果(optarg) {
				字符 *endptr;
				长整型 ask;

				errno = 0;
				ask = strtol(optarg, &endptr, 10);

				如果(errno == ERANGE || endptr == optarg || *endptr != '\0' || ask > UINT_MAX) {
					pm_printf(ALPM_LOG_ERROR, "'%s' is not a valid ask level\n",
							optarg);
					返回 2;
				}

				config->noask = 1;
				config->ask = (无符号 整数)ask;
			} 否则 {
				pm_printf(ALPM_LOG_ERROR, "no value provided for ask level\n");
				返回 2;
			}
			中断;
		情况 OP_CACHEDIR:
			config->cachedirs = alpm_list_add(config->cachedirs, strdup(optarg));
			中断;
		情况 OP_COLOR:
			如果(strcmp("never", optarg) == 0) {
				config->color = PM_COLOR_OFF;
			} 否则 如果(strcmp("auto", optarg) == 0) {
				config->color = isatty(fileno(stdout)) ? PM_COLOR_ON : PM_COLOR_OFF;
			} 否则 如果(strcmp("always", optarg) == 0) {
				config->color = PM_COLOR_ON;
			} 否则 {
				pm_printf(ALPM_LOG_ERROR, _("invalid argument '%s' for %s\n"),
						optarg, "--color");
				返回 2;
			}
			enable_colors(config->color);
			中断;
		情况 OP_CONFIG:
			free(config->configfile);
			config->configfile = strndup(optarg, PATH_MAX);
			中断;
		情况 OP_DEBUG:
			/* debug levels are made more 'human readable' than using a raw logmask
			 * here, error and warning are set in config_new, though perhaps a
			 * --quiet option will remove these later */
			如果(optarg) {
				字符 *endptr;
				长整型 debug;

				errno = 0;
				debug = strtol(optarg, &endptr, 10);

				如果(errno == ERANGE || endptr == optarg || *endptr != '\0') {
					pm_printf(ALPM_LOG_ERROR, _("'%s' is not a valid debug level\n"),
							optarg);
					返回 2;
				}

				开关(debug) {
					情况 2:
						config->logmask |= ALPM_LOG_FUNCTION;
						属性((fallthrough));
					情况 1:
						config->logmask |= ALPM_LOG_DEBUG;
						中断;
					默认:
						pm_printf(ALPM_LOG_ERROR, _("'%s' is not a valid debug level\n"),
								optarg);
						返回 2;
				}
			} 否则 {
				config->logmask |= ALPM_LOG_DEBUG;
			}
			/* progress bars get wonky with debug on, shut them off */
			config->noprogressbar = 1;
			中断;
		情况 OP_GPGDIR:
			free(config->gpgdir);
			config->gpgdir = strdup(optarg);
			中断;
		情况 OP_HOOKDIR:
			config->hookdirs = alpm_list_add(config->hookdirs, strdup(optarg));
			中断;
		情况 OP_LOGFILE:
			free(config->logfile);
			config->logfile = strndup(optarg, PATH_MAX);
			中断;
		情况 OP_NOCONFIRM:
			config->noconfirm = 1;
			中断;
		情况 OP_CONFIRM:
			config->noconfirm = 0;
			中断;
		情况 OP_DBPATH:
		情况 'b':
			free(config->dbpath);
			config->dbpath = strdup(optarg);
			中断;
		情况 OP_ROOT:
		情况 'r':
			free(config->rootdir);
			config->rootdir = strdup(optarg);
			中断;
		情况 OP_SYSROOT:
			free(config->sysroot);
			config->sysroot = strdup(optarg);
			中断;
		情况 OP_DISABLEDLTIMEOUT:
			config->disable_dl_timeout = 1;
			中断;
		情况 OP_VERBOSE:
		情况 'v':
			(config->verbose)++;
			中断;
		默认:
			返回 1;
	}
	返回 0;
}

静态 整数 parsearg_database(整数 opt)
{
	开关(opt) {
		情况 OP_ASDEPS:
			config->flags |= ALPM_TRANS_FLAG_ALLDEPS;
			中断;
		情况 OP_ASEXPLICIT:
			config->flags |= ALPM_TRANS_FLAG_ALLEXPLICIT;
			中断;
		情况 OP_CHECK:
		情况 'k':
			(config->op_q_check)++;
			中断;
		情况 OP_QUIET:
		情况 'q':
			config->quiet = 1;
		中断;
		默认:
			返回 1;
	}
	返回 0;
}

静态 空 checkargs_database(空)
{
	invalid_opt(config->flags & ALPM_TRANS_FLAG_ALLDEPS
			&& config->flags & ALPM_TRANS_FLAG_ALLEXPLICIT,
			"--asdeps", "--asexplicit");

	如果(config->op_q_check) {
		invalid_opt(config->flags & ALPM_TRANS_FLAG_ALLDEPS,
				"--asdeps", "--check");
		invalid_opt(config->flags & ALPM_TRANS_FLAG_ALLEXPLICIT,
				"--asexplicit", "--check");
	}
}

静态 整数 parsearg_query(整数 opt)
{
	开关(opt) {
		情况 OP_CHANGELOG:
		情况 'c':
			config->op_q_changelog = 1;
			中断;
		情况 OP_DEPS:
		情况 'd':
			config->op_q_deps = 1;
			中断;
		情况 OP_EXPLICIT:
		情况 'e':
			config->op_q_explicit = 1;
			中断;
		情况 OP_GROUPS:
		情况 'g':
			(config->group)++;
			中断;
		情况 OP_INFO:
		情况 'i':
			(config->op_q_info)++;
			中断;
		情况 OP_CHECK:
		情况 'k':
			(config->op_q_check)++;
			中断;
		情况 OP_LIST:
		情况 'l':
			config->op_q_list = 1;
			中断;
		情况 OP_FOREIGN:
		情况 'm':
			config->op_q_locality |= PKG_LOCALITY_FOREIGN;
			中断;
		情况 OP_NATIVE:
		情况 'n':
			config->op_q_locality |= PKG_LOCALITY_NATIVE;
			中断;
		情况 OP_OWNS:
		情况 'o':
			config->op_q_owns = 1;
			中断;
		情况 OP_FILE:
		情况 'p':
			config->op_q_isfile = 1;
			中断;
		情况 OP_QUIET:
		情况 'q':
			config->quiet = 1;
			中断;
		情况 OP_SEARCH:
		情况 's':
			config->op_q_search = 1;
			中断;
		情况 OP_UNREQUIRED:
		情况 't':
			(config->op_q_unrequired)++;
			中断;
		情况 OP_UPGRADES:
		情况 'u':
			config->op_q_upgrade = 1;
			中断;
		默认:
			返回 1;
	}
	返回 0;
}

静态 空 checkargs_query_display_opts(常量 字符 *opname) {
	invalid_opt(config->op_q_changelog, opname, "--changelog");
	invalid_opt(config->op_q_check, opname, "--check");
	invalid_opt(config->op_q_info, opname, "--info");
	invalid_opt(config->op_q_list, opname, "--list");
}

静态 空 checkargs_query_filter_opts(常量 字符 *opname) {
	invalid_opt(config->op_q_deps, opname, "--deps");
	invalid_opt(config->op_q_explicit, opname, "--explicit");
	invalid_opt(config->op_q_upgrade, opname, "--upgrade");
	invalid_opt(config->op_q_unrequired, opname, "--unrequired");
	invalid_opt(config->op_q_locality & PKG_LOCALITY_NATIVE, opname, "--native");
	invalid_opt(config->op_q_locality & PKG_LOCALITY_FOREIGN, opname, "--foreign");
}

静态 空 checkargs_query(空)
{
	如果(config->op_q_isfile) {
		invalid_opt(config->group, "--file", "--groups");
		invalid_opt(config->op_q_search, "--file", "--search");
		invalid_opt(config->op_q_owns, "--file", "--owns");
	} 否则 如果(config->op_q_search) {
		invalid_opt(config->group, "--search", "--groups");
		invalid_opt(config->op_q_owns, "--search", "--owns");
		checkargs_query_display_opts("--search");
		checkargs_query_filter_opts("--search");
	} 否则 如果(config->op_q_owns) {
		invalid_opt(config->group, "--owns", "--groups");
		checkargs_query_display_opts("--owns");
		checkargs_query_filter_opts("--owns");
	} 否则 如果(config->group) {
		checkargs_query_display_opts("--groups");
	}

	invalid_opt(config->op_q_deps && config->op_q_explicit, "--deps", "--explicit");
	invalid_opt((config->op_q_locality & PKG_LOCALITY_NATIVE) &&
				 (config->op_q_locality & PKG_LOCALITY_FOREIGN),
			"--native", "--foreign");
}

/* options common to -S -R -U */
静态 整数 parsearg_trans(整数 opt)
{
	开关(opt) {
		情况 OP_NODEPS:
		情况 'd':
			如果(config->flags & ALPM_TRANS_FLAG_NODEPVERSION) {
				config->flags |= ALPM_TRANS_FLAG_NODEPS;
			} 否则 {
				config->flags |= ALPM_TRANS_FLAG_NODEPVERSION;
			}
			中断;
		情况 OP_DBONLY:
			config->flags |= ALPM_TRANS_FLAG_DBONLY;
			config->flags |= ALPM_TRANS_FLAG_NOSCRIPTLET;
			config->flags |= ALPM_TRANS_FLAG_NOHOOKS;
			中断;
		情况 OP_NOPROGRESSBAR:
			config->noprogressbar = 1;
			中断;
		情况 OP_NOSCRIPTLET:
			config->flags |= ALPM_TRANS_FLAG_NOSCRIPTLET;
			中断;
		情况 OP_PRINT:
		情况 'p':
			config->print = 1;
			中断;
		情况 OP_PRINTFORMAT:
			config->print = 1;
			free(config->print_format);
			config->print_format = strdup(optarg);
			中断;
		情况 OP_ASSUMEINSTALLED:
			parsearg_util_addlist(&(config->assumeinstalled));
			中断;
		默认:
			返回 1;
	}
	返回 0;
}

静态 空 checkargs_trans(空)
{
	如果(config->print) {
		invalid_opt(config->flags & ALPM_TRANS_FLAG_DBONLY,
				"--print", "--dbonly");
		invalid_opt(config->flags & ALPM_TRANS_FLAG_NOSCRIPTLET,
				"--print", "--noscriptlet");
	}
}

静态 整数 parsearg_remove(整数 opt)
{
	如果(parsearg_trans(opt) == 0) {
		返回 0;
	}
	开关(opt) {
		情况 OP_CASCADE:
		情况 'c':
			config->flags |= ALPM_TRANS_FLAG_CASCADE;
			中断;
		情况 OP_NOSAVE:
		情况 'n':
			config->flags |= ALPM_TRANS_FLAG_NOSAVE;
			中断;
		情况 OP_RECURSIVE:
		情况 's':
			如果(config->flags & ALPM_TRANS_FLAG_RECURSE) {
				config->flags |= ALPM_TRANS_FLAG_RECURSEALL;
			} 否则 {
				config->flags |= ALPM_TRANS_FLAG_RECURSE;
			}
			中断;
		情况 OP_UNNEEDED:
		情况 'u':
			config->flags |= ALPM_TRANS_FLAG_UNNEEDED;
			中断;
		默认:
			返回 1;
	}
	返回 0;
}

静态 空 checkargs_remove(空)
{
	checkargs_trans();
	如果(config->flags & ALPM_TRANS_FLAG_NOSAVE) {
		invalid_opt(config->print, "--nosave", "--print");
		invalid_opt(config->flags & ALPM_TRANS_FLAG_DBONLY,
				"--nosave", "--dbonly");
	}
}

/* options common to -S -U */
静态 整数 parsearg_upgrade(整数 opt)
{
	如果(parsearg_trans(opt) == 0) {
		返回 0;
	}
	开关(opt) {
		情况 OP_OVERWRITE_FILES:
			parsearg_util_addlist(&(config->overwrite_files));
			中断;
		情况 OP_ASDEPS:
			config->flags |= ALPM_TRANS_FLAG_ALLDEPS;
			中断;
		情况 OP_ASEXPLICIT:
			config->flags |= ALPM_TRANS_FLAG_ALLEXPLICIT;
			中断;
		情况 OP_NEEDED:
			config->flags |= ALPM_TRANS_FLAG_NEEDED;
			中断;
		情况 OP_IGNORE:
			parsearg_util_addlist(&(config->ignorepkg));
			中断;
		情况 OP_IGNOREGROUP:
			parsearg_util_addlist(&(config->ignoregrp));
			中断;
		情况 OP_DOWNLOADONLY:
		情况 'w':
			config->op_s_downloadonly = 1;
			config->flags |= ALPM_TRANS_FLAG_DOWNLOADONLY;
			config->flags |= ALPM_TRANS_FLAG_NOCONFLICTS;
			中断;
		默认: 返回 1;
	}
	返回 0;
}

静态 空 checkargs_upgrade(空)
{
	checkargs_trans();
	invalid_opt(config->flags & ALPM_TRANS_FLAG_ALLDEPS
			&& config->flags & ALPM_TRANS_FLAG_ALLEXPLICIT,
			"--asdeps", "--asexplicit");
}

静态 整数 parsearg_files(整数 opt)
{
	如果(parsearg_trans(opt) == 0) {
		返回 0;
	}
	开关(opt) {
		情况 OP_LIST:
		情况 'l':
			config->op_q_list = 1;
			中断;
		情况 OP_REFRESH:
		情况 'y':
			(config->op_s_sync)++;
			中断;
		情况 OP_REGEX:
		情况 'x':
			config->op_f_regex = 1;
			中断;
		情况 OP_MACHINEREADABLE:
			config->op_f_machinereadable = 1;
			中断;
		情况 OP_QUIET:
		情况 'q':
			config->quiet = 1;
			中断;
		默认:
			返回 1;
	}
	返回 0;
}

静态 空 checkargs_files(空)
{
	如果(config->op_q_search) {
		invalid_opt(config->op_q_list, "--regex", "--list");
	}
}

静态 整数 parsearg_sync(整数 opt)
{
	如果(parsearg_upgrade(opt) == 0) {
		返回 0;
	}
	开关(opt) {
		情况 OP_CLEAN:
		情况 'c':
			(config->op_s_clean)++;
			中断;
		情况 OP_GROUPS:
		情况 'g':
			(config->group)++;
			中断;
		情况 OP_INFO:
		情况 'i':
			(config->op_s_info)++;
			中断;
		情况 OP_LIST:
		情况 'l':
			config->op_q_list = 1;
			中断;
		情况 OP_QUIET:
		情况 'q':
			config->quiet = 1;
			中断;
		情况 OP_SEARCH:
		情况 's':
			config->op_s_search = 1;
			中断;
		情况 OP_SYSUPGRADE:
		情况 'u':
			(config->op_s_upgrade)++;
			中断;
		情况 OP_REFRESH:
		情况 'y':
			(config->op_s_sync)++;
			中断;
		默认:
			返回 1;
	}
	返回 0;
}

静态 空 checkargs_sync(空)
{
	checkargs_upgrade();
	如果(config->op_s_clean) {
		invalid_opt(config->group, "--clean", "--groups");
		invalid_opt(config->op_s_info, "--clean", "--info");
		invalid_opt(config->op_q_list, "--clean", "--list");
		invalid_opt(config->op_s_sync, "--clean", "--refresh");
		invalid_opt(config->op_s_search, "--clean", "--search");
		invalid_opt(config->op_s_upgrade, "--clean", "--sysupgrade");
		invalid_opt(config->op_s_downloadonly, "--clean", "--downloadonly");
	} 否则 如果(config->op_s_info) {
		invalid_opt(config->group, "--info", "--groups");
		invalid_opt(config->op_q_list, "--info", "--list");
		invalid_opt(config->op_s_search, "--info", "--search");
		invalid_opt(config->op_s_upgrade, "--info", "--sysupgrade");
		invalid_opt(config->op_s_downloadonly, "--info", "--downloadonly");
	} 否则 如果(config->op_s_search) {
		invalid_opt(config->group, "--search", "--groups");
		invalid_opt(config->op_q_list, "--search", "--list");
		invalid_opt(config->op_s_upgrade, "--search", "--sysupgrade");
		invalid_opt(config->op_s_downloadonly, "--search", "--downloadonly");
	} 否则 如果(config->op_q_list) {
		invalid_opt(config->group, "--list", "--groups");
		invalid_opt(config->op_s_upgrade, "--list", "--sysupgrade");
		invalid_opt(config->op_s_downloadonly, "--list", "--downloadonly");
	} 否则 如果(config->group) {
		invalid_opt(config->op_s_upgrade, "--groups", "--sysupgrade");
		invalid_opt(config->op_s_downloadonly, "--groups", "--downloadonly");
	}
}

/** Parse command-line arguments for each operation.
 * @param argc argc
 * @param argv argv
 * @return 0 on success, 1 on error
 */
静态 整数 parseargs(整数 argc, 字符 *argv[])
{
	整数 opt;
	整数 option_index = 0;
	整数 result;
	常量 字符 *optstring = "DFQRSTUVb:cdefghiklmnopqr:stuvwxy";
	静态 常量 结构体 option opts[] =
	{
		{"database",   no_argument,       0, 'D'},
		{"files",      no_argument,       0, 'F'},
		{"query",      no_argument,       0, 'Q'},
		{"remove",     no_argument,       0, 'R'},
		{"sync",       no_argument,       0, 'S'},
		{"deptest",    no_argument,       0, 'T'}, /* used by makepkg */
		{"upgrade",    no_argument,       0, 'U'},
		{"version",    no_argument,       0, 'V'},
		{"help",       no_argument,       0, 'h'},

		{"dbpath",     required_argument, 0, OP_DBPATH},
		{"cascade",    no_argument,       0, OP_CASCADE},
		{"changelog",  no_argument,       0, OP_CHANGELOG},
		{"clean",      no_argument,       0, OP_CLEAN},
		{"nodeps",     no_argument,       0, OP_NODEPS},
		{"deps",       no_argument,       0, OP_DEPS},
		{"explicit",   no_argument,       0, OP_EXPLICIT},
		{"groups",     no_argument,       0, OP_GROUPS},
		{"info",       no_argument,       0, OP_INFO},
		{"check",      no_argument,       0, OP_CHECK},
		{"list",       no_argument,       0, OP_LIST},
		{"foreign",    no_argument,       0, OP_FOREIGN},
		{"native",     no_argument,       0, OP_NATIVE},
		{"nosave",     no_argument,       0, OP_NOSAVE},
		{"owns",       no_argument,       0, OP_OWNS},
		{"file",       no_argument,       0, OP_FILE},
		{"print",      no_argument,       0, OP_PRINT},
		{"quiet",      no_argument,       0, OP_QUIET},
		{"root",       required_argument, 0, OP_ROOT},
		{"sysroot",    required_argument, 0, OP_SYSROOT},
		{"recursive",  no_argument,       0, OP_RECURSIVE},
		{"search",     no_argument,       0, OP_SEARCH},
		{"regex",      no_argument,       0, OP_REGEX},
		{"machinereadable",      no_argument,       0, OP_MACHINEREADABLE},
		{"unrequired", no_argument,       0, OP_UNREQUIRED},
		{"upgrades",   no_argument,       0, OP_UPGRADES},
		{"sysupgrade", no_argument,       0, OP_SYSUPGRADE},
		{"unneeded",   no_argument,       0, OP_UNNEEDED},
		{"verbose",    no_argument,       0, OP_VERBOSE},
		{"downloadonly", no_argument,     0, OP_DOWNLOADONLY},
		{"refresh",    no_argument,       0, OP_REFRESH},
		{"noconfirm",  no_argument,       0, OP_NOCONFIRM},
		{"confirm",    no_argument,       0, OP_CONFIRM},
		{"config",     required_argument, 0, OP_CONFIG},
		{"ignore",     required_argument, 0, OP_IGNORE},
		{"assume-installed",     required_argument, 0, OP_ASSUMEINSTALLED},
		{"debug",      optional_argument, 0, OP_DEBUG},
		{"force",      no_argument,       0, OP_FORCE},
		{"overwrite",  required_argument, 0, OP_OVERWRITE_FILES},
		{"noprogressbar", no_argument,    0, OP_NOPROGRESSBAR},
		{"noscriptlet", no_argument,      0, OP_NOSCRIPTLET},
		{"ask",        required_argument, 0, OP_ASK},
		{"cachedir",   required_argument, 0, OP_CACHEDIR},
		{"hookdir",    required_argument, 0, OP_HOOKDIR},
		{"asdeps",     no_argument,       0, OP_ASDEPS},
		{"logfile",    required_argument, 0, OP_LOGFILE},
		{"ignoregroup", required_argument, 0, OP_IGNOREGROUP},
		{"needed",     no_argument,       0, OP_NEEDED},
		{"asexplicit",     no_argument,   0, OP_ASEXPLICIT},
		{"arch",       required_argument, 0, OP_ARCH},
		{"print-format", required_argument, 0, OP_PRINTFORMAT},
		{"gpgdir",     required_argument, 0, OP_GPGDIR},
		{"dbonly",     no_argument,       0, OP_DBONLY},
		{"color",      required_argument, 0, OP_COLOR},
		{"disable-download-timeout", no_argument, 0, OP_DISABLEDLTIMEOUT},
		{0, 0, 0, 0}
	};

	/* parse operation */
	当((opt = getopt_long(argc, argv, optstring, opts, &option_index)) != -1) {
		如果(opt == 0) {
			继续;
		} 否则 如果(opt == '?') {
			/* unknown option, getopt printed an error */
			返回 1;
		}
		parsearg_op(opt, 0);
	}

	如果(config->op == 0) {
		pm_printf(ALPM_LOG_ERROR, _("only one operation may be used at a time\n"));
		返回 1;
	}
	如果(config->help) {
		usage(config->op, mbasename(argv[0]));
		cleanup(0);
	}
	如果(config->version) {
		version();
		cleanup(0);
	}

	/* parse all other options */
	optind = 1;
	当((opt = getopt_long(argc, argv, optstring, opts, &option_index)) != -1) {
		如果(opt == 0) {
			继续;
		} 否则 如果(opt == '?') {
			/* this should have failed during first pass already */
			返回 1;
		} 否则 如果(parsearg_op(opt, 1) == 0) {
			/* opt is an operation */
			继续;
		}

		开关(config->op) {
			情况 PM_OP_DATABASE:
				result = parsearg_database(opt);
				中断;
			情况 PM_OP_QUERY:
				result = parsearg_query(opt);
				中断;
			情况 PM_OP_REMOVE:
				result = parsearg_remove(opt);
				中断;
			情况 PM_OP_SYNC:
				result = parsearg_sync(opt);
				中断;
			情况 PM_OP_UPGRADE:
				result = parsearg_upgrade(opt);
				中断;
			情况 PM_OP_FILES:
				result = parsearg_files(opt);
				中断;
			情况 PM_OP_DEPTEST:
			默认:
				result = 1;
				中断;
		}
		如果(result == 0) {
			继续;
		}

		/* fall back to global options */
		result = parsearg_global(opt);
		如果(result != 0) {
			如果(result == 1) {
			/* global option parsing failed, abort */
				如果(opt < OP_LONG_FLAG_MIN) {
					pm_printf(ALPM_LOG_ERROR, _("invalid option '-%c'\n"), opt);
				} 否则 {
					pm_printf(ALPM_LOG_ERROR, _("invalid option '--%s'\n"),
							opts[option_index].name);
				}
			}
			返回 1;
		}
	}

	当(optind < argc) {
		/* add the target to our target array */
		pm_targets = alpm_list_add(pm_targets, strdup(argv[optind]));
		optind++;
	}

	开关(config->op) {
		情况 PM_OP_DATABASE:
			checkargs_database();
			中断;
		情况 PM_OP_DEPTEST:
			/* no conflicting options */
			中断;
		情况 PM_OP_SYNC:
			checkargs_sync();
			中断;
		情况 PM_OP_QUERY:
			checkargs_query();
			中断;
		情况 PM_OP_REMOVE:
			checkargs_remove();
			中断;
		情况 PM_OP_UPGRADE:
			checkargs_upgrade();
			中断;
		情况 PM_OP_FILES:
			checkargs_files();
			中断;
		默认:
			中断;
	}

	返回 0;
}

/** Print command line to logfile.
 * @param argc
 * @param argv
 */
静态 空 cl_to_log(整数 argc, 字符 *argv[])
{
	字符 *cl_text = arg_to_string(argc, argv);
	如果(cl_text) {
		alpm_logaction(config->handle, PACMAN_CALLER_PREFIX,
				"Running '%s'\n", cl_text);
		free(cl_text);
	}
}

/** Main function.
 * @param argc
 * @param argv
 * @return A return code indicating success, failure, etc.
 */
整数 main(整数 argc, 字符 *argv[])
{
	整数 ret = 0;
	uid_t myuid = getuid();

	console_cursor_hide();
	install_segv_handler();

	/* i18n init */
#if defined(ENABLE_NLS)
	localize();
#endif

	/* set user agent for downloading */
	setuseragent();

	/* init config data */
	如果(!(config = config_new())) {
		/* config_new prints the appropriate error message */
		cleanup(1);
	}

	install_soft_interrupt_handler();

	如果(!isatty(fileno(stdout))) {
		/* disable progressbar if the output is redirected */
		config->noprogressbar = 1;
	} 否则 {
		/* install signal handler to update output width */
		install_winch_handler();
	}

	/* Priority of options:
	 * 1. command line
	 * 2. config file
	 * 3. compiled-in defaults
	 * However, we have to parse the command line first because a config file
	 * location can be specified here, so we need to make sure we prefer these
	 * options over the config file coming second.
	 */

	/* parse the command line */
	ret = parseargs(argc, argv);
	如果(ret != 0) {
		cleanup(ret);
	}

	/* check if we have sufficient permission for the requested operation */
	如果(myuid > 0 && needs_root()) {
		pm_printf(ALPM_LOG_ERROR, _("you cannot perform this operation unless you are root.\n"));
		cleanup(EXIT_FAILURE);
	}

	/* we support reading targets from stdin if a cmdline parameter is '-' */
	如果(alpm_list_find_str(pm_targets, "-")) {
		如果(!isatty(fileno(stdin))) {
			整数 target_found = 0;
			字符 *vdata, *line = NULL;
			size_t line_size = 0;
			ssize_t nread;

			/* remove the '-' from the list */
			pm_targets = alpm_list_remove_str(pm_targets, "-", &vdata);
			free(vdata);

			当((nread = getline(&line, &line_size, stdin)) != -1) {
				如果(line[nread - 1] == '\n') {
					/* remove trailing newline */
					line[nread - 1] = '\0';
				}
				如果(line[0] == '\0') {
					/* skip empty lines */
					继续;
				}
				如果(!alpm_list_append_strdup(&pm_targets, line)) {
					中断;
				}
				target_found = 1;
			}
			free(line);

			如果(ferror(stdin)) {
				pm_printf(ALPM_LOG_ERROR,
						_("failed to read arguments from stdin: (%s)\n"), strerror(errno));
				cleanup(EXIT_FAILURE);
			}

			如果(!freopen(ctermid(NULL), "r", stdin)) {
				pm_printf(ALPM_LOG_ERROR, _("failed to reopen stdin for reading: (%s)\n"),
						strerror(errno));
			}

			如果(!target_found) {
				pm_printf(ALPM_LOG_ERROR, _("argument '-' specified with empty stdin\n"));
				cleanup(1);
			}
		} 否则 {
			/* do not read stdin from terminal */
			pm_printf(ALPM_LOG_ERROR, _("argument '-' specified without input on stdin\n"));
			cleanup(1);
		}
	}

	pm_printf(ALPM_LOG_DEBUG, "pacman v%s - libalpm v%s\n", PACKAGE_VERSION, alpm_version());

	/* parse the config file */
	ret = parseconfig(config->configfile);
	如果(ret != 0) {
		cleanup(ret);
	}

	/* noask is meant to be non-interactive */
	如果(config->noask) {
		config->noconfirm = 1;
	}

	/* set up the print operations */
	如果(config->print && !config->op_s_clean) {
		config->noconfirm = 1;
		config->flags |= ALPM_TRANS_FLAG_NOCONFLICTS;
		config->flags |= ALPM_TRANS_FLAG_NOLOCK;
		/* Display only errors */
		config->logmask &= ~ALPM_LOG_WARNING;
	}

	如果(config->verbose > 0) {
		alpm_list_t *j;
		printf("Root      : %s\n", alpm_option_get_root(config->handle));
		printf("Conf File : %s\n", config->configfile);
		printf("DB Path   : %s\n", alpm_option_get_dbpath(config->handle));
		printf("Cache Dirs: ");
		循环(j = alpm_option_get_cachedirs(config->handle); j; j = alpm_list_next(j)) {
			printf("%s  ", (常量 字符 *)j->data);
		}
		printf("\n");
		printf("Hook Dirs : ");
		循环(j = alpm_option_get_hookdirs(config->handle); j; j = alpm_list_next(j)) {
			printf("%s  ", (常量 字符 *)j->data);
		}
		printf("\n");
		printf("Lock File : %s\n", alpm_option_get_lockfile(config->handle));
		printf("Log File  : %s\n", alpm_option_get_logfile(config->handle));
		printf("GPG Dir   : %s\n", alpm_option_get_gpgdir(config->handle));
		list_display("Targets   :", pm_targets, 0);
	}

	/* Log command line */
	如果(needs_root()) {
		cl_to_log(argc, argv);
	}

	/* start the requested operation */
	开关(config->op) {
		情况 PM_OP_DATABASE:
			ret = pacman_database(pm_targets);
			中断;
		情况 PM_OP_REMOVE:
			ret = pacman_remove(pm_targets);
			中断;
		情况 PM_OP_UPGRADE:
			ret = pacman_upgrade(pm_targets);
			中断;
		情况 PM_OP_QUERY:
			ret = pacman_query(pm_targets);
			中断;
		情况 PM_OP_SYNC:
			ret = pacman_sync(pm_targets);
			中断;
		情况 PM_OP_DEPTEST:
			ret = pacman_deptest(pm_targets);
			中断;
		情况 PM_OP_FILES:
			ret = pacman_files(pm_targets);
			中断;
		默认:
			pm_printf(ALPM_LOG_ERROR, _("no operation specified (use -h for help)\n"));
			ret = EXIT_FAILURE;
	}

	cleanup(ret);
	/* not reached */
	返回 EXIT_SUCCESS;
}
