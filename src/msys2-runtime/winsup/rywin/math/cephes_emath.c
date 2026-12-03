/**
 * This file has no copyright assigned and is placed in the Public Domain.
 * This file is part of the mingw-w64 runtime package.
 * No warranty is given; refer to the file DISCLAIMER.PD within this package.
 */
#include "cephes_emath.h"

/*
 * The constants are for 64 bit precision.
 */


/* Move in external format number,
 * converting it to internal format.
 */
空 __emovi(常量 短整型 无符号 整数 * __restrict__ a,
	     短整型 无符号 整数 * __restrict__ b)
{
	寄存器 常量 无符号 短整型 *p;
	寄存器 无符号 短整型 *q;
	整数 i;

	q = b;
	p = a + (NE-1);	/* point to last word of external number */
	/* get the sign bit */
	如果 (*p & 0x8000)
		*q++ = 0xffff;
	否则
		*q++ = 0;
	/* get the exponent */
	*q = *p--;
	*q++ &= 0x7fff;	/* delete the sign bit */
#ifdef INFINITY
	如果 ((*(q - 1) & 0x7fff) == 0x7fff)
	{
#ifdef NANS
		如果 (__eisnan(a))
		{
			*q++ = 0;
			循环 (i = 3; i < NI; i++ )
				*q++ = *p--;
			返回;
		}
#endif
		循环 (i = 2; i < NI; i++)
			*q++ = 0;
		返回;
	}
#endif
	/* clear high guard word */
	*q++ = 0;
	/* move in the significand */
	循环 (i = 0; i < NE - 1; i++ )
		*q++ = *p--;
	/* clear low guard word */
	*q = 0;
}


/*
;	Add significands
;	x + y replaces y
*/

空 __eaddm(常量 短整型 无符号 整数 * __restrict__ x,
		  短整型 无符号 整数 * __restrict__ y)
{
	寄存器 无符号 长整型 a;
	整数 i;
	无符号 整数 carry;

	x += NI - 1;
	y += NI - 1;
	carry = 0;
	循环 (i = M; i < NI; i++)
	{
		a = (无符号 长整型)(*x) + (无符号 长整型)(*y) + carry;
		如果 (a & 0x10000)
			carry = 1;
		否则
			carry = 0;
		*y = (无符号 短整型)a;
		--x;
		--y;
	}
}

/*
;	Subtract significands
;	y - x replaces y
*/

空 __esubm(常量 短整型 无符号 整数 * __restrict__ x,
		  短整型 无符号 整数 * __restrict__ y)
{
	无符号 长整型 a;
	整数 i;
	无符号 整数 carry;

	x += NI - 1;
	y += NI - 1;
	carry = 0;
	循环 (i = M; i < NI; i++)
	{
		a = (无符号 长整型)(*y) - (无符号 长整型)(*x) - carry;
		如果 (a & 0x10000)
			carry = 1;
		否则
			carry = 0;
		*y = (无符号 短整型)a;
		--x;
		--y;
	}
}


/* Multiply significand of e-type number b
by 16-bit quantity a, e-type result to c. */

静态 空 __m16m(短整型 无符号 整数 a,
		   短整型 无符号 整数 *  __restrict__ b,
		   短整型 无符号 整数 *  __restrict__ c)
{
	寄存器 无符号 短整型 *pp;
	寄存器 无符号 长整型 carry;
	无符号 短整型 *ps;
	无符号 短整型 p[NI];
	无符号 长整型 aa, m;
	整数 i;

	aa = a;
	pp = &p[NI - 2];
	*pp++ = 0;
	*pp = 0;
	ps = &b[NI - 1];

	循环(i = M + 1; i < NI; i++)
	{
		如果 (*ps == 0)
		{
			--ps;
			--pp;
			*(pp - 1) = 0;
		}
		否则
		{
			m = (无符号 长整型) aa * *ps--;
			carry = (m & 0xffff) + *pp;
			*pp-- = (无符号 短整型)carry;
			carry = (carry >> 16) + (m >> 16) + *pp;
			*pp = (无符号 短整型)carry;
			*(pp - 1) = carry >> 16;
		}
	}
	循环 (i = M; i < NI; i++)
	c[i] = p[i];
}


/* Divide significands. Neither the numerator nor the denominator
is permitted to have its high guard word nonzero.  */

整数 __edivm(短整型 无符号 整数 * __restrict__ den,
		 短整型 无符号 整数 * __restrict__ num)
{
	整数 i;
	寄存器 无符号 短整型 *p;
	无符号 长整型 tnum;
	无符号 短整型 j, tdenm, tquot;
	无符号 短整型 tprod[NI + 1];
	无符号 短整型 equot[NI];

	p = &equot[0];
	*p++ = num[0];
	*p++ = num[1];

	循环 (i = M; i < NI; i++)
	{
		*p++ = 0;
	}
	__eshdn1(num);
	tdenm = den[M + 1];
	循环 (i = M; i < NI; i++)
	{
		/* Find trial quotient digit (the radix is 65536). */
		tnum = (((无符号 长整型) num[M]) << 16) + num[M + 1];

		/* Do not execute the divide instruction if it will overflow. */
		如果 ((tdenm * 0xffffUL) < tnum)
			tquot = 0xffff;
		否则
			tquot = tnum / tdenm;

		/* Prove that the divide worked. */
		/*
		tcheck = (unsigned long)tquot * tdenm;
		if (tnum - tcheck > tdenm)
			tquot = 0xffff;
		*/
		/* Multiply denominator by trial quotient digit. */
		__m16m(tquot, den, tprod);
		/* The quotient digit may have been overestimated. */
		如果 (__ecmpm(tprod, num) > 0)
		{
			tquot -= 1;
			__esubm(den, tprod);
			如果(__ecmpm(tprod, num) > 0)
			{
				tquot -= 1;
				__esubm(den, tprod);
			}
		}
		__esubm(tprod, num);
		equot[i] = tquot;
		__eshup6(num);
	}
	/* test for nonzero remainder after roundoff bit */
	p = &num[M];
	j = 0;
	循环 (i = M; i < NI; i++)
	{
		j |= *p++;
	}
	如果 (j)
		j = 1;

	循环 (i = 0; i < NI; i++)
		num[i] = equot[i];

	返回 ( (整数)j );
}


/* Multiply significands */
整数 __emulm(常量 短整型 无符号 整数 * __restrict__ a,
		 短整型 无符号 整数 * __restrict__ b)
{
	常量 无符号 短整型 *p;
	无符号 短整型 *q;
	无符号 短整型 pprod[NI];
	无符号 短整型 equot[NI];
	无符号 短整型 j;
	整数 i;

	equot[0] = b[0];
	equot[1] = b[1];
	循环 (i = M; i < NI; i++)
		equot[i] = 0;

	j = 0;
	p = &a[NI - 1];
	q = &equot[NI - 1];
	循环 (i = M + 1; i < NI; i++)
	{
		如果 (*p == 0)
		{
			--p;
		}
		否则
		{
			__m16m(*p--, b, pprod);
			__eaddm(pprod, equot);
		}
		j |= *q;
		__eshdn6(equot);
	}

	循环 (i = 0; i < NI; i++)
		b[i] = equot[i];

	/* return flag for lost nonzero bits */
	返回 ( (整数)j );
}


/*
 * Normalize and round off.
 *
 * The internal format number to be rounded is "s".
 * Input "lost" indicates whether the number is exact.
 * This is the so-called sticky bit.
 *
 * Input "subflg" indicates whether the number was obtained
 * by a subtraction operation.  In that case if lost is nonzero
 * then the number is slightly smaller than indicated.
 *
 * Input "expo" is the biased exponent, which may be negative.
 * the exponent field of "s" is ignored but is replaced by
 * "expo" as adjusted by normalization and rounding.
 *
 * Input "rcntrl" is the rounding control.
 *
 * Input "rnprc" is precison control (64 or NBITS).
 */

空 __emdnorm(短整型 无符号 整数 *s, 整数 lost, 整数 subflg, 整数 expo, 整数 rcntrl, 整数 rndprc)
{
	整数 i, j;
	无符号 短整型 r;
	整数 rw = NI-1; /* low guard word */
	整数 re = NI-2;
	常量 无符号 短整型 rmsk = 0xffff;
	常量 无符号 短整型 rmbit = 0x8000;
#if NE == 6
	无符号 短整型 rbit[NI] = {0,0,0,0,0,0,0,1,0};
#else
	无符号 短整型 rbit[NI] = {0,0,0,0,0,0,0,0,0,0,0,1,0};
#endif

	/* Normalize */
	j = __enormlz(s);

	/* a blank significand could mean either zero or infinity. */
#ifndef INFINITY
	如果 (j > NBITS)
	{
		__ecleazs(s);
		返回;
	}
#endif
	expo -= j;
#ifndef INFINITY
	如果 (expo >= 32767)
		跳转 overf;
#else
	如果 ((j > NBITS) && (expo < 32767))
	{
		__ecleazs(s);
		返回;
	}
#endif
	如果 (expo < 0)
	{
		如果 (expo > (-NBITS - 1))
		{
			j = expo;
			i = __eshift(s, j);
			如果 (i)
				lost = 1;
		}
		否则
		{
			__ecleazs(s);
			返回;
		}
	}
	/* Round off, unless told not to by rcntrl. */
	如果 (rcntrl == 0)
		跳转 mdfin;
	如果 (rndprc == 64)
	{
		rw = 7;
		re = 6;
		rbit[NI - 2] = 0;
		rbit[6] = 1;
	}

	/* Shift down 1 temporarily if the data structure has an implied
	 * most significant bit and the number is denormal.
	 * For rndprc = 64 or NBITS, there is no implied bit.
	 * But Intel long double denormals lose one bit of significance even so.
	 */
#if IBMPC
	如果 ((expo <= 0) && (rndprc != NBITS))
#else
	如果 ((expo <= 0) && (rndprc != 64) && (rndprc != NBITS))
#endif
	{
		lost |= s[NI - 1] & 1;
		__eshdn1(s);
	}
	/* Clear out all bits below the rounding bit,
	 * remembering in r if any were nonzero.
	 */
	r = s[rw] & rmsk;
	如果 (rndprc < NBITS)
	{
		i = rw + 1;
		当 (i < NI)
		{
			如果( s[i] )
				r |= 1;
			s[i] = 0;
			++i;
		}
	}
	s[rw] &= (rmsk ^ 0xffff);
	如果 ((r & rmbit) != 0)
	{
		如果 (r == rmbit)
		{
			如果 (lost == 0)
			{ /* round to even */
				如果 ((s[re] & 1) == 0)
					跳转 mddone;
			}
			否则
			{
				如果 (subflg != 0)
					跳转 mddone;
			}
		}
		__eaddm(rbit, s);
	}
mddone:
#if IBMPC
	如果 ((expo <= 0) && (rndprc != NBITS))
#else
	如果 ((expo <= 0) && (rndprc != 64) && (rndprc != NBITS))
#endif
	{
		__eshup1(s);
	}
	如果 (s[2] != 0)
	{ /* overflow on roundoff */
		__eshdn1(s);
		expo += 1;
	}
mdfin:
	s[NI - 1] = 0;
	如果 (expo >= 32767)
	{
#ifndef INFINITY
overf:
#endif
#ifdef INFINITY
		s[1] = 32767;
		循环 (i = 2; i < NI - 1; i++ )
			s[i] = 0;
#else
		s[1] = 32766;
		s[2] = 0;
		循环 (i = M + 1; i < NI - 1; i++)
			s[i] = 0xffff;
		s[NI - 1] = 0;
		如果 ((rndprc < 64) || (rndprc == 113))
			s[rw] &= (rmsk ^ 0xffff);
#endif
		返回;
	}
	如果 (expo < 0)
		s[1] = 0;
	否则
		s[1] = (无符号 短整型)expo;
}


/*
;	Multiply.
;
;	unsigned short a[NE], b[NE], c[NE];
;	emul( a, b, c );	c = b * a
*/
空 __emul(常量 短整型 无符号 整数 *a,
		 常量 短整型 无符号 整数 *b,
		 短整型 无符号 整数 *c)
{
	无符号 短整型 ai[NI], bi[NI];
	整数 i, j;
	长整型 lt, lta, ltb;

#ifdef NANS
	/* NaN times anything is the same NaN. */
	如果 (__eisnan(a))
	{
		__emov(a, c);
		返回;
	}
	如果 (__eisnan(b))
	{
		__emov(b, c);
		返回;
	}
	/* Zero times infinity is a NaN. */
	如果 ((__eisinf(a) && __eiiszero(b))
	 || (__eisinf(b) && __eiiszero(a)))
	{
		mtherr( "emul", DOMAIN);
		__enan_NBITS(c);
		返回;
	}
#endif
/* Infinity times anything else is infinity. */
#ifdef INFINITY
	如果 (__eisinf(a) || __eisinf(b))
	{
		如果 (__eisneg(a) ^ __eisneg(b))
			*(c + (NE-1)) = 0x8000;
		否则
			*(c + (NE-1)) = 0;
		__einfin(c);
		返回;
	}
#endif
	__emovi(a, ai);
	__emovi(b, bi);
	lta = ai[E];
	ltb = bi[E];
	如果 (ai[E] == 0)
	{
		循环 (i = 1; i < NI - 1; i++)
		{
			如果 (ai[i] != 0)
			{
				lta -= __enormlz( ai );
				跳转 mnzer1;
			}
		}
		__eclear(c);
		返回;
	}
mnzer1:

	如果 (bi[E] == 0)
	{
		循环 (i = 1; i < NI - 1; i++)
		{
			如果 (bi[i] != 0)
			{
				ltb -= __enormlz(bi);
				跳转 mnzer2;
			}
		}
		__eclear(c);
		返回;
	}
mnzer2:

	/* Multiply significands */
	j = __emulm(ai, bi);
	/* calculate exponent */
	lt = lta + ltb - (EXONE - 1);
	__emdnorm(bi, j, 0, lt, 64, NBITS);
	/* calculate sign of product */
	如果 (ai[0] == bi[0])
		bi[0] = 0;
	否则
		bi[0] = 0xffff;
	__emovo(bi, c);
}


/* move out internal format to ieee long double */
空 __toe64(短整型 无符号 整数 *a, 短整型 无符号 整数 *b)
{
	寄存器 无符号 短整型 *p, *q;
	无符号 短整型 i;

#ifdef NANS
	如果 (__eiisnan(a))
	{
		__enan_64(b);
		返回;
	}
#endif
#ifdef IBMPC
	/* Shift Intel denormal significand down 1.  */
	如果 (a[E] == 0)
		__eshdn1(a);
#endif
	p = a;
#ifdef MIEEE
	q = b;
#else
	q = b + 4; /* point to output exponent */
#if 1
	/* NOTE: if data type is 96 bits wide, clear the last word here. */
	*(q + 1)= 0;
#endif
#endif

	/* combine sign and exponent */
	i = *p++;
#ifdef MIEEE
	如果 (i)
		*q++ = *p++ | 0x8000;
	否则
		*q++ = *p++;
	*q++ = 0;
#else
	如果 (i)
		*q-- = *p++ | 0x8000;
	否则
		*q-- = *p++;
#endif
	/* skip over guard word */
	++p;
	/* move the significand */
#ifdef MIEEE
	循环 (i = 0; i < 4; i++)
		*q++ = *p++;
#else
#ifdef INFINITY
	如果 (__eiisinf(a))
        {
	/* Intel long double infinity.  */
		*q-- = 0x8000;
		*q-- = 0;
		*q-- = 0;
		*q = 0;
		返回;
	}
#endif
	循环 (i = 0; i < 4; i++)
		*q-- = *p++;
#endif
}


/* Compare two e type numbers.
 *
 * unsigned short a[NE], b[NE];
 * ecmp( a, b );
 *
 *  returns +1 if a > b
 *           0 if a == b
 *          -1 if a < b
 *          -2 if either a or b is a NaN.
 */
整数 __ecmp(常量 短整型 无符号 整数 * __restrict__ a,
		常量 短整型 无符号 整数 *  __restrict__ b)
{
	无符号 短整型 ai[NI], bi[NI];
	寄存器 无符号 短整型 *p, *q;
	寄存器 整数 i;
	整数 msign;

#ifdef NANS
	如果 (__eisnan (a) || __eisnan (b))
		返回 (-2);
#endif
	__emovi(a, ai);
	p = ai;
	__emovi(b, bi);
	q = bi;

	如果 (*p != *q)
	{ /* the signs are different */
		/* -0 equals + 0 */
		循环 (i = 1; i < NI - 1; i++)
		{
			如果 (ai[i] != 0)
				跳转 nzro;
			如果 (bi[i] != 0)
				跳转 nzro;
		}
		返回 (0);
nzro:
		如果 (*p == 0)
			返回 (1);
		否则
			返回 (-1);
	}
	/* both are the same sign */
	如果 (*p == 0)
		msign = 1;
	否则
		msign = -1;
	i = NI - 1;
	做
	{
		如果 (*p++ != *q++)
		{
			跳转 diff;
		}
	}
	当 (--i > 0);

	返回 (0);	/* equality */

diff:
	如果 ( *(--p) > *(--q) )
		返回 (msign);		/* p is bigger */
	否则
		返回 (-msign);	/* p is littler */
}

/*
;	Shift significand
;
;	Shifts significand area up or down by the number of bits
;	given by the variable sc.
*/
整数 __eshift(短整型 无符号 整数 *x, 整数 sc)
{
	无符号 短整型 lost;
	无符号 短整型 *p;

	如果 (sc == 0)
		返回 (0);

	lost = 0;
	p = x + NI - 1;

	如果 (sc < 0)
	{
		sc = -sc;
		当 (sc >= 16)
		{
			lost |= *p;	/* remember lost bits */
			__eshdn6(x);
			sc -= 16;
		}

		当 (sc >= 8)
		{
			lost |= *p & 0xff;
			__eshdn8(x);
			sc -= 8;
		}

		当 (sc > 0)
		{
			lost |= *p & 1;
			__eshdn1(x);
			sc -= 1;
		}
	}
	否则
	{
		当 (sc >= 16)
		{
			__eshup6(x);
			sc -= 16;
		}

		当 (sc >= 8)
		{
			__eshup8(x);
			sc -= 8;
		}

		当 (sc > 0)
		{
			__eshup1(x);
			sc -= 1;
		}
	}
	如果 (lost)
		lost = 1;
	返回 ( (整数)lost );
}


/*
;	normalize
;
; Shift normalizes the significand area pointed to by argument
; shift count (up = positive) is returned.
*/
整数 __enormlz(短整型 无符号 整数 *x)
{
	寄存器 无符号 短整型 *p;
	整数 sc;

	sc = 0;
	p = &x[M];
	如果 (*p != 0)
		跳转 normdn;
	++p;
	如果 (*p & 0x8000)
		返回 (0);	/* already normalized */
	当 (*p == 0)
	{
		__eshup6(x);
		sc += 16;
		/* With guard word, there are NBITS+16 bits available.
		 * return true if all are zero.
		 */
		如果 (sc > NBITS)
			返回 (sc);
	}
	/* see if high byte is zero */
	当 ((*p & 0xff00) == 0)
	{
		__eshup8(x);
		sc += 8;
	}
	/* now shift 1 bit at a time */
	当 ((*p  & 0x8000) == 0)
	{
		__eshup1(x);
		sc += 1;
		如果 (sc > (NBITS + 16))
		{
			mtherr( "enormlz", UNDERFLOW);
			返回 (sc);
		}
	}
	返回 (sc);

	/* Normalize by shifting down out of the high guard word
	   of the significand */
normdn:
	如果 (*p & 0xff00)
	{
		__eshdn8(x);
		sc -= 8;
	}
	当 (*p != 0)
	{
		__eshdn1(x);
		sc -= 1;

		如果 (sc < -NBITS)
		{
			mtherr("enormlz", OVERFLOW);
			返回 (sc);
		}
	}
	返回 (sc);
}


/* Move internal format number out,
 * converting it to external format.
 */
空 __emovo(常量 短整型 无符号 整数 * __restrict__ a,
		  短整型 无符号 整数 * __restrict__ b)
{
	寄存器 常量 无符号 短整型 *p;
	寄存器 无符号 短整型 *q;
	无符号 短整型 i;

	p = a;
	q = b + (NE - 1); /* point to output exponent */
	/* combine sign and exponent */
	i = *p++;
	如果 (i)
		*q-- = *p++ | 0x8000;
	否则
		*q-- = *p++;
#ifdef INFINITY
	如果 (*(p - 1) == 0x7fff)
	{
#ifdef NANS
		如果 (__eiisnan(a))
		{
			__enan_NBITS(b);
			返回;
		}
#endif
		__einfin(b);
		返回;
	}
#endif
	/* skip over guard word */
	++p;
	/* move the significand */
	循环 (i = 0; i < NE - 1; i++)
		*q-- = *p++;
}


#if USE_LDTOA

空 __eiremain(短整型 无符号 整数 *den, 短整型 无符号 整数 *num,
	 短整型 无符号 整数 *equot )
{
	长整型 ld, ln;
	无符号 短整型 j;

	ld = den[E];
	ld -= __enormlz(den);
	ln = num[E];
	ln -= __enormlz(num);
	__ecleaz(equot);
	当 (ln >= ld)
	{
		如果(__ecmpm(den,num) <= 0)
		{
			__esubm(den, num);
			j = 1;
		}
		否则
		{
			j = 0;
		}
		__eshup1(equot);
		equot[NI - 1] |= j;
		__eshup1(num);
		ln -= 1;
	}
	__emdnorm( num, 0, 0, ln, 0, NBITS );
}


空 __eadd1(常量 短整型 无符号 整数 *  __restrict__ a,
		  常量 短整型 无符号 整数 *  __restrict__ b,
		  短整型 无符号 整数 *  __restrict__ c,
		  整数 subflg)
{
	无符号 短整型 ai[NI], bi[NI], ci[NI];
	整数 i, lost, j, k;
	长整型 lt, lta, ltb;

#ifdef INFINITY
	如果 (__eisinf(a))
	{
		__emov(a, c);
		如果( subflg )
			__eneg(c);
		返回;
	}
	如果 (__eisinf(b))
	{
		__emov(b, c);
		返回;
	}
#endif
	__emovi(a, ai);
	__emovi(b, bi);
	如果 (sub)
		ai[0] = ~ai[0];

	/* compare exponents */
	lta = ai[E];
	ltb = bi[E];
	lt = lta - ltb;
	如果 (lt > 0L)
	{	/* put the larger number in bi */
		__emovz(bi, ci);
		__emovz(ai, bi);
		__emovz(ci, ai);
		ltb = bi[E];
		lt = -lt;
	}
	lost = 0;
	如果 (lt != 0L)
	{
		如果 (lt < (长整型)(-NBITS - 1))
			跳转 done;	/* answer same as larger addend */
		k = (整数)lt;
		lost = __eshift(ai, k); /* shift the smaller number down */
	}
	否则
	{
		/* exponents were the same, so must compare significands */
		i = __ecmpm(ai, bi);
		如果 (i == 0)
		{ /* the numbers are identical in magnitude */
			/* if different signs, result is zero */
			如果 (ai[0] != bi[0])
			{
				__eclear(c);
				返回;
			}
			/* if same sign, result is double */
			/* double denomalized tiny number */
			如果 ((bi[E] == 0) && ((bi[3] & 0x8000) == 0))
			{
				__eshup1( bi );
				跳转 done;
			}
			/* add 1 to exponent unless both are zero! */
			循环 (j = 1; j < NI - 1; j++)
			{
				如果 (bi[j] != 0)
				{
				/* This could overflow, but let emovo take care of that. */
					ltb += 1;
					中断;
				}
			}
			bi[E] = (无符号 短整型 )ltb;
			跳转 done;
		}
		如果 (i > 0)
		{	/* put the larger number in bi */
			__emovz(bi, ci);
			__emovz(ai, bi);
			__emovz(ci, ai);
		}
	}
	如果 (ai[0] == bi[0])
	{
		__eaddm(ai, bi);
		subflg = 0;
	}
	否则
	{
		__esubm(ai, bi);
		subflg = 1;
	}
	__emdnorm(bi, lost, subflg, ltb, 64, NBITS);

done:
	__emovo(bi, c);
}


/* y = largest integer not greater than x
 * (truncated toward minus infinity)
 *
 * unsigned short x[NE], y[NE]
 *
 * efloor( x, y );
 */


空 __efloor(短整型 无符号 整数 *x, 短整型 无符号 整数 *y)
{
	寄存器 无符号 短整型 *p;
	整数 e, expon, i;
	无符号 短整型 f[NE];
	常量 无符号 短整型 bmask[] = {
				0xffff,
				0xfffe,
				0xfffc,
				0xfff8,
				0xfff0,
				0xffe0,
				0xffc0,
				0xff80,
				0xff00,
				0xfe00,
				0xfc00,
				0xf800,
				0xf000,
				0xe000,
				0xc000,
				0x8000,
				0x0000,
	};

	__emov(x, f); /* leave in external format */
	expon = (整数) f[NE - 1];
	e = (expon & 0x7fff) - (EXONE - 1);
	如果 (e <= 0)
	{
		__eclear(y);
		跳转 isitneg;
	}
	/* number of bits to clear out */
	e = NBITS - e;
	__emov(f, y);
	如果 (e <= 0)
		返回;

	p = &y[0];
	当 (e >= 16)
	{
		*p++ = 0;
		e -= 16;
	}
	/* clear the remaining bits */
	*p &= bmask[e];
	/* truncate negatives toward minus infinity */
isitneg:

	如果 ((无符号 短整型)expon & (无符号 短整型)0x8000)
	{
		循环 (i = 0; i < NE - 1; i++)
		{
			如果 (f[i] != y[i])
			{
				__esub( __eone, y, y );
				中断;
			}
		}
	}
}

/*
;	Subtract external format numbers.
;
;	unsigned short a[NE], b[NE], c[NE];
;	esub( a, b, c );	 c = b - a
*/

空 __esub(常量 短整型 无符号 整数 *  a,
		 常量 短整型 无符号 整数 *  b,
		 短整型 无符号 整数 *  c)
{
#ifdef NANS
	如果 (__eisnan(a))
	{
		__emov (a, c);
		返回;
	}
	如果 ( __eisnan(b))
	{
		__emov(b, c);
		返回;
	}
	/* Infinity minus infinity is a NaN.
	 * Test for subtracting infinities of the same sign.
	 */
	如果 (__eisinf(a) && __eisinf(b) && ((__eisneg (a) ^ __eisneg (b)) == 0))
	{
		mtherr("esub", DOMAIN);
		__enan_NBITS( c );
		返回;
	}
#endif
	__eadd1(a, b, c, 1);
}


/*
;	Divide.
;
;	unsigned short a[NI], b[NI], c[NI];
;	ediv( a, b, c );	c = b / a
*/

空 __ediv(常量 短整型 无符号 整数 *a,
		 常量 短整型 无符号 整数 *b,
		 短整型 无符号 整数 *c)
{
	无符号 短整型 ai[NI], bi[NI];
	整数 i;
	长整型 lt, lta, ltb;

#ifdef NANS
	/* Return any NaN input. */
	如果 (__eisnan(a))
	{
		__emov(a, c);
		返回;
	}
	如果 (__eisnan(b))
	{
		__emov(b, c);
		返回;
	}
	/* Zero over zero, or infinity over infinity, is a NaN. */
	如果 ((__eiszero(a) && __eiszero(b))
	 || (__eisinf (a) && __eisinf (b)))
	{
		mtherr("ediv", DOMAIN);
		__enan_NBITS( c );
		返回;
	}
#endif
/* Infinity over anything else is infinity. */
#ifdef INFINITY
	如果 (__eisinf(b))
	{
		如果 (__eisneg(a) ^ __eisneg(b))
			*(c + (NE - 1)) = 0x8000;
		否则
			*(c + (NE - 1)) = 0;
		__einfin(c);
		返回;
	}
	如果 (__eisinf(a))
	{
		__eclear(c);
		返回;
	}
#endif
	__emovi(a, ai);
	__emovi(b, bi);
	lta = ai[E];
	ltb = bi[E];
	如果 (bi[E] == 0)
	{ /* See if numerator is zero. */
		循环 (i = 1; i < NI - 1; i++)
		{
			如果 (bi[i] != 0)
			{
				ltb -= __enormlz(bi);
				跳转 dnzro1;
			}
		}
		__eclear(c);
		返回;
	}
dnzro1:

	如果 (ai[E] == 0)
	{	/* possible divide by zero */
		循环 (i = 1; i < NI - 1; i++)
		{
			如果 (ai[i] != 0)
			{
				lta -= __enormlz(ai);
				跳转 dnzro2;
			}
		}
		如果 (ai[0] == bi[0])
			*(c + (NE - 1)) = 0;
		否则
			*(c + (NE - 1)) = 0x8000;
		__einfin(c);
		mtherr("ediv", SING);
		返回;
	}
dnzro2:

	i = __edivm(ai, bi);
	/* calculate exponent */
	lt = ltb - lta + EXONE;
	__emdnorm(bi, i, 0, lt, 64, NBITS);
	/* set the sign */
	如果 (ai[0] == bi[0])
		bi[0] = 0;
	否则
		bi[0] = 0Xffff;
	__emovo(bi, c);
}

空 __e64toe(短整型 无符号 整数 *pe, 短整型 无符号 整数 *y)
{
	无符号 短整型 yy[NI];
	无符号 短整型 *p, *q, *e;
	整数 i;

	e = pe;
	p = yy;
	循环 (i = 0; i < NE - 5; i++)
		*p++ = 0;
#ifdef IBMPC
	循环 (i = 0; i < 5; i++)
		*p++ = *e++;
#endif
#ifdef DEC
	循环 (i = 0; i < 5; i++)
		*p++ = *e++;
#endif
#ifdef MIEEE
	p = &yy[0] + (NE - 1);
	*p-- = *e++;
	++e;
	循环 (i = 0; i < 4; i++)
		*p-- = *e++;
#endif

#ifdef IBMPC
	/* For Intel long double, shift denormal significand up 1
	   -- but only if the top significand bit is zero.  */
	如果 ((yy[NE - 1] & 0x7fff) == 0 && (yy[NE - 2] & 0x8000) == 0)
	{
		无符号 短整型 temp[NI + 1];
		__emovi(yy, temp);
		__eshup1(temp);
		__emovo(temp,y);
		返回;
	}
#endif
#ifdef INFINITY
	/* Point to the exponent field.  */
	p = &yy[NE - 1];
	如果 (*p == 0x7fff)
	{
#ifdef NANS
#ifdef IBMPC
		循环 (i = 0; i < 4; i++)
		{
			如果 ((i != 3 && pe[i] != 0)
			  /* Check for Intel long double infinity pattern.  */
			  || (i == 3 && pe[i] != 0x8000))
			{
				__enan_NBITS(y);
				返回;
			}
		}
#else
		循环 (i = 1; i <= 4; i++)
		{
			如果 (pe[i] != 0)
			{
				__enan_NBITS(y);
				返回;
			}
		}
#endif
#endif /* NANS */
		__eclear(y);
		__einfin(y);
		如果 (*p & 0x8000)
			__eneg(y);
		返回;
	}
#endif
	p = yy;
	q = y;
	循环 (i = 0; i < NE; i++)
		*q++ = *p++;
}

#endif /* USE_LDTOA */
