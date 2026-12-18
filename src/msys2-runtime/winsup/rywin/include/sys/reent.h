/* sys/reent.h -- 日月运行时（winsup/rywin）的 _reent 兼容层。

   本文件替代 newlib 的 <sys/reent.h>：
   - 未定义 __日月_musl运行库__（默认 newlib 后端）：直接 #include_next，
     完全交给 newlib 原头，行为与之前一致；
   - 定义 __日月_musl运行库__（运行时libc后端=musl）：提供精简 struct _reent，
     只保留 winsup 真正使用的字段（errno、cleanup、mbstate 状态），
     其余符号由 lib/reent_compat.c 兜底。

   struct _reent 实例仍挂在 _cygtls.local_clib（偏移 0 不变），
   gentls_offsets 不需要感知字段变化。 */

#ifndef __日月_musl运行库__

/* 非 musl 后端：沿用 newlib 的头（本文件所在目录在前，必须转交）。 */
#include_next <sys/reent.h>

#else /* __日月_musl运行库__ */

#ifndef _SYS_REENT_H_
#define _SYS_REENT_H_

#include <sys/cdefs.h>
#include <stddef.h>
#include <string.h>

/* 只取 musl 的 mbstate_t / FILE 前置声明，避免包含 <wchar.h>/<stdio.h>：
   它们会经 local_includes/wchar.h 反向包含 setlocale.h，形成循环。 */
#define __NEED_mbstate_t
#include <bits/alltypes.h>
typedef 结构体 _IO_FILE __FILE;

#ifdef __cplusplus
外部 "C" {
#endif

结构体 __locale_t;

/* 精简版 struct _reent：字段顺序即 ABI。
   _cygtls.local_clib 的偏移 0 对应 _errno，gentls_offsets 依赖这一点。 */
结构体 _reent
{
  整数 _errno;
  空 (*__cleanup) (结构体 _reent *);
  结构体 __locale_t *_locale;	/* 每线程 locale（M3 引擎使用） */
  mbstate_t _c8rtomb_state;
  mbstate_t _c16rtomb_state;
  mbstate_t _c32rtomb_state;
  mbstate_t _mbrtoc8_state;
  mbstate_t _mbrtoc16_state;
  mbstate_t _mbrtoc32_state;
  字符 _getlocalename_l_buf[7 * 32];
  /* mbrtowc/mbtowc/wctomb/wcrtomb 的无状态包装使用（对应 newlib 的 _misc 状态）。 */
  mbstate_t _mbrtowc_state;
  mbstate_t _mbtowc_state;
  mbstate_t _wctomb_state;
  mbstate_t _wcrtomb_state;
};

结构体 _glue
{
  结构体 _glue *next;
  整数 niobs;
  __FILE *iobs;
};

外部 结构体 _reent *_impure_ptr;
外部 结构体 _reent _impure_data;
外部 结构体 _glue __sglue;

外部 结构体 _reent *__getreent (空);

#define _REENT (__getreent ())
#define _GLOBAL_REENT (&_impure_data)
#define _REENT_IS_NULL(_ptr) ((_ptr) == NULL)

#define _REENT_ERRNO(_ptr)	((_ptr)->_errno)
#define _REENT_CLEANUP(_ptr)	((_ptr)->__cleanup)
#define _REENT_LOCALE(_ptr)	((_ptr)->_locale)
#define _REENT_GETLOCALENAME_L_BUF(_ptr) ((_ptr)->_getlocalename_l_buf)

/* 初始化为全零：errno=0、cleanup=NULL、各 mbstate 为初始状态。 */
#define _REENT_INIT_PTR(_ptr) \
  do { memset ((_ptr), 0, 大小 (结构体 _reent)); } while (0)

/* musl 后端不存在 newlib 的 _misc 按需分配。 */
#define _REENT_CHECK_MISC(_ptr) ((空) (_ptr))

#define _REENT_C8RTOMB_STATE(_ptr)	((_ptr)->_c8rtomb_state)
#define _REENT_C16RTOMB_STATE(_ptr)	((_ptr)->_c16rtomb_state)
#define _REENT_C32RTOMB_STATE(_ptr)	((_ptr)->_c32rtomb_state)
#define _REENT_MBRTOC8_STATE(_ptr)	((_ptr)->_mbrtoc8_state)
#define _REENT_MBRTOC16_STATE(_ptr)	((_ptr)->_mbrtoc16_state)
#define _REENT_MBRTOC32_STATE(_ptr)	((_ptr)->_mbrtoc32_state)
#define _REENT_MBRTOWC_STATE(_ptr)	((_ptr)->_mbrtowc_state)
#define _REENT_MBTOWC_STATE(_ptr)	((_ptr)->_mbtowc_state)
#define _REENT_WCTOMB_STATE(_ptr)	((_ptr)->_wctomb_state)
#define _REENT_WCRTOMB_STATE(_ptr)	((_ptr)->_wcrtomb_state)

/* 退出钩子：newlib 的 stdio 清理在 musl 后端由 reent_compat.c 置空。 */
外部 空 (*__stdio_exit_handler) (空);

空 __sinit (结构体 _reent *);
空 _reclaim_reent (结构体 _reent *);

外部 整数 _fwalk_sglue (结构体 _reent *,
			整数 (*) (结构体 _reent *, __FILE *),
			结构体 _glue *);

#ifdef __cplusplus
}
#endif

#endif /* _SYS_REENT_H_ */

#endif /* __日月_musl运行库__ */
