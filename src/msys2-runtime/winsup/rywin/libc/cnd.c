/*-
 * SPDX-License-Identifier: BSD-2-Clause-FreeBSD
 *
 * Copyright (c) 2011 Ed Schouten <ed@FreeBSD.org>
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 *
 * $FreeBSD$
 */

#include <sys/cdefs.h>
__FBSDID("$FreeBSD$");

#include <errno.h>
#include <pthread.h>

#include "threads.h"

整数
cnd_broadcast(cnd_t *cond)
{

	如果 (pthread_cond_broadcast(cond) != 0)
		返回 (thrd_error);
	返回 (thrd_success);
}

空
cnd_destroy(cnd_t *cond)
{

	(空)pthread_cond_destroy(cond);
}

整数
cnd_init(cnd_t *cond)
{

	开关 (pthread_cond_init(cond, NULL)) {
	情况 0:
		返回 (thrd_success);
	情况 ENOMEM:
		返回 (thrd_nomem);
	默认:
		返回 (thrd_error);
	}
}

整数
cnd_signal(cnd_t *cond)
{

	如果 (pthread_cond_signal(cond) != 0)
		返回 (thrd_error);
	返回 (thrd_success);
}

整数
cnd_timedwait(cnd_t *restrict cond, mtx_t *restrict mtx,
    常量 结构体 timespec *restrict ts)
{

	开关 (pthread_cond_timedwait(cond, mtx, ts)) {
	情况 0:
		返回 (thrd_success);
	情况 ETIMEDOUT:
		返回 (thrd_timedout);
	默认:
		返回 (thrd_error);
	}
}

整数
cnd_wait(cnd_t *cond, mtx_t *mtx)
{

	如果 (pthread_cond_wait(cond, mtx) != 0)
		返回 (thrd_error);
	返回 (thrd_success);
}
