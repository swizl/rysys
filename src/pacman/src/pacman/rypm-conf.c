/*
 *  rypm-conf.c - parse pacman configuration files
 *
 *  Copyright (c) 2013-2024 Pacman Development Team <pacman-dev@lists.archlinux.org>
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

#include <getopt.h>
#include <string.h>
#include "conf.h"
#include "util.h"

常量 字符 *myname = "包管理配置", *myver = "1.0.0";

alpm_list_t *directives = NULL;
字符 sep = '\n', *repo_name = NULL;
常量 字符 *config_file = NULL;
整数 repo_list = 0, verbose = 0;

静态 空 清理(空)
{
	alpm_list_free(directives);
	config_free(config);
}

静态 空 用法(整数 ret)
{
	FILE *stream = (ret ? stderr : stdout);
	fputs(_("包管理配置 - 查询日月配置文件\n"), stream);
	fputs(_("usage:  包管理配置 [options] [<directive>...]\n"), stream);
	fputs(_("        包管理配置 (--repo-list|--help|--version)\n"), stream);
	fputs(_("options:\n"), stream);
	fputs(_("  -c, --config=<path>  set an alternate configuration file\n"), stream);
	fputs(_("  -R, --rootdir=<path> set an alternate installation root\n"), stream);
	fputs(_("  -S, --sysroot=<path> set an alternate system root\n"), stream);
	fputs(_("  -r, --repo=<remote>  query options for a specific repo\n"), stream);
	fputs(_("  -v, --verbose        always show directive names\n"), stream);
	fputs(_("  -l, --repo-list      list configured repositories\n"), stream);
	fputs(_("  -h, --help           display this help information\n"), stream);
	fputs(_("  -V, --version        display version information\n"), stream);
	清理();
	exit(ret);
}

静态 空 解析选项(整数 argc, 字符 **argv)
{
	整数 c;
	config_file = CONFFILE;

	常量 字符 *short_opts = "c:hlR:S:r:Vv";
	结构体 option long_opts[] = {
		{ "config"    , required_argument , NULL , 'c' },
		{ "rootdir"   , required_argument , NULL , 'R' },
		{ "sysroot"   , required_argument , NULL , 'S' },
		{ "repo"      , required_argument , NULL , 'r' },
		{ "repo-list" , no_argument       , NULL , 'l' },
		{ "verbose"   , no_argument       , NULL , 'v' },
		{ "help"      , no_argument       , NULL , 'h' },
		{ "version"   , no_argument       , NULL , 'V' },
		{ 0, 0, 0, 0 },
	};

	当((c = getopt_long(argc, argv, short_opts, long_opts, NULL)) != -1) {
		开关(c) {
			情况 'c':
				config_file = optarg;
				中断;
			情况 'R':
				free(config->rootdir);
				如果 ((config->rootdir = strdup(optarg)) == NULL) {
					fprintf(stderr, _("error setting rootdir '%s': out of memory\n"), optarg);
					清理();
					exit(1);
				}
				中断;
			情况 'S':
				free(config->sysroot);
				如果((config->sysroot = strdup(optarg)) == NULL) {
					fprintf(stderr, _("error setting sysroot '%s': out of memory\n"), optarg);
					清理();
					exit(1);
				}
				中断;
			情况 'l':
				repo_list = 1;
				中断;
			情况 'r':
				repo_name = optarg;
				中断;
			情况 'v':
				verbose = 1;
				中断;
			情况 'h':
				用法(0);
				中断;
			情况 'V':
				printf("%s v%s\n", myname, myver);
				清理();
				exit(0);
				中断;
			情况 '?':
			默认:
				用法(1);
				中断;
		}
	}

	如果(parseconfigfile(config_file) != 0 || setdefaults(config) != 0) {
		fprintf(stderr, _("error parsing '%s'\n"), config_file);
		清理();
		exit(1);
	}
}

静态 空 列出仓库(空)
{
	alpm_list_t *r;
	循环(r = config->repos; r; r = r->next) {
		config_repo_t *repo = r->data;
		如果(!repo_name || strcmp(repo->name, repo_name) == 0) {
			printf("%s%c", repo->name, sep);
		}
	}
}

静态 空 显示布尔(常量 字符 *directive, 短整型 无符号 整数 val)
{
	如果(val) {
		printf("%s%c", directive, sep);
	}
}

静态 空 显示字符串(常量 字符 *directive, 常量 字符 *val)
{
	如果(!val) {
		返回;
	}
	如果(verbose) {
		printf("%s = ", directive);
	}
	printf("%s%c", val, sep);
}

静态 空 显示整数(常量 字符 *directive, 无符号 整数 val)
{
	如果 (verbose) {
		printf("%s = ", directive);
	}
	printf("%u%c", val, sep);
}

静态 空 显示字符串列表(常量 字符 *directive, alpm_list_t *list)
{
	alpm_list_t *i;
	循环(i = list; i; i = i->next) {
		显示字符串(directive, i->data);
	}
}

静态 空 显示清理方法(常量 字符 *directive, 无符号 整数 method)
{
	如果(method & PM_CLEAN_KEEPINST) {
		显示字符串(directive, "KeepInstalled");
	}
	如果(method & PM_CLEAN_KEEPCUR) {
		显示字符串(directive, "KeepCurrent");
	}
}

静态 空 显示签名级别(常量 字符 *directive, alpm_siglevel_t level, 整数 pkgonly)
{
	如果(level == ALPM_SIG_USE_DEFAULT) {
		返回;
	}

	如果(level & ALPM_SIG_PACKAGE) {
		如果(level & ALPM_SIG_PACKAGE_OPTIONAL) {
			显示字符串(directive, "PackageOptional");
		} 否则 {
			显示字符串(directive, "PackageRequired");
		}

		如果(level & ALPM_SIG_PACKAGE_UNKNOWN_OK) {
			显示字符串(directive, "PackageTrustAll");
		} 否则 {
			显示字符串(directive, "PackageTrustedOnly");
		}
	} 否则 {
		显示字符串(directive, "PackageNever");
	}

	如果(pkgonly) {
		返回;
	}

	如果(level & ALPM_SIG_DATABASE) {
		如果(level & ALPM_SIG_DATABASE_OPTIONAL) {
			显示字符串(directive, "DatabaseOptional");
		} 否则 {
			显示字符串(directive, "DatabaseRequired");
		}

		如果(level & ALPM_SIG_DATABASE_UNKNOWN_OK) {
			显示字符串(directive, "DatabaseTrustAll");
		} 否则 {
			显示字符串(directive, "DatabaseTrustedOnly");
		}
	} 否则 {
		显示字符串(directive, "DatabaseNever");
	}
}

静态 空 显示用途(常量 字符 *directive, 整数 usage)
{
	如果(usage == ALPM_DB_USAGE_ALL) {
		显示字符串(directive, "All");
	} 否则 {
		如果(usage & ALPM_DB_USAGE_SYNC) {
			显示字符串(directive, "Sync");
		}
		如果(usage & ALPM_DB_USAGE_SEARCH) {
			显示字符串(directive, "Search");
		}
		如果(usage & ALPM_DB_USAGE_INSTALL) {
			显示字符串(directive, "Install");
		}
		如果(usage & ALPM_DB_USAGE_UPGRADE) {
			显示字符串(directive, "Upgrade");
		}
	}
}

静态 空 导出仓库(config_repo_t *repo)
{
	显示用途("Usage", repo->usage);
	显示签名级别("SigLevel", repo->siglevel, 0);
	显示字符串列表("CacheServer", repo->cache_servers);
	显示字符串列表("Server", repo->servers);
}

静态 空 导出配置(空)
{
	alpm_list_t *i;

	printf("[options]%c", sep);

	显示字符串("RootDir", config->rootdir);
	显示字符串("DBPath", config->dbpath);
	显示字符串列表("CacheDir", config->cachedirs);
	显示字符串列表("HookDir", config->hookdirs);
	显示字符串("GPGDir", config->gpgdir);
	显示字符串("LogFile", config->logfile);

	显示字符串列表("HoldPkg", config->holdpkg);
	显示字符串列表("IgnorePkg", config->ignorepkg);
	显示字符串列表("IgnoreGroup", config->ignoregrp);
	显示字符串列表("NoUpgrade", config->noupgrade);
	显示字符串列表("NoExtract", config->noextract);

	显示字符串列表("Architecture", config->architectures);
	显示字符串("XferCommand", config->xfercommand);

	显示布尔("UseSyslog", config->usesyslog);
	显示布尔("Color", config->color);
	显示布尔("CheckSpace", config->checkspace);
	显示布尔("VerbosePkgLists", config->verbosepkglists);
	显示布尔("DisableDownloadTimeout", config->disable_dl_timeout);
	显示布尔("ILoveCandy", config->chomp);
	显示布尔("NoProgressBar", config->noprogressbar);

	显示整数("ParallelDownloads", config->parallel_downloads);

	显示清理方法("CleanMethod", config->cleanmethod);

	显示签名级别("SigLevel", config->siglevel, 0);
	显示签名级别("LocalFileSigLevel", config->localfilesiglevel, 1);
	显示签名级别("RemoteFileSigLevel", config->remotefilesiglevel, 1);

	循环(i = config->repos; i; i = i->next) {
		config_repo_t *repo = i->data;
		printf("[%s]%c", repo->name, sep);
		导出仓库(repo);
	}
}

静态 整数 列出仓库指令(空)
{
	整数 ret = 0;
	alpm_list_t *i;
	config_repo_t *repo = NULL;

	循环(i = config->repos; i; i = i->next) {
		如果(strcmp(repo_name, ((config_repo_t*) i->data)->name) == 0) {
			repo = i->data;
			中断;
		}
	}

	如果(!repo) {
		fprintf(stderr, _("error: repo '%s' not configured\n"), repo_name);
		返回 1;
	}

	如果(!directives) {
		导出仓库(repo);
		返回 0;
	}

	循环(i = directives; i; i = i->next) {
		如果(strcasecmp(i->data, "Server") == 0) {
			显示字符串列表("Server", repo->servers);
		} 否则 如果(strcasecmp(i->data, "CacheServer") == 0) {
			显示字符串列表("CacheServer", repo->cache_servers);
		} 否则 如果(strcasecmp(i->data, "SigLevel") == 0) {
			显示签名级别("SigLevel", repo->siglevel, 0);
		} 否则 如果(strcasecmp(i->data, "Usage") == 0) {
			显示用途("Usage", repo->usage);
		} 否则 如果(strcasecmp(i->data, "Include") == 0) {
			fprintf(stderr,_("warning: '%s' directives cannot be queried\n"), "Include");
			ret = 1;
		} 否则 {
			fprintf(stderr, _("warning: unknown directive '%s'\n"), (字符*) i->data);
			ret = 1;
		}
	}

	返回 ret;
}

静态 整数 列出指令(空)
{
	整数 ret = 0;
	alpm_list_t *i;

	如果(!directives) {
		导出配置();
		返回 0;
	}

	循环(i = directives; i; i = i->next) {
		如果(strcasecmp(i->data, "RootDir") == 0) {
			显示字符串("RootDir", config->rootdir);
		} 否则 如果(strcasecmp(i->data, "DBPath") == 0) {
			显示字符串("DBPath", config->dbpath);
		} 否则 如果(strcasecmp(i->data, "CacheDir") == 0) {
			显示字符串列表("CacheDir", config->cachedirs);
		} 否则 如果(strcasecmp(i->data, "HookDir") == 0) {
			显示字符串列表("HookDir", config->hookdirs);
		} 否则 如果(strcasecmp(i->data, "GPGDir") == 0) {
			显示字符串("GPGDir", config->gpgdir);
		} 否则 如果(strcasecmp(i->data, "LogFile") == 0) {
			显示字符串("LogFile", config->logfile);

		} 否则 如果(strcasecmp(i->data, "HoldPkg") == 0) {
			显示字符串列表("HoldPkg", config->holdpkg);
		} 否则 如果(strcasecmp(i->data, "IgnorePkg") == 0) {
			显示字符串列表("IgnorePkg", config->ignorepkg);
		} 否则 如果(strcasecmp(i->data, "IgnoreGroup") == 0) {
			显示字符串列表("IgnoreGroup", config->ignoregrp);
		} 否则 如果(strcasecmp(i->data, "NoUpgrade") == 0) {
			显示字符串列表("NoUpgrade", config->noupgrade);
		} 否则 如果(strcasecmp(i->data, "NoExtract") == 0) {
			显示字符串列表("NoExtract", config->noextract);


		} 否则 如果(strcasecmp(i->data, "Architecture") == 0) {
			显示字符串列表("Architecture", config->architectures);
		} 否则 如果(strcasecmp(i->data, "XferCommand") == 0) {
			显示字符串("XferCommand", config->xfercommand);

		} 否则 如果(strcasecmp(i->data, "UseSyslog") == 0) {
			显示布尔("UseSyslog", config->usesyslog);
		} 否则 如果(strcasecmp(i->data, "Color") == 0) {
			显示布尔("Color", config->color);
		} 否则 如果(strcasecmp(i->data, "CheckSpace") == 0) {
			显示布尔("CheckSpace", config->checkspace);
		} 否则 如果(strcasecmp(i->data, "VerbosePkgLists") == 0) {
			显示布尔("VerbosePkgLists", config->verbosepkglists);
		} 否则 如果(strcasecmp(i->data, "DisableDownloadTimeout") == 0) {
			显示布尔("DisableDownloadTimeout", config->disable_dl_timeout);
		} 否则 如果(strcasecmp(i->data, "ILoveCandy") == 0) {
			显示布尔("ILoveCandy", config->chomp);
		} 否则 如果(strcasecmp(i->data, "NoProgressBar") == 0) {
			显示布尔("NoProgressBar", config->noprogressbar);

		} 否则 如果(strcasecmp(i->data, "ParallelDownloads") == 0) {
			显示整数("ParallelDownloads", config->parallel_downloads);

		} 否则 如果(strcasecmp(i->data, "CleanMethod") == 0) {
			显示清理方法("CleanMethod", config->cleanmethod);

		} 否则 如果(strcasecmp(i->data, "SigLevel") == 0) {
			显示签名级别("SigLevel", config->siglevel, 0);
		} 否则 如果(strcasecmp(i->data, "LocalFileSigLevel") == 0) {
			显示签名级别("LocalFileSigLevel", config->localfilesiglevel, 1);
		} 否则 如果(strcasecmp(i->data, "RemoteFileSigLevel") == 0) {
			显示签名级别("RemoteFileSigLevel", config->remotefilesiglevel, 1);

		} 否则 如果(strcasecmp(i->data, "Include") == 0) {
			fprintf(stderr, _("warning: '%s' directives cannot be queried\n"), "Include");
			ret = 1;
		} 否则 {
			fprintf(stderr, _("warning: unknown directive '%s'\n"), (字符*) i->data);
			ret = 1;
		}
	}

	返回 ret;
}

整数 main(整数 argc, 字符 **argv)
{
	整数 ret = 0;

	如果(!(config = config_new())) {
		/* config_new prints the appropriate error message */
		返回 1;
	}
	解析选项(argc, argv);
	如果(!config) {
		ret = 1;
		跳转 cleanup;
	}

		/* i18n init */
#if defined(ENABLE_NLS)
	bindtextdomain(PACKAGE, LOCALEDIR);
#endif

	循环(; optind < argc; optind++) {
		directives = alpm_list_add(directives, argv[optind]);
	}

	如果(alpm_list_count(directives) != 1) {
		verbose = 1;
	}

	如果(repo_list) {
		如果(directives) {
			fprintf(stderr, _("error: directives may not be specified with %s\n"), "--repo-list");
			ret = 1;
			跳转 cleanup;
		}
		列出仓库();
	} 否则 如果(repo_name) {
		ret = 列出仓库指令();
	} 否则 {
		ret = 列出指令();
	}

cleanup:
	清理();

	返回 ret;
}

/* vim: set ts=2 sw=2 noet: */
