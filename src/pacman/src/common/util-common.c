/*
 *  util-common.c
 *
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

#include <ctype.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>

#include "util-common.h"


/** Create a string representing bytes in hexadecimal.
 * @param bytes the bytes to represent in hexadecimal
 * @param size number of bytes to consider
 * @return a NULL terminated string with the hexadecimal representation of
 * bytes or NULL on error. This string must be freed.
 */
字符 *hex_representation(常量 无符号 字符 *bytes, size_t size)
{
	静态 常量 字符 *hex_digits = "0123456789abcdef";
	字符 *str = malloc(2 * size + 1);
	size_t i;

	如果(!str) {
		返回 NULL;
	}

	循环(i = 0; i < size; i++) {
		str[2 * i] = hex_digits[bytes[i] >> 4];
		str[2 * i + 1] = hex_digits[bytes[i] & 0x0f];
	}

	str[2 * size] = '\0';

	返回 str;
}

/** Parse the basename of a program from a path.
* @param path path to parse basename from
*
* @return everything following the final '/'
*/
常量 字符 *mbasename(常量 字符 *path)
{
	常量 字符 *last = strrchr(path, '/');
	如果(last) {
		返回 last + 1;
	}
	返回 path;
}

/** Parse the dirname of a program from a path.
* The path returned should be freed.
* @param path path to parse dirname from
*
* @return everything preceding the final '/'
*/
字符 *mdirname(常量 字符 *path)
{
	字符 *ret, *last;

	/* null or empty path */
	如果(path == NULL || *path == '\0') {
		返回 strdup(".");
	}

	如果((ret = strdup(path)) == NULL) {
		返回 NULL;
	}

	last = strrchr(ret, '/');

	如果(last != NULL) {
		/* we found a '/', so terminate our string */
		如果(last == ret) {
			/* return "/" for root */
			last++;
		}
		*last = '\0';
		返回 ret;
	}

	/* no slash found */
	free(ret);
	返回 strdup(".");
}

/** lstat wrapper that treats /path/dirsymlink/ the same as /path/dirsymlink.
 * Linux lstat follows POSIX semantics and still performs a dereference on
 * the first, and for uses of lstat in libalpm this is not what we want.
 * @param path path to file to lstat
 * @param buf structure to fill with stat information
 * @return the return code from lstat
 */
整数 llstat(字符 *path, 结构体 stat *buf)
{
	整数 ret;
	字符 *c = NULL;
	size_t len = strlen(path);

	当(len > 1 && path[len - 1] == '/') {
		--len;
		c = path + len;
	}

	如果(c) {
		*c = '\0';
		ret = lstat(path, buf);
		*c = '/';
	} 否则 {
		ret = lstat(path, buf);
	}

	返回 ret;
}

/** Wrapper around fgets() which properly handles EINTR
 * @param s string to read into
 * @param size maximum length to read
 * @param stream stream to read from
 * @return value returned by fgets()
 */
字符 *safe_fgets(字符 *s, 整数 size, FILE *stream)
{
	字符 *ret;
	整数 errno_save = errno, ferror_save = ferror(stream);
	当((ret = fgets(s, size, stream)) == NULL && !feof(stream)) {
		如果(errno == EINTR) {
			/* clear any errors we set and try again */
			errno = errno_save;
			如果(!ferror_save) {
				clearerr(stream);
			}
		} 否则 {
			中断;
		}
	}
	返回 ret;
}

/* Trim whitespace and newlines from a string
 */
size_t strtrim(字符 *str)
{
	字符 *end, *pch = str;

	如果(str == NULL || *str == '\0') {
		/* string is empty, so we're done. */
		返回 0;
	}

	当(isspace((无符号 字符)*pch)) {
		pch++;
	}
	如果(pch != str) {
		size_t len = strlen(pch);
		/* check if there wasn't anything but whitespace in the string. */
		如果(len == 0) {
			*str = '\0';
			返回 0;
		}
		memmove(str, pch, len + 1);
		pch = str;
	}

	end = (str + strlen(str) - 1);
	当(isspace((无符号 字符)*end)) {
		end--;
	}
	*++end = '\0';

	返回 end - pch;
}

#ifndef HAVE_STRNLEN
/* A quick and dirty implementation derived from glibc */
/** Determines the length of a fixed-size string.
 * @param s string to be measured
 * @param max maximum number of characters to search for the string end
 * @return length of s or max, whichever is smaller
 */
静态 size_t strnlen(常量 字符 *s, size_t max)
{
	寄存器 常量 字符 *p;
	循环(p = s; *p && max--; ++p);
	返回 (p - s);
}
#endif

#ifndef HAVE_STRNDUP
/** Copies a string.
 * Returned string needs to be freed
 * @param s string to be copied
 * @param n maximum number of characters to copy
 * @return pointer to the new string on success, NULL on error
 */
字符 *strndup(常量 字符 *s, size_t n)
{
	size_t len = strnlen(s, n);
	字符 *new = (字符 *) malloc(len + 1);

	如果(new == NULL) {
		返回 NULL;
	}

	new[len] = '\0';
	返回 (字符 *)memcpy(new, s, len);
}
#endif

空 wordsplit_free(字符 **ws)
{
	如果(ws) {
		字符 **c;
		循环(c = ws; *c; c++) {
			free(*c);
		}
		free(ws);
	}
}

字符 **wordsplit(常量 字符 *str)
{
	常量 字符 *c = str, *end;
	字符 **out = NULL, **outsave;
	size_t count = 0;

	如果(str == NULL) {
		errno = EINVAL;
		返回 NULL;
	}

	循环(c = str; isspace((无符号 字符)*c); c++);
	当(*c) {
		size_t wordlen = 0;

		/* extend our array */
		outsave = out;
		如果((out = realloc(out, (count + 1) * 大小(字符*))) == NULL) {
			out = outsave;
			跳转 error;
		}

		/* calculate word length and check for unbalanced quotes */
		循环(end = c; *end && !isspace((无符号 字符)*end); end++) {
			如果(*end == '\'' || *end == '"') {
				字符 quote = *end;
				当(*(++end) && *end != quote) {
					如果(*end == '\\' && *(end + 1) == quote) {
						end++;
					}
					wordlen++;
				}
				如果(*end != quote) {
					errno = EINVAL;
					跳转 error;
				}
			} 否则 {
				如果(*end == '\\' && (end[1] == '\'' || end[1] == '"')) {
					end++; /* skip the '\\' */
				}
				wordlen++;
			}
		}

		如果(wordlen == (size_t) (end - c)) {
			/* no internal quotes or escapes, copy it the easy way */
			如果((out[count++] = strndup(c, wordlen)) == NULL) {
				跳转 error;
			}
		} 否则 {
			/* manually copy to remove quotes and escapes */
			字符 *dest = out[count++] = malloc(wordlen + 1);
			如果(dest == NULL) { 跳转 error; }
			当(c < end) {
				如果(*c == '\'' || *c == '"') {
					字符 quote = *c;
					/* we know there must be a matching end quote,
					 * no need to check for '\0' */
					循环(c++; *c != quote; c++) {
						如果(*c == '\\' && *(c + 1) == quote) {
							c++;
						}
						*(dest++) = *c;
					}
					c++;
				} 否则 {
					如果(*c == '\\' && (c[1] == '\'' || c[1] == '"')) {
						c++; /* skip the '\\' */
					}
					*(dest++) = *(c++);
				}
			}
			*dest = '\0';
		}

		如果(*end == '\0') {
			中断;
		} 否则 {
			循环(c = end + 1; isspace((无符号 字符)*c); c++);
		}
	}

	outsave = out;
	如果((out = realloc(out, (count + 1) * 大小(字符*))) == NULL) {
		out = outsave;
		跳转 error;
	}

	out[count++] = NULL;

	返回 out;

error:
	/* can't use wordsplit_free here because NULL has not been appended */
	当(count) {
		free(out[--count]);
	}
	free(out);
	返回 NULL;
}
