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

空
mtx_destroy(mtx_t *mtx)
{

	(空)pthread_mutex_destroy(mtx);
}

整数
mtx_init(mtx_t *mtx, 整数 type)
{
	pthread_mutexattr_t attr;
	整数 mt;

	开关 (type) {
	情况 mtx_plain:
	情况 mtx_timed:
		mt = PTHREAD_MUTEX_NORMAL;
		中断;
	情况 mtx_plain | mtx_recursive:
	情况 mtx_timed | mtx_recursive:
		mt = PTHREAD_MUTEX_RECURSIVE;
		中断;
	默认:
		返回 (thrd_error);
	}

	如果 (pthread_mutexattr_init(&attr) != 0)
		返回 (thrd_error);
	如果 (pthread_mutexattr_settype(&attr, mt) != 0)
		返回 (thrd_error);
	如果 (pthread_mutex_init(mtx, &attr) != 0)
		返回 (thrd_error);
	返回 (thrd_success);
}

整数
mtx_lock(mtx_t *mtx)
{

	如果 (pthread_mutex_lock(mtx) != 0)
		返回 (thrd_error);
	返回 (thrd_success);
}

整数
mtx_timedlock(mtx_t *restrict mtx, 常量 结构体 timespec *restrict ts)
{

	开关 (pthread_mutex_timedlock(mtx, ts)) {
	情况 0:
		返回 (thrd_success);
	情况 ETIMEDOUT:
		返回 (thrd_timedout);
	默认:
		返回 (thrd_error);
	}
}

整数
mtx_trylock(mtx_t *mtx)
{

	开关 (pthread_mutex_trylock(mtx)) {
	情况 0:
		返回 (thrd_success);
	情况 EBUSY:
		返回 (thrd_busy);
	默认:
		返回 (thrd_error);
	}
}

整数
mtx_unlock(mtx_t *mtx)
{

	如果 (pthread_mutex_unlock(mtx) != 0)
		返回 (thrd_error);
	返回 (thrd_success);
}
