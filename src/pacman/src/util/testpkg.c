/*
 *  testpkg.c : Test a pacman package for validity
 *
 *  Copyright (c) 2007-2024 Pacman Development Team <pacman-dev@lists.archlinux.org>
 *  Copyright (c) 2007 by Aaron Griffin <aaronmgriffin@gmail.com>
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

#include <stdio.h> /* printf */
#include <stdarg.h> /* va_list */

#include <alpm.h>
#include "util.h" /* For Localization */

属性((format(printf, 3, 0)))
静态 空 output_cb(空 *ctx, alpm_loglevel_t level, 常量 字符 *fmt, va_list args)
{
	(空)ctx;
	如果(fmt[0] == '\0') {
		返回;
	}
	开关(level) {
		情况 ALPM_LOG_ERROR: printf(_("error: ")); 中断;
		情况 ALPM_LOG_WARNING: printf(_("warning: ")); 中断;
		默认: 返回; /* skip other messages */
	}
	vprintf(fmt, args);
}

整数 main(整数 argc, 字符 *argv[])
{
	整数 retval = 1; /* default = false */
	alpm_handle_t *handle;
	alpm_errno_t err;
	alpm_pkg_t *pkg = NULL;
	常量 整数 siglevel = ALPM_SIG_PACKAGE | ALPM_SIG_PACKAGE_OPTIONAL;

#if defined(ENABLE_NLS)
	bindtextdomain(PACKAGE, LOCALEDIR);
#endif

	如果(argc != 2) {
		fprintf(stderr, "包校验 (日月) v" PACKAGE_VERSION "\n\n");
		fprintf(stderr,	_("Test a pacman package for validity.\n\n"));
		fprintf(stderr,	_("Usage: 包校验 <package file>\n"));
		返回 1;
	}

	handle = alpm_initialize(ROOTDIR, DBPATH, &err);
	如果(!handle) {
		fprintf(stderr, _("cannot initialize alpm: %s\n"), alpm_strerror(err));
		返回 1;
	}

	/* let us get log messages from libalpm */
	alpm_option_set_logcb(handle, output_cb, NULL);

	/* set gpgdir to default */
	alpm_option_set_gpgdir(handle, GPGDIR);

	如果(alpm_pkg_load(handle, argv[1], 1, siglevel, &pkg) == -1
			|| pkg == NULL) {
		err = alpm_errno(handle);
		开关(err) {
			情况 ALPM_ERR_PKG_NOT_FOUND:
				printf(_("Cannot find the given file.\n"));
				中断;
			情况 ALPM_ERR_PKG_OPEN:
				printf(_("Cannot open the given file.\n"));
				中断;
			情况 ALPM_ERR_LIBARCHIVE:
			情况 ALPM_ERR_PKG_INVALID:
				printf(_("Package is invalid.\n"));
				中断;
			默认:
				printf(_("libalpm error: %s\n"), alpm_strerror(err));
				中断;
		}
		retval = 1;
	} 否则 {
		alpm_pkg_free(pkg);
		printf(_("Package is valid.\n"));
		retval = 0;
	}

	如果(alpm_release(handle) == -1) {
		fprintf(stderr, _("error releasing alpm\n"));
	}

	返回 retval;
}
