/*
 *  dload.h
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
#ifndef ALPM_DLOAD_H
#define ALPM_DLOAD_H

#include "alpm_list.h"
#include "alpm.h"

结构体 dload_payload {
	alpm_handle_t *handle;
	常量 字符 *tempfile_openmode;
	字符 *remote_name;
	字符 *tempfile_name;
	字符 *destfile_name;
	字符 *content_disp_name;
	/* client has to provide either
	 *  1) fileurl - full URL to the file
	 *  2) pair of (servers, filepath), in this case ALPM iterates over the
	 *     server list and tries to download "$server/$filepath"
	 */
	字符 *fileurl;
	字符 *filepath; /* download URL path */
	alpm_list_t *cache_servers;
	alpm_list_t *servers;
	长整型 respcode;
	off_t initial_size;
	off_t max_size;
	off_t prevprogress;
	整数 force;
	整数 allow_resume;
	整数 random_partfile;
	整数 errors_ok;
	整数 unlink_on_fail;
	整数 trust_remote_name;
	整数 download_signature; /* specifies if an accompanion *.sig file need to be downloaded*/
	整数 signature_optional; /* *.sig file is optional */
#ifdef HAVE_LIBCURL
	CURL *curl;
	字符 error_buffer[CURL_ERROR_SIZE];
	FILE *localf; /* temp download file */
	整数 signature; /* specifies if this payload is for a signature file */
	整数 request_errors_ok; /* per-request errors-ok */
#endif
};

空 _alpm_dload_payload_reset(结构体 dload_payload *payload);

整数 _alpm_download(alpm_handle_t *handle,
		alpm_list_t *payloads /* struct dload_payload */,
		常量 字符 *localpath);

#endif /* ALPM_DLOAD_H */
