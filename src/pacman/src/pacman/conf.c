/*
 *  conf.c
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
#include <limits.h>
#include <locale.h> /* setlocale */
#include <fcntl.h> /* open */
#include <glob.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h> /* strdup */
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/utsname.h> /* uname */
#include <sys/wait.h>
#include <unistd.h>
#include <signal.h>

/* pacman */
#include "conf.h"
#include "ini.h"
#include "util.h"
#include "callback.h"

/* global config variable */
config_t *config = NULL;

#define NOCOLOR       "\033[0m"

#define BOLD          "\033[0;1m"

#define BLACK         "\033[0;30m"
#define RED           "\033[0;31m"
#define GREEN         "\033[0;32m"
#define YELLOW        "\033[0;33m"
#define BLUE          "\033[0;34m"
#define MAGENTA       "\033[0;35m"
#define CYAN          "\033[0;36m"
#define WHITE         "\033[0;37m"

#define BOLDBLACK     "\033[1;30m"
#define BOLDRED       "\033[1;31m"
#define BOLDGREEN     "\033[1;32m"
#define BOLDYELLOW    "\033[1;33m"
#define BOLDBLUE      "\033[1;34m"
#define BOLDMAGENTA   "\033[1;35m"
#define BOLDCYAN      "\033[1;36m"
#define BOLDWHITE     "\033[1;37m"
#define GREY46        "\033[38;5;243m"

空 enable_colors(整数 colors)
{
	colstr_t *colstr = &config->colstr;

	如果(colors == PM_COLOR_ON) {
		colstr->colon   = BOLDBLUE "::" BOLD " ";
		colstr->title   = BOLD;
		colstr->repo    = BOLDMAGENTA;
		colstr->version = BOLDGREEN;
		colstr->groups  = BOLDBLUE;
		colstr->meta    = BOLDCYAN;
		colstr->warn    = BOLDYELLOW;
		colstr->err     = BOLDRED;
		colstr->faint   = GREY46;
		colstr->nocolor = NOCOLOR;
	} 否则 {
		colstr->colon   = ":: ";
		colstr->title   = "";
		colstr->repo    = "";
		colstr->version = "";
		colstr->groups  = "";
		colstr->meta    = "";
		colstr->warn    = "";
		colstr->err     = "";
		colstr->faint   = "";
		colstr->nocolor = "";
	}
}

config_t *config_new(空)
{
	config_t *newconfig = calloc(1, 大小(config_t));
	如果(!newconfig) {
		pm_printf(ALPM_LOG_ERROR,
				_n("malloc failure: could not allocate %zu byte\n",
				   "malloc failure: could not allocate %zu bytes\n", 大小(config_t)),
				大小(config_t));
		返回 NULL;
	}
	/* defaults which may get overridden later */
	newconfig->op = PM_OP_MAIN;
	newconfig->logmask = ALPM_LOG_ERROR | ALPM_LOG_WARNING;
	newconfig->configfile = strdup(CONFFILE);
	如果(alpm_capabilities() & ALPM_CAPABILITY_SIGNATURES) {
		newconfig->siglevel = ALPM_SIG_PACKAGE | ALPM_SIG_PACKAGE_OPTIONAL |
			ALPM_SIG_DATABASE | ALPM_SIG_DATABASE_OPTIONAL;
		newconfig->localfilesiglevel = ALPM_SIG_USE_DEFAULT;
		newconfig->remotefilesiglevel = ALPM_SIG_USE_DEFAULT;
	}

	/* by default use 1 download stream */
	newconfig->parallel_downloads = 1;
	newconfig->colstr.colon   = ":: ";
	newconfig->colstr.title   = "";
	newconfig->colstr.repo    = "";
	newconfig->colstr.version = "";
	newconfig->colstr.groups  = "";
	newconfig->colstr.meta    = "";
	newconfig->colstr.warn    = "";
	newconfig->colstr.err     = "";
	newconfig->colstr.faint   = "";
	newconfig->colstr.nocolor = "";

	返回 newconfig;
}

整数 config_free(config_t *oldconfig)
{
	如果(oldconfig == NULL) {
		返回 -1;
	}

	alpm_list_free(oldconfig->explicit_adds);
	alpm_list_free(oldconfig->explicit_removes);

	alpm_list_free_inner(config->repos, (alpm_list_fn_free) config_repo_free);
	alpm_list_free(config->repos);

	FREELIST(oldconfig->holdpkg);
	FREELIST(oldconfig->ignorepkg);
	FREELIST(oldconfig->ignoregrp);
	FREELIST(oldconfig->assumeinstalled);
	FREELIST(oldconfig->noupgrade);
	FREELIST(oldconfig->noextract);
	FREELIST(oldconfig->overwrite_files);
	free(oldconfig->configfile);
	free(oldconfig->sysroot);
	free(oldconfig->rootdir);
	free(oldconfig->dbpath);
	free(oldconfig->logfile);
	free(oldconfig->gpgdir);
	FREELIST(oldconfig->hookdirs);
	FREELIST(oldconfig->cachedirs);
	free(oldconfig->xfercommand);
	free(oldconfig->print_format);
	FREELIST(oldconfig->architectures);
	wordsplit_free(oldconfig->xfercommand_argv);
	free(oldconfig);

	返回 0;
}

空 config_repo_free(config_repo_t *repo)
{
	如果(repo == NULL) {
		返回;
	}
	free(repo->name);
	FREELIST(repo->cache_servers);
	FREELIST(repo->servers);
	free(repo);
}

/** Helper function for download_with_xfercommand() */
静态 字符 *get_filename(常量 字符 *url)
{
	字符 *filename = strrchr(url, '/');
	如果(filename != NULL) {
		filename++;
	}
	返回 filename;
}

/** Helper function for download_with_xfercommand() */
静态 字符 *get_destfile(常量 字符 *path, 常量 字符 *filename)
{
	字符 *destfile;
	/* len = localpath len + filename len + null */
	size_t len = strlen(path) + strlen(filename) + 1;
	destfile = calloc(len, 大小(字符));
	snprintf(destfile, len, "%s%s", path, filename);

	返回 destfile;
}

/** Helper function for download_with_xfercommand() */
静态 字符 *get_tempfile(常量 字符 *path, 常量 字符 *filename)
{
	字符 *tempfile;
	/* len = localpath len + filename len + '.part' len + null */
	size_t len = strlen(path) + strlen(filename) + 6;
	tempfile = calloc(len, 大小(字符));
	snprintf(tempfile, len, "%s%s.part", path, filename);

	返回 tempfile;
}

/* system()/exec() hybrid function allowing exec()-style direct execution
 * of a command with the simplicity of system()
 * - not thread-safe
 * - errno may be set by fork(), pipe(), or execvp()
 */
静态 整数 systemvp(常量 字符 *file, 字符 *常量 argv[])
{
	整数 pid, err = 0, ret = -1, err_fd[2];
	sigset_t oldblock;
	结构体 sigaction sa_ign = { .sa_handler = SIG_IGN }, oldint, oldquit;

	如果(pipe(err_fd) != 0) {
		返回 -1;
	}

	sigaction(SIGINT, &sa_ign, &oldint);
	sigaction(SIGQUIT, &sa_ign, &oldquit);
	sigaddset(&sa_ign.sa_mask, SIGCHLD);
	sigprocmask(SIG_BLOCK, &sa_ign.sa_mask, &oldblock);

	pid = fork();

	/* child */
	如果(pid == 0) {
		close(err_fd[0]);
		fcntl(err_fd[1], F_SETFD, FD_CLOEXEC);

		/* restore signal handling for the child to inherit */
		sigaction(SIGINT, &oldint, NULL);
		sigaction(SIGQUIT, &oldquit, NULL);
		sigprocmask(SIG_SETMASK, &oldblock, NULL);

		execvp(file, argv);

		/* execvp failed, pass the error back to the parent */
		当(write(err_fd[1], &errno, 大小(errno)) == -1 && errno == EINTR);
		_Exit(127);
	}

	/* parent */
	close(err_fd[1]);

	如果(pid != -1)  {
		整数 wret;
		当((wret = waitpid(pid, &ret, 0)) == -1 && errno == EINTR);
		如果(wret > 0) {
			当(read(err_fd[0], &err, 大小(err)) == -1 && errno == EINTR);
		}
	} 否则 {
		/* fork failed, make sure errno is preserved after cleanup */
		err = errno;
	}

	close(err_fd[0]);

	sigaction(SIGINT, &oldint, NULL);
	sigaction(SIGQUIT, &oldquit, NULL);
	sigprocmask(SIG_SETMASK, &oldblock, NULL);

	如果(err) {
		errno = err;
		ret = -1;
	}

	返回 ret;
}

/** External fetch callback */
静态 整数 download_with_xfercommand(空 *ctx, 常量 字符 *url,
		常量 字符 *localpath, 整数 force)
{
	整数 ret = 0, retval;
	整数 usepart = 0;
	整数 cwdfd = -1;
	结构体 stat st;
	字符 *destfile, *tempfile, *filename;
	常量 字符 **argv;
	size_t i;

	(空)ctx;

	如果(!config->xfercommand_argv) {
		返回 -1;
	}

	filename = get_filename(url);
	如果(!filename) {
		返回 -1;
	}
	destfile = get_destfile(localpath, filename);
	tempfile = get_tempfile(localpath, filename);

	如果(force && stat(tempfile, &st) == 0) {
		unlink(tempfile);
	}
	如果(force && stat(destfile, &st) == 0) {
		unlink(destfile);
	}

	如果((argv = calloc(config->xfercommand_argc + 1, 大小(字符*))) == NULL) {
		size_t bytes = (config->xfercommand_argc + 1) * 大小(字符*);
		pm_printf(ALPM_LOG_ERROR,
				_n("malloc failure: could not allocate %zu byte\n",
				   "malloc failure: could not allocate %zu bytes\n",
					 bytes),
				bytes);
		跳转 cleanup;
	}

	循环(i = 0; i <= config->xfercommand_argc; i++) {
		常量 字符 *val = config->xfercommand_argv[i];
		如果(val && strcmp(val, "%o") == 0) {
			usepart = 1;
			val = tempfile;
		} 否则 如果(val && strcmp(val, "%u") == 0) {
			val = url;
		}
		argv[i] = val;
	}

	/* save the cwd so we can restore it later */
	做 {
		cwdfd = open(".", O_RDONLY);
	} 当(cwdfd == -1 && errno == EINTR);
	如果(cwdfd < 0) {
		pm_printf(ALPM_LOG_ERROR, _("could not get current working directory\n"));
	}

	/* cwd to the download directory */
	如果(chdir(localpath)) {
		pm_printf(ALPM_LOG_WARNING, _("could not chdir to download directory %s\n"), localpath);
		ret = -1;
		跳转 cleanup;
	}

	如果(config->logmask & ALPM_LOG_DEBUG) {
		字符 *cmd = arg_to_string(config->xfercommand_argc, (字符**)argv);
		如果(cmd) {
			pm_printf(ALPM_LOG_DEBUG, "running command: %s\n", cmd);
			free(cmd);
		}
	}
	retval = systemvp(argv[0], (字符**)argv);

	如果(retval == -1) {
		pm_printf(ALPM_LOG_WARNING, _("running XferCommand: fork failed!\n"));
		ret = -1;
	} 否则 如果(retval != 0) {
		/* download failed */
		pm_printf(ALPM_LOG_DEBUG, "XferCommand command returned non-zero status "
				"code (%d)\n", retval);
		ret = -1;
	} 否则 {
		/* download was successful */
		ret = 0;
		如果(usepart) {
			如果(rename(tempfile, destfile)) {
				pm_printf(ALPM_LOG_ERROR, _("could not rename %s to %s (%s)\n"),
						tempfile, destfile, strerror(errno));
				ret = -1;
			}
		}
	}

cleanup:
	/* restore the old cwd if we have it */
	如果(cwdfd >= 0) {
		如果(fchdir(cwdfd) != 0) {
			pm_printf(ALPM_LOG_ERROR, _("could not restore working directory (%s)\n"),
					strerror(errno));
		}
		close(cwdfd);
	}

	如果(ret == -1) {
		/* hack to let an user the time to cancel a download */
		sleep(2);
	}
	free(destfile);
	free(tempfile);
	free(argv);

	返回 ret;
}


整数 config_add_architecture(字符 *arch)
{
	如果(strcmp(arch, "auto") == 0) {
		结构体 utsname un;
		字符 *newarch;
		uname(&un);
		newarch = strdup(un.machine);
		free(arch);
		arch = newarch;
	}

	pm_printf(ALPM_LOG_DEBUG, "config: arch: %s\n", arch);
	config->architectures = alpm_list_add(config->architectures, arch);
	返回 0;
}

/**
 * Parse a string into long number. The input string has to be non-empty
 * and represent a number that fits long type.
 * @param value the string to parse
 * @param result pointer to long where the final result will be stored.
 *   This result is modified if the input string parsed successfully.
 * @return 0 in case if value parsed successfully, 1 otherwise.
 */
静态 整数 parse_number(字符 *value, 长整型 *result) {
	字符 *endptr;
	长整型 val;
	整数 invalid;

	errno = 0; /* To distinguish success/failure after call */
	val = strtol(value, &endptr, 10);
	invalid = (errno == ERANGE && (val == LONG_MAX || val == LONG_MIN))
		|| (*endptr != '\0')
		|| (endptr == value);

	如果(!invalid) {
		*result = val;
	}

	返回 invalid;
}

/**
 * Parse a signature verification level line.
 * @param values the list of parsed option values
 * @param storage location to store the derived signature level; any existing
 * value here is used as a starting point
 * @param file path to the config file
 * @param linenum current line number in file
 * @return 0 on success, 1 on any parsing error
 */
静态 整数 process_siglevel(alpm_list_t *values, 整数 *storage,
		整数 *storage_mask, 常量 字符 *file, 整数 linenum)
{
	整数 level = *storage, mask = *storage_mask;
	alpm_list_t *i;
	整数 ret = 0;

#define SLSET(sl) do { level |= (sl); mask |= (sl); } while(0)
#define SLUNSET(sl) do { level &= ~(sl); mask |= (sl); } while(0)

	/* Collapse the option names into a single bitmasked value */
	循环(i = values; i; i = alpm_list_next(i)) {
		常量 字符 *original = i->data, *value;
		整数 package = 0, database = 0;

		如果(strncmp(original, "Package", strlen("Package")) == 0) {
			/* only packages are affected, don't flip flags for databases */
			value = original + strlen("Package");
			package = 1;
		} 否则 如果(strncmp(original, "Database", strlen("Database")) == 0) {
			/* only databases are affected, don't flip flags for packages */
			value = original + strlen("Database");
			database = 1;
		} 否则 {
			/* no prefix, so anything found will affect both packages and dbs */
			value = original;
			package = database = 1;
		}

		/* now parse out and store actual flag if it is valid */
		如果(strcmp(value, "Never") == 0) {
			如果(package) {
				SLUNSET(ALPM_SIG_PACKAGE);
			}
			如果(database) {
				SLUNSET(ALPM_SIG_DATABASE);
			}
		} 否则 如果(strcmp(value, "Optional") == 0) {
			如果(package) {
				SLSET(ALPM_SIG_PACKAGE | ALPM_SIG_PACKAGE_OPTIONAL);
			}
			如果(database) {
				SLSET(ALPM_SIG_DATABASE | ALPM_SIG_DATABASE_OPTIONAL);
			}
		} 否则 如果(strcmp(value, "Required") == 0) {
			如果(package) {
				SLSET(ALPM_SIG_PACKAGE);
				SLUNSET(ALPM_SIG_PACKAGE_OPTIONAL);
			}
			如果(database) {
				SLSET(ALPM_SIG_DATABASE);
				SLUNSET(ALPM_SIG_DATABASE_OPTIONAL);
			}
		} 否则 如果(strcmp(value, "TrustedOnly") == 0) {
			如果(package) {
				SLUNSET(ALPM_SIG_PACKAGE_MARGINAL_OK | ALPM_SIG_PACKAGE_UNKNOWN_OK);
			}
			如果(database) {
				SLUNSET(ALPM_SIG_DATABASE_MARGINAL_OK | ALPM_SIG_DATABASE_UNKNOWN_OK);
			}
		} 否则 如果(strcmp(value, "TrustAll") == 0) {
			如果(package) {
				SLSET(ALPM_SIG_PACKAGE_MARGINAL_OK | ALPM_SIG_PACKAGE_UNKNOWN_OK);
			}
			如果(database) {
				SLSET(ALPM_SIG_DATABASE_MARGINAL_OK | ALPM_SIG_DATABASE_UNKNOWN_OK);
			}
		} 否则 {
			pm_printf(ALPM_LOG_ERROR,
					_("config file %s, line %d: invalid value for '%s' : '%s'\n"),
					file, linenum, "SigLevel", original);
			ret = 1;
		}
		level &= ~ALPM_SIG_USE_DEFAULT;
	}

#undef SLSET
#undef SLUNSET

	/* ensure we have sig checking ability and are actually turning it on */
	如果(!(alpm_capabilities() & ALPM_CAPABILITY_SIGNATURES) &&
			level & (ALPM_SIG_PACKAGE | ALPM_SIG_DATABASE)) {
		pm_printf(ALPM_LOG_ERROR,
				_("config file %s, line %d: '%s' option invalid, no signature support\n"),
				file, linenum, "SigLevel");
		ret = 1;
	}

	如果(!ret) {
		*storage = level;
		*storage_mask = mask;
	}
	返回 ret;
}

/**
 * Merge the package entries of two signature verification levels.
 * @param base initial siglevel
 * @param over overriding siglevel
 * @return merged siglevel
 */
静态 整数 merge_siglevel(整数 base, 整数 over, 整数 mask)
{
	返回 mask ? (over & mask) | (base & ~mask) : over;
}

静态 整数 process_cleanmethods(alpm_list_t *values,
		常量 字符 *file, 整数 linenum)
{
	alpm_list_t *i;
	循环(i = values; i; i = alpm_list_next(i)) {
		常量 字符 *value = i->data;
		如果(strcmp(value, "KeepInstalled") == 0) {
			config->cleanmethod |= PM_CLEAN_KEEPINST;
		} 否则 如果(strcmp(value, "KeepCurrent") == 0) {
			config->cleanmethod |= PM_CLEAN_KEEPCUR;
		} 否则 {
			pm_printf(ALPM_LOG_ERROR,
					_("config file %s, line %d: invalid value for '%s' : '%s'\n"),
					file, linenum, "CleanMethod", value);
			返回 1;
		}
	}
	返回 0;
}

/** Add repeating options such as NoExtract, NoUpgrade, etc to libalpm
 * settings. Refactored out of the parseconfig code since all of them did
 * the exact same thing and duplicated code.
 * @param ptr a pointer to the start of the multiple options
 * @param option the string (friendly) name of the option, used for messages
 * @param list the list to add the option to
 */
静态 空 setrepeatingoption(字符 *ptr, 常量 字符 *option,
		alpm_list_t **list)
{
	字符 *val, *saveptr = NULL;

	val = strtok_r(ptr, " ", &saveptr);
	当(val) {
		*list = alpm_list_add(*list, strdup(val));
		pm_printf(ALPM_LOG_DEBUG, "config: %s: %s\n", option, val);
		val = strtok_r(NULL, " ", &saveptr);
	}
}

静态 整数 _parse_options(常量 字符 *key, 字符 *value,
		常量 字符 *file, 整数 linenum)
{
	如果(value == NULL) {
		/* options without settings */
		如果(strcmp(key, "UseSyslog") == 0) {
			config->usesyslog = 1;
			pm_printf(ALPM_LOG_DEBUG, "config: usesyslog\n");
		} 否则 如果(strcmp(key, "ILoveCandy") == 0) {
			config->chomp = 1;
			pm_printf(ALPM_LOG_DEBUG, "config: chomp\n");
		} 否则 如果(strcmp(key, "VerbosePkgLists") == 0) {
			config->verbosepkglists = 1;
			pm_printf(ALPM_LOG_DEBUG, "config: verbosepkglists\n");
		} 否则 如果(strcmp(key, "CheckSpace") == 0) {
			config->checkspace = 1;
		} 否则 如果(strcmp(key, "Color") == 0) {
			如果(config->color == PM_COLOR_UNSET) {
				config->color = isatty(fileno(stdout)) ? PM_COLOR_ON : PM_COLOR_OFF;
				enable_colors(config->color);
			}
		} 否则 如果(strcmp(key, "NoProgressBar") == 0) {
			config->noprogressbar = 1;
		} 否则 如果(strcmp(key, "DisableDownloadTimeout") == 0) {
			config->disable_dl_timeout = 1;
		} 否则 {
			pm_printf(ALPM_LOG_WARNING,
					_("config file %s, line %d: directive '%s' in section '%s' not recognized.\n"),
					file, linenum, key, "options");
		}
	} 否则 {
		/* options with settings */
		如果(strcmp(key, "NoUpgrade") == 0) {
			setrepeatingoption(value, "NoUpgrade", &(config->noupgrade));
		} 否则 如果(strcmp(key, "NoExtract") == 0) {
			setrepeatingoption(value, "NoExtract", &(config->noextract));
		} 否则 如果(strcmp(key, "IgnorePkg") == 0) {
			setrepeatingoption(value, "IgnorePkg", &(config->ignorepkg));
		} 否则 如果(strcmp(key, "IgnoreGroup") == 0) {
			setrepeatingoption(value, "IgnoreGroup", &(config->ignoregrp));
		} 否则 如果(strcmp(key, "HoldPkg") == 0) {
			setrepeatingoption(value, "HoldPkg", &(config->holdpkg));
		} 否则 如果(strcmp(key, "CacheDir") == 0) {
			setrepeatingoption(value, "CacheDir", &(config->cachedirs));
		} 否则 如果(strcmp(key, "HookDir") == 0) {
			setrepeatingoption(value, "HookDir", &(config->hookdirs));
		} 否则 如果(strcmp(key, "Architecture") == 0) {
			alpm_list_t *i, *arches = NULL;
			setrepeatingoption(value, "Architecture", &arches);
			循环(i = arches; i; i = alpm_list_next(i)) {
				config_add_architecture(i->data);
			}
			alpm_list_free(arches);
		} 否则 如果(strcmp(key, "DBPath") == 0) {
			/* don't overwrite a path specified on the command line */
			如果(!config->dbpath) {
				config->dbpath = strdup(value);
				pm_printf(ALPM_LOG_DEBUG, "config: dbpath: %s\n", value);
			}
		} 否则 如果(strcmp(key, "RootDir") == 0) {
			/* don't overwrite a path specified on the command line */
			如果(!config->rootdir) {
				config->rootdir = strdup(value);
				pm_printf(ALPM_LOG_DEBUG, "config: rootdir: %s\n", value);
			}
		} 否则 如果(strcmp(key, "GPGDir") == 0) {
			如果(!config->gpgdir) {
				config->gpgdir = strdup(value);
				pm_printf(ALPM_LOG_DEBUG, "config: gpgdir: %s\n", value);
			}
		} 否则 如果(strcmp(key, "LogFile") == 0) {
			如果(!config->logfile) {
				config->logfile = strdup(value);
				pm_printf(ALPM_LOG_DEBUG, "config: logfile: %s\n", value);
			}
		} 否则 如果(strcmp(key, "XferCommand") == 0) {
			字符 **c;
			如果((config->xfercommand_argv = wordsplit(value)) == NULL) {
				pm_printf(ALPM_LOG_ERROR,
						_("config file %s, line %d: invalid value for '%s' : '%s'\n"),
						file, linenum, "XferCommand", value);
				返回 1;
			}
			config->xfercommand_argc = 0;
			循环(c = config->xfercommand_argv; *c; c++) {
				config->xfercommand_argc++;
			}
			config->xfercommand = strdup(value);
			pm_printf(ALPM_LOG_DEBUG, "config: xfercommand: %s\n", value);
		} 否则 如果(strcmp(key, "CleanMethod") == 0) {
			alpm_list_t *methods = NULL;
			setrepeatingoption(value, "CleanMethod", &methods);
			如果(process_cleanmethods(methods, file, linenum)) {
				FREELIST(methods);
				返回 1;
			}
			FREELIST(methods);
		} 否则 如果(strcmp(key, "SigLevel") == 0) {
			alpm_list_t *values = NULL;
			setrepeatingoption(value, "SigLevel", &values);
			如果(process_siglevel(values, &config->siglevel,
						&config->siglevel_mask, file, linenum)) {
				FREELIST(values);
				返回 1;
			}
			FREELIST(values);
		} 否则 如果(strcmp(key, "LocalFileSigLevel") == 0) {
			alpm_list_t *values = NULL;
			setrepeatingoption(value, "LocalFileSigLevel", &values);
			如果(process_siglevel(values, &config->localfilesiglevel,
						&config->localfilesiglevel_mask, file, linenum)) {
				FREELIST(values);
				返回 1;
			}
			FREELIST(values);
		} 否则 如果(strcmp(key, "RemoteFileSigLevel") == 0) {
			alpm_list_t *values = NULL;
			setrepeatingoption(value, "RemoteFileSigLevel", &values);
			如果(process_siglevel(values, &config->remotefilesiglevel,
						&config->remotefilesiglevel_mask, file, linenum)) {
				FREELIST(values);
				返回 1;
			}
			FREELIST(values);
		} 否则 如果(strcmp(key, "ParallelDownloads") == 0) {
			长整型 number;
			整数 err;

			err = parse_number(value, &number);
			如果(err) {
				pm_printf(ALPM_LOG_ERROR,
						_("config file %s, line %d: invalid value for '%s' : '%s'\n"),
						file, linenum, "ParallelDownloads", value);
				返回 1;
			}

			如果(number < 1) {
				pm_printf(ALPM_LOG_ERROR,
						_("config file %s, line %d: value for '%s' has to be positive : '%s'\n"),
						file, linenum, "ParallelDownloads", value);
				返回 1;
			}

			如果(number > INT_MAX) {
				pm_printf(ALPM_LOG_ERROR,
						_("config file %s, line %d: value for '%s' is too large : '%s'\n"),
						file, linenum, "ParallelDownloads", value);
				返回 1;
			}

			config->parallel_downloads = number;
		} 否则 {
			pm_printf(ALPM_LOG_WARNING,
					_("config file %s, line %d: directive '%s' in section '%s' not recognized.\n"),
					file, linenum, key, "options");
		}

	}
	返回 0;
}

静态 字符 *replace_server_vars(config_t *c, config_repo_t *r, 常量 字符 *s)
{
	如果(c->architectures == NULL && strstr(s, "$arch")) {
		pm_printf(ALPM_LOG_ERROR,
				_("mirror '%s' contains the '%s' variable, but no '%s' is defined.\n"),
				s, "$arch", "Architecture");
		返回 NULL;
	}

	/* use first specified architecture */
	如果(c->architectures) {
		字符 *temp, *replaced;
		alpm_list_t *i = config->architectures;
		常量 字符 *arch = i->data;

		replaced = strreplace(s, "$arch", arch);

		temp = replaced;
		replaced = strreplace(temp, "$repo", r->name);
		free(temp);

		返回 replaced;
	} 否则 {
		返回 strreplace(s, "$repo", r->name);
	}
}

静态 整数 replace_server_list_vars(config_t *c, config_repo_t *r, alpm_list_t *list)
{
	alpm_list_t *i;
	循环(i = list; i; i = i->next) {
		字符 *newurl = replace_server_vars(c, r, i->data);
		如果(newurl == NULL) {
			返回 -1;
		} 否则 {
			free(i->data);
			i->data = newurl;
		}
	}
	返回 0;
}

静态 整数 register_repo(config_repo_t *repo)
{
	alpm_list_t *i;
	alpm_db_t *db;

	db = alpm_register_syncdb(config->handle, repo->name, repo->siglevel);
	如果(db == NULL) {
		pm_printf(ALPM_LOG_ERROR, _("could not register '%s' database (%s)\n"),
				repo->name, alpm_strerror(alpm_errno(config->handle)));
		返回 1;
	}

	pm_printf(ALPM_LOG_DEBUG, "setting usage of %d for %s repository\n",
			repo->usage, repo->name);
	alpm_db_set_usage(db, repo->usage);

	循环(i = repo->cache_servers; i; i = alpm_list_next(i)) {
		常量 字符 *value = i->data;
		如果(alpm_db_add_cache_server(db, value) != 0) {
			/* pm_errno is set by alpm_db_setserver */
			pm_printf(ALPM_LOG_ERROR, _("could not add cache server URL to database '%s': %s (%s)\n"),
					alpm_db_get_name(db), value, alpm_strerror(alpm_errno(config->handle)));
			返回 1;
		}
	}
	循环(i = repo->servers; i; i = alpm_list_next(i)) {
		常量 字符 *value = i->data;
		如果(alpm_db_add_server(db, value) != 0) {
			/* pm_errno is set by alpm_db_setserver */
			pm_printf(ALPM_LOG_ERROR, _("could not add server URL to database '%s': %s (%s)\n"),
					alpm_db_get_name(db), value, alpm_strerror(alpm_errno(config->handle)));
			返回 1;
		}
	}

	返回 0;
}

/** Sets up libalpm global stuff in one go. Called after the command line
 * and initial config file parsing. Once this is complete, we can see if any
 * paths were defined. If a rootdir was defined and nothing else, we want all
 * of our paths to live under the rootdir that was specified. Safe to call
 * multiple times (will only do anything the first time).
 */
静态 整数 setup_libalpm(空)
{
	整数 ret = 0;
	alpm_errno_t err;
	alpm_handle_t *handle;
	alpm_list_t *i;

	pm_printf(ALPM_LOG_DEBUG, "setup_libalpm called\n");

	/* initialize library */
	handle = alpm_initialize(config->rootdir, config->dbpath, &err);
	如果(!handle) {
		pm_printf(ALPM_LOG_ERROR, _("failed to initialize alpm library:\n(root: %s, dbpath: %s)\n%s\n"),
		        config->rootdir, config->dbpath, alpm_strerror(err));
		如果(err == ALPM_ERR_DB_VERSION) {
			fprintf(stderr, _("try running 数据库升级\n"));
		}
		返回 -1;
	}
	config->handle = handle;

	alpm_option_set_logcb(handle, cb_log, NULL);
	alpm_option_set_dlcb(handle, cb_download, NULL);
	alpm_option_set_eventcb(handle, cb_event, NULL);
	alpm_option_set_questioncb(handle, cb_question, NULL);
	alpm_option_set_progresscb(handle, cb_progress, NULL);

	如果(config->op == PM_OP_FILES) {
		alpm_option_set_dbext(handle, ".files");
	}

	ret = alpm_option_set_logfile(handle, config->logfile);
	如果(ret != 0) {
		pm_printf(ALPM_LOG_ERROR, _("problem setting logfile '%s' (%s)\n"),
				config->logfile, alpm_strerror(alpm_errno(handle)));
		返回 ret;
	}

	/* Set GnuPG's home directory. This is not relative to rootdir, even if
	 * rootdir is defined. Reasoning: gpgdir contains configuration data. */
	ret = alpm_option_set_gpgdir(handle, config->gpgdir);
	如果(ret != 0) {
		pm_printf(ALPM_LOG_ERROR, _("problem setting gpgdir '%s' (%s)\n"),
				config->gpgdir, alpm_strerror(alpm_errno(handle)));
		返回 ret;
	}

	/* Set user hook directory. This is not relative to rootdir, even if
	 * rootdir is defined. Reasoning: hookdir contains configuration data. */
	/* add hook directories 1-by-1 to avoid overwriting the system directory */
	循环(i = config->hookdirs; i; i = alpm_list_next(i)) {
		如果((ret = alpm_option_add_hookdir(handle, i->data)) != 0) {
			pm_printf(ALPM_LOG_ERROR, _("problem adding hookdir '%s' (%s)\n"),
					(字符 *) i->data, alpm_strerror(alpm_errno(handle)));
			返回 ret;
		}
	}

	alpm_option_set_cachedirs(handle, config->cachedirs);

	alpm_option_set_overwrite_files(handle, config->overwrite_files);

	alpm_option_set_default_siglevel(handle, config->siglevel);

	alpm_option_set_local_file_siglevel(handle, config->localfilesiglevel);
	alpm_option_set_remote_file_siglevel(handle, config->remotefilesiglevel);

	循环(i = config->repos; i; i = alpm_list_next(i)) {
		register_repo(i->data);
	}

	如果(config->xfercommand) {
		alpm_option_set_fetchcb(handle, download_with_xfercommand, NULL);
	} 否则 如果(!(alpm_capabilities() & ALPM_CAPABILITY_DOWNLOADER)) {
		pm_printf(ALPM_LOG_WARNING, _("no '%s' configured\n"), "XferCommand");
	}

	alpm_option_set_architectures(handle, config->architectures);
	alpm_option_set_checkspace(handle, config->checkspace);
	alpm_option_set_usesyslog(handle, config->usesyslog);

	alpm_option_set_ignorepkgs(handle, config->ignorepkg);
	alpm_option_set_ignoregroups(handle, config->ignoregrp);
	alpm_option_set_noupgrades(handle, config->noupgrade);
	alpm_option_set_noextracts(handle, config->noextract);

	alpm_option_set_disable_dl_timeout(handle, config->disable_dl_timeout);
	alpm_option_set_parallel_downloads(handle, config->parallel_downloads);

	循环(i = config->assumeinstalled; i; i = i->next) {
		字符 *entry = i->data;
		alpm_depend_t *dep = alpm_dep_from_string(entry);
		如果(!dep) {
			返回 1;
		}
		pm_printf(ALPM_LOG_DEBUG, "parsed assume installed: %s %s\n", dep->name, dep->version);

		ret = alpm_option_add_assumeinstalled(handle, dep);
		alpm_dep_free(dep);
		如果(ret) {
			pm_printf(ALPM_LOG_ERROR, _("Failed to pass %s entry to libalpm"), "assume-installed");
			返回 ret;
		}
	 }

	返回 0;
}

/**
 * Allows parsing in advance of an entire config section before we start
 * calling library methods.
 */
结构体 section_t {
	常量 字符 *name;
	config_repo_t *repo;
	整数 depth;
};

静态 整数 process_usage(alpm_list_t *values, 整数 *usage,
		常量 字符 *file, 整数 linenum)
{
	alpm_list_t *i;
	整数 level = *usage;
	整数 ret = 0;

	循环(i = values; i; i = i->next) {
		字符 *key = i->data;

		如果(strcmp(key, "Sync") == 0) {
			level |= ALPM_DB_USAGE_SYNC;
		} 否则 如果(strcmp(key, "Search") == 0) {
			level |= ALPM_DB_USAGE_SEARCH;
		} 否则 如果(strcmp(key, "Install") == 0) {
			level |= ALPM_DB_USAGE_INSTALL;
		} 否则 如果(strcmp(key, "Upgrade") == 0) {
			level |= ALPM_DB_USAGE_UPGRADE;
		} 否则 如果(strcmp(key, "All") == 0) {
			level |= ALPM_DB_USAGE_ALL;
		} 否则 {
			pm_printf(ALPM_LOG_ERROR,
					_("config file %s, line %d: '%s' option '%s' not recognized\n"),
					file, linenum, "Usage", key);
			ret = 1;
		}
	}

	*usage = level;

	返回 ret;
}


静态 整数 _parse_repo(常量 字符 *key, 字符 *value, 常量 字符 *file,
		整数 line, 结构体 section_t *section)
{
	整数 ret = 0;
	config_repo_t *repo = section->repo;

#define CHECK_VALUE(val) do { \
	if(!val) { \
		pm_printf(ALPM_LOG_ERROR, _("config file %s, line %d: directive '%s' needs a value\n"), \
				file, line, key); \
		return 1; \
	} \
} while(0)

	如果(strcmp(key, "CacheServer") == 0) {
		CHECK_VALUE(value);
		repo->cache_servers = alpm_list_add(repo->cache_servers, strdup(value));
	} 否则 如果(strcmp(key, "Server") == 0) {
		CHECK_VALUE(value);
		repo->servers = alpm_list_add(repo->servers, strdup(value));
	} 否则 如果(strcmp(key, "SigLevel") == 0) {
		CHECK_VALUE(value);
		alpm_list_t *values = NULL;
		setrepeatingoption(value, "SigLevel", &values);
		如果(values) {
			ret = process_siglevel(values, &repo->siglevel,
					&repo->siglevel_mask, file, line);
			FREELIST(values);
		}
	} 否则 如果(strcmp(key, "Usage") == 0) {
		CHECK_VALUE(value);
		alpm_list_t *values = NULL;
		setrepeatingoption(value, "Usage", &values);
		如果(values) {
			如果(process_usage(values, &repo->usage, file, line)) {
				FREELIST(values);
				返回 1;
			}
			FREELIST(values);
		}
	} 否则 {
		pm_printf(ALPM_LOG_WARNING,
				_("config file %s, line %d: directive '%s' in section '%s' not recognized.\n"),
				file, line, key, repo->name);
	}

#undef CHECK_VALUE

	返回 ret;
}

静态 整数 _parse_directive(常量 字符 *file, 整数 linenum, 常量 字符 *name,
		字符 *key, 字符 *value, 空 *data);

静态 字符 *escape_chars(常量 字符 *pattern, 常量 字符 *escape)
{
	size_t escape_len, len, pattern_chars;
	常量 字符 *c;
	字符 *escaped, *e;

	如果(pattern == NULL || escape == NULL) {
		返回 NULL;
	}

	len = strlen(pattern);
	escape_len = strlen(escape);
	pattern_chars = 0;
	循环(c = pattern; *c; c++) {
		如果(memchr(escape, *c, escape_len)) {
			pattern_chars++;
		}
	}

	如果(pattern_chars == 0) {
		返回 strdup(pattern);
	}

	/* allocate new string with overflow check */
	如果(SIZE_MAX - len < pattern_chars
			|| !(escaped = malloc(len + pattern_chars))) {
		errno = ENOMEM;
		返回 NULL;
	}

	循环(c = pattern, e = escaped; *c; c++, e++) {
		如果(memchr(escape, *c, escape_len)) {
			*e = '\\';
			e++;
		}
		*e = *c;
	}
	*e = '\0';

	返回 escaped;
}

静态 字符 *escape_glob_pattern(常量 字符 *pattern)
{
	返回 escape_chars(pattern, "\\*?[");
}

静态 字符 *prepend_dir(常量 字符 *dir, 常量 字符 *path)
{
	如果(dir == NULL) {
		返回 strdup(path);
	} 否则 {
		字符 *newpath;
		size_t dlen = strlen(dir);
		常量 字符 *sep = dlen && dir[dlen - 1] == '/' ? "" : "/";
		当(path[0] == '/') { path++; }
		返回 pm_asprintf(&newpath, "%s%s%s", dir, sep, path) == -1 ? NULL : newpath;
	}
}

静态 整数 globdir(常量 字符 *dir, 常量 字符 *pattern, 整数 flags,
		整数 (*errfunc) (常量 字符 *epath, 整数 eerrno), glob_t *globbuf)
{
	整数 gret;
	字符 *fullpattern = NULL, *escaped_dir = NULL;

	如果(dir == NULL) {
		返回 glob(pattern, flags, errfunc, globbuf);
	}

	如果((escaped_dir = escape_glob_pattern(dir)) == NULL) {
		跳转 nospace;
	}

	如果(flags & GLOB_NOESCAPE) {
		/* "disable" backslash escaping by escaping any backlashes */
		字符 *escaped_pattern = escape_chars(pattern, "\\");
		如果(escaped_pattern == NULL) {
			跳转 nospace;
		}
		fullpattern = prepend_dir(escaped_dir, escaped_pattern);
		free(escaped_pattern);
		flags &= ~GLOB_NOESCAPE;
	} 否则 {
		fullpattern = prepend_dir(escaped_dir, pattern);
	}

	如果(fullpattern == NULL) {
		跳转 nospace;
	}

	gret = glob(fullpattern, flags, errfunc, globbuf);
	free(escaped_dir);
	free(fullpattern);
	返回 gret;

nospace:
	free(escaped_dir);
	free(fullpattern);
	返回 GLOB_NOSPACE;
}

静态 整数 process_include(常量 字符 *value, 空 *data,
		常量 字符 *file, 整数 linenum)
{
	glob_t globbuf;
	整数 globret, ret = 0;
	size_t gindex;
	结构体 section_t *section = data;
	静态 常量 整数 config_max_recursion = 10;

	如果(value == NULL) {
		pm_printf(ALPM_LOG_ERROR, _("config file %s, line %d: directive '%s' needs a value\n"),
				file, linenum, "Include");
		返回 1;
	}

	如果(section->depth >= config_max_recursion) {
		pm_printf(ALPM_LOG_ERROR,
				_("config parsing exceeded max recursion depth of %d.\n"),
				config_max_recursion);
		返回 1;
	}

	section->depth++;

	/* Ignore include failures... assume non-critical */
	globret = globdir(config->sysroot, value, GLOB_NOCHECK, NULL, &globbuf);
	开关(globret) {
		情况 GLOB_NOSPACE:
			pm_printf(ALPM_LOG_DEBUG,
					"config file %s, line %d: include globbing out of space\n",
					file, linenum);
			中断;
		情况 GLOB_ABORTED:
			pm_printf(ALPM_LOG_DEBUG,
					"config file %s, line %d: include globbing read error for %s\n",
					file, linenum, value);
			中断;
		情况 GLOB_NOMATCH:
			pm_printf(ALPM_LOG_DEBUG,
					"config file %s, line %d: no include found for %s\n",
					file, linenum, value);
			中断;
		默认:
			循环(gindex = 0; gindex < globbuf.gl_pathc; gindex++) {
				pm_printf(ALPM_LOG_DEBUG, "config file %s, line %d: including %s\n",
						file, linenum, globbuf.gl_pathv[gindex]);
				ret = parse_ini(globbuf.gl_pathv[gindex], _parse_directive, data);
				如果(ret) {
					跳转 cleanup;
				}
			}
			中断;
	}

cleanup:
	section->depth--;
	globfree(&globbuf);
	返回 ret;
}

静态 整数 _parse_directive(常量 字符 *file, 整数 linenum, 常量 字符 *name,
		字符 *key, 字符 *value, 空 *data)
{
	结构体 section_t *section = data;
	如果(!name && !key && !value) {
		pm_printf(ALPM_LOG_ERROR, _("config file %s could not be read: %s\n"),
				file, strerror(errno));
		返回 1;
	} 否则 如果(!key && !value) {
		section->name = name;
		pm_printf(ALPM_LOG_DEBUG, "config: new section '%s'\n", name);
		如果(strcmp(name, "options") == 0) {
			section->repo = NULL;
		} 否则 {
			section->repo = calloc(大小(config_repo_t), 1);
			section->repo->name = strdup(name);
			section->repo->siglevel = ALPM_SIG_USE_DEFAULT;
			section->repo->usage = 0;
			config->repos = alpm_list_add(config->repos, section->repo);
		}
		返回 0;
	}

	如果(strcmp(key, "Include") == 0) {
		返回 process_include(value, data, file, linenum);
	}

	如果(section->name == NULL) {
		pm_printf(ALPM_LOG_ERROR, _("config file %s, line %d: All directives must belong to a section.\n"),
				file, linenum);
		返回 1;
	}

	如果(!section->repo) {
		/* we are either in options ... */
		返回 _parse_options(key, value, file, linenum);
	} 否则 {
		/* ... or in a repo section */
		返回 _parse_repo(key, value, file, linenum, section);
	}
}

静态 整数 prepend_sysroot(config_t *c)
{
	alpm_list_t *i;

	如果(c->sysroot == NULL) {
		返回 0;
	}

#define SETSYSROOT(opt) \
  if(opt) { \
    char *n = prepend_dir(c->sysroot, opt);\
    if(n == NULL) { return -1; } \
    else { free(opt); opt = n; } \
  }

	SETSYSROOT(c->rootdir);
	SETSYSROOT(c->dbpath);
	SETSYSROOT(c->logfile);
	SETSYSROOT(c->gpgdir);
	循环(i = c->cachedirs; i; i = i->next) {
		SETSYSROOT(i->data);
	}
	循环(i = c->hookdirs; i; i = i->next) {
		SETSYSROOT(i->data);
	}

	循环(i = c->repos; i; i = i->next) {
		config_repo_t *r = i->data;
		alpm_list_t *j;
		循环(j = r->servers; j; j = j->next) {
			如果(strncmp("file://", j->data, 7) == 0) {
				字符 *newdir = NULL, *newurl = NULL, *oldurl = j->data;
				常量 字符 *olddir = oldurl + 7;
				如果((newdir = prepend_dir(c->sysroot, olddir)) == NULL
						|| (pm_asprintf(&newurl, "file://%s", newdir)) == -1) {
					free(newdir);
					free(newurl);
					返回 -1;
				}
				free(newdir);
				free(j->data);
				j->data = newurl;
			}
		}
	}

#undef SETSYSROOT

	返回 0;
}

整数 setdefaults(config_t *c)
{
	alpm_list_t *i;

#define SETDEFAULT(opt, val) if(!opt) { opt = val; if(!opt) { return -1; } }

	如果(c->rootdir) {
		字符* rootdir = strdup(c->rootdir);
		整数 rootdir_len = strlen(rootdir);
		/* This removes trailing slashes from the root directory */
		如果(rootdir[rootdir_len-1] == '/'){
			rootdir[rootdir_len-1] = '\0';
		}
		字符 path[PATH_MAX];
		如果(!c->dbpath) {
			字符* ppath;
			snprintf(path, PATH_MAX, "%s/%s", rootdir, &DBPATH[1]);
			ppath = strdup(path);
			如果(ppath == NULL) {
				free(rootdir);
				返回 -1;
			}
			SETDEFAULT(c->dbpath, ppath);
		}
		如果(!c->logfile) {
			字符* ppath;
			snprintf(path, PATH_MAX, "%s/%s", rootdir, &LOGFILE[1]);
			ppath = strdup(path);
			如果(ppath == NULL) {
				free(rootdir);
				返回 -1;
			}
			SETDEFAULT(c->logfile, ppath);
		}
		free(rootdir);
	} 否则 {
		SETDEFAULT(c->rootdir, strdup(ROOTDIR));
		SETDEFAULT(c->dbpath, strdup(DBPATH));
	}

	SETDEFAULT(c->logfile, strdup(LOGFILE));
	SETDEFAULT(c->gpgdir, strdup(GPGDIR));
	SETDEFAULT(c->cachedirs, alpm_list_add(NULL, strdup(CACHEDIR)));
	SETDEFAULT(c->hookdirs, alpm_list_add(NULL, strdup(HOOKDIR)));
	SETDEFAULT(c->cleanmethod, PM_CLEAN_KEEPINST);

	c->localfilesiglevel = merge_siglevel(c->siglevel,
			c->localfilesiglevel, c->localfilesiglevel_mask);
	c->remotefilesiglevel = merge_siglevel(c->siglevel,
			c->remotefilesiglevel, c->remotefilesiglevel_mask);

	循环(i = c->repos; i; i = i->next) {
		config_repo_t *r = i->data;
		SETDEFAULT(r->usage, ALPM_DB_USAGE_ALL);
		r->siglevel = merge_siglevel(c->siglevel, r->siglevel, r->siglevel_mask);
		如果(replace_server_list_vars(c, r, r->cache_servers) == -1
				|| replace_server_list_vars(c, r, r->servers) == -1) {
			返回 -1;
		}
	}

#undef SETDEFAULT

	prepend_sysroot(c);

	返回 0;
}

整数 parseconfigfile(常量 字符 *file)
{
	结构体 section_t section = {0};
	字符 *realfile;
	如果((realfile = prepend_dir(config->sysroot, file)) == NULL) {
		返回 -1;
	}
	pm_printf(ALPM_LOG_DEBUG, "config: attempting to read file %s\n", realfile);
	free(config->configfile);
	config->configfile = realfile;
	返回 parse_ini(realfile, _parse_directive, &section);
}

/** Parse a configuration file.
 * @param file path to the config file
 * @return 0 on success, non-zero on error
 */
整数 parseconfig(常量 字符 *file)
{
	整数 ret;
	如果((ret = parseconfigfile(file))) {
		返回 ret;
	}
	如果((ret = setdefaults(config))) {
		返回 ret;
	}
	pm_printf(ALPM_LOG_DEBUG, "config: finished parsing %s\n", file);
	如果((ret = setup_libalpm())) {
		返回 ret;
	}
	alpm_list_free_inner(config->repos, (alpm_list_fn_free) config_repo_free);
	alpm_list_free(config->repos);
	config->repos = NULL;
	返回 ret;
}
