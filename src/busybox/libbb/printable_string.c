/* vi: set sw=4 ts=4: */
/*
 * Unicode support routines.
 *
 * Copyright (C) 2010 Denys Vlasenko
 *
 * Licensed under GPLv2, see file LICENSE in this source tree.
 */
#include "libbb.h"
#include "unicode.h"

/*
 * 中文布局补丁：
 * 原实现的 printable_string2() 在过滤不可打印字符时会逐字节调用 isprint()，
 * musl 的 locale 不支持多字节分类，UTF-8 中文会被替换成 '?'。
 * 这里先校验整串是否为合法 UTF-8（且不含控制字符），并计算字符数与显示宽度。
 */
static int utf8_measure(const unsigned char *p, size_t *bytes, size_t *chars, size_t *width)
{
        *bytes = 0;
        *chars = 0;
        *width = 0;

        for (;;) {
                unsigned char c = *p;
                int len, i;
                unsigned cp, w;

                if (c == 0)
                        return 1;
                if (c < 0x20)
                        return 0;

                if (c < 0x80) {
                        cp = c;
                        len = 1;
                } else {
                        len = (c >= 0xC2 && c <= 0xDF) ? 2 :
                              (c >= 0xE0 && c <= 0xEF) ? 3 :
                              (c >= 0xF0 && c <= 0xF4) ? 4 : 0;
                        if (!len)
                                return 0;
                        for (i = 1; i < len; i++)
                                if ((p[i] & 0xC0) != 0x80)
                                        return 0;
                        if (len == 2) {
                                cp = ((unsigned)(c & 0x1F) << 6) | (p[1] & 0x3F);
                        } else if (len == 3) {
                                cp = ((unsigned)(c & 0x0F) << 12) |
                                     ((unsigned)(p[1] & 0x3F) << 6) | (p[2] & 0x3F);
                        } else {
                                cp = ((unsigned)(c & 0x07) << 18) |
                                     ((unsigned)(p[1] & 0x3F) << 12) |
                                     ((unsigned)(p[2] & 0x3F) << 6) | (p[3] & 0x3F);
                        }
                }

                /* 东亚宽字符占两列 */
                w = (cp >= 0x1100 &&
                     (cp <= 0x115F || cp == 0x2329 || cp == 0x232A ||
                      (cp >= 0x2E80 && cp <= 0xA4CF && cp != 0x303F) ||
                      (cp >= 0xAC00 && cp <= 0xD7A3) ||
                      (cp >= 0xF900 && cp <= 0xFAFF) ||
                      (cp >= 0xFE30 && cp <= 0xFE4F) ||
                      (cp >= 0xFF00 && cp <= 0xFF60) ||
                      (cp >= 0xFFE0 && cp <= 0xFFE6) ||
                      (cp >= 0x20000 && cp <= 0x3FFFD))) ? 2 : 1;

                *bytes += len;
                *chars += 1;
                *width += w;
                p += len;
        }
}

const char* FAST_FUNC printable_string2(uni_stat_t *stats, const char *str)
{
        char *dst;
        const char *s;
        size_t bytes, chars, width;

        if (utf8_measure((const unsigned char *)str, &bytes, &chars, &width)) {
                if (stats) {
                        stats->byte_count = bytes;
                        stats->unicode_count = chars;
                        stats->unicode_width = width;
                }
                return str;
        }

        s = str;
        while (1) {
                unsigned char c = *s;
                if (c == '\0') {
                        /* 99+% of inputs do not need conversion */
                        if (stats) {
                                stats->byte_count = (s - str);
                                stats->unicode_count = (s - str);
                                stats->unicode_width = (s - str);
                        }
                        return str;
                }
                if (c < ' ')
                        break;
                if (c >= 0x7f)
                        break;
                s++;
        }

#if ENABLE_UNICODE_SUPPORT
        dst = unicode_conv_to_printable(stats, str);
#else
        {
                char *d = dst = xstrdup(str);
                while (1) {
                        unsigned char c = *d;
                        if (c == '\0')
                                break;
                        if (c < ' ' || c >= 0x7f)
                                *d = '?';
                        d++;
                }
                if (stats) {
                        stats->byte_count = (d - dst);
                        stats->unicode_count = (d - dst);
                        stats->unicode_width = (d - dst);
                }
        }
#endif
        return auto_string(dst);
}

const char* FAST_FUNC printable_string(const char *str)
{
        return printable_string2(NULL, str);
}
