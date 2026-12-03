/*
  The MSYS2 Path conversion source code is licensed under:
  
  CC0 1.0 Universal
  
  Official translations of this legal tool are available
  
  CREATIVE COMMONS CORPORATION IS NOT A LAW FIRM AND DOES NOT PROVIDE
  LEGAL SERVICES. DISTRIBUTION OF THIS DOCUMENT DOES NOT CREATE AN
  ATTORNEY-CLIENT RELATIONSHIP. CREATIVE COMMONS PROVIDES THIS
  INFORMATION ON AN "AS-IS" BASIS. CREATIVE COMMONS MAKES NO WARRANTIES
  REGARDING THE USE OF THIS DOCUMENT OR THE INFORMATION OR WORKS
  PROVIDED HEREUNDER, AND DISCLAIMS LIABILITY FOR DAMAGES RESULTING FROM
  THE USE OF THIS DOCUMENT OR THE INFORMATION OR WORKS PROVIDED
  HEREUNDER.
  
  Statement of Purpose
  
  The laws of most jurisdictions throughout the world automatically
  confer exclusive Copyright and Related Rights (defined below) upon the
  creator and subsequent owner(s) (each and all, an "owner") of an
  original work of authorship and/or a database (each, a "Work").
  
  Certain owners wish to permanently relinquish those rights to a Work
  for the purpose of contributing to a commons of creative, cultural and
  scientific works ("Commons") that the public can reliably and without
  fear of later claims of infringement build upon, modify, incorporate
  in other works, reuse and redistribute as freely as possible in any
  form whatsoever and for any purposes, including without limitation
  commercial purposes. These owners may contribute to the Commons to
  promote the ideal of a free culture and the further production of
  creative, cultural and scientific works, or to gain reputation or
  greater distribution for their Work in part through the use and
  efforts of others.
  
  For these and/or other purposes and motivations, and without any
  expectation of additional consideration or compensation, the person
  associating CC0 with a Work (the "Affirmer"), to the extent that he or
  she is an owner of Copyright and Related Rights in the Work,
  voluntarily elects to apply CC0 to the Work and publicly distribute
  the Work under its terms, with knowledge of his or her Copyright and
  Related Rights in the Work and the meaning and intended legal effect
  of CC0 on those rights.
  
  1. Copyright and Related Rights. A Work made available under CC0 may
  be protected by copyright and related or neighboring rights
  ("Copyright and Related Rights"). Copyright and Related Rights
  include, but are not limited to, the following:
  
  the right to reproduce, adapt, distribute, perform, display,
  communicate, and translate a Work;
  moral rights retained by the original author(s) and/or performer(s);
  publicity and privacy rights pertaining to a person's image or
  likeness depicted in a Work;
  rights protecting against unfair competition in regards to a Work,
  subject to the limitations in paragraph 4(a), below;
  rights protecting the extraction, dissemination, use and reuse of data
  in a Work;
  database rights (such as those arising under Directive 96/9/EC of the
  European Parliament and of the Council of 11 March 1996 on the legal
  protection of databases, and under any national implementation
  thereof, including any amended or successor version of such
  directive); and
  other similar, equivalent or corresponding rights throughout the world
  based on applicable law or treaty, and any national implementations
  thereof.
  
  2. Waiver. To the greatest extent permitted by, but not in
  contravention of, applicable law, Affirmer hereby overtly, fully,
  permanently, irrevocably and unconditionally waives, abandons, and
  surrenders all of Affirmer's Copyright and Related Rights and
  associated claims and causes of action, whether now known or unknown
  (including existing as well as future claims and causes of action), in
  the Work (i) in all territories worldwide, (ii) for the maximum
  duration provided by applicable law or treaty (including future time
  extensions), (iii) in any current or future medium and for any number
  of copies, and (iv) for any purpose whatsoever, including without
  limitation commercial, advertising or promotional purposes (the
  "Waiver"). Affirmer makes the Waiver for the benefit of each member of
  the public at large and to the detriment of Affirmer's heirs and
  successors, fully intending that such Waiver shall not be subject to
  revocation, rescission, cancellation, termination, or any other legal
  or equitable action to disrupt the quiet enjoyment of the Work by the
  public as contemplated by Affirmer's express Statement of Purpose.
  
  3. Public License Fallback. Should any part of the Waiver for any
  reason be judged legally invalid or ineffective under applicable law,
  then the Waiver shall be preserved to the maximum extent permitted
  taking into account Affirmer's express Statement of Purpose. In
  addition, to the extent the Waiver is so judged Affirmer hereby grants
  to each affected person a royalty-free, non transferable, non
  sublicensable, non exclusive, irrevocable and unconditional license to
  exercise Affirmer's Copyright and Related Rights in the Work (i) in
  all territories worldwide, (ii) for the maximum duration provided by
  applicable law or treaty (including future time extensions), (iii) in
  any current or future medium and for any number of copies, and (iv)
  for any purpose whatsoever, including without limitation commercial,
  advertising or promotional purposes (the "License"). The License shall
  be deemed effective as of the date CC0 was applied by Affirmer to the
  Work. Should any part of the License for any reason be judged legally
  invalid or ineffective under applicable law, such partial invalidity
  or ineffectiveness shall not invalidate the remainder of the License,
  and in such case Affirmer hereby affirms that he or she will not (i)
  exercise any of his or her remaining Copyright and Related Rights in
  the Work or (ii) assert any associated claims and causes of action
  with respect to the Work, in either case contrary to Affirmer's
  express Statement of Purpose.
  
  4. Limitations and Disclaimers.
  
  No trademark or patent rights held by Affirmer are waived, abandoned,
  surrendered, licensed or otherwise affected by this document.
  Affirmer offers the Work as-is and makes no representations or
  warranties of any kind concerning the Work, express, implied,
  statutory or otherwise, including without limitation warranties of
  title, merchantability, fitness for a particular purpose, non
  infringement, or the absence of latent or other defects, accuracy, or
  the present or absence of errors, whether or not discoverable, all to
  the greatest extent permissible under applicable law.
  Affirmer disclaims responsibility for clearing rights of other persons
  that may apply to the Work or any use thereof, including without
  limitation any person's Copyright and Related Rights in the Work.
  Further, Affirmer disclaims responsibility for obtaining any necessary
  consents, permissions or other rights required for any use of the
  Work.
  Affirmer understands and acknowledges that Creative Commons is not a
  party to this document and has no duty or obligation with respect to
  this CC0 or use of the Work.

  Contributions thanks to:
    niXman <i.nixman@autistici.org>
    Ely Arzhannikov <iarzhannikov@gmail.com>
    Alexey Pavlov <alexpux@gmail.com>
    Ray Donnelly <mingw.android@gmail.com>
    Johannes Schindelin <johannes.schindelin@gmx.de>
  
*/

#include "winsup.h"
#include "miscfuncs.h"
#include <ctype.h>
#include <winioctl.h>
#include <shlobj.h>
#include <sys/param.h>
#include <sys/cygwin.h>
#include "cygerrno.h"
#include "security.h"
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#include "shared_info.h"
#include "cygtls.h"
#include "tls_pbuf.h"
#include "environ.h"
#include <assert.h>
#include <ntdll.h>
#include <wchar.h>
#include <wctype.h>

#include "rywin_path_conv.h"

类型定义 枚举 PATH_TYPE_E {
    NONE = 0,
    SIMPLE_WINDOWS_PATH,
    ESCAPE_WINDOWS_PATH,
    WINDOWS_PATH_LIST,
    UNC,
    ESCAPED_PATH,
    ROOTED_PATH,
    POSIX_PATH_LIST,
    RELATIVE_PATH,
    URL
} path_type;

整数 is_special_posix_path(常量 字符* from, 常量 字符* to, 字符** dst, 常量 字符* dstend);
空 posix_to_win32_path(常量 字符* from, 常量 字符* to, 字符** dst, 常量 字符* dstend);


path_type find_path_start_and_type(常量 字符** src, 整数 recurse, 常量 字符* end);
空 copy_to_dst(常量 字符* from, 常量 字符* to, 字符** dst, 常量 字符* dstend);
空 convert_path(常量 字符** from, 常量 字符* to, path_type type, 字符** dst, 常量 字符* dstend);

//Transformations
//SIMPLE_WINDOWS_PATH converter. Copy as is. Hold C:\Something\like\this
空 swp_convert(常量 字符** from, 常量 字符* to, 字符** dst, 常量 字符* dstend);
//ESCAPE_WINDOWS_PATH converter. Turn backslashes to slashes and skip first /. Hold /C:\Somethind\like\this
空 ewp_convert(常量 字符** from, 常量 字符* to, 字符** dst, 常量 字符* dstend);
//WINDOWS_PATH_LIST converter. Copy as is. Hold /something/like/this;
空 wpl_convert(常量 字符** from, 常量 字符* to, 字符** dst, 常量 字符* dstend);
//UNC convert converter. Copy as is. Hold //somethig/like/this
空 unc_convert(常量 字符** from, 常量 字符* to, 字符** dst, 常量 字符* dstend);
//ESCAPED_PATH converter. Turn backslashes to slashes and skip first /. Hold //something\like\this
空 ep_convert(常量 字符** from, 常量 字符* to, 字符** dst, 常量 字符* dstend);
//ROOTED_PATH converter. Prepend root dir to front. Hold /something/like/this
空 rp_convert(常量 字符** from, 常量 字符* to, 字符** dst, 常量 字符* dstend);
//URL converter. Copy as is.
空 url_convert(常量 字符** from, 常量 字符* to, 字符** dst, 常量 字符* dstend);
//POSIX_PATH_LIST. Hold x::x/y:z
空 ppl_convert(常量 字符** from, 常量 字符* to, 字符** dst, 常量 字符* dstend);


空 find_end_of_posix_list(常量 字符** to, 整数* in_string) {
    循环 (; **to != '\0' && (!in_string || **to != *in_string); ++*to) {
    }

    如果 (**to == *in_string) {
        *in_string = 0;
    }
}

空 find_end_of_rooted_path(常量 字符** from, 常量 字符** to, 整数* in_string) {
    循环 (常量 字符* it = *from; *it != '\0' && it != *to; ++it)
        如果 (*it == '.' && *(it + 1) == '.' && *(it - 1) == '/') {
            *to = it - 1;
            返回;
        }

    循环 (; **to != '\0'; ++*to) {
        如果 (*in_string == 0 && **to == ' ') {
            返回;
        }

        如果 (**to == *in_string) {
            *in_string = 0;
            返回;
        }

        如果 (**to == '/') {
            如果 (*(*to - 1) == ' ') {
                *to -= 1;
                返回;
            }
        }
    }
}

空 sub_convert(常量 字符** from, 常量 字符** to, 字符** dst, 常量 字符* dstend, 整数* in_string) {
    常量 字符* copy_from = *from;
    path_type type = find_path_start_and_type(from, 假, *to);
    debug_printf("found type %d for path %s", type, copy_from);

    如果 (type == POSIX_PATH_LIST) {
        find_end_of_posix_list(to, in_string);
    }

    如果 (type == ROOTED_PATH) {
        find_end_of_rooted_path(from, to, in_string);
    }

    copy_to_dst(copy_from, *from, dst, dstend);

    如果 (type != NONE) {
        convert_path(from, *to, type, dst, dstend);
    }

    如果 (*dst != dstend) {
        **dst = **to;
        *dst += 1;
    }
}

常量 字符* convert(字符 *dst, size_t dstlen, 常量 字符 *src) {
    如果 (dst == NULL || dstlen == 0 || src == NULL) {
        返回 dst;
    }

    整数 need_convert = 假;
    循环 (常量 字符* it = src; *it != '\0'; ++it) {
        如果 (*it == '\\' || *it == '/') {
            need_convert = 真;
            中断;
        }
        如果 (isspace(*it)) {
            need_convert = 假;
            中断;
        }
    }

    字符* dstit = dst;
    字符* dstend = dst + dstlen;
    如果 (!need_convert) {
        copy_to_dst(src, NULL, &dstit, dstend);
        *dstit = '\0';
        返回 dst;
    }
    *dstend = '\0';

    常量 字符* srcit = src;
    常量 字符* srcbeg = src;

    整数 in_string = 假;

    循环 (; *srcit != '\0'; ++srcit) {
        如果 (*srcit == '\'' || *srcit == '"') {
            如果 (in_string == *srcit) {
                如果 (*(srcit + 1) != in_string) {
                    in_string = 0;
                }
            } 否则 {
                in_string = *srcit;
            }
            继续;
        }
    }

    sub_convert(&srcbeg, &srcit, &dstit, dstend, &in_string);
    如果 (!*srcit) {
      *dstit = '\0';
      返回 dst;
    }
    srcbeg = srcit + 1;
    循环 (; *srcit != '\0'; ++srcit) {
      继续;
    }
    copy_to_dst(srcbeg, srcit, &dstit, dstend);
    *dstit = '\0';

    /*if (dstit - dst < 2) {
        dstit = dst;
        copy_to_dst(src, NULL, &dstit, dstend);
        *dstit = '\0';
    }*/

    返回 dst;
}

空 copy_to_dst(常量 字符* from, 常量 字符* to, 字符** dst, 常量 字符* dstend) {
    循环 (; (*from != '\0') && (from != to) && (*dst != dstend); ++from, ++(*dst)) {
        **dst = *from;
    }
}

常量 字符** move(常量 字符** p, 整数 count) {
    *p += count;
    返回 p;
}

path_type find_path_start_and_type(常量 字符** src, 整数 recurse, 常量 字符* end) {
    常量 字符* it = *src;

    如果 (*it == '\0' || it == end) 返回 NONE;

    /*
     * Skip path mangling when environment indicates it.
     */
    常量 字符 *no_pathconv = getenv ("MSYS_NO_PATHCONV");

    如果 (no_pathconv) {
        *src = end;
        返回 NONE;
    }

    /* Let's not convert ~/.file to ~C:\msys64\.file */
    如果 (*it == '~') {
skip_p2w:
        *src = end;
        返回 NONE;
    }

    /*
     * Prevent Git's :file.txt and :/message syntax from beeing modified.
     */
    如果 (*it == ':')
        跳转 skip_p2w;

    当 (it != end && *it) {
        开关 (*it) {
        情况 '`':
        情况 '\'':
        情况 '*':
        情况 '?':
        情况 '[':
        情况 ']':
            跳转 skip_p2w;
        情况 '/':
            如果 (it + 1 < end && it[1] == '~')
                跳转 skip_p2w;
            中断;
        情况 ':':
            // Avoid mangling IPv6 addresses
            如果 (it + 1 < end && it[1] == ':')
                跳转 skip_p2w;

            // Leave Git's <rev>:./name syntax alone
            如果 (it + 1 < end && it[1] == '.') {
                如果 (it + 2 < end && it[2] == '/')
                    跳转 skip_p2w;
                如果 (it + 3 < end && it[2] == '.' && it[3] == '/')
                    跳转 skip_p2w;
            }
            中断;
        情况 '@':
            // Paths do not contain '@@'
            如果 (it + 1 < end && it[1] == '@')
                跳转 skip_p2w;
        }
        ++it;
    }
    it = *src;

    当 (!isalnum(*it) && !(0x80 & *it) && *it != '/' && *it != '\\' && *it != ':' && *it != '-' && *it != '.') {
        recurse = 真;
        it = ++*src;
        如果 (it == end || *it == '\0') 返回 NONE;
    }

    path_type result = NONE;

    如果 (it + 1 == end) {
        开关 (*it) {
        情况 '/':   返回 ROOTED_PATH ;
        默认:    返回 SIMPLE_WINDOWS_PATH;
        }
    }

    如果 (isalpha(*it) && *(it + 1) == ':') {
        如果 (*(it + 2) == '\\') {
            返回 SIMPLE_WINDOWS_PATH;
        }

        如果 (*(it + 2) == '/' && memchr(it + 2, ':', end - (it + 2)) == NULL) {
            返回 SIMPLE_WINDOWS_PATH;
        }

        如果 (*(it + 2) == '/' && memchr(it + 2, ';', end - (it + 2))) {
            返回 WINDOWS_PATH_LIST;
        }
    }

    如果 (*it == '.' && (*(it + 1) == '.' || *(it + 1) == '/') && memchr(it + 2, ':', end - (it + 2)) == NULL) {
        返回 RELATIVE_PATH;
    }

    如果 (*it == '/') {
        it += 1;

        如果 (isalpha(*it) && *(it + 1) == ':') {
            返回 ESCAPE_WINDOWS_PATH;
        }

        如果 (*it == '.' && *(it + 1) == '.') {
            返回 SIMPLE_WINDOWS_PATH;
        }

        如果 (*it == '/') {
            it += 1;
            开关(*it) {
              情况 ':': 返回 URL;
              情况 '/': 返回 ESCAPED_PATH;
            }
            如果 (memchr(it, '/', end - it))
              返回 UNC;
            否则
              返回 ESCAPED_PATH;
        }

        循环 (; *it != '\0' && it != end; ++it) {
            开关(*it) {
                情况 ':': {字符 ch = *(it + 1); 如果 (ch == '/' || ch == ':' || ch == '.') 返回 POSIX_PATH_LIST;} 返回 WINDOWS_PATH_LIST;
                情况 ';': 返回 WINDOWS_PATH_LIST;
            }
        }

        如果 (result != NONE) {
            返回 result;
        }

        返回 ROOTED_PATH;
    }

    整数 starts_with_minus = 0;
    整数 starts_with_minus_alpha = 0;
    整数 only_dots = *it == '.';
    整数 has_slashes = 0;
    如果 (*it == '-') {
      starts_with_minus = 1;
      it += 1;
      如果 (isalpha(*it)) {
        it += 1;
        starts_with_minus_alpha = 1;
        如果 (memchr(it, ';', end - it)) {
        	返回 WINDOWS_PATH_LIST;
        }
      }
    }

    循环 (常量 字符* it2 = it; *it2 != '\0' && it2 != end; ++it2) {
        字符 ch = *it2;
        如果 (starts_with_minus_alpha) {
            如果 (isalpha(ch) && (*(it2+1) == ':') && (*(it2+2) == '/')) {
                返回 SIMPLE_WINDOWS_PATH;
            }
            如果 (ch == '/'&& memchr(it2, ',', end - it2) == NULL) {
                *src = it2;
                返回 find_path_start_and_type(src, 真, end);
            }
            starts_with_minus_alpha = 0;
        }
        如果 (ch == '\'' || ch == '"')
            starts_with_minus = 假;
        如果 ((ch == '=') || (ch == ':' && starts_with_minus) || ((ch == '\'' || ch == '"') && result == NONE)) {
            *src = it2 + 1;
            返回 find_path_start_and_type(src, 真, end);
        }

        如果 (ch == ',' && starts_with_minus) {
            *src = it2 + 1;
            返回 find_path_start_and_type(src, 真, end);
        }

        如果 (ch == ':' && it2 + 1 != end) {
            it2 += 1;
            ch = *it2;
            如果 (ch == '/' || ch == ':' || ch == '.') {
                如果 (ch == '/' && *(it2 + 1) == '/') {
                    返回 URL;
                } 否则 {
                    如果 (!only_dots && !has_slashes)
                        跳转 skip_p2w;
                    返回 POSIX_PATH_LIST;
                }
            } 否则 如果 (memchr(it2, '=', end - it2) == NULL) {
                返回 SIMPLE_WINDOWS_PATH;
            }
        } 否则 如果 (ch != '.') {
            only_dots = 0;
            如果 (ch == '/' || ch == '\\')
                has_slashes = 1;
        }
    }

    如果 (result != NONE) {
        *src = it;
        返回 result;
    }

    返回 SIMPLE_WINDOWS_PATH;
}

空 convert_path(常量 字符** from, 常量 字符* to, path_type type, 字符** dst, 常量 字符* dstend) {
    开关(type) {
        情况 SIMPLE_WINDOWS_PATH: swp_convert(from, to, dst, dstend); 中断;
        情况 ESCAPE_WINDOWS_PATH: ewp_convert(from, to, dst, dstend); 中断;
        情况 WINDOWS_PATH_LIST: wpl_convert(from, to, dst, dstend); 中断;
        情况 RELATIVE_PATH: swp_convert(from, to, dst, dstend); 中断;
        情况 UNC: unc_convert(from, to, dst, dstend); 中断;
        情况 ESCAPED_PATH: ep_convert(from, to, dst, dstend); 中断;
        情况 ROOTED_PATH: rp_convert(from, to, dst, dstend); 中断;
        情况 URL: url_convert(from, to, dst, dstend); 中断;
        情况 POSIX_PATH_LIST: ppl_convert(from, to, dst, dstend); 中断;
        情况 NONE: // prevent warnings;
        默认:
                返回;
    }
}

空 swp_convert(常量 字符** from, 常量 字符* to, 字符** dst, 常量 字符* dstend) {
    copy_to_dst(*from, to, dst, dstend);
}

空 ewp_convert(常量 字符** from, 常量 字符* to, 字符** dst, 常量 字符* dstend) {
    *from += 1;
    unc_convert(from, to, dst, dstend);
}

空 wpl_convert(常量 字符** from, 常量 字符* to, 字符** dst, 常量 字符* dstend) {
    swp_convert(from, to, dst, dstend);
}

空 unc_convert(常量 字符** from, 常量 字符* to, 字符** dst, 常量 字符* dstend) {
    常量 字符* it = *from;
    循环 (; (*it != '\0' && it != to) && (*dst != dstend); ++it, ++(*dst)) {
        如果 (*it == '\\') {
            **dst = '/';
        } 否则 {
            **dst = *it;
        }
    }
}

空 ep_convert(常量 字符** from, 常量 字符* to, 字符** dst, 常量 字符* dstend) {
    ewp_convert(from, to, dst, dstend);
}

空 rp_convert(常量 字符** from, 常量 字符* to, 字符** dst, 常量 字符* dstend) {
    常量 字符* it = *from;
    常量 字符* real_to = to;

    如果 (*real_to == '\0')  {
        real_to -= 1;
        如果 (*real_to != '\'' && *real_to != '"') {
            real_to += 1;
        }
    }

    如果 (!is_special_posix_path(*from, real_to, dst, dstend)) {
        posix_to_win32_path(it, real_to, dst, dstend);
    }

    如果 (*dst != dstend && real_to != to) {
        **dst = *real_to;
        *dst += 1;
    }
}

空 url_convert(常量 字符** from, 常量 字符* to, 字符** dst, 常量 字符* dstend) {
    unc_convert(from, to, dst, dstend);
}

空 subp_convert(常量 字符** from, 常量 字符* end, 整数 is_url, 字符** dst, 常量 字符* dstend) {
    常量 字符* begin = *from;
    path_type type = is_url ? URL : find_path_start_and_type(from, 0, end);
    copy_to_dst(begin, *from, dst, dstend);

    如果 (type == NONE) {
        返回;
    }

    字符* start = *dst;
    convert_path(from, end, type, dst, dstend);

    如果 (!is_url) {
        循环 (; start != *dst; ++start) {
            如果 (*start == '/') {
                *start = '\\';
            }
        }
    }
}

空 ppl_convert(常量 字符** from, 常量 字符* to, 字符** dst, 常量 字符* dstend) {
    常量 字符 *orig_dst = *dst;
    常量 字符* it = *from;
    常量 字符* beg = it;
    整数 prev_was_simc = 0;
    整数 is_url = 0;
    循环 (; (*it != '\0' && it != to) && (*dst != dstend); ++it) {
        如果 (*it == ':') {
            如果 (prev_was_simc) {
                继续;
            }
            如果 (*(it + 1) == '/' && *(it + 2) == '/' && isalpha(*beg)) {
                is_url = 1;
                /* double-check: protocol must be alnum (or +) */
                循环 (常量 字符 *p = beg; p != it; ++p)
                    如果 (!isalnum(*p) && *p != '+') {
                        is_url = 0;
                        中断;
                    }
                如果 (is_url)
                    继续;
            }
            prev_was_simc = 1;
            subp_convert(&beg, it, is_url, dst, dstend);
            is_url = 0;

            如果 (*dst == dstend) {
                system_printf("Path cut off during conversion: %s\n", orig_dst);
                中断;
            }

            **dst = ';';
            *dst += 1;
        }

        如果 (*it != ':' && prev_was_simc) {
            prev_was_simc = 0;
            beg = it;
        }
    }

    如果 (!prev_was_simc) {
        subp_convert(&beg, it, is_url, dst, dstend);
    }
}

整数 is_special_posix_path(常量 字符* from, 常量 字符* to, 字符** dst, 常量 字符* dstend) {
    常量 字符 dev_null[] = "/dev/null";

    如果 ((to - from) == (大小(dev_null) - 1) && strncmp(from, "/dev/null", to - from) == 0) {
        copy_to_dst("nul", NULL, dst, dstend);
        返回 真;
    }
    返回 假;
}

空 posix_to_win32_path(常量 字符* from, 常量 字符* to, 字符** dst, 常量 字符* dstend) {
    如果 ( from != to ) {
        tmp_pathbuf tp;
        字符 *one_path = tp.c_get();
        strncpy(one_path, from, to-from);
        one_path[to-from] = '\0';

        path_conv conv (one_path, PC_NOFULL);
        如果 (conv.error)
        {
          set_errno(conv.error);
          copy_to_dst(one_path, NULL, dst, dstend);
        } 否则 {
          字符* win32_path = tp.c_get();
          stpcpy (win32_path, conv.get_win32 ());
          循环 (; (*win32_path != '\0') && (*dst != dstend); ++win32_path, ++(*dst)) {
             **dst = (*win32_path == '\\') ? '/' : *win32_path;
          }
        }
    }
}

