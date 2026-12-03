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
静态 ssize_t 写入(整数 fd, 常量 空 *buf, size_t count)
{
	ssize_t ret;
	做 {
		ret = write(fd, buf, count);
	} 当(ret == -1 && errno == EINTR);
	返回 ret;
}

静态 空 重置处理器(整数 signum)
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
静态 空 软中断处理器(整数 signum)
{
	console_cursor_move_end();

	如果(signum == SIGINT) {
		常量 字符 msg[] = "\nInterrupt signal received\n";
		写入(STDERR_FILENO, msg, ARRAYSIZE(msg) - 1);
	} 否则 {
		常量 字符 msg[] = "\nHangup signal received\n";
		写入(STDERR_FILENO, msg, ARRAYSIZE(msg) - 1);
	}
	写入(STDOUT_FILENO, CURSOR_SHOW_ANSICODE,
		大小(CURSOR_SHOW_ANSICODE) - 1);
	如果(alpm_trans_interrupt(config->handle) == 0) {
		/* a transaction is being interrupted, don't exit pacman yet. */
		返回;
	}
	alpm_unlock(config->handle);
	/* output a newline to be sure we clear any line we may be on */
	写入(STDOUT_FILENO, "\n", 1);
	_Exit(128 + signum);
}

空 install_soft_interrupt_handler(空)
{
	结构体 sigaction new_action;
	new_action.sa_handler = 软中断处理器;
	new_action.sa_flags = SA_RESTART;
	sigemptyset(&new_action.sa_mask);
	sigaddset(&new_action.sa_mask, SIGINT);
	sigaddset(&new_action.sa_mask, SIGHUP);

	sigaction(SIGINT, &new_action, NULL);
	sigaction(SIGHUP, &new_action, NULL);
}

空 remove_soft_interrupt_handler(空)
{
	重置处理器(SIGINT);
	重置处理器(SIGHUP);
}

静态 空 段错误处理器(整数 signum)
{
	sigset_t segvset;
	常量 字符 msg[] = "\nerror: segmentation fault\n"
		"Please submit a full bug report with --debug if appropriate.\n";
	console_cursor_move_end();
	写入(STDERR_FILENO, msg, 大小(msg) - 1);
	写入(STDOUT_FILENO, CURSOR_SHOW_ANSICODE,
		大小(CURSOR_SHOW_ANSICODE) - 1);

	/* restore the default handler */
	重置处理器(signum);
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
	new_action.sa_handler = 段错误处理器;
	sigfillset(&new_action.sa_mask);
	new_action.sa_flags = SA_RESTART;
	sigaction(SIGSEGV, &new_action, NULL);
}

静态 空 窗口变化处理器(整数 signum)
{
	(空)signum; /* suppress unused variable warnings */
	columns_cache_reset();
}

空 install_winch_handler(空)
{
	结构体 sigaction new_action;
	new_action.sa_handler = 窗口变化处理器;
	sigemptyset(&new_action.sa_mask);
	new_action.sa_flags = SA_RESTART;
	sigaction(SIGWINCH, &new_action, NULL);
}
