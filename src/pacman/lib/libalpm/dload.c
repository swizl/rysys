/*
 *  dload.c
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

#include <stdbool.h>
#include <stdlib.h>
#include <stdio.h>
#include <errno.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h> /* setsockopt, SO_KEEPALIVE */
#include <sys/time.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <signal.h>

#ifdef HAVE_NETINET_IN_H
#include <netinet/in.h> /* IPPROTO_TCP */
#endif
#ifdef HAVE_NETINET_TCP_H
#include <netinet/tcp.h> /* TCP_KEEPINTVL, TCP_KEEPIDLE */
#endif

#ifdef HAVE_LIBCURL
#include <curl/curl.h>
#endif

/* libalpm */
#include "dload.h"
#include "alpm_list.h"
#include "alpm.h"
#include "log.h"
#include "util.h"
#include "handle.h"

#ifdef HAVE_LIBCURL

/* RFC1123 states applications should support this length */
#define HOSTNAME_SIZE 256

静态 整数 curl_add_payload(alpm_handle_t *handle, CURLM *curlm,
	结构体 dload_payload *payload, 常量 字符 *localpath);
静态 整数 curl_gethost(常量 字符 *url, 字符 *buffer, size_t buf_len);

/* number of "soft" errors required to blacklist a server, set to 0 to disable
 * server blacklisting */
常量 整数 server_error_limit = 3;

结构体 server_error_count {
	字符 server[HOSTNAME_SIZE];
	整数 errors;
};

静态 结构体 server_error_count *find_server_errors(alpm_handle_t *handle, 常量 字符 *server)
{
	alpm_list_t *i;
	结构体 server_error_count *h;
	字符 hostname[HOSTNAME_SIZE];
	/* key off the hostname because a host may serve multiple repos under
	 * different url's and errors are likely to be host-wide */
	如果(curl_gethost(server, hostname, 大小(hostname)) != 0) {
		返回 NULL;
	}
	循环(i = handle->server_errors; i; i = i->next) {
		h = i->data;
		如果(strcmp(hostname, h->server) == 0) {
			返回 h;
		}
	}
	如果((h = calloc(大小(结构体 server_error_count), 1))
			&& alpm_list_append(&handle->server_errors, h)) {
		strcpy(h->server, hostname);
		h->errors = 0;
		返回 h;
	} 否则 {
		free(h);
		返回 NULL;
	}
}

/* skip for hard errors or too many soft errors */
静态 整数 should_skip_server(alpm_handle_t *handle, 常量 字符 *server)
{
	结构体 server_error_count *h;
	如果(server_error_limit && (h = find_server_errors(handle, server)) ) {
		返回 h->errors < 0 || h->errors >= server_error_limit;
	}
	返回 0;
}

/* only skip for hard errors */
静态 整数 should_skip_cache_server(alpm_handle_t *handle, 常量 字符 *server)
{
	结构体 server_error_count *h;
	如果(server_error_limit && (h = find_server_errors(handle, server)) ) {
		返回 h->errors < 0;
	}
	返回 0;
}

/* block normal servers after too many errors */
静态 空 server_soft_error(alpm_handle_t *handle, 常量 字符 *server)
{
	结构体 server_error_count *h;
	如果(server_error_limit
			&& (h = find_server_errors(handle, server))
			&& !should_skip_server(handle, server) ) {
		h->errors++;

		如果(should_skip_server(handle, server)) {
			_alpm_log(handle, ALPM_LOG_WARNING,
					_("too many errors from %s, skipping for the remainder of this transaction\n"),
					h->server);
		}
	}
}

/* immediate block for both servers and cache servers */
静态 空 server_hard_error(alpm_handle_t *handle, 常量 字符 *server)
{
	结构体 server_error_count *h;
	如果(server_error_limit && (h = find_server_errors(handle, server))) {
		如果(h->errors != -1) {
			/* always set even if already skipped for soft errors
			 * to disable cache servers too */
			h->errors = -1;

			_alpm_log(handle, ALPM_LOG_WARNING,
					_("fatal error from %s, skipping for the remainder of this transaction\n"),
					h->server);
		}
	}
}

静态 常量 字符 *payload_next_server(结构体 dload_payload *payload)
{
	当(payload->cache_servers
			&& should_skip_cache_server(payload->handle, payload->cache_servers->data)) {
		payload->cache_servers = payload->cache_servers->next;
	}
	如果(payload->cache_servers) {
		常量 字符 *server = payload->cache_servers->data;
		payload->cache_servers = payload->cache_servers->next;
		payload->request_errors_ok = 1;
		返回 server;
	}
	当(payload->servers
			&& should_skip_server(payload->handle, payload->servers->data)) {
		payload->servers = payload->servers->next;
	}
	如果(payload->servers) {
		常量 字符 *server = payload->servers->data;
		payload->servers = payload->servers->next;
		payload->request_errors_ok = payload->errors_ok;
		返回 server;
	}
	返回 NULL;
}

静态 常量 字符 *get_filename(常量 字符 *url)
{
	字符 *filename = strrchr(url, '/');
	如果(filename != NULL) {
		返回 filename + 1;
	}

	/* no slash found, it's a filename */
	返回 url;
}

静态 字符 *get_fullpath(常量 字符 *path, 常量 字符 *filename,
		常量 字符 *suffix)
{
	字符 *filepath;
	/* len = localpath len + filename len + suffix len + null */
	size_t len = strlen(path) + strlen(filename) + strlen(suffix) + 1;
	MALLOC(filepath, len, 返回 NULL);
	snprintf(filepath, len, "%s%s%s", path, filename, suffix);

	返回 filepath;
}

枚举 {
	ABORT_OVER_MAXFILESIZE = 1,
};

静态 整数 dload_interrupted;

静态 整数 dload_progress_cb(空 *file, curl_off_t dltotal, curl_off_t dlnow,
		curl_off_t UNUSED ultotal, curl_off_t UNUSED ulnow)
{
	结构体 dload_payload *payload = (结构体 dload_payload *)file;
	off_t current_size, total_size;
	alpm_download_event_progress_t cb_data = {0};

	/* avoid displaying progress bar for redirects with a body */
	如果(payload->respcode >= 300) {
		返回 0;
	}

	/* SIGINT sent, abort by alerting curl */
	如果(dload_interrupted) {
		返回 1;
	}

	如果(dlnow < 0 || dltotal <= 0 || dlnow > dltotal) {
		/* bogus values : stop here */
		返回 0;
	}

	current_size = payload->initial_size + dlnow;

	/* is our filesize still under any set limit? */
	如果(payload->max_size && current_size > payload->max_size) {
		dload_interrupted = ABORT_OVER_MAXFILESIZE;
		返回 1;
	}

	/* none of what follows matters if the front end has no callback */
	如果(payload->handle->dlcb == NULL) {
		返回 0;
	}

	total_size = payload->initial_size + dltotal;

	如果(payload->prevprogress == total_size) {
		返回 0;
	}

	/* do NOT include initial_size since it wasn't part of the package's
	 * download_size (nor included in the total download size callback) */
	cb_data.total = dltotal;
	cb_data.downloaded = dlnow;
	payload->handle->dlcb(payload->handle->dlcb_ctx,
			payload->remote_name, ALPM_DOWNLOAD_PROGRESS, &cb_data);
	payload->prevprogress = current_size;

	返回 0;
}

静态 整数 curl_gethost(常量 字符 *url, 字符 *buffer, size_t buf_len)
{
	size_t hostlen;
	字符 *p, *q;

	如果(strncmp(url, "file://", 7) == 0) {
		p = _("disk");
		hostlen = strlen(p);
	} 否则 {
		p = strstr(url, "//");
		如果(!p) {
			返回 1;
		}
		p += 2; /* jump over the found // */
		hostlen = strcspn(p, "/");

		/* there might be a user:pass@ on the URL. hide it. avoid using memrchr()
		 * for portability concerns. */
		q = p + hostlen;
		当(--q > p) {
			如果(*q == '@') {
				中断;
			}
		}
		如果(*q == '@' && p != q) {
			hostlen -= q - p + 1;
			p = q + 1;
		}
	}

	如果(hostlen > buf_len - 1) {
		/* buffer overflow imminent */
		返回 1;
	}
	memcpy(buffer, p, hostlen);
	buffer[hostlen] = '\0';

	返回 0;
}

静态 整数 utimes_long(常量 字符 *path, 长整型 seconds)
{
	如果(seconds != -1) {
		结构体 timeval tv[2] = {
			{ .tv_sec = seconds, },
			{ .tv_sec = seconds, },
		};
		返回 utimes(path, tv);
	}
	返回 0;
}

/* prefix to avoid possible future clash with getumask(3) */
静态 mode_t _getumask(空)
{
	mode_t mask = umask(0);
	umask(mask);
	返回 mask;
}

静态 size_t dload_parseheader_cb(空 *ptr, size_t size, size_t nmemb, 空 *user)
{
	size_t realsize = size * nmemb;
	常量 字符 *fptr, *endptr = NULL;
	常量 字符 * 常量 cd_header = "Content-Disposition:";
	常量 字符 * 常量 fn_key = "filename=";
	结构体 dload_payload *payload = (结构体 dload_payload *)user;
	长整型 respcode;

	如果(_alpm_raw_ncmp(cd_header, ptr, strlen(cd_header)) == 0) {
		如果((fptr = strstr(ptr, fn_key))) {
			fptr += strlen(fn_key);

			/* find the end of the field, which is either a semi-colon, or the end of
			 * the data. As per curl_easy_setopt(3), we cannot count on headers being
			 * null terminated, so we look for the closing \r\n */
			endptr = fptr + strcspn(fptr, ";\r\n") - 1;

			/* remove quotes */
			如果(*fptr == '"' && *endptr == '"') {
				fptr++;
				endptr--;
			}

			/* avoid information leakage with badly formed headers */
			如果(endptr > fptr) {
				STRNDUP(payload->content_disp_name, fptr, endptr - fptr + 1,
						RET_ERR(payload->handle, ALPM_ERR_MEMORY, realsize));
			}
		}
	}

	curl_easy_getinfo(payload->curl, CURLINFO_RESPONSE_CODE, &respcode);
	如果(payload->respcode != respcode) {
		payload->respcode = respcode;
	}

	返回 realsize;
}

静态 空 curl_set_handle_opts(CURL *curl, 结构体 dload_payload *payload)
{
	alpm_handle_t *handle = payload->handle;
	常量 字符 *useragent = getenv("HTTP_USER_AGENT");
	结构体 stat st;

	/* the curl_easy handle is initialized with the alpm handle, so we only need
	 * to reset the handle's parameters for each time it's used. */
	curl_easy_reset(curl);
	curl_easy_setopt(curl, CURLOPT_URL, payload->fileurl);
	curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, payload->error_buffer);
	curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 10L);
	curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 10L);
	curl_easy_setopt(curl, CURLOPT_FILETIME, 1L);
	curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
	curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
	curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, dload_progress_cb);
	curl_easy_setopt(curl, CURLOPT_XFERINFODATA, (空 *)payload);
	如果(!handle->disable_dl_timeout) {
		curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 1L);
		curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, 10L);
	}
	curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, dload_parseheader_cb);
	curl_easy_setopt(curl, CURLOPT_HEADERDATA, (空 *)payload);
	curl_easy_setopt(curl, CURLOPT_NETRC, CURL_NETRC_OPTIONAL);
	curl_easy_setopt(curl, CURLOPT_TCP_KEEPALIVE, 1L);
	curl_easy_setopt(curl, CURLOPT_TCP_KEEPIDLE, 60L);
	curl_easy_setopt(curl, CURLOPT_TCP_KEEPINTVL, 60L);
	curl_easy_setopt(curl, CURLOPT_HTTPAUTH, CURLAUTH_ANY);
	curl_easy_setopt(curl, CURLOPT_PRIVATE, (空 *)payload);

	_alpm_log(handle, ALPM_LOG_DEBUG, "%s: url is %s\n",
		payload->remote_name, payload->fileurl);

	如果(payload->max_size) {
		_alpm_log(handle, ALPM_LOG_DEBUG, "%s: maxsize %jd\n",
				payload->remote_name, (intmax_t)payload->max_size);
		curl_easy_setopt(curl, CURLOPT_MAXFILESIZE_LARGE,
				(curl_off_t)payload->max_size);
	}

	如果(useragent != NULL) {
		curl_easy_setopt(curl, CURLOPT_USERAGENT, useragent);
	}

	如果(!payload->force && payload->destfile_name &&
			stat(payload->destfile_name, &st) == 0) {
		/* start from scratch, but only download if our local is out of date. */
		curl_easy_setopt(curl, CURLOPT_TIMECONDITION, CURL_TIMECOND_IFMODSINCE);
		curl_easy_setopt(curl, CURLOPT_TIMEVALUE, (长整型)st.st_mtime);
		_alpm_log(handle, ALPM_LOG_DEBUG,
				"%s: using time condition %ld\n",
				payload->remote_name, (长整型)st.st_mtime);
	} 否则 如果(stat(payload->tempfile_name, &st) == 0 && payload->allow_resume) {
		/* a previous partial download exists, resume from end of file. */
		payload->tempfile_openmode = "ab";
		curl_easy_setopt(curl, CURLOPT_RESUME_FROM_LARGE, (curl_off_t)st.st_size);
		_alpm_log(handle, ALPM_LOG_DEBUG,
				"%s: tempfile found, attempting continuation from %jd bytes\n",
				payload->remote_name, (intmax_t)st.st_size);
		payload->initial_size = st.st_size;
	}
}

静态 FILE *create_tempfile(结构体 dload_payload *payload, 常量 字符 *localpath)
{
	整数 fd;
	FILE *fp;
	字符 *randpath;
	size_t len;

	/* create a random filename, which is opened with O_EXCL */
	len = strlen(localpath) + 14 + 1;
	MALLOC(randpath, len, RET_ERR(payload->handle, ALPM_ERR_MEMORY, NULL));
	snprintf(randpath, len, "%salpmtmp.XXXXXX", localpath);
	如果((fd = mkstemp(randpath)) == -1 ||
			fchmod(fd, ~(_getumask()) & 0666) ||
			!(fp = fdopen(fd, payload->tempfile_openmode))) {
		unlink(randpath);
		close(fd);
		_alpm_log(payload->handle, ALPM_LOG_ERROR,
				_("failed to create temporary file for download\n"));
		free(randpath);
		返回 NULL;
	}
	/* fp now points to our alpmtmp.XXXXXX */
	free(payload->tempfile_name);
	payload->tempfile_name = randpath;
	free(payload->remote_name);
	STRDUP(payload->remote_name, strrchr(randpath, '/') + 1,
			fclose(fp); RET_ERR(payload->handle, ALPM_ERR_MEMORY, NULL));

	返回 fp;
}

/* Return 0 if retry was successful, -1 otherwise */
静态 整数 curl_retry_next_server(CURLM *curlm, CURL *curl, 结构体 dload_payload *payload)
{
	常量 字符 *server = NULL;
	size_t len;
	结构体 stat st;
	alpm_handle_t *handle = payload->handle;

	如果((server = payload_next_server(payload)) == NULL) {
		_alpm_log(payload->handle, ALPM_LOG_DEBUG,
				"%s: no more servers to retry\n", payload->remote_name);
		返回 -1;
	}

	/* regenerate a new fileurl */
	FREE(payload->fileurl);
	len = strlen(server) + strlen(payload->filepath) + 2;
	MALLOC(payload->fileurl, len, RET_ERR(handle, ALPM_ERR_MEMORY, -1));
	snprintf(payload->fileurl, len, "%s/%s", server, payload->filepath);
	_alpm_log(handle, ALPM_LOG_DEBUG,
			"%s: retrying from %s\n",
			payload->remote_name, payload->fileurl);

	fflush(payload->localf);

	如果(payload->allow_resume && stat(payload->tempfile_name, &st) == 0) {
		/* a previous partial download exists, resume from end of file. */
		payload->tempfile_openmode = "ab";
		curl_easy_setopt(curl, CURLOPT_RESUME_FROM_LARGE, (curl_off_t)st.st_size);
		_alpm_log(handle, ALPM_LOG_DEBUG,
				"%s: tempfile found, attempting continuation from %jd bytes\n",
				payload->remote_name, (intmax_t)st.st_size);
		payload->initial_size = st.st_size;
	} 否则 {
		/* we keep the file for a new retry but remove its data if any */
		如果(ftruncate(fileno(payload->localf), 0)) {
			RET_ERR(handle, ALPM_ERR_SYSTEM, -1);
		}
		fseek(payload->localf, 0, SEEK_SET);
	}

	如果(handle->dlcb) {
		alpm_download_event_retry_t cb_data;
		cb_data.resume = payload->allow_resume;
		handle->dlcb(handle->dlcb_ctx, payload->remote_name, ALPM_DOWNLOAD_RETRY, &cb_data);
	}

	/* Set curl with the new URL */
	curl_easy_setopt(curl, CURLOPT_URL, payload->fileurl);

	curl_multi_remove_handle(curlm, curl);
	curl_multi_add_handle(curlm, curl);

	返回 0;
}

/* Returns 2 if download retry happened
 * Returns 1 if the file is up-to-date
 * Returns 0 if current payload is completed successfully
 * Returns -1 if an error happened for a required file
 * Returns -2 if an error happened for an optional file
 */
静态 整数 curl_check_finished_download(alpm_handle_t *handle, CURLM *curlm, CURLMsg *msg,
		常量 字符 *localpath, 整数 *active_downloads_num)
{
	结构体 dload_payload *payload = NULL;
	CURL *curl = msg->easy_handle;
	CURLcode curlerr;
	字符 *effective_url;
	长整型 timecond;
	curl_off_t remote_size;
	curl_off_t bytes_dl = 0;
	长整型 remote_time = -1;
	结构体 stat st;
	字符 hostname[HOSTNAME_SIZE];
	整数 ret = -1;

	curlerr = curl_easy_getinfo(curl, CURLINFO_PRIVATE, &payload);
	ASSERT(curlerr == CURLE_OK, RET_ERR(handle, ALPM_ERR_LIBCURL, -1));

	curl_gethost(payload->fileurl, hostname, 大小(hostname));
	curlerr = msg->data.result;
	_alpm_log(handle, ALPM_LOG_DEBUG, "%s: %s returned result %d from transfer\n",
			payload->remote_name, "curl", curlerr);

	/* was it a success? */
	开关(curlerr) {
		情况 CURLE_OK:
			/* get http/ftp response code */
			_alpm_log(handle, ALPM_LOG_DEBUG, "%s: response code %ld\n",
					payload->remote_name, payload->respcode);
			如果(payload->respcode >= 400) {
				如果(!payload->request_errors_ok) {
					handle->pm_errno = ALPM_ERR_RETRIEVE;
					/* non-translated message is same as libcurl */
					snprintf(payload->error_buffer, 大小(payload->error_buffer),
							"The requested URL returned error: %ld", payload->respcode);
					_alpm_log(handle, ALPM_LOG_ERROR,
							_("failed retrieving file '%s' from %s : %s\n"),
							payload->remote_name, hostname, payload->error_buffer);
					server_soft_error(handle, payload->fileurl);
				}

				fflush(payload->localf);
				如果(fstat(fileno(payload->localf), &st) == 0 && st.st_size != payload->initial_size) {
					/* an html error page was written to the file, reset it */
					如果(ftruncate(fileno(payload->localf), payload->initial_size)) {
						RET_ERR(handle, ALPM_ERR_SYSTEM, -1);
					}
					fseek(payload->localf, payload->initial_size, SEEK_SET);
				}

				如果(curl_retry_next_server(curlm, curl, payload) == 0) {
					(*active_downloads_num)++;
					返回 2;
				} 否则 {
					payload->unlink_on_fail = 1;
					跳转 cleanup;
				}
			}
			中断;
		情况 CURLE_ABORTED_BY_CALLBACK:
			/* handle the interrupt accordingly */
			如果(dload_interrupted == ABORT_OVER_MAXFILESIZE) {
				curlerr = CURLE_FILESIZE_EXCEEDED;
				payload->unlink_on_fail = 1;
				handle->pm_errno = ALPM_ERR_LIBCURL;
				_alpm_log(handle, ALPM_LOG_ERROR,
						_("failed retrieving file '%s' from %s : expected download size exceeded\n"),
						payload->remote_name, hostname);
				server_soft_error(handle, payload->fileurl);
			}
			跳转 cleanup;
		情况 CURLE_COULDNT_RESOLVE_HOST:
			handle->pm_errno = ALPM_ERR_SERVER_BAD_URL;
			_alpm_log(handle, ALPM_LOG_ERROR,
					_("failed retrieving file '%s' from %s : %s\n"),
					payload->remote_name, hostname, payload->error_buffer);
			server_hard_error(handle, payload->fileurl);
			如果(curl_retry_next_server(curlm, curl, payload) == 0) {
				(*active_downloads_num)++;
				返回 2;
			} 否则 {
				payload->unlink_on_fail = 1;
				跳转 cleanup;
			}
		默认:
			如果(!payload->request_errors_ok) {
				handle->pm_errno = ALPM_ERR_LIBCURL;
				_alpm_log(handle, ALPM_LOG_ERROR,
						_("failed retrieving file '%s' from %s : %s\n"),
						payload->remote_name, hostname, payload->error_buffer);
				server_soft_error(handle, payload->fileurl);
			} 否则 {
				_alpm_log(handle, ALPM_LOG_DEBUG,
						"failed retrieving file '%s' from %s : %s\n",
						payload->remote_name, hostname, payload->error_buffer);
			}
			如果(curl_retry_next_server(curlm, curl, payload) == 0) {
				(*active_downloads_num)++;
				返回 2;
			} 否则 {
				/* delete zero length downloads */
				如果(fstat(fileno(payload->localf), &st) == 0 && st.st_size == 0) {
					payload->unlink_on_fail = 1;
				}
				跳转 cleanup;
			}
	}

	/* retrieve info about the state of the transfer */
	curl_easy_getinfo(curl, CURLINFO_FILETIME, &remote_time);
	curl_easy_getinfo(curl, CURLINFO_CONTENT_LENGTH_DOWNLOAD_T, &remote_size);
	curl_easy_getinfo(curl, CURLINFO_SIZE_DOWNLOAD_T, &bytes_dl);
	curl_easy_getinfo(curl, CURLINFO_CONDITION_UNMET, &timecond);
	curl_easy_getinfo(curl, CURLINFO_EFFECTIVE_URL, &effective_url);

	如果(payload->trust_remote_name) {
		如果(payload->content_disp_name) {
			/* content-disposition header has a better name for our file */
			free(payload->destfile_name);
			payload->destfile_name = get_fullpath(localpath,
				get_filename(payload->content_disp_name), "");
		} 否则 {
			常量 字符 *effective_filename = strrchr(effective_url, '/');

			如果(effective_filename && strlen(effective_filename) > 2) {
				effective_filename++;

				/* if destfile was never set, we wrote to a tempfile. even if destfile is
				 * set, we may have followed some redirects and the effective url may
				 * have a better suggestion as to what to name our file. in either case,
				 * refactor destfile to this newly derived name. */
				如果(!payload->destfile_name || strcmp(effective_filename,
							strrchr(payload->destfile_name, '/') + 1) != 0) {
					free(payload->destfile_name);
					payload->destfile_name = get_fullpath(localpath, effective_filename, "");
				}
			}
		}
	}

	/* Let's check if client requested downloading accompanion *.sig file */
	如果(!payload->signature && payload->download_signature && curlerr == CURLE_OK && payload->respcode < 400) {
		结构体 dload_payload *sig = NULL;
		字符 *url = payload->fileurl;
		字符 *_effective_filename;
		常量 字符 *effective_filename;
		字符 *query;
		常量 字符 *dbext = alpm_option_get_dbext(handle);
		常量 字符* realname = payload->destfile_name ? payload->destfile_name : payload->tempfile_name;
		整数 len;

		STRDUP(_effective_filename, effective_url, GOTO_ERR(handle, ALPM_ERR_MEMORY, cleanup));
		effective_filename = get_filename(_effective_filename);
		query = strrchr(effective_filename, '?');

		如果(query) {
			query[0] = '\0';
		}

		/* Only use the effective url for sig downloads if the effective_url contains .dbext or .pkg */
		如果(strstr(effective_filename, dbext) || strstr(effective_filename, ".pkg")) {
			url = effective_url;
		}

		free(_effective_filename);

		len = strlen(url) + 5;
		CALLOC(sig, 1, 大小(*sig), GOTO_ERR(handle, ALPM_ERR_MEMORY, cleanup));
		MALLOC(sig->fileurl, len, FREE(sig); GOTO_ERR(handle, ALPM_ERR_MEMORY, cleanup));
		snprintf(sig->fileurl, len, "%s.sig", url);

		如果(payload->trust_remote_name) {
			/* In this case server might provide a new name for the main payload.
			 * Choose *.sig filename based on this new name.
			 */
			常量 字符 *final_file = get_filename(realname);
			整数 remote_name_len = strlen(final_file) + 5;
			MALLOC(sig->remote_name, remote_name_len, FREE(sig->fileurl); FREE(sig); GOTO_ERR(handle, ALPM_ERR_MEMORY, cleanup));
			snprintf(sig->remote_name, remote_name_len, "%s.sig", final_file);
		}

		/* force the filename to be realname + ".sig" */
		整数 destfile_name_len = strlen(realname) + 5;
		MALLOC(sig->destfile_name, destfile_name_len, FREE(sig->remote_name);
				FREE(sig->fileurl); FREE(sig); GOTO_ERR(handle, ALPM_ERR_MEMORY, cleanup));
		snprintf(sig->destfile_name, destfile_name_len, "%s.sig", realname);

		sig->signature = 1;
		sig->handle = handle;
		sig->force = payload->force;
		sig->unlink_on_fail = payload->unlink_on_fail;
		sig->errors_ok = payload->signature_optional;
		/* set hard upper limit of 16KiB */
		sig->max_size = 16 * 1024;

		curl_add_payload(handle, curlm, sig, localpath);
		(*active_downloads_num)++;
	}

	/* time condition was met and we didn't download anything. we need to
	 * clean up the 0 byte .part file that's left behind. */
	如果(timecond == 1 && bytes_dl == 0) {
		_alpm_log(handle, ALPM_LOG_DEBUG, "%s: file met time condition\n",
			payload->remote_name);
		ret = 1;
		unlink(payload->tempfile_name);
		跳转 cleanup;
	}

	/* remote_size isn't necessarily the full size of the file, just what the
	 * server reported as remaining to download. compare it to what curl reported
	 * as actually being transferred during curl_easy_perform() */
	如果(remote_size != -1 && bytes_dl != -1 &&
			bytes_dl != remote_size) {
		_alpm_log(handle, ALPM_LOG_ERROR, _("%s appears to be truncated: %jd/%jd bytes\n"),
				payload->remote_name, (intmax_t)bytes_dl, (intmax_t)remote_size);
		GOTO_ERR(handle, ALPM_ERR_RETRIEVE, cleanup);
	}

	ret = 0;

cleanup:
	/* disconnect relationships from the curl handle for things that might go out
	 * of scope, but could still be touched on connection teardown. This really
	 * only applies to FTP transfers. */
	curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 1L);
	curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, (字符 *)NULL);

	如果(payload->localf != NULL) {
		fclose(payload->localf);
		utimes_long(payload->tempfile_name, remote_time);
	}

	如果(ret == 0) {
		如果(payload->destfile_name) {
			如果(rename(payload->tempfile_name, payload->destfile_name)) {
				_alpm_log(handle, ALPM_LOG_ERROR, _("could not rename %s to %s (%s)\n"),
						payload->tempfile_name, payload->destfile_name, strerror(errno));
				ret = -1;
			}
		}
	}

	如果((ret == -1 || dload_interrupted) && payload->unlink_on_fail &&
			payload->tempfile_name) {
		unlink(payload->tempfile_name);
	}

	如果(handle->dlcb) {
		alpm_download_event_completed_t cb_data = {0};
		cb_data.total = bytes_dl;
		cb_data.result = ret;
		handle->dlcb(handle->dlcb_ctx, payload->remote_name, ALPM_DOWNLOAD_COMPLETED, &cb_data);
	}

	curl_multi_remove_handle(curlm, curl);
	curl_easy_cleanup(curl);
	payload->curl = NULL;

	FREE(payload->fileurl);

	如果(ret == -1 && payload->errors_ok) {
		ret = -2;
	}

	如果(payload->signature) {
		/* free signature payload memory that was allocated earlier in dload.c */
		_alpm_dload_payload_reset(payload);
		FREE(payload);
	}

	返回 ret;
}

/* Returns 0 in case if a new download transaction has been successfully started
 * Returns -1 if am error happened while starting a new download
 */
静态 整数 curl_add_payload(alpm_handle_t *handle, CURLM *curlm,
		结构体 dload_payload *payload, 常量 字符 *localpath)
{
	size_t len;
	CURL *curl = NULL;
	字符 hostname[HOSTNAME_SIZE];
	整数 ret = -1;

	curl = curl_easy_init();
	payload->curl = curl;

	如果(payload->fileurl) {
		ASSERT(!payload->servers, GOTO_ERR(handle, ALPM_ERR_WRONG_ARGS, cleanup));
		ASSERT(!payload->filepath, GOTO_ERR(handle, ALPM_ERR_WRONG_ARGS, cleanup));
		payload->request_errors_ok = payload->errors_ok;
	} 否则 {
		常量 字符 *server = payload_next_server(payload);

		ASSERT(server, GOTO_ERR(handle, ALPM_ERR_SERVER_NONE, cleanup));
		ASSERT(payload->filepath, GOTO_ERR(handle, ALPM_ERR_WRONG_ARGS, cleanup));

		len = strlen(server) + strlen(payload->filepath) + 2;
		MALLOC(payload->fileurl, len, GOTO_ERR(handle, ALPM_ERR_MEMORY, cleanup));
		snprintf(payload->fileurl, len, "%s/%s", server, payload->filepath);
	}

	payload->tempfile_openmode = "wb";
	如果(!payload->remote_name) {
		STRDUP(payload->remote_name, get_filename(payload->fileurl),
			GOTO_ERR(handle, ALPM_ERR_MEMORY, cleanup));
	}
	如果(curl_gethost(payload->fileurl, hostname, 大小(hostname)) != 0) {
		_alpm_log(handle, ALPM_LOG_ERROR, _("url '%s' is invalid\n"), payload->fileurl);
		GOTO_ERR(handle, ALPM_ERR_SERVER_BAD_URL, cleanup);
	}

	如果(!payload->random_partfile && payload->remote_name && strlen(payload->remote_name) > 0) {
		如果(!payload->destfile_name) {
			payload->destfile_name = get_fullpath(localpath, payload->remote_name, "");
		}
		payload->tempfile_name = get_fullpath(localpath, payload->remote_name, ".part");
		如果(!payload->destfile_name || !payload->tempfile_name) {
			跳转 cleanup;
		}
	} 否则 {
		/* We want a random filename or the URL does not contain a filename, so download to a
		 * temporary location. We can not support resuming this kind of download; any partial
		 * transfers will be destroyed */
		payload->unlink_on_fail = 1;

		payload->localf = create_tempfile(payload, localpath);
		如果(payload->localf == NULL) {
			跳转 cleanup;
		}
	}

	curl_set_handle_opts(curl, payload);

	如果(payload->max_size == payload->initial_size && payload->max_size != 0) {
		/* .part file is complete */
		ret = 0;
		跳转 cleanup;
	}

	如果(payload->localf == NULL) {
		payload->localf = fopen(payload->tempfile_name, payload->tempfile_openmode);
		如果(payload->localf == NULL) {
			_alpm_log(handle, ALPM_LOG_ERROR,
					_("could not open file %s: %s\n"),
					payload->tempfile_name, strerror(errno));
			GOTO_ERR(handle, ALPM_ERR_RETRIEVE, cleanup);
		}
	}

	_alpm_log(handle, ALPM_LOG_DEBUG,
			"%s: opened tempfile for download: %s (%s)\n",
			payload->remote_name,
			payload->tempfile_name,
			payload->tempfile_openmode);

	curl_easy_setopt(curl, CURLOPT_WRITEDATA, payload->localf);
	curl_multi_add_handle(curlm, curl);

	如果(handle->dlcb) {
		alpm_download_event_init_t cb_data = {.optional = payload->errors_ok};
		handle->dlcb(handle->dlcb_ctx, payload->remote_name, ALPM_DOWNLOAD_INIT, &cb_data);
	}

	返回 0;

cleanup:
	curl_easy_cleanup(curl);
	返回 ret;
}

/*
 * Use to sort payloads by max size in decending order (largest -> smallest)
 */
静态 整数 compare_dload_payload_sizes(常量 空 *left_ptr, 常量 空 *right_ptr)
{
	结构体 dload_payload *left, *right;

	left = (结构体 dload_payload *) left_ptr;
	right = (结构体 dload_payload *) right_ptr;

	返回 right->max_size - left->max_size;
}

/* Returns -1 if an error happened for a required file
 * Returns 0 if a payload was actually downloaded
 * Returns 1 if no files were downloaded and all errors were non-fatal
 */
静态 整数 curl_download_internal(alpm_handle_t *handle,
		alpm_list_t *payloads /* struct dload_payload */,
		常量 字符 *localpath)
{
	整数 active_downloads_num = 0;
	整数 err = 0;
	整数 max_streams = handle->parallel_downloads;
	整数 updated = 0; /* was a file actually updated */
	CURLM *curlm = handle->curlm;
	size_t payloads_size = alpm_list_count(payloads);

	/* Sort payloads by package size */
	payloads = alpm_list_msort(payloads, payloads_size, &compare_dload_payload_sizes);

	当(active_downloads_num > 0 || payloads) {
		CURLMcode mc;

		循环(; active_downloads_num < max_streams && payloads; active_downloads_num++) {
			结构体 dload_payload *payload = payloads->data;

			如果(curl_add_payload(handle, curlm, payload, localpath) == 0) {
				payloads = payloads->next;
			} 否则 {
				/* The payload failed to start. Do not start any new downloads.
				 * Wait until all active downloads complete.
				 */
				_alpm_log(handle, ALPM_LOG_ERROR, _("failed to setup a download payload for %s\n"), payload->remote_name);
				payloads = NULL;
				err = -1;
			}
		}

		mc = curl_multi_perform(curlm, &active_downloads_num);
		如果(mc == CURLM_OK) {
			mc = curl_multi_wait(curlm, NULL, 0, 1000, NULL);
		}

		如果(mc != CURLM_OK) {
			_alpm_log(handle, ALPM_LOG_ERROR, _("curl returned error %d from transfer\n"), mc);
			payloads = NULL;
			err = -1;
		}

		当(true) {
			整数 msgs_left = 0;
			CURLMsg *msg = curl_multi_info_read(curlm, &msgs_left);
			如果(!msg) {
				中断;
			}
			如果(msg->msg == CURLMSG_DONE) {
				整数 ret = curl_check_finished_download(handle, curlm, msg,
						localpath, &active_downloads_num);
				如果(ret == -1) {
					/* if current payload failed to download then stop adding new payloads but wait for the
					 * current ones
					 */
					payloads = NULL;
					err = -1;
				} 否则 如果(ret == 0) {
					updated = 1;
				}
			} 否则 {
				_alpm_log(handle, ALPM_LOG_ERROR, _("curl transfer error: %d\n"), msg->msg);
			}
		}
	}

	整数 ret = err ? -1 : updated ? 0 : 1;
	_alpm_log(handle, ALPM_LOG_DEBUG, "curl_download_internal return code is %d\n", ret);
	返回 ret;
}

#endif

静态 整数 payload_download_fetchcb(结构体 dload_payload *payload,
		常量 字符 *server, 常量 字符 *localpath)
{
	整数 ret;
	字符 *fileurl;
	alpm_handle_t *handle = payload->handle;

	size_t len = strlen(server) + strlen(payload->filepath) + 2;
	MALLOC(fileurl, len, RET_ERR(handle, ALPM_ERR_MEMORY, -1));
	snprintf(fileurl, len, "%s/%s", server, payload->filepath);

	ret = handle->fetchcb(handle->fetchcb_ctx, fileurl, localpath, payload->force);
	free(fileurl);

	返回 ret;
}

/* Returns -1 if an error happened for a required file
 * Returns 0 if a payload was actually downloaded
 * Returns 1 if no files were downloaded and all errors were non-fatal
 */
整数 _alpm_download(alpm_handle_t *handle,
		alpm_list_t *payloads /* struct dload_payload */,
		常量 字符 *localpath)
{
	如果(handle->fetchcb == NULL) {
#ifdef HAVE_LIBCURL
		返回 curl_download_internal(handle, payloads, localpath);
#else
		RET_ERR(handle, ALPM_ERR_EXTERNAL_DOWNLOAD, -1);
#endif
	} 否则 {
		alpm_list_t *p;
		整数 updated = 0;
		循环(p = payloads; p; p = p->next) {
			结构体 dload_payload *payload = p->data;
			alpm_list_t *s;
			整数 ret = -1;

			如果(payload->fileurl) {
				ret = handle->fetchcb(handle->fetchcb_ctx, payload->fileurl, localpath, payload->force);
				如果 (ret != -1 && payload->download_signature) {
					/* Download signature if requested */
					字符 *sig_fileurl;
					size_t sig_len = strlen(payload->fileurl) + 5;
					整数 retsig = -1;

					MALLOC(sig_fileurl, sig_len, RET_ERR(handle, ALPM_ERR_MEMORY, -1));
					snprintf(sig_fileurl, sig_len, "%s.sig", payload->fileurl);

					retsig = handle->fetchcb(handle->fetchcb_ctx, sig_fileurl, localpath, payload->force);
					free(sig_fileurl);

					如果(!payload->signature_optional) {
						ret = retsig;
					}
				}
			} 否则 {
				循环(s = payload->cache_servers; s && ret == -1; s = s->next) {
					ret = payload_download_fetchcb(payload, s->data, localpath);
				}
				循环(s = payload->servers; s && ret == -1; s = s->next) {
					ret = payload_download_fetchcb(payload, s->data, localpath);
				}

				如果 (ret != -1 && payload->download_signature) {
					/* Download signature if requested */
					字符 *sig_fileurl;
					size_t sig_len = strlen(s->data) + strlen(payload->filepath) + 6;
					整数 retsig = -1;

					MALLOC(sig_fileurl, sig_len, RET_ERR(handle, ALPM_ERR_MEMORY, -1));
					snprintf(sig_fileurl, sig_len, "%s/%s.sig", (常量 字符 *)(s->data), payload->filepath);

					retsig = handle->fetchcb(handle->fetchcb_ctx, sig_fileurl, localpath, payload->force);
					free(sig_fileurl);

					如果(!payload->signature_optional) {
						ret = retsig;
					}
				}
			}

			如果(ret == -1 && !payload->errors_ok) {
				RET_ERR(handle, ALPM_ERR_EXTERNAL_DOWNLOAD, -1);
			} 否则 如果(ret == 0) {
				updated = 1;
			}
		}
		返回 updated ? 0 : 1;
	}
}

静态 字符 *filecache_find_url(alpm_handle_t *handle, 常量 字符 *url)
{
	常量 字符 *filebase = strrchr(url, '/');

	如果(filebase == NULL) {
		返回 NULL;
	}

	filebase++;
	如果(*filebase == '\0') {
		返回 NULL;
	}

	返回 _alpm_filecache_find(handle, filebase);
}

整数 SYMEXPORT alpm_fetch_pkgurl(alpm_handle_t *handle, 常量 alpm_list_t *urls,
	  alpm_list_t **fetched)
{
	常量 字符 *cachedir;
	alpm_list_t *payloads = NULL;
	常量 alpm_list_t *i;
	alpm_event_t event = {0};

	CHECK_HANDLE(handle, 返回 -1);
	ASSERT(*fetched == NULL, RET_ERR(handle, ALPM_ERR_WRONG_ARGS, -1));

	/* find a valid cache dir to download to */
	cachedir = _alpm_filecache_setup(handle);

	循环(i = urls; i; i = i->next) {
		字符 *url = i->data;

		/* attempt to find the file in our pkgcache */
		字符 *filepath = filecache_find_url(handle, url);
		如果(filepath) {
			/* the file is locally cached so add it to the output right away */
			alpm_list_append(fetched, filepath);
		} 否则 {
			结构体 dload_payload *payload = NULL;
			字符 *c;

			ASSERT(url, GOTO_ERR(handle, ALPM_ERR_WRONG_ARGS, err));
			CALLOC(payload, 1, 大小(*payload), GOTO_ERR(handle, ALPM_ERR_MEMORY, err));
			STRDUP(payload->fileurl, url, FREE(payload); GOTO_ERR(handle, ALPM_ERR_MEMORY, err));

			c = strrchr(url, '/');
			如果(c != NULL && strstr(c, ".pkg")) {
				/* we probably have a usable package filename to download to */
				payload->allow_resume = 1;
			} 否则 {
				payload->random_partfile = 1;
			}

			payload->handle = handle;
			payload->trust_remote_name = 1;
			payload->download_signature = (handle->siglevel & ALPM_SIG_PACKAGE);
			payload->signature_optional = (handle->siglevel & ALPM_SIG_PACKAGE_OPTIONAL);
			payloads = alpm_list_add(payloads, payload);
		}
	}

	如果(payloads) {
		event.type = ALPM_EVENT_PKG_RETRIEVE_START;
		event.pkg_retrieve.num = alpm_list_count(payloads);
		EVENT(handle, &event);
		如果(_alpm_download(handle, payloads, cachedir) == -1) {
			_alpm_log(handle, ALPM_LOG_WARNING, _("failed to retrieve some files\n"));
			event.type = ALPM_EVENT_PKG_RETRIEVE_FAILED;
			EVENT(handle, &event);

			GOTO_ERR(handle, ALPM_ERR_RETRIEVE, err);
		} 否则 {
			event.type = ALPM_EVENT_PKG_RETRIEVE_DONE;
			EVENT(handle, &event);
		}

		循环(i = payloads; i; i = i->next) {
			结构体 dload_payload *payload = i->data;
			字符 *filepath;

			如果(payload->destfile_name) {
				常量 字符 *filename = mbasename(payload->destfile_name);
				filepath = _alpm_filecache_find(handle, filename);
			} 否则 {
				STRDUP(filepath, payload->tempfile_name, GOTO_ERR(handle, ALPM_ERR_MEMORY, err));
			}
			如果(filepath) {
				alpm_list_append(fetched, filepath);
			} 否则 {
				_alpm_log(handle, ALPM_LOG_WARNING, _("download completed successfully but no file in the cache\n"));
				GOTO_ERR(handle, ALPM_ERR_RETRIEVE, err);
			}
		}

		alpm_list_free_inner(payloads, (alpm_list_fn_free)_alpm_dload_payload_reset);
		FREELIST(payloads);
	}

	返回 0;

err:
	alpm_list_free_inner(payloads, (alpm_list_fn_free)_alpm_dload_payload_reset);
	FREELIST(payloads);
	FREELIST(*fetched);

	返回 -1;
}

空 _alpm_dload_payload_reset(结构体 dload_payload *payload)
{
	ASSERT(payload, 返回);

	FREE(payload->remote_name);
	FREE(payload->tempfile_name);
	FREE(payload->destfile_name);
	FREE(payload->content_disp_name);
	FREE(payload->fileurl);
	FREE(payload->filepath);
	*payload = (结构体 dload_payload){0};
}
