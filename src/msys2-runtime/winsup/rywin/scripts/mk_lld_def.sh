#!/bin/sh
# mk_lld_def.sh - 把 gendef 生成的 rywin.def 转成 lld / llvm-dlltool 可用的 def。
#
# 用法：mk_lld_def.sh <生成目录> <DLL 文件名>
#
# 原实现是一条内联命令：`sed ... | iconv -f UTF-8 -t GBK > 文件`。两个问题：
#  1. 本机 iconv（busybox）不支持 GBK（报 destination charset GBK: Invalid argument）；
#  2. 把含 `>` 的整串命令交给 `bash -c` 时，CMake 把空格转义成 `\ `，
#     重定向目标因此带上前导空格，变成相对路径，报
#     “can't create  /路径: nonexistent directory”。
# 所以改由本脚本生成，字节级重写 LIBRARY 名字。

d="$1"
name="$2"

# 与 GNU ld 的差异修正：
#  - `LIBRARY "...dll" BASE=0x...` 里的 BASE 属性 lld 不认（改用 --image-base）；
#  - `导出名 = 内部名@N` 的 stdcall 去装饰 lld 不做，这里统一去掉 @N。
sed -e 's/ BASE=0x[0-9a-fA-F]*//' \
    -e 's/= \([A-Za-z0-9_]*\)@[0-9]*/= \1/' \
    "$d/rywin.def" > "$d/rywin-lld.def.tmp" || exit 1

{
  if [ "$name" = "新日月.dll" ]; then
    # LIBRARY 名会原样写进 PE 导入表；窄字符串导入名由系统按 ANSI 代码页（GBK）
    # 解释，中文 DLL 名必须写成 GBK 字节，否则加载时变成非法文件名。
    # 新=D0C2 日=C8D5 月=D4C2（printf 的 \NNN 为八进制）。
    printf 'LIBRARY "'
    printf '\320\302\310\325\324\302.dll'
    printf '"\n'
  else
    # ASCII 产物名：沿用 def 第一行（BASE 已被上面的 sed 去掉）。
    sed -n '1p' "$d/rywin-lld.def.tmp"
  fi
  sed 1d "$d/rywin-lld.def.tmp"
  # musl 后端额外导出：客户端用 musl 头编译时直接引用这些符号
  # （stdout/stderr/stdin 是 musl stdio 的 FILE* 常量，errno 走
  # __errno_location，assert 走 __assert_fail），newlib 的头把它们展开成宏，
  # 因此只在 musl 模式导出。
  printf 'stdout DATA\nstderr DATA\nstdin DATA\n__errno_location\n__assert_fail\n'
} > "$d/rywin-lld.def"

rm -f "$d/rywin-lld.def.tmp"
