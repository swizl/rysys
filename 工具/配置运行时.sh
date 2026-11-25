#!/bin/bash
# 配置 msys2-runtime（CMake + Ninja + Clang）
set -o pipefail
export MSYSTEM=MSYS
export PATH=/usr/bin:/bin:/c/tools/msys64/mingw64/bin
export LANG=zh_CN.UTF-8
unset MAKEFLAGS
SRC=D:/src/rysys/src/msys2-runtime
BUILD=D:/src/rysys/构建/中文
LOG=/d/src/rysys/工具/运行时配置.log
: > "$LOG"

CMAKE_BIN="C:/tools/msys64/tmp/rysys-tools/cmake/bin/配置.exe"
NINJA_BIN="C:/tools/msys64/tmp/rysys-tools/构建.exe"
[ -x "$CMAKE_BIN" ] || CMAKE_BIN=cmake
[ -x "$NINJA_BIN" ] || NINJA_BIN=ninja

"$CMAKE_BIN" -G Ninja \
  -S "$SRC/winsup/cygwin" \
  -B "$BUILD" \
  -DCMAKE_MAKE_PROGRAM="$NINJA_BIN" \
  -DCMAKE_TOOLCHAIN_FILE="$SRC/winsup/cygwin/配置/工具链-clang-cygwin.cmake" \
  >> "$LOG" 2>&1
rc=$?
echo "CONFIGURE_RC=$rc" >> "$LOG"
exit $rc