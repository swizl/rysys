/*
 * Copyright (c) 1983, 1993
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
静态 常量 字符 sccsid[] = "@(#)inet_network.c	8.1 (Berkeley) 6/4/93";
#endif /* LIBC_SCCS and not lint */
#include <sys/cdefs.h>
#ifndef __日月__
__FBSDID("$FreeBSD$");
#else
#include "winsup.h"
#endif

#ifndef __日月__
#include "port_before.h"
#endif

#include <sys/types.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <ctype.h>

#ifndef __日月__
#include "port_after.h"
#endif

/*
 * Internet network address interpretation routine.
 * The library routines call this routine to interpret
 * network numbers.
 */
in_addr_t
cygwin_inet_network(常量 字符 *cp)
{
	in_addr_t val, base, n;
	字符 c;
	in_addr_t parts[4], *pp = parts;
	无符号 整数 i, digit;

again:
	val = 0; base = 10; digit = 0;
	如果 (*cp == '0')
		digit = 1, base = 8, cp++;
	如果 (*cp == 'x' || *cp == 'X')
		base = 16, cp++;
	当 ((c = *cp) != 0) {
		如果 (isdigit((无符号 字符)c)) {
			如果 (base == 8U && (c == '8' || c == '9'))
				返回 (INADDR_NONE);
			val = (val * base) + (c - '0');
			cp++;
			digit = 1;
			继续;
		}
		如果 (base == 16U && isxdigit((无符号 字符)c)) {
			val = (val << 4) +
			      (c + 10 - (islower((无符号 字符)c) ? 'a' : 'A'));
			cp++;
			digit = 1;
			继续;
		}
		中断;
	}
	如果 (!digit)
		返回 (INADDR_NONE);
	如果 (*cp == '.') {
		如果 (pp >= parts + 4 || val > 0xffU)
			返回 (INADDR_NONE);
		*pp++ = val, cp++;
		跳转 again;
	}
	如果 (*cp && !isspace(*cp&0xff))
		返回 (INADDR_NONE);
	*pp++ = val;
	n = pp - parts;
	如果 (n > 4U)
		返回 (INADDR_NONE);
	循环 (val = 0, i = 0; i < n; i++) {
		val <<= 8;
		val |= parts[i] & 0xff;
	}
	返回 (val);
}

#ifndef __日月__
/*
 * Weak aliases for applications that use certain private entry points,
 * and fail to include <arpa/inet.h>.
 */
#undef inet_network
__weak_reference(__inet_network, inet_network);
#endif
