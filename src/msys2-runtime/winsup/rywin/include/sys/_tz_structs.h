/* sys/_tz_structs.h

   本文件属于日月运行时移植层（原 Cygwin 版权，Cygwin license，见 CYGWIN_LICENSE）。

   newlib 的 <sys/_tz_structs.h> 定义时区规则表 __tzrule/__tzinfo 的布局，
   tzcode/localtime_wrapper.c 与 lib/reent_compat.c 都要用。musl 后端没有
   newlib 头，因此在这里提供同样的布局；字段顺序与类型必须与
   lib/reent_compat.c 中的 ry_tzrule_type/ry_tzinfo_type 完全一致。 */

#ifndef __RYWIN_SYS__TZ_STRUCTS_H__
#define __RYWIN_SYS__TZ_STRUCTS_H__

#include <sys/types.h>

结构体 __tzrule_struct
{
  字符 ch;
  整数 m;
  整数 n;
  整数 d;
  整数 s;
  time_t change;
  长整型 offset;
};

结构体 __tzinfo_struct
{
  整数 __tznorth;
  整数 __tzyear;
  结构体 __tzrule_struct __tzrule[2];
};

类型定义 结构体 __tzrule_struct __tzrule_type;
类型定义 结构体 __tzinfo_struct __tzinfo_type;

/* 规则表访问器：newlib 由 libc/time/gettzinfo.c 提供，musl 后端由
   lib/reent_compat.c 提供。localtime_wrapper.c 通过它取当前时区规则。 */
__tzinfo_type *__gettzinfo (空);

#endif /* __RYWIN_SYS__TZ_STRUCTS_H__ */
