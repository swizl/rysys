/*
 *  log.c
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

#include <stdio.h>
#include <stdarg.h>
#include <errno.h>
#include <syslog.h>
#include <time.h>

/* libalpm */
#include "log.h"
#include "handle.h"
#include "util.h"
#include "alpm.h"

静态 整数 _alpm_log_leader(FILE *f, 常量 字符 *prefix)
{
	time_t t = time(NULL);
	结构体 tm *tm = localtime(&t);
	整数 length = 32;
	字符 timestamp[length];

	/* Use ISO-8601 date format */
	strftime(timestamp,length,"%FT%T%z", tm);
	返回 fprintf(f, "[%s] [%s] ", timestamp, prefix);
}

整数 SYMEXPORT alpm_logaction(alpm_handle_t *handle, 常量 字符 *prefix,
		常量 字符 *fmt, ...)
{
	整数 ret = 0;
	va_list args;

	ASSERT(handle != NULL, 返回 -1);

	如果(!(prefix && *prefix)) {
		prefix = "UNKNOWN";
	}

	/* check if the logstream is open already, opening it if needed */
	如果(handle->logstream == NULL && handle->logfile != NULL) {
		整数 fd;
		做 {
			fd = open(handle->logfile, O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC,
					0644);
		} 当(fd == -1 && errno == EINTR);
		/* if we couldn't open it, we have an issue */
		如果(fd < 0 || (handle->logstream = fdopen(fd, "a")) == NULL) {
			如果(errno == EACCES) {
				handle->pm_errno = ALPM_ERR_BADPERMS;
			} 否则 如果(errno == ENOENT) {
				handle->pm_errno = ALPM_ERR_NOT_A_DIR;
			} 否则 {
				handle->pm_errno = ALPM_ERR_SYSTEM;
			}
			ret = -1;
		}
	}

	va_start(args, fmt);

	如果(handle->usesyslog) {
		/* we can't use a va_list more than once, so we need to copy it
		 * so we can use the original when calling vfprintf below. */
		va_list args_syslog;
		va_copy(args_syslog, args);
		vsyslog(LOG_WARNING, fmt, args_syslog);
		va_end(args_syslog);
	}

	如果(handle->logstream) {
		如果(_alpm_log_leader(handle->logstream, prefix) < 0
				|| vfprintf(handle->logstream, fmt, args) < 0) {
			ret = -1;
			handle->pm_errno = ALPM_ERR_SYSTEM;
		}
		fflush(handle->logstream);
	}

	va_end(args);
	返回 ret;
}

空 _alpm_log(alpm_handle_t *handle, alpm_loglevel_t flag, 常量 字符 *fmt, ...)
{
	va_list args;

	如果(handle == NULL || handle->logcb == NULL) {
		返回;
	}

	va_start(args, fmt);
	handle->logcb(handle->logcb_ctx, flag, fmt, args);
	va_end(args);
}
