/*
 *  conf.h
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
#ifndef PM_CONF_H
#define PM_CONF_H

#include <alpm.h>

类型定义 结构体 __colstr_t {
	常量 字符 *colon;
	常量 字符 *title;
	常量 字符 *repo;
	常量 字符 *version;
	常量 字符 *groups;
	常量 字符 *meta;
	常量 字符 *warn;
	常量 字符 *err;
	常量 字符 *faint;
	常量 字符 *nocolor;
} colstr_t;

类型定义 结构体 __config_repo_t {
	字符 *name;
	alpm_list_t *cache_servers;
	alpm_list_t *servers;
	整数 usage;
	整数 siglevel;
	整数 siglevel_mask;
} config_repo_t;

类型定义 结构体 __config_t {
	无符号 短整型 op;
	无符号 短整型 quiet;
	无符号 短整型 verbose;
	无符号 短整型 version;
	无符号 短整型 help;
	无符号 短整型 noconfirm;
	无符号 短整型 noprogressbar;
	无符号 短整型 logmask;
	无符号 短整型 print;
	无符号 短整型 checkspace;
	无符号 短整型 usesyslog;
	无符号 短整型 color;
	无符号 短整型 disable_dl_timeout;
	字符 *print_format;
	/* unfortunately, we have to keep track of paths both here and in the library
	 * because they can come from both the command line or config file, and we
	 * need to ensure we get the order of preference right. */
	字符 *configfile;
	字符 *rootdir;
	字符 *dbpath;
	字符 *logfile;
	字符 *gpgdir;
	字符 *sysroot;
	alpm_list_t *hookdirs;
	alpm_list_t *cachedirs;
	alpm_list_t *architectures;

	无符号 短整型 op_q_isfile;
	无符号 短整型 op_q_info;
	无符号 短整型 op_q_list;
	无符号 短整型 op_q_unrequired;
	无符号 短整型 op_q_deps;
	无符号 短整型 op_q_explicit;
	无符号 短整型 op_q_owns;
	无符号 短整型 op_q_search;
	无符号 短整型 op_q_changelog;
	无符号 短整型 op_q_upgrade;
	无符号 短整型 op_q_check;
	无符号 短整型 op_q_locality;

	无符号 短整型 op_s_clean;
	无符号 短整型 op_s_downloadonly;
	无符号 短整型 op_s_info;
	无符号 短整型 op_s_sync;
	无符号 短整型 op_s_search;
	无符号 短整型 op_s_upgrade;

	无符号 短整型 op_f_regex;
	无符号 短整型 op_f_machinereadable;

	无符号 短整型 group;
	无符号 短整型 noask;
	无符号 整数 ask;
	/* Bitfield of alpm_transflag_t */
	整数 flags;
	/* Bitfields of alpm_siglevel_t */
	整数 siglevel;
	整数 localfilesiglevel;
	整数 remotefilesiglevel;

	整数 siglevel_mask;
	整数 localfilesiglevel_mask;
	整数 remotefilesiglevel_mask;

	/* conf file options */
	/* I Love Candy! */
	无符号 短整型 chomp;
	/* format target pkg lists as table */
	无符号 短整型 verbosepkglists;
	/* number of parallel download streams */
	无符号 整数 parallel_downloads;
	/* select -Sc behavior */
	无符号 短整型 cleanmethod;
	alpm_list_t *holdpkg;
	alpm_list_t *ignorepkg;
	alpm_list_t *ignoregrp;
	alpm_list_t *assumeinstalled;
	alpm_list_t *noupgrade;
	alpm_list_t *noextract;
	alpm_list_t *overwrite_files;
	字符 *xfercommand;
	字符 **xfercommand_argv;
	size_t xfercommand_argc;

	/* our connection to libalpm */
	alpm_handle_t *handle;

	alpm_list_t *explicit_adds;
	alpm_list_t *explicit_removes;

	/* Color strings for output */
	colstr_t colstr;

	alpm_list_t *repos;
} config_t;

/* Operations */
枚举 {
	PM_OP_MAIN = 1,
	PM_OP_REMOVE,
	PM_OP_UPGRADE,
	PM_OP_QUERY,
	PM_OP_SYNC,
	PM_OP_DEPTEST,
	PM_OP_DATABASE,
	PM_OP_FILES
};

/* Long Operations */
枚举 {
	OP_LONG_FLAG_MIN = 1000,
	OP_NOCONFIRM,
	OP_CONFIRM,
	OP_CONFIG,
	OP_IGNORE,
	OP_DEBUG,
	OP_NOPROGRESSBAR,
	OP_NOSCRIPTLET,
	OP_ASK,
	OP_CACHEDIR,
	OP_HOOKDIR,
	OP_ASDEPS,
	OP_LOGFILE,
	OP_IGNOREGROUP,
	OP_NEEDED,
	OP_ASEXPLICIT,
	OP_ARCH,
	OP_PRINTFORMAT,
	OP_GPGDIR,
	OP_DBONLY,
	OP_FORCE,
	OP_OVERWRITE_FILES,
	OP_COLOR,
	OP_DBPATH,
	OP_CASCADE,
	OP_CHANGELOG,
	OP_CLEAN,
	OP_NODEPS,
	OP_DEPS,
	OP_EXPLICIT,
	OP_GROUPS,
	OP_HELP,
	OP_INFO,
	OP_CHECK,
	OP_LIST,
	OP_FOREIGN,
	OP_NATIVE,
	OP_NOSAVE,
	OP_OWNS,
	OP_FILE,
	OP_PRINT,
	OP_QUIET,
	OP_ROOT,
	OP_SYSROOT,
	OP_RECURSIVE,
	OP_SEARCH,
	OP_REGEX,
	OP_MACHINEREADABLE,
	OP_UNREQUIRED,
	OP_UPGRADES,
	OP_SYSUPGRADE,
	OP_UNNEEDED,
	OP_VERBOSE,
	OP_DOWNLOADONLY,
	OP_REFRESH,
	OP_ASSUMEINSTALLED,
	OP_DISABLEDLTIMEOUT
};

/* clean method */
枚举 {
	PM_CLEAN_KEEPINST = 1,
	PM_CLEAN_KEEPCUR = (1 << 1)
};

/** package locality */
枚举 {
	PKG_LOCALITY_UNSET = 0,
	PKG_LOCALITY_NATIVE = (1 << 0),
	PKG_LOCALITY_FOREIGN = (1 << 1)
};

枚举 {
	PM_COLOR_UNSET = 0,
	PM_COLOR_OFF,
	PM_COLOR_ON
};

/* global config variable */
外部 config_t *config;

空 enable_colors(整数 colors);
config_t *config_new(空);
整数 config_free(config_t *oldconfig);

空 config_repo_free(config_repo_t *repo);

整数 config_add_architecture(字符 *arch);
整数 parseconfig(常量 字符 *file);
整数 parseconfigfile(常量 字符 *file);
整数 setdefaults(config_t *c);
#endif /* PM_CONF_H */
