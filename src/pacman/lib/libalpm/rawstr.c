/***************************************************************************
 *                                  _   _ ____  _
 *  Project                     ___| | | |  _ \| |
 *                             / __| | | | |_) | |
 *                            | (__| |_| |  _ <| |___
 *                             \___|\___/|_| \_\_____|
 *
 * Copyright (C) 1998 - 2011, Daniel Stenberg, <daniel@haxx.se>, et al.
 *
 * This software is licensed as described in the file COPYING, which
 * you should have received as part of this distribution. The terms
 * are also available at http://curl.haxx.se/docs/copyright.html.
 *
 * You may opt to use, copy, modify, merge, publish, distribute and/or sell
 * copies of the Software, and permit persons to whom the Software is
 * furnished to do so, under the terms of the COPYING file.
 *
 * This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
 * KIND, either express or implied.
 *
 ***************************************************************************/

/* These functions are borrowed from libcurl's lib/rawstr.c with minor
 * modifications to style and naming. Curl_raw_equal and Curl_raw_nequal are
 * further modified to be true cmp style functions, returning negative, zero,
 * or positive. */

#include <stdlib.h>

#include "util.h"

/* Portable, consistent toupper (remember EBCDIC). Do not use toupper() because
	 its behavior is altered by the current locale. */
静态 字符 raw_toupper(字符 in)
{
	开关(in) {
	情况 'a':
		返回 'A';
	情况 'b':
		返回 'B';
	情况 'c':
		返回 'C';
	情况 'd':
		返回 'D';
	情况 'e':
		返回 'E';
	情况 'f':
		返回 'F';
	情况 'g':
		返回 'G';
	情况 'h':
		返回 'H';
	情况 'i':
		返回 'I';
	情况 'j':
		返回 'J';
	情况 'k':
		返回 'K';
	情况 'l':
		返回 'L';
	情况 'm':
		返回 'M';
	情况 'n':
		返回 'N';
	情况 'o':
		返回 'O';
	情况 'p':
		返回 'P';
	情况 'q':
		返回 'Q';
	情况 'r':
		返回 'R';
	情况 's':
		返回 'S';
	情况 't':
		返回 'T';
	情况 'u':
		返回 'U';
	情况 'v':
		返回 'V';
	情况 'w':
		返回 'W';
	情况 'x':
		返回 'X';
	情况 'y':
		返回 'Y';
	情况 'z':
		返回 'Z';
	}
	返回 in;
}

/*
 * _alpm_raw_cmp() is for doing "raw" case insensitive strings. This is meant
 * to be locale independent and only compare strings we know are safe for
 * this.  See http://daniel.haxx.se/blog/2008/10/15/strcasecmp-in-turkish/ for
 * some further explanation to why this function is necessary.
 *
 * The function is capable of comparing a-z case insensitively even for
 * non-ascii.
 */

整数 _alpm_raw_cmp(常量 字符 *first, 常量 字符 *second)
{
	当(*first && *second) {
		如果(raw_toupper(*first) != raw_toupper(*second)) {
			/* get out of the loop as soon as they don't match */
			中断;
		}
		first++;
		second++;
	}
	/* we do the comparison here (possibly again), just to make sure that if the
		 loop above is skipped because one of the strings reached zero, we must not
		 return this as a successful match */
	返回 (raw_toupper(*first) - raw_toupper(*second));
}

整数 _alpm_raw_ncmp(常量 字符 *first, 常量 字符 *second, size_t max)
{
	当(*first && *second && max) {
		如果(raw_toupper(*first) != raw_toupper(*second)) {
			中断;
		}
		max--;
		first++;
		second++;
	}
	如果(0 == max) {
		/* they are equal this far */
		返回 0;
	}

	返回 (raw_toupper(*first) - raw_toupper(*second));
}
