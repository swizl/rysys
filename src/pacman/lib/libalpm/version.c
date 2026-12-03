/*
 *  Copyright (c) 2006-2024 Pacman Development Team <pacman-dev@lists.archlinux.org>
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include <string.h>
#include <ctype.h>

/* libalpm */
#include "util.h"

/**
 * Some functions in this file have been adopted from the rpm source, notably
 * 'rpmvercmp' located at lib/rpmvercmp.c and 'parseEVR' located at
 * lib/rpmds.c. It was most recently updated against rpm version 4.8.1. Small
 * modifications have been made to make it more consistent with the libalpm
 * coding style.
 */

/**
 * Split EVR into epoch, version, and release components.
 * @param evr		[epoch:]version[-release] string
 * @retval *ep		pointer to epoch
 * @retval *vp		pointer to version
 * @retval *rp		pointer to release
 */
静态 空 parseEVR(字符 *evr, 常量 字符 **ep, 常量 字符 **vp,
		常量 字符 **rp)
{
	常量 字符 *epoch;
	常量 字符 *version;
	常量 字符 *release;
	字符 *s, *se;

	s = evr;
	/* s points to epoch terminator */
	当 (*s && isdigit((无符号 字符)*s)) s++;
	/* se points to version terminator */
	se = strrchr(s, '-');

	如果(*s == ':') {
		epoch = evr;
		*s++ = '\0';
		version = s;
		如果(*epoch == '\0') {
			epoch = "0";
		}
	} 否则 {
		/* different from RPM- always assume 0 epoch */
		epoch = "0";
		version = evr;
	}
	如果(se) {
		*se++ = '\0';
		release = se;
	} 否则 {
		release = NULL;
	}

	如果(ep) *ep = epoch;
	如果(vp) *vp = version;
	如果(rp) *rp = release;
}

/**
 * Compare alpha and numeric segments of two versions.
 * return 1: a is newer than b
 *        0: a and b are the same version
 *       -1: b is newer than a
 */
静态 整数 rpmvercmp(常量 字符 *a, 常量 字符 *b)
{
	字符 oldch1, oldch2;
	字符 *str1, *str2;
	字符 *ptr1, *ptr2;
	字符 *one, *two;
	整数 rc;
	整数 isnum;
	整数 ret = 0;

	/* easy comparison to see if versions are identical */
	如果(strcmp(a, b) == 0) 返回 0;

	str1 = strdup(a);
	str2 = strdup(b);

	one = ptr1 = str1;
	two = ptr2 = str2;

	/* loop through each version segment of str1 and str2 and compare them */
	当 (*one && *two) {
		当 (*one && !isalnum((整数)*one)) one++;
		当 (*two && !isalnum((整数)*two)) two++;

		/* If we ran to the end of either, we are finished with the loop */
		如果 (!(*one && *two)) 中断;

		/* If the separator lengths were different, we are also finished */
		如果 ((one - ptr1) != (two - ptr2)) {
			ret = (one - ptr1) < (two - ptr2) ? -1 : 1;
			跳转 cleanup;
		}

		ptr1 = one;
		ptr2 = two;

		/* grab first completely alpha or completely numeric segment */
		/* leave one and two pointing to the start of the alpha or numeric */
		/* segment and walk ptr1 and ptr2 to end of segment */
		如果 (isdigit((整数)*ptr1)) {
			当 (*ptr1 && isdigit((整数)*ptr1)) ptr1++;
			当 (*ptr2 && isdigit((整数)*ptr2)) ptr2++;
			isnum = 1;
		} 否则 {
			当 (*ptr1 && isalpha((整数)*ptr1)) ptr1++;
			当 (*ptr2 && isalpha((整数)*ptr2)) ptr2++;
			isnum = 0;
		}

		/* save character at the end of the alpha or numeric segment */
		/* so that they can be restored after the comparison */
		oldch1 = *ptr1;
		*ptr1 = '\0';
		oldch2 = *ptr2;
		*ptr2 = '\0';

		/* this cannot happen, as we previously tested to make sure that */
		/* the first string has a non-null segment */
		如果 (one == ptr1) {
			ret = -1;	/* arbitrary */
			跳转 cleanup;
		}

		/* take care of the case where the two version segments are */
		/* different types: one numeric, the other alpha (i.e. empty) */
		/* numeric segments are always newer than alpha segments */
		/* XXX See patch #60884 (and details) from bugzilla #50977. */
		如果 (two == ptr2) {
			ret = isnum ? 1 : -1;
			跳转 cleanup;
		}

		如果 (isnum) {
			/* this used to be done by converting the digit segments */
			/* to ints using atoi() - it's changed because long  */
			/* digit segments can overflow an int - this should fix that. */

			/* throw away any leading zeros - it's a number, right? */
			当 (*one == '0') one++;
			当 (*two == '0') two++;

			/* whichever number has more digits wins */
			如果 (strlen(one) > strlen(two)) {
				ret = 1;
				跳转 cleanup;
			}
			如果 (strlen(two) > strlen(one)) {
				ret = -1;
				跳转 cleanup;
			}
		}

		/* strcmp will return which one is greater - even if the two */
		/* segments are alpha or if they are numeric.  don't return  */
		/* if they are equal because there might be more segments to */
		/* compare */
		rc = strcmp(one, two);
		如果 (rc) {
			ret = rc < 1 ? -1 : 1;
			跳转 cleanup;
		}

		/* restore character that was replaced by null above */
		*ptr1 = oldch1;
		one = ptr1;
		*ptr2 = oldch2;
		two = ptr2;
	}

	/* this catches the case where all numeric and alpha segments have */
	/* compared identically but the segment separating characters were */
	/* different */
	如果 ((!*one) && (!*two)) {
		ret = 0;
		跳转 cleanup;
	}

	/* the final showdown. we never want a remaining alpha string to
	 * beat an empty string. the logic is a bit weird, but:
	 * - if one is empty and two is not an alpha, two is newer.
	 * - if one is an alpha, two is newer.
	 * - otherwise one is newer.
	 * */
	如果 ( (!*one && !isalpha((整数)*two))
			|| isalpha((整数)*one) ) {
		ret = -1;
	} 否则 {
		ret = 1;
	}

cleanup:
	free(str1);
	free(str2);
	返回 ret;
}

整数 SYMEXPORT alpm_pkg_vercmp(常量 字符 *a, 常量 字符 *b)
{
	字符 *full1, *full2;
	常量 字符 *epoch1, *ver1, *rel1;
	常量 字符 *epoch2, *ver2, *rel2;
	整数 ret;

	/* ensure our strings are not null */
	如果(!a && !b) {
		返回 0;
	} 否则 如果(!a) {
		返回 -1;
	} 否则 如果(!b) {
		返回 1;
	}
	/* another quick shortcut- if full version specs are equal */
	如果(strcmp(a, b) == 0) {
		返回 0;
	}

	/* Parse both versions into [epoch:]version[-release] triplets. We probably
	 * don't need epoch and release to support all the same magic, but it is
	 * easier to just run it all through the same code. */
	full1 = strdup(a);
	full2 = strdup(b);

	/* parseEVR modifies passed in version, so have to dupe it first */
	parseEVR(full1, &epoch1, &ver1, &rel1);
	parseEVR(full2, &epoch2, &ver2, &rel2);

	ret = rpmvercmp(epoch1, epoch2);
	如果(ret == 0) {
		ret = rpmvercmp(ver1, ver2);
		如果(ret == 0 && rel1 && rel2) {
			ret = rpmvercmp(rel1, rel2);
		}
	}

	free(full1);
	free(full2);
	返回 ret;
}
