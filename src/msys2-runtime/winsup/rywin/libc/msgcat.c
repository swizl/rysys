/***********************************************************
Copyright 1990, by Alfalfa Software Incorporated, Cambridge, Massachusetts.
Copyright 2010, Gabor Kovesdan <gabor@FreeBSD.org>

                        All Rights Reserved

Permission to use, copy, modify, and distribute this software and its
documentation for any purpose and without fee is hereby granted,
provided that the above copyright notice appear in all copies and that
both that copyright notice and this permission notice appear in
supporting documentation, and that Alfalfa's name not be used in
advertising or publicity pertaining to distribution of the software
without specific, written prior permission.

ALPHALPHA DISCLAIMS ALL WARRANTIES WITH REGARD TO THIS SOFTWARE, INCLUDING
ALL IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS, IN NO EVENT SHALL
ALPHALPHA BE LIABLE FOR ANY SPECIAL, INDIRECT OR CONSEQUENTIAL DAMAGES OR
ANY DAMAGES WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS,
WHETHER IN AN ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION,
ARISING OUT OF OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS
SOFTWARE.

If you make any modifications, bugfixes or other changes to this software
we'd appreciate it if you could send a copy to us so we can keep things
up-to-date.  Many thanks.
				Kee Hinckley
				Alfalfa Software, Inc.
				267 Allston St., #3
				Cambridge, MA 02139  USA
				nazgul@alfalfa.com

******************************************************************/

#include <sys/cdefs.h>
__FBSDID("$FreeBSD$");

#define _NLS_PRIVATE

#ifndef __日月__
#include "namespace.h"
#endif
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/mman.h>
#include <sys/queue.h>

#include <arpa/inet.h>		/* for ntohl() */

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <nl_types.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#ifndef __日月__
#include "un-namespace.h"

#include "../locale/xlocale_private.h"

#define _DEFAULT_NLS_PATH "/usr/share/nls/%L/%N.cat:/usr/share/nls/%N/%L:/usr/local/share/nls/%L/%N.cat:/usr/local/share/nls/%N/%L"

#define RLOCK(fail)	{ int ret;						\
			  if (__isthreaded &&					\
			      ((ret = _pthread_rwlock_rdlock(&rwlock)) != 0)) {	\
				  errno = ret;					\
				  return (fail);				\
			  }}
#define WLOCK(fail)	{ int ret;						\
			  if (__isthreaded &&					\
			      ((ret = _pthread_rwlock_wrlock(&rwlock)) != 0)) {	\
				  errno = ret;					\
				  return (fail);				\
			  }}
#define UNLOCK		{ if (__isthreaded)					\
			      _pthread_rwlock_unlock(&rwlock); }

静态 pthread_rwlock_t		 rwlock = PTHREAD_RWLOCK_INITIALIZER;
#else

#include "../locale/setlocale.h"
#include "winsup.h"
#define SIZE_T_MAX __SIZE_MAX__
#define _close close
#define _open open
#define _fstat fstat
#define RLOCK(a)
#define WLOCK(a)
#define UNLOCK

#define _DEFAULT_NLS_PATH "/usr/share/locale/%L/%N.cat:/usr/share/locale/%L/LC_MESSAGES/%N.cat:/usr/share/locale/%L/%N:/usr/share/locale/%L/LC_MESSAGES/%N:/usr/share/locale/%l/%N.cat:/usr/share/locale/%l/LC_MESSAGES/%N.cat:/usr/share/locale/%l/%N:/usr/share/locale/%l/LC_MESSAGES/%N"

#endif

#define	NLERR		((nl_catd) -1)
#define NLRETERR(errc)  { errno = errc; return (NLERR); }
#define SAVEFAIL(n, l, e)	{ WLOCK(NLERR);					\
				  np = malloc(sizeof(struct catentry));		\
				  if (np != NULL) {				\
					np->name = strdup(n);			\
					np->path = NULL;			\
					np->catd = NLERR;			\
					np->refcount = 0;			\
					np->lang = (l == NULL) ? NULL :		\
					    strdup(l);				\
					np->caterrno = e;			\
					SLIST_INSERT_HEAD(&cache, np, list);	\
				  }						\
				  UNLOCK;					\
				  errno = e;					\
				}

静态 nl_catd load_msgcat(常量 字符 *, 常量 字符 *, 常量 字符 *);

结构体 catentry {
	SLIST_ENTRY(catentry)	 list;
	字符			*name;
	字符			*path;
	整数			 caterrno;
	nl_catd			 catd;
	字符			*lang;
	整数			 refcount;
};

静态 SLIST_HEAD(listhead, catentry) cache =
    SLIST_HEAD_INITIALIZER(cache);

nl_catd
catopen(常量 字符 *name, 整数 type)
{
	结构体 stat sbuf;
	结构体 catentry *np;
	字符 *base, *cptr, *cptr1, *nlspath, *pathP, *pcode;
	字符 *plang, *pter;
	整数 saverr, spcleft;
	常量 字符 *lang, *tmpptr;
	字符 path[PATH_MAX];

	/* sanity checking */
	如果 (name == NULL || *name == '\0')
		NLRETERR(EINVAL);

	如果 (strchr(name, '/') != NULL)
		/* have a pathname */
		lang = NULL;
	否则 {
		如果 (type == NL_CAT_LOCALE)
#ifdef __日月__
			lang = __get_current_locale()->categories[LC_MESSAGES];
#else
			lang = querylocale(LC_MESSAGES_MASK, __get_locale());
#endif
		否则
			lang = getenv("LANG");

		如果 (lang == NULL || *lang == '\0' || strlen(lang) > ENCODING_LEN ||
		    (lang[0] == '.' &&
		    (lang[1] == '\0' || (lang[1] == '.' && lang[2] == '\0'))) ||
		    strchr(lang, '/') != NULL)
			lang = "C";
	}

	/* Try to get it from the cache first */
	RLOCK(NLERR);
	SLIST_FOREACH(np, &cache, list) {
		如果 ((strcmp(np->name, name) == 0) &&
		    ((lang != NULL && np->lang != NULL &&
		    strcmp(np->lang, lang) == 0) || (np->lang == lang))) {
			如果 (np->caterrno != 0) {
				/* Found cached failing entry */
				UNLOCK;
				NLRETERR(np->caterrno);
			} 否则 {
				/* Found cached successful entry */
				np->refcount++;
				UNLOCK;
				返回 (np->catd);
			}
		}
	}
	UNLOCK;

	/* is it absolute path ? if yes, load immediately */
	如果 (strchr(name, '/') != NULL)
		返回 (load_msgcat(name, name, lang));

	/* sanity checking */
	如果 ((plang = cptr1 = strdup(lang)) == NULL)
		返回 (NLERR);
	如果 ((cptr = strchr(cptr1, '@')) != NULL)
		*cptr = '\0';
	pter = pcode = (字符 *)"";
	如果 ((cptr = strchr(cptr1, '_')) != NULL) {
		*cptr++ = '\0';
		pter = cptr1 = cptr;
	}
	如果 ((cptr = strchr(cptr1, '.')) != NULL) {
		*cptr++ = '\0';
		pcode = cptr;
	}

	如果 ((nlspath = getenv("NLSPATH")) == NULL || issetugid())
		nlspath = (字符 *)_DEFAULT_NLS_PATH;

	如果 ((base = cptr = strdup(nlspath)) == NULL) {
		saverr = errno;
		free(plang);
		errno = saverr;
		返回 (NLERR);
	}

	当 ((nlspath = strsep(&cptr, ":")) != NULL) {
		pathP = path;
		如果 (*nlspath) {
			循环 (; *nlspath; ++nlspath) {
				如果 (*nlspath == '%') {
					开关 (*(nlspath + 1)) {
					情况 'l':
						tmpptr = plang;
						中断;
					情况 't':
						tmpptr = pter;
						中断;
					情况 'c':
						tmpptr = pcode;
						中断;
					情况 'L':
						tmpptr = lang;
						中断;
					情况 'N':
						tmpptr = (字符 *)name;
						中断;
					情况 '%':
						++nlspath;
						fallthrough;
					默认:
						如果 (pathP - path >=
						    大小(path) - 1)
							跳转 too_long;
						*(pathP++) = *nlspath;
						继续;
					}
					++nlspath;
			put_tmpptr:
					spcleft = 大小(path) -
						  (pathP - path) - 1;
					如果 (strlcpy(pathP, tmpptr, spcleft) >=
					    spcleft) {
			too_long:
						free(plang);
						free(base);
						SAVEFAIL(name, lang, ENAMETOOLONG);
						NLRETERR(ENAMETOOLONG);
					}
					pathP += strlen(tmpptr);
				} 否则 {
					如果 (pathP - path >= 大小(path) - 1)
						跳转 too_long;
					*(pathP++) = *nlspath;
				}
			}
			*pathP = '\0';
			如果 (stat(path, &sbuf) == 0) {
				free(plang);
				free(base);
				返回 (load_msgcat(path, name, lang));
			}
		} 否则 {
			tmpptr = (字符 *)name;
			--nlspath;
			跳转 put_tmpptr;
		}
	}
	free(plang);
	free(base);
	SAVEFAIL(name, lang, ENOENT);
	NLRETERR(ENOENT);
}

字符 *
catgets(nl_catd catd, 整数 set_id, 整数 msg_id, 常量 字符 *s)
{
	结构体 _nls_cat_hdr *cat_hdr;
	结构体 _nls_msg_hdr *msg_hdr;
	结构体 _nls_set_hdr *set_hdr;
	整数 i, l, r, u;

	如果 (catd == NULL || catd == NLERR) {
		errno = EBADF;
		/* LINTED interface problem */
		返回 ((字符 *)s);
	}

	cat_hdr = (结构体 _nls_cat_hdr *)catd->__data;
	set_hdr = (结构体 _nls_set_hdr *)(空 *)((字符 *)catd->__data +
	    大小(结构体 _nls_cat_hdr));

	/* binary search, see knuth algorithm b */
	l = 0;
	u = ntohl((u_int32_t)cat_hdr->__nsets) - 1;
	当 (l <= u) {
		i = (l + u) / 2;
		r = set_id - ntohl((u_int32_t)set_hdr[i].__setno);

		如果 (r == 0) {
			msg_hdr = (结构体 _nls_msg_hdr *)
			    (空 *)((字符 *)catd->__data +
			    大小(结构体 _nls_cat_hdr) +
			    ntohl((u_int32_t)cat_hdr->__msg_hdr_offset));

			l = ntohl((u_int32_t)set_hdr[i].__index);
			u = l + ntohl((u_int32_t)set_hdr[i].__nmsgs) - 1;
			当 (l <= u) {
				i = (l + u) / 2;
				r = msg_id -
				    ntohl((u_int32_t)msg_hdr[i].__msgno);
				如果 (r == 0) {
					返回 ((字符 *) catd->__data +
					    大小(结构体 _nls_cat_hdr) +
					    ntohl((u_int32_t)
					    cat_hdr->__msg_txt_offset) +
					    ntohl((u_int32_t)
					    msg_hdr[i].__offset));
				} 否则 如果 (r < 0) {
					u = i - 1;
				} 否则 {
					l = i + 1;
				}
			}

			/* not found */
			跳转 notfound;

		} 否则 如果 (r < 0) {
			u = i - 1;
		} 否则 {
			l = i + 1;
		}
	}

notfound:
	/* not found */
	errno = ENOMSG;
	/* LINTED interface problem */
	返回 ((字符 *)s);
}

静态 空
catfree(结构体 catentry *np)
{

	如果 (np->catd != NULL && np->catd != NLERR) {
		munmap(np->catd->__data, (size_t)np->catd->__size);
		free(np->catd);
	}
	SLIST_REMOVE(&cache, np, catentry, list);
	free(np->name);
	free(np->path);
	free(np->lang);
	free(np);
}

整数
catclose(nl_catd catd)
{
	结构体 catentry *np;

	/* sanity checking */
	如果 (catd == NULL || catd == NLERR) {
		errno = EBADF;
		返回 (-1);
	}

	/* Remove from cache if not referenced any more */
	WLOCK(-1);
	SLIST_FOREACH(np, &cache, list) {
		如果 (catd == np->catd) {
			np->refcount--;
			如果 (np->refcount == 0)
				catfree(np);
			中断;
		}
	}
	UNLOCK;
	返回 (0);
}

/*
 * Internal support functions
 */

静态 nl_catd
load_msgcat(常量 字符 *path, 常量 字符 *name, 常量 字符 *lang)
{
	结构体 stat st;
	nl_catd	catd;
	结构体 catentry *np;
	空 *data;
	整数 fd;

	/* path/name will never be NULL here */

	/*
	 * One more try in cache; if it was not found by name,
	 * it might still be found by absolute path.
	 */
	RLOCK(NLERR);
	SLIST_FOREACH(np, &cache, list) {
		如果 ((np->path != NULL) && (strcmp(np->path, path) == 0)) {
			np->refcount++;
			UNLOCK;
			返回 (np->catd);
		}
	}
	UNLOCK;

	如果 ((fd = _open(path, O_RDONLY | O_CLOEXEC)) == -1) {
		SAVEFAIL(name, lang, errno);
		NLRETERR(errno);
	}

	如果 (_fstat(fd, &st) != 0) {
		_close(fd);
		SAVEFAIL(name, lang, EFTYPE);
		NLRETERR(EFTYPE);
	}

	/*
	 * If the file size cannot be held in size_t we cannot mmap()
	 * it to the memory.  Probably, this will not be a problem given
	 * that catalog files are usually small.
	 */
	如果 (st.st_size > SIZE_T_MAX) {
		_close(fd);
		SAVEFAIL(name, lang, EFBIG);
		NLRETERR(EFBIG);
	}

	如果 ((data = mmap(0, (size_t)st.st_size, PROT_READ,
	    MAP_FILE|MAP_SHARED, fd, (off_t)0)) == MAP_FAILED) {
		整数 saved_errno = errno;
		_close(fd);
		SAVEFAIL(name, lang, saved_errno);
		NLRETERR(saved_errno);
	}
	_close(fd);

	如果 (ntohl((u_int32_t)((结构体 _nls_cat_hdr *)data)->__magic) !=
	    _NLS_MAGIC) {
		munmap(data, (size_t)st.st_size);
		SAVEFAIL(name, lang, EFTYPE);
		NLRETERR(EFTYPE);
	}

	如果 ((catd = malloc(大小 (*catd))) == NULL) {
		munmap(data, (size_t)st.st_size);
		SAVEFAIL(name, lang, ENOMEM);
		NLRETERR(ENOMEM);
	}

	catd->__data = data;
	catd->__size = (整数)st.st_size;

	/* Caching opened catalog */
	WLOCK(NLERR);
	如果 ((np = malloc(大小(结构体 catentry))) != NULL) {
		np->name = strdup(name);
		np->path = strdup(path);
		np->catd = catd;
		np->lang = (lang == NULL) ? NULL : strdup(lang);
		np->refcount = 1;
		np->caterrno = 0;
		SLIST_INSERT_HEAD(&cache, np, list);
	}
	UNLOCK;
	返回 (catd);
}
