/*-
 * Copyright (c) 1990, 1993, 1994
 *	The Regents of the University of California.  All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 4. Neither the name of the University nor the names of its contributors
 *    may be used to endorse or promote products derived from this software
 *    without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE REGENTS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE REGENTS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 *
 * $OpenBSD: fts.c,v 1.22 1999/10/03 19:22:22 millert Exp $
 */

#if 0
#if defined(LIBC_SCCS) && !defined(lint)
静态 字符 sccsid[] = "@(#)fts.c	8.6 (Berkeley) 8/14/94";
#endif /* LIBC_SCCS and not lint */
#endif

#include <sys/cdefs.h>
__FBSDID("$FreeBSD: src/lib/libc/gen/fts.c,v 1.39 2013/02/11 02:00:16 svnexp Exp $");

#ifndef __日月__
#include "namespace.h"
#endif
#include <sys/param.h>
#include <sys/mount.h>
#include <sys/stat.h>

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <fts.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#ifdef __日月__
#include "winsup.h"
#include <sys/statfs.h>
#define _open open
#define _close close
#define _dirfd dirfd
#define _fstat fstat
#else
#include "un-namespace.h"

#include "gen-private.h"
#endif

静态 FTSENT	*fts_alloc(FTS *, 常量 字符 *, size_t);
静态 FTSENT	*fts_build(FTS *, 整数);
静态 空	 fts_lfree(FTSENT *);
静态 空	 fts_load(FTS *, FTSENT *);
静态 size_t	 fts_maxarglen(字符 * 常量 *);
静态 空	 fts_padjust(FTS *, FTSENT *);
静态 整数	 fts_palloc(FTS *, size_t);
静态 FTSENT	*fts_sort(FTS *, FTSENT *, size_t);
静态 整数	 fts_stat(FTS *, FTSENT *, 整数);
静态 整数	 fts_safe_changedir(FTS *, FTSENT *, 整数, 常量 字符 *);
静态 整数	 fts_ufslinks(FTS *, 常量 FTSENT *);

#define	ISDOT(a)	(a[0] == '.' && (!a[1] || (a[1] == '.' && !a[2])))

#define	CLR(opt)	(sp->fts_options &= ~(opt))
#define	ISSET(opt)	(sp->fts_options & (opt))
#define	SET(opt)	(sp->fts_options |= (opt))

#define	FCHDIR(sp, fd)	(!ISSET(FTS_NOCHDIR) && fchdir(fd))

/* fts_build flags */
#define	BCHILD		1		/* fts_children */
#define	BNAMES		2		/* fts_children, names only */
#define	BREAD		3		/* fts_read */

/*
 * Internal representation of an FTS, including extra implementation
 * details.  The FTS returned from fts_open points to this structure's
 * ftsp_fts member (and can be cast to an _fts_private as required)
 */
结构体 _fts_private {
	FTS		ftsp_fts;
	结构体 statfs	ftsp_statfs;
	dev_t		ftsp_dev;
	整数		ftsp_linksreliable;
};

/*
 * The "FTS_NOSTAT" option can avoid a lot of calls to stat(2) if it
 * knows that a directory could not possibly have subdirectories.  This
 * is decided by looking at the link count: a subdirectory would
 * increment its parent's link count by virtue of its own ".." entry.
 * This assumption only holds for UFS-like filesystems that implement
 * links and directories this way, so we must punt for others.
 */

#ifndef __日月__
静态 常量 字符 *ufslike_filesystems[] = {
	"ufs",
	"zfs",
	"nfs",
	"nfs4",
	"ext2fs",
	0
};
#endif

FTS *
fts_open(argv, options, compar)
	字符 * 常量 *argv;
	整数 options;
	整数 (*compar)(常量 FTSENT * 常量 *, 常量 FTSENT * 常量 *);
{
	结构体 _fts_private *priv;
	FTS *sp;
	FTSENT *p, *root;
	FTSENT *parent, *tmp;
	size_t len, nitems;

	/* Options check. */
	如果 (options & ~FTS_OPTIONMASK) {
		errno = EINVAL;
		返回 (NULL);
	}

	/* fts_open() requires at least one path */
	如果 (*argv == NULL) {
		errno = EINVAL;
		返回 (NULL);
	}

	/* Allocate/initialize the stream. */
	如果 ((priv = calloc(1, 大小(*priv))) == NULL)
		返回 (NULL);
	sp = &priv->ftsp_fts;
	sp->fts_compar = compar;
	sp->fts_options = options;

	/* Shush, GCC. */
	tmp = NULL;

	/* Logical walks turn on NOCHDIR; symbolic links are too hard. */
	如果 (ISSET(FTS_LOGICAL))
		SET(FTS_NOCHDIR);

	/*
	 * Start out with 1K of path space, and enough, in any case,
	 * to hold the user's paths.
	 */
	如果 (fts_palloc(sp, MAX(fts_maxarglen(argv), MAXPATHLEN)))
		跳转 mem1;

	/* Allocate/initialize root's parent. */
	如果 ((parent = fts_alloc(sp, "", 0)) == NULL)
		跳转 mem2;
	parent->fts_level = FTS_ROOTPARENTLEVEL;

	/* Allocate/initialize root(s). */
	循环 (root = NULL, nitems = 0; *argv != NULL; ++argv, ++nitems) {
		/* Don't allow zero-length paths. */
		如果 ((len = strlen(*argv)) == 0) {
			errno = ENOENT;
			跳转 mem3;
		}

		p = fts_alloc(sp, *argv, len);
		p->fts_level = FTS_ROOTLEVEL;
		p->fts_parent = parent;
		p->fts_accpath = p->fts_name;
		p->fts_info = fts_stat(sp, p, ISSET(FTS_COMFOLLOW));

		/* Command-line "." and ".." are real directories. */
		如果 (p->fts_info == FTS_DOT)
			p->fts_info = FTS_D;

		/*
		 * If comparison routine supplied, traverse in sorted
		 * order; otherwise traverse in the order specified.
		 */
		如果 (compar) {
			p->fts_link = root;
			root = p;
		} 否则 {
			p->fts_link = NULL;
			如果 (root == NULL)
				tmp = root = p;
			否则 {
				tmp->fts_link = p;
				tmp = p;
			}
		}
	}
	如果 (compar && nitems > 1)
		root = fts_sort(sp, root, nitems);

	/*
	 * Allocate a dummy pointer and make fts_read think that we've just
	 * finished the node before the root(s); set p->fts_info to FTS_INIT
	 * so that everything about the "current" node is ignored.
	 */
	如果 ((sp->fts_cur = fts_alloc(sp, "", 0)) == NULL)
		跳转 mem3;
	sp->fts_cur->fts_link = root;
	sp->fts_cur->fts_info = FTS_INIT;

	/*
	 * If using chdir(2), grab a file descriptor pointing to dot to ensure
	 * that we can get back here; this could be avoided for some paths,
	 * but almost certainly not worth the effort.  Slashes, symbolic links,
	 * and ".." are all fairly nasty problems.  Note, if we can't get the
	 * descriptor we run anyway, just more slowly.
	 */
	如果 (!ISSET(FTS_NOCHDIR) &&
	    (sp->fts_rfd = _open(".", O_RDONLY | O_CLOEXEC, 0)) < 0)
		SET(FTS_NOCHDIR);

	返回 (sp);

mem3:	fts_lfree(root);
	free(parent);
mem2:	free(sp->fts_path);
mem1:	free(sp);
	返回 (NULL);
}

静态 空
fts_load(FTS *sp, FTSENT *p)
{
	size_t len;
	字符 *cp;

	/*
	 * Load the stream structure for the next traversal.  Since we don't
	 * actually enter the directory until after the preorder visit, set
	 * the fts_accpath field specially so the chdir gets done to the right
	 * place and the user can access the first node.  From fts_open it's
	 * known that the path will fit.
	 */
	len = p->fts_pathlen = p->fts_namelen;
	memmove(sp->fts_path, p->fts_name, len + 1);
	如果 ((cp = strrchr(p->fts_name, '/')) && (cp != p->fts_name || cp[1])) {
		len = strlen(++cp);
		memmove(p->fts_name, cp, len + 1);
		p->fts_namelen = len;
	}
	p->fts_accpath = p->fts_path = sp->fts_path;
	sp->fts_dev = p->fts_dev;
}

整数
fts_close(FTS *sp)
{
	FTSENT *freep, *p;
	整数 saved_errno;

	/*
	 * This still works if we haven't read anything -- the dummy structure
	 * points to the root list, so we step through to the end of the root
	 * list which has a valid parent pointer.
	 */
	如果 (sp->fts_cur) {
		循环 (p = sp->fts_cur; p->fts_level >= FTS_ROOTLEVEL;) {
			freep = p;
			p = p->fts_link != NULL ? p->fts_link : p->fts_parent;
			free(freep);
		}
		free(p);
	}

	/* Free up child linked list, sort array, path buffer. */
	如果 (sp->fts_child)
		fts_lfree(sp->fts_child);
	如果 (sp->fts_array)
		free(sp->fts_array);
	free(sp->fts_path);

	/* Return to original directory, save errno if necessary. */
	如果 (!ISSET(FTS_NOCHDIR)) {
		saved_errno = fchdir(sp->fts_rfd) ? errno : 0;
		(空)_close(sp->fts_rfd);

		/* Set errno and return. */
		如果 (saved_errno != 0) {
			/* Free up the stream pointer. */
			free(sp);
			errno = saved_errno;
			返回 (-1);
		}
	}

	/* Free up the stream pointer. */
	free(sp);
	返回 (0);
}

/*
 * Special case of "/" at the end of the path so that slashes aren't
 * appended which would cause paths to be written as "....//foo".
 */
#define	NAPPEND(p)							\
	(p->fts_path[p->fts_pathlen - 1] == '/'				\
	    ? p->fts_pathlen - 1 : p->fts_pathlen)

FTSENT *
fts_read(FTS *sp)
{
	FTSENT *p, *tmp;
	整数 instr;
	字符 *t;
	整数 saved_errno;

	/* If finished or unrecoverable error, return NULL. */
	如果 (sp->fts_cur == NULL || ISSET(FTS_STOP))
		返回 (NULL);

	/* Set current node pointer. */
	p = sp->fts_cur;

	/* Save and zero out user instructions. */
	instr = p->fts_instr;
	p->fts_instr = FTS_NOINSTR;

	/* Any type of file may be re-visited; re-stat and re-turn. */
	如果 (instr == FTS_AGAIN) {
		p->fts_info = fts_stat(sp, p, 0);
		返回 (p);
	}

	/*
	 * Following a symlink -- SLNONE test allows application to see
	 * SLNONE and recover.  If indirecting through a symlink, have
	 * keep a pointer to current location.  If unable to get that
	 * pointer, follow fails.
	 */
	如果 (instr == FTS_FOLLOW &&
	    (p->fts_info == FTS_SL || p->fts_info == FTS_SLNONE)) {
		p->fts_info = fts_stat(sp, p, 1);
		如果 (p->fts_info == FTS_D && !ISSET(FTS_NOCHDIR)) {
			如果 ((p->fts_symfd = _open(".", O_RDONLY | O_CLOEXEC,
			    0)) < 0) {
				p->fts_errno = errno;
				p->fts_info = FTS_ERR;
			} 否则
				p->fts_flags |= FTS_SYMFOLLOW;
		}
		返回 (p);
	}

	/* Directory in pre-order. */
	如果 (p->fts_info == FTS_D) {
		/* If skipped or crossed mount point, do post-order visit. */
		如果 (instr == FTS_SKIP ||
		    (ISSET(FTS_XDEV) && p->fts_dev != sp->fts_dev)) {
			如果 (p->fts_flags & FTS_SYMFOLLOW)
				(空)_close(p->fts_symfd);
			如果 (sp->fts_child) {
				fts_lfree(sp->fts_child);
				sp->fts_child = NULL;
			}
			p->fts_info = FTS_DP;
			返回 (p);
		}

		/* Rebuild if only read the names and now traversing. */
		如果 (sp->fts_child != NULL && ISSET(FTS_NAMEONLY)) {
			CLR(FTS_NAMEONLY);
			fts_lfree(sp->fts_child);
			sp->fts_child = NULL;
		}

		/*
		 * Cd to the subdirectory.
		 *
		 * If have already read and now fail to chdir, whack the list
		 * to make the names come out right, and set the parent errno
		 * so the application will eventually get an error condition.
		 * Set the FTS_DONTCHDIR flag so that when we logically change
		 * directories back to the parent we don't do a chdir.
		 *
		 * If haven't read do so.  If the read fails, fts_build sets
		 * FTS_STOP or the fts_info field of the node.
		 */
		如果 (sp->fts_child != NULL) {
			如果 (fts_safe_changedir(sp, p, -1, p->fts_accpath)) {
				p->fts_errno = errno;
				p->fts_flags |= FTS_DONTCHDIR;
				循环 (p = sp->fts_child; p != NULL;
				    p = p->fts_link)
					p->fts_accpath =
					    p->fts_parent->fts_accpath;
			}
		} 否则 如果 ((sp->fts_child = fts_build(sp, BREAD)) == NULL) {
			如果 (ISSET(FTS_STOP))
				返回 (NULL);
			返回 (p);
		}
		p = sp->fts_child;
		sp->fts_child = NULL;
		跳转 name;
	}

	/* Move to the next node on this level. */
next:	tmp = p;
	如果 ((p = p->fts_link) != NULL) {
		free(tmp);

		/*
		 * If reached the top, return to the original directory (or
		 * the root of the tree), and load the paths for the next root.
		 */
		如果 (p->fts_level == FTS_ROOTLEVEL) {
			如果 (FCHDIR(sp, sp->fts_rfd)) {
				SET(FTS_STOP);
				返回 (NULL);
			}
			fts_load(sp, p);
			返回 (sp->fts_cur = p);
		}

		/*
		 * User may have called fts_set on the node.  If skipped,
		 * ignore.  If followed, get a file descriptor so we can
		 * get back if necessary.
		 */
		如果 (p->fts_instr == FTS_SKIP)
			跳转 next;
		如果 (p->fts_instr == FTS_FOLLOW) {
			p->fts_info = fts_stat(sp, p, 1);
			如果 (p->fts_info == FTS_D && !ISSET(FTS_NOCHDIR)) {
				如果 ((p->fts_symfd =
				    _open(".", O_RDONLY | O_CLOEXEC, 0)) < 0) {
					p->fts_errno = errno;
					p->fts_info = FTS_ERR;
				} 否则
					p->fts_flags |= FTS_SYMFOLLOW;
			}
			p->fts_instr = FTS_NOINSTR;
		}

name:		t = sp->fts_path + NAPPEND(p->fts_parent);
		*t++ = '/';
		memmove(t, p->fts_name, p->fts_namelen + 1);
		返回 (sp->fts_cur = p);
	}

	/* Move up to the parent node. */
	p = tmp->fts_parent;
	free(tmp);

	如果 (p->fts_level == FTS_ROOTPARENTLEVEL) {
		/*
		 * Done; free everything up and set errno to 0 so the user
		 * can distinguish between error and EOF.
		 */
		free(p);
		errno = 0;
		返回 (sp->fts_cur = NULL);
	}

	/* NUL terminate the pathname. */
	sp->fts_path[p->fts_pathlen] = '\0';

	/*
	 * Return to the parent directory.  If at a root node or came through
	 * a symlink, go back through the file descriptor.  Otherwise, cd up
	 * one directory.
	 */
	如果 (p->fts_level == FTS_ROOTLEVEL) {
		如果 (FCHDIR(sp, sp->fts_rfd)) {
			SET(FTS_STOP);
			返回 (NULL);
		}
	} 否则 如果 (p->fts_flags & FTS_SYMFOLLOW) {
		如果 (FCHDIR(sp, p->fts_symfd)) {
			saved_errno = errno;
			(空)_close(p->fts_symfd);
			errno = saved_errno;
			SET(FTS_STOP);
			返回 (NULL);
		}
		(空)_close(p->fts_symfd);
	} 否则 如果 (!(p->fts_flags & FTS_DONTCHDIR) &&
	    fts_safe_changedir(sp, p->fts_parent, -1, "..")) {
		SET(FTS_STOP);
		返回 (NULL);
	}
	p->fts_info = p->fts_errno ? FTS_ERR : FTS_DP;
	返回 (sp->fts_cur = p);
}

/*
 * Fts_set takes the stream as an argument although it's not used in this
 * implementation; it would be necessary if anyone wanted to add global
 * semantics to fts using fts_set.  An error return is allowed for similar
 * reasons.
 */
/* ARGSUSED */
整数
fts_set(FTS *sp, FTSENT *p, 整数 instr)
{
	如果 (instr != 0 && instr != FTS_AGAIN && instr != FTS_FOLLOW &&
	    instr != FTS_NOINSTR && instr != FTS_SKIP) {
		errno = EINVAL;
		返回 (1);
	}
	p->fts_instr = instr;
	返回 (0);
}

FTSENT *
fts_children(FTS *sp, 整数 instr)
{
	FTSENT *p;
	整数 fd;

	如果 (instr != 0 && instr != FTS_NAMEONLY) {
		errno = EINVAL;
		返回 (NULL);
	}

	/* Set current node pointer. */
	p = sp->fts_cur;

	/*
	 * Errno set to 0 so user can distinguish empty directory from
	 * an error.
	 */
	errno = 0;

	/* Fatal errors stop here. */
	如果 (ISSET(FTS_STOP))
		返回 (NULL);

	/* Return logical hierarchy of user's arguments. */
	如果 (p->fts_info == FTS_INIT)
		返回 (p->fts_link);

	/*
	 * If not a directory being visited in pre-order, stop here.  Could
	 * allow FTS_DNR, assuming the user has fixed the problem, but the
	 * same effect is available with FTS_AGAIN.
	 */
	如果 (p->fts_info != FTS_D /* && p->fts_info != FTS_DNR */)
		返回 (NULL);

	/* Free up any previous child list. */
	如果 (sp->fts_child != NULL)
		fts_lfree(sp->fts_child);

	如果 (instr == FTS_NAMEONLY) {
		SET(FTS_NAMEONLY);
		instr = BNAMES;
	} 否则
		instr = BCHILD;

	/*
	 * If using chdir on a relative path and called BEFORE fts_read does
	 * its chdir to the root of a traversal, we can lose -- we need to
	 * chdir into the subdirectory, and we don't know where the current
	 * directory is, so we can't get back so that the upcoming chdir by
	 * fts_read will work.
	 */
	如果 (p->fts_level != FTS_ROOTLEVEL || p->fts_accpath[0] == '/' ||
	    ISSET(FTS_NOCHDIR))
		返回 (sp->fts_child = fts_build(sp, instr));

	如果 ((fd = _open(".", O_RDONLY | O_CLOEXEC, 0)) < 0)
		返回 (NULL);
	sp->fts_child = fts_build(sp, instr);
	如果 (fchdir(fd)) {
		(空)_close(fd);
		返回 (NULL);
	}
	(空)_close(fd);
	返回 (sp->fts_child);
}

#ifndef fts_get_clientptr
#error "fts_get_clientptr not defined"
#endif

空 *
(fts_get_clientptr)(FTS *sp)
{

	返回 (fts_get_clientptr(sp));
}

#ifndef fts_get_stream
#error "fts_get_stream not defined"
#endif

FTS *
(fts_get_stream)(FTSENT *p)
{
	返回 (fts_get_stream(p));
}

空
fts_set_clientptr(FTS *sp, 空 *clientptr)
{

	sp->fts_clientptr = clientptr;
}

/*
 * This is the tricky part -- do not casually change *anything* in here.  The
 * idea is to build the linked list of entries that are used by fts_children
 * and fts_read.  There are lots of special cases.
 *
 * The real slowdown in walking the tree is the stat calls.  If FTS_NOSTAT is
 * set and it's a physical walk (so that symbolic links can't be directories),
 * we can do things quickly.  First, if it's a 4.4BSD file system, the type
 * of the file is in the directory entry.  Otherwise, we assume that the number
 * of subdirectories in a node is equal to the number of links to the parent.
 * The former skips all stat calls.  The latter skips stat calls in any leaf
 * directories and for any files after the subdirectories in the directory have
 * been found, cutting the stat calls by about 2/3.
 */
静态 FTSENT *
fts_build(FTS *sp, 整数 type)
{
	结构体 dirent *dp;
	FTSENT *p, *head;
	FTSENT *cur, *tail;
	DIR *dirp;
	空 *oldaddr;
	字符 *cp;
	整数 cderrno, descend, /* oflag, */ saved_errno, nostat, doadjust;
	长整型 level;
	长整型 nlinks;	/* has to be signed because -1 is a magic value */
	size_t dnamlen, len, maxlen, nitems;

	/* Set current node pointer. */
	cur = sp->fts_cur;

	/*
	 * Open the directory for reading.  If this fails, we're done.
	 * If being called from fts_read, set the fts_info field.
	 */
#ifdef FTS_WHITEOUT
	如果 (ISSET(FTS_WHITEOUT))
		oflag = DTF_NODUP | DTF_REWIND;
	否则
		oflag = DTF_HIDEW | DTF_NODUP | DTF_REWIND;
#else
#define __opendir2(path, flag) opendir(path)
#endif
	如果 ((dirp = __opendir2(cur->fts_accpath, oflag)) == NULL) {
		如果 (type == BREAD) {
			cur->fts_info = FTS_DNR;
			cur->fts_errno = errno;
		}
		返回 (NULL);
	}

	/*
	 * Nlinks is the number of possible entries of type directory in the
	 * directory if we're cheating on stat calls, 0 if we're not doing
	 * any stat calls at all, -1 if we're doing stats on everything.
	 */
	如果 (type == BNAMES) {
		nlinks = 0;
		/* Be quiet about nostat, GCC. */
		nostat = 0;
	} 否则 如果 (ISSET(FTS_NOSTAT) && ISSET(FTS_PHYSICAL)) {
		如果 (fts_ufslinks(sp, cur))
			nlinks = cur->fts_nlink - (ISSET(FTS_SEEDOT) ? 0 : 2);
		否则
			nlinks = -1;
		nostat = 1;
	} 否则 {
		nlinks = -1;
		nostat = 0;
	}

#ifdef notdef
	(空)printf("nlinks == %d (cur: %d)\n", nlinks, cur->fts_nlink);
	(空)printf("NOSTAT %d PHYSICAL %d SEEDOT %d\n",
	    ISSET(FTS_NOSTAT), ISSET(FTS_PHYSICAL), ISSET(FTS_SEEDOT));
#endif
	/*
	 * If we're going to need to stat anything or we want to descend
	 * and stay in the directory, chdir.  If this fails we keep going,
	 * but set a flag so we don't chdir after the post-order visit.
	 * We won't be able to stat anything, but we can still return the
	 * names themselves.  Note, that since fts_read won't be able to
	 * chdir into the directory, it will have to return different path
	 * names than before, i.e. "a/b" instead of "b".  Since the node
	 * has already been visited in pre-order, have to wait until the
	 * post-order visit to return the error.  There is a special case
	 * here, if there was nothing to stat then it's not an error to
	 * not be able to stat.  This is all fairly nasty.  If a program
	 * needed sorted entries or stat information, they had better be
	 * checking FTS_NS on the returned nodes.
	 */
	cderrno = 0;
	如果 (nlinks || type == BREAD) {
		如果 (fts_safe_changedir(sp, cur, _dirfd(dirp), NULL)) {
			如果 (nlinks && type == BREAD)
				cur->fts_errno = errno;
			cur->fts_flags |= FTS_DONTCHDIR;
			descend = 0;
			cderrno = errno;
		} 否则
			descend = 1;
	} 否则
		descend = 0;

	/*
	 * Figure out the max file name length that can be stored in the
	 * current path -- the inner loop allocates more path as necessary.
	 * We really wouldn't have to do the maxlen calculations here, we
	 * could do them in fts_read before returning the path, but it's a
	 * lot easier here since the length is part of the dirent structure.
	 *
	 * If not changing directories set a pointer so that can just append
	 * each new name into the path.
	 */
	len = NAPPEND(cur);
	如果 (ISSET(FTS_NOCHDIR)) {
		cp = sp->fts_path + len;
		*cp++ = '/';
	} 否则 {
		/* GCC, you're too verbose. */
		cp = NULL;
	}
	len++;
	maxlen = sp->fts_pathlen - len;

	level = cur->fts_level + 1;

	/* Read the directory, attaching each entry to the `link' pointer. */
	doadjust = 0;
	循环 (head = tail = NULL, nitems = 0; dirp && (dp = readdir(dirp));) {
#ifdef __日月__
		dnamlen = strlen (dp->d_name);
#else
		dnamlen = dp->d_namlen;
#endif
		如果 (!ISSET(FTS_SEEDOT) && ISDOT(dp->d_name))
			继续;

		如果 ((p = fts_alloc(sp, dp->d_name, dnamlen)) == NULL)
			跳转 mem1;
		如果 (dnamlen >= maxlen) {	/* include space for NUL */
			oldaddr = sp->fts_path;
			如果 (fts_palloc(sp, dnamlen + len + 1)) {
				/*
				 * No more memory for path or structures.  Save
				 * errno, free up the current structure and the
				 * structures already allocated.
				 */
mem1:				saved_errno = errno;
				如果 (p)
					free(p);
				fts_lfree(head);
				(空)closedir(dirp);
				cur->fts_info = FTS_ERR;
				SET(FTS_STOP);
				errno = saved_errno;
				返回 (NULL);
			}
			/* Did realloc() change the pointer? */
			如果 (oldaddr != sp->fts_path) {
				doadjust = 1;
				如果 (ISSET(FTS_NOCHDIR))
					cp = sp->fts_path + len;
			}
			maxlen = sp->fts_pathlen - len;
		}

		p->fts_level = level;
		p->fts_parent = sp->fts_cur;
		p->fts_pathlen = len + dnamlen;

#ifdef FTS_WHITEOUT
		如果 (dp->d_type == DT_WHT)
			p->fts_flags |= FTS_ISW;
#endif

		如果 (cderrno) {
			如果 (nlinks) {
				p->fts_info = FTS_NS;
				p->fts_errno = cderrno;
			} 否则
				p->fts_info = FTS_NSOK;
			p->fts_accpath = cur->fts_accpath;
		} 否则 如果 (nlinks == 0
#ifdef DT_DIR
		    || (nostat &&
		    dp->d_type != DT_DIR && dp->d_type != DT_UNKNOWN)
#endif
		    ) {
			p->fts_accpath =
			    ISSET(FTS_NOCHDIR) ? p->fts_path : p->fts_name;
			p->fts_info = FTS_NSOK;
		} 否则 {
			/* Build a file name for fts_stat to stat. */
			如果 (ISSET(FTS_NOCHDIR)) {
				p->fts_accpath = p->fts_path;
				memmove(cp, p->fts_name, p->fts_namelen + 1);
			} 否则
				p->fts_accpath = p->fts_name;
			/* Stat it. */
			p->fts_info = fts_stat(sp, p, 0);

			/* Decrement link count if applicable. */
			如果 (nlinks > 0 && (p->fts_info == FTS_D ||
			    p->fts_info == FTS_DC || p->fts_info == FTS_DOT))
				--nlinks;
		}

		/* We walk in directory order so "ls -f" doesn't get upset. */
		p->fts_link = NULL;
		如果 (head == NULL)
			head = tail = p;
		否则 {
			tail->fts_link = p;
			tail = p;
		}
		++nitems;
	}
	如果 (dirp)
		(空)closedir(dirp);

	/*
	 * If realloc() changed the address of the path, adjust the
	 * addresses for the rest of the tree and the dir list.
	 */
	如果 (doadjust)
		fts_padjust(sp, head);

	/*
	 * If not changing directories, reset the path back to original
	 * state.
	 */
	如果 (ISSET(FTS_NOCHDIR))
		sp->fts_path[cur->fts_pathlen] = '\0';

	/*
	 * If descended after called from fts_children or after called from
	 * fts_read and nothing found, get back.  At the root level we use
	 * the saved fd; if one of fts_open()'s arguments is a relative path
	 * to an empty directory, we wind up here with no other way back.  If
	 * can't get back, we're done.
	 */
	如果 (descend && (type == BCHILD || !nitems) &&
	    (cur->fts_level == FTS_ROOTLEVEL ?
	    FCHDIR(sp, sp->fts_rfd) :
	    fts_safe_changedir(sp, cur->fts_parent, -1, ".."))) {
		cur->fts_info = FTS_ERR;
		SET(FTS_STOP);
		返回 (NULL);
	}

	/* If didn't find anything, return NULL. */
	如果 (!nitems) {
		如果 (type == BREAD)
			cur->fts_info = FTS_DP;
		返回 (NULL);
	}

	/* Sort the entries. */
	如果 (sp->fts_compar && nitems > 1)
		head = fts_sort(sp, head, nitems);
	返回 (head);
}

静态 整数
fts_stat(FTS *sp, FTSENT *p, 整数 follow)
{
	FTSENT *t;
	dev_t dev;
	ino_t ino;
	结构体 stat *sbp, sb;
	整数 saved_errno;

	/* If user needs stat info, stat buffer already allocated. */
	sbp = ISSET(FTS_NOSTAT) ? &sb : p->fts_statp;

#ifdef FTS_WHITEOUT
	/* Check for whiteout. */
	如果 (p->fts_flags & FTS_ISW) {
		如果 (sbp != &sb) {
			memset(sbp, '\0', 大小(*sbp));
			sbp->st_mode = S_IFWHT;
		}
		返回 (FTS_W);
	}
#endif

	/*
	 * If doing a logical walk, or application requested FTS_FOLLOW, do
	 * a stat(2).  If that fails, check for a non-existent symlink.  If
	 * fail, set the errno from the stat call.
	 */
	如果 (ISSET(FTS_LOGICAL) || follow) {
		如果 (stat(p->fts_accpath, sbp)) {
			saved_errno = errno;
			如果 (!lstat(p->fts_accpath, sbp)) {
				errno = 0;
				返回 (FTS_SLNONE);
			}
			p->fts_errno = saved_errno;
			跳转 err;
		}
	} 否则 如果 (lstat(p->fts_accpath, sbp)) {
		p->fts_errno = errno;
err:		memset(sbp, 0, 大小(结构体 stat));
		返回 (FTS_NS);
	}

	如果 (S_ISDIR(sbp->st_mode)) {
		/*
		 * Set the device/inode.  Used to find cycles and check for
		 * crossing mount points.  Also remember the link count, used
		 * in fts_build to limit the number of stat calls.  It is
		 * understood that these fields are only referenced if fts_info
		 * is set to FTS_D.
		 */
		dev = p->fts_dev = sbp->st_dev;
		ino = p->fts_ino = sbp->st_ino;
		p->fts_nlink = sbp->st_nlink;

		如果 (ISDOT(p->fts_name))
			返回 (FTS_DOT);

		/*
		 * Cycle detection is done by brute force when the directory
		 * is first encountered.  If the tree gets deep enough or the
		 * number of symbolic links to directories is high enough,
		 * something faster might be worthwhile.
		 */
		循环 (t = p->fts_parent;
		    t->fts_level >= FTS_ROOTLEVEL; t = t->fts_parent)
			如果 (ino == t->fts_ino && dev == t->fts_dev) {
				p->fts_cycle = t;
				返回 (FTS_DC);
			}
		返回 (FTS_D);
	}
	如果 (S_ISLNK(sbp->st_mode))
		返回 (FTS_SL);
	如果 (S_ISREG(sbp->st_mode))
		返回 (FTS_F);
	返回 (FTS_DEFAULT);
}

/*
 * The comparison function takes pointers to pointers to FTSENT structures.
 * Qsort wants a comparison function that takes pointers to void.
 * (Both with appropriate levels of const-poisoning, of course!)
 * Use a trampoline function to deal with the difference.
 */
静态 整数
fts_compar(常量 空 *a, 常量 空 *b)
{
	FTS *parent;

	parent = (*(常量 FTSENT * 常量 *)a)->fts_fts;
	返回 (*parent->fts_compar)(a, b);
}

静态 FTSENT *
fts_sort(FTS *sp, FTSENT *head, size_t nitems)
{
	FTSENT **ap, *p;

	/*
	 * Construct an array of pointers to the structures and call qsort(3).
	 * Reassemble the array in the order returned by qsort.  If unable to
	 * sort for memory reasons, return the directory entries in their
	 * current order.  Allocate enough space for the current needs plus
	 * 40 so don't realloc one entry at a time.
	 */
	如果 (nitems > sp->fts_nitems) {
		sp->fts_nitems = nitems + 40;
		如果 ((sp->fts_array = reallocf(sp->fts_array,
		    sp->fts_nitems * 大小(FTSENT *))) == NULL) {
			sp->fts_nitems = 0;
			返回 (head);
		}
	}
	循环 (ap = sp->fts_array, p = head; p; p = p->fts_link)
		*ap++ = p;
	qsort(sp->fts_array, nitems, 大小(FTSENT *), fts_compar);
	循环 (head = *(ap = sp->fts_array); --nitems; ++ap)
		ap[0]->fts_link = ap[1];
	ap[0]->fts_link = NULL;
	返回 (head);
}

静态 FTSENT *
fts_alloc(FTS *sp, 常量 字符 *name, size_t namelen)
{
	FTSENT *p;
	size_t len;

	结构体 ftsent_withstat {
		FTSENT	ent;
		结构体	stat statbuf;
	};

	/*
	 * The file name is a variable length array and no stat structure is
	 * necessary if the user has set the nostat bit.  Allocate the FTSENT
	 * structure, the file name and the stat structure in one chunk, but
	 * be careful that the stat structure is reasonably aligned.
	 */
	如果 (ISSET(FTS_NOSTAT))
		len = 大小(FTSENT) + namelen + 1;
	否则
		len = 大小(结构体 ftsent_withstat) + namelen + 1;

	如果 ((p = malloc(len)) == NULL)
		返回 (NULL);

	如果 (ISSET(FTS_NOSTAT)) {
		p->fts_name = (字符 *)(p + 1);
		p->fts_statp = NULL;
	} 否则 {
		p->fts_name = (字符 *)((结构体 ftsent_withstat *)p + 1);
		p->fts_statp = &((结构体 ftsent_withstat *)p)->statbuf;
	}

	/* Copy the name and guarantee NUL termination. */
	memcpy(p->fts_name, name, namelen);
	p->fts_name[namelen] = '\0';
	p->fts_namelen = namelen;
	p->fts_path = sp->fts_path;
	p->fts_errno = 0;
	p->fts_flags = 0;
	p->fts_instr = FTS_NOINSTR;
	p->fts_number = 0;
	p->fts_pointer = NULL;
	p->fts_fts = sp;
	返回 (p);
}

静态 空
fts_lfree(FTSENT *head)
{
	FTSENT *p;

	/* Free a linked list of structures. */
	当 ((p = head)) {
		head = head->fts_link;
		free(p);
	}
}

/*
 * Allow essentially unlimited paths; find, rm, ls should all work on any tree.
 * Most systems will allow creation of paths much longer than MAXPATHLEN, even
 * though the kernel won't resolve them.  Add the size (not just what's needed)
 * plus 256 bytes so don't realloc the path 2 bytes at a time.
 */
静态 整数
fts_palloc(FTS *sp, size_t more)
{

	sp->fts_pathlen += more + 256;
	sp->fts_path = reallocf(sp->fts_path, sp->fts_pathlen);
	返回 (sp->fts_path == NULL);
}

/*
 * When the path is realloc'd, have to fix all of the pointers in structures
 * already returned.
 */
静态 空
fts_padjust(FTS *sp, FTSENT *head)
{
	FTSENT *p;
	字符 *addr = sp->fts_path;

#define	ADJUST(p) do {							\
	if ((p)->fts_accpath != (p)->fts_name) {			\
		(p)->fts_accpath =					\
		    (char *)addr + ((p)->fts_accpath - (p)->fts_path);	\
	}								\
	(p)->fts_path = addr;						\
} while (0)
	/* Adjust the current set of children. */
	循环 (p = sp->fts_child; p; p = p->fts_link)
		ADJUST(p);

	/* Adjust the rest of the tree, including the current level. */
	循环 (p = head; p->fts_level >= FTS_ROOTLEVEL;) {
		ADJUST(p);
		p = p->fts_link ? p->fts_link : p->fts_parent;
	}
}

静态 size_t
fts_maxarglen(字符 * 常量 *argv)
{
	size_t len, max;

	循环 (max = 0; *argv; ++argv)
		如果 ((len = strlen(*argv)) > max)
			max = len;
	返回 (max + 1);
}

/*
 * Change to dir specified by fd or p->fts_accpath without getting
 * tricked by someone changing the world out from underneath us.
 * Assumes p->fts_dev and p->fts_ino are filled in.
 */
静态 整数
fts_safe_changedir(FTS *sp, FTSENT *p, 整数 fd, 常量 字符 *path)
{
	整数 ret, oerrno, newfd;
	结构体 stat sb;

	newfd = fd;
	如果 (ISSET(FTS_NOCHDIR))
		返回 (0);
	如果 (fd < 0 && (newfd = _open(path, O_RDONLY | O_DIRECTORY |
	    O_CLOEXEC, 0)) < 0)
		返回 (-1);
	如果 (_fstat(newfd, &sb)) {
		ret = -1;
		跳转 bail;
	}
	如果 (p->fts_dev != sb.st_dev || p->fts_ino != sb.st_ino) {
		errno = ENOENT;		/* disinformation */
		ret = -1;
		跳转 bail;
	}
	ret = fchdir(newfd);
bail:
	oerrno = errno;
	如果 (fd < 0)
		(空)_close(newfd);
	errno = oerrno;
	返回 (ret);
}

/*
 * Check if the filesystem for "ent" has UFS-style links.
 */
静态 整数
fts_ufslinks(FTS *sp, 常量 FTSENT *ent)
{
	结构体 _fts_private *priv;
#ifndef __日月__
	常量 字符 **cpp;
#endif

	priv = (结构体 _fts_private *)sp;
	/*
	 * If this node's device is different from the previous, grab
	 * the filesystem information, and decide on the reliability
	 * of the link information from this filesystem for stat(2)
	 * avoidance.
	 */
	如果 (priv->ftsp_dev != ent->fts_dev) {
		如果 (statfs(ent->fts_path, &priv->ftsp_statfs) != -1) {
			priv->ftsp_dev = ent->fts_dev;
#ifdef __日月__
			/* The link count is reliable in Cygwin's directory
			   stat structures, unless the link count is 1.
			   This indicates a filesystem on which Cygwin
			   refuses to count the directory links for speed. */
			priv->ftsp_linksreliable = (ent->fts_nlink == 1)
						   ? 0 : 1;
#else
			priv->ftsp_linksreliable = 0;
			循环 (cpp = ufslike_filesystems; *cpp; cpp++) {
				如果 (strcmp(priv->ftsp_statfs.f_fstypename,
				    *cpp) == 0) {
					priv->ftsp_linksreliable = 1;
					中断;
				}
			}
#endif
		} 否则 {
			priv->ftsp_linksreliable = 0;
		}
	}
	返回 (priv->ftsp_linksreliable);
}
