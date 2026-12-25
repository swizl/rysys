/* ry_builtins_shim.c -- compiler-rt builtins 与日月运行时之间的兼容垫片。
 *
 * 只在构建 新日月.dll 时作为额外对象参与链接，解决上游由 mingw/cygwin
 * 其它库提供、而本移植用 musl + compiler-rt 组合时缺失的符号：
 *
 * 1) __mingw_fprintf: compiler-rt 的 eprintf.c / emutls.c 在 Windows 目标下
 *    无条件调用 MinGW 扩展的 __mingw_fprintf（MSVCRT 兼容入口）。musl 只有
 *    标准 fprintf，这里直接转调 fprintf（musl 的 stdio 本身即完整实现）。
 *
 * 2) __compilerrt_abort_impl: compiler-rt 带溢出检查的内建（absv/addv/
 *    mulv 系列）在检测到溢出时调用此钩子；compiler-rt 自己的实现又依赖一堆
 *    宿主编译期选择的 CRT 入口。日月运行时本身就有 abort()，直接转调。
 *
 * 3) _alloca = __alloca 是 rywin.din 声明的 DLL 导出别名，上游由 GCC 运行时
 *    提供 __alloca（编译器生成的栈探测分配）。clang/LLVM 下 alloca 由后端
 *    直接发栈调整指令与 ___chkstk（compiler-rt 的 chkstk.S.obj），不存在
 *    __alloca 符号；但 def 里的 "_alloca = __alloca" 会强制 lld 从根对象
 *    解析 __alloca，故在此给出真实的 C 实现（__builtin_alloca 会自动生成
 *    chkstk 探测 + 栈指针调整），让该导出别名有落点。
 *
 * 注意：本文件的注释一律用 ASCII 标点（不要在注释里写星号+斜杠组合以外的
 * 中文标点序列），历史上注释内的星号序列曾提前结束块注释。
 */

/* 本目标的 musl 头不做自包含：stdio.h 需要先有 size_t，
 * stdlib.h 需要先有 wchar_t（其它 winsup 源文件统一经 winsup.h 间接拿到）。 */
#include <stddef.h>
#include <stdarg.h>
#ifndef __cplusplus
typedef __WCHAR_TYPE__ wchar_t;
#endif
#include <stdio.h>
#include <stdlib.h>

/* compiler-rt（Windows 目标）期望的 MinGW 风格格式化入口。
 * 签名与 int fprintf(FILE *, const char *, ...) 完全一致。
 *
 * 注意 eprintf.c.obj 里的引用是 `__imp___acrt_iob_func`（dllimport 修饰），
 * 它不是普通 fprintf 路径，而是 compiler-rt 直接拿 stderr 时走的 UCRT 入口。
 * 本移植的 musl 把 stderr 实现为可写的 FILE*（见 musl 的 stdio/stderr.c），
 * 因此这里用同名（无 dllimport 声明）的普通定义满足链接；链接器对
 * “对象期望 __imp_X 而库里只有 X” 的情况会自动生成导入桩（本目标为本地
 * 链接，最终都进入 新日月.dll）。返回 FILE* 与 UCRT 原型一致。 */
FILE *
__acrt_iob_func (unsigned int idx)
{
  /* 0=stdin 1=stdout 2=stderr；musl 头里它们是外部符号而非函数。 */
  switch (idx)
    {
    case 0: return stdin;
    case 1: return stdout;
    default: return stderr;
    }
}

int
__mingw_fprintf (FILE *stream, const char *format, ...)
{
  va_list ap;
  va_start (ap, format);
  int ret = vfprintf (stream, format, ap);
  va_end (ap);
  return ret;
}

/* compiler-rt 溢出内建的中止钩子：参数依次为文件名、行号、函数名。
 * 直接走 musl abort()，由日月运行时的 abort 实现负责终止进程。 */
void
__compilerrt_abort_impl (const char *file, int line, const char *function)
{
  (void) file;
  (void) line;
  (void) function;
  abort ();
}

/* 提供 __alloca 实体，供 rywin.din 的 "_alloca = __alloca" 导出别名解析。
 * 用 size ? size : 1 避免零尺寸分配的边角行为；__builtin_alloca 生成的
 * 栈探测调用就是 compiler-rt 的 ___chkstk。 */
void *
__alloca (unsigned long size)
{
  return __builtin_alloca (size ? size : 1);
}
