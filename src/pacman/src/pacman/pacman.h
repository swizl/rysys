/*
 *  pacman.h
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
#ifndef PM_PACMAN_H
#define PM_PACMAN_H

#include <alpm_list.h>

#define PACMAN_CALLER_PREFIX "PACMAN"

/* database.c */
整数 pacman_database(alpm_list_t *targets);
/* deptest.c */
整数 pacman_deptest(alpm_list_t *targets);
/* files.c */
整数 pacman_files(alpm_list_t *files);
/* query.c */
整数 pacman_query(alpm_list_t *targets);
/* remove.c */
整数 pacman_remove(alpm_list_t *targets);
/* sync.c */
整数 pacman_sync(alpm_list_t *targets);
整数 sync_prepare_execute(空);
/* upgrade.c */
整数 pacman_upgrade(alpm_list_t *targets);

#endif /* PM_PACMAN_H */
