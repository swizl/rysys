#!/bin/bash
# 用 clang 交叉编译 musl 1.2.5 为 PE 静态库（rysys 移植层）。
#
# 用法：build_musl.sh [输出目录]
#   默认输出到 <仓库根>/.build/musl（ASCII 路径，避免 clang 在中文路径下的编码问题）
#   可用环境变量 TARGET 覆盖目标三元组（默认 x86_64-pc-riyue，必须与运行时 DLL 一致；
#   x86_64-w64-windows-gnu 是 LLP64，long 只有 4 字节，与日月的 LP64 ABI 不兼容）
#
# 产物：
#   <输出目录>/lib/libc.a        静态库
#   <输出目录>/lib/start.o        PE 入口（合成 argv/envp/auxv）
#   <输出目录>/lib/stub.o         ___chkstk_ms 等辅助符号 + 崩溃诊断
#   <输出目录>/lib/ry_syscall.o   Win32 syscall 垫片
#   <输出目录>/lib/setjmp_win64.o Win64 setjmp/longjmp
#   <输出目录>/lib/rywin_shim.o   msvcrt 兼容函数（_wfopen/_wspawnlp 等）
#   <输出目录>/lib/emutls.o       emulated TLS（__emutls_get_address）
#   <输出目录>/include/…         安装好的 musl 头文件
#   <输出目录>/win32/…           Win32 兼容头（windows.h 等）
set -u
export MSYS2_ARG_CONV_EXCL='*'

RYWIN=$(cd "$(dirname "$0")" && pwd)
MUSL=$(cd "$RYWIN/../musl" && pwd)
OUT=${1:-$(cd "$RYWIN/../.." && pwd)/.build/musl}
TARGET=${TARGET:-x86_64-w64-windows-gnu}

CC=${CC:-clang}
AR=${AR:-llvm-ar}
CLANGINC=$("$CC" -print-resource-dir 2>/dev/null)/include

mkdir -p "$OUT/obj_all" "$OUT/obj/include/bits" "$OUT/obj/src/internal" "$OUT/lib" "$OUT/include/bits"

# ---- 生成配置头 ----
sed -f "$MUSL/tools/mkalltypes.sed" "$RYWIN/bits/alltypes.h.in" "$MUSL/include/alltypes.h.in" \
    > "$OUT/obj/include/bits/alltypes.h" || exit 1
cp "$MUSL/arch/x86_64/bits/syscall.h.in" "$OUT/obj/include/bits/syscall.h"
sed -n -e s/__NR_/SYS_/p < "$MUSL/arch/x86_64/bits/syscall.h.in" >> "$OUT/obj/include/bits/syscall.h"
printf '#define VERSION "1.2.5"\n' > "$OUT/obj/src/internal/version.h"

# 可复现（P1-2 双独立构建哈希比对）：-禁增量链接兼容 等价
# -mno-incremental-linker-compatible，让 clang 把每个 COFF .o 的
# TimeDateStamp 头字段置 0；否则偏移 4..7 写入编译时刻，两次构建的
# start.o/*.o/libc.a 必然不同。归档侧用 crsD（确定性成员头）。
CFLAGS="--目标=$TARGET -标准=c99 -优化1 -静默警告 -无标准包含 -自由环境 -禁内建 \
 -禁栈保护 -禁严格别名 -禁异步展开表 -禁增量链接兼容 -定_XOPEN_SOURCE=700 \
 -包$RYWIN/include -包$MUSL/arch/x86_64 -包$MUSL/arch/generic -包$OUT/obj/src/internal \
 -包$MUSL/src/include -包$MUSL/src/internal -包$OUT/obj/include -包$MUSL/include -系统包含 $CLANGINC"

compile_one() {
    local f=$1
    local o=$2
    "$CC" $CFLAGS -仅编译 "$f" -输出 "$o" 2> "$OUT/err/$(basename "$o").log" \
        || echo "$f" >> "$OUT/failed.txt"
}

mkdir -p "$OUT/err"
: > "$OUT/failed.txt"
# BusyBox ash 不支持进程替换与 wait -n，改用源文件清单 + 每 8 个一批同步等待
find "$MUSL/src" -name '*.c' ! -path '*/ldso/*' \
    | grep -v -E '/(aarch64|arm|i386|x32|mips|mips64|mipsn32|powerpc|powerpc64|s390x|riscv32|riscv64|loongarch64|or1k|m68k|microblaze|sh)/' \
    > "$OUT/srcs.txt"
RUNNING=0
while IFS= read -r f; do
    base=$(echo "$f" | sed "s#$MUSL/##; s#/#_#g; s#\.c\$#.o#")
    compile_one "$f" "$OUT/obj_all/$base" &
    RUNNING=$((RUNNING + 1))
    if [ "$RUNNING" -ge 8 ]; then
        wait
        RUNNING=0
    fi
done < "$OUT/srcs.txt"
wait

if [ -s "$OUT/failed.txt" ]; then
    echo "以下源文件编译失败（错误见 $OUT/err/*.log）：" >&2
    cat "$OUT/failed.txt" >&2
    exit 1
fi

find "$OUT/obj_all" -name '*.o' | sort > "$OUT/objs.rsp"
# crsD：D=deterministic，归档成员头 mtime/uid/gid/mode 归一（与启动库一致）。
"$AR" crsD "$OUT/lib/libc.a" "@$OUT/objs.rsp" || exit 1

# ---- 移植层对象 ----
"$CC" $CFLAGS -仅编译 "$RYWIN/ry_syscall.c" -输出 "$OUT/lib/ry_syscall.o" || exit 1
"$CC" $CFLAGS -仅编译 "$RYWIN/start.c" -输出 "$OUT/lib/start.o" || exit 1
"$CC" $CFLAGS -仅编译 "$RYWIN/stub.c" -输出 "$OUT/lib/stub.o" || exit 1
# Win64 的 setjmp/longjmp（musl 自带的是 SysV 汇编，COFF 下不可用）
"$CC" "--目标=$TARGET" -优化1 -静默警告 -禁增量链接兼容 -仅编译 "$RYWIN/setjmp_win64.c" -输出 "$OUT/lib/setjmp_win64.o" || exit 1
# msvcrt 兼容 shim（_wfopen/_wspawnlp/_cwait/_beginthreadex 等）
"$CC" $CFLAGS -包"$RYWIN/win32" -仅编译 "$RYWIN/win32/rywin_shim.c" -输出 "$OUT/lib/rywin_shim.o" || exit 1
# clang 在本目标上把 _Thread_local 降级为 emulated TLS
# 注意：不能用 $CFLAGS 里的 -I$MUSL/src/include / -I$MUSL/src/internal ——
# musl 内部 features.h 会把 weak 定义成宏，emutls.c 的 __weak__ 属性会编译失败
# （失败时 clang 会删掉旧产物，链接期表现为 "could not open emutls.o"）。
"$CC" "--目标=$TARGET" -标准=c99 -优化1 -静默警告 -无标准包含 -自由环境 -禁内建 \
    -禁栈保护 -禁严格别名 -禁异步展开表 -禁增量链接兼容 -定RY_EMUTLS_USE_POSIX \
    -定_XOPEN_SOURCE=700 -包"$RYWIN/include" -包"$MUSL/arch/x86_64" -包"$MUSL/arch/generic" \
    -包"$OUT/obj/src/internal" -包"$OUT/obj/include" -包"$MUSL/include" -系统包含 "$CLANGINC" \
    -仅编译 "$RYWIN/third_party/emutls.c" -输出 "$OUT/lib/emutls.o" || exit 1

# ---- 安装头文件 ----
cp "$OUT/obj/include/bits/alltypes.h" "$OUT/obj/include/bits/syscall.h" "$OUT/include/bits/"
cp "$MUSL/arch/generic/bits/"*.h "$OUT/include/bits/" 2>/dev/null
cp "$MUSL/arch/x86_64/bits/"*.h "$OUT/include/bits/" 2>/dev/null
cp -r "$MUSL/include/." "$OUT/include/"
cp "$RYWIN/include/syscall_arch.h" "$RYWIN/include/pthread_arch.h" "$OUT/include/"
# 覆盖 jmp_buf 布局（Win64 需保存 rdi/rsi 与 xmm6-15）
cp "$RYWIN/bits/setjmp.h" "$OUT/include/bits/setjmp.h"
# Win32 兼容头（windows.h / winsock2.h / ...），仅供 _WIN32 分支的 C 代码使用
mkdir -p "$OUT/win32"
cp "$RYWIN/win32/"*.h "$OUT/win32/"
# 运行时用到 <immintrin.h>，其依赖的 x86 intrinsics 头来自 clang 资源目录
# （mm_malloc.h 用移植层自己的版本，见 win32/mm_malloc.h）
cp "$CLANGINC/"*intrin*.h "$OUT/win32/" 2>/dev/null

echo "musl libc.a -> $OUT/lib/libc.a"
