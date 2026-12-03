/*-
 * Copyright (c) 1983, 1992, 1993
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

#if !defined(lint) && defined(LIBC_SCCS)
静态 字符 rcsid[] = "$OpenBSD: gmon.c,v 1.8 1997/07/23 21:11:27 kstailey Exp $";
#endif

/*
 * This file is taken from Cygwin distribution. Please keep it in sync.
 * The differences should be within __MINGW32__ guard.
 */

#include <fcntl.h>
#include <stdlib.h>
#include <stdio.h>
#ifndef __MINGW32__
#include <unistd.h>
#include <sys/param.h>
#endif
#include <sys/types.h>
#include "gmon.h"
#include "profil.h"

/* XXX needed? */
//extern char *minbrk __asm ("minbrk");

#ifdef _WIN64
#define MINUS_ONE_P (-1LL)
#else
#define MINUS_ONE_P (-1)
#endif

#include <string.h>
#define bzero(ptr,size) memset (ptr, 0, size);

结构体 gmonparam _gmonparam = { GMON_PROF_OFF, NULL, 0, NULL, 0, NULL, 0, 0L,
  0, 0, 0, 0};

静态 整数	s_scale;
/* see profil(2) where this is describe (incorrectly) */
#define		SCALE_1_TO_1	0x10000L

#define ERR(s) write(2, s, sizeof(s))

空	moncontrol __P((整数));

静态 空 *
fake_sbrk(整数 size)
{
    空 *rv = malloc(size);
    如果 (rv)
      返回 rv;
    否则
      返回 (空 *) MINUS_ONE_P;
}

空 monstartup (size_t, size_t);

空
monstartup (size_t lowpc, size_t highpc)
{
	寄存器 size_t o;
	字符 *cp;
	结构体 gmonparam *p = &_gmonparam;

	/*
	 * round lowpc and highpc to multiples of the density we're using
	 * so the rest of the scaling (here and in gprof) stays in ints.
	 */
	p->lowpc = ROUNDDOWN(lowpc, HISTFRACTION * 大小(HISTCOUNTER));
	p->highpc = ROUNDUP(highpc, HISTFRACTION * 大小(HISTCOUNTER));
	p->textsize = p->highpc - p->lowpc;
	p->kcountsize = p->textsize / HISTFRACTION;
	p->hashfraction = HASHFRACTION;
	p->fromssize = p->textsize / p->hashfraction;
	p->tolimit = p->textsize * ARCDENSITY / 100;
	如果 (p->tolimit < MINARCS)
		p->tolimit = MINARCS;
	否则 如果 (p->tolimit > MAXARCS)
		p->tolimit = MAXARCS;
	p->tossize = p->tolimit * 大小(结构体 tostruct);

	cp = fake_sbrk(p->kcountsize + p->fromssize + p->tossize);
	如果 (cp == (字符 *)MINUS_ONE_P) {
		ERR("monstartup: out of memory\n");
		返回;
	}

	/* zero out cp as value will be added there */
	bzero(cp, p->kcountsize + p->fromssize + p->tossize);

	p->tos = (结构体 tostruct *)cp;
	cp += p->tossize;
	p->kcount = (u_int16_t *)cp;
	cp += p->kcountsize;
	p->froms = (u_int16_t *)cp;

	/* XXX minbrk needed? */
	//minbrk = fake_sbrk(0);
	p->tos[0].link = 0;

	o = p->highpc - p->lowpc;
	如果 (p->kcountsize < o) {
#ifndef notdef
		s_scale = ((浮点)p->kcountsize / o ) * SCALE_1_TO_1;
#else /* avoid floating point */
		整数 quot = o / p->kcountsize;

		如果 (quot >= 0x10000)
			s_scale = 1;
		否则 如果 (quot >= 0x100)
			s_scale = 0x10000 / quot;
		否则 如果 (o >= 0x800000)
			s_scale = 0x1000000 / (o / (p->kcountsize >> 8));
		否则
			s_scale = 0x1000000 / ((o << 8) / p->kcountsize);
#endif
	} 否则
		s_scale = SCALE_1_TO_1;

	moncontrol(1);
}

空 _mcleanup (空);
空
_mcleanup(空)
{
	整数 fd;
	整数 hz;
	整数 fromindex;
	整数 endfrom;
	size_t frompc;
	整数 toindex;
	结构体 rawarc rawarc;
	结构体 gmonparam *p = &_gmonparam;
	结构体 gmonhdr gmonhdr, *hdr;
	字符 *filename = (字符 *) "gmon.out";
	字符 *prefix;
#ifdef DEBUG
	整数 log, len;
	字符 dbuf[200];
#endif

	如果 (p->state == GMON_PROF_ERROR)
		ERR("_mcleanup: tos overflow\n");

	hz = PROF_HZ;
	moncontrol(0);

	/* We copy an undocumented glibc feature: customizing the profiler's
	   output file name somewhat, depending on the env var GMON_OUT_PREFIX.
	   if GMON_OUT_PREFIX is unspecified, the file's name is "gmon.out".

	   if GMON_OUT_PREFIX is specified with at least one character, the
	   file's name is computed as "$GMON_OUT_PREFIX.$pid".

	   if GMON_OUT_PREFIX is specified but contains no characters, the
	   file's name is computed as "gmon.out.$pid".  Cygwin-specific.
	*/
	如果 ((prefix = getenv("GMON_OUT_PREFIX")) != NULL) {
		字符 *buf;
		/* Covers positive pid_t values. */
		int32_t divisor = 1000*1000*1000;
		pid_t pid = getpid();
		size_t len = strlen(prefix);

		如果 (len == 0)
			len = strlen(prefix = filename);
		buf = alloca(len + 13);// allow for '.', 10-digit pid, NUL, +1

		memcpy(buf, prefix, len);
		buf[len++] = '.';

		当 (divisor > pid)  // skip leading zeroes
			divisor /= 10;
		做 {                   // convert pid to digits and store 'em
			buf[len++] = (pid / divisor) + '0';
			pid %= divisor;
		} 当 (divisor /= 10);

		buf[len] = '\0';
		filename = buf;
	}

	fd = open(filename, O_CREAT|O_TRUNC|O_WRONLY|O_BINARY, 0666);
	如果 (fd < 0) {
		perror(filename);
		返回;
	}
#ifdef DEBUG
	log = open("gmon.log", O_CREAT|O_TRUNC|O_WRONLY, 0664);
	如果 (log < 0) {
		perror("mcount: gmon.log");
		返回;
	}
	len = sprintf(dbuf, "[mcleanup1] kcount 0x%x ssiz %d\n",
	    p->kcount, p->kcountsize);
	write(log, dbuf, len);
#endif
	hdr = (结构体 gmonhdr *)&gmonhdr;
	bzero(hdr, 大小 *hdr);
	hdr->lpc = p->lowpc;
	hdr->hpc = p->highpc;
	hdr->ncnt = p->kcountsize + 大小(gmonhdr);
	hdr->version = GMONVERSION;
	hdr->profrate = hz;
	write(fd, (字符 *)hdr, 大小 *hdr);
	write(fd, p->kcount, p->kcountsize);
	endfrom = p->fromssize / 大小(*p->froms);
	循环 (fromindex = 0; fromindex < endfrom; fromindex++) {
		如果 (p->froms[fromindex] == 0)
			继续;

		frompc = p->lowpc;
		frompc += fromindex * p->hashfraction * 大小(*p->froms);
		循环 (toindex = p->froms[fromindex]; toindex != 0;
		     toindex = p->tos[toindex].link) {
#ifdef DEBUG
			len = sprintf(dbuf,
			"[mcleanup2] frompc 0x%x selfpc 0x%x count %d\n" ,
				frompc, p->tos[toindex].selfpc,
				p->tos[toindex].count);
			write(log, dbuf, len);
#endif
			rawarc.raw_frompc = frompc;
			rawarc.raw_selfpc = p->tos[toindex].selfpc;
			rawarc.raw_count = p->tos[toindex].count;
			write(fd, &rawarc, 大小 rawarc);
		}
	}
	close(fd);
}

/*
 * Control profiling
 *	profiling is what mcount checks to see if
 *	all the data structures are ready.
 */
空
moncontrol(整数 mode)
{
	结构体 gmonparam *p = &_gmonparam;

	如果 (mode) {
		/* start */
		profil((字符 *)p->kcount, p->kcountsize, p->lowpc,
		    s_scale);
		p->state = GMON_PROF_ON;
	} 否则 {
		/* stop */
		profil((字符 *)0, 0, 0, 0);
		p->state = GMON_PROF_OFF;
	}
}


