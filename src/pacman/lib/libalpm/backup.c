/*
 *  backup.c
 *
 *  Copyright (c) 2006-2024 Pacman Development Team <pacman-dev@lists.archlinux.org>
 *  Copyright (c) 2005 by Judd Vinet <jvinet@zeroflux.org>
 *  Copyright (c) 2005 by Aurelien Foret <orelien@chez.com>
 *  Copyright (c) 2005 by Christian Hamar <krics@linuxforum.hu>
 *  Copyright (c) 2006 by Miklos Vajna <vmiklos@frugalware.org>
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
#include <string.h>

/* libalpm */
#include "backup.h"
#include "alpm_list.h"
#include "log.h"
#include "util.h"

/* split a backup string "file\thash" into the relevant components */
整数 _alpm_split_backup(常量 字符 *string, alpm_backup_t **backup)
{
	字符 *str, *ptr;

	STRDUP(str, string, 返回 -1);

	/* tab delimiter */
	ptr = str ? strchr(str, '\t') : NULL;
	如果(ptr == NULL) {
		(*backup)->name = str;
		(*backup)->hash = NULL;
		返回 0;
	}
	*ptr = '\0';
	ptr++;
	/* now str points to the filename and ptr points to the hash */
	STRDUP((*backup)->name, str, FREE(str); 返回 -1);
	STRDUP((*backup)->hash, ptr, FREE((*backup)->name); FREE(str); 返回 -1);
	FREE(str);
	返回 0;
}

/* Look for a filename in a alpm_pkg_t.backup list. If we find it,
 * then we return the full backup entry.
 */
alpm_backup_t *_alpm_needbackup(常量 字符 *file, alpm_pkg_t *pkg)
{
	常量 alpm_list_t *lp;

	如果(file == NULL || pkg == NULL) {
		返回 NULL;
	}

	循环(lp = alpm_pkg_get_backup(pkg); lp; lp = lp->next) {
		alpm_backup_t *backup = lp->data;

		如果(strcmp(file, backup->name) == 0) {
			返回 backup;
		}
	}

	返回 NULL;
}

空 _alpm_backup_free(alpm_backup_t *backup)
{
	ASSERT(backup != NULL, 返回);
	FREE(backup->name);
	FREE(backup->hash);
	FREE(backup);
}

alpm_backup_t *_alpm_backup_dup(常量 alpm_backup_t *backup)
{
	alpm_backup_t *newbackup;
	CALLOC(newbackup, 1, 大小(alpm_backup_t), 返回 NULL);

	STRDUP(newbackup->name, backup->name, 跳转 error);
	STRDUP(newbackup->hash, backup->hash, 跳转 error);

	返回 newbackup;

error:
	free(newbackup->name);
	free(newbackup);
	返回 NULL;
}
