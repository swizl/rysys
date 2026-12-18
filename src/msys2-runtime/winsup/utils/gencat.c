/*	$NetBSD: gencat.c,v 1.37 2026/01/26 15:40:33 christos Exp $	*/

/*
 * Copyright (c) 1996 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by J.T. Conklin.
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
 * THIS SOFTWARE IS PROVIDED BY THE NETBSD FOUNDATION, INC. AND CONTRIBUTORS
 * ``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
 * TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE FOUNDATION OR CONTRIBUTORS 
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

#include <sys/cdefs.h>
#ifdef __日月_musl运行库__
/* newlib <stdlib.h> 声明的 BSD 扩展；musl 头没有，符号由 DLL 提供。 */
extern const char *getprogname (void);
#endif
#if defined(__RCSID) && !defined(lint)
__RCSID("$NetBSD: gencat.c,v 1.37 2026/01/26 15:40:33 christos Exp $");
#endif

/***********************************************************
Copyright 1990, by Alfalfa Software Incorporated, Cambridge, Massachusetts.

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

#if HAVE_NBTOOL_CONFIG_H
#include "nbtool_config.h"
#endif

#define _NLS_PRIVATE

#include <sys/types.h>
#include <sys/queue.h>

#include <netinet/in.h>	/* Needed by arpa/inet.h on NetBSD */
#include <arpa/inet.h>	/* Needed for htonl() on POSIX systems */

#include <ctype.h>
#include <err.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <nl_types.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifndef NL_SETMAX
#define NL_SETMAX 255
#endif
#ifndef NL_MSGMAX
#define NL_MSGMAX 2048
#endif

#ifndef __dead
#define __dead __attribute__((__noreturn__))
#endif

结构体 _msgT {
	长整型    msgId;
	字符   *str;
        LIST_ENTRY(_msgT) entries;
};

结构体 _setT {
	长整型    setId;
        LIST_HEAD(msghead, _msgT) msghead;
        LIST_ENTRY(_setT) entries;
};

静态 LIST_HEAD(sethead, _setT) sethead = LIST_HEAD_INITIALIZER(sethead);
静态 结构体 _setT *curSet;

静态 常量 字符 *curfile;
静态 字符 *curline = NULL;
静态 长整型 lineno = 0;

静态	字符   *跳过非空白字符(字符 *);
__dead 静态	空	报错(常量 字符 *);
静态	字符   *取一行(整数);
静态	字符   *取消息(整数, 字符 *, 字符);
静态	空	警告(常量 字符 *, 常量 字符 *);
静态	字符   *跳过空白字符(字符 *);
静态	字符   *复制字符串(常量 字符 *);
静态	空   *分配内存(size_t);
静态	空   *重分配内存(空 *, size_t);

静态 空	解析消息目录(整数 fd);
静态 空	读取消息目录(整数 fd);
静态 空	写入消息目录(整数 fd);
静态 空	删除消息(整数 msgId);
静态 空	添加消息(整数 msgId, 常量 字符 *msg);
静态 空	添加消息集(整数 setId);
静态 空	删除消息集(整数 setId);
__dead 静态 空	用法(空);

#define CORRUPT			"corrupt message catalog"
#define NOMEMORY		"out of memory"

静态 空
用法(空)
{
	fprintf(stderr, "usage: %s catfile [msgfile|- ...]\n", getprogname());
	exit(1);
}

整数
main(整数 argc, 字符 *argv[])
{
	整数     ofd, ifd;
	字符   *catfile = NULL;
	整数     c;
	整数	updatecat = 0;

	当 ((c = getopt(argc, argv, "")) != -1) {
		开关 (c) {
		情况 '?':
		默认:
			用法();
			/* NOTREACHED */
		}
	}
	argc -= optind;
	argv += optind;

	如果 (argc < 1) {
		用法();
		/* NOTREACHED */
	}
	catfile = *argv++;

	如果 ((catfile[0] == '-') && (catfile[1] == '\0')) {
		ofd = STDOUT_FILENO;
	} 否则 {
		ofd = open(catfile, O_WRONLY | O_CREAT | O_EXCL, 0666);
		如果 (ofd < 0) {
			如果 (errno == EEXIST) {
				如果 ((ofd = open(catfile, O_RDWR)) < 0) {
					err(1, "Unable to open %s", catfile);
					/* NOTREACHED */
				}
			} 否则 {
				err(1, "Unable to create new %s", catfile);
				/* NOTREACHED */
			}
			curfile = catfile;
			updatecat = 1;
			读取消息目录(ofd);
			如果 (lseek(ofd, (off_t)0, SEEK_SET) == (off_t)-1) {
				err(1, "Unable to seek on %s", catfile);
				/* NOTREACHED */
			}
		}
	}

	如果 (argc < 2 || (((*argv)[0] == '-') && ((*argv)[1] == '\0'))) {
		如果 (argc > 2)
			用法();
			/* NOTREACHED */
		解析消息目录(STDIN_FILENO);
	} 否则 {
		循环 (; *argv; argv++) {
			如果 ((ifd = open(*argv, O_RDONLY)) < 0)
				err(1, "Unable to read %s", *argv);
			curfile = *argv;
			lineno = 0;
			解析消息目录(ifd);
			close(ifd);
		}
	}

	如果 (updatecat) {
		如果 (ftruncate(ofd, 0) != 0) {
			err(1, "Unable to truncate %s", catfile);
			/* NOTREACHED */
		}
	}

	写入消息目录(ofd);
	exit(0);
}

静态 空
警告(常量 字符 *cptr, 常量 字符 *msg)
{
	如果 (lineno) {
		fprintf(stderr, "%s: %s on line %ld, %s\n",
			getprogname(), msg, lineno, curfile);
		fprintf(stderr, "%s\n", curline);
		如果 (cptr) {
			字符   *tptr;
			循环 (tptr = curline; tptr < cptr; ++tptr)
				putc(' ', stderr);
			fprintf(stderr, "^\n");
		}
	} 否则 {
		fprintf(stderr, "%s: %s, %s\n", getprogname(), msg, curfile);
	}
}

静态 空
报错(常量 字符 *msg)
{
	警告(NULL, msg);
	exit(1);
}

静态 空 *
分配内存(size_t len)
{
	空   *p;

	如果 ((p = malloc(len)) == NULL)
		errx(1, NOMEMORY);
	返回 (p);
}

静态 空 *
重分配内存(空 *ptr, size_t size)
{
	如果 ((ptr = realloc(ptr, size)) == NULL)
		errx(1, NOMEMORY);
	返回 (ptr);
}

静态 字符 *
复制字符串(常量 字符 *str)
{
	字符 *nstr;

	如果 ((nstr = strdup(str)) == NULL)
		errx(1, NOMEMORY);
	返回 (nstr);
}

静态 字符 *
取一行(整数 fd)
{
	静态 长整型 curlen = BUFSIZ;
	静态 字符 buf[BUFSIZ], *bptr = buf, *bend = buf;
	字符   *cptr, *cend;
	长整型    buflen;

	如果 (!curline) {
		curline = 分配内存(curlen);
	}
	++lineno;

	cptr = curline;
	cend = curline + curlen;
	循环 (;;) {
		循环 (; bptr < bend && cptr < cend; ++cptr, ++bptr) {
			如果 (*bptr == '\n') {
				*cptr = '\0';
				++bptr;
				返回 (curline);
			} 否则
				*cptr = *bptr;
		}
		如果 (cptr == cend) {
			cptr = curline = 重分配内存(curline, curlen *= 2);
			cend = curline + curlen;
		}
		如果 (bptr == bend) {
			buflen = read(fd, buf, BUFSIZ);
			如果 (buflen <= 0) {
				如果 (cptr > curline) {
					*cptr = '\0';
					返回 (curline);
				}
				返回 (NULL);
			}
			bend = buf + buflen;
			bptr = buf;
		}
	}
}

静态 字符 *
跳过空白字符(字符 *cptr)
{
	如果 (!*cptr || !isspace((无符号 字符) *cptr)) {
		警告(cptr, "expected a space");
		返回 (cptr);
	}
	当 (*cptr && isspace((无符号 字符) *cptr))
		++cptr;
	返回 (cptr);
}

静态 字符 *
跳过非空白字符(字符 *cptr)
{
	如果 (!*cptr || isspace((无符号 字符) *cptr)) {
		警告(cptr, "wasn't expecting a space");
		返回 (cptr);
	}
	当 (*cptr && !isspace((无符号 字符) *cptr))
		++cptr;
	返回 (cptr);
}

静态 字符 *
取消息(整数 fd, 字符 *cptr, 字符 quote)
{
	静态 字符 *msg = NULL;
	静态 size_t msglen = 0;
	size_t  clen, i;
	整数     in_quote = 0;
	字符   *tptr;

	如果 (quote && *cptr == quote) {
		++cptr;
		in_quote = 1;
	} 

	clen = strlen(cptr) + 1;
	如果 (clen > msglen) {
		如果 (msglen)
			msg = 重分配内存(msg, clen);
		否则
			msg = 分配内存(clen);
		msglen = clen;
	}
	tptr = msg;

	当 (*cptr) {
		如果 (quote && *cptr == quote) {
			字符   *tmp;
			tmp = cptr + 1;
			如果 (!in_quote) {
				/* XXX hard error? */
				警告(cptr, "unexpected quote character, ignoring");
				*tptr++ = *cptr++;
			} 否则 {
				cptr++;
				/* don't use wskip() */
				当 (*cptr && isspace((无符号 字符) *cptr))
#ifndef _BACKWARDS_COMPAT
					cptr++;
#else
					*tptr++ = *cptr++;
#endif
				/* XXX hard error? */
				如果 (*cptr)
					警告(tmp, "unexpected extra characters, ignoring");
				in_quote = 0;
#ifndef _BACKWARDS_COMPAT
				中断;
#endif
			}
		} 否则 {
			如果 (*cptr == '\\') {
				++cptr;
				开关 (*cptr) {
				情况 '\0':
					cptr = 取一行(fd);
					如果 (!cptr)
						报错("premature end of file");
					msglen += strlen(cptr);
					i = tptr - msg;
					msg = 重分配内存(msg, msglen);
					tptr = msg + i;
					中断;
				情况 'n':
					*tptr++ = '\n';
					++cptr;
					中断;
				情况 't':
					*tptr++ = '\t';
					++cptr;
					中断;
				情况 'v':
					*tptr++ = '\v';
					++cptr;
					中断;
				情况 'b':
					*tptr++ = '\b';
					++cptr;
					中断;
				情况 'r':
					*tptr++ = '\r';
					++cptr;
					中断;
				情况 'f':
					*tptr++ = '\f';
					++cptr;
					中断;
				情况 '\\':
					*tptr++ = '\\';
					++cptr;
					中断;
				默认:
					如果 (quote && *cptr == quote) {
						*tptr++ = *cptr++;
					} 否则 如果 (isdigit((无符号 字符) *cptr)) {
						*tptr = 0;
						循环 (i = 0; i < 3; ++i) {
							如果 (!isdigit((无符号 字符) *cptr))
								中断;
							如果 (*cptr > '7')
								警告(cptr, "octal number greater than 7?!");
							*tptr *= 8;
							*tptr += (*cptr - '0');
							++cptr;
						}
						++tptr;
					} 否则 {
						警告(cptr, "unrecognized escape sequence");
					}
					中断;
				}
			} 否则 {
				*tptr++ = *cptr++;
			}
		}
	}

	如果 (in_quote)
		警告(cptr, "unterminated quoted message, ignoring");

	*tptr = '\0';
	返回 (msg);
}

静态 空
解析消息目录(整数 fd)
{
	字符   *cptr, *str;
	整数	msgid = 0;
	整数     setid = 0;
	字符    quote = 0;

	当 ((cptr = 取一行(fd))) {
		如果 (*cptr == '$') {
			++cptr;
			如果 (strncmp(cptr, "set", 3) == 0) {
				cptr += 3;
				cptr = 跳过空白字符(cptr);
				setid = atoi(cptr);
				添加消息集(setid);
				msgid = 0;
			} 否则 如果 (strncmp(cptr, "delset", 6) == 0) {
				cptr += 6;
				cptr = 跳过空白字符(cptr);
				setid = atoi(cptr);
				删除消息集(setid);
			} 否则 如果 (strncmp(cptr, "quote", 5) == 0) {
				cptr += 5;
				如果 (!*cptr)
					quote = 0;
				否则 {
					cptr = 跳过空白字符(cptr);
					如果 (!*cptr)
						quote = 0;
					否则
						quote = *cptr;
				}
			} 否则 如果 (isspace((无符号 字符) *cptr)) {
				;
			} 否则 {
				如果 (*cptr) {
					cptr = 跳过空白字符(cptr);
					如果 (*cptr)
						警告(cptr, "unrecognized line");
				}
			}
		} 否则 {
			/*
			 * First check for (and eat) empty lines....
			 */
			如果 (!*cptr)
				继续;
			/*
			 * We have a digit? Start of a message. Else,
			 * syntax error.
			 */
			如果 (isdigit((无符号 字符) *cptr)) {
				msgid = atoi(cptr);
				cptr = 跳过非空白字符(cptr);
				如果 (*cptr) {
					cptr = 跳过空白字符(cptr);
					如果 (!*cptr) {
						添加消息(msgid, "");
						继续;
					}
				}
			} 否则 {
				警告(cptr, "neither blank line nor start of a message id");
				继续;
			}
			/*
			 * If no set directive specified, all messages
			 * shall be in default message set NL_SETD.
			 */
			如果 (setid == 0) {
				setid = NL_SETD;
				添加消息集(setid);
			}
			/*
			 * If we have a message ID, but no message,
			 * then this means "delete this message id
			 * from the catalog".
			 */
			如果 (!*cptr) {
				删除消息(msgid);
			} 否则 {
				str = 取消息(fd, cptr, quote);
				添加消息(msgid, str);
			}
		}
	}
}

静态 空
读取消息目录(整数 fd)
{
	空   *msgcat;		/* message catalog data */
	结构体 _nls_cat_hdr cat_hdr;
	结构体 _nls_set_hdr *set_hdr;
	结构体 _nls_msg_hdr *msg_hdr;
	字符   *strings;
	ssize_t	n;
	整数	m, s;
	整数	msgno, setno;

	n = read(fd, &cat_hdr, 大小(cat_hdr));
	如果 (n < (ssize_t)大小(cat_hdr)) {
		如果 (n == 0)
			返回;		/* empty file */
		否则 如果 (n == -1)
			err(1, "header read");
		否则
			errx(1, CORRUPT);
	}
	如果 (ntohl((uint32_t)cat_hdr.__magic) != _NLS_MAGIC)
		errx(1, "%s: bad magic number (%#x)", CORRUPT, cat_hdr.__magic);

	cat_hdr.__mem = ntohl(cat_hdr.__mem);

	cat_hdr.__nsets = ntohl(cat_hdr.__nsets);
	cat_hdr.__msg_hdr_offset = ntohl(cat_hdr.__msg_hdr_offset);
	cat_hdr.__msg_txt_offset = ntohl(cat_hdr.__msg_txt_offset);
	如果 ((cat_hdr.__mem < 0) ||
	    (cat_hdr.__msg_hdr_offset < 0) ||
	    (cat_hdr.__msg_txt_offset < 0) ||
	    (cat_hdr.__mem < (int32_t)(cat_hdr.__nsets * 大小(结构体 _nls_set_hdr))) ||
	    (cat_hdr.__mem < cat_hdr.__msg_hdr_offset) ||
	    (cat_hdr.__mem < cat_hdr.__msg_txt_offset))
		errx(1, "%s: catalog header", CORRUPT);

	msgcat = 分配内存(cat_hdr.__mem);

	n = read(fd, msgcat, cat_hdr.__mem);
	如果 (n < cat_hdr.__mem) {
		如果 (n == -1)
			err(1, "data read");
		否则
			errx(1, CORRUPT);
	}

	set_hdr = (结构体 _nls_set_hdr *)msgcat;
	msg_hdr = (结构体 _nls_msg_hdr *)((字符 *)msgcat +
	    cat_hdr.__msg_hdr_offset);
	strings = (字符 *)msgcat + cat_hdr.__msg_txt_offset;

	setno = 0;
	循环 (s = 0; s < cat_hdr.__nsets; s++, set_hdr++) {
		set_hdr->__setno = ntohl(set_hdr->__setno);
		如果 (set_hdr->__setno < setno)
			errx(1, "%s: bad set number (%d)",
		       	     CORRUPT, set_hdr->__setno);
		setno = set_hdr->__setno;

		添加消息集(setno);

		set_hdr->__nmsgs = ntohl(set_hdr->__nmsgs);
		set_hdr->__index = ntohl(set_hdr->__index);
		如果 (set_hdr->__nmsgs < 0 || set_hdr->__index < 0)
			errx(1, "%s: set header", CORRUPT);

		/* Get the data */
		msgno = 0;
		循环 (m = 0; m < set_hdr->__nmsgs; m++, msg_hdr++) {
			msg_hdr->__msgno = ntohl(msg_hdr->__msgno);
			msg_hdr->__offset = ntohl(msg_hdr->__offset);
			如果 (msg_hdr->__msgno < msgno)
				errx(1, "%s: bad message number (%d)",
				     CORRUPT, msg_hdr->__msgno);
		        如果 ((msg_hdr->__offset < 0) ||
			    ((strings + msg_hdr->__offset) >
			     ((字符 *)msgcat + cat_hdr.__mem)))
				errx(1, "%s: message header", CORRUPT);

			msgno = msg_hdr->__msgno;
			添加消息(msgno, strings + msg_hdr->__offset);
		}
	}
	free(msgcat);
}

/*
 * Write message catalog.
 *
 * The message catalog is first converted from its internal to its
 * external representation in a chunk of memory allocated for this
 * purpose.  Then the completed catalog is written.  This approach
 * avoids additional housekeeping variables and/or a lot of seeks
 * that would otherwise be required.
 */
静态 空
写入消息目录(整数 fd)
{
	整数     nsets;		/* number of sets */
	整数     nmsgs;		/* number of msgs */
	整数     string_size;	/* total size of string pool */
	整数     msgcat_size;	/* total size of message catalog */
	空   *msgcat;		/* message catalog data */
	结构体 _nls_cat_hdr *cat_hdr;
	结构体 _nls_set_hdr *set_hdr;
	结构体 _nls_msg_hdr *msg_hdr;
	字符   *strings;
	结构体 _setT *set;
	结构体 _msgT *msg;
	整数     msg_index;
	整数     msg_offset;

	/* determine number of sets, number of messages, and size of the
	 * string pool */
	nsets = 0;
	nmsgs = 0;
	string_size = 0;

	LIST_FOREACH(set, &sethead, entries) {
		nsets++;

		LIST_FOREACH(msg, &set->msghead, entries) {
			nmsgs++;
			string_size += strlen(msg->str) + 1;
		}
	}

#ifdef DEBUG
	printf("number of sets: %d\n", nsets);
	printf("number of msgs: %d\n", nmsgs);
	printf("string pool size: %d\n", string_size);
#endif

	/* determine size and then allocate buffer for constructing external
	 * message catalog representation */
	msgcat_size = 大小(结构体 _nls_cat_hdr)
	    + (nsets * 大小(结构体 _nls_set_hdr))
	    + (nmsgs * 大小(结构体 _nls_msg_hdr))
	    + string_size;

	msgcat = 分配内存(msgcat_size);
	memset(msgcat, '\0', msgcat_size);

	/* fill in msg catalog header */
	cat_hdr = (结构体 _nls_cat_hdr *) msgcat;
	cat_hdr->__magic = htonl(_NLS_MAGIC);
	cat_hdr->__nsets = htonl(nsets);
	cat_hdr->__mem = htonl(msgcat_size - 大小(结构体 _nls_cat_hdr));
	cat_hdr->__msg_hdr_offset =
	    htonl(nsets * 大小(结构体 _nls_set_hdr));
	cat_hdr->__msg_txt_offset =
	    htonl(nsets * 大小(结构体 _nls_set_hdr) +
	    nmsgs * 大小(结构体 _nls_msg_hdr));

	/* compute offsets for set & msg header tables and string pool */
	set_hdr = (结构体 _nls_set_hdr *) ((字符 *) msgcat +
	    大小(结构体 _nls_cat_hdr));
	msg_hdr = (结构体 _nls_msg_hdr *) ((字符 *) msgcat +
	    大小(结构体 _nls_cat_hdr) +
	    nsets * 大小(结构体 _nls_set_hdr));
	strings = (字符 *) msgcat +
	    大小(结构体 _nls_cat_hdr) +
	    nsets * 大小(结构体 _nls_set_hdr) +
	    nmsgs * 大小(结构体 _nls_msg_hdr);

	msg_index = 0;
	msg_offset = 0;
	LIST_FOREACH(set, &sethead, entries) {

		nmsgs = 0;
		LIST_FOREACH(msg, &set->msghead, entries) {
			int32_t     msg_len = strlen(msg->str) + 1;

			msg_hdr->__msgno = htonl(msg->msgId);
			msg_hdr->__msglen = htonl(msg_len);
			msg_hdr->__offset = htonl(msg_offset);

			memcpy(strings, msg->str, msg_len);
			strings += msg_len;
			msg_offset += msg_len;

			nmsgs++;
			msg_hdr++;
		}

		set_hdr->__setno = htonl(set->setId);
		set_hdr->__nmsgs = htonl(nmsgs);
		set_hdr->__index = htonl(msg_index);
		msg_index += nmsgs;
		set_hdr++;
	}

	/* write out catalog.  XXX: should this be done in small chunks? */
	write(fd, msgcat, msgcat_size);
}

静态 空
添加消息集(整数 setId)
{
	结构体 _setT *p, *q;

	如果 (setId <= 0) {
		报错("setId's must be greater than zero");
		/* NOTREACHED */
	}
	如果 (setId > NL_SETMAX) {
		报错("setId exceeds limit");
		/* NOTREACHED */
	}

	p = LIST_FIRST(&sethead);
	q = NULL;
	循环 (; p != NULL && p->setId < setId; q = p, p = LIST_NEXT(p, entries))
		继续;

	如果 (p && p->setId == setId) {
		;
	} 否则 {
		p = 分配内存(大小(结构体 _setT));
		memset(p, '\0', 大小(结构体 _setT));
		LIST_INIT(&p->msghead);

		p->setId = setId;

		如果 (q == NULL) {
			LIST_INSERT_HEAD(&sethead, p, entries);
		} 否则 {
			LIST_INSERT_AFTER(q, p, entries);
		}
	}

	curSet = p;
}

静态 空
添加消息(整数 msgId, 常量 字符 *str)
{
	结构体 _msgT *p, *q;

	如果 (!curSet)
		报错("can't specify a message when no set exists");

	如果 (msgId <= 0) {
		报错("msgId's must be greater than zero");
		/* NOTREACHED */
	}
	如果 (msgId > NL_MSGMAX) {
		报错("msgID exceeds limit");
		/* NOTREACHED */
	}

	p = LIST_FIRST(&curSet->msghead);
	q = NULL;
	循环 (; p != NULL && p->msgId < msgId; q = p, p = LIST_NEXT(p, entries))
		继续;

	如果 (p && p->msgId == msgId) {
		free(p->str);
	} 否则 {
		p = 分配内存(大小(结构体 _msgT));
		memset(p, '\0', 大小(结构体 _msgT));

		如果 (q == NULL) {
			LIST_INSERT_HEAD(&curSet->msghead, p, entries);
		} 否则 {
			LIST_INSERT_AFTER(q, p, entries);
		}
	}

	p->msgId = msgId;
	p->str = 复制字符串(str);
}

静态 空
删除消息集(整数 setId)
{
	结构体 _setT *set;
	结构体 _msgT *msg;

	如果 (setId <= 0) {
		报错("setId's must be greater than zero");
		/* NOTREACHED */
	}
	如果 (setId > NL_SETMAX) {
		报错("setId exceeds limit");
		/* NOTREACHED */
	}

	set = LIST_FIRST(&sethead);
	循环 (; set != NULL && set->setId < setId; set = LIST_NEXT(set, entries))
		继续;

	如果 (set && set->setId == setId) {
		LIST_REMOVE(set, entries);
		当 ((msg = LIST_FIRST(&set->msghead)) != NULL) {
			LIST_REMOVE(msg, entries);
			free(msg->str);
			free(msg);
		}
		free(set);
		返回;
	}
	警告(NULL, "specified set doesn't exist");
}

静态 空
删除消息(整数 msgId)
{
	结构体 _msgT *msg;

	如果 (!curSet)
		报错("you can't delete a message before defining the set");

	msg = LIST_FIRST(&curSet->msghead);
	循环 (; msg != NULL && msg->msgId < msgId; msg = LIST_NEXT(msg, entries))
		继续;

	如果 (msg && msg->msgId == msgId) {
		LIST_REMOVE(msg, entries);
		free(msg->str);
		free(msg);
		返回;
	}
	警告(NULL, "specified msg doesn't exist");
}
