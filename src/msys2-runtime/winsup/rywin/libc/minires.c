/* minires.c.  Stub synchronous resolver for Cygwin.

   Written by Pierre A. Humblet <Pierre.Humblet@ieee.org>

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "minires.h"

/***********************************************************************

Utilities

***********************************************************************/
/***********************************************************************

dprintf
***********************************************************************/
空 minires_dprintf(常量 字符 * format, ...)
{
  va_list args;

  va_start(args, format);
  fprintf(stderr, "Resolv: ");
  vfprintf(stderr, format, args);
  va_end(args);
}

/***********************************************************************

scanline
Put pointers in list[] to the beginning of each space or comma delimited
word in "in", and put the lengths in sizes[] (counting the final 0).
Return the number of words found
***********************************************************************/
静态 整数 scanline(字符 * in, 字符 **list, 整数 * sizes, 整数 maxnum)
{
  整数 i;
  字符 * startp;
  循环 (i = 0; i < maxnum; i++) {
    当((*in) && (isspace((无符号 字符)*in) || *in == ',')) in++;
    如果 (*in == 0)
      中断;
    startp = in++;
    当((*in) && !isspace((无符号 字符)*in) && *in != ',') in++;
    list[i] = startp;
    sizes[i] = in - startp + 1;
    如果 (*in)
      *in++ = 0;
  }
  返回 i;
}

/***********************************************************************

Read the search string.

***********************************************************************/
空 minires_get_search(字符 * string, res_state statp)
{
  字符 * words[MAXDNSRCH+1], * ptr;
  整数 sizes[MAXDNSRCH+1];
  整数 i, j, debug = statp->options & RES_DEBUG;

  i = scanline(string, words, sizes, MAXDNSRCH+1);
  ptr = statp->defdname;
  循环 (j = 0; j < i; j++) {
    如果 (j < MAXDNSRCH
	&& ptr + sizes[j] < &statp->defdname[DIM(statp->defdname)]) {
      statp->dnsrch[j] = strcpy(ptr, words[j]);
      statp->dnsrch[j+1] = NULL;
      ptr += sizes[j];
      DPRINTF(debug, "registry search \"%s\"\n", words[j]);
    }
    否则 如果 (j < MAXDNSRCH + 1)
      DPRINTF(debug, "no space for \"%s\"\n", words[j]);
  }
}

/***********************************************************************

Read options


***********************************************************************/
静态 空 get_options(res_state statp, 整数 n, 字符 **words)
{
  字符 *ptr;
  整数 i, value;

  循环 (i = 0;  i < n;  ++i) {
    如果 (!strcasecmp("debug", words[i])) {
      statp->options |= RES_DEBUG;
      DPRINTF(statp->options & RES_DEBUG, "%s: 1\n", words[i]);
      继续;
    }
    如果 (!strcasecmp("inet6", words[i])) {
      statp->options |= RES_USE_INET6;
      DPRINTF(statp->options & RES_DEBUG, "%s: 1\n", words[i]);
      继续;
    }
    如果 (!strcasecmp("osquery", words[i])) {
      statp->use_os = 1;
      DPRINTF(statp->options & RES_DEBUG, "%s: 1\n", words[i]);
      继续;
    }

    如果 ((ptr = strchr(words[i], ':'))) {
      *ptr++ = 0;
      value = atoi(ptr);
      /* Not supported
	 if (!strcasecmp("ndots", words[i])) {
	 statp->ndots = value;
	 continue;
	 }
      */
      如果 (!strcasecmp("retry", words[i])
	  || !strcasecmp("attempts", words[i])) {
	如果 (value < 1)
	  value = 1;
	否则 如果 (value > RES_MAXRETRY)
	  value = RES_MAXRETRY;
	statp->retry = value;
	DPRINTF(statp->options & RES_DEBUG, "%s: %d\n", words[i], value);
	继续;
      }
      如果 (!strcasecmp("retrans", words[i])
	  || !strcasecmp("timeout", words[i])) {
	如果 (value < 1)
	  value = 1;
	否则 如果 (value > RES_MAXRETRANS)
	  value = RES_MAXRETRANS;
	statp->retrans = value;
	DPRINTF(statp->options & RES_DEBUG, "%s: %d\n", words[i], value);
	继续;
      }
    }
    DPRINTF(statp->options & RES_DEBUG, "unknown option: \"%s\"\n", words[i]);
  }
}

/***********************************************************************

Read the resolv.conf file.
We only look for nameserver, domain, search and options

***********************************************************************/
#if MAXNS > MAXDNSRCH + 1
#define MAXSIZE MAXNS
#else
#define MAXSIZE MAXDNSRCH + 1 /* Make unused one visible */
#endif
静态 空 get_resolv(res_state statp)
{
  FILE * fd;
  字符 *words[MAXSIZE + 1], line[4096], *ptr;
  整数 sizes[DIM(words)];
  整数 i, j, ns = 0, have_search, have_address, debug = statp->options & RES_DEBUG;

  fd = fopen(_PATH_RESCONF, "r");
  DPRINTF(debug, _PATH_RESCONF ": %s\n", fd?"OK":strerror(errno));
  如果 (fd == NULL)
    返回;

  statp->use_os = 0; /* Do not use os_query, except if allowed by "options" */
  have_search = (statp->dnsrch[0] != NULL);
  have_address = (statp->nscount != 0);

  当 ( fgets(line, 大小(line), fd) != 0) {
    DPRINTF(debug, _PATH_RESCONF " line: %s", line);
    如果 ((i = scanline(line, words, sizes, DIM(words))) > 0) {
      如果 (!have_address
	  && !strncasecmp("nameserver", words[0], sizes[0])) {
	循环 ( j = 1; j < i ; j++) {
	  in_addr_t address;
	  address = cygwin_inet_addr(words[j]);
	  如果 (address == INADDR_NONE) {
	    DPRINTF(debug, "invalid server \"%s\"\n", words[j]);
	  }
	  否则 如果 (ns >= MAXNS) {
	    DPRINTF(debug, "no space for server \"%s\"\n", words[j]);
	  }
	  否则 {
	    statp->nsaddr_list[ns++].sin_addr.s_addr = address;
	    statp->nscount++;
	    DPRINTF(debug, "nameserver \"%s\"\n", words[j]);
	  }
	}
      }
      否则 如果 (!have_search
	       && (!strncasecmp("search", words[0], sizes[0])
		   || !strncasecmp("domain", words[0], sizes[0]))) {
	ptr = statp->defdname;
	循环 (j = 0; j + 1 < i; j++) {
	  如果 (j < MAXDNSRCH
	      && ptr + sizes[j + 1] < &statp->defdname[DIM(statp->defdname)]) {
	    statp->dnsrch[j] = strcpy(ptr, words[j+1]);
	    statp->dnsrch[j+1] = 0;
	    ptr += sizes[j+1];
	    DPRINTF(debug, "domain|search \"%s\"\n", statp->dnsrch[j]);
	  }
	  否则 {
	    DPRINTF(debug, "no space for \"%s\"\n", words[j+1]);
	  }
	}
      }
      /* Options line */
      否则 如果 (!strncasecmp("options", words[0], sizes[0])) {
	get_options(statp, i - 1, &words[1]);
	debug = statp->options & RES_DEBUG;
      }
    }
  }
  fclose(fd);
  返回;
}

/****************************************************************************/
/*
   open_sock()
   Create a datagram socket and call bind.

****************************************************************************/

静态 整数 open_sock(结构体 sockaddr_in *CliAddr, 整数 debug)
{
  整数 fd;

  DPRINTF(debug, "opening UDP socket\n");

  /* Create a datagram socket */
  如果 ((fd = cygwin_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP)) < 0) {
    DPRINTF(debug, "socket(UDP): %s\n", strerror(errno));
    返回 -1;
  }
  /* Set non-blocking */
  如果 (fcntl(fd, F_SETFL, O_NONBLOCK) < 0)  {
    DPRINTF(debug, "fcntl: %s\n", strerror(errno));
    返回 -1;
  }
  /* Set close on exec flag */
  如果 (fcntl(fd, F_SETFD, 1) == -1) {
    DPRINTF(debug, "fcntl: %s\n", strerror(errno));
    返回 -1;
  }

  CliAddr->sin_family = AF_INET;
  CliAddr->sin_addr.s_addr = htonl(INADDR_ANY);
  CliAddr->sin_port = htons(0);
  bzero(CliAddr->sin_zero, 大小(CliAddr->sin_zero));
  /* Get a port */
  如果 (cygwin_bind(fd, (结构体 sockaddr *) CliAddr, 大小(*CliAddr)) < 0) {
    DPRINTF(debug, "bind: %s\n", strerror(errno));
    返回 -1;
  }

  DPRINTF(debug, "UDP socket sockfd %d\n", fd);
  返回 fd;
}

/*****************************************************************
 *
 __res_state()
 Undocumented but public. Accessed through _res

 *****************************************************************/
静态 结构体 __res_state res;
结构体 __res_state *__res_state(空)
{
  返回 & res;
}

/*****************************************************************
 *
 res_init()

 *****************************************************************/
整数 res_ninit(res_state statp)
{
  整数 i;

  statp->res_h_errno = NETDB_SUCCESS;
   /* Only debug may be set before calling init */
  statp->options &= RES_DEBUG;
  statp->options |= RES_INIT | RES_DEFAULT;
  statp->nscount = 0;
  statp->os_query = NULL;
  statp->retrans = RES_TIMEOUT; /* timeout in seconds */
  statp->retry = RES_MAXRETRY;  /* max number of retries */
  statp->use_os = 1;            /* use os_query if available and allowed by get_resolv */
  statp->mypid = -1;
  statp->sockfd = -1;
  /* Use the pid and the ppid for random seed, from the point of view of an outsider.
     Mix the upper and lower bits as they are not used equally */
  i = getpid();
  statp->id = (ushort) (getppid() ^ (i << 8) ^ (i >> 8));
  循环 (i = 0; i < (整数) DIM(statp->dnsrch); i++)  statp->dnsrch[i] = 0;

  /* resolv.conf (dns servers & search list)*/
  get_resolv(statp);
  /* Get dns servers and search list from an os-specific routine, set os_query */
  get_dns_info(statp);

  如果 (statp->nscount == 0 && !statp->os_query) {
    errno = ENONET;
    statp->res_h_errno = NETDB_INTERNAL;
    DPRINTF(statp->options & RES_DEBUG, "no dns server found\n");
    返回 -1;
  }
  循环 (i = 0; i < statp->nscount; i++) {
    statp->nsaddr_list[i].sin_family = AF_INET;
    statp->nsaddr_list[i].sin_port = htons(NAMESERVER_PORT);
    bzero(statp->nsaddr_list[i].sin_zero, 大小(statp->nsaddr_list[i].sin_zero));
  }
  返回 0;
}

整数 res_init()
{
  整数 r = res_ninit(& res);
  h_errno = res.res_h_errno;
  返回 r;
}

/*****************************************************************
 *
 res_close()

 *****************************************************************/
空 res_nclose(res_state statp)
{
  整数 res;
  如果 (statp->sockfd != -1) {
    res = close(statp->sockfd);
    DPRINTF(statp->options & RES_DEBUG, "close sockfd %d: %s\n",
	    statp->sockfd, (res == 0)?"OK":strerror(errno));
    statp->sockfd = -1;
  }
}

空 res_close()
{
  res_nclose(& res);
}

/*****************************************************************
 *
 get_tcp_buf()

 *****************************************************************/
静态 整数 get_tcp_buf(整数 fd, 无符号 字符 *buf, 整数 size, 整数 debug)
{
  整数 res;
  当 (size > 0) {
    如果 ((res = read(fd, buf, size)) < 0) {
      DPRINTF(debug, "read(TCP): %s\n", strerror(errno));
      返回 -1;
    }
    DPRINTF(debug, "read(TCP) %d out of %d\n", res, size);
    size -= res;
    buf += res;
  }
  返回 0;
}

/*****************************************************************
 *
 get_tcp()

 *****************************************************************/
静态 整数 get_tcp(结构体 sockaddr_in *CliAddr,
		   常量 无符号 字符 * MsgPtr, 整数 MsgLength,
		   无符号 字符 * AnsPtr, 整数 AnsLength, 整数 debug)
{
  整数 fd, res = -1;
  无符号 短整型 ans_length;
  联合体 {短整型 len; u_int8_t buf[大小(短整型)];} len_buf;

  DPRINTF(debug, "retrying with TCP\n");

  /* Create a tcp socket */
  如果 ((fd = cygwin_socket(AF_INET, SOCK_STREAM, IPPROTO_TCP)) < 0) {
    DPRINTF(debug, "socket(TCP): %s\n", strerror(errno));
    返回 -1;
  }

  如果 (cygwin_connect(fd, (结构体 sockaddr *)  CliAddr, 大小(* CliAddr)) < 0) {
    DPRINTF(debug, "connect(TCP): %s\n", strerror(errno));
    跳转 done;
  }

  /* Send the length then the message */
  len_buf.len = htons(MsgLength);
  如果 (write(fd, len_buf.buf, 大小(len_buf)) != 大小(len_buf)
      || write(fd, MsgPtr, MsgLength) != MsgLength) {
    DPRINTF(debug, "write(TCP): %s\n", strerror(errno));
    跳转 done;
  }

  /* Read the answer length */
  如果 (get_tcp_buf(fd, len_buf.buf, 大小(len_buf), debug))
    跳转 done;
  ans_length = ntohs(len_buf.len);

  /* Read the answer */
  如果 (get_tcp_buf(fd, AnsPtr, MIN(ans_length, AnsLength), debug))
    跳转 done;
  res = ans_length;

 done:
  close (fd);
  返回 res;
}

/*****************************************************************
 **
 res_send
 Assumes that the message is a query starting with a short id.
 Handles retransmissions until that id is received.

*****************************************************************/
整数 res_nsend( res_state statp, 常量 无符号 字符 * MsgPtr,
	       整数 MsgLength, 无符号 字符 * AnsPtr, 整数 AnsLength)
{
  /* Current server, shared by all tasks */
  静态 易变 无符号 整数 SServ = 0XFFFFFFFF;
  整数 tcp;
  常量 整数 debug = statp->options & RES_DEBUG;

  fd_set fdset_read;
  整数 rslt, addrLen, transNum, wServ;
  结构体 sockaddr_in mySockAddr, dnsSockAddr;
  结构体 timeval timeOut;

  statp->res_h_errno = NETDB_SUCCESS;
  如果 (((statp->options & RES_INIT) == 0) && (res_ninit(statp) != 0))
    返回 -1;

  /* If a hook exists to a native implementation, use it */
  如果 (statp->os_query) {
    整数 len;
    短整型 整数 Class, Type;
    字符 DomName[MAXDNAME];
    无符号 字符 * ptr = (无符号 字符 *) MsgPtr + HFIXEDSZ;
    len = dn_expand(MsgPtr, MsgPtr + MsgLength, ptr, DomName, 大小(DomName));
    如果 (len > 0) {
      ptr += len;
      GETSHORT(Type, ptr);
      GETSHORT(Class, ptr);
      如果 (AnsLength >= 2)
          memcpy(AnsPtr, MsgPtr, 2);
      返回 ((os_query_t *) statp->os_query)(statp, DomName, Class, Type, AnsPtr, AnsLength);
    }
    否则 {
      /* dn_expand sets errno */
      statp->res_h_errno = NETDB_INTERNAL;
      返回 -1;
    }
  }

  /* Close the socket if it had been opened before a fork.
     Reuse of pid's cannot hurt */
  如果 ((statp->sockfd != -1) && ((pid_t) statp->mypid != getpid())) {
    res_nclose(statp);
  }

  /* Open a socket for this process */
  如果 (statp->sockfd == -1) {
    /* Create a non-blocking, close on exec socket and bind it (to any port) */
    statp->sockfd = open_sock(& mySockAddr, debug);
    如果 (statp->sockfd  < 0 ) {
      statp->res_h_errno = NETDB_INTERNAL;
      返回 -1;
    }
    statp->mypid = getpid();
    如果 (SServ == 0XFFFFFFFF) /* Pseudo random */
      SServ =  statp->id % statp->nscount;
  }

  transNum = 0;
  当 ( transNum++ < statp->retry) {
    如果 ((wServ = SServ + 1) >= statp->nscount)
      wServ = 0;
    SServ = wServ;

    /* There exists attacks on DNS where many wrong answers with guessed id's and
       spoofed source address and port are generated at about the time when the
       program is tricked into resolving a name.
       This routine runs through the retry loop for each incorrect answer.
       It is thus extremely likely that such attacks will cause a TRY_AGAIN return,
       probably causing the calling program to retry after a delay.

       Note that valid late or duplicate answers to a previous questions also cause
       a retry, although this is minimized by flushing the socket before sending the
       new question.
    */

    /* Flush duplicate or late answers */
    当 ((rslt = cygwin_recvfrom( statp->sockfd, AnsPtr, AnsLength, 0, NULL, NULL)) >= 0) {
      DPRINTF(debug, "Flushed %d bytes\n", rslt);
    }
    DPRINTF(debug && (errno != EWOULDBLOCK),
	    "Unexpected errno for flushing recvfrom: %s", strerror(errno));

    /* Send the message */
    rslt = cygwin_sendto(statp->sockfd, MsgPtr, MsgLength, 0,
			 (结构体 sockaddr *) &statp->nsaddr_list[wServ],
			 大小(结构体 sockaddr_in));
    DPRINTF(debug, "sendto: server %08X:%hu sockfd %d %s\n",
	    ntohl(statp->nsaddr_list[wServ].sin_addr.s_addr),
	    ntohs(statp->nsaddr_list[wServ].sin_port),
	    statp->sockfd, (rslt == MsgLength)?"OK":strerror(errno));
    如果 (rslt != MsgLength) {
      statp->res_h_errno = NETDB_INTERNAL;
      返回 -1;
    };
    /*
      Wait for a reply with select()
    */
    FD_ZERO(&fdset_read);
    FD_SET (statp->sockfd, &fdset_read );
    timeOut.tv_sec = statp->retrans;
    timeOut.tv_usec = 0;
    rslt = cygwin_select(statp->sockfd + 1, &fdset_read, NULL, NULL, &timeOut);
    如果 ( rslt == 0 ) { /* Timeout */
      DPRINTF(statp->options & RES_DEBUG, "timeout for server %08X:%hu sockfd %d\n",
	      ntohl(statp->nsaddr_list[wServ].sin_addr.s_addr),
	      ntohs(statp->nsaddr_list[wServ].sin_port),
	      statp->sockfd);
      继续;
    }
    否则 如果 ((rslt != 1) || (FD_ISSET(statp->sockfd, &fdset_read) == 0)) {
      DPRINTF(debug, "select sockfd %d: %s\n", statp->sockfd, strerror(errno));
      statp->res_h_errno = NETDB_INTERNAL;
      返回 -1;
    }

    addrLen = 大小(dnsSockAddr);
    rslt = cygwin_recvfrom(statp->sockfd, AnsPtr, AnsLength, 0,
			   (结构体 sockaddr *) & dnsSockAddr, & addrLen);
    如果 (rslt <= 0) {
      DPRINTF(debug, "recvfrom sockfd %d: %s\n", statp->sockfd, strerror(errno));
      statp->res_h_errno = NETDB_INTERNAL;
      返回 -1;
    }
    DPRINTF(debug, "recvfrom: %d bytes from %08X:%hu sockfd %d\n", rslt,
            ntohl(dnsSockAddr.sin_addr.s_addr),
            ntohs(dnsSockAddr.sin_port),
            statp->sockfd);
    /*
       Prepare to retry with tcp
    */
    循环 (tcp = 0; tcp < 2; tcp++) {
      /* Check if this is the expected message from the expected server */
      如果 ((memcmp(& dnsSockAddr, & statp->nsaddr_list[wServ],
		  (字符 *) & dnsSockAddr.sin_zero[0] - (字符 *) & dnsSockAddr) == 0)
	  && (rslt >= HFIXEDSZ)
	  && (*MsgPtr == *AnsPtr)     /* Ids match */
	  && (*(MsgPtr + 1) == *(AnsPtr + 1))
	  && ((AnsPtr[2] & QR) != 0)
	  && (AnsPtr[4] == 0)
	  /* We check the question if present.
	     Some servers don't return it on error, in particular
	     when the name in the question is not valid. */
	  && (((AnsPtr[5] == 0)
	       && ((AnsPtr[3] & ERR_MASK) != NOERROR))
	      || ((AnsPtr[5] == 1)
		  && (rslt >= MsgLength)
		  && (memcmp(MsgPtr + HFIXEDSZ, AnsPtr + HFIXEDSZ, MsgLength - HFIXEDSZ) == 0)))) {
	如果 ((AnsPtr[3] & ERR_MASK) == NOERROR) {
	  如果 ((AnsPtr[2] & TC) && (tcp == 0) && !(statp->options & RES_IGNTC)) {
	    /* Truncated. Try TCP */
	    rslt = get_tcp(&statp->nsaddr_list[wServ], MsgPtr, MsgLength,
			   AnsPtr, AnsLength, statp->options & RES_DEBUG);
	    继续 /* Tcp loop */;
	  }
	  否则 如果 ((AnsPtr[6] | AnsPtr[7])!= 0)
	    返回 rslt;
	  否则
	    statp->res_h_errno = NO_DATA;
	}
#if 0
 NETDB_INTERNAL -1 /* see errno */
 NETDB_SUCCESS   0 /* no problem */
 HOST_NOT_FOUND  1 /* Authoritative Answer Host not found */
 TRY_AGAIN       2 /* Non-Authoritive Host not found, or SERVERFAIL */
			 Also seen returned by some servers when the name is too 长整型
 NO_RECOVERY     3 /* Non recoverable errors, FORMERR, REFUSED, NOTIMP */
 NO_DATA         4 /* Valid name, no data record of requested type */
#endif
	否则 {
	  开关 (AnsPtr[3] & ERR_MASK) {
	  /* return HOST_NOT_FOUND even for non-authoritative answers */
	  情况 NXDOMAIN:
	  情况 FORMERR:
	    statp->res_h_errno = HOST_NOT_FOUND;
	    中断;
	  情况 SERVFAIL:
	    statp->res_h_errno = TRY_AGAIN;
	    中断;
	  默认:
	    statp->res_h_errno = NO_RECOVERY;
	  }
	}
	返回 -1;
      }
      否则 {
	DPRINTF(debug, "unexpected answer\n");
	中断;
      }
    } /* TCP */
  }
  DPRINTF(debug, "too many retries\n");
  statp->res_h_errno = TRY_AGAIN;
  返回 -1;
}

整数 res_send( 常量 无符号 字符 * MsgPtr, 整数 MsgLength,
	      无符号 字符 * AnsPtr, 整数 AnsLength)
{
  整数 r = res_nsend(& res, MsgPtr, MsgLength, AnsPtr, AnsLength);
  h_errno = res.res_h_errno;
  返回 r;
}

/*****************************************************************
 *
 res_mkquery

 Return: packet size
	-1 name format is incorrect
*****************************************************************/
整数 res_nmkquery (res_state statp,
		  整数 op, 常量 字符 * dnameptr, 整数 qclass, 整数 qtype,
		  常量 无符号 字符 * dataptr 属性 ((unused)),
		  整数 datalen 属性 ((unused)),
		  常量 无符号 字符 * newrr 属性 ((unused)),
		  无符号 字符 * buf, 整数 buflen)
{
  整数 i, len;
  常量 字符 * ptr;
  无符号 整数 id4;

  如果 (op == QUERY) {
    /* Write the name and verify buffer length */
    len = dn_comp(dnameptr, buf + HFIXEDSZ, buflen - HFIXEDSZ - QFIXEDSZ, NULL, NULL);
    如果 (len < 0) {
      DPRINTF(statp->options & RES_DEBUG,
	      "\"%s\" invalid or buffer too short\n", dnameptr);
      statp->res_h_errno = NETDB_INTERNAL;
      返回 -1;
    }

    /* Fill the header */
    PUTSHORT(statp->id, buf);
    PUTSHORT(RD, buf);
    PUTSHORT(1, buf); /* Number of questions */
    循环 (i = 0; i < 3; i++)
      PUTSHORT(0, buf); /* Number of answers */

    /* Write qtype and qclass */
    buf += len;
    PUTSHORT(qtype, buf);
    PUTSHORT(qclass, buf);

    /* Update id. The current query adds entropy to the next query id */
    循环 (id4 = qtype, i = 0, ptr = dnameptr; *ptr; ptr++, i += 3)
      id4 ^= *ptr << (i & 0xF);
    i = 1 + statp->id % 15; /* Between 1 and 16 */
    /* id dependent rotation, also brings MSW to LSW */
    id4 = (id4 << i) ^ (id4 >> (16 - i)) ^ (id4 >> (32 - i));
    如果 ((短整型) id4)
      statp->id ^= (短整型) id4;
    否则
      statp->id++; /* Force change */

    返回 len + (HFIXEDSZ + QFIXEDSZ); /* packet size */
  }
  否则 { /* Not implemented */
    errno = ENOSYS;
    statp->res_h_errno = NETDB_INTERNAL;
    返回 -1;
  }
}

整数 res_mkquery (整数 op, 常量 字符 * dnameptr, 整数 qclass, 整数 qtype,
		 常量 无符号 字符 * dataptr, 整数 datalen,
		 常量 无符号 字符 * newrr, 无符号 字符 * buf, 整数 buflen)
{
  整数 r = res_nmkquery (& res, op, dnameptr, qclass, qtype,
			dataptr, datalen, newrr, buf, buflen);
  h_errno = res.res_h_errno;
  返回 r;

}

/*****************************************************************
 * res_query()
 *****************************************************************/

整数 res_nquery( res_state statp, 常量 字符 * DomName, 整数 Class, 整数 Type,
		无符号 字符 * AnsPtr, 整数 AnsLength)
{
  u_int8_t packet[PACKETSZ];
  整数 len;

  DPRINTF(statp->options & RES_DEBUG, "query \"%s\" type %d\n", DomName, Type);
  statp->res_h_errno = NETDB_SUCCESS;

  /* If a hook exists to a native implementation, use it */
  如果 (statp->os_query) {
    如果 (AnsLength >= 2)
        memset(AnsPtr, 0/*Id*/, 2);
    返回 ((os_query_t *) statp->os_query)(statp, DomName, Class, Type, AnsPtr, AnsLength);
  }

  如果 ((len = res_nmkquery (statp, QUERY, DomName, Class, Type,
			   0, 0, 0, packet, PACKETSZ)) < 0)
    返回 -1;
  返回 res_nsend( statp, packet, len, AnsPtr, AnsLength);
}

整数 res_query( 常量 字符 * DomName, 整数 Class, 整数 Type, 无符号 字符 * AnsPtr, 整数 AnsLength)
{
  整数 r = res_nquery(& res, DomName, Class, Type, AnsPtr, AnsLength);
  h_errno = res.res_h_errno;
  返回 r;
}

/*****************************************************************
 * res_querydomain()
 *****************************************************************/
整数 res_nquerydomain( res_state statp, 常量 字符 * Name, 常量 字符 * DomName,
		      整数 Class, 整数 Type, 无符号 字符 * AnsPtr, 整数 AnsLength)
{
  字符 fqdn[MAXDNAME], *ptr;
  size_t nlen;

  DPRINTF(statp->options & RES_DEBUG, "querydomain \"%s\"  \"%s\" type %d\n",
	  Name, DomName, Type);

  如果 (!DomName)
    ptr = (字符 *) Name;
  否则 如果 ((nlen = strlen(Name)) >= 大小(fqdn) - 1)
    跳转 error;
  否则 {
    strcpy(fqdn, Name);
    ptr = &fqdn[nlen];
    如果 (nlen && *(ptr - 1) != '.')
      *ptr++ = '.';
    fqdn[大小(fqdn) - 1] = 0;
    strncpy(ptr, DomName, 大小(fqdn) - (ptr - fqdn));
    如果 (fqdn[大小(fqdn) - 1])
      跳转 error;
    ptr = fqdn;
  }
  返回 res_nquery(statp, ptr, Class, Type, AnsPtr, AnsLength);

 error:
  DPRINTF(statp->options & RES_DEBUG, "querydomain: name too long\n");
  errno = EINVAL;
  statp->res_h_errno = NETDB_INTERNAL;;
  返回 -1;
}

整数 res_querydomain( 常量 字符 * Name, 常量 字符 * DomName, 整数 Class,
		     整数 Type, 无符号 字符 * AnsPtr, 整数 AnsLength)
{
  整数 r = res_nquerydomain(& res, Name, DomName, Class, Type, AnsPtr,
			   AnsLength);
  h_errno = res.res_h_errno;
  返回 r;
}

/*****************************************************************
 *
 res_search()

 *****************************************************************/

整数 res_nsearch( res_state statp, 常量 字符 * DomName, 整数 Class, 整数 Type,
		 无符号 字符 * AnsPtr, 整数 AnsLength)
{
  整数 len, stat, i;
  字符 fullDomName[MAXDNAME], *ptr, *sptr;

  DPRINTF(statp->options & RES_DEBUG, "search \"%s\" type %d\n", DomName, Type);

  如果 (((statp->options & RES_INIT) == 0) && (res_ninit(statp) != 0))
    返回 -1;

  stat = res_nquery( statp, DomName, Class, Type, AnsPtr, AnsLength);

  /* Check if will skip search */
  如果 (statp->res_h_errno != HOST_NOT_FOUND               /* Success or hard failure */
      || ((ptr = strrchr(DomName, '.')) && (!*(ptr+1)))  /* Final dot */
      || (((statp->options & RES_DNSRCH) == 0)           /* Or no search */
	  && ((ptr != NULL)                              /*  And some dot */
	      || ((statp->options & RES_DEFNAMES) == 0)))/*    or no def domain */
      || (!(sptr = statp->dnsrch[0])))
    返回 stat;

  len = strlen(DomName);
  如果 (len >= MAXDNAME - 1) /* Space for next dot */
    跳转 error;
  strcpy(fullDomName, DomName);
  fullDomName[len++] = '.';
  fullDomName[MAXDNAME - 1] = 0; /* Overflow indicator */
  i = 0;
  做 {
    strncpy(fullDomName + len, sptr, MAXDNAME - len);
    如果 (fullDomName[MAXDNAME - 1])
      跳转 error;
    stat = res_nquery(statp, fullDomName, Class, Type, AnsPtr, AnsLength);
  } 当 ((sptr = statp->dnsrch[++i]) != NULL
	   && statp->res_h_errno == HOST_NOT_FOUND
	   && (statp->options & RES_DNSRCH) != 0);

  /* Return last stat */
  返回 stat;

 error:
  DPRINTF(statp->options & RES_DEBUG, "name too long during search\n");
  errno = EINVAL;
  statp->res_h_errno = NETDB_INTERNAL;
  返回 -1;
}

整数 res_search( 常量 字符 * DomName, 整数 Class, 整数 Type,
		无符号 字符 * AnsPtr, 整数 AnsLength)
{
  整数 r = res_nsearch(& res, DomName, Class, Type, AnsPtr, AnsLength);
  h_errno = res.res_h_errno;
  返回 r;
}

/*****************************************************************
 * dn_expand
 *****************************************************************/

整数 dn_expand(常量 无符号 字符 *msg, 常量 无符号 字符 *eomorig,
	      常量 无符号 字符 *comp_dn, 字符 *exp_dn, 整数 length)
{
  无符号 整数 len, complen = 0;
  常量 无符号 字符 *comp_dn_orig = comp_dn;

  如果 (comp_dn >= eomorig)
    跳转 expand_fail;
  如果 ((len = *comp_dn++) == 0)       /* Weird case */
    exp_dn++;
  否则 做 {
    如果 (len <= MAXLABEL) {
      如果 ((length -= (len + 1)) >= 0 /* Need space for final . */
	  && comp_dn + len <= eomorig) {
	做 { *exp_dn++ = *comp_dn++; } 当 (--len != 0);
	*exp_dn++ = '.';
      }
      否则
	跳转 expand_fail;
    }
    否则 如果 (len >= (128+64)) {
      如果 (!complen)   /* Still in the original field? */
	complen = (comp_dn - comp_dn_orig) + 1;
      comp_dn = msg + (((len & ~(128+64)) << 8) + *comp_dn);
      如果 (comp_dn >= eomorig)
	跳转 expand_fail;
    }
    否则
      跳转 expand_fail;
  } 当 ((len = *comp_dn++) != 0);
  /* Replace last . with a 0 */
  *(--exp_dn) = 0;
  如果 (!complen)
    complen = comp_dn - comp_dn_orig;
/*  fprintf(stderr, "dn_expand %s\n", exp_start); */
  返回 complen;

expand_fail:
  errno = EINVAL;
  返回 -1;
}

/*****************************************************************
 *
 dn_comp

 Return -1 in case of overflow, but still fill buffer correctly.
 We do not check the alphabet of the host names
 nor the length of the compressed name and we
 preserve the letter cases.

 *****************************************************************/
整数 dn_comp(常量 字符 * exp_dn, 无符号 字符 * comp_dn, 整数 length,
	    无符号 字符 ** dnptrs, 无符号 字符 ** lastdnptr)
{
  无符号 字符 *cptr = comp_dn, *dptr, *lptr, *rptr;
  无符号 整数 i, len;
  无符号 字符 * 常量 eptr = comp_dn + length - 1; /* Last valid */

  errno = EINVAL;

  如果 (*exp_dn == '.' && !*(exp_dn + 1))
    exp_dn++;
  当 (1) {
    如果 (*exp_dn == '.' || cptr > eptr)
      返回 -1;
    如果 (*exp_dn == 0) {
      *cptr++ = 0;
      中断;
    }
    /* Try to compress */
    如果 (dnptrs) {
      循环 (i = 1; dnptrs[i]; i++) {
	dptr = dnptrs[i];
	如果 (dptr >= comp_dn) /* Handle name.name */
	  继续;
	rptr = (无符号 字符 *) exp_dn;
	len = *dptr++;
	当 (1) {
	  做 {
	    如果 (*dptr++ != *rptr++)
	      跳转 next_dn;
	  } 当 (--len);
	  len = *dptr++;
	  如果 (len == 0) { /* last label */
	    如果 (!*rptr || (*rptr == '.' && !*(rptr + 1))) { /* Full match */
	      len = (dnptrs[i] - dnptrs[0]) | 0xC000;
	      /* Write pointer */
	      *cptr++ = len >> 8;
	      如果 (cptr > eptr)
		返回 -1;
	      *cptr++ = len;
	      跳转 done;
	    }
	    跳转 next_dn;
	  }
	  如果 (*rptr++ != '.')
	    跳转 next_dn;
	  如果 (len >= 128 + 64) {
	    dptr = dnptrs[0] + ((len - 128 - 64) << 8) + *dptr;
	    len = *dptr++;
	  }
	}
      next_dn: ;
      }
      /* Record label if asked and if space is available and if not too far off */
      如果 (lastdnptr && (lastdnptr != &dnptrs[i]) && (cptr - dnptrs[0]) < 0xC000) {
	dnptrs[i] = cptr;
	dnptrs[i+1] = NULL;
      }
    }
    /* Write label */
    lptr = cptr++; /* Length byte */
    rptr = (无符号 字符 *) exp_dn;
    做 {
      如果 (cptr <= eptr)
	*cptr++ = *rptr;
    } 当 ((*++rptr != '.') && (*rptr != 0));
    len = rptr - (无符号 字符 *) exp_dn;
    如果 (len > MAXLABEL)
      返回 -1;
    *lptr = len;
    exp_dn = (字符 *) rptr;
    如果 (*exp_dn != 0)
      exp_dn++; /* Skip over . */
  }
 done:
  返回 cptr - comp_dn;
}

/*****************************************************************
 * dn_skipname

 Measures the compressed domain name length and returns it.
 *****************************************************************/
整数 dn_skipname(常量 无符号 字符 *comp_dn, 常量 无符号 字符 *eom)
{
  整数 len;
  常量 无符号 字符 *comp_dn_orig = comp_dn;

  做 {
    len = *comp_dn++;
    如果 (len >= (128 + 64)) {
      comp_dn++;
      中断;
    }
    如果 (len > MAXLABEL ||
	(comp_dn += len) > eom)
      返回 -1;
  } 当 (len != 0);

  返回 comp_dn - comp_dn_orig;
}

/*****************************************************************
 * dn_length1    For internal use

 Return length of uncompressed name incl final 0.
 *****************************************************************/

整数 dn_length1(常量 无符号 字符 *msg, 常量 无符号 字符 *eomorig,
	       常量 无符号 字符 *comp_dn)
{
  无符号 整数 len, length = 0;

  errno = EINVAL;
  如果 (comp_dn >= eomorig)
    跳转 expand_fail;
  否则 当 ((len = *comp_dn++) != 0) {
    如果 (len <= MAXLABEL) {
      如果 ((comp_dn += len) <= eomorig)
	length += len + 1;
      否则
	跳转 expand_fail;
    }
    否则 如果 (len >= (128+64)) {
      comp_dn = msg + (((len & ~(128+64)) << 8) + *comp_dn);
      如果 (comp_dn >= eomorig)
	跳转 expand_fail;
    }
    否则
      跳转 expand_fail;
  }
  返回 length;

expand_fail:
  返回 -1;
}
