#!/bin/bash
# musl 原型 DLL 冒烟：编译“加载探针”，LoadLibrary/GetProcAddress/FreeLibrary ×3。
#
# 用法：musl_dll_冒烟.sh <musl 构建目录>
#   目录需含 lib/libc.a、lib/start.o 等（先跑 build_musl.sh / build_musl_dll.sh）。
set -u
export MSYS2_ARG_CONV_EXCL='*'

SRC=$(cd "$(dirname "$0")/.." && pwd -W)
OUT=${1:-}
TARGET=${TARGET:-x86_64-pc-riyue}
CC=${CC:-clang}
LD=${LD:-ld.lld}

if [ -z "$OUT" ] || [ ! -f "$OUT/lib/libc.a" ]; then
    echo "用法：musl_dll_冒烟.sh <musl 构建目录>（目录内需有 lib/libc.a）" >&2
    exit 2
fi
if [ ! -f "$OUT/musl原型.dll" ]; then
    echo "缺少 $OUT/musl原型.dll：先运行 build_musl_dll.sh \"$OUT\"" >&2
    exit 2
fi

# 探针宿主用 musl 静态链接（客户端同款），只用到 kernel32 的加载 API。
"$CC" "--目标=$TARGET" -标准=gnu11 -优化1 -静默警告 -无标准包含 -定_WIN32 \
    -包"$OUT/include" -包"$OUT/win32" \
    -仅编译 "$SRC/测试/加载探针.c" -输出 "$OUT/加载探针.o" || exit 3

"$LD" -机 i386pep -入口 musl_entry -栈 67108864 \
    "$OUT/加载探针.o" \
    "$OUT/lib/start.o" "$OUT/lib/stub.o" "$OUT/lib/ry_syscall.o" \
    "$OUT/lib/setjmp_win64.o" "$OUT/lib/emutls.o" "$OUT/lib/rywin_shim.o" \
    "$OUT/lib/libc.a" \
    -库路径D:/msys2/mingw64/lib -库kernel32 -库advapi32 -库shell32 -库ws2_32 \
    -输出 "$OUT/加载探针.exe" || exit 4

cd "$OUT" || exit 5
./加载探针.exe musl原型.dll > 探针.log 2>&1
rc=$?
cat 探针.log

if [ "$rc" -ne 0 ]; then
    echo "失败：加载探针退出码 $rc" >&2
    exit 6
fi
if ! grep -q "PASS: musl DLL 探针 3/3" 探针.log; then
    echo "失败：未看到 PASS" >&2
    exit 7
fi
# DLL 的 printf 不带换行，能在日志里出现说明 PROCESS_DETACH 时确实冲刷了 stdio。
if ! grep -q "probe: printf ok" 探针.log; then
    echo "失败：DLL 的 printf 输出未冲刷（检查 __stdio_exit）" >&2
    exit 8
fi
if [ "$(grep -c 'probe: fprintf ok' 探针.log)" -ne 3 ]; then
    echo "失败：fprintf 输出次数不是 3" >&2
    exit 9
fi
echo "musl DLL 冒烟：通过"
