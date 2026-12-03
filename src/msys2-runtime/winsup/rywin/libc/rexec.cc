/*
 * Copyright (c) 1980, 1993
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
 * $FreeBSD$
 */

/* CV 2006-07-04: Tweaked for inclusion into Cygwin. */

#if defined(LIBC_SCCS) && !defined(lint)
静态 字符 sccsid[] = "@(#)rexec.c	8.1 (Berkeley) 6/4/93";
#endif /* LIBC_SCCS and not lint */

#ifdef __日月__
#include "winsup.h"
#include "sigproc.h"
#include "cygtls.h"
#include <wininet.h>
#endif

#include <sys/types.h>
#include <sys/uio.h>
#include <sys/socket.h>
#include <sys/param.h>
#include <sys/stat.h>

#include <netinet/in.h>

#include <stdio.h>
#include <unistd.h>
#include <string.h>
#include <netdb.h>
#include <errno.h>
#include <ctype.h>
#include <err.h>
#include <stdlib.h>
#include <unistd.h>

外部 "C" {
  整数 cygwin_accept (整数, 结构体 sockaddr *, socklen_t *);
  整数 cygwin_connect (整数, 常量 结构体 sockaddr *, socklen_t);
  整数 cygwin_gethostname (字符 *__name, size_t __len);
  整数 cygwin_getsockname (整数, 结构体 sockaddr *, socklen_t *);
  空 cygwin_herror (常量 字符 *);
  整数 cygwin_listen (整数, 整数);
  整数 cygwin_socket (整数, 整数, 整数);
}

/*
 * Options and other state info.
 */
结构体 macel {
	字符 mac_name[9];	/* macro name */
	字符 *mac_start;	/* start of macro in macbuf */
	字符 *mac_end;		/* end of macro in macbuf */
};

整数 macnum;			/* number of defined macros */
结构体 macel macros[16];
字符 macbuf[4096];

静态	FILE *cfile;

#define	DEFAULT	1
#define	LOGIN	2
#define	PASSWD	3
#define	ACCOUNT 4
#define MACDEF  5
#define	ID	10
#define	MACH	11

静态 字符 tokval[100];

静态 结构体 toktab {
	常量 字符 *tokstr;
	整数 tval;
} toktab[]= {
	{ "default",	DEFAULT },
	{ "login",	LOGIN },
	{ "password",	PASSWD },
	{ "passwd",	PASSWD },
	{ "account",	ACCOUNT },
	{ "machine",	MACH },
	{ "macdef",	MACDEF },
	{ NULL,		0 }
};

静态 整数
解析令牌()
{
	字符 *cp;
	整数 c;
	结构体 toktab *t;

	如果 (feof(cfile) || ferror(cfile))
		返回 (0);
	当 ((c = getc(cfile)) != EOF &&
	    (c == '\n' || c == '\t' || c == ' ' || c == ','))
		继续;
	如果 (c == EOF)
		返回 (0);
	cp = tokval;
	如果 (c == '"') {
		当 ((c = getc(cfile)) != EOF && c != '"') {
			如果 (c == '\\')
				c = getc(cfile);
			*cp++ = c;
		}
	} 否则 {
		*cp++ = c;
		当 ((c = getc(cfile)) != EOF
		    && c != '\n' && c != '\t' && c != ' ' && c != ',') {
			如果 (c == '\\')
				c = getc(cfile);
			*cp++ = c;
		}
	}
	*cp = 0;
	如果 (tokval[0] == 0)
		返回 (0);
	循环 (t = toktab; t->tokstr; t++)
		如果 (!strcmp(t->tokstr, tokval))
			返回 (t->tval);
	返回 (ID);
}

静态 整数
读取用户口令(常量 字符 *host, 字符 **aname, 字符 **apass, 字符 **aacct)
{
	常量 字符 *hdir;
	字符 buf[BUFSIZ], *tmp;
	字符 myname[INTERNET_MAX_HOST_NAME_LENGTH + 1];
	常量 字符 *mydomain;
	整数 t, i, c, usedefault = 0;
	结构体 stat stb;

	hdir = getenv("HOME");
	如果 (hdir == NULL)
		hdir = ".";
	如果 (strlen(hdir) + 8 > 大小(buf))
		返回 (0);
	(空) sprintf(buf, "%s/.netrc", hdir);
	cfile = fopen(buf, "r");
	如果 (cfile == NULL) {
		如果 (errno != ENOENT)
			warn("%s", buf);
		返回 (0);
	}
	如果 (cygwin_gethostname(myname, 大小(myname)) < 0)
		myname[0] = '\0';
	如果 ((mydomain = strchr(myname, '.')) == NULL)
		mydomain = "";
next:
	当 ((t = 解析令牌())) 开关(t) {

	情况 DEFAULT:
		usedefault = 1;
		fallthrough;

	情况 MACH:
		如果 (!usedefault) {
			如果 (解析令牌() != ID)
				继续;
			/*
			 * Allow match either for user's input host name
			 * or official hostname.  Also allow match of
			 * incompletely-specified host in local domain.
			 */
			如果 (strcasecmp(host, tokval) == 0)
				跳转 match;
			如果 ((tmp = strchr(host, '.')) != NULL &&
			    strcasecmp(tmp, mydomain) == 0 &&
			    strncasecmp(host, tokval, tmp - host) == 0 &&
			    tokval[tmp - host] == '\0')
				跳转 match;
			继续;
		}
	match:
		当 ((t = 解析令牌()) && t != MACH && t != DEFAULT) 开关(t) {

		情况 LOGIN:
			如果 (解析令牌()) {
				如果 (*aname == 0) {
					*aname = (字符 *) malloc((无符号) strlen(tokval) + 1);
					(空) strcpy(*aname, tokval);
				} 否则 {
					如果 (strcmp(*aname, tokval))
						跳转 next;
				}
			}
			中断;
		情况 PASSWD:
			如果 ((*aname == 0 || strcmp(*aname, "anonymous")) &&
			    fstat(fileno(cfile), &stb) >= 0 &&
			    (stb.st_mode & 077) != 0) {
	warnx("Error: .netrc file is readable by others.");
	warnx("Remove password or make file unreadable by others.");
				跳转 bad;
			}
			如果 (解析令牌() && *apass == 0) {
				*apass = (字符 *) malloc((无符号) strlen(tokval) + 1);
				(空) strcpy(*apass, tokval);
			}
			中断;
		情况 ACCOUNT:
			如果 (fstat(fileno(cfile), &stb) >= 0
			    && (stb.st_mode & 077) != 0) {
	warnx("Error: .netrc file is readable by others.");
	warnx("Remove account or make file unreadable by others.");
				跳转 bad;
			}
			如果 (解析令牌() && aacct && *aacct == 0) {
				*aacct = (字符 *) malloc((无符号) strlen(tokval) + 1);
				(空) strcpy(*aacct, tokval);
			}
			中断;
		情况 MACDEF:
			当 ((c=getc(cfile)) != EOF &&
						(c == ' ' || c == '\t'))
				;
			如果 (c == EOF || c == '\n') {
				printf("Missing macdef name argument.\n");
				跳转 bad;
			}
			如果 (macnum == 16) {
				printf("Limit of 16 macros have already been defined\n");
				跳转 bad;
			}
			tmp = macros[macnum].mac_name;
			*tmp++ = c;
			循环 (i=0; i < 8 && (c=getc(cfile)) != EOF &&
			    !isspace(c); ++i) {
				*tmp++ = c;
			}
			如果 (c == EOF) {
				printf("Macro definition missing null line terminator.\n");
				跳转 bad;
			}
			*tmp = '\0';
			如果 (c != '\n') {
				当 ((c=getc(cfile)) != EOF && c != '\n');
			}
			如果 (c == EOF) {
				printf("Macro definition missing null line terminator.\n");
				跳转 bad;
			}
			如果 (macnum == 0) {
				macros[macnum].mac_start = macbuf;
			}
			否则 {
				macros[macnum].mac_start = macros[macnum-1].mac_end + 1;
			}
			tmp = macros[macnum].mac_start;
			当 (tmp != macbuf + 4096) {
				如果 ((c=getc(cfile)) == EOF) {
				printf("Macro definition missing null line terminator.\n");
					跳转 bad;
				}
				*tmp = c;
				如果 (*tmp == '\n') {
					如果 (*(tmp-1) == '\0') {
					   macros[macnum++].mac_end = tmp - 1;
					   中断;
					}
					*tmp = '\0';
				}
				tmp++;
			}
			如果 (tmp == macbuf + 4096) {
				printf("4K macro buffer exceeded\n");
				跳转 bad;
			}
			中断;
		默认:
			warnx("Unknown .netrc keyword %s", tokval);
			中断;
		}
		跳转 done;
	}
done:
	(空) fclose(cfile);
	返回 (0);
bad:
	(空) fclose(cfile);
	返回 (-1);
}

外部 "C" 整数
cygwin_rexec (字符 **ahost, 无符号 短整型 rport, 字符 *name, 字符 *pass,
	      字符 *cmd, 整数 *fd2p)
{
  结构体 sockaddr_in sin, sin2, from;
  结构体 hostent *hp;
  uint16_t port = 0;
  整数 s, timo = 1, s3;
  字符 c;
  静态 字符 ahostbuf[INTERNET_MAX_HOST_NAME_LENGTH + 1];

  __try
    {
      hp = cygwin_gethostbyname(*ahost);
      如果 (hp == 0) {
	      cygwin_herror(*ahost);
	      返回 (-1);
      }
      *ahost = strcpy (ahostbuf, hp->h_name);
      读取用户口令(hp->h_name, &name, &pass, NULL);
      如果 (!name)
	      name = getlogin ();
      如果 (!pass)
	      pass = almost_null;
retry:
      s = cygwin_socket(AF_INET, SOCK_STREAM, 0);
      如果 (s < 0) {
	      perror("rexec: socket");
	      返回 (-1);
      }
      sin.sin_family = hp->h_addrtype;
      sin.sin_port = rport;
      bcopy(hp->h_addr, (caddr_t)&sin.sin_addr, hp->h_length);
      如果 (cygwin_connect(s, (结构体 sockaddr *)&sin, 大小(sin)) < 0) {
	      如果 (errno == ECONNREFUSED && timo <= 16) {
		      (空) close(s);
		      sleep(timo);
		      timo *= 2;
		      跳转 retry;
	      }
	      perror(hp->h_name);
	      返回 (-1);
      }
      如果 (fd2p == 0) {
	      (空) write(s, "", 1);
      } 否则 {
	      字符 num[8];
	      整数 s2, sin2len;

	      s2 = cygwin_socket(AF_INET, SOCK_STREAM, 0);
	      如果 (s2 < 0) {
		      (空) close(s);
		      返回 (-1);
	      }
	      cygwin_listen(s2, 1);
	      sin2len = 大小 (sin2);
	      如果 (cygwin_getsockname(s2, (结构体 sockaddr *)&sin2, &sin2len) < 0 ||
		sin2len != 大小 (sin2)) {
		      perror("getsockname");
		      (空) close(s2);
		      跳转 bad;
	      }
	      port = ntohs((uint16_t)sin2.sin_port);
	      (空) sprintf(num, "%u", port);
	      (空) write(s, num, strlen(num)+1);
	      { 整数 len = 大小 (from);
		s3 = cygwin_accept(s2, (结构体 sockaddr *)&from, &len);
		close(s2);
		如果 (s3 < 0) {
		      perror("accept");
		      port = 0;
		      跳转 bad;
		}
	      }
	      *fd2p = s3;
      }
      (空) write(s, name, strlen(name) + 1);
      /* should public key encypt the password here */
      (空) write(s, pass, strlen(pass) + 1);
      (空) write(s, cmd, strlen(cmd) + 1);
      如果 (read(s, &c, 1) != 1) {
	      perror(*ahost);
	      跳转 bad;
      }
      如果 (c != 0) {
	      当 (read(s, &c, 1) == 1) {
		      (空) write(2, &c, 1);
		      如果 (c == '\n')
			      中断;
	      }
	      跳转 bad;
      }
      返回 (s);
bad:
      如果 (port)
	      (空) close(*fd2p);
      (空) close(s);
    }
  __except (EFAULT) {}
  __endtry
  返回 (-1);
}
