/*	$OpenBSD: nftw.c,v 1.4 2004/07/07 16:05:23 millert Exp $	*/

/*
 * Copyright (c) 2003, 2004 Todd C. Miller <Todd.Miller@courtesan.com>
 *
 * Permission to use, copy, modify, and distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
 * ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
 * ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
 * OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 *
 * Sponsored in part by the Defense Advanced Research Projects
 * Agency (DARPA) and Air Force Research Laboratory, Air Force
 * Materiel Command, USAF, under agreement number F39502-99-1-0512.
 */

#if 0
#if defined(LIBC_SCCS) && !defined(lint)
静态 常量 字符 rcsid[] = "$OpenBSD: nftw.c,v 1.4 2004/07/07 16:05:23 millert Exp $";
#endif /* LIBC_SCCS and not lint */
#endif

#ifdef __日月__
#include "winsup.h"
#endif
#include <sys/cdefs.h>
#if 0
__FBSDID("$FreeBSD: /repoman/r/ncvs/src/lib/libc/gen/nftw.c,v 1.1.2.1 2004/08/29 06:10:53 tjr Exp $");
#endif
#include <sys/types.h>
#include <sys/stat.h>
#include <errno.h>
#include <fts.h>
#include <ftw.h>
#include <limits.h>

整数
nftw(常量 字符 *path, 整数 (*fn)(常量 字符 *, 常量 结构体 stat *, 整数,
     结构体 FTW *), 整数 nfds 属性 ((unused)), 整数 ftwflags)
{
	字符 * 常量 paths[2] = { (字符 *)path, NULL };
	结构体 FTW ftw;
	FTSENT *cur;
	FTS *ftsp;
	整数 error = 0, ftsflags, fnflag, postorder, sverrno;

#if 0
	/* GLibc allows nfds < 1 and treats it as nfds == 1.  Since nfds is
	   not used in this OpenBSD version anyway, just ignore it for
	   Linux compatibility. */
	/* XXX - nfds is currently unused */
	如果 (nfds < 1 || nfds > OPEN_MAX) {
		errno = EINVAL;
		返回 (-1);
	}
#endif

	ftsflags = FTS_COMFOLLOW;
	如果 (!(ftwflags & FTW_CHDIR))
		ftsflags |= FTS_NOCHDIR;
	如果 (ftwflags & FTW_MOUNT)
		ftsflags |= FTS_XDEV;
	如果 (ftwflags & FTW_PHYS)
		ftsflags |= FTS_PHYSICAL;
	否则
		ftsflags |= FTS_LOGICAL;
	postorder = (ftwflags & FTW_DEPTH) != 0;
	ftsp = fts_open(paths, ftsflags, NULL);
	如果 (ftsp == NULL)
		返回 (-1);
	当 ((cur = fts_read(ftsp)) != NULL) {
		开关 (cur->fts_info) {
		情况 FTS_D:
			如果 (postorder)
				继续;
			fnflag = FTW_D;
			中断;
		情况 FTS_DNR:
			fnflag = FTW_DNR;
			中断;
		情况 FTS_DP:
			如果 (!postorder)
				继续;
			fnflag = FTW_DP;
			中断;
		情况 FTS_F:
		情况 FTS_DEFAULT:
			fnflag = FTW_F;
			中断;
		情况 FTS_NS:
		情况 FTS_NSOK:
			fnflag = FTW_NS;
			中断;
		情况 FTS_SL:
			fnflag = FTW_SL;
			中断;
		情况 FTS_SLNONE:
			fnflag = FTW_SLN;
			中断;
		情况 FTS_DC:
			errno = ELOOP;
			fallthrough;
		默认:
			error = -1;
			跳转 done;
		}
		ftw.base = cur->fts_pathlen - cur->fts_namelen;
		ftw.level = cur->fts_level;
		error = fn(cur->fts_path, cur->fts_statp, fnflag, &ftw);
		如果 (error != 0)
			中断;
	}
done:
	sverrno = errno;
	如果 (fts_close(ftsp) != 0 && error == 0)
		error = -1;
	否则
		errno = sverrno;
	返回 (error);
}
