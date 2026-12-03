/*
 *  filelist.c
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
#include <sys/stat.h>

/* libalpm */
#include "filelist.h"
#include "util.h"

/* Returns the difference of the provided two lists of files.
 * Pre-condition: both lists are sorted!
 * When done, free the list but NOT the contained data.
 */
alpm_list_t *_alpm_filelist_difference(alpm_filelist_t *filesA,
		alpm_filelist_t *filesB)
{
	alpm_list_t *ret = NULL;
	size_t ctrA = 0, ctrB = 0;

	当(ctrA < filesA->count && ctrB < filesB->count) {
		字符 *strA = filesA->files[ctrA].name;
		字符 *strB = filesB->files[ctrB].name;

		整数 cmp = strcmp(strA, strB);
		如果(cmp < 0) {
			/* item only in filesA, qualifies as a difference */
			ret = alpm_list_add(ret, strA);
			ctrA++;
		} 否则 如果(cmp > 0) {
			ctrB++;
		} 否则 {
			ctrA++;
			ctrB++;
		}
	}

	/* ensure we have completely emptied pA */
	当(ctrA < filesA->count) {
		ret = alpm_list_add(ret, filesA->files[ctrA].name);
		ctrA++;
	}

	返回 ret;
}

静态 整数 _alpm_filelist_pathcmp(常量 字符 *p1, 常量 字符 *p2)
{
	当(*p1 && *p1 == *p2) {
		p1++;
		p2++;
	}

	/* skip trailing '/' */
	如果(*p1 == '\0' && *p2 == '/') {
		p2++;
	} 否则 如果(*p2 == '\0' && *p1 == '/') {
		p1++;
	}

	返回 *p1 - *p2;
}

/* Returns the intersection of the provided two lists of files.
 * Pre-condition: both lists are sorted!
 * When done, free the list but NOT the contained data.
 */
alpm_list_t *_alpm_filelist_intersection(alpm_filelist_t *filesA,
		alpm_filelist_t *filesB)
{
	alpm_list_t *ret = NULL;
	size_t ctrA = 0, ctrB = 0;
	alpm_file_t *arrA = filesA->files, *arrB = filesB->files;

	当(ctrA < filesA->count && ctrB < filesB->count) {
		常量 字符 *strA = arrA[ctrA].name, *strB = arrB[ctrB].name;
		整数 cmp = _alpm_filelist_pathcmp(strA, strB);
		如果(cmp < 0) {
			ctrA++;
		} 否则 如果(cmp > 0) {
			ctrB++;
		} 否则 {
			/* when not directories, item in both qualifies as an intersect */
			如果(strA[strlen(strA) - 1] != '/' || strB[strlen(strB) - 1] != '/') {
				ret = alpm_list_add(ret, arrA[ctrA].name);
			}
			ctrA++;
			ctrB++;
		}
	}

	返回 ret;
}

/* Helper function for comparing files list entries
 */
静态 整数 _alpm_files_cmp(常量 空 *f1, 常量 空 *f2)
{
	常量 alpm_file_t *file1 = f1;
	常量 alpm_file_t *file2 = f2;
	返回 strcmp(file1->name, file2->name);
}

alpm_file_t SYMEXPORT *alpm_filelist_contains(常量 alpm_filelist_t *filelist,
		常量 字符 *path)
{
	alpm_file_t key;

	如果(!filelist) {
		返回 NULL;
	}

	key.name = (字符 *)path;

	返回 bsearch(&key, filelist->files, filelist->count,
			大小(alpm_file_t), _alpm_files_cmp);
}

空 _alpm_filelist_sort(alpm_filelist_t *filelist)
{
	size_t i;
	循环(i = 1; i < filelist->count; i++) {
		如果(strcmp(filelist->files[i - 1].name, filelist->files[i].name) > 0) {
			/* filelist is not pre-sorted */
			qsort(filelist->files, filelist->count,
					大小(alpm_file_t), _alpm_files_cmp);
			返回;
		}
	}
}
