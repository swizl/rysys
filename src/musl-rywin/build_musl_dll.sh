#!/bin/bash
# 用已构建好的 musl 静态库链接 DLL 版 libc 骨架（M1 原型，不含 winsup）。
#
# 用法：build_musl_dll.sh [musl 构建目录] [输出 DLL 名]
#   默认输出到 <musl 构建目录>/musl原型.dll
#   前置：先跑 build_musl.sh（同目录下要有 lib/libc.a 与 obj/ 配置头）
#
# 与 build_musl.sh 的区别：不链 start.o（那是 exe 入口 musl_entry），
# 入口改为本目录 dll/ry_dllmain.c 提供的 _DllMainCRTStartup。
set -u
export MSYS2_ARG_CONV_EXCL='*'

RYWIN=$(cd "$(dirname "$0")" && pwd)
MUSL=$(cd "$RYWIN/../musl" && pwd)
OUT=${1:-$(cd "$RYWIN/../.." && pwd)/.build/musl}
DLL_NAME=${2:-musl原型.dll}
DLL_SRC=$RYWIN/dll
TARGET=${TARGET:-x86_64-pc-riyue}

CC=${CC:-clang}
LD=${LD:-ld.lld}
CLANGINC=$("$CC" -print-resource-dir 2>/dev/null)/include

if [ ! -f "$OUT/lib/libc.a" ]; then
    echo "缺少 $OUT/lib/libc.a：先运行 build_musl.sh \"$OUT\"" >&2
    exit 1
fi

CFLAGS="--目标=$TARGET -标准=c99 -优化1 -静默警告 -无标准包含 -自由环境 -禁内建 \
 -禁栈保护 -禁严格别名 -禁异步展开表 -定_XOPEN_SOURCE=700 \
 -包$RYWIN/include -包$MUSL/arch/x86_64 -包$MUSL/arch/generic -包$OUT/obj/src/internal \
 -包$MUSL/src/include -包$MUSL/src/internal -包$OUT/obj/include -包$MUSL/include \
 -包$DLL_SRC -系统包含 $CLANGINC"

mkdir -p "$OUT/dll"
OBJS=""
for f in "$DLL_SRC"/*.c; do
    o="$OUT/dll/$(basename "${f%.c}").o"
    "$CC" $CFLAGS -仅编译 "$f" -输出 "$o" || exit 1
    OBJS="$OBJS $o"
done

# PE 的 DLL 入口直接指到自备的 _DllMainCRTStartup；不链接 crt2.o。
"$LD" -机 i386pep -共享 -无时间戳 -动态基址 \
    -入口 _DllMainCRTStartup \
    -输出 "$OUT/$DLL_NAME" $OBJS \
    "$OUT/lib/stub.o" "$OUT/lib/setjmp_win64.o" "$OUT/lib/ry_syscall.o" \
    "$OUT/lib/rywin_shim.o" "$OUT/lib/emutls.o" "$OUT/lib/libc.a" \
    -库路径"${W32API_LIB:-/src/sysroot/usr/lib/w32api}" \
    -库kernel32 -库advapi32 -库shell32 -库ws2_32 || exit 1

echo "musl DLL -> $OUT/$DLL_NAME"
