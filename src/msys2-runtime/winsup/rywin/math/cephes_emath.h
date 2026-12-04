/**
 * This file has no copyright assigned and is placed in the Public Domain.
 * This file is part of the mingw-w64 runtime package.
 * No warranty is given; refer to the file DISCLAIMER.PD within this package.
 */
#ifndef _CEPHES_EMATH_H
#define _CEPHES_EMATH_H

/**
 * This is a workaround for a gcc bug
 */
#define __restrict__

/* This file is extracted from S L Moshier's  ioldoubl.c,
 * modified for use in MinGW
 *
 * Extended precision arithmetic functions for long double I/O.
 * This program has been placed in the public domain.
 */


/*
 * Revision history:
 *
 *  5 Jan 84	PDP-11 assembly language version
 *  6 Dec 86	C language version
 * 30 Aug 88	100 digit version, improved rounding
 * 15 May 92    80-bit long double support
 *
 * Author:  S. L. Moshier.
 *
 * 6 Oct 02	Modified for MinGW by inlining utility routines,
 *		removing global variables, and splitting out strtold
 *		from _IO_ldtoa and _IO_ldtostr.
 *
 *		Danny Smith <dannysmith@users.sourceforge.net>
 *
 */


/*							ieee.c
 *
 *    Extended precision IEEE binary floating point arithmetic routines
 *
 * Numbers are stored in C language as arrays of 16-bit unsigned
 * short integers.  The arguments of the routines are pointers to
 * the arrays.
 *
 *
 * External e type data structure, simulates Intel 8087 chip
 * temporary real format but possibly with a larger significand:
 *
 *	NE-1 significand words	(least significant word first,
 *				 most significant bit is normally set)
 *	exponent		(value = EXONE for 1.0,
 *				top bit is the sign)
 *
 *
 * Internal data structure of a number (a "word" is 16 bits):
 *
 * ei[0]	sign word	(0 for positive, 0xffff for negative)
 * ei[1]	biased __exponent	(value = EXONE for the number 1.0)
 * ei[2]	high guard word	(always zero after normalization)
 * ei[3]
 * to ei[NI-2]	significand	(NI-4 significand words,
 *				 most significant word first,
 *				 most significant bit is set)
 * ei[NI-1]	low guard word	(0x8000 bit is rounding place)
 *
 *
 *
 *		Routines for external format numbers
 *
 *	__asctoe64( string, &d )	ASCII string to long double
 *	__asctoeg( string, e, prec )	ASCII string to specified precision
 *	__e64toe( &d, e )		IEEE long double precision to e type
 *	__eadd( a, b, c )		c = b + a
 *	__eclear(e)			e = 0
 *	__ecmp (a, b)			Returns 1 if a > b, 0 if a == b,
 *					-1 if a < b, -2 if either a or b is a NaN.
 *	__ediv( a, b, c )		c = b / a
 *	__efloor( a, b )		truncate to integer, toward -infinity
 *	__efrexp( a, exp, s )		extract exponent and significand
 *	__eifrac( e, &l, frac )	e to long integer and e type fraction
 *	__euifrac( e, &l, frac )	e to unsigned long integer and e type fraction
 *	__einfin( e )			set e to infinity, leaving its sign alone
 *	__eldexp( a, n, b )		multiply by 2**n
 *	__emov( a, b )			b = a
 *	__emul( a, b, c )		c = b * a
 *	__eneg(e)			e = -e
 *	__eround( a, b )		b = nearest integer value to a
 *	__esub( a, b, c )		c = b - a
 *	__e24toasc( &f, str, n )	single to ASCII string, n digits after decimal
 *	__e53toasc( &d, str, n )	double to ASCII string, n digits after decimal
 *	__e64toasc( &d, str, n )	long double to ASCII string
 *	__etoasc( e, str, n )		e to ASCII string, n digits after decimal
 *	__etoe24( e, &f )		convert e type to IEEE single precision
 *	__etoe53( e, &d )		convert e type to IEEE double precision
 *	__etoe64( e, &d )		convert e type to IEEE long double precision
 *	__eisneg( e )			1 if sign bit of e != 0, else 0
 *	__eisinf( e )			1 if e has maximum exponent (non-IEEE)
 *					or is infinite (IEEE)
 *	__eisnan( e )			1 if e is a NaN
 *	__esqrt( a, b )			b = square root of a
 *
 *
 *		Routines for internal format numbers
 *
 *	__eaddm( ai, bi )		add significands, bi = bi + ai
 *	__ecleaz(ei)		ei = 0
 *	__ecleazs(ei)		set ei = 0 but leave its sign alone
 *	__ecmpm( ai, bi )		compare significands, return 1, 0, or -1
 *	__edivm( ai, bi )		divide  significands, bi = bi / ai
 *	__emdnorm(ai,l,s,exp)	normalize and round off
 *	__emovi( a, ai )		convert external a to internal ai
 *	__emovo( ai, a )		convert internal ai to external a
 *	__emovz( ai, bi )		bi = ai, low guard word of bi = 0
 *	__emulm( ai, bi )		multiply significands, bi = bi * ai
 *	__enormlz(ei)		left-justify the significand
 *	__eshdn1( ai )		shift significand and guards down 1 bit
 *	__eshdn8( ai )		shift down 8 bits
 *	__eshdn6( ai )		shift down 16 bits
 *	__eshift( ai, n )		shift ai n bits up (or down if n < 0)
 *	__eshup1( ai )		shift significand and guards up 1 bit
 *	__eshup8( ai )		shift up 8 bits
 *	__eshup6( ai )		shift up 16 bits
 *	__esubm( ai, bi )		subtract significands, bi = bi - ai
 *
 *
 * The result is always normalized and rounded to NI-4 word precision
 * after each arithmetic operation.
 *
 * Exception flags are NOT fully supported.
 *
 * Define INFINITY in mconf.h for support of infinity; otherwise a
 * saturation arithmetic is implemented.
 *
 * Define NANS for support of Not-a-Number items; otherwise the
 * arithmetic will never produce a NaN output, and might be confused
 * by a NaN input.
 * If NaN's are supported, the output of ecmp(a,b) is -2 if
 * either a or b is a NaN. This means asking if(ecmp(a,b) < 0)
 * may not be legitimate. Use if(ecmp(a,b) == -1) for less-than
 * if in doubt.
 * Signaling NaN's are NOT supported; they are treated the same
 * as quiet NaN's.
 *
 * Denormals are always supported here where appropriate (e.g., not
 * for conversion to DEC numbers).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <math.h>
#include <locale.h>
#include <ctype.h>

#undef alloca
#define alloca __builtin_alloca

/* Don't build non-ANSI _IO_ldtoa.  It is not thread safe. */
#ifndef USE_LDTOA
#define USE_LDTOA 0
#endif


 /* Number of 16 bit words in external x type format */
#define NE 6

 /* Number of 16 bit words in internal format */
#define NI (NE+3)

 /* Array offset to exponent */
#define E 1

 /* Array offset to high guard word */
#define M 2

 /* Number of bits of precision */
#define NBITS ((NI-4)*16)

 /* Maximum number of decimal digits in ASCII conversion
  * = NBITS*log10(2)
  */
#define NDEC (NBITS*8/27)

 /* The exponent of 1.0 */
#define EXONE (0x3fff)


#define  mtherr(x,y)


外部 长整型 双精度 strtold (常量 字符 * __restrict__ s, 字符 ** __restrict__ se);
外部 整数 __asctoe64(常量 字符 * __restrict__ ss,
		      短整型 无符号 整数 * __restrict__ y);
外部 空 __emul(常量 短整型 无符号 整数 *  a,
		   常量 短整型 无符号 整数 *  b,
		   短整型 无符号 整数 * c);
外部 整数 __ecmp(常量 短整型 无符号 整数 * __restrict__ a,
		  常量 短整型 无符号 整数 *  __restrict__ b);
外部 整数 __enormlz(短整型 无符号 整数 *x);
外部 整数 __eshift(短整型 无符号 整数 *x, 整数 sc);
外部 空 __eaddm(常量 短整型 无符号 整数  *  __restrict__  x,
		    短整型 无符号 整数 *  __restrict__  y);
外部 空 __esubm(常量 短整型 无符号 整数 * __restrict__  x,
		    短整型 无符号 整数 *  __restrict__ y);
外部 空 __emdnorm(短整型 无符号 整数 *s, 整数 lost, 整数 subflg,
		      整数 exp, 整数 rcntrl, 常量 整数 rndprc);
外部 空 __toe64(短整型 无符号 整数 *  __restrict__  a,
		    短整型 无符号 整数 *  __restrict__  b);
外部 整数 __edivm(短整型 无符号 整数 *  __restrict__  den,
		   短整型 无符号 整数 * __restrict__  num);
外部 整数 __emulm(常量 短整型 无符号 整数 *  __restrict__ a,
		   短整型 无符号 整数 *  __restrict__ b);
外部 空 __emovi(常量 短整型 无符号 整数 * __restrict__ a,
		    短整型 无符号 整数 * __restrict__ b);
外部 空 __emovo(常量 短整型 无符号 整数 * __restrict__ a,
		    短整型 无符号 整数 * __restrict__ b);

#if USE_LDTOA

外部 字符 * _IO_ldtoa(长整型 双精度, 整数, 整数, 整数 *, 整数 *, 字符 **);
外部 空 _IO_ldtostr(长整型 双精度 *x, 字符 *string, 整数 ndigs,
			整数 flags, 字符 fmt);

外部 空 __eiremain(短整型 无符号 整数 * __restrict__ den,
		       短整型 无符号 整数 *__restrict__ num,
		       短整型 无符号 整数 *__restrict__ equot);
外部 空 __efloor(短整型 无符号 整数 *x, 短整型 无符号 整数 *y);
外部 空 __eadd1(常量 短整型 无符号 整数 * __restrict__ a,
		    常量 短整型 无符号 整数 * __restrict__ b,
		    短整型 无符号 整数 * __restrict__ c,
		    整数 subflg);
外部 空 __esub(常量 短整型 无符号 整数 *a, 常量 短整型 无符号 整数 *b,
		   短整型 无符号 整数 *c);
外部 空 __ediv(常量 短整型 无符号 整数 *a, 常量 短整型 无符号 整数 *b,
		   短整型 无符号 整数 *c);
外部 空 __e64toe(短整型 无符号 整数 *pe, 短整型 无符号 整数 *y);


#endif

静态  __inline__ 整数 __eisneg(常量 短整型 无符号 整数 *x);
静态  __inline__ 整数 __eisinf(常量 短整型 无符号 整数 *x);
静态 __inline__ 整数 __eisnan(常量 短整型 无符号 整数 *x);
静态 __inline__ 整数 __eiszero(常量 短整型 无符号 整数 *a);
静态 __inline__ 空 __emovz(寄存器 常量 短整型 无符号 整数 * __restrict__ a,
			       寄存器 短整型 无符号 整数 * __restrict__ b);
静态 __inline__ 空 __eclear(寄存器 短整型 无符号 整数 *x);
静态 __inline__ 空 __ecleaz(寄存器 短整型 无符号 整数 *xi);
静态 __inline__ 空 __ecleazs(寄存器 短整型 无符号 整数 *xi);
静态  __inline__ 整数 __eiisinf(常量 短整型 无符号 整数 *x);
静态 __inline__ 整数 __eiisnan(常量 短整型 无符号 整数 *x);
静态 __inline__ 整数 __eiiszero(常量 短整型 无符号 整数 *x);
静态 __inline__ 空 __enan_64(短整型 无符号 整数 *nanptr);
静态 __inline__ 空 __enan_NBITS (短整型 无符号 整数 *nanptr);
静态 __inline__ 空 __enan_NI16 (短整型 无符号 整数 *nanptr);
静态 __inline__ 空 __einfin(寄存器 短整型 无符号 整数 *x);
静态 __inline__ 空 __eneg(短整型 无符号 整数 *x);
静态 __inline__ 空 __eshup1(寄存器 短整型 无符号 整数 *x);
静态 __inline__ 空 __eshup8(寄存器 短整型 无符号 整数 *x);
静态 __inline__ 空 __eshup6(寄存器 短整型 无符号 整数 *x);
静态 __inline__ 空 __eshdn1(寄存器 短整型 无符号 整数 *x);
静态 __inline__ 空 __eshdn8(寄存器 短整型 无符号 整数 *x);
静态 __inline__ 空 __eshdn6(寄存器 短整型 无符号 整数 *x);



/* Intel IEEE, low order words come first:
 */
#define IBMPC 1

/* Define 1 for ANSI C atan2() function
 * See atan.c and clog.c.
 */
#define ANSIC 1

/*define VOLATILE volatile*/
#define VOLATILE

/* For 12-byte long doubles on an i386, pad a 16-bit short 0
 * to the end of real constants initialized by integer arrays.
 *
 * #define XPD 0,
 *
 * Otherwise, the type is 10 bytes long and XPD should be
 * defined blank.
 *
 * #define XPD
 */
#define XPD 0,
/* #define XPD */
#define NANS

/* NaN's require infinity support. */
#ifdef NANS
#ifndef INFINITY
#define INFINITY
#endif
#endif

/* This handles 64-bit long ints. */
#define LONGBITS (8 * sizeof(long))


#define NTEN 12
#define MAXP 4096

/*
; Clear out entire external format number.
;
; unsigned short x[];
; eclear( x );
*/

静态 __inline__ 空 __eclear(寄存器 短整型 无符号 整数 *x)
{
	memset(x, 0, NE * 大小(无符号 短整型));
}


/* Move external format number from a to b.
 *
 * emov( a, b );
 */

静态 __inline__ 空 __emov(寄存器 常量 短整型 无符号 整数 * __restrict__ a,
			      寄存器 短整型 无符号 整数 * __restrict__ b)
{
	memcpy(b, a, NE * 大小(无符号 短整型));
}


/*
;	Negate external format number
;
;	unsigned short x[NE];
;	eneg( x );
*/

静态 __inline__ 空 __eneg(短整型 无符号 整数 *x)
{
#ifdef NANS
	如果 (__eisnan(x))
		返回;
#endif
	x[NE-1] ^= 0x8000; /* Toggle the sign bit */
}


/* Return 1 if external format number is negative,
 * else return zero.
 */
静态 __inline__ 整数 __eisneg(常量 短整型 无符号 整数 *x)
{
#ifdef NANS
	如果 (__eisnan(x))
		返回 (0);
#endif
	如果 (x[NE-1] & 0x8000)
		返回 (1);
	否则
		返回 (0);
}


/* Return 1 if external format number has maximum possible exponent,
 * else return zero.
 */
静态 __inline__ 整数 __eisinf(常量 短整型 无符号 整数 *x)
{
	如果 ((x[NE - 1] & 0x7fff) == 0x7fff)
	{
#ifdef NANS
		如果 (__eisnan(x))
			返回 (0);
#endif
		返回 (1);
	}
	否则
		返回 (0);
}

/* Check if e-type number is not a number.
 */
静态 __inline__ 整数 __eisnan(常量 短整型 无符号 整数 *x)
{
#ifdef NANS
	整数 i;
	/* NaN has maximum __exponent */
	如果 ((x[NE - 1] & 0x7fff) == 0x7fff)
		/* ... and non-zero significand field. */
		循环 (i = 0; i < NE - 1; i++)
		{
			如果 (*x++ != 0)
				返回 (1);
		}
#endif
	返回 (0);
}

/*
; Fill __entire number, including __exponent and significand, with
; largest possible number.  These programs implement a saturation
; value that is an ordinary, legal number.  A special value
; "infinity" may also be implemented; this would require tests
; for that value and implementation of special rules for arithmetic
; operations involving inifinity.
*/

静态 __inline__ 空 __einfin(寄存器 短整型 无符号 整数 *x)
{
	寄存器 整数 i;
#ifdef INFINITY
	循环 (i = 0; i < NE - 1; i++)
		*x++ = 0;
	*x |= 32767;
#else
	循环 (i = 0; i < NE - 1; i++)
		*x++ = 0xffff;
	*x |= 32766;
	*(x - 5) = 0;
#endif
}

/* Clear out internal format number.
 */

静态 __inline__ 空 __ecleaz(寄存器 短整型 无符号 整数 *xi)
{
	memset(xi, 0, NI * 大小(无符号 短整型));
}

/* same, but don't touch the sign. */

静态 __inline__ 空 __ecleazs(寄存器 短整型 无符号 整数 *xi)
{
	++xi;
	memset(xi, 0, (NI-1) * 大小(无符号 短整型));
}

/* Move internal format number from a to b.
 */
静态 __inline__ 空 __emovz(寄存器 常量 短整型 无符号 整数 * __restrict__ a,
			       寄存器 短整型 无符号 整数 * __restrict__ b)
{
	memcpy(b, a, (NI-1) * 大小(无符号 短整型));
	b[NI - 1] = 0;
}

/* Return nonzero if internal format number is a NaN.
 */

静态 __inline__ 整数 __eiisnan (常量 短整型 无符号 整数 *x)
{
	整数 i;

	如果 ((x[E] & 0x7fff) == 0x7fff)
	{
		循环 (i = M + 1; i < NI; i++ )
		{
			如果 (x[i] != 0)
				返回 (1);
		}
	}
	返回 (0);
}

/* Return nonzero if external format number is zero. */

静态 __inline__ 整数
__eiszero(常量 短整型 无符号 整数 * a)
{
  联合体 {
    长整型 双精度 ld;
    无符号 短整型 sh[8];
  } av;
  av.ld = 0.0;
  memcpy (av.sh, a, 12);
  如果 (av.ld == 0.0)
    返回 (1);
  返回 (0);
}

/* Return nonzero if internal format number is zero. */

静态 __inline__ 整数
__eiiszero(常量 短整型 无符号 整数 * ai)
{
	整数 i;
	/* skip the sign word */
	循环 (i = 1; i < NI - 1; i++ )
	{
		如果 (ai[i] != 0)
			返回 (0);
	}
	返回 (1);
}


/* Return nonzero if internal format number is infinite. */

静态 __inline__ 整数
__eiisinf (常量 无符号 短整型 *x)
{
#ifdef NANS
	如果 (__eiisnan (x))
		返回 (0);
#endif
	如果 ((x[E] & 0x7fff) == 0x7fff)
		返回 (1);
	返回 (0);
}

/*
;	Compare significands of numbers in internal format.
;	Guard words are included in the comparison.
;
;	unsigned short a[NI], b[NI];
;	cmpm( a, b );
;
;	for the significands:
;	returns	+1 if a > b
;		 0 if a == b
;		-1 if a < b
*/
静态 __inline__ 整数 __ecmpm(寄存器 常量 短整型 无符号 整数 * __restrict__ a,
			      寄存器 常量 短整型 无符号 整数 * __restrict__ b)
{
	整数 i;

	a += M; /* skip up to significand area */
	b += M;
	循环 (i = M; i < NI; i++)
	{
		如果( *a++ != *b++ )
		跳转 difrnt;
	}
	返回(0);

  difrnt:
	如果 ( *(--a) > *(--b) )
		返回 (1);
	否则
		返回 (-1);
}


/*
;	Shift significand down by 1 bit
*/

静态 __inline__ 空 __eshdn1(寄存器 短整型 无符号 整数 *x)
{
	寄存器 无符号 短整型 bits;
	整数 i;

	x += M;	/* point to significand area */

	bits = 0;
	循环 (i = M; i < NI; i++ )
	{
		如果 (*x & 1)
			bits |= 1;
		*x >>= 1;
		如果 (bits & 2)
			*x |= 0x8000;
		bits <<= 1;
		++x;
	}
}

/*
;	Shift significand up by 1 bit
*/

静态 __inline__ 空 __eshup1(寄存器 短整型 无符号 整数 *x)
{
	寄存器 无符号 短整型 bits;
	整数 i;

	x += NI-1;
	bits = 0;

	循环 (i = M; i < NI; i++)
	{
		如果 (*x & 0x8000)
			bits |= 1;
		*x <<= 1;
		如果 (bits & 2)
			*x |= 1;
		bits <<= 1;
		--x;
	}
}


/*
;	Shift significand down by 8 bits
*/

静态 __inline__ 空 __eshdn8(寄存器 短整型 无符号 整数 *x)
{
	寄存器 无符号 短整型 newbyt, oldbyt;
	整数 i;

	x += M;
	oldbyt = 0;
	循环 (i = M; i < NI; i++)
	{
		newbyt = *x << 8;
		*x >>= 8;
		*x |= oldbyt;
		oldbyt = newbyt;
		++x;
	}
}

/*
;	Shift significand up by 8 bits
*/

静态 __inline__ 空 __eshup8(寄存器 短整型 无符号 整数 *x)
{
	整数 i;
	寄存器 无符号 短整型 newbyt, oldbyt;

	x += NI - 1;
	oldbyt = 0;

	循环 (i = M; i < NI; i++)
	{
		newbyt = *x >> 8;
		*x <<= 8;
		*x |= oldbyt;
		oldbyt = newbyt;
		--x;
	}
}

/*
;	Shift significand up by 16 bits
*/

静态 __inline__ 空 __eshup6(寄存器 短整型 无符号 整数 *x)
{
	整数 i;
	寄存器 无符号 短整型 *p;

	p = x + M;
	x += M + 1;

	循环 (i = M; i < NI - 1; i++)
		*p++ = *x++;

	*p = 0;
}

/*
;	Shift significand down by 16 bits
*/

静态 __inline__ 空 __eshdn6(寄存器 短整型 无符号 整数 *x)
{
	整数 i;
	寄存器 无符号 短整型 *p;

	x += NI - 1;
	p = x + 1;

	循环 (i = M; i < NI - 1; i++)
		*(--p) = *(--x);

	*(--p) = 0;
}

/*
;	Add significands
;	x + y replaces y
*/

静态 __inline__ 空 __enan_64(无符号 短整型* nanptr)
{
	整数 i;
	循环 (i = 0; i < 3; i++)
		*nanptr++ = 0;
	*nanptr++ = 0xc000;
	*nanptr++ = 0x7fff;
	*nanptr = 0;
	返回;
}

静态 __inline__ 空 __enan_NBITS(无符号 短整型* nanptr)
{
	整数 i;
	循环 (i = 0; i < NE - 2; i++)
		*nanptr++ = 0;
	*nanptr++ = 0xc000;
	*nanptr = 0x7fff;
	返回;
}

静态 __inline__ 空 __enan_NI16(无符号 短整型* nanptr)
{
	整数 i;
	*nanptr++ = 0;
	*nanptr++ = 0x7fff;
	*nanptr++ = 0;
	*nanptr++ = 0xc000;
	循环 (i = 4; i < NI; i++)
		*nanptr++ = 0;
	返回;
}

#endif /* _CEPHES_EMATH_H */

