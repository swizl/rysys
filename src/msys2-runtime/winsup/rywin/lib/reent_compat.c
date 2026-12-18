/* reent_compat.c -- musl 后端的 _reent 兼容层实现。

   仅在定义 __日月_musl运行库__（运行时libc后端=musl）时参与构建；
   newlib 后端下本文件是空编译单元，符号仍由 newlib libc.a 提供。

   这里只做最低限度兜底：newlib 的 per-thread _reent 初始化/回收/stdio 清理
   在 musl 后端没有对应物，保留同名符号让 winsup 的调用点原样编译，
   行为上等价于“无 newlib stdio 状态”。 */

#ifdef __日月_musl运行库__

#include <sys/reent.h>
#include <string.h>
#include <time.h>

/* 全局 _reent：per_process.impure_ptr 指向它，语义与 newlib 一致。 */
结构体 _reent _impure_data;
结构体 _reent *_impure_ptr = &_impure_data;

/* newlib 导出的默认 reent（reent_data DATA）；应用可能直接引用。 */
结构体 _reent reent_data;

/* newlib 的 __errno()：返回当前线程 reent 的 errno 位置。 */
整数 *
__errno (空)
{
  返回 &_REENT->_errno;
}

/* newlib libc/time/gettzinfo.c：共享时区规则表。
   布局必须与 <sys/_tz_structs.h> 一致（localtime_wrapper.c 使用）。 */
类型定义 结构体
{
  字符 ch;
  整数 m;
  整数 n;
  整数 d;
  整数 s;
  time_t change;
  长整型 offset;
} ry_tzrule_type;

类型定义 结构体
{
  整数 __tznorth;
  整数 __tzyear;
  ry_tzrule_type __tzrule[2];
} ry_tzinfo_type;

静态 ry_tzinfo_type ry_tzinfo = {1, 0,
    { {'J', 0, 0, 0, 0, (time_t) 0, 0L },
      {'J', 0, 0, 0, 0, (time_t) 0, 0L } }
};

ry_tzinfo_type *
__gettzinfo (空)
{
  返回 &ry_tzinfo;
}

/* newlib 在退出时调用的 stdio 清理钩子；musl 后端不需要。 */
空 (*__stdio_exit_handler) (空);

结构体 _glue __sglue;

空
__sinit (结构体 _reent *r)
{
  如果 (r)
    memset (r, 0, 大小 (*r));
}

空
_reclaim_reent (结构体 _reent *r)
{
  (空) r;
}

整数
_fwalk_sglue (结构体 _reent *r, 整数 (*fn) (结构体 _reent *, __FILE *),
	      结构体 _glue *g)
{
  /* musl 后端没有 newlib 的 FILE 链；setmode 的文件级标志由 fdtab 维护。 */
  (空) r;
  (空) fn;
  (空) g;
  返回 0;
}

#endif /* __日月_musl运行库__ */
