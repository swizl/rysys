/*
 *  vercmp.c - Compare package version numbers using pacman's version
 *      comparison logic
 *
 *  Copyright (c) 2006-2024 Pacman Development Team <pacman-dev@lists.archlinux.org>
 *  Copyright (c) 2002-2005 by Judd Vinet <jvinet@zeroflux.org>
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
#include <stdio.h> /* printf */
#include <string.h>

/* forward declaration, comes from version.o in libalpm source that is linked
 * in directly so we don't have any library deps */
整数 alpm_pkg_vercmp(常量 字符 *a, 常量 字符 *b);

静态 空 usage(空)
{
	fprintf(stderr, "版本比较 (日月) v" PACKAGE_VERSION "\n\n"
		"Compare package version numbers using pacman's version comparison logic.\n\n"
		"Usage: 版本比较 <ver1> <ver2>\n\n"
		"Output values:\n"
		"  < 0 : if ver1 < ver2\n"
		"    0 : if ver1 == ver2\n"
		"  > 0 : if ver1 > ver2\n");
}

整数 main(整数 argc, 字符 *argv[])
{
	整数 ret;

	如果(argc == 1) {
		usage();
		返回 2;
	}
	如果(argc > 1 &&
			(strcmp(argv[1], "-h") == 0 || strcmp(argv[1], "--help") == 0)) {
		usage();
		返回 0;
	}
	如果(argc != 3) {
		fprintf(stderr, "error: %d argument(s) specified\n\n"
			"Usage: 版本比较 <ver1> <ver2>\n", argc - 1);
		返回 EXIT_FAILURE;
	}

	ret = alpm_pkg_vercmp(argv[1], argv[2]);
	printf("%d\n", ret);
	返回 EXIT_SUCCESS;
}
