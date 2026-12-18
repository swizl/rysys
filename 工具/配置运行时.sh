#!/bin/bash
# 配置 新日月运行时（配置 + 构建 + Clang）
set -o pipefail
export MSYSTEM=MSYS
export PATH=/usr/bin:/bin:/d/msys2/mingw64/bin
export LANG=zh_CN.UTF-8
unset MAKEFLAGS
ROOT=$(cd "$(dirname "$0")/.." && pwd)
SRC="$ROOT/src/msys2-runtime"
BUILD="$ROOT/构建/中文"
LOG="$ROOT/工具/运行时配置.log"
: > "$LOG"

CMAKE_BIN="C:/tools/msys64/tmp/rysys-tools/cmake/bin/配置.exe"
NINJA_BIN="C:/tools/msys64/tmp/rysys-tools/构建.exe"
[ -x "$CMAKE_BIN" ] || CMAKE_BIN=配置
[ -x "$NINJA_BIN" ] || NINJA_BIN=构建

"$CMAKE_BIN" -G Ninja \
  -S "$SRC/winsup/rywin" \
  -B "$BUILD" \
  -DCMAKE_MAKE_PROGRAM="$NINJA_BIN" \
  -DCMAKE_TOOLCHAIN_FILE="$SRC/winsup/rywin/配置/工具链-clang-rywin.配置脚本" \
  >> "$LOG" 2>&1
rc=$?
echo "CONFIGURE_RC=$rc" >> "$LOG"
exit $rc