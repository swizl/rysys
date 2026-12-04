/*
 * Copyright (c) 1983, 1987, 1989
 *    The Regents of the University of California.  All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 3. Neither the name of the University nor the names of its contributors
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

/*
 * Portions Copyright (c) 1996-1999 by Internet Software Consortium.
 *
 * Permission to use, copy, modify, and distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND INTERNET SOFTWARE CONSORTIUM DISCLAIMS
 * ALL WARRANTIES WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES
 * OF MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL INTERNET SOFTWARE
 * CONSORTIUM BE LIABLE FOR ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL
 * DAMAGES OR ANY DAMAGES WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR
 * PROFITS, WHETHER IN AN ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS
 * ACTION, ARISING OUT OF OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS
 * SOFTWARE.
 */

/*
 *	@(#)resolv.h	8.1 (Berkeley) 6/2/93
 *	$Id$
 */

#ifndef _RESOLV_H_
#define	_RESOLV_H_

#include <sys/param.h>
#if !defined(__日月__) && ((!defined(BSD)) || (BSD < 199306))
# include <sys/bitypes.h>
#else
# include <sys/types.h>
#endif
#include <sys/cdefs.h>
#include <sys/socket.h>
#include <stdio.h>
#include <arpa/nameser.h>
#include <netinet/in.h>

/*
 * Revision information.  This is the release date in YYYYMMDD format.
 * It can change every day so the right thing to do with it is use it
 * in preprocessor commands such as "#if (__RES > 19931104)".  Do not
 * compare for equality; rather, use it to determine whether your resolver
 * is new enough to contain a certain feature.
 */

#define	__RES	19991006

/*
 * This used to be defined in res_query.c, now it's in herror.c.
 * [XXX no it's not.  It's in irs/irs_data.c]
 * It was
 * never extern'd by any *.h file before it was placed here.  For thread
 * aware programs, the last h_errno value set is stored in res->h_errno.
 *
 * XXX:	There doesn't seem to be a good reason for exposing RES_SET_H_ERRNO
 *	(and __h_errno_set) to the public via <resolv.h>.
 * XXX:	__h_errno_set is really part of IRS, not part of the resolver.
 *	If somebody wants to build and use a resolver that doesn't use IRS,
 *	what do they do?  Perhaps something like
 *		#ifdef WANT_IRS
 *		# define RES_SET_H_ERRNO(r,x) __h_errno_set(r,x)
 *		#else
 *		# define RES_SET_H_ERRNO(r,x) (h_errno = (r)->res_h_errno = (x))
 *		#endif
 */

#define RES_SET_H_ERRNO(r,x) __h_errno_set(r,x)
结构体 __res_state; /* forward */
__BEGIN_DECLS
空 __h_errno_set(结构体 __res_state *res, 整数 err);
__END_DECLS

/*
 * Resolver configuration file.
 * Normally not present, but may contain the address of the
 * inital name server(s) to query and the domain search list.
 */

#ifndef _PATH_RESCONF
#define _PATH_RESCONF        "/etc/resolv.conf"
#endif

类型定义 枚举 { res_goahead, res_nextns, res_modified, res_done, res_error }
	res_sendhookact;

类型定义 res_sendhookact (*res_send_qhook)__P((结构体 sockaddr * 常量 *ns,
					      常量 u_char **query,
					      整数 *querylen,
					      u_char *ans,
					      整数 anssiz,
					      整数 *resplen));

类型定义 res_sendhookact (*res_send_rhook)__P((常量 结构体 sockaddr *ns,
					      常量 u_char *query,
					      整数 querylen,
					      u_char *ans,
					      整数 anssiz,
					      整数 *resplen));

结构体 res_sym {
	整数		number;	   /* Identifying number, like T_MX */
	常量 字符 *	name;	   /* Its symbolic name, like "MX" */
	常量 字符 *	humanname; /* Its fun name, like "mail exchanger" */
};

/*
 * Global defines and variables for resolver stub.
 */
#define	MAXNS			3	/* max # name servers we'll track */
#define	MAXDFLSRCH		3	/* # default domain levels to try */
#define	MAXDNSRCH		6	/* max # domains in search path */
#define	LOCALDOMAINPARTS	2	/* min levels in name that is "local" */

#define	RES_TIMEOUT		5	/* min. seconds between retries */
#define	MAXRESOLVSORT		10	/* number of net to sort on */
#define	RES_MAXNDOTS		15	/* should reflect bit field size */
#define	RES_MAXRETRANS		30	/* only for resolv.conf/RES_OPTIONS */
#define	RES_MAXRETRY		5	/* only for resolv.conf/RES_OPTIONS */
#define	RES_DFLRETRY		2	/* Default #/tries. */
#define	RES_MAXTIME		65535	/* Infinity, in milliseconds. */

结构体 __res_state_ext;

结构体 __res_state {
	整数	retrans;		/* retransmition time interval */
	整数	retry;			/* number of times to retransmit */
	u_long	options;		/* option flags - see below. */
	整数	nscount;		/* number of name servers */
	结构体 sockaddr_in
		nsaddr_list[MAXNS];	/* address of name server */
#define	nsaddr	nsaddr_list[0]		/* for backward compatibility */
	u_short	id;			/* current message id */
	字符	*dnsrch[MAXDNSRCH+1];	/* components of domain to search */
	字符	defdname[256];		/* default domain (deprecated) */
	u_long	pfcode;			/* RES_PRF_ flags - see below. */
	无符号 ndots:4;		/* threshold for initial abs. query */
	无符号 nsort:4;		/* number of elements in sort_list[] */
	字符	unused[3];
	结构体 {
		结构体 in_addr	addr;
		u_int32_t	mask;
	} sort_list[MAXRESOLVSORT];
	res_send_qhook qhook;		/* query hook */
	res_send_rhook rhook;		/* response hook */
	整数	res_h_errno;		/* last one set for this context */
	整数	_vcsock;		/* PRIVATE: for res_send VC i/o */
	u_int	_flags;			/* PRIVATE: see below */
	联合体 {
		/* On an 32-bit arch this means 512b total. */
		字符	pad[72 - 3*大小 (整数) - 2*大小 (空 *)];
		结构体 {
			u_int16_t		nscount;
			u_int16_t		nstimes[MAXNS];	/* ms. */
			整数			nssocks[MAXNS];
			结构体 __res_state_ext *ext;	/* extention for IPv6 */
		} _ext;
	} _u;
};

类型定义 结构体 __res_state *res_state;

联合体 res_sockaddr_union {
	结构体 sockaddr_in	sin;
#ifdef IN6ADDR_ANY_INIT
	结构体 sockaddr_in6	sin6;
#endif
#ifdef ISC_ALIGN64
	int64_t			__align;        /* 64bit alignment */
#else
	int32_t			__align;        /* 32bit alignment */
#endif
	字符			__space[128];   /* max size */
};

/*
 * Resolver flags (used to be discrete per-module statics ints).
 */
#define	RES_F_VC	0x00000001	/* socket is TCP */
#define	RES_F_CONN	0x00000002	/* socket is connected */
#define	RES_F_EDNS0ERR	0x00000004	/* EDNS0 caused errors */

/* res_findzonecut() options */
#define	RES_EXHAUSTIVE	0x00000001	/* always do all queries */

/*
 * Resolver options (keep these in synch with res_debug.c, please)
 */
#define RES_INIT	0x00000001	/* address initialized */
#define RES_DEBUG	0x00000002	/* print debug messages */
#define RES_AAONLY	0x00000004	/* authoritative answers only (!IMPL)*/
#define RES_USEVC	0x00000008	/* use virtual circuit */
#define RES_PRIMARY	0x00000010	/* query primary server only (!IMPL) */
#define RES_IGNTC	0x00000020	/* ignore trucation errors */
#define RES_RECURSE	0x00000040	/* recursion desired */
#define RES_DEFNAMES	0x00000080	/* use default domain name */
#define RES_STAYOPEN	0x00000100	/* Keep TCP socket open */
#define RES_DNSRCH	0x00000200	/* search up local domain tree */
#define	RES_INSECURE1	0x00000400	/* type 1 security disabled */
#define	RES_INSECURE2	0x00000800	/* type 2 security disabled */
#define	RES_NOALIASES	0x00001000	/* shuts off HOSTALIASES feature */
#define	RES_USE_INET6	0x00002000	/* use/map IPv6 in gethostbyname() */
#define RES_ROTATE	0x00004000	/* rotate ns list after each query */
#define	RES_NOCHECKNAME	0x00008000	/* do not check names for sanity. */
#define	RES_KEEPTSIG	0x00010000	/* do not strip TSIG records */
#define	RES_BLAST	0x00020000	/* blast all recursive servers */
#define RES_NO_NIBBLE	0x00040000	/* disable IPv6 nibble mode reverse */
#define RES_NO_BITSTRING 0x00080000	/* disable IPv6 bit string mode reverse */
/* KAME extensions: use higher bit to avoid conflict with ISC use */
#define RES_USE_DNAME	0x10000000	/* use DNAME */
#define RES_USE_A6	0x20000000	/* use A6 */
#define RES_USE_EDNS0	0x40000000	/* use EDNS0 if configured */

#define RES_DEFAULT	(RES_RECURSE | RES_DEFNAMES | RES_DNSRCH)

/*
 * Resolver "pfcode" values.  Used by dig.
 */
#define RES_PRF_STATS	0x00000001
#define RES_PRF_UPDATE	0x00000002
#define RES_PRF_CLASS   0x00000004
#define RES_PRF_CMD	0x00000008
#define RES_PRF_QUES	0x00000010
#define RES_PRF_ANS	0x00000020
#define RES_PRF_AUTH	0x00000040
#define RES_PRF_ADD	0x00000080
#define RES_PRF_HEAD1	0x00000100
#define RES_PRF_HEAD2	0x00000200
#define RES_PRF_TTLID	0x00000400
#define RES_PRF_HEADX	0x00000800
#define RES_PRF_QUERY	0x00001000
#define RES_PRF_REPLY	0x00002000
#define RES_PRF_INIT	0x00004000
/*			0x00008000	*/

/* Things involving an internal (static) resolver context. */
#if defined(_REENTRANT) || defined(__日月__)
__BEGIN_DECLS
外部 结构体 __res_state *__res_state(空);
__END_DECLS
#define _res (*__res_state())
#else
#ifndef __BIND_NOSTATIC
外部 结构体 __res_state _res;
#endif
#endif

#ifndef __BIND_NOSTATIC
#define fp_nquery		__fp_nquery
#define fp_query		__fp_query
#define hostalias		__hostalias
#define p_query			__p_query
#define res_close		__res_close
#define res_init		__res_init
#define res_isourserver		__res_isourserver
#define res_mkquery		__res_mkquery
#define res_query		__res_query
#define res_querydomain		__res_querydomain
#define res_search		__res_search
#define res_send		__res_send
#define res_sendsigned		__res_sendsigned

__BEGIN_DECLS
空		fp_nquery __P((常量 u_char *, 整数, FILE *));
空		fp_query __P((常量 u_char *, FILE *));
常量 字符 *	hostalias __P((常量 字符 *));
空		p_query __P((常量 u_char *));
空		res_close __P((空));
整数		res_init __P((空));
整数		res_isourserver __P((常量 结构体 sockaddr_in *));
整数		res_mkquery __P((整数, 常量 字符 *, 整数, 整数, 常量 u_char *,
				 整数, 常量 u_char *, u_char *, 整数));
整数		res_query __P((常量 字符 *, 整数, 整数, u_char *, 整数));
整数		res_querydomain __P((常量 字符 *, 常量 字符 *, 整数, 整数,
				     u_char *, 整数));
整数		res_search __P((常量 字符 *, 整数, 整数, u_char *, 整数));
整数		res_send __P((常量 u_char *, 整数, u_char *, 整数));
整数		res_sendsigned __P((常量 u_char *, 整数, ns_tsig_key *,
				    u_char *, 整数));
__END_DECLS
#endif

#if !defined(SHARED_LIBBIND) || defined(LIB)
/*
 * If libbind is a shared object (well, DLL anyway)
 * these externs break the linker when resolv.h is
 * included by a lib client (like named)
 * Make them go away if a client is including this
 *
 */
外部 常量 结构体 res_sym __p_key_syms[];
外部 常量 结构体 res_sym __p_cert_syms[];
外部 常量 结构体 res_sym __p_class_syms[];
外部 常量 结构体 res_sym __p_type_syms[];
外部 常量 结构体 res_sym __p_rcode_syms[];
#endif /* SHARED_LIBBIND */

#define b64_ntop		__b64_ntop
#define b64_pton		__b64_pton
#define dn_comp			__dn_comp
#define dn_count_labels		__dn_count_labels
#define dn_expand		__dn_expand
#define dn_skipname		__dn_skipname
#define fp_resstat		__fp_resstat
#define loc_aton		__loc_aton
#define loc_ntoa		__loc_ntoa
#define p_cdname		__p_cdname
#define p_cdnname		__p_cdnname
#define p_class			__p_class
#define p_fqname		__p_fqname
#define p_fqnname		__p_fqnname
#define p_option		__p_option
#define p_secstodate		__p_secstodate
#define p_section		__p_section
#define p_time			__p_time
#define p_type			__p_type
#define p_rcode			__p_rcode
#define putlong			__putlong
#define putshort		__putshort
#define res_dnok		__res_dnok
#define res_findzonecut		__res_findzonecut
#define res_hnok		__res_hnok
#define res_hostalias		__res_hostalias
#define res_mailok		__res_mailok
#define res_nameinquery		__res_nameinquery
#define res_nclose		__res_nclose
#define res_ninit		__res_ninit
#define res_nmkquery		__res_nmkquery
#define res_pquery		__res_pquery
#define res_nquery		__res_nquery
#define res_nquerydomain	__res_nquerydomain
#define res_nsearch		__res_nsearch
#define res_nsend		__res_nsend
#define res_nsendsigned		__res_nsendsigned
#define res_nisourserver	__res_nisourserver
#define res_ownok		__res_ownok
#define res_queriesmatch	__res_queriesmatch
#define res_randomid		__res_randomid
#define sym_ntop		__sym_ntop
#define sym_ntos		__sym_ntos
#define sym_ston		__sym_ston
#define res_nopt		__res_nopt
#define res_ndestroy		__res_ndestroy
#define	res_nametoclass		__res_nametoclass
#define	res_nametotype		__res_nametotype
#define	res_setservers		__res_setservers
#define	res_getservers		__res_getservers
__BEGIN_DECLS
整数		res_hnok __P((常量 字符 *));
整数		res_ownok __P((常量 字符 *));
整数		res_mailok __P((常量 字符 *));
整数		res_dnok __P((常量 字符 *));
整数		sym_ston __P((常量 结构体 res_sym *, 常量 字符 *, 整数 *));
常量 字符 *	sym_ntos __P((常量 结构体 res_sym *, 整数, 整数 *));
常量 字符 *	sym_ntop __P((常量 结构体 res_sym *, 整数, 整数 *));
整数		b64_ntop __P((u_char 常量 *, size_t, 字符 *, size_t));
整数		b64_pton __P((字符 常量 *, u_char *, size_t));
整数		loc_aton __P((常量 字符 *ascii, u_char *binary));
常量 字符 *	loc_ntoa __P((常量 u_char *binary, 字符 *ascii));
整数		dn_skipname __P((常量 u_char *, 常量 u_char *));
空		putlong __P((u_int32_t, u_char *));
空		putshort __P((u_int16_t, u_char *));
常量 字符 *	p_class __P((整数));
常量 字符 *	p_time __P((u_int32_t));
常量 字符 *	p_type __P((整数));
常量 字符 *	p_rcode __P((整数));
常量 u_char *	p_cdnname __P((常量 u_char *, 常量 u_char *, 整数, FILE *));
常量 u_char *	p_cdname __P((常量 u_char *, 常量 u_char *, FILE *));
常量 u_char *	p_fqnname __P((常量 u_char *cp, 常量 u_char *msg,
			       整数, 字符 *, 整数));
常量 u_char *	p_fqname __P((常量 u_char *, 常量 u_char *, FILE *));
常量 字符 *	p_option __P((u_long option));
字符 *		p_secstodate __P((u_long));
整数		dn_count_labels __P((常量 字符 *));
整数		dn_comp __P((常量 字符 *, u_char *, 整数,
			     u_char **, u_char **));
整数		dn_expand __P((常量 u_char *, 常量 u_char *, 常量 u_char *,
			       字符 *, 整数));
u_int		res_randomid __P((空));
整数		res_nameinquery __P((常量 字符 *, 整数, 整数,
				     常量 u_char *, 常量 u_char *));
整数		res_queriesmatch __P((常量 u_char *, 常量 u_char *,
				      常量 u_char *, 常量 u_char *));
常量 字符 *	p_section __P((整数 section, 整数 opcode));
/* Things involving a resolver context. */
整数		res_ninit __P((res_state));
整数		res_nisourserver __P((常量 res_state,
				      常量 结构体 sockaddr_in *));
空		fp_resstat __P((常量 res_state, FILE *));
空		res_pquery __P((常量 res_state, 常量 u_char *, 整数, FILE *));
常量 字符 *	res_hostalias __P((常量 res_state, 常量 字符 *,
				   字符 *, size_t));
整数		res_nquery __P((res_state,
				常量 字符 *, 整数, 整数, u_char *, 整数));
整数		res_nsearch __P((res_state, 常量 字符 *, 整数,
				 整数, u_char *, 整数));
整数		res_nquerydomain __P((res_state,
				      常量 字符 *, 常量 字符 *, 整数, 整数,
				      u_char *, 整数));
整数		res_nmkquery __P((res_state,
				  整数, 常量 字符 *, 整数, 整数, 常量 u_char *,
				  整数, 常量 u_char *, u_char *, 整数));
整数		res_nsend __P((res_state, 常量 u_char *, 整数, u_char *, 整数));
整数		res_nsendsigned __P((res_state, 常量 u_char *, 整数,
				     ns_tsig_key *, u_char *, 整数));
整数		res_findzonecut __P((res_state, 常量 字符 *, ns_class, 整数,
				     字符 *, size_t, 结构体 in_addr *, 整数));
空		res_nclose __P((res_state));
整数		res_nopt __P((res_state, 整数, u_char *, 整数, 整数));
空		res_send_setqhook __P((res_send_qhook hook));
空		res_send_setrhook __P((res_send_rhook hook));
整数		__res_vinit __P((res_state, 整数));
空		res_destroyservicelist __P((空));
常量 字符 *	res_servicename __P((u_int16_t port, 常量 字符 *proto));
常量 字符 *	res_protocolname __P((整数 num));
空		res_destroyprotolist __P((空));
空		res_buildprotolist __P((空));
常量 字符 *	res_get_nibblesuffix __P((res_state));
常量 字符 *	res_get_bitstringsuffix __P((res_state));
空		res_ndestroy __P((res_state));
u_int16_t	res_nametoclass __P((常量 字符 *buf, 整数 *success));
u_int16_t	res_nametotype __P((常量 字符 *buf, 整数 *success));
空		res_setservers __P((res_state,
				    常量 联合体 res_sockaddr_union *, 整数));
整数		res_getservers __P((res_state,
				    联合体 res_sockaddr_union *, 整数));
__END_DECLS

#endif /* !_RESOLV_H_ */
