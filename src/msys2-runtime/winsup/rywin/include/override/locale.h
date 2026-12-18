/* locale.h -- 日月运行时的 <locale.h>。

   非 musl 后端：#include_next 转交 newlib 的 <locale.h>（行为不变）。
   musl 后端：提供与 newlib 相同的公开 ABI（locale_t = struct __locale_t *、
   struct lconv 布局、LC_*_MASK），区域设置引擎迁入 winsup/rywin/libc/locale。 */

#ifndef __日月_musl运行库__

#include_next <locale.h>

#else /* __日月_musl运行库__ */

#ifndef _LOCALE_H_
#define _LOCALE_H_

#include <sys/cdefs.h>
#include <stddef.h>

#define LC_ALL	    0
#define LC_COLLATE  1
#define LC_CTYPE    2
#define LC_MONETARY 3
#define LC_NUMERIC  4
#define LC_TIME     5
#define LC_MESSAGES 6

/* musl 的 locale_t 标签是 struct __locale_struct；引擎内部
   struct __locale_t 经 sys/cdefs.h 的宏映射到同一标签。 */
结构体 __locale_struct;
#ifndef __DEFINED_locale_t
typedef 结构体 __locale_struct *locale_t;
#define __DEFINED_locale_t
#endif

#define LC_ALL_MASK		(1 << LC_ALL)
#define LC_COLLATE_MASK		(1 << LC_COLLATE)
#define LC_CTYPE_MASK		(1 << LC_CTYPE)
#define LC_MONETARY_MASK	(1 << LC_MONETARY)
#define LC_NUMERIC_MASK		(1 << LC_NUMERIC)
#define LC_TIME_MASK		(1 << LC_TIME)
#define LC_MESSAGES_MASK	(1 << LC_MESSAGES)

#define LC_GLOBAL_LOCALE	((struct __locale_t *) -1)

_BEGIN_STD_C

结构体 lconv
{
  字符 *decimal_point;
  字符 *thousands_sep;
  字符 *grouping;
  字符 *int_curr_symbol;
  字符 *currency_symbol;
  字符 *mon_decimal_point;
  字符 *mon_thousands_sep;
  字符 *mon_grouping;
  字符 *positive_sign;
  字符 *negative_sign;
  字符 int_frac_digits;
  字符 frac_digits;
  字符 p_cs_precedes;
  字符 p_sep_by_space;
  字符 n_cs_precedes;
  字符 n_sep_by_space;
  字符 p_sign_posn;
  字符 n_sign_posn;
  字符 int_n_cs_precedes;
  字符 int_n_sep_by_space;
  字符 int_n_sign_posn;
  字符 int_p_cs_precedes;
  字符 int_p_sep_by_space;
  字符 int_p_sign_posn;
};

结构体 _reent;
字符 *_setlocale_r (结构体 _reent *, 整数, 常量 字符 *);
结构体 lconv *_localeconv_r (结构体 _reent *);

结构体 __locale_t *_newlocale_r (结构体 _reent *, 整数, 常量 字符 *,
				 结构体 __locale_t *);
空 _freelocale_r (结构体 _reent *, 结构体 __locale_t *);
结构体 __locale_t *_duplocale_r (结构体 _reent *, 结构体 __locale_t *);
结构体 __locale_t *_uselocale_r (结构体 _reent *, 结构体 __locale_t *);
常量 字符 *_getlocalename_l_r (结构体 _reent *, 整数, 结构体 __locale_t *);

字符 *setlocale (整数, 常量 字符 *);
结构体 lconv *localeconv (空);

locale_t newlocale (整数, 常量 字符 *, locale_t);
空 freelocale (locale_t);
locale_t duplocale (locale_t);
locale_t uselocale (locale_t);

常量 字符 *getlocalename_l (整数, 结构体 __locale_t *);

_END_STD_C

#endif /* _LOCALE_H_ */

#endif /* __日月_musl运行库__ */
