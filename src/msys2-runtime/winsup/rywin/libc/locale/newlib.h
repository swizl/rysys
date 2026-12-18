/* newlib.h -- 迁入 winsup 的 locale 引擎所需的最小 newlib 配置宏。

   原 newlib.h 由 newlib 的 configure 生成；locale 引擎只用到 _MB_CAPABLE，
   其余多字节/区域设置开关由 cygwin 的 config.h（__HAVE_LOCALE_INFO__ 等）提供。
   放在 libc/locale/ 内以 "newlib.h" 形式被各源文件包含。 */

#ifndef __NEWLIB_H__
#define __NEWLIB_H__ 1

#define _MB_CAPABLE 1
#define _MB_EXTENDED_CHARSETS_ALL 1
/* 与 newlib 的 <sys/config.h> 保持一致。 */
#define _MB_EXTENDED_CHARSETS_ISO 1
#define _MB_EXTENDED_CHARSETS_WINDOWS 1

/* 以下宏原本来自 newlib 的 <sys/config.h> -> <rywin/config.h>；
   musl 后端没有 <sys/config.h>，由本头补齐 locale 引擎所需部分。 */
#define __HAVE_LOCALE_INFO__ 1
#define __HAVE_LOCALE_INFO_EXTENDED__ 1
#define _WANT_C99_TIME_FORMATS 1

#ifndef DEFAULT_LOCALE
#define DEFAULT_LOCALE "C.UTF-8"
#endif

#ifndef __EXPORT
#define __EXPORT
#endif
#ifndef __IMPORT
#define __IMPORT
#endif

#endif /* __NEWLIB_H__ */
