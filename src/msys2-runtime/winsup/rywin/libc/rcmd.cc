/*
 * Copyright (c) 1983, 1993, 1994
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
 */

#if defined(LIBC_SCCS) && !defined(lint)
静态 字符 sccsid[] = "@(#)rcmd.c	8.3 (Berkeley) 3/26/94";
#endif /* LIBC_SCCS and not lint */
#include <sys/cdefs.h>
#ifndef __日月__
__FBSDID("$FreeBSD$");
#else
#define  __INSIDE_CYGWIN_NET__
#include "winsup.h"
#undef  __INSIDE_CYGWIN_NET__
#endif

#ifndef __日月__
#include "namespace.h"
#endif
#include <sys/param.h>
#include <sys/socket.h>
#include <sys/stat.h>

#include <netinet/in.h>
#include <arpa/inet.h>

#include <signal.h>
#include <fcntl.h>
#include <netdb.h>
#include <stdlib.h>
#include <unistd.h>
#include <pwd.h>
#include <errno.h>
#include <stdio.h>
#include <ctype.h>
#include <string.h>
#ifndef __日月__
#include <rpc/rpc.h>
#endif
#ifdef YP
#include <rpcsvc/yp_prot.h>
#include <rpcsvc/ypclnt.h>
#endif
#ifndef __日月__
#include <arpa/nameser.h>
#include "un-namespace.h"
#endif

#ifndef __日月__
外部 整数 innetgr( 常量 字符 *, 常量 字符 *, 常量 字符 *, 常量 字符 * );

#define max(a, b)	((a > b) ? a : b)
#else
#include "wininet.h"
#include "rywin/in6.h"

#ifndef _PATH_HEQUIV
# define _PATH_HEQUIV "/etc/hosts.equiv"
#endif

#define innetgr(a,b,c,d)	(0)

外部 整数 rcmdsh(字符 **, 整数, 常量 字符 *, 常量 字符 *, 常量 字符 *,
		  常量 字符 *);

外部 "C" {
  整数 cygwin_accept (整数, 结构体 sockaddr *, socklen_t *);
  整数 cygwin_bindresvport_sa (整数, 结构体 sockaddr *);
  整数 cygwin_connect (整数, 常量 结构体 sockaddr *, socklen_t);
  空 cygwin_freeaddrinfo (结构体 addrinfo *);
  常量 字符 * cygwin_gai_strerror (整数);
  整数 cygwin_getaddrinfo (常量 字符 *, 常量 字符 *, 常量 结构体 addrinfo *,
			  结构体 addrinfo **);
  整数 cygwin_getnameinfo (常量 结构体 sockaddr *, socklen_t, 字符 *, size_t,
			  字符 *, size_t, 整数);
  结构体 servent *cygwin_getservbyname (常量 字符 *, 常量 字符 *);
  整数 cygwin_listen (整数, 整数);
  整数 cygwin_rresvport_af(整数 *alport, 整数 family);
  整数 cygwin_select (整数, fd_set *, fd_set *, fd_set *, 结构体 timeval *);
  整数 cygwin_socket (整数, 整数, 整数);
}
#endif

#ifndef __日月__
静态 整数 有效用户检查(FILE *, u_int32_t, 常量 字符 *, 常量 字符 *);
静态 整数 有效用户检查地址族(FILE *,常量 空 *, 常量 字符 *, 常量 字符 *,
			   整数, 整数);
#endif
静态 整数 有效用户检查套接字(FILE *, 常量 结构体 sockaddr *, socklen_t,
			   常量 字符 *, 常量 字符 *);
静态 整数 检查主机(常量 结构体 sockaddr *, socklen_t, 常量 字符 *);

字符 paddr[NI_MAXHOST];

外部 "C" 整数
cygwin_rcmd_af(字符 **ahost, in_port_t rport, 常量 字符 *locuser,
	       常量 字符 *remuser, 常量 字符 *cmd, 整数 *fd2p, 整数 af)
{
	结构体 addrinfo hints, *res, *ai;
	结构体 sockaddr_storage from;
	fd_set reads;
	sigset_t oldmask, newmask;
	pid_t pid;
	整数 s, aport, lport, timo, error;
	字符 c;//, *p;
	整数 refused, nres;
	字符 num[8];
	静态 字符 canonnamebuf[INTERNET_MAX_HOST_NAME_LENGTH + 1];	/* is it proper here? */
#ifndef __日月__
	/* call rcmdsh() with specified remote shell if appropriate. */
	如果 (!issetugid() && (p = getenv("RSH"))) {
		结构体 servent *sp = cygwin_getservbyname("shell", "tcp");

		如果 (sp && sp->s_port == rport)
			返回 (rcmdsh(ahost, rport, locuser, remuser,
			    cmd, p));
	}

	/* use rsh(1) if non-root and remote port is shell. */
	如果 (geteuid()) {
		结构体 servent *sp = cygwin_getservbyname("shell", "tcp");

		如果 (sp && sp->s_port == rport)
			返回 (rcmdsh(ahost, rport, locuser, remuser,
			    cmd, NULL));
	}
#endif
	pid = getpid();

	memset(&hints, 0, 大小(hints));
	hints.ai_flags = AI_CANONNAME;
	hints.ai_family = af;
	hints.ai_socktype = SOCK_STREAM;
	hints.ai_protocol = 0;
	(空)snprintf(num, 大小(num), "%d", ntohs(rport));
	error = cygwin_getaddrinfo(*ahost, num, &hints, &res);
	如果 (error) {
		fprintf(stderr, "rcmd: getaddrinfo: %s\n",
			cygwin_gai_strerror(error));
		如果 (error == EAI_SYSTEM)
			fprintf(stderr, "rcmd: getaddrinfo: %s\n",
				strerror(errno));
		返回 (-1);
	}

	如果 (res->ai_canonname
	 && strlen(res->ai_canonname) + 1 < 大小(canonnamebuf)) {
		strncpy(canonnamebuf, res->ai_canonname, 大小(canonnamebuf));
		*ahost = canonnamebuf;
	}
	nres = 0;
	循环 (ai = res; ai; ai = ai->ai_next)
		nres++;
	ai = res;
	refused = 0;
	sigemptyset(&newmask);
	sigaddset(&newmask, SIGURG);
	sigprocmask(SIG_BLOCK, (常量 sigset_t *)&newmask, &oldmask);
	循环 (timo = 1, lport = IPPORT_RESERVED - 1;;) {
		s = cygwin_rresvport_af(&lport, ai->ai_family);
		如果 (s < 0) {
			如果 (errno != EAGAIN && ai->ai_next) {
				ai = ai->ai_next;
				继续;
			}
			如果 (errno == EAGAIN)
				(空)fprintf(stderr,
				    "rcmd: socket: All ports in use\n");
			否则
				(空)fprintf(stderr, "rcmd: socket: %s\n",
				    strerror(errno));
			cygwin_freeaddrinfo(res);
			sigprocmask(SIG_SETMASK, (常量 sigset_t *)&oldmask,
			    NULL);
			返回 (-1);
		}
		fcntl(s, F_SETOWN, pid);
		如果 (cygwin_connect(s, ai->ai_addr, ai->ai_addrlen) >= 0)
			中断;
		(空)close(s);
		如果 (errno == EADDRINUSE) {
			lport--;
			继续;
		}
		如果 (errno == ECONNREFUSED)
			refused = 1;
		如果 (ai->ai_next == NULL && (!refused || timo > 16)) {
			(空)fprintf(stderr, "%s: %s\n",
				      *ahost, strerror(errno));
			cygwin_freeaddrinfo(res);
			sigprocmask(SIG_SETMASK, (常量 sigset_t *)&oldmask,
			    NULL);
			返回 (-1);
		}
		如果 (nres > 1) {
			整数 oerrno = errno;

			cygwin_getnameinfo(ai->ai_addr, ai->ai_addrlen, paddr,
			    大小(paddr), NULL, 0, NI_NUMERICHOST);
			(空)fprintf(stderr, "connect to address %s: ",
				      paddr);
			errno = oerrno;
			perror(0);
		}
		如果 ((ai = ai->ai_next) == NULL) {
			/* refused && timo <= 16 */
			结构体 timespec time_to_sleep, time_remaining;

			time_to_sleep.tv_sec = timo;
			time_to_sleep.tv_nsec = 0;
			(空)nanosleep(&time_to_sleep, &time_remaining);
			timo *= 2;
			ai = res;
			refused = 0;
		}
		如果 (nres > 1) {
			cygwin_getnameinfo(ai->ai_addr, ai->ai_addrlen, paddr,
			    大小(paddr), NULL, 0, NI_NUMERICHOST);
			fprintf(stderr, "Trying %s...\n", paddr);
		}
	}
	lport--;
	如果 (fd2p == 0) {
		write(s, "", 1);
		lport = 0;
	} 否则 {
		整数 s2 = cygwin_rresvport_af(&lport, ai->ai_family), s3;
		socklen_t len = ai->ai_addrlen;
		整数 nfds;

		如果 (s2 < 0)
			跳转 bad;
		cygwin_listen(s2, 1);
		(空)snprintf(num, 大小(num), "%d", lport);
		如果 (write(s, num, strlen(num)+1) != (整数)strlen(num)+1) {
			(空)fprintf(stderr,
			    "rcmd: write (setting up stderr): %s\n",
			    strerror(errno));
			(空)close(s2);
			跳转 bad;
		}
		nfds = max(s, s2)+1;
		如果(nfds > FD_SETSIZE) {
			fprintf(stderr, "rcmd: too many files\n");
			(空)close(s2);
			跳转 bad;
		}
again:
		FD_ZERO(&reads);
		FD_SET(s, &reads);
		FD_SET(s2, &reads);
		errno = 0;
		如果 (cygwin_select(nfds, &reads, 0, 0, 0) < 1 || !FD_ISSET(s2, &reads)){
			如果 (errno != 0)
				(空)fprintf(stderr,
				    "rcmd: select (setting up stderr): %s\n",
				    strerror(errno));
			否则
				(空)fprintf(stderr,
				"select: protocol failure in circuit setup\n");
			(空)close(s2);
			跳转 bad;
		}
		s3 = cygwin_accept(s2, (结构体 sockaddr *)&from, &len);
		开关 (from.ss_family) {
		情况 AF_INET:
			aport = ntohs(((结构体 sockaddr_in *)&from)->sin_port);
			中断;
		情况 AF_INET6:
			aport = ntohs(((结构体 sockaddr_in6 *)&from)->sin6_port);
			中断;
		默认:
			aport = 0;	/* error */
			中断;
		}
		/*
		 * XXX careful for ftp bounce attacks. If discovered, shut them
		 * down and check for the real auxiliary channel to connect.
		 */
		如果 (aport == 20) {
			close(s3);
			跳转 again;
		}
		(空)close(s2);
		如果 (s3 < 0) {
			(空)fprintf(stderr,
			    "rcmd: accept: %s\n", strerror(errno));
			lport = 0;
			跳转 bad;
		}
		*fd2p = s3;
		如果 (aport >= IPPORT_RESERVED || aport < IPPORT_RESERVED / 2) {
			(空)fprintf(stderr,
			    "socket: protocol failure in circuit setup.\n");
			跳转 bad2;
		}
	}
	(空)write(s, locuser, strlen(locuser)+1);
	(空)write(s, remuser, strlen(remuser)+1);
	(空)write(s, cmd, strlen(cmd)+1);
	如果 (read(s, &c, 1) != 1) {
		(空)fprintf(stderr,
		    "rcmd: %s: %s\n", *ahost, strerror(errno));
		跳转 bad2;
	}
	如果 (c != 0) {
		当 (read(s, &c, 1) == 1) {
			(空)write(STDERR_FILENO, &c, 1);
			如果 (c == '\n')
				中断;
		}
		跳转 bad2;
	}
	sigprocmask(SIG_SETMASK, (常量 sigset_t *)&oldmask, NULL);
	cygwin_freeaddrinfo(res);
	返回 (s);
bad2:
	如果 (lport)
		(空)close(*fd2p);
bad:
	(空)close(s);
	sigprocmask(SIG_SETMASK, (常量 sigset_t *)&oldmask, NULL);
	cygwin_freeaddrinfo(res);
	返回 (-1);
}

外部 "C" 整数
cygwin_rcmd(字符 **ahost, in_port_t rport, 常量 字符 *locuser,
	    常量 字符 *remuser, 常量 字符 *cmd, 整数 *fd2p)
{
	返回 cygwin_rcmd_af(ahost, rport, locuser, remuser, cmd, fd2p,
			      AF_INET);
}

外部 "C" 整数
cygwin_rresvport_af(整数 *alport, 整数 family)
{
	整数 s;
	结构体 sockaddr_storage ss;
	u_int16_t *sport;

	memset(&ss, 0, 大小(ss));
	ss.ss_family = family;
	开关 (family) {
	情况 AF_INET:
		sport = &((结构体 sockaddr_in *)&ss)->sin_port;
		((结构体 sockaddr_in *)&ss)->sin_addr.s_addr = INADDR_ANY;
		中断;
	情况 AF_INET6:
		sport = &((结构体 sockaddr_in6 *)&ss)->sin6_port;
		((结构体 sockaddr_in6 *)&ss)->sin6_addr = in6addr_any;
		中断;
	默认:
		errno = EAFNOSUPPORT;
		返回 -1;
	}

	s = cygwin_socket(ss.ss_family, SOCK_STREAM, 0);
	如果 (s < 0)
		返回 (-1);
#if 0 /* compat_exact_traditional_rresvport_semantics */
	sin.sin_port = htons((u_short)*alport);
	如果 (_bind(s, (结构体 sockaddr *)&sin, 大小(sin)) >= 0)
		返回 (s);
	如果 (errno != EADDRINUSE) {
		(空)_close(s);
		返回 (-1);
	}
#endif
	*sport = 0;
	如果 (cygwin_bindresvport_sa(s, (结构体 sockaddr *)&ss) == -1) {
		(空)close(s);
		返回 (-1);
	}
	*alport = (整数)ntohs(*sport);
	返回 (s);
}

外部 "C" 整数
cygwin_rresvport(整数 *port)
{
	返回 cygwin_rresvport_af(port, AF_INET);
}

整数	__check_rhosts_file = 1;
字符	*__rcmd_errstr;

/*
 * AF independent extension of iruserok.
 *
 * Returns 0 if ok, -1 if not ok.
 */
外部 "C" 整数
iruserok_sa(常量 空 *ra, 整数 rlen, 整数 superuser, 常量 字符 *ruser,
	    常量 字符 *luser)
{
	常量 字符 *cp;
	结构体 stat sbuf;
	结构体 passwd *pwd;
	FILE *hostf;
	uid_t uid;
	整数 first;
	字符 pbuf[MAXPATHLEN];
	常量 结构体 sockaddr *raddr;
	结构体 sockaddr_storage ss;

	/* avoid alignment issue */
	如果 (rlen > (整数) 大小(ss))
		返回(-1);
	memcpy(&ss, ra, rlen);
	raddr = (结构体 sockaddr *)&ss;

	first = 1;
	hostf = superuser ? NULL : fopen(_PATH_HEQUIV, "rt");
again:
	如果 (hostf) {
		如果 (有效用户检查套接字(hostf, raddr, rlen, luser, ruser) == 0) {
			(空)fclose(hostf);
			返回 (0);
		}
		(空)fclose(hostf);
	}
	如果 (first == 1 && (__check_rhosts_file || superuser)) {
		first = 0;
		如果 ((pwd = getpwnam(luser)) == NULL)
			返回 (-1);
		(空)strcpy(pbuf, pwd->pw_dir);
		(空)strcat(pbuf, "/.rhosts");

		/*
		 * Change effective uid while opening .rhosts.  If root and
		 * reading an NFS mounted file system, can't read files that
		 * are protected read/write owner only.
		 */
		uid = geteuid();
		(空)seteuid(pwd->pw_uid);
		hostf = fopen(pbuf, "rt");
		(空)seteuid(uid);

		如果 (hostf == NULL)
			返回 (-1);
		/*
		 * If not a regular file, or is owned by someone other than
		 * user or root or if writeable by anyone but the owner, quit.
		 */
		cp = NULL;
		如果 (lstat(pbuf, &sbuf) < 0)
			cp = ".rhosts lstat failed";
		否则 如果 (!S_ISREG(sbuf.st_mode))
			cp = ".rhosts not regular file";
		否则 如果 (fstat(fileno(hostf), &sbuf) < 0)
			cp = ".rhosts fstat failed";
		否则 如果 (sbuf.st_uid && sbuf.st_uid != pwd->pw_uid)
			cp = "bad .rhosts owner";
		否则 如果 (sbuf.st_mode & (S_IWGRP|S_IWOTH))
			cp = ".rhosts writeable by other than owner";
		/* If there were any problems, quit. */
		如果 (cp) {
			__rcmd_errstr = (字符 *) cp;
			(空)fclose(hostf);
			返回 (-1);
		}
		跳转 again;
	}
	返回 (-1);
}

/*
 * New .rhosts strategy: We are passed an ip address. We spin through
 * hosts.equiv and .rhosts looking for a match. When the .rhosts only
 * has ip addresses, we don't have to trust a nameserver.  When it
 * contains hostnames, we spin through the list of addresses the nameserver
 * gives us and look for a match.
 *
 * Returns 0 if ok, -1 if not ok.
 */
外部 "C" 整数
iruserok(无符号 长整型 raddr, 整数 superuser, 常量 字符 *ruser,
	 常量 字符 *luser)
{
	结构体 sockaddr_in sin;

	memset(&sin, 0, 大小(sin));
	sin.sin_family = AF_INET;
	memcpy(&sin.sin_addr, &raddr, 大小(sin.sin_addr));
	返回 iruserok_sa((结构体 sockaddr *)&sin, 大小(结构体 sockaddr_in),
			   superuser, ruser, luser);
}

外部 "C" 整数
ruserok(常量 字符 *rhost, 整数 superuser, 常量 字符 *ruser, 常量 字符 *luser)
{
	结构体 addrinfo hints, *res, *r;
	整数 error;

	memset(&hints, 0, 大小(hints));
	hints.ai_family = PF_UNSPEC;
	hints.ai_socktype = SOCK_DGRAM;	/*dummy*/
	error = cygwin_getaddrinfo(rhost, "0", &hints, &res);
	如果 (error)
		返回 (-1);

	循环 (r = res; r; r = r->ai_next) {
		如果 (iruserok_sa(r->ai_addr, r->ai_addrlen, superuser, ruser,
		    luser) == 0) {
			cygwin_freeaddrinfo(res);
			返回 (0);
		}
	}
	cygwin_freeaddrinfo(res);
	返回 (-1);
}

#ifndef __日月__
/*
 * XXX
 * Don't make static, used by lpd(8).
 *
 * Returns 0 if ok, -1 if not ok.
 */
静态 整数
有效用户检查(FILE *hostf, u_int32_t raddr, 常量 字符 *luser, 常量 字符 *ruser)
{
	结构体 sockaddr_in sin;

	memset(&sin, 0, 大小(sin));
	sin.sin_family = AF_INET;
	memcpy(&sin.sin_addr, &raddr, 大小(sin.sin_addr));
	返回 有效用户检查套接字(hostf, (结构体 sockaddr *)&sin,
			       大小(结构体 sockaddr_in), luser, ruser);
}

/*
 * Returns 0 if ok, -1 if not ok.
 *
 * XXX obsolete API.
 */
静态 整数
有效用户检查地址族(FILE *hostf, 常量 空 *raddr, 常量 字符 *luser,
		常量 字符 *ruser, 整数 af, 整数 len)
{
	结构体 sockaddr *sa = NULL;
	结构体 sockaddr_in *sin = NULL;
#ifdef INET6
	结构体 sockaddr_in6 *sin6 = NULL;
#endif
	结构体 sockaddr_storage ss;
	整数 salen = 0;

	memset(&ss, 0, 大小(ss));
	开关 (af) {
	情况 AF_INET:
		如果 (len != 大小(sin->sin_addr))
			返回 -1;
		sin = (结构体 sockaddr_in *)&ss;
		sin->sin_family = AF_INET;
		salen = 大小(结构体 sockaddr_in);
		memcpy(&sin->sin_addr, raddr, 大小(sin->sin_addr));
		中断;
	情况 AF_INET6:
		如果 (len != 大小(sin6->sin6_addr))
			返回 -1;
		/* you will lose scope info */
		sin6 = (结构体 sockaddr_in6 *)&ss;
		sin6->sin6_family = AF_INET6;
		salen = 大小(结构体 sockaddr_in6);
		memcpy(&sin6->sin6_addr, raddr, 大小(sin6->sin6_addr));
		中断;
	默认:
		返回 -1;
	}

	sa = (结构体 sockaddr *)&ss;
	返回 有效用户检查套接字(hostf, sa, salen, luser, ruser);
}
#endif

静态 整数
有效用户检查套接字(FILE *hostf, 常量 结构体 sockaddr *raddr, socklen_t salen,
		常量 字符 *luser, 常量 字符 *ruser)
{
	字符 *user, *p;
	整数 ch;
	字符 buf[MAXHOSTNAMELEN + 128];		/* host + login */
	字符 hname[MAXHOSTNAMELEN];
	/* Presumed guilty until proven innocent. */
	整数 userok = 0, hostok = 0;
#ifdef YP
	字符 *ypdomain;

	如果 (yp_get_default_domain(&ypdomain))
		ypdomain = NULL;
#else
#define	ypdomain NULL
#endif
	/* We need to get the damn hostname back for netgroup matching. */
	如果 (cygwin_getnameinfo(raddr, salen, hname, 大小(hname), NULL, 0,
			NI_NAMEREQD) != 0)
		hname[0] = '\0';

	当 (fgets(buf, 大小(buf), hostf)) {
		p = buf;
		/* Skip lines that are too long. */
		如果 (strchr(p, '\n') == NULL) {
			当 ((ch = getc(hostf)) != '\n' && ch != EOF);
			继续;
		}
		如果 (*p == '\n' || *p == '#') {
			/* comment... */
			继续;
		}
		当 (*p != '\n' && *p != ' ' && *p != '\t' && *p != '\0') {
			*p = isupper((无符号 字符)*p) ? tolower((无符号 字符)*p) : *p;
			p++;
		}
		如果 (*p == ' ' || *p == '\t') {
			*p++ = '\0';
			当 (*p == ' ' || *p == '\t')
				p++;
			user = p;
			当 (*p != '\n' && *p != ' ' &&
			    *p != '\t' && *p != '\0')
				p++;
		} 否则
			user = p;
		*p = '\0';
		/*
		 * Do +/- and +@/-@ checking. This looks really nasty,
		 * but it matches SunOS's behavior so far as I can tell.
		 */
		开关(buf[0]) {
		情况 '+':
			如果 (!buf[1]) {     /* '+' matches all hosts */
				hostok = 1;
				中断;
			}
			如果 (buf[1] == '@')  /* match a host by netgroup */
				hostok = hname[0] != '\0' &&
				    innetgr(&buf[2], hname, NULL, ypdomain);
			否则		/* match a host by addr */
				hostok = 检查主机(raddr, salen,
						      (字符 *)&buf[1]);
			中断;
		情况 '-':     /* reject '-' hosts and all their users */
			如果 (buf[1] == '@') {
				如果 (hname[0] == '\0' ||
				    innetgr(&buf[2], hname, NULL, ypdomain))
					返回(-1);
			} 否则 {
				如果 (检查主机(raddr, salen,
						 (字符 *)&buf[1]))
					返回(-1);
			}
			中断;
		默认:  /* if no '+' or '-', do a simple match */
			hostok = 检查主机(raddr, salen, buf);
			中断;
		}
		开关(*user) {
		情况 '+':
			如果 (!*(user+1)) {      /* '+' matches all users */
				userok = 1;
				中断;
			}
			如果 (*(user+1) == '@')  /* match a user by netgroup */
				userok = innetgr(user+2, NULL, ruser, ypdomain);
			否则	   /* match a user by direct specification */
				userok = !(strcmp(ruser, user+1));
			中断;
		情况 '-':		/* if we matched a hostname, */
			如果 (hostok) {   /* check for user field rejections */
				如果 (!*(user+1))
					返回(-1);
				如果 (*(user+1) == '@') {
					如果 (innetgr(user+2, NULL,
							ruser, ypdomain))
						返回(-1);
				} 否则 {
					如果 (!strcmp(ruser, user+1))
						返回(-1);
				}
			}
			中断;
		默认:	/* no rejections: try to match the user */
			如果 (hostok)
				userok = !(strcmp(ruser,*user ? user : luser));
			中断;
		}
		如果 (hostok && userok)
			返回(0);
	}
	返回 (-1);
}

/*
 * Returns "true" if match, 0 if no match.
 */
静态 整数
检查主机(常量 结构体 sockaddr *raddr, socklen_t salen, 常量 字符 *lhost)
{
	结构体 sockaddr_in sin;
	结构体 sockaddr_in6 *sin6;
	结构体 addrinfo hints, *res, *r;
	整数 error;
	字符 h1[NI_MAXHOST], h2[NI_MAXHOST];

	如果 (raddr->sa_family == AF_INET6) {
		sin6 = (结构体 sockaddr_in6 *)raddr;
		如果 (IN6_IS_ADDR_V4MAPPED(&sin6->sin6_addr)) {
			memset(&sin, 0, 大小(sin));
			sin.sin_family = AF_INET;
			memcpy(&sin.sin_addr, &sin6->sin6_addr.s6_addr[12],
			       大小(sin.sin_addr));
			raddr = (结构体 sockaddr *)&sin;
			salen = 大小(结构体 sockaddr_in);
		}
	}

	h1[0] = '\0';
	如果 (cygwin_getnameinfo(raddr, salen, h1, 大小(h1), NULL, 0,
			NI_NUMERICHOST) != 0)
		返回 (0);

	/* Resolve laddr into sockaddr */
	memset(&hints, 0, 大小(hints));
	hints.ai_family = raddr->sa_family;
	hints.ai_socktype = SOCK_DGRAM;	/*XXX dummy*/
	res = NULL;
	error = cygwin_getaddrinfo(lhost, "0", &hints, &res);
	如果 (error)
		返回 (0);

	循环 (r = res; r ; r = r->ai_next) {
		h2[0] = '\0';
		如果 (cygwin_getnameinfo(r->ai_addr, r->ai_addrlen, h2, 大小(h2),
				NULL, 0, NI_NUMERICHOST) != 0)
			继续;
		如果 (strcmp(h1, h2) == 0) {
			cygwin_freeaddrinfo(res);
			返回 (1);
		}
	}

	/* No match. */
	cygwin_freeaddrinfo(res);
	返回 (0);
}
