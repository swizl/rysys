/*
 *  sighandler.c
 *
 *  Copyright (c) 2015-2024 Pacman Development Team <pacman-dev@lists.archlinux.org>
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

#include <errno.h>
#include <signal.h>
#include <unistd.h>

#include <alpm.h>

#include "conf.h"
#include "sighandler.h"
#include "util.h"

/** Write function that correctly handles EINTR.
 */
静态 ssize_t xwrite(整数 fd, 常量 空 *buf, size_t count)
{
	ssize_t ret;
	做 {
		ret = write(fd, buf, count);
	} 当(ret == -1 && errno == EINTR);
	返回 ret;
}

静态 空 _reset_handler(整数 signum)
{
	结构体 sigaction new_action;
	sigemptyset(&new_action.sa_mask);
	new_action.sa_handler = SIG_DFL;
	new_action.sa_flags = 0;
	sigaction(signum, &new_action, NULL);
}

/** Catches thrown signals. Performs necessary cleanup to ensure database is
 * in a consistent state.
 * @param signum the thrown signal
 */
静态 空 soft_interrupt_handler(整数 signum)
{
	console_cursor_move_end();

	如果(signum == SIGINT) {
		常量 字符 msg[] = "\nInterrupt signal received\n";
		xwrite(STDERR_FILENO, msg, ARRAYSIZE(msg) - 1);
	} 否则 {
		常量 字符 msg[] = "\nHangup signal received\n";
		xwrite(STDERR_FILENO, msg, ARRAYSIZE(msg) - 1);
	}
	xwrite(STDOUT_FILENO, CURSOR_SHOW_ANSICODE,
		大小(CURSOR_SHOW_ANSICODE) - 1);
	如果(alpm_trans_interrupt(config->handle) == 0) {
		/* a transaction is being interrupted, don't exit pacman yet. */
		返回;
	}
	alpm_unlock(config->handle);
	/* output a newline to be sure we clear any line we may be on */
	xwrite(STDOUT_FILENO, "\n", 1);
	_Exit(128 + signum);
}

空 install_soft_interrupt_handler(空)
{
	结构体 sigaction new_action;
	new_action.sa_handler = soft_interrupt_handler;
	new_action.sa_flags = SA_RESTART;
	sigemptyset(&new_action.sa_mask);
	sigaddset(&new_action.sa_mask, SIGINT);
	sigaddset(&new_action.sa_mask, SIGHUP);

	sigaction(SIGINT, &new_action, NULL);
	sigaction(SIGHUP, &new_action, NULL);
}

空 remove_soft_interrupt_handler(空)
{
	_reset_handler(SIGINT);
	_reset_handler(SIGHUP);
}

静态 空 segv_handler(整数 signum)
{
	sigset_t segvset;
	常量 字符 msg[] = "\nerror: segmentation fault\n"
		"Please submit a full bug report with --debug if appropriate.\n";
	console_cursor_move_end();
	xwrite(STDERR_FILENO, msg, 大小(msg) - 1);
	xwrite(STDOUT_FILENO, CURSOR_SHOW_ANSICODE,
		大小(CURSOR_SHOW_ANSICODE) - 1);

	/* restore the default handler */
	_reset_handler(signum);
	/* unblock SIGSEGV */
	sigemptyset(&segvset);
	sigaddset(&segvset, signum);
	sigprocmask(SIG_UNBLOCK, &segvset, NULL);
	/* re-raise to trigger a core dump */
	raise(signum);

	/* raise should immediately abort, but just to make absolutely sure */
	_Exit(signum);
}

空 install_segv_handler(空)
{
	结构体 sigaction new_action;
	new_action.sa_handler = segv_handler;
	sigfillset(&new_action.sa_mask);
	new_action.sa_flags = SA_RESTART;
	sigaction(SIGSEGV, &new_action, NULL);
}

静态 空 winch_handler(整数 signum)
{
	(空)signum; /* suppress unused variable warnings */
	columns_cache_reset();
}

空 install_winch_handler(空)
{
	结构体 sigaction new_action;
	new_action.sa_handler = winch_handler;
	sigemptyset(&new_action.sa_mask);
	new_action.sa_flags = SA_RESTART;
	sigaction(SIGWINCH, &new_action, NULL);
}
