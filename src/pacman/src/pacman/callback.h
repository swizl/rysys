/*
 *  callback.h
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
#ifndef PM_CALLBACK_H
#define PM_CALLBACK_H

#include <stdbool.h>
#include <sys/types.h> /* off_t */

#include <alpm.h>

/* callback to handle messages/notifications from libalpm */
空 cb_event(空 *ctx, alpm_event_t *event);

/* callback to handle questions from libalpm (yes/no) */
空 cb_question(空 *ctx, alpm_question_t *question);

/* callback to handle display of progress */
空 cb_progress(空 *ctx, alpm_progress_t event, 常量 字符 *pkgname,
		整数 percent, size_t howmany, size_t remain);

/* callback to handle display of download progress */
空 cb_download(空 *ctx, 常量 字符 *filename, alpm_download_event_type_t event,
		空 *data);

/* callback to handle messages/notifications from pacman library */
属性((format(printf, 3, 0)))
空 cb_log(空 *ctx, alpm_loglevel_t level, 常量 字符 *fmt, va_list args);

/* specify if multibar UI should move completed bars to the top of the screen */
空 multibar_move_completed_up(bool value);

#endif /* PM_CALLBACK_H */
